// Water volume surface (see liquid.hlsli for the shading): wave, ripple and detail normals,
// shore foam, and the underside when the camera is under water.
#include "liquid.hlsli"
#include "weather.hlsli"
SD_TEXTURE2D(RippleTex, 6);     // r = interactive ripple height (m)
SD_TEXTURE2D(DetailTex, 7);     // rg = slope of small ripples, b = foam pattern; tiles
#define WATER_REGISTER register(b1, space3)
#include "water.hlsli"

struct PSInput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
};

struct PSOutput {
    float4 color : SV_Target0;
    float depth : SV_Target1;   // device depth: the water is the scene from here on (fog, particles, reflections)
};

PSOutput main(PSInput input) {
    float2 pixel = input.position.xy;
    float2 xz = input.worldPos.xz;
    float time = WaterCentre.w;
    float3 toCamera = CameraPos.xyz - input.worldPos;
    float dist = length(toCamera);
    float3 V = toCamera / max(dist, 1e-4);

    // Large water is seen from far away: there the waves a pixel cannot show make it duller
    // instead of making it flicker.
    bool large = WaterGridCell.x > 0.0;
    LiquidLook look = WaterLook;
    float2 slope;
    if (large) {
        float lost;
        slope = waterSlope(xz, ddx(xz), ddy(xz), lost);
        look.params.y = pow(pow(look.params.y, 4.0) + 2.0 * lost, 0.25);  // roughness^4 = 2 * variance of the slope
    } else {
        waterWaves(xz, 0.0, slope);
    }

    float rippleHeight = 0.0;
    if (Ripple.z > 0.0) {
        float2 uv = ((xz - Ripple.xy) / Ripple.z + 0.5) / Ripple.w;
        float t = 1.0 / Ripple.w;
        float l = RippleTex.SampleLevel(RippleTexSampler, uv - float2(t, 0.0), 0).r;
        float r = RippleTex.SampleLevel(RippleTexSampler, uv + float2(t, 0.0), 0).r;
        float d = RippleTex.SampleLevel(RippleTexSampler, uv - float2(0.0, t), 0).r;
        float u = RippleTex.SampleLevel(RippleTexSampler, uv + float2(0.0, t), 0).r;
        slope += float2(r - l, u - d) / (2.0 * Ripple.z);
        rippleHeight = 0.25 * (l + r + d + u);
    }

    // Small ripples: two layers of a tiling slope map drifting across each other. They
    // fade with distance, where they would only shimmer.
    float detail = WaterTurn.w * saturate(30.0 / max(dist, 1.0));
    float2 drift = WaterFlow.xy * time;
    float3 d1 = DetailTex.Sample(DetailTexSampler, (xz - drift) * 0.37 + float2(0.031, 0.017) * time).rgb;
    float3 d2 = DetailTex.Sample(DetailTexSampler, (float2(xz.y, -xz.x) - drift.yx) * 0.21 + float2(-0.012, 0.027) * time).rgb;
    slope += ((d1.xy - 0.5) + (d2.xy - 0.5)) * 0.9 * detail;

    if (WetParams.z > 0.0 && dist < 18.0) slope += rainRings(xz, time, WetParams.z) * saturate(1.8 - dist * 0.1);

    float3 N = normalize(float3(-slope.x, 1.0, -slope.y));
    bool underside = CameraPos.y < input.worldPos.y;

    LiquidHit h;
    h.P = input.worldPos;
    h.N = underside ? -N : N;
    h.V = V;
    h.uv = pixel * RenderSize.zw;
    h.viewDepth = linearDepth(input.position.z);
    h.thickness = -1.0;  // down to whatever is under the water
    h.maxThickness = WaterShape.z / max(abs(V.y), 0.25);
    h.noise = ign(pixel, frameIndex());
    // On a bed that slopes 1 in 50 the constant bend of level water would show the bed
    // several metres nearer to the shore, with a line where that runs out of water.
    h.rest = large ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 0.0);

    // Foam where the water is shallow (shores, things standing in it) and where a splash
    // has thrown the surface up, broken up by a drifting pattern.
    float sceneBehind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, h.uv, 0).r);
    float under = max(sceneBehind - h.viewDepth, 0.0) * (dist / max(h.viewDepth, 1e-3)) * abs(V.y);  // metres of water below, roughly
    float pattern = 0.25 + 0.75 * smoothstep(0.35, 0.75, d1.b * 0.7 + d2.b * 0.5);
    float foamAmount = WaterLook.params.w;
    float shore = saturate(1.0 - under / max(0.3 * foamAmount, 1e-3)) * saturate(under * 30.0);
    float splash = saturate(abs(rippleHeight) * 9.0 - 0.55);
    h.foam = underside ? 0.0 : saturate((shore * 0.9 + splash) * pattern * step(0.001, foamAmount));

    PSOutput o;
    if (underside) {
        // From below: the world above through Snell's window, or a mirror of the deep
        // beyond the critical angle. The water between is added by water_under.frag.
        float3 refracted = refract(-V, h.N, 1.33);
        float3 light = Ambient.rgb + (SunDirection.w > 0.5 ? SunColor.rgb * INV_PI * 0.5 : float3(0.0, 0.0, 0.0));
        float3 deep = max(WaterLook.tint.rgb, 0.002) * light * 0.6;
        float3 color = deep;
        if (dot(refracted, refracted) > 0.0) {
            float3 viewN = mul((float3x3)View, h.N);
            float2 uv = clamp(h.uv + viewN.xy * float2(1.0, -1.0) * 0.12 * WaterLook.params.z, 0.002, 0.998);
            float behind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
            if (behind < h.viewDepth) uv = h.uv;
            float fresnel = 0.02 + 0.98 * pow5(1.0 - saturate(dot(h.N, V)));
            color = lerp(SceneColor.SampleLevel(SceneColorSampler, uv, 0).rgb, deep, fresnel);
        }
        o.color = float4(color, 1.0);
    } else {
        o.color = float4(shadeLiquid(look, h), 1.0);
    }
    o.depth = input.position.z;
    return o;
}
