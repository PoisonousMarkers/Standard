// Particle liquid, pass 4: the smoothed depth becomes a surface (position and normal from
// the depth), shaded as a liquid over the scene (liquid.hlsli).
#include "liquid.hlsli"
#include "post.hlsli"
SD_TEXTURE2D(FluidDepth, 6);      // linear view depth of the liquid surface, 0 = none
SD_TEXTURE2D(FluidThickness, 7);  // r metres of liquid along the ray, g the same weighted by foam

cbuffer FluidFS : register(b1, space3) {
    LiquidLook Look;
    float4 Shape;  // x particle radius (m)
};

struct PSOutput {
    float4 color : SV_Target0;
    float sceneDepth : SV_Target1;  // device depth: the liquid is the scene from here on
    float depth : SV_Depth;
};

float deviceDepth(float linearZ) {
    float n = Jitter.z, f = Jitter.w;
    return f * (linearZ - n) / (linearZ * (f - n));
}

float3 surfacePoint(float2 uv, float linearZ) { return worldFromDepth(uv, deviceDepth(linearZ), InvViewProj); }

PSOutput main(PSInput input) {
    float2 uv = input.uv;
    float z = FluidDepth.SampleLevel(FluidDepthSampler, uv, 0).r;
    if (z <= 0.0) discard;
    float2 px = RenderSize.zw;
    float3 P = surfacePoint(uv, z);

    // Normal from the depth: on each axis the neighbour whose depth is closer to ours, so
    // the normal does not tilt across the edge of the liquid.
    float zl = FluidDepth.SampleLevel(FluidDepthSampler, uv - float2(px.x, 0.0), 0).r;
    float zr = FluidDepth.SampleLevel(FluidDepthSampler, uv + float2(px.x, 0.0), 0).r;
    float zu = FluidDepth.SampleLevel(FluidDepthSampler, uv - float2(0.0, px.y), 0).r;
    float zd = FluidDepth.SampleLevel(FluidDepthSampler, uv + float2(0.0, px.y), 0).r;
    if (zl <= 0.0) zl = 1e9;
    if (zr <= 0.0) zr = 1e9;
    if (zu <= 0.0) zu = 1e9;
    if (zd <= 0.0) zd = 1e9;
    float3 V = normalize(CameraPos.xyz - P);
    float3 dx, dy;
    if (abs(zr - z) < abs(zl - z)) dx = surfacePoint(uv + float2(px.x, 0.0), zr) - P;
    else if (zl < 1e8) dx = P - surfacePoint(uv - float2(px.x, 0.0), zl);
    else dx = 0.0;
    if (abs(zd - z) < abs(zu - z)) dy = surfacePoint(uv + float2(0.0, px.y), zd) - P;
    else if (zu < 1e8) dy = P - surfacePoint(uv - float2(0.0, px.y), zu);
    else dy = 0.0;
    float3 N = cross(dy, dx);
    float len = length(N);
    N = len > 1e-12 ? N / len : V;
    if (dot(N, V) < 0.0) N = -N;
    // A lone pixel's neighbours can be far off in depth: lean such normals towards the eye.
    N = normalize(lerp(N, V, saturate(0.15 - dot(N, V)) * 2.0));

    float2 thick = FluidThickness.SampleLevel(FluidThicknessSampler, uv, 0).rg;

    LiquidHit h;
    h.P = P;
    h.N = N;
    h.V = V;
    h.uv = uv;
    h.viewDepth = z;
    h.thickness = max(thick.r, 0.0);
    h.maxThickness = 1e6;
    h.foam = saturate(thick.g / max(thick.r, 1e-4)) * Look.params.w;
    h.noise = ign(input.position.xy, frameIndex());
    h.rest = 0.0;

    PSOutput o;
    o.color = float4(shadeLiquid(Look, h), 1.0);
    o.depth = deviceDepth(z);
    o.sceneDepth = o.depth;
    return o;
}
