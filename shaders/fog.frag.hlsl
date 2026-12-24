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
uint lampsOnTheWay(float3 origin, float3 dir, float far, int count) {
    uint met = 0u;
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
        off -= dir * clamp(dot(off, dir), 0.0, far);
        if (dot(off, off) < radius * radius * 1.001 + 1e-3) met |= 1u << (uint)i;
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
    float3 roomSky = roomTo > roomFrom ? SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb : float3(0.0, 0.0, 0.0);
    float plain = 0.0, wisps = 0.0;  // of the haze on the way: even, and as its wisps make it
    // Cloud shadows change slowly along the ray: its two ends are enough.
    float cloudNear = cloudShadow(origin), cloudFar = cloudShadow(origin + dir * marchDist);
    const uint lamps = lampsOnTheWay(origin, dir, marchDist, lightCount);
    [loop] for (int i = 0; i < steps; ++i) {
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

        if (SunDirection.w > 0.5 && SunColor.w > 0.0) {
            float shadow = shafts ? sampleSunShadow(p, 0.0, 0.0, 1) : 1.0;
            inscatter += SunColor.rgb * phaseHG(dot(dir, SunDirection.xyz), g) * shadow * lerp(cloudNear, cloudFar, tMid / max(marchDist, 1e-3)) * SunColor.w * FogParams2.w;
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
        return float4(scatter + SKY_HAZE(dir) * ((1.0 - left) * (1.0 - inRooms)), left * dust);
    }
    return float4(scatter, transmittance);
}
