// Sky: single-scattering atmosphere (Rayleigh + Mie, Nishita-style ray march) lit by the
// sun, plus clouds and the sun disk. Drawn behind the scene (and into the reflection probe faces).
// Under clouds it comes out of the sky map, which has done the work already.
#include "frame.hlsli"
#include "post.hlsli"
#include "atmosphere.hlsli"
#include "haze.hlsli"
SD_TEXTURE2D(SkyMap, 0);
#include "skymap.hlsli"

float4 main(PSInput input) : SV_Target0 {
    float3 world = worldFromDepth(input.uv, 1.0, InvViewProj);
    float3 dir = normalize(world - CameraPos.xyz);
    float3 sunDir = SunDirection.xyz;
    // The sun's colour already holds its intensity (and pi); the sky is in the same units.
    float3 sunLight = SunColor.rgb * INV_PI;
    float3 viewT;
    float3 sky;
    if (CloudParams.x > 0.0 && SkyMapParams.x > 1.0) {
        // The ground goes on to the horizon, wet and flat, and fades into the haze there.
        float4 seen = skyMapSmooth(skyMapMoved(float3(dir.x, max(dir.y, 0.004), dir.z)), 0.0);
        sky = seen.rgb;
        viewT = seen.a;
        if (dir.y < 0.0) {
            float metres = (max(CameraPos.y, 0.0) + 8.0) / max(-dir.y, 1e-4);
            float3 mirrored = SKY_MAP(float3(dir.x, -dir.y, dir.z), 3.0).rgb;
            float3 mud = GroundColor.rgb * CloudColor.rgb * 0.8 + mirrored * (0.04 + 0.6 * pow5(1.0 - saturate(-dir.y)));
            float left = SkyLight.y > 0.5 ? exp(-FogColor.w * metres) : 0.0;
            sky = lerp(sky, mud, left * smoothstep(0.0, 0.004, -dir.y));
            viewT = 0.0;
        }
        sky /= max(SkyParams.y, 1e-4);
    } else {
        sky = skyWithoutSun(dir, sunDir, sunLight, viewT);
    }

    // The reflection probe under drifting clouds does without the disk: surfaces get the sun as a light, and the
    // whole ground would flicker with every gap that passes in front of it.
    if (CloudParams.z > 0.5) return float4(sky * SkyParams.y, 1.0);

    // Sun disk with limb darkening, kept within a range bloom can handle. The sun is never seen wider than it is
    // (0.53 degrees): a larger angle is light that thin cloud spreads, a glow without an edge round a paler disk.
    static const float kSunRadius = 0.0047;
    float spread = max(SunParams.z, 0.002);
    float cosR = cos(min(spread, kSunRadius));
    float veiled = saturate((spread - kSunRadius) / 0.02);
    float mu = dot(dir, sunDir);
    // Glare: forward scattering in the eye and lens, a tight core and a wider halo.
    float halo = pow(saturate(mu), 3000.0) * 6.0 + pow(saturate(mu), 300.0) * 0.6;
    sky += viewT * sunLight * halo * 24.0 * saturate(SkyParams.z * 4.0) * (1.0 - 0.75 * veiled);  // less glare in crisp air
    if (veiled > 0.0) {
        float off = sqrt(max(2.0 * (1.0 - mu), 0.0)) / spread;  // 1: at the edge of the spread light
        sky += viewT * sunLight * veiled * (7.0 * exp(-off * off * 1.1) + 1.6 * exp(-off * 0.75));
    }
    if (mu > cosR) {
        float r = saturate((1.0 - mu) / (1.0 - cosR));
        float limb = 1.0 - 0.6 * (1.0 - sqrt(1.0 - r * r));
        float3 seen = viewT * lerp(1.0, viewT * 0.05, veiled);
        sky += seen * sunLight * 2000.0 * limb;  // bright enough for bloom to make a glow
    }
    return float4(sky * SkyParams.y, 1.0);
}
