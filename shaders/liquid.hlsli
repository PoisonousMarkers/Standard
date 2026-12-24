// Shading shared by the two kinds of liquid: water volumes (water.frag.hlsl) and particle
// liquids (fluid_composite.frag.hlsl). A liquid pixel shows what is behind it, bent and
// tinted by how much liquid the light crossed, plus the liquid's own lit colour where it
// is murky, a Fresnel reflection (reflection probe, screen-space where possible), light
// highlights and foam.
#ifndef SD_LIQUID_HLSLI
#define SD_LIQUID_HLSLI
#include "frame.hlsli"
#include "liquid_look.hlsli"

SD_TEXTURE2D(SceneColor, 0);        // the lit scene behind the liquid (a copy)
SD_TEXTURE2D(SceneDepth, 1);        // device depth of that scene (a copy)
SD_TEXTURECUBE(EnvProbe, 2);
SD_TEXTURE2DARRAY(SunShadow, 3);
SD_TEXTURECUBEARRAY(ShadowMaps, 4);
SD_TEXTURE2D(PrevColor, 5);         // last frame's image, for screen-space reflections
#include "sun.hlsli"
#ifdef LIQUID_SKY  // the includer declares SkyMap and RoomLight: under a live sky it lights and mirrors, not the probe
#include "skymap.hlsli"
#include "rooms.hlsli"

float3 liquidSkyLight(float3 P, float3 N) {
    float3 light = SkyMap.SampleLevel(SkyMapSampler, skyMapUv(N), SkyMapParams.y).rgb;
    if (RoomParams.x <= 0.0) return light;
    RoomDay day = roomDay(P + float3(0.0, 0.5, 0.0));
    float3 up = SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb;
    return lerp(light, up * roomOnto(day, N), day.inside);
}
float3 liquidSkySeen(float3 P, float3 R, float lod) {
    float3 seen = SKY_MAP(R, lod).rgb;
    if (RoomParams.x <= 0.0) return seen;
    RoomDay day = roomDay(P + float3(0.0, 0.5, 0.0));
    float3 up = SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb;
    return lerp(seen, up * roomSeen(day, R), day.inside);
}
#endif

struct LiquidHit {
    float3 P;          // world position of the surface
    float3 N;          // surface normal, towards the viewer's side
    float3 V;          // towards the camera
    float2 uv;         // screen
    float viewDepth;   // linear depth of the surface
    float thickness;   // metres of liquid behind the surface along the ray; < 0: down to the scene behind
    float maxThickness; // upper limit of that path (a volume's bed)
    float foam;        // 0..1 white water
    float noise;
    float3 rest;       // the normal that bends nothing: up on large water, 0 to count the whole tilt
};

float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * d * d + 1e-7);
}
float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}
float2 envBRDFApprox(float roughness, float NoV) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// Reflection probe with the room-box parallax correction (as mesh.frag.hlsl).
float3 liquidProbe(float3 P, float3 R, float lod) {
    float3 dir = R;
    if (ProbeBoxMin.w > 0.5 && all(P >= ProbeBoxMin.xyz) && all(P <= ProbeBoxMax.xyz)) {
        float3 safeR = R;
        if (abs(safeR.x) < 1e-5) safeR.x = 1e-5;
        if (abs(safeR.y) < 1e-5) safeR.y = 1e-5;
        if (abs(safeR.z) < 1e-5) safeR.z = 1e-5;
        float3 tFar = max((ProbeBoxMax.xyz - P) / safeR, (ProbeBoxMin.xyz - P) / safeR);
        dir = P + R * min(min(tFar.x, tFar.y), tFar.z) - Probe.xyz;
    }
    return EnvProbe.SampleLevel(EnvProbeSampler, dir, lod).rgb;
}

