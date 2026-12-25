// A drifting layer of cloud high over the ground, seen in the sky (atmosphere.hlsli) and as soft
// shadows on the sunlight (cloudShadow). Both start from the same field, so the shadow on the ground
// belongs to the cloud above it. All of it is off while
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

// --- The layer as it is seen ---------------------------------------------------------------------
// Marched through as a volume (skymap.frag.hlsl, a few texels a frame), so that its underside hangs in
// lumps, near ones hide far ones, and the light finds the thin places.

static const float kCloudDeep = 620.0;       // m from its base to the top of the thickest cloud
static const float kCloudBend = 1.6e-6;      // 1 / m: how the layer curves down to the horizon
static const float kCloudLump = 1900.0;      // m, one repeat of the volume noise (four lumps across)
static const float kCloudFine = 460.0;       // m, one repeat of the small billows
static const float kCloudShred = 145.0;      // m, one repeat of the shreds at its edges
#ifndef CLOUD_STEPS
#define CLOUD_STEPS 44
#endif

// r: big lumps, g: billows, b: fine billows, all about a half. lod: in texels of the texture, doubling.
#ifdef CLOUD_NOISE
float3 cloudVolume(float3 q, float lod) { return CloudNoise.SampleLevel(CloudNoiseSampler, q, max(lod, 0.0)).rgb; }
static const float kCloudTexels = 64.0;      // Renderer::kCloudNoiseSize
#else
float3 cloudVolume(float3 q, float lod) {    // ray tracing: no texture there, and a small map
    float n = valueNoise(q * 4.0) * 0.65 + valueNoise(q * 9.1 + 5.3) * 0.35;
    return float3(n, valueNoise(q * 8.0 + 1.7), 0.5);
}
static const float kCloudTexels = 64.0;
#endif

// How closed the layer is over a point: below 0 a gap, 1 thick. Towards the horizon it can end, so that
// light comes in under it: distance is metres along the ground from the eye.
float cloudClosed(float2 xz, float distance, float footprint) {
    float n = cloudFbm(xz * CloudDrift.z, 3, footprint * CloudDrift.z);
    float closed = (n - lerp(0.70, 0.17, CloudParams.x)) / 0.36;
    if (SkyLight.z > 0.0) {
        float ends = kCloudHeight / SkyLight.z;
        closed -= SkyLight.w * smoothstep(0.45, 1.5, distance / ends);
    }
    return closed;
}

// Water in the air at a point, 0..1. high: 0 at the layer's base, 1 at the top of the thickest cloud.
// grain: the billows there, about a half.
float cloudWater(float3 p, float high, float closed, float lod, bool fine, out float grain) {
    grain = 0.5;
    float c = saturate(closed);
    float3 n = cloudVolume(p / kCloudLump, lod);
    high += (n.g - 0.5) * 0.34;  // the base hangs in lumps
    // A bank of cloud stays whole up to its edge, and only there it is torn: no lone tufts in the gaps.
    float body = smoothstep(0.0, 0.30, c) * (0.72 + 0.28 * c);
    float top = 0.26 + 0.74 * c;
    body *= smoothstep(0.0, 0.16, high) * (1.0 - smoothstep(top - 0.30, top, high));
    float d = saturate((n.r * 1.15 - (1.0 - body)) / max(body, 0.05));
    if (fine && d > 0.0) {
        float3 f = cloudVolume(p / kCloudFine + (n.gbr - 0.5) * 0.35, lod + 2.0);
        // Smaller shreds, drawn out along the layer: what makes it look large and far away.
        float3 g = cloudVolume(p * float3(1.0, 1.9, 1.0) / kCloudShred + (f.gbr - 0.5) * 0.5, lod + 3.7);
        float torn = 0.34 * f.r + 0.26 * f.g + 0.14 * f.b + 0.16 * g.r + 0.10 * g.g;
        grain = torn;
        d = saturate((d - torn * (1.0 - d) * 1.05) * 1.35);
    }
    return d;
}

