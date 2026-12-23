// Sky: single-scattering atmosphere (Rayleigh + Mie, Nishita-style ray march) lit by the
// sun, plus clouds and the sun disk. Drawn behind the scene (and into the reflection probe faces).
#include "frame.hlsli"
#include "post.hlsli"
#include "atmosphere.hlsli"

float4 main(PSInput input) : SV_Target0 {
    float3 world = worldFromDepth(input.uv, 1.0, InvViewProj);
    float3 dir = normalize(world - CameraPos.xyz);
    float3 sunDir = SunDirection.xyz;
    // The sun's colour already holds its intensity (and pi); the sky is in the same units.
    float3 sunLight = SunColor.rgb * INV_PI;
    float3 viewT;
    float3 sky = skyWithoutSun(dir, sunDir, sunLight, viewT);

    // The reflection probe under drifting clouds does without the disk: surfaces get the sun as a light, and the
    // whole ground would flicker with every gap that passes in front of it.
    if (CloudParams.z > 0.5) return float4(sky * SkyParams.y, 1.0);

    // Sun disk with limb darkening, kept within a range bloom can handle.
    float cosR = cos(max(SunParams.z, 0.002));
    float mu = dot(dir, sunDir);
    // Glare: forward scattering in the eye and lens, a tight core and a wider halo.
    float halo = pow(saturate(mu), 3000.0) * 6.0 + pow(saturate(mu), 300.0) * 0.6;
    sky += viewT * sunLight * halo * 24.0 * saturate(SkyParams.z * 4.0);  // less glare in crisp air
    if (mu > cosR) {
        float r = saturate((1.0 - mu) / (1.0 - cosR));
        float limb = 1.0 - 0.6 * (1.0 - sqrt(1.0 - r * r));
        sky += viewT * sunLight * 2000.0 * limb;  // bright enough for bloom to make a glow
    }
    return float4(sky * SkyParams.y, 1.0);
}
