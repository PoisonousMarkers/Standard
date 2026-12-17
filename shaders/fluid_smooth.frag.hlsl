// Particle liquid, pass 2b: evens out the thickness. Summed sphere chords are lumpy (each
// particle shows as a blob); a separable blur over about a particle spacing, run once
// along x and once along y, leaves how much liquid the eye looks through.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(FluidThickness, 0);  // r metres of liquid along the ray, g the same weighted by foam
SD_TEXTURE2D(FluidDepth, 1);      // linear view depth of the surface (0 = none), full resolution

cbuffer SmoothFS : register(b0, space3) {
    float4 Blur;  // xy one pixel along the blur direction (uv), z reach in pixels at depth 1
};

float4 main(PSInput input) : SV_Target0 {
    float depth = FluidDepth.SampleLevel(FluidDepthSampler, input.uv, 0).r;
    float2 centre = FluidThickness.SampleLevel(FluidThicknessSampler, input.uv, 0).rg;
    // No surface here (the rim of a sphere at half resolution): nothing to size the blur by.
    if (depth <= 0.0) return float4(centre, 0.0, 0.0);
    const int kTaps = 6;
    float reach = clamp(Blur.z / depth, 1.0, 16.0);
    float stride = reach / kTaps;
    float2 sum = centre;
    float weight = 1.0;
    [loop] for (int i = 1; i <= kTaps; ++i) {
        float w = exp(-2.2 * pow2((float)i / kTaps));
        float2 o = Blur.xy * (stride * i);
        sum += (FluidThickness.SampleLevel(FluidThicknessSampler, input.uv + o, 0).rg +
                FluidThickness.SampleLevel(FluidThicknessSampler, input.uv - o, 0).rg) * w;
        weight += 2.0 * w;
    }
    return float4(sum / weight, 0.0, 0.0);
}
