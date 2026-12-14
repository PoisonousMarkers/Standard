// Log2 luminance of the scene into a small grid, centre-weighted (where the player looks).
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Source, 0);

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float3 c = SAMPLE_LOD(Source, uv, 0).rgb;
    float l = log2(max(luminance(c), 1e-5));
    float2 d = (uv - 0.5) * 2.0;
    float w = lerp(0.25, 1.0, saturate(1.0 - dot(d, d) * 0.6));
    return float4(l * w, w, 0, 1);
}