// Screen-space reflection: march the depth buffer, read last frame's image.
float3 liquidSsr(float3 P, float3 R, float roughness, float noise, out float confidence) {
    confidence = 0.0;
    float steps = max(Options.w, 8.0);
    float maxDist = 14.0;
    float3 prevRay = P;
    float2 hitUv = 0.0;
    bool hit = false;
    [loop] for (float i = 0.0; i < steps; i += 1.0) {
        float t = (i + noise) / steps;
        float dist = maxDist * t * t + 0.03;
        float3 ray = P + R * dist;
        float3 proj = projectToUv(ray, ViewProj);
        if (any(proj.xy < 0.0) || any(proj.xy > 1.0) || proj.z <= 0.0 || proj.z >= 1.0) break;
        float sceneZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy, 0).r);
        float diff = linearDepth(proj.z) - sceneZ;
        if (diff > 0.0 && diff < 0.15 + dist * 0.08) {
            float3 a = prevRay, b = ray;
            [unroll] for (int k = 0; k < 4; ++k) {
                float3 m = (a + b) * 0.5;
                float3 mp = projectToUv(m, ViewProj);
                float mz = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, mp.xy, 0).r);
                if (linearDepth(mp.z) > mz) b = m; else a = m;
            }
            hitUv = projectToUv(b, ViewProj).xy;
            hit = true;
            break;
        }
        prevRay = ray;
    }
    if (!hit) return 0.0;
    float3 hitWorld = worldFromDepth(hitUv, SceneDepth.SampleLevel(SceneDepthSampler, hitUv, 0).r, InvViewProj);
    float2 prevUv = projectToUv(hitWorld, PrevViewProj).xy;
    if (any(prevUv < 0.0) || any(prevUv > 1.0) || Temporal.x < 0.5) return 0.0;
    float2 edge = saturate(min(hitUv, 1.0 - hitUv) * 8.0);
    confidence = edge.x * edge.y * saturate(1.0 - (roughness - 0.25) / 0.35);
    return min(PrevColor.SampleLevel(PrevColorSampler, prevUv, 0).rgb, 64.0);
}

// Light arriving at the liquid from all around (its own colour is lit by this), and the
// mirror highlights of the sun and the lights in `specular`.
float3 liquidLight(float3 P, float3 N, float3 V, float roughness, float noise, out float3 specular) {
    specular = 0.0;
    float a = max(roughness * roughness, 0.002);
    float NoV = max(dot(N, V), 1e-3);
    float3 light = Ambient.rgb * (0.8 + 0.2 * N.y);
    if (Probe.w > 0.0) light += liquidProbe(P, N, Probe.w) * ProbeParams.y;
#ifdef LIQUID_SKY
    if (SkyLight.x > 0.0) light = lerp(light, liquidSkyLight(P, N), SkyLight.x);
#endif

    if (SunDirection.w > 0.5) {
        float3 L = SunDirection.xyz;
        float shadow = sampleSunShadow(P, N, noise, 8) * cloudShadow(P);
        if (shadow > 0.0) {
            // Light gets into a liquid from the side too: wrap it half way round.
            float wrap = saturate(dot(N, L) * 0.6 + 0.4);
            light += SunColor.rgb * INV_PI * wrap * shadow;
            float NoL = dot(N, L);
            if (NoL > 0.0) {
                float3 H = normalize(L + V);
                float aLight = saturate(a + SunParams.z * 0.5);
                float F = 0.02 + 0.98 * pow5(1.0 - saturate(dot(V, H)));
                float D = D_GGX(saturate(dot(N, H)), aLight) * pow2(a / max(aLight, 1e-4));
                // Clamped: an HDR sun on a mirror-smooth wave would otherwise sparkle as fireflies.
                specular += min(D * V_SmithGGXCorrelated(NoV, NoL, a) * F, 40.0) * SunColor.rgb * shadow * NoL;
            }
        }
    }

    int count = (int)FogParams.w;
    [loop] for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
        if (i >= count) break;
        Light l = Lights[i];
        float3 toLight = l.positionRadius.xyz - P;
        float dist = length(toLight);
        if (dist >= l.positionRadius.w) continue;
        float3 L = toLight / max(dist, 1e-4);
        float atten = lightFalloff(dist, l.positionRadius.w, Ambient.w) * spotFactor(l, L);
        if (atten <= 0.0) continue;
        float shadow = sampleShadow(l, P, N, noise, 4);
        if (shadow <= 0.0) continue;
        float3 radiance = l.colorIntensity.rgb * l.colorIntensity.a * PI * atten * shadow;
        light += radiance * INV_PI * saturate(dot(N, L) * 0.6 + 0.4);
        float NoL = dot(N, L);
        if (NoL > 0.0) {
            float3 H = normalize(L + V);
            float aLight = saturate(a + l.params.w / (2.0 * max(dist, 0.05)));
            float F = 0.02 + 0.98 * pow5(1.0 - saturate(dot(V, H)));
            float D = D_GGX(saturate(dot(N, H)), aLight) * pow2(a / max(aLight, 1e-4));
            specular += min(D * V_SmithGGXCorrelated(NoV, NoL, a) * F, 40.0) * radiance * NoL;
        }
    }
    return light;
}

