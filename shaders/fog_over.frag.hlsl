// Lays the volumetric fog over the opaque picture, before the particles: each of those has its own depth and
// brings its own share of fog. Blended with ONE / SRC_ALPHA: colour is what the fog adds, alpha what it lets through.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Fog, 0);
SD_TEXTURE2D(SceneDepth, 1);

// Depth-aware upsample of the half-resolution fog.
float4 main(PSInput input) : SV_Target0 {
    float depth = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r);
    float2 halfSize = floor(RenderSize.xy * 0.5);
    float2 pos = input.uv * halfSize - 0.5;
    float2 base = floor(pos), f = pos - base;
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 o = float2(i & 1, i >> 1);
        float2 uv = (base + o + 0.5) / halfSize;
        float z = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
        float w = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y) * exp(-abs(z - depth) / (0.1 * depth + 0.05)) + 1e-4;
        sum += Fog.SampleLevel(FogSampler, uv, 0) * w;
        weight += w;
    }
    return sum / weight;
}
