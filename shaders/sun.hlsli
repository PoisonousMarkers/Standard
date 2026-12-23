// Sun (directional light) shadow lookups. The includer declares SunShadow
// (SD_TEXTURE2DARRAY) and includes frame.hlsli first.
#ifndef SD_SUN_HLSLI
#define SD_SUN_HLSLI
#include "shadows.hlsli"
#include "clouds.hlsli"

// 1 = lit, 0 = in shadow. normal may be zero (fog samples). taps: 1 (hard) .. 16.
float sampleSunShadow(float3 worldPos, float3 normal, float noise, int taps) {
    int count = (int)SunParams.x;
    if (count <= 0 || Options.z < 0.5) return 1.0;
    float viewZ = -mul(View, float4(worldPos, 1.0)).z;
    int c = count;
    [unroll] for (int i = 3; i >= 0; --i)
        if (i < count && viewZ <= CascadeSplits[i]) c = i;
    if (c >= count) return 1.0;

    float texel = CascadeTexel[c];
    // Normal offset grows with the texel, plus a small constant bias in metres.
    float3 p = worldPos + normal * texel * 1.5;
    float3 uvz = projectToUv(p, CascadeMatrices[c]);
    if (any(uvz.xy <= 0.0) || any(uvz.xy >= 1.0)) return 1.0;
    float ref = uvz.z - (texel * 0.5 + 0.02) * CascadeDepth[c];

    float lit = 0.0;
    if (taps <= 1) {
        lit = ref <= SunShadow.SampleLevel(SunShadowSampler, float3(uvz.xy, c), 0).r ? 1.0 : 0.0;
    } else {
        // Penumbra from the sun's size: angular radius * a typical occluder distance, in texels,
        // never under 1.5 texels so the filter hides the grid.
        float radiusTexels = max(1.5, SunParams.z * 2.0 / texel) * SunParams.w;
        float2 scale = radiusTexels / SunParams.y;
        float angle = noise * 6.2831853;
        float s = sin(angle), co = cos(angle);
        [loop] for (int k = 0; k < taps; ++k) {
            float2 o = kPoisson16[k];
            o = float2(o.x * co - o.y * s, o.x * s + o.y * co) * scale;
            float stored = SunShadow.SampleLevel(SunShadowSampler, float3(uvz.xy + o, c), 0).r;
            lit += ref <= stored ? 1.0 : 0.0;
        }
        lit /= taps;
    }
    // Fade out towards the shadow distance instead of ending on a line.
    float end = CascadeSplits[count - 1];
    return lerp(lit, 1.0, saturate((viewZ - end * 0.85) / (end * 0.15)));
}

#endif
