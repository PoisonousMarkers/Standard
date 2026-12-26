// Volumetric fog, half resolution: ray-march from the camera to the scene, gathering
// light scattered by the fog (Henyey-Greenstein phase, shadowed => light shafts) and the
// ambient fog colour. Output: rgb in-scattered light, a transmittance. Jittered per pixel
// and per frame; TAA cleans up the noise.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURECUBEARRAY(ShadowMaps, 1);
SD_TEXTURE2DARRAY(SunShadow, 2);
#include "sun.hlsli"
SD_TEXTURE2D(SkyMap, 3);
SD_TEXTURE3D(RoomLight, 4);
#include "skymap.hlsli"
#include "rooms.hlsli"
#include "haze.hlsli"

float phaseHG(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * PI * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5));
}

float fogDensity(float3 p, float distFromCamera) {
    float d = FogColor.w;
    // Fog starts at fogStart (soft edge), like the classic fog.
    d *= smoothstep(FogParams.x * 0.5, FogParams.x + 0.5, distFromCamera);
    if (FogParams2.y > 0.0) d *= exp(-max(p.y - FogParams2.z, 0.0) * FogParams2.y);
    if (FogNoise.w > 0.0) {
        float3 q = p * Options3.y - FogNoise.xyz;
        float n = valueNoise(q) * 0.65 + valueNoise(q * 2.13 + 7.1) * 0.35;
        d *= lerp(1.0, saturate(n * 2.0 - 0.2) * 1.4, FogNoise.w);
    }
    return d;
}

static const float kRoomHaze = 0.0036;     // per metre: dust and damp that hang in a room
static const float kGlowMetres = 160.0;  // how far out lamps and sunbeams are looked for in haze that has the sky's colour

// The lamps whose light this ray meets at all, a bit for each: every step would else ask all of them again.
// reach: from where to where on the ray their light goes. haze: the most there is of it, per metre; lamps
// that it can't show are left out.
uint lampsOnTheWay(float3 origin, float3 dir, float far, int count, float haze, out float2 reach) {
    uint met = 0u;
    reach = float2(far, 0.0);
    [loop] for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
        if (i >= count) break;
        if (Lights[i].params.z <= 0.0) continue;
        float3 centre = Lights[i].positionRadius.xyz;
        float radius = Lights[i].positionRadius.w;
        float c = Lights[i].directionCos.w;  // the smallest ball around the cone of a spot; of the rest, all of it
        if (c > 0.0) {
            float s = sqrt(saturate(1.0 - c * c));
            float along = c > 0.70710678 ? radius / (2.0 * c) : radius * c;
            centre += Lights[i].directionCos.xyz * along;
            radius = c > 0.70710678 ? along : radius * s;
        }
        float3 off = centre - origin;
        float nearest = dot(off, dir);
        off -= dir * clamp(nearest, 0.0, far);
        float left = radius * radius * 1.001 + 1e-3 - dot(off, off);
        if (left > 0.0) {
            float3 past = Lights[i].positionRadius.xyz - origin;
            past -= dir * clamp(dot(past, dir), 0.0, far);
            float3 colour = Lights[i].colorIntensity.rgb;
            float most = max(colour.r, max(colour.g, colour.b)) * Lights[i].colorIntensity.a * PI * Lights[i].params.z * FogParams2.w *
                         lightFalloff(max(length(past), 0.45), Lights[i].positionRadius.w, Ambient.w) * phaseHG(1.0, FogParams2.x);
            if (haze > 0.0 && most * haze * 2.0 * sqrt(left) < 0.002) continue;
            met |= 1u << (uint)i;
            reach = float2(min(reach.x, nearest - sqrt(left)), max(reach.y, nearest + sqrt(left)));
        }
    }
    return met;
}

