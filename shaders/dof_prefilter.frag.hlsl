// Depth of field, step 2: the image at half resolution, with the signed circle of confusion
// (in full-size pixels) in alpha.
#include "dof.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Color, 0);
SD_TEXTURE2D(Coc, 1);

float4 main(PSInput input) : SV_Target0 {
    float3 sum = 0.0;
    float wsum = 0.0;
    // Between something in front of the focus plane and something behind it the value passes
    // through zero, which would leave a thin sharp outline: let what is in front reach over it.
    float coc = Coc.SampleLevel(CocSampler, input.uv, 0).r;
    if (DepthOfField.w < 2.5) {
        [unroll] for (int j = 0; j < 8; ++j) {
            float s, c;
            sincos(j * 0.78539816, s, c);
            const float near = Coc.SampleLevel(CocSampler, input.uv + float2(c, s) * 3.0 * RenderSize.zw, 0).r;
            if (near < 0.0) coc = min(coc, near);
        }
    }
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 uv = input.uv + (float2(i & 1, i >> 1) - 0.5) * RenderSize.zw;
        float c = min(Coc.SampleLevel(CocSampler, uv, 0).r, coc < 0.0 ? coc : DepthOfField.z);
        float3 color = Color.SampleLevel(ColorSampler, uv, 0).rgb;
        // Sharp pixels stay out of the blur, and so do single very bright ones.
        float w = (saturate(abs(c)) + 0.02) / (1.0 + 0.1 * max(color.r, max(color.g, color.b)));
        sum += color * w;
        wsum += w;
    }
    return float4(sum / wsum, coc);
}
