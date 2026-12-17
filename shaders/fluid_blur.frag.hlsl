// Particle liquid, pass 3: smooths the sphere depths into one surface. A separable blur
// (run once along x, once along y) whose reach is a fixed size in the world, and that only
// mixes depths close to the pixel's own: edges of the liquid and gaps between a splash and
// the pool behind it stay sharp.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(FluidDepth, 0);

cbuffer BlurFS : register(b0, space3) {
    float4 Blur;  // xy one pixel along the blur direction (uv), z reach in pixels at depth 1, w depth range (m)
};

float main(PSInput input) : SV_Target0 {
    float centre = FluidDepth.SampleLevel(FluidDepthSampler, input.uv, 0).r;
    if (centre <= 0.0) return 0.0;
    const int kTaps = 12;
    float reach = clamp(Blur.z / centre, 1.0, 36.0);
    float stride = reach / kTaps;
    float sum = centre, weight = 1.0;
    [loop] for (int i = 1; i <= kTaps; ++i) {
        float w = exp(-2.2 * pow2((float)i / kTaps));
        float2 o = Blur.xy * (stride * i);
        float a = FluidDepth.SampleLevel(FluidDepthSampler, input.uv + o, 0).r;
        float b = FluidDepth.SampleLevel(FluidDepthSampler, input.uv - o, 0).r;
        if (a > 0.0 && abs(a - centre) < Blur.w) {
            sum += a * w;
            weight += w;
        }
        if (b > 0.0 && abs(b - centre) < Blur.w) {
            sum += b * w;
            weight += w;
        }
    }
    return sum / weight;
}
