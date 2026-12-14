// Depth-aware 4x4 blur of the half-resolution SSAO.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Ao, 0);
SD_TEXTURE2D(SceneDepth, 1);

float main(PSInput input) : SV_Target0 {
    float2 texel = 2.0 * RenderSize.zw;  // half-res texel
    float centerZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r);
    float sum = 0.0, weight = 0.0;
    [unroll] for (int y = -2; y < 2; ++y)
    [unroll] for (int x = -2; x < 2; ++x) {
        float2 uv = input.uv + (float2(x, y) + 0.5) * texel;
        float z = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
        float w = exp(-abs(z - centerZ) / (0.05 * centerZ + 0.02));
        sum += Ao.SampleLevel(AoSampler, uv, 0).r * w;
        weight += w;
    }
    return sum / max(weight, 1e-4);
}
