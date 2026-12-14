// Depth-aware 5x5 Gaussian blur of the half-resolution volumetric fog. The fog march is
// jittered per pixel, which TAA alone cannot always settle where the in-scattering changes
// fast (shaft edges seen against the sky); this removes most of that noise before the resolve.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Fog, 0);
SD_TEXTURE2D(SceneDepth, 1);

float4 main(PSInput input) : SV_Target0 {
    float2 halfSize = floor(RenderSize.xy * 0.5);
    float2 texel = 1.0 / halfSize;
    float centerZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r);
    const float kernel[3] = {0.4026, 0.2442, 0.0545};
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int y = -2; y <= 2; ++y)
    [unroll] for (int x = -2; x <= 2; ++x) {
        float2 uv = input.uv + float2(x, y) * texel;
        float z = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
        float w = kernel[abs(x)] * kernel[abs(y)] * exp(-abs(z - centerZ) / (0.08 * centerZ + 0.05));
        sum += Fog.SampleLevel(FogSampler, uv, 0) * w;
        weight += w;
    }
    return sum / max(weight, 1e-5);
}