// The haze that the ground, the layer and everything far away end in: cool, and warm towards the sun.
float3 hazeBase(float3 dir) {
    float3 haze = FogColor.rgb;
    if (FogSun.w > 0.0) {
        float towards = saturate(dot(normalize(float3(dir.x, 0.0, dir.z) + 1e-5), normalize(float3(SunDirection.x, 0.0, SunDirection.z) + 1e-5)) * 0.5 + 0.5);
        haze = lerp(haze, FogSun.rgb, pow(towards, FogSun.w));
    }
    return haze;
}

// Sunbeams: the light that the gaps let through, seen in the haze under the layer. What one point of the air gets is
// the same shadow that lies on the ground there, so a beam ends in a bright patch. Towards the sun they fan out.
float3 cloudBeams(float3 dir, float3 sunDir, float3 sunLight, float below) {
    if (SunColor.w <= 0.0 || CloudParams.x <= 0.0) return 0.0;
    float far = min(below, 7000.0), sum = 0.0, all = 0.0;
    const int steps = (int)clamp(ceil(far / 290.0), 6.0, 24.0);  // as fine as the smallest of its gaps
    [loop] for (int i = 0; i < steps; ++i) {
        float t = far * (i + 0.5) / steps;
        float3 p = float3(CameraPos.x, 0.0, CameraPos.z) + dir * t;
        float2 xz = p.xz + sunDir.xz * ((kCloudHeight - p.y) / max(sunDir.y, 0.1));
        float air = exp(-t * 1.1e-4 - p.y * 1.0e-3);  // most of it lies low
        sum += air * (1.0 - cloudThickness(cloudFbm(cloudPoint(xz), 3, 0.0)));
        all += air;
    }
    float towards = saturate(dot(dir, sunDir));
    float phase = 0.03 + 0.26 * pow(towards, 8.0) + 0.35 * pow(towards, 60.0);
    float lit = sum / max(all, 1e-4);
    return sunLight * (phase * lit * lit * SunColor.w * smoothstep(0.0, 2500.0, far));
}

