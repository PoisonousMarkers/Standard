// Depth of field, step 1: the signed circle of confusion (full-size pixels), held steady over time.
// The depth is drawn at render resolution and moves by a fraction of a pixel every frame; used
// as it is, the outline of everything out of focus would flicker.
#include "dof.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURE2D(History, 1);

float main(PSInput input) : SV_Target0 {
    float2 size;
    SceneDepth.GetDimensions(size.x, size.y);
    const float2 at = (input.uv + Jitter.xy) * size;  // where this point is in the depth image
    const float2 base = floor(at) + 0.5;
    float sum = 0.0, total = 0.0, low = DepthOfField.z, high = -DepthOfField.z;
    float nearest = 1.0;
    float2 nearestUv = base / size;
    [unroll] for (int i = 0; i < 9; ++i) {
        const float2 texel = base + float2(i % 3, i / 3) - 1.0;
        const float2 uv = texel / size;
        const float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
        const float c = circleOfConfusion(depth);
        const float2 d = texel - at;
        const float w = exp(-2.0 * dot(d, d));
        sum += c * w;
        total += w;
        low = min(low, c);
        high = max(high, c);
        if (depth < nearest) {
            nearest = depth;
            nearestUv = uv;
        }
    }
    // Protect the sharp side of a silhouette from jitter and old background history.
    if (DepthOfField.w > 2.5 && low <= 0.0) return 0.0;
    const float current = sum / total;
    if (Temporal.x < 0.5) return current;
    // Follow the nearest surface around, so that an outline moves with its object.
    const float3 world = worldFromDepth(nearestUv, min(nearest, 0.999999), InvViewProj);
    const float2 before = input.uv + projectToUv(world, PrevViewProj).xy - (nearestUv - Jitter.xy);
    if (any(before < 0.0) || any(before > 1.0)) return current;
    const float history = clamp(History.SampleLevel(HistorySampler, before, 0).r, low, high);
    return lerp(history, current, 0.06);
}