float4 main(PSInput input) : SV_Target0 {
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r;
    float3 target = worldFromDepth(input.uv, min(depth, 0.999999), InvViewProj);
    float3 origin = CameraPos.xyz;
    float3 ray = target - origin;
    float sceneDist = length(ray);
    float3 dir = ray / max(sceneDist, 1e-4);
    float maxDist = max(FogParams.y * 1.6, FogParams.x + 4.0 / max(FogColor.w, 1e-3));
    // With a sky, its own model already includes the atmosphere: fog only the first stretch.
    if (SkyParams.x > 0.5) maxDist = min(maxDist, max(FogParams.y, 50.0));
    const bool ofSky = SkyLight.y > 0.5;
    if (ofSky) maxDist = kGlowMetres;
    float marchDist = depth >= 1.0 ? maxDist : min(sceneDist, maxDist);

    int steps = (int)Options2.w;
    float noise = ign(input.position.xy, frameIndex());
    float g = FogParams2.x;
    int lightCount = (int)FogParams.w;
    bool shafts = Options3.z > 0.5;

    float3 scatter = 0.0;
    float transmittance = 1.0;
    float prevT = 0.0;
    // The room with most of the way in it: the air there has its own haze, lit by what daylight gets in.
    float roomFrom = 0.0, roomTo = 0.0;
    if (ofSky) {
        int rooms = (int)RoomParams.x;
        float3 inv = 1.0 / float3(abs(dir.x) > 1e-5 ? dir.x : 1e-5, abs(dir.y) > 1e-5 ? dir.y : 1e-5, abs(dir.z) > 1e-5 ? dir.z : 1e-5);
        [loop] for (int ri = 0; ri < MAX_DARK_ROOMS; ++ri) {
            if (ri >= rooms) break;
            float3 a = (RoomMin[ri].xyz - origin) * inv, b = (RoomMax[ri].xyz - origin) * inv;
            float3 lo = min(a, b), hi = max(a, b);
            float from = max(max(lo.x, max(lo.y, lo.z)), 0.0), to = min(min(hi.x, min(hi.y, hi.z)), sceneDist);
            if (to - from > roomTo - roomFrom) { roomFrom = from; roomTo = to; }
        }
    }
    const bool noRoom = roomTo <= roomFrom;
    const bool even = ofSky && FogNoise.w <= 0.0;  // haze whose amount is known without a step (haze.hlsli)
    float begins = ofSky && noRoom ? FogParams.x * 0.5 : 0.0;  // m, before which there is no haze at all
    if (even && marchDist <= begins) marchDist = 0.0;
    float3 roomSky = roomTo > roomFrom ? SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb : float3(0.0, 0.0, 0.0);
    float plain = 0.0, wisps = 0.0;  // of the haze on the way: even, and as its wisps make it
    // Cloud shadows change slowly along the ray: its two ends are enough.
    float cloudNear = cloudShadow(origin), cloudFar = cloudShadow(origin + dir * marchDist);
    float2 lampReach;
    const uint lamps = lampsOnTheWay(origin, dir, marchDist, lightCount, ofSky ? FogColor.w * 1.4 + (noRoom ? 0.0 : kRoomHaze) : 0.0, lampReach);
    float3 sunbeam = SunDirection.w > 0.5 ? SunColor.rgb * (phaseHG(dot(dir, SunDirection.xyz), g) * SunColor.w * FogParams2.w) : float3(0.0, 0.0, 0.0);
    bool beams = SunDirection.w > 0.5 && SunColor.w > 0.0;
    // Steps are for what differs on the way: rooms, lamps, wisps, and shadows in the sunbeams. The rest of the way in
    // even haze is all sun, and has its light at once.
    if (ofSky) steps = min(steps, (int)(10.0 + marchDist * 0.5));  // within a room they'd be closer than any light needs
    int first = 0, last = steps;
    bool stepBeams = beams;
    if (ofSky) {
        float strongest = max(sunbeam.r, max(sunbeam.g, sunbeam.b)) * max(cloudNear, cloudFar);
        beams = beams && strongest * FogColor.w * max(marchDist - begins, 0.0) > 0.0005 || beams && !noRoom;
        float shadowEnd = CascadeSplits[max((int)SunParams.x - 1, 0)] / max(-mul((float3x3)View, dir).z, 0.2);
        // Shadows that take less than this out of the haze can't be seen.
        float shaded = strongest * (1.0 - hazeLeft(origin, dir, min(shadowEnd, marchDist)));
        stepBeams = beams && (!even || !noRoom || (shafts && shaded > 0.003));
        if (even) {
            float2 way = float2(marchDist, 0.0);
            if (lamps != 0u) way = lampReach;
            if (!noRoom) way = float2(min(way.x, roomFrom), max(way.y, roomTo));
            else if (stepBeams) way = float2(min(way.x, begins), max(way.y, shadowEnd));
            way = saturate(way / max(marchDist, 1e-3));
            first = (int)(steps * sqrt(way.x));
            last = way.y > way.x ? min((int)ceil(steps * sqrt(way.y)) + 1, steps) : 0;
            if (last <= first) first = last = 0;
        }
    }
    float2 stepped = float2(0.0, 0.0);
    if (first > 0) stepped.x = marchDist * (first - 1 + noise) * (first - 1 + noise) / (steps * steps);
    if (last > first) stepped.y = marchDist * (last - 1 + noise) * (last - 1 + noise) / (steps * steps);
    prevT = stepped.x;
    if (even && beams) {
        float before = stepBeams ? hazeLeft(origin, dir, stepped.x) : 1.0, after = stepBeams ? hazeLeft(origin, dir, stepped.y) : 1.0;
        scatter += sunbeam * cloudNear * (1.0 - before);
        scatter += sunbeam * lerp(cloudNear, cloudFar, 0.5) * max(after - hazeLeft(origin, dir, marchDist), 0.0);
    }
    [loop] for (int i = first; i < last; ++i) {
        // Denser samples near the camera, where detail matters.
        float u = (i + noise) / steps;
        float t = marchDist * u * u;
        float dt = t - prevT;
        float tMid = (t + prevT) * 0.5;
        prevT = t;
        if (dt <= 0.0) continue;
        float3 p = origin + dir * tMid;
        float sigma = fogDensity(p, tMid);
        bool inRoom = tMid > roomFrom && tMid < roomTo;
        if (inRoom) sigma += kRoomHaze;
        if (sigma <= 1e-5) continue;
        if (ofSky && FogNoise.w > 0.0) {
            if (inRoom) sigma -= kRoomHaze;
            plain += dt;
            wisps += dt * sigma / max(FogColor.w * exp(-max(p.y - FogParams2.z, 0.0) * FogParams2.y), 1e-6);
            if (inRoom) sigma += kRoomHaze;
        }

        float3 inscatter = ofSky ? float3(0.0, 0.0, 0.0) : FogColor.rgb;  // ambient: the fog's own colour
        if (inRoom) inscatter += roomSky * roomDay(p).amount;
        uint ahead = lamps;
        [loop] while (ahead != 0u) {
            Light light = Lights[firstbitlow(ahead)];
            ahead &= ahead - 1u;
            float vol = light.params.z;
            float3 toLight = light.positionRadius.xyz - p;
            float dist = length(toLight);
            if (dist >= light.positionRadius.w) continue;
            float3 l = toLight / max(dist, 1e-4);
            // Clamp the distance: the fog right at a bulb would otherwise glow without bound.
            float atten = lightFalloff(max(dist, 0.45), light.positionRadius.w, Ambient.w) * spotFactor(light, l);
            if (atten <= 0.0) continue;
            float shadow = shafts ? sampleShadow(light, p, 0.0, 0.0, 1) : 1.0;
            float3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * PI * atten;
            inscatter += radiance * phaseHG(dot(dir, l), g) * shadow * vol * FogParams2.w;
        }

        if (stepBeams) {
            float shadow = shafts ? sampleSunShadow(p, 0.0, 0.0, 1) : 1.0;
            inscatter += sunbeam * shadow * lerp(cloudNear, cloudFar, tMid / max(marchDist, 1e-3));
        }

        // Energy-conserving integration over the step (Hillaire 2015).
        float stepT = exp(-sigma * dt);
        scatter += transmittance * inscatter * (1.0 - stepT);
        transmittance *= stepT;
        if (transmittance < 0.003) { transmittance = 0.0; break; }
    }
    if (ofSky) {
        // What is far takes the colour of the sky behind it. The sky itself has its haze already.
        if (depth >= 1.0) return float4(scatter, 1.0);
        float left = hazeLeft(origin, dir, sceneDist);
        if (plain > 0.0) left = pow(left, wisps / plain);
        float inRooms = roomTo > roomFrom ? (roomTo - roomFrom) / max(sceneDist, 1e-3) : 0.0;
        float dust = exp(-kRoomHaze * max(roomTo - roomFrom, 0.0));
        return float4(scatter + surfaceHaze(dir, left) * ((1.0 - left) * (1.0 - inRooms)), left * dust);
    }
    return float4(scatter, transmittance);
}
