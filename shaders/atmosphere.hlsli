// Single-scattering atmosphere (Rayleigh + Mie, Nishita-style ray march) lit by the sun.
// Used by the sky pass and by ray tracing (rt_sky.comp.hlsl). Include frame.hlsli first.
#ifndef SD_ATMOSPHERE_HLSLI
#define SD_ATMOSPHERE_HLSLI
#include "clouds.hlsli"

static const float kEarth = 6360e3;
static const float kAtmosphere = 6420e3;
static const float3 kRayleigh = float3(5.8e-6, 13.5e-6, 33.1e-6);
static const float kMie = 21e-6;
static const float kHr = 8000.0;
static const float kHm = 1200.0;

// Distance to the far side of a sphere around the origin (ray starts inside).
float raySphereFar(float3 o, float3 d, float r) {
    float b = dot(o, d);
    float c = dot(o, o) - r * r;
    float h = b * b - c;
    return h < 0.0 ? -1.0 : -b + sqrt(h);
}

// Distance to the near hit of a sphere, -1 if missed or behind.
float raySphereNear(float3 o, float3 d, float r) {
    float b = dot(o, d);
    float c = dot(o, o) - r * r;
    float h = b * b - c;
    if (h < 0.0) return -1.0;
    float t = -b - sqrt(h);
    return t > 0.0 ? t : -1.0;
}

float3 atmosphere(float3 dir, float3 sunDir, float haze, out float3 viewTransmittance) {
    float3 origin = float3(0.0, kEarth + 1.5 + max(CameraPos.y, 0.0), 0.0);
    float groundHit = raySphereNear(origin, dir, kEarth);
    // Capping the path stands in for the multiple scattering a single-scatter model lacks,
    // which keeps low sun-lit horizons pale instead of over-reddened.
    float tMax = groundHit > 0.0 ? groundHit : min(raySphereFar(origin, dir, kAtmosphere), 180e3);
    float mie = kMie * haze;

    const int kSteps = 12;
    const int kLightSteps = 4;
    float seg = tMax / kSteps;
    float odR = 0.0, odM = 0.0;
    float3 sumR = 0.0, sumM = 0.0;
    [loop] for (int i = 0; i < kSteps; ++i) {
        float3 p = origin + dir * (seg * (i + 0.5));
        float h = length(p) - kEarth;
        float hr = exp(-h / kHr) * seg;
        float hm = exp(-h / kHm) * seg;
        odR += hr;
        odM += hm;
        // Optical depth towards the sun (skip if the planet is in the way).
        float tl = raySphereFar(p, sunDir, kAtmosphere);
        if (raySphereNear(p, sunDir, kEarth) > 0.0) continue;
        float segL = tl / kLightSteps;
        float odRL = 0.0, odML = 0.0;
        [loop] for (int j = 0; j < kLightSteps; ++j) {
            float hl = length(p + sunDir * (segL * (j + 0.5))) - kEarth;
            odRL += exp(-hl / kHr) * segL;
            odML += exp(-hl / kHm) * segL;
        }
        float3 tau = kRayleigh * (odR + odRL) + mie * 1.1 * (odM + odML);
        float3 att = exp(-tau);
        sumR += att * hr;
        sumM += att * hm;
    }
    viewTransmittance = exp(-(kRayleigh * odR + mie * 1.1 * odM));

    float mu = dot(dir, sunDir);
    float phaseR = 3.0 / (16.0 * PI) * (1.0 + mu * mu);
    const float g = 0.76;
    float phaseM = 3.0 / (8.0 * PI) * ((1.0 - g * g) * (1.0 + mu * mu)) /
                   ((2.0 + g * g) * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5));
    float3 inscatter = sumR * kRayleigh * phaseR + sumM * mie * phaseM;
    // Light that is scattered only once turns green where its yellow meets the blue, low over the horizon. In the air
    // ozone takes that green out, and blue that was scattered twice covers it.
    if (CloudParams.x > 0.0) inscatter.g = lerp(inscatter.g, min(inscatter.g, 0.5 * (inscatter.r + inscatter.b)), 0.8);

    // Ground below the horizon: lit by the sun through the atmosphere, plus some sky light.
    if (groundHit > 0.0) {
        float3 n = normalize(origin + dir * groundHit);
        float sunOnGround = saturate(dot(n, sunDir));
        inscatter += viewTransmittance * GroundColor.rgb * INV_PI * (sunOnGround * 0.8 + 0.08);
        viewTransmittance = 0.0;
    }
    return inscatter;
}

// Sky colour in a direction (clouds included), without the sun disk and before SkyParams.y (intensity).
float3 skyWithoutSun(float3 dir, float3 sunDir, float3 sunLight, out float3 viewT) {
    float3 sky = atmosphere(dir, sunDir, SkyParams.z, viewT) * sunLight * 24.0;
    // Far ground fades into the haze at the horizon instead of ending on a hard band.
    if (dir.y < 0.0) {
        float3 horizonDir = normalize(float3(dir.x, 0.002, dir.z));
        float3 horizonT;
        float3 horizon = atmosphere(horizonDir, sunDir, SkyParams.z, horizonT) * sunLight * 24.0;
        sky = lerp(horizon, sky, smoothstep(0.0, 0.12, -dir.y));
    }
    if (CloudParams.x > 0.0) sky = cloudsOver(sky, dir, sunDir, sunLight, viewT);
    return sky;
}

#endif
