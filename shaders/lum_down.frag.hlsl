// 4x4 box reduction of the (weighted log luminance, weight) grid.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Source, 0);

cbuffer LumFS : register(b0, space3) {
    float4 Params;  // xy source texel size
};

float4 main(PSInput input) : SV_Target0 {
    float2 sum = 0.0;
    [unroll] for (int y = 0; y < 4; ++y)
    [unroll] for (int x = 0; x < 4; ++x)
        sum += SAMPLE_LOD(Source, input.uv + (float2(x, y) - 1.5) * Params.xy, 0).rg;
    return float4(sum / 16.0, 0, 1);
}
