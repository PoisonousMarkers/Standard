// Bloom upsample: 3x3 tent filter, blended onto the next larger level.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Source, 0);

cbuffer BloomFS : register(b0, space3) {
    float4 Params;  // xy source texel size, z radius (tent scale), w blend weight
};

float4 main(PSInput input) : SV_Target0 {
    float2 t = Params.xy * Params.z;
    float2 uv = input.uv;
    float3 s = SAMPLE_LOD(Source, uv, 0).rgb * 4.0;
    s += (SAMPLE_LOD(Source, uv + float2(-t.x, 0), 0).rgb + SAMPLE_LOD(Source, uv + float2(t.x, 0), 0).rgb +
          SAMPLE_LOD(Source, uv + float2(0, -t.y), 0).rgb + SAMPLE_LOD(Source, uv + float2(0, t.y), 0).rgb) * 2.0;
    s += SAMPLE_LOD(Source, uv + float2(-t.x, -t.y), 0).rgb + SAMPLE_LOD(Source, uv + float2(t.x, -t.y), 0).rgb +
         SAMPLE_LOD(Source, uv + float2(-t.x, t.y), 0).rgb + SAMPLE_LOD(Source, uv + float2(t.x, t.y), 0).rgb;
    return float4(s / 16.0 * Params.w, Params.w);
}
