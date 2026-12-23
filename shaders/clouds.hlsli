// A drifting layer of cloud: a flat sheet of noise high over the ground, seen in the sky
// (atmosphere.hlsli) and as soft shadows on the sunlight (cloudShadow). Both read the same
// field, so the shadow on the ground belongs to the cloud above it. All of it is off while
// CloudParams.x is 0. Include frame.hlsli first.
#ifndef SD_CLOUDS_HLSLI
#define SD_CLOUDS_HLSLI

static const float kCloudHeight = 900.0;  // metres over y = 0
static const float2x2 kCloudTurn = float2x2(0.8, 0.6, -0.6, 0.8);  // per octave, hides the noise's grid

float cloudHash(float2 p) {
    float3 q = frac(float3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

// Smooth 2D value noise in [0, 1].
float cloudNoise(float2 p) {
    float2 i = floor(p);
    float2 f = p - i;
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return lerp(lerp(cloudHash(i), cloudHash(i + float2(1, 0)), f.x),
                lerp(cloudHash(i + float2(0, 1)), cloudHash(i + float2(1, 1)), f.x), f.y);
}

// 0..1 around a half. footprint: how much of p one pixel covers; octaves too fine for it are
// left at their mean, or the far sky would flicker.
float cloudFbm(float2 p, int octaves, float footprint) {
    float sum = 0.0, total = 0.0, a = 0.5;
    [loop] for (int i = 0; i < octaves; ++i) {
        float keep = saturate(2.0 - footprint * 4.0);
        sum += a * (keep > 0.0 ? lerp(0.5, cloudNoise(p), keep) : 0.5);
        total += a;
        a *= 0.56;
        footprint *= 2.03;
        p = mul(kCloudTurn, p) * 2.03 + 17.7;
    }
    return sum / total;
}

// Noise to thickness, 0 (a gap) .. 1. More cover closes the gaps first and thickens after.
float cloudThickness(float n) {
    return smoothstep(0.0, 1.0, (n - lerp(0.70, 0.17, CloudParams.x)) / 0.36);
}

// Where a point on the layer lies in the noise.
float2 cloudPoint(float2 xz) { return (xz + CloudDrift.xy) * CloudDrift.z; }

// How much of the sunlight gets through the clouds to a point: 1 = all. Two noise samples.
float cloudShadow(float3 P) {
    if (CloudParams.w <= 0.0 || CloudParams.x <= 0.0) return 1.0;
    float3 l = SunDirection.xyz;
    float2 xz = P.xz + l.xz * ((kCloudHeight - P.y) / max(l.y, 0.1));
    return 1.0 - CloudParams.w * cloudThickness(cloudFbm(cloudPoint(xz), 2, 0.0));
}

// Lays the clouds over the sky in a direction above the horizon. sunLight: as skyWithoutSun.
// 13 noise samples. viewT: what the sun's disk is dimmed by.
float3 cloudsOver(float3 sky, float3 dir, float3 sunDir, float3 sunLight, inout float3 viewT) {
    float mu = dot(dir, sunDir);
    // Far away the layer and the ground both end in the same haze: what the fog looks like there.
    float3 haze = CloudColor.rgb;
    if (FogParams.z > 0.5) {
        const float g = FogParams2.x;
        float phase = (1.0 - g * g) / (4.0 * PI * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5));
        haze = FogColor.rgb + (FogParams.z > 1.5 ? SunColor.rgb * (phase * SunColor.w * FogParams2.w) : float3(0.0, 0.0, 0.0));
    }
    // Under a closing sky the blue overhead and the red of a low sun go: only the light stays.
    sky = lerp(sky, CloudColor.rgb * (luminance(sky) / max(luminance(CloudColor.rgb), 1e-3)), saturate(CloudParams.x * 1.15));
    viewT = lerp(viewT, luminance(viewT), saturate(CloudParams.x * 1.15));
    float up = max(dir.y, 0.0);
    float distant = exp(-up * CloudDrift.w);
    float whole = saturate(CloudParams.x * 4.0);  // the first bit of cover fades it all in
    if (up <= 0.0) {
        viewT *= 1.0 - whole;
        return lerp(sky, haze, whole * (1.0 - smoothstep(0.0, 0.12, -dir.y)));
    }

    float t = kCloudHeight / (up + 0.06);  // + a little: the layer curves down to the horizon
    float2 p = cloudPoint(CameraPos.xz + dir.xz * t);
    float footprint = t * t / kCloudHeight * 2.0 * RenderSize.w * CloudDrift.z;
    // Bent by a slow noise first: billows and streaks instead of round blobs.
    float2 bend = float2(cloudFbm(p * 0.8 + 3.1, 1, footprint), cloudFbm(p * 0.8 + 41.7, 1, footprint)) - 0.5;
    float2 q = p + bend * 0.8;
    float thick = cloudThickness(cloudFbm(q, 5, footprint));
    float2 toSun = sunDir.xz / max(length(sunDir.xz), 1e-3);
    float before = cloudThickness(cloudFbm(q + toSun * 0.16, 3, footprint));  // the cloud the sunlight has crossed to get here
    float veil = cloudFbm(p * float2(0.45, 1.1) + 91.3, 3, footprint * 1.1);  // a thin sheet above, in the gaps

    float depth = CloudParams.y * 7.0;
    float cover = 1.0 - exp(-thick * depth);
    float through = exp(-(before * 0.7 + thick * 0.3) * depth * 0.55);
    // Seen from below: thin cloud glows, thick cloud is dark underneath.
    float under = lerp(1.0, 0.46, CloudParams.y) + (1.0 - lerp(1.0, 0.46, CloudParams.y)) * exp(-thick * 2.2);
    float relief = 1.0 + (thick - before) * 0.7;  // sides turned to the sun are a little lighter
    float towards = saturate(mu);
    float glow = 0.10 + 0.55 * pow(towards, 6.0) + 2.2 * pow(towards, 60.0);
    float3 cloud = CloudColor.rgb * under * relief + sunLight * (through * glow);
    // The bright rim: thin edges in front of the sun.
    cloud += sunLight * (cover * (1.0 - cover) * 4.0 * pow(towards, 14.0) * 0.8);

    float3 gap = lerp(sky, CloudColor.rgb * 1.25 + sunLight * 0.5 * pow(towards, 8.0), saturate(CloudParams.x * 1.2) * smoothstep(0.2, 0.75, veil));
    float3 result = lerp(gap, cloud, cover);
    viewT *= lerp(1.0, exp(-thick * depth * 2.0) * (1.0 - 0.8 * smoothstep(0.2, 0.75, veil) * CloudParams.x), whole);
    return lerp(sky, lerp(result, haze, distant), whole);
}

#endif
