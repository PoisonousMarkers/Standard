// Motion blur, of the camera and of what moves by itself, and depth of field
// (dof_gather.frag.hlsl makes the blurred image). Either can be off.
// The gathering is McGuire et al., "A Reconstruction Filter for Plausible Motion Blur".
#include "motionblur.hlsli"
#include "dof.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Color, 2);
SD_TEXTURE2D(Blurred, 3);
SD_TEXTURE2D(Tiles, 4);

#define SAMPLES 11

// Does a smear of this length, half of it each way, reach that far?
float reaches(float distance, float size) { return saturate(1.0 - distance / max(0.5 * size, 0.5)); }
float within(float distance, float size) { return 1.0 - smoothstep(0.95, 1.05, distance / max(0.5 * size, 0.5)); }

float3 motionBlur(float3 color, float2 uv, float2 pixel) {
    // A tile's edge would show as a line: every pixel looks a little to the side of its own.
    const float noise = ign(pixel, frameIndex());
    const float2 aside = (float2(noise, ign(pixel.yx + 31.0, frameIndex())) - 0.5) * 0.5 * TILE;
    const float2 way = Tiles.SampleLevel(TilesSampler, uv + aside * RenderSize.zw, 0).xy;
    const float most = length(way);
    if (most < 1.0) return color;
    const float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    const float z = linearDepth(depth);
    const float size = length(smear(uv, depth));
    float total = 1.0 / max(0.5 * size, 1.0);
    float3 sum = color * total;
    [loop] for (int i = 0; i < SAMPLES; ++i) {
        const float t = (i + noise) / SAMPLES - 0.5;
        const float2 at = uv + way * t * RenderSize.zw;
        if (any(at < 0.0) || any(at > 1.0)) continue;
        const float there = SceneDepth.SampleLevel(SceneDepthSampler, at, 0).r;
        const float zThere = linearDepth(there), far = abs(t) * most, sizeThere = length(smear(at, there));
        const float soft = 0.03 * min(z, zThere) + 0.02;
        const float inFront = saturate(1.0 - (zThere - z) / soft), behind = saturate(1.0 - (z - zThere) / soft);
        const float w = inFront * reaches(far, sizeThere) + behind * reaches(far, size) + 2.0 * within(far, sizeThere) * within(far, size);
        sum += Color.SampleLevel(ColorSampler, at, 0).rgb * w;
        total += w;
    }
    return sum / total;
}

float4 main(PSInput input) : SV_Target0 {
    const float2 uv = input.uv;
    float3 color = Color.SampleLevel(ColorSampler, uv, 0).rgb;
    if (Temporal.w > 0.0) color = motionBlur(color, uv, input.position.xy);
    if (DepthOfField.w > 0.5) {  // blurred at half resolution by dof_gather; a tent filter hides its texels
        float4 blurred = 0.0;
        [unroll] for (int i = 0; i < 4; ++i)
            blurred += Blurred.SampleLevel(BlurredSampler, uv + (float2(i & 1, i >> 1) * 2.0 - 1.0) * RenderSize.zw, 0) * 0.25;
        if (DepthOfField.w > 2.5) {
            // The half-resolution tent straddles the player's outline. Limit its
            // coverage with the current pixel's own depth, after motion blur.
            const float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv + Jitter.xy, 0).r;
            const float coverage = smoothstep(0.4, 2.0, circleOfConfusion(depth));
            blurred.rgb /= max(blurred.a, 1e-4);
            blurred.a = min(blurred.a, coverage);
        }
        color = lerp(color, blurred.rgb, blurred.a);
    }
    return float4(color, 1.0);
}
