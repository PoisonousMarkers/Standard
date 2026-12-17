// Camera motion blur (velocity from depth reprojection) and depth of field
// (dof_gather.frag.hlsl makes the blurred image). Either can be off.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Color, 0);
SD_TEXTURE2D(SceneDepth, 1);
SD_TEXTURE2D(Blurred, 2);

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float3 color = Color.SampleLevel(ColorSampler, uv, 0).rgb;

    if (DepthOfField.w > 0.5) {  // blurred at half resolution by dof_gather; a tent filter hides its texels
        float4 blurred = 0.0;
        [unroll] for (int i = 0; i < 4; ++i)
            blurred += Blurred.SampleLevel(BlurredSampler, uv + (float2(i & 1, i >> 1) * 2.0 - 1.0) * RenderSize.zw, 0) * 0.25;
        color = lerp(color, blurred.rgb, blurred.a);
    }

    if (Temporal.w > 0.5) {
        float3 world = worldFromDepth(uv, min(depth, 0.999999), InvViewProj);
        float2 prevUv = projectToUv(world, PrevViewProj).xy;
        float2 velocity = (uv - Jitter.xy) - prevUv;
        velocity *= Temporal.z;
        float lenPx = length(velocity * RenderSize.xy);
        float maxPx = 40.0;
        if (lenPx > maxPx) velocity *= maxPx / lenPx;
        if (lenPx > 0.5) {
            float noise = ign(input.position.xy, frameIndex()) - 0.5;
            float3 sum = color;
            float wsum = 1.0;
            [unroll] for (int i = 1; i <= 8; ++i) {
                float t = (i + noise) / 8.0 - 0.5;
                sum += Color.SampleLevel(ColorSampler, uv + velocity * t, 0).rgb;
                wsum += 1.0;
            }
            color = sum / wsum;
        }
    }
    return float4(color, 1.0);
}