// Lays the clouds over the sky in a direction. sunLight: as skyWithoutSun. viewT: what the sun's disk is dimmed by.
float3 cloudsOver(float3 sky, float3 dir, float3 sunDir, float3 sunLight, inout float3 viewT) {
    float3 haze = hazeBase(dir);
    float whole = saturate(CloudParams.x * 4.0);  // the first bit of cover fades it all in
    float up = max(dir.y, 0.0);
    if (dir.y <= 0.0) {
        viewT *= 1.0 - whole;
        return lerp(sky, haze, whole * (1.0 - smoothstep(0.0, 0.12, -dir.y)));
    }
    float towards = saturate(dot(dir, sunDir));
    float air = exp(-up * CloudDrift.w);  // share of what is seen there that is haze

    // The gaps: the sky, milky from thin cloud high above that is drawn out into streaks.
    float texel = 4.0 * RenderSize.w;  // radians, in the sky map
    float th = 2.0 * 5200.0 / (up + sqrt(up * up + 4.0 * 5200.0 * kCloudBend));
    float2 hp = (CameraPos.xz + dir.xz * th + CloudDrift.xy * 1.6) / 5200.0;
    float veil = cloudFbm(mul(kCloudTurn, hp) * float2(0.55, 1.7) + 91.3, 5, th * texel / 5200.0);
    veil = smoothstep(0.30, 0.72, veil);
    float3 milk = CloudColor.rgb * (1.30 + 0.5 * veil) + sunLight * (0.10 + 0.22 * pow(towards, 14.0)) * veil;
    sky *= float3(1.02, 0.93, 1.0);  // one bounce of light makes a low sun's blue too green
    float3 behind = lerp(sky, milk, saturate(0.25 + 0.65 * veil) * saturate(CloudParams.x * 1.4));
    // Round the sun the thin cloud is what shines, in streaks, and not one white hole.
    behind *= lerp(1.0, 0.22 + 0.42 * veil, pow(towards, 9.0) * saturate(CloudParams.x * 1.4));
    float3 open = viewT * lerp(1.0, 0.35, veil * saturate(CloudParams.x * 1.4));

    // Through the layer.
    const float r2 = 4.0 * kCloudBend;
    float t0 = 2.0 * kCloudHeight / (up + sqrt(up * up + r2 * kCloudHeight));
    float t1 = 2.0 * (kCloudHeight + kCloudDeep) / (up + sqrt(up * up + r2 * (kCloudHeight + kCloudDeep)));
    float dt = min(t1 - t0, 5200.0) / CLOUD_STEPS;
    float thick = lerp(0.006, 0.020, CloudParams.y);  // extinction per metre of full cloud
    float2 drift = CameraPos.xz + CloudDrift.xy;
    float3 light = 0.0;
    float through = 1.0;
    // Droplets throw light forwards: thin cloud glows round the sun, and lights up a little everywhere.
    float ahead = 0.26 + 0.16 * pow(saturate(-dot(dir, sunDir)), 2.0) + 0.55 * pow(towards, 8.0) + 1.7 * pow(towards, 160.0);
    // The layer is thinner where the sun is, so that it mostly finds a gap to break through and is seldom just a pale spot.
    float thin = 0.42 * pow(towards, 160.0) * saturate(SunColor.w * 4.0);
    // Steps grow with the distance; a fixed half step in, because nothing averages noise in this map.
    [loop] for (int i = 0; i < CLOUD_STEPS; ++i) {
        float t = t0 + dt * (i + 0.5);
        float high = (dir.y * t + kCloudBend * t * t * (1.0 - dir.y * dir.y) - kCloudHeight) / kCloudDeep;
        float2 xz = dir.xz * t;
        float footprint = max(t * texel, dt * 0.35);
        float closed = cloudClosed(xz + drift, length(xz), footprint) - thin;
        if (closed <= 0.0) continue;
        float3 p = float3(xz.x + drift.x, high * kCloudDeep * 1.5, xz.y + drift.y);
        float lod = log2(footprint * kCloudTexels / kCloudLump);
        float grain, unused;
        float d = cloudWater(p, high, closed, lod, true, grain);
        if (d <= 0.004) continue;
        // Optical depth towards the sun: two looks, and what the layer has on average beyond them.
        float3 q = p + float3(sunDir.x, sunDir.y * 1.5, sunDir.z) * 90.0;
        float d1 = cloudWater(q, high + sunDir.y * 90.0 / kCloudDeep, closed, lod + 0.7, false, unused);
        q += float3(sunDir.x, sunDir.y * 1.5, sunDir.z) * 210.0;
        float d2 = cloudWater(q, high + sunDir.y * 300.0 / kCloudDeep, closed, lod + 1.2, false, unused);
        float top = 0.30 + 0.70 * saturate(closed);
        float over = max(top - high, 0.0) * kCloudDeep * saturate(closed) * 0.55;  // metres of cloud straight above
        float toSun = (d * 40.0 + d1 * 130.0 + d2 * 190.0 + max(over - 200.0, 0.0) * 0.8) * thick;
        float sunIn = 0.70 * exp(-toSun) + 0.22 * exp(-toSun * 0.35) + 0.08 * exp(-toSun * 0.12);  // light that has bounced gets further
        float skyIn = 0.22 + 0.78 * exp(-(over * 0.7 + d * 60.0) * thick * 0.42);
        float3 shade = lerp(float3(0.80, 0.94, 1.10), float3(1.0, 1.0, 1.0), skyIn);  // what is left deep inside is blue
        float3 s = CloudColor.rgb * skyIn * shade + sunLight * sunIn * ahead;
        s *= clamp(1.0 + 2.6 * (0.46 - grain), 0.55, 1.5);  // the underside is billows, not one smooth sheet
        s = lerp(s, haze, 1.0 - exp(-t * 1.2e-5));
        float pass = exp(-d * thick * dt);
        light += s * (through * (1.0 - pass));
        through *= pass;
        if (through < 0.01) { through = 0.0; break; }
    }
    float3 result = light + behind * through + cloudBeams(dir, sunDir, sunLight, t0);
    viewT = lerp(viewT, open * through * through, whole);
    return lerp(sky, lerp(result, haze, air), whole);
}

#endif
