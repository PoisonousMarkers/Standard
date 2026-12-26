// Depth of field, step 3: gathers the blur along a spiral with even steps, the same for every
// pixel, so it needs no noise (nothing after it would smooth that out). Alpha: how much of the
// blurred image replaces the sharp one.
#include "dof.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Half, 0);

#define TAPS 72

float4 main(PSInput input) : SV_Target0 {
    const float4 center = Half.SampleLevel(HalfSampler, input.uv, 0);
    const float centerSize = abs(center.a);
    // Far-only coverage cannot spread onto a sharp pixel. Store premultiplied
    // colour so that these empty samples contribute no black to the upsample.
    const bool farOnly = DepthOfField.w > 2.5;
    if (farOnly && centerSize <= 0.4) return 0.0;
    const float reach = DepthOfField.z;  // the largest blur, full-size pixels
    float3 sum = center.rgb;
    float total = 1.0, inFront = 0.0;
    [loop] for (int i = 1; i <= TAPS; ++i) {
        const float radius = reach * sqrt((i - 0.5) / TAPS);
        float s, c;
        sincos(i * 2.39996323, s, c);
        const float4 tap = Half.SampleLevel(HalfSampler, input.uv + float2(c, s) * radius * RenderSize.zw, 0);
        // What lies behind this pixel can't spread over it by more than the pixel's own blur.
        float size = abs(tap.a);
        if (tap.a > center.a) size = min(size, centerSize * 2.0);
        const float m = smoothstep(radius - 1.5, radius + 1.5, size);
        sum += lerp(sum / total, tap.rgb, m);
        total += 1.0;
        inFront += m * saturate(center.a - tap.a - 0.5) * saturate(-tap.a);
    }
    // A blurred object in the foreground covers the sharp image next to it.
    const float cover = saturate(inFront / TAPS * 3.0);
    const float alpha = max(smoothstep(0.4, 2.0, centerSize), cover);
    return float4(sum / total * (farOnly ? alpha : 1.0), alpha);
}
