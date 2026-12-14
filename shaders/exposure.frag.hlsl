// Eye adaptation: move the exposure towards the value that maps the scene's average
// luminance to the target. Brightening (dark adaptation) is slower than darkening.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(AvgLum, 0);
SD_TEXTURE2D(Previous, 1);

cbuffer ExposureFS : register(b0, space3) {
    float4 Params;   // x target, y min EV, z max EV, w delta time * speed
    float4 Params2;  // x reset (1 = jump), y enabled, z manual EV offset
};

float4 main(PSInput input) : SV_Target0 {
    float2 s = SAMPLE_LOD(AvgLum, float2(0.5, 0.5), 0).rg;
    float avgLog = s.x / max(s.y, 1e-4);
    float avg = exp2(avgLog);
    // EV here is log2 of the multiplier applied to the scene.
    float targetEV = log2(Params.x / max(avg, 1e-5));
    targetEV = clamp(targetEV, Params.y, Params.z);
    if (Params2.y < 0.5) targetEV = 0.0;
    float prev = SAMPLE_LOD(Previous, float2(0.5, 0.5), 0).r;
    if (Params2.x > 0.5) return float4(targetEV, 0, 0, 1);
    float speed = targetEV > prev ? Params.w * 0.6 : Params.w * 1.4;
    float ev = prev + (targetEV - prev) * (1.0 - exp(-speed));
    return float4(ev, 0, 0, 1);
}
