// Camera motion blur (velocity from depth reprojection) and depth of field
// (circle-of-confusion gather). Either can be off.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Color, 0);
SD_TEXTURE2D(SceneDepth, 1);

static const float2 kDisk[16] = {
    float2(0.0, 0.0), float2(0.54, 0.0), float2(0.17, 0.51), float2(-0.44, 0.32), float2(-0.44, -0.32),
    float2(0.17, -0.51), float2(1.0, 0.0), float2(0.81, 0.59), float2(0.31, 0.95), float2(-0.31, 0.95),
    float2(-0.81, 0.59), float2(-1.0, 0.0), float2(-0.81, -0.59), float2(-0.31, -0.95), float2(0.31, -0.95),
    float2(0.81, -0.59)};

float coc(float depth) {
    float z = linearDepth(depth);
    return min(abs(1.0 / DepthOfField.x - 1.0 / z) * DepthOfField.y, DepthOfField.z);
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float3 color = Color.SampleLevel(ColorSampler, uv, 0).rgb;

    if (DepthOfField.w > 0.5) {
        float centerCoc = coc(depth);
        float3 sum = color;
        float wsum = 1.0;
        float rot = ign(input.position.xy, frameIndex()) * 6.2831853;
        float s = sin(rot), c = cos(rot);
        [unroll] for (int i = 1; i < 16; ++i) {
            float2 o = kDisk[i];
            o = float2(o.x * c - o.y * s, o.x * s + o.y * c);
            float2 suv = uv + o * centerCoc * RenderSize.zw;
            float sd = SceneDepth.SampleLevel(SceneDepthSampler, suv, 0).r;
            float sampleCoc = coc(sd);
            // A sample contributes if its own blur reaches this pixel (foreground bleeds out).
            float reach = sd < depth ? sampleCoc : min(sampleCoc, centerCoc);
            float w = saturate(reach - length(o) * centerCoc + 1.0);
            sum += Color.SampleLevel(ColorSampler, suv, 0).rgb * w;
            wsum += w;
        }
        color = sum / wsum;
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
