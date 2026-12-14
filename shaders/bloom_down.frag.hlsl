// Bloom downsample: 13-tap filter (Jimenez, "Next Generation Post Processing in CoD:AW").
// The first level uses a Karis average to stop single bright pixels from flickering.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Source, 0);

cbuffer BloomFS : register(b0, space3) {
    float4 Params;  // xy source texel size, z first level (1/0), w max brightness
};

float3 karis(float3 c) { return c / (1.0 + luminance(c)); }

float4 main(PSInput input) : SV_Target0 {
    float2 t = Params.xy;
    float2 uv = input.uv;
    float3 a = SAMPLE_LOD(Source, uv + t * float2(-2, -2), 0).rgb;
    float3 b = SAMPLE_LOD(Source, uv + t * float2(0, -2), 0).rgb;
    float3 c = SAMPLE_LOD(Source, uv + t * float2(2, -2), 0).rgb;
    float3 d = SAMPLE_LOD(Source, uv + t * float2(-2, 0), 0).rgb;
    float3 e = SAMPLE_LOD(Source, uv, 0).rgb;
    float3 f = SAMPLE_LOD(Source, uv + t * float2(2, 0), 0).rgb;
    float3 g = SAMPLE_LOD(Source, uv + t * float2(-2, 2), 0).rgb;
    float3 h = SAMPLE_LOD(Source, uv + t * float2(0, 2), 0).rgb;
    float3 i = SAMPLE_LOD(Source, uv + t * float2(2, 2), 0).rgb;
    float3 j = SAMPLE_LOD(Source, uv + t * float2(-1, -1), 0).rgb;
    float3 k = SAMPLE_LOD(Source, uv + t * float2(1, -1), 0).rgb;
    float3 l = SAMPLE_LOD(Source, uv + t * float2(-1, 1), 0).rgb;
    float3 m = SAMPLE_LOD(Source, uv + t * float2(1, 1), 0).rgb;

    float3 result;
    if (Params.z > 0.5) {
        float3 g0 = (a + b + d + e) * 0.25;
        float3 g1 = (b + c + e + f) * 0.25;
        float3 g2 = (d + e + g + h) * 0.25;
        float3 g3 = (e + f + h + i) * 0.25;
        float3 g4 = (j + k + l + m) * 0.25;
        float w0 = 1.0 / (1.0 + luminance(g0)), w1 = 1.0 / (1.0 + luminance(g1));
        float w2 = 1.0 / (1.0 + luminance(g2)), w3 = 1.0 / (1.0 + luminance(g3));
        float w4 = 1.0 / (1.0 + luminance(g4));
        result = (g0 * w0 * 0.125 + g1 * w1 * 0.125 + g2 * w2 * 0.125 + g3 * w3 * 0.125 + g4 * w4 * 0.5) /
                 (w0 * 0.125 + w1 * 0.125 + w2 * 0.125 + w3 * 0.125 + w4 * 0.5);
        result = min(result, Params.w);
    } else {
        result = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    return float4(max(result, 0.0), 1.0);
}
