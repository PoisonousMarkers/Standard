// A mark on whatever surface lies in the decal's box, found through the scene depth: it bends
// over curved ground, ends at an edge and has no face of its own that could flicker.
//
// It multiplies the lit picture (blend: rgb + destination * alpha), so light, shadow and
// wetness under it stay right without any lighting here. The atlas holds what to multiply by
// in red (0.5 leaves the surface alone) and the slope of the dent in green and blue, across
// and along: its walls catch the sun or lose it.
// Volumetric fog goes over it later, at the surface's own depth. With the analytic fog the
// surface is already fogged here, and only what the fog has left of it is changed.
#include "frame.hlsli"

SD_TEXTURE2D(Atlas, 0);
SD_TEXTURE2D(SceneDepth, 1);
SD_TEXTURE2D(SceneNormals, 2);

cbuffer DecalFS : register(b1, space3) {
    float4 Params; // x how much the dent's walls catch of the sun
};

struct PSInput {
    float4 position : SV_Position;
    nointerpolation float4 centerStrength : TEXCOORD0;
    nointerpolation float4 across : TEXCOORD1;
    nointerpolation float4 along : TEXCOORD2;
    nointerpolation float4 uv : TEXCOORD3;
    nointerpolation float4 shape : TEXCOORD4;
};

float3 rayThrough(float2 uv) { // to the far plane, not normalised
    return worldFromDepth(uv, 1.0, InvViewProj) - CameraPos.xyz;
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.position.xy * RenderSize.zw;
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float3 world = worldFromDepth(uv, min(depth, 0.999999), InvViewProj);
    float3 across = input.across.xyz, along = input.along.xyz, normal = cross(across, along);
    float3 d = world - input.centerStrength.xyz;
    float3 p = float3(dot(d, across), dot(d, along), dot(d, normal));

    // Between its two ends, which may be cut at a slant so that a bend in a track has no gap and no double part.
    float from = -input.along.w + p.x * input.shape.y, to = input.along.w + p.x * input.shape.z;
    float t = (p.y - from) / max(to - from, 1e-5);
    if (abs(p.x) >= input.across.w || t < 0.0 || t >= 1.0 || abs(p.z) >= input.shape.x) discard;
    // Not round a corner, nor on what stands in the box.
    float3 n = decodeNormal(SceneNormals.SampleLevel(SceneNormalsSampler, uv, 0).xy);
    float facing = smoothstep(0.35, 0.65, dot(n, normal));

    // Where the texture is, and how fast it moves from pixel to pixel: worked out on the decal's
    // plane, since the depth jumps at every edge.
    float2 size = input.uv.zw - input.uv.xy;
    float2 st = input.uv.xy + size * float2(p.x / input.across.w * 0.5 + 0.5, t);
    float3 ray = world - CameraPos.xyz;
    float3 rayX = rayThrough(uv + float2(RenderSize.z, 0.0)), rayY = rayThrough(uv + float2(0.0, RenderSize.w));
    float height = dot(ray, normal);
    float down = height < 0.0 ? -1.0 : 1.0; // never quite along the surface
    float3 stepX = rayX * (height / (down * max(abs(dot(rayX, normal)), 0.02 * length(rayX)))) - ray;
    float3 stepY = rayY * (height / (down * max(abs(dot(rayY, normal)), 0.02 * length(rayY)))) - ray;
    float2 scale = size * 0.5 / float2(input.across.w, input.along.w);
    float2 dx = float2(dot(stepX, across), dot(stepX, along)) * scale;
    float2 dy = float2(dot(stepY, across), dot(stepY, along)) * scale;
    float3 tex = Atlas.SampleGrad(AtlasSampler, st, dx, dy).rgb;

    float2 slope = (tex.gb * 2.0 - 1.0) * float2(sign(size.x), sign(size.y)); // a mirrored picture leans the other way
    float sun = SunDirection.w > 0.5 ? dot(across * slope.x + along * slope.y, SunDirection.xyz) : 0.0;
    float strength = lerp(input.centerStrength.w, input.shape.w, t) * facing;
    float factor = max(1.0 + (tex.r * 2.0 - 1.0 + sun * Params.x) * strength, 0.0);

    float left = 1.0;
    if (FogParams.z > 0.5 && FogParams.z < 1.5) left = exp(-FogColor.w * max(length(ray) - FogParams.x, 0.0));
    return float4(FogColor.rgb * ((1.0 - left) * (1.0 - factor)), factor);
}