// The colour of a liquid pixel (linear HDR).
float3 shadeLiquid(LiquidLook look, LiquidHit h) {
    float3 tint = max(look.tint.rgb, 0.002);
    float tintDistance = max(look.tint.a, 0.01);
    float opacity = saturate(look.params.x);
    float roughness = clamp(look.params.y, 0.02, 1.0);
    float3 N = h.N, V = h.V;
    float NoV = max(dot(N, V), 1e-3);
    float rayScale = length(CameraPos.xyz - h.P) / max(h.viewDepth, 1e-3);  // ray metres per metre of depth

    // What is behind, seen where the liquid bends the view to. Thin liquid bends less,
    // and the shift shrinks with distance like everything else on screen.
    float sceneBehind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, h.uv, 0).r);
    float room = h.thickness >= 0.0 ? h.thickness : (sceneBehind - h.viewDepth) * rayScale;
    float3 viewN = mul((float3x3)View, N - h.rest);
    float2 shift = viewN.xy * float2(1.0, -1.0) * (look.params.z * 0.07 * saturate(room * 3.0) * min(1.0, 2.5 / h.viewDepth));
    float2 uv = clamp(h.uv - shift, 0.002, 0.998);
    float behind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
    if (behind < h.viewDepth - 0.02) {  // that is in front of the liquid: do not smear it in
        uv = h.uv;
        behind = sceneBehind;
    }
    float3 background = SceneColor.SampleLevel(SceneColorSampler, uv, 0).rgb;

    float thickness = h.thickness >= 0.0 ? h.thickness : max(behind - h.viewDepth, 0.0) * rayScale;
    thickness = min(thickness, h.maxThickness);

    // Light crossing the liquid loses the colours the liquid does not have.
    float3 transmit = exp(log(tint) * (thickness / tintDistance));
    // Murky liquids cover what is behind with their own colour, deep ones more.
    float cover = 1.0 - (1.0 - opacity) * exp(-thickness * opacity * 8.0 / tintDistance);

    float3 specular;
    float3 light = liquidLight(h.P, N, V, roughness, h.noise, specular);
    // A wet surface is darker than a dry one, however thin the liquid on it.
    float wet = 1.0 - 0.2 * saturate(thickness * 25.0);
    float3 body = lerp(background * transmit * wet, tint * light, cover);

    // Mirror reflection, stronger at grazing angles.
    float2 ab = envBRDFApprox(roughness, NoV);
    float mirror = saturate(0.02 * ab.x + ab.y);
    float3 R = reflect(-V, N);
    float3 reflection = Ambient.rgb;
    if (Probe.w > 0.0) reflection = liquidProbe(h.P, R, roughness * Probe.w) * ProbeParams.x;
#ifdef LIQUID_SKY
    if (SkyLight.x > 0.0) reflection = lerp(reflection, liquidSkySeen(h.P, R, skyMapLod(roughness * roughness)), SkyLight.x);
#endif
    if (Options.y > 0.5 && roughness < 0.6) {
        float confidence;
        float3 ssr = liquidSsr(h.P + N * 0.02, R, roughness, h.noise, confidence);
        reflection = lerp(reflection, ssr, confidence);
    }
    // A film of liquid (a shore, the rim of a splash) mirrors less: no hard line where it ends.
    float film = saturate(thickness * 25.0);
    mirror *= film;
    float3 color = body * (1.0 - mirror) + reflection * mirror + specular * film;

    // Foam: white, lit from all around, hiding the liquid under it.
    color = lerp(color, 0.85 * light, saturate(h.foam));
    // A glowing liquid (lava) is hotter where there is more of it: thin runs and drops
    // are dimmer than the pool they fall into.
    float heat = saturate(thickness / (tintDistance * 4.0));
    float3 glow = look.emissive.rgb * (0.3 + 0.7 * heat);
    glow += dot(look.emissive.rgb, float3(0.3, 0.5, 0.2)) * float3(0.15, 0.3, 0.05) * (heat * heat);  // and whiter
    color += glow * saturate(cover + 0.15) * (0.6 + 0.4 * NoV);

    if (FogParams.z > 0.5 && FogParams.z < 1.5) {
        float dist = length(CameraPos.xyz - h.P);
        float t = exp(-FogColor.w * max(dist - FogParams.x, 0.0));
        color = color * t + FogColor.rgb * (1.0 - t);
    }
    return max(color, 0.0);
}

#endif
