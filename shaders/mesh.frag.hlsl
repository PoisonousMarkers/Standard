// Physically based forward lighting (metal/roughness, GGX), HDR output.
// Compiled twice: as the lit shader, and with PREPASS defined (prepass.frag.hlsl) to write
// normals + roughness + metallic for SSAO and SSR. Variants: PROBE (probe.frag.hlsl),
// TERRAIN (terrain*.frag.hlsl: the surface comes from terrain_surface.hlsli) and FOLIAGE
// (foliage*.frag.hlsl: grass, lit the same from both sides). GBUFFER (with PREPASS) also
// writes albedo, emission and motion: what ray tracing and DLSS work from.
#include "frame.hlsli"
#include "paint.hlsli"
#include "weather.hlsli"
// The depth/normal prepass has no frame constants (and SSAO no use for wet normals).
#if !defined(PREPASS) || defined(GBUFFER)
#define WEATHER 1
#endif

#ifdef TERRAIN
SD_TEXTURE2D(SplatMap0, 0);          // weights of layers 0-3
SD_TEXTURE2D(SplatMap1, 1);          // weights of layers 4-7
SD_TEXTURE2DARRAY(LayerAlbedo, 2);   // rgb albedo, a height
SD_TEXTURE2DARRAY(LayerNormal, 3);   // rgb tangent normal, a roughness
SD_TEXTURE2D(TerrainHeight, 4);      // r = height / height scale
#else
SD_TEXTURE2D(AlbedoMap, 0);
SD_TEXTURE2D(NormalMap, 1);
SD_TEXTURE2D(MetalRoughMap, 2);
SD_TEXTURE2D(OcclusionMap, 3);
SD_TEXTURE2D(EmissiveMap, 4);
#endif
// What stands on a terrain takes on its sand: the ground's height, in the passes that draw the picture.
#if !defined(TERRAIN) && !defined(FOLIAGE) && !defined(PROBE) && (!defined(PREPASS) || defined(GBUFFER))
#define SILTS 1
#ifdef PREPASS
SD_TEXTURE2D(StandHeight, 5);
#else
SD_TEXTURE2D(StandHeight, 15);
#endif
#endif
#if defined(PROBE)
// Reflection probe capture (probe.frag.hlsl): no screen-space inputs.
SD_TEXTURECUBEARRAY(ShadowMaps, 5);
SD_TEXTURECUBE(EnvProbe, 6);
SD_TEXTURE2DARRAY(SunShadow, 7);
SD_TEXTURE2D(SkyMap, 8);
SD_TEXTURE3D(RoomLight, 9);
#include "rooms.hlsli"
#include "sun.hlsli"
#include "skymap.hlsli"
#include "haze.hlsli"
#elif !defined(PREPASS)
SD_TEXTURE2D(SsaoTex, 5);
SD_TEXTURECUBEARRAY(ShadowMaps, 6);
SD_TEXTURE2D(SceneDepth, 7);
SD_TEXTURE2D(PrevColor, 8);
SD_TEXTURECUBE(EnvProbe, 9);
SD_TEXTURE2DARRAY(SunShadow, 10);
// Baked lighting (render/BakedLighting.h): local reflection probes and light probe volumes.
SD_TEXTURECUBEARRAY(BakedProbes, 11);
SD_TEXTURE3D(LightVolume, 12);
SD_TEXTURE2D(SkyMap, 13);  // the live sky in all directions (skymap.hlsli)
SD_TEXTURE3D(RoomLight, 14);
#include "rooms.hlsli"
#include "sun.hlsli"
#include "skymap.hlsli"
#include "haze.hlsli"
#define MAX_LOCAL_PROBES 8
#define MAX_LIGHT_VOLUMES 8
// Probe boxes and volumes are oriented boxes: a centre, half extents along the box's own axes
// and the box-to-world rotation as a quaternion.
struct LocalProbe {
    float4 position;  // xyz capture point, w cube index in BakedProbes
    float4 center;    // xyz box centre, w blend distance
    float4 extents;   // xyz half extents, w intensity (negative: no box projection)
    float4 rotation;  // quaternion xyzw
};
struct LightVolumeInfo {
    float4 center;    // xyz box centre, w blend distance
    float4 extents;   // xyz half extents, w intensity
    float4 rotation;  // quaternion xyzw
    float4 grid;      // xyz probes per axis, w first z texel in the LightVolume atlas
};
// Must match LocalLightingFS in engine/src/render/RendererBake.cpp.
cbuffer LocalLightingFS : register(b1, space3) {
    float4 LocalInfo;     // x probe count, y highest baked mip, z light volume count
    float4 VolumeAtlas;   // xyz atlas size in texels
    LocalProbe LocalProbes[MAX_LOCAL_PROBES];
    LightVolumeInfo LightVolumes[MAX_LIGHT_VOLUMES];
};
#endif

struct PSInput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 color : TEXCOORD3;
    float4 emissive : TEXCOORD4;
    nointerpolation float4 surface : TEXCOORD5;
    nointerpolation float4 flags : TEXCOORD6;
    nointerpolation float4 variation : TEXCOORD7;
    nointerpolation float4 wet : TEXCOORD8;
#ifdef SD_MOTION
    float3 prevWorld : TEXCOORD9;
#endif
#if !defined(TERRAIN) && !defined(FOLIAGE)
    nointerpolation float4 paint : TEXCOORD10;
    nointerpolation float4 under : TEXCOORD11;
    nointerpolation float4 seam : TEXCOORD12;
    float3 localPos : TEXCOORD13;
#endif
    bool frontFace : SV_IsFrontFace;
};

struct Surface {
    float3 albedo;
    float alpha;
    float3 normal;
    float metallic;
    float roughness;
    float occlusion;
    float3 emissive;
};

// Tangent frame from screen-space derivatives (Schueler 2013), so meshes need no tangents.
float3 perturbNormal(float3 n, float3 p, float2 uv, float3 tangentNormal) {
    float3 dp1 = ddx(p), dp2 = ddy(p);
    float2 duv1 = ddx(uv), duv2 = ddy(uv);
    float3 dp2perp = cross(dp2, n);
    float3 dp1perp = cross(n, dp1);
    float3 t = dp2perp * duv1.x + dp1perp * duv2.x;
    float3 b = dp2perp * duv1.y + dp1perp * duv2.y;
    // The screen's y runs down (and probe faces are mirrored), so the two steps can turn the
    // other way round the normal than the formula expects: dents would be lit as bumps.
    float turn = dot(cross(dp1, dp2), n) < 0.0 ? -1.0 : 1.0;
    float invmax = turn * rsqrt(max(max(dot(t, t), dot(b, b)), 1e-20));
    // glTF UVs run top-down while normal maps are +Y up, hence -b.
    float3 r = t * invmax * tangentNormal.x - b * invmax * tangentNormal.y + n * tangentNormal.z;
    return normalize(r);
}

// Anti-tiling (after Quilez, "texture repetition"): a low-frequency noise picks one of 8
// random offsets per patch of tiles; neighbouring patches are cross-faded. All maps use the
// same offsets and weight, and explicit gradients so the offsets don't break mip selection.
struct TileSample {
    bool on;
    float2 uvA, uvB;
    float2 dx, dy;
    float w;
};

#ifdef SILTS
// Sand lies against the foot of what stands on it, in uneven tongues, and a dark band of wet over that. There is no seam then.
// reach: how high it can get (m).
void siltUp(inout Surface s, float3 P, float3 geomN, float reach) {
    float2 t = (P.xz - StandOrigin.xz) * StandGrid.xy;
    if (any(t < 0.0) || any(t > 1.0)) return;
    float texel = StandGrid.z;
    float2 uv = t * (1.0 - texel) + 0.5 * texel;
    float up = P.y - (StandOrigin.y + StandHeight.SampleLevel(StandHeightSampler, uv, 0).r * StandOrigin.w);
    if (up > 4.0 || up < -1.0) return;
    // Nothing below reaches higher than this, and most walls do: they need none of the noise.
    if (up > 4.5 * reach + 0.03) return;
    float wide = valueNoise(float3(P.xz * 0.9, 2.3));
    if (up > reach * max(2.0 + 2.4 * wide, 1.91 + 1.58 * wide * wide) + 0.03) return;
    float fine = valueNoise(P * float3(7.0, 5.0, 7.0)), grain = valueNoise(P * 41.0);
    float upward = saturate(geomN.y);
    float speck = valueNoise(P * 113.0);
    float top = reach * (0.03 + 0.60 * wide * wide + 0.20 * fine) * lerp(0.6, 1.5, upward);  // a hand high on a wall, with gaps, or it reads as a painted stripe
    float sand = 1.0 - smoothstep(top * 0.70, top, up + ((grain - 0.5) * 0.9 + (speck - 0.5) * 0.5) * min(top, 0.07));
    sand *= 1.0 - smoothstep(0.6, 0.95, upward) * smoothstep(0.05, 0.10, up);  // a plate on a cast floor (the land lies 12 cm under that) stays clean
    float band = (1.0 - smoothstep(top, top + reach * (0.5 + 0.9 * fine), up)) * (1.0 - s.metallic * 0.5);
    s.albedo *= lerp(1.0, 0.62, band * (1.0 - sand));          // soaked, and slime
    s.roughness = lerp(s.roughness, min(s.roughness, 0.45), band * (1.0 - sand) * 0.7);
    float3 ground = lerp(StandLow.rgb, StandHigh.rgb, saturate(wide * 1.3 - 0.1)) * (0.56 + 0.38 * fine + 0.32 * grain + 0.24 * speck);
    float foot = sand * (1.0 - smoothstep(0.0, 0.10, up));      // at the very bottom it lies nearly level
    float run = 0.0, thin = 0.0, grown = 0.0;
    // What stood in the sea is still green and brown low down: weed film in runs that thin out upward, and barnacles in close patches at the foot.
    [branch] if (P.y < 3.0) {
        run = valueNoise(float3(P.x * 5.0, P.y * 0.7, P.z * 5.0));
        thin = valueNoise(float3(P.x * 23.0, P.y * 2.2, P.z * 23.0));
        float high = reach * (0.7 + 2.4 * wide + 1.3 * run);
        grown = (1.0 - smoothstep(high * 0.25, high, up)) * (1.0 - smoothstep(0.0, 3.0, P.y)) * (1.0 - 0.8 * upward);
        grown = smoothstep(0.18, 0.62, grown * (0.55 + 0.75 * thin));
    }
    [branch] if (grown > 0.0) {
        float crust = smoothstep(0.60, 0.72, valueNoise(P * 68.0)) * smoothstep(0.50, 0.68, valueNoise(P * float3(4.3, 6.0, 4.3) + 11.0)) * smoothstep(0.3, 0.8, grown);
        float3 weed = lerp(float3(0.030, 0.032, 0.014), float3(0.018, 0.015, 0.008), saturate(run * 1.5 - 0.3)) * (0.45 + 0.6 * thin + 0.5 * grain) * (reach > 0.5 ? 1.9 : 1.0); // on rust it has to be thicker to show
        s.albedo = lerp(s.albedo, s.albedo * float3(0.30, 0.31, 0.23) + weed * 0.75, grown);
        s.albedo = lerp(s.albedo, float3(0.15, 0.14, 0.12) * (0.7 + 0.6 * grain), crust * 0.75);
        s.metallic *= 1.0 - max(grown, crust);
        s.roughness = lerp(s.roughness, lerp(0.55, 0.92, crust), grown * 0.8);
        s.normal = normalize(s.normal + (float3(valueNoise(P * 31.0), valueNoise(P * 31.0 + 5.3), valueNoise(P * 31.0 + 8.8)) - 0.5) * 0.7 * grown);
    }
    [branch] if (sand <= 0.0) return;
    s.albedo = lerp(s.albedo, ground, sand);
    s.metallic *= 1.0 - sand;
    s.roughness = lerp(s.roughness, 0.82, sand);
    s.occlusion = lerp(s.occlusion, 0.85, sand);
    float2 bump = float2(valueNoise(P * 13.0 + 3.1), valueNoise(P * 13.0 + 9.7)) - 0.5;
    s.normal = normalize(lerp(s.normal, normalize(geomN * (1.0 - 0.6 * foot) + float3(0.0, 0.35 + 1.2 * foot, 0.0) + float3(bump.x, 0.0, bump.y) * 0.35), sand));
}
#endif

float noise2(float2 p) { return valueNoise(float3(p, 0.37)); }

TileSample makeTileSample(float2 uv, float amount) {
    TileSample t;
    t.on = amount > 0.0;
    t.dx = ddx(uv);
    t.dy = ddy(uv);
    float index = noise2(uv * 0.6) * 8.0;
    float i = floor(index);
    float f = frac(index);
    // amount scales how far the offsets move the texture (0 = plain tiling).
    t.uvA = uv + sin(float2(3.0, 7.0) * i) * amount;
    t.uvB = uv + sin(float2(3.0, 7.0) * (i + 1.0)) * amount;
    t.w = smoothstep(0.25, 0.75, f);
    return t;
}

#define SAMPLE_TILED(name, t, uv)                                                                 \
    ((t).on ? lerp(name.SampleGrad(name##Sampler, (t).uvA, (t).dx, (t).dy),                     \
                   name.SampleGrad(name##Sampler, (t).uvB, (t).dx, (t).dy), (t).w)               \
            : SAMPLE(name, uv))

#ifdef TERRAIN
#include "terrain_surface.hlsli"
#else
Surface readSurface(PSInput input) {
    Surface s;
    TileSample tile = makeTileSample(input.uv, input.variation.x);
    float4 texel = SAMPLE_TILED(AlbedoMap, tile, input.uv);
    s.albedo = input.color.rgb * texel.rgb;
    s.alpha = input.color.a * texel.a;
    s.metallic = input.surface.x;
    s.roughness = input.surface.y;
    s.occlusion = 1.0;
    s.emissive = input.emissive.rgb;

    float3 n = normalize(input.normal);
#if defined(FOLIAGE)
    // Grass blades are lit the same from both sides (the vertex shader leans the normal up).
#elif defined(PROBE)
    // Cube face projections mirror the image, which swaps front and back faces.
    if (input.frontFace) n = -n;
#else
    if (!input.frontFace) n = -n;
#endif
    if (input.flags.x > 0.5) {
        float3 tn = SAMPLE_TILED(NormalMap, tile, input.uv).xyz * 2.0 - 1.0;
        tn.xy *= input.surface.z;
        if (input.variation.z > 0.0) {
            // Detail: the same normal map at a higher frequency, blended (UDN).
            float3 dn = SAMPLE(NormalMap, input.uv * input.variation.z + 0.37).xyz * 2.0 - 1.0;
            tn.xy += dn.xy * input.variation.w;
        }
        n = perturbNormal(n, input.worldPos, input.uv, normalize(tn));
    }
    s.normal = n;
    if (input.flags.y > 0.5) {
        float4 mr = SAMPLE_TILED(MetalRoughMap, tile, input.uv);
        s.roughness *= mr.g;
        s.metallic *= mr.b;
    }
    if (input.flags.z > 0.5) {
        float ao = SAMPLE_TILED(OcclusionMap, tile, input.uv).r;
        s.occlusion = lerp(1.0, ao, input.surface.w);
    }
    if (input.flags.w > 0.5) s.emissive *= SAMPLE(EmissiveMap, input.uv).rgb;

    // Macro variation: large world-space blotches (damp patches, wear, fading).
    if (input.variation.y > 0.0) {
        float3 q = input.worldPos * 0.35;
        float m = valueNoise(q) * 0.6 + valueNoise(q * 2.7 + 11.3) * 0.4;  // 0..1
        float k = input.variation.y;
        s.albedo *= lerp(1.0, 0.72 + 0.56 * m, k);
        s.roughness = saturate(s.roughness * lerp(1.0, 1.15 - 0.3 * m, k));
    }

    // Wetness (after Lagarde, "Water drop 2b"): water fills the pores, so porous albedo
    // darkens and the surface turns glossy; in puddles the water's flat top hides the
    // surface relief.
    if (input.wet.x > 0.0 || input.wet.y > 0.0) {
        float3 geomN = normalize(input.normal);
        if (!input.frontFace) geomN = -geomN;
        float upward = saturate((geomN.y - 0.75) * 4.0);
        // Water runs off what slopes: full at 3.5 degrees, none at 11. A mesh whose rim leans that much ends its puddles softly.
        float level = smoothstep(0.982, 0.998, geomN.y);
        float puddle = 0.0;
        if (input.wet.y > 0.0 && level > 0.0) {
            float2 q = input.worldPos.xz * abs(input.wet.z);
            float m = valueNoise(float3(q, 1.7)) * 0.7 + valueNoise(float3(q * 3.1, 4.2)) * 0.3;
            // Lower parts of the surface (darker albedo: gaps, cracks) fill first.
            float cavity = 1.0 - saturate(luminance(s.albedo / max(input.color.rgb, 1e-3)) * 1.5);
            float fill = 1.0 - input.wet.y * 0.6 * level;
            puddle = smoothstep(fill - 0.05, fill + 0.05, m + cavity * 0.15) * level;
        }
        float drained = input.wet.y > 0.0 ? lerp(0.45, 1.0, level) : lerp(0.6, 1.0, upward);
        float wet = saturate(input.wet.x * drained + puddle);
        float porosity = 1.0 - s.metallic;
        s.albedo *= lerp(1.0, lerp(1.0, 0.45, porosity), wet);
        s.roughness = lerp(s.roughness, 0.12, wet * 0.85);
        s.roughness = lerp(s.roughness, 0.02, puddle);
        s.normal = normalize(lerp(s.normal, geomN, puddle));
        s.occlusion = lerp(s.occlusion, 1.0, puddle);
    }

#ifdef SILTS
    if (input.seam.w < 0.0 && StandGrid.w > 0.0) siltUp(s, input.worldPos, normalize(input.frontFace ? input.normal : -input.normal), -input.seam.w);
#endif

#ifdef WEATHER
    {
        float3 geomN = normalize(input.normal);
#if defined(PROBE)
        if (input.frontFace) geomN = -geomN;
#elif !defined(FOLIAGE)
        if (!input.frontFace) geomN = -geomN;
#endif
#if defined(FOLIAGE)
        const float flatness = 0.0;
#elif defined(TERRAIN)
        const float flatness = 1.0;
#else
        const float flatness = input.seam.w > 0.0 ? 0.0 : 1.0;  // the mesh moves: puddles would swim over it
        gStood = flatness;
#endif
        // Lower parts of a surface are darker: gaps, cracks.
        float relief = saturate(luminance(texel.rgb) * 1.6);
        applyWeather(s.albedo, s.roughness, s.normal, s.occlusion, s.metallic, input.worldPos, geomN, flatness, relief);
    }
#endif

    // Painted storybook: where the paint has flaked off, the surface underneath is flat,
    // smooth and evenly coloured, with a perfectly regular grid: made, not grown.
#if !defined(FOLIAGE)
    float3 footprint = fwidth(input.localPos);
    if (input.paint.x > 0.0) {
        PaintFlakes f = paintFlakes(input.localPos, footprint, input.paint);
        float3 geomN = normalize(input.normal);
        if (!input.frontFace) geomN = -geomN;
        float3 under = input.under.rgb * (1.0 - 0.55 * f.grid);
        // The lifted rim of paint around a hole catches the light and shades the hole's edge.
        s.albedo *= 1.0 + 0.35 * f.rim;
        s.albedo = lerp(s.albedo, under, f.bare);
        s.roughness = lerp(s.roughness, input.under.w, f.bare);
        s.metallic = lerp(s.metallic, 0.0, f.bare);
        s.normal = normalize(lerp(s.normal, geomN, f.bare));
        s.occlusion = lerp(s.occlusion, 1.0, f.bare) * (1.0 - 0.35 * f.seam);
        s.emissive += input.seam.rgb * (f.seam + 0.35 * f.grid * f.bare);
    }
#endif

#if !defined(FOLIAGE) && !defined(TERRAIN)
    if (ProbeParams.z > 0.0) {
        // Walls and ground here are wet and dark, and the eye opens for them. What was dry this morning and walks between
        // them has to come down with them, or its darkest cloth is grey and its paint a white hole.
        s.albedo *= lerp(1.0, 0.60, input.seam.w > 0.0 ? 1.0 : 0.0);
        // Dark things stay as they are; what is lighter than half the limit closes in on it.
        float light = max(luminance(s.albedo), 1e-4), knee = 0.5 * ProbeParams.z;
        if (light > knee) s.albedo *= (knee + (ProbeParams.z - knee) * (1.0 - exp((knee - light) / (ProbeParams.z - knee)))) / light;
    }
#endif

    // Specular anti-aliasing (Kaplanyan): widen roughness where the normal varies fast.
    float3 dndu = ddx(n), dndv = ddy(n);
    float variance = 0.25 * (dot(dndu, dndu) + dot(dndv, dndv));
    float a2 = saturate(pow2(s.roughness * s.roughness) + min(2.0 * variance, 0.18));
    s.roughness = clamp(sqrt(sqrt(a2)), 0.045, 1.0);
    return s;
}
#endif // !TERRAIN

#ifdef PREPASS

struct PrepassOutput {
    float4 normals : SV_Target0;  // oct normal xy, roughness, metallic
    float depth : SV_Target1;     // device depth, readable by later passes
#ifdef GBUFFER
    float4 albedo : SV_Target2;   // rgb albedo, a baked occlusion
    float4 emissive : SV_Target3; // rgb emitted light (the whole colour of an unlit surface), a = 1 unlit, 0.4 glass, 0.25 terrain,
                                  // below 0: minus the radius the smooth normals bend with
    float4 motion : SV_Target4;   // xy = last frame's uv - this frame's, zw = oct geometric normal
#endif
};

#ifdef GBUFFER
float gbufferKind(PSInput input) {
#if defined(TERRAIN)
    return 0.25;
#elif defined(FOLIAGE)
    return 0.0;
#else
    if (input.emissive.w > 0.3) return 0.4;  // glass
    float3 n = normalize(input.normal);
    float3 px = ddx(input.worldPos), py = ddy(input.worldPos), nx = ddx(n), ny = ddy(n);
    float bend = dot(nx, nx) + dot(ny, ny);
    float radius = sqrt((dot(px, px) + dot(py, py)) / max(bend, 1e-12));
    return radius < 10.0 ? -radius : 0.0;
#endif
}
#endif

#ifdef PAINTMASK
// Paint mask pass (paintmask.frag.hlsl): how much of the pixel has lost its paint, for the
// painterly post-process, and where on the mesh it is if the mesh moves (seam.w). Only meshes
// with paint loss and moving ones are drawn, over the prepass depth.
struct PaintMaskOutput {
    float bare : SV_Target0;
    float4 anchor : SV_Target1;  // xyz metres in the mesh's own space, w 1 = moving
};
PaintMaskOutput main(PSInput input) {
    float3 footprint = fwidth(input.localPos);
    PaintMaskOutput o;
    o.bare = 0.0;
    if (input.paint.x > 0.0) o.bare = paintFlakes(input.localPos, footprint, input.paint).bare;
    o.anchor = float4(input.localPos, input.seam.w);
    return o;
}
#elif defined(MOVERS)
// motion.frag.hlsl: only meshes that move are drawn, over the prepass depth.
cbuffer MotionFS : register(b0, space3) {
    float4x4 LastViewProj;  // unjittered
    float4 Screen;          // xy 1 / size, zw this frame's jitter (uv)
};
float2 main(PSInput input) : SV_Target0 {
    return projectToUv(input.prevWorld, LastViewProj).xy - (input.position.xy * Screen.xy - Screen.zw);
}
#else
PrepassOutput main(PSInput input) {
#ifdef TERRAIN
    input.normal = terrainNormal(input.worldPos);
#endif
    Surface s = readSurface(input);
    PrepassOutput o;
    o.normals = float4(encodeNormal(s.normal), s.roughness, s.metallic);
    o.depth = input.position.z;
#ifdef GBUFFER
    const bool unlit = input.emissive.w > 0.5;
    o.albedo = float4(s.albedo, s.occlusion);
    o.emissive = float4(unlit ? s.albedo + s.emissive : s.emissive, unlit ? 1.0 : gbufferKind(input));
#ifdef SD_MOTION
    float3 prevWorld = input.prevWorld;
#else
    float3 prevWorld = input.worldPos;
#endif
    float3 geometric = normalize(cross(ddy(input.worldPos), ddx(input.worldPos)));
    if (dot(geometric, CameraPos.xyz - input.worldPos) < 0.0) geometric = -geometric;
#ifdef FOLIAGE
    geometric = s.normal;  // lit the same from both sides
#endif
    float2 uv = input.position.xy * RenderSize.zw - Jitter.xy;
    o.motion = float4(projectToUv(prevWorld, PrevViewProj).xy - uv, encodeNormal(geometric));
#endif
    return o;
}
#endif // PAINTMASK

#else

// --- BRDF ---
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
float3 F_Schlick(float3 f0, float VoH) { return f0 + (1.0 - f0) * pow5(1.0 - VoH); }

// Split-sum environment BRDF, analytic fit (Karis, "Physically Based Shading on Mobile").
float2 envBRDFApprox(float roughness, float NoV) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// --- Reflection probe ---
// Parallax correction: intersect the ray with the room box and look up the probe in the
// direction of that hit point, so reflections of walls line up with the walls.
float3 probeDirection(float3 P, float3 R) {
    if (ProbeBoxMin.w < 0.5 || any(P < ProbeBoxMin.xyz) || any(P > ProbeBoxMax.xyz)) return R;
    float3 safeR = R;
    if (abs(safeR.x) < 1e-5) safeR.x = 1e-5;
    if (abs(safeR.y) < 1e-5) safeR.y = 1e-5;
    if (abs(safeR.z) < 1e-5) safeR.z = 1e-5;
    float3 t1 = (ProbeBoxMax.xyz - P) / safeR;
    float3 t2 = (ProbeBoxMin.xyz - P) / safeR;
    float3 tFar = max(t1, t2);
    float t = min(min(tFar.x, tFar.y), tFar.z);
    return P + R * t - Probe.xyz;
}

float3 sampleProbe(float3 P, float3 dir, float lod) {
    return EnvProbe.SampleLevel(EnvProbeSampler, probeDirection(P, dir), lod).rgb;
}

#if !defined(PROBE) && !defined(PREPASS)
// --- Baked lighting ---
// Rotations by a unit quaternion q (xyz vector part, w scalar) and its inverse.
float3 quatRotate(float4 q, float3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
float3 quatRotateInv(float4 q, float3 v) { return quatRotate(float4(-q.xyz, q.w), v); }

// In an oriented box's frame (local = the box's axes, origin at its centre): 1 deeper than
// `blend` inside, fading to 0 at the faces (0 outside). OrientedBox::influence on the CPU.
float boxWeight(float3 local, float3 halfExtents, float blend) {
    float3 d = halfExtents - abs(local);
    float m = min(min(d.x, d.y), d.z);
    if (m < 0.0) return 0.0;
    return blend > 1e-4 ? saturate(m / blend) : 1.0;
}

float3 sampleLocalProbe(LocalProbe lp, float3 P, float3 dir, float lod) {
    float3 d = dir;
    if (lp.extents.w >= 0.0) {  // box projection, in the box's frame (OrientedBox::projectDirection)
        float3 h = lp.extents.xyz;
        float3 Pc = clamp(quatRotateInv(lp.rotation, P - lp.center.xyz), -h, h);
        float3 safeR = quatRotateInv(lp.rotation, dir);
        if (abs(safeR.x) < 1e-5) safeR.x = safeR.x < 0.0 ? -1e-5 : 1e-5;
        if (abs(safeR.y) < 1e-5) safeR.y = safeR.y < 0.0 ? -1e-5 : 1e-5;
        if (abs(safeR.z) < 1e-5) safeR.z = safeR.z < 0.0 ? -1e-5 : 1e-5;
        float3 tFar = max((h - Pc) / safeR, (-h - Pc) / safeR);
        float t = min(min(tFar.x, tFar.y), tFar.z);
        d = lp.center.xyz + quatRotate(lp.rotation, Pc + safeR * t) - lp.position.xyz;
    }
    return BakedProbes.SampleLevel(BakedProbesSampler, float4(d, lp.position.w), lod).rgb * abs(lp.extents.w);
}

// Irradiance / pi ("ambient radiance") from light volume `vol`'s SH at P (in the box's frame:
// `local`) facing n. The volume's probes live in the atlas from z = grid.w: 7 slabs of
// counts.z texels, each holding 4 of the 27 SH coefficients.
float3 volumeAmbient(LightVolumeInfo vol, float3 local, float3 n) {
    float3 counts = max(vol.grid.xyz, 1.0);
    float3 h = max(vol.extents.xyz, 1e-4);
    float3 g = saturate((local + h) / (2.0 * h)) * (counts - 1.0);  // grid coordinates
    float2 uv = (g.xy + 0.5) / VolumeAtlas.xy;                      // texel centres of the probes
    float c[28];
    [unroll] for (int k = 0; k < 7; ++k) {
        float z = vol.grid.w + k * counts.z + g.z;
        float4 v = LightVolume.SampleLevel(LightVolumeSampler, float3(uv, (z + 0.5) / VolumeAtlas.z), 0);
        c[k * 4 + 0] = v.x;
        c[k * 4 + 1] = v.y;
        c[k * 4 + 2] = v.z;
        c[k * 4 + 3] = v.w;
    }
    // Cosine-convolved SH (band factors pi, 2pi/3, pi/4), divided by pi.
    float b[9] = {0.282095, 0.488603 * n.y, 0.488603 * n.z, 0.488603 * n.x, 1.092548 * n.x * n.y, 1.092548 * n.y * n.z,
                  0.315392 * (3.0 * n.z * n.z - 1.0), 1.092548 * n.x * n.z, 0.546274 * (n.x * n.x - n.y * n.y)};
    float a[9] = {1.0, 2.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0, 0.25, 0.25, 0.25, 0.25, 0.25};
    float3 e = 0.0;
    [unroll] for (int i = 0; i < 9; ++i) e += float3(c[i * 3], c[i * 3 + 1], c[i * 3 + 2]) * (a[i] * b[i]);
    return max(e, 0.0) * vol.extents.w;
}

// The ambient light of every volume in `mask` (the ones the mesh touches) at P, each weighted by
// its fade (a weighted average where they overlap). weight: the summed fades (0 = no volume).
float3 volumesAmbient(uint mask, float3 P, float3 n, out float weight) {
    weight = 0.0;
    float3 sum = 0.0;
    int count = (int)LocalInfo.z;
    [loop] for (int i = 0; i < MAX_LIGHT_VOLUMES; ++i) {
        if (i >= count) break;
        if ((mask & (1u << i)) == 0) continue;
        LightVolumeInfo vol = LightVolumes[i];
        float3 local = quatRotateInv(vol.rotation, P - vol.center.xyz);
        float w = boxWeight(local, vol.extents.xyz, vol.center.w);
        if (w <= 0.0) continue;
        sum += volumeAmbient(vol, local, n) * w;
        weight += w;
    }
    return weight > 0.0 ? sum / weight : 0.0;
}

float3 heatColor(float x) {  // 0 blue .. 0.25 cyan .. 0.5 green .. 0.75 yellow .. 1 red
    x = saturate(x);
    float3 c0 = float3(0.05, 0.10, 0.45), c1 = float3(0.0, 0.75, 0.95), c2 = float3(0.15, 0.85, 0.25);
    float3 c3 = float3(1.0, 0.85, 0.1), c4 = float3(1.0, 0.12, 0.08);
    if (x < 0.25) return lerp(c0, c1, x * 4.0);
    if (x < 0.5) return lerp(c1, c2, (x - 0.25) * 4.0);
    if (x < 0.75) return lerp(c2, c3, (x - 0.5) * 4.0);
    return lerp(c3, c4, (x - 0.75) * 4.0);
}

float3 probeColor(int i) {
    float3 colors[8] = {float3(1.0, 0.45, 0.2), float3(0.3, 0.65, 1.0), float3(0.4, 0.95, 0.4), float3(1.0, 0.35, 0.8),
                        float3(1.0, 0.9, 0.25), float3(0.55, 0.4, 1.0), float3(0.25, 0.95, 0.9), float3(0.95, 0.95, 0.95)};
    return colors[i & 7];
}
#endif

#ifndef PROBE
#include "ssr.hlsli"
#endif

#ifdef TERRAIN
static const float kSelfBias = 0.999;  // open ground: nothing is made up beyond the edge of the picture (ssr.hlsli)
#else
static const float kSelfBias = 1.0;
#endif

// Contact shadows: march a short way towards the light through the depth buffer; a hit
// means something small between the surface and the light that the shadow map missed.
float contactShadow(float3 P, float3 N, float3 L, float noise) {
#ifdef PROBE
    return 1.0;
#else
    if (ContactParams.x < 0.5) return 1.0;
    int steps = (int)ContactParams.z;
    float len = ContactParams.y;
    // Along a face that the light only brushes, the face would shade itself, pixel by pixel.
    float brushes = smoothstep(0.03, 0.22, dot(N, L));
    if (brushes <= 0.0) return 1.0;
    float3 start = P + N * (0.015 + 0.0015 * linearDepth(projectToUv(P, ViewProj).z)) + L * 0.01;
    [loop] for (int i = 0; i < steps; ++i) {
        float t = (i + noise) / steps * len;
        float3 ray = start + L * t;
        float3 proj = projectToUv(ray, ViewProj);
        if (any(proj.xy <= 0.0) || any(proj.xy >= 1.0) || proj.z <= 0.0) break;
        float rayZ = linearDepth(proj.z);
        float sceneZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy, 0).r);
        float diff = rayZ - sceneZ;
        if (diff > 0.004 + rayZ * 0.002 && diff < ContactParams.w) {
            // A ceiling or floor seen nearly edge on gets metres nearer from pixel to pixel: a ray that runs along
            // under it is not behind it when the next pixel over is already beyond the ray.
            float2 next = 1.5 * RenderSize.zw;
            float beyond = max(max(linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy + float2(0.0, next.y), 0).r),
                                   linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy - float2(0.0, next.y), 0).r)),
                               max(linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy + float2(next.x, 0.0), 0).r),
                                   linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy - float2(next.x, 0.0), 0).r)));
            if (beyond > rayZ - 0.03) continue;
            // Fade at the screen edges, where off-screen occluders would pop.
            float2 edge = saturate(min(proj.xy, 1.0 - proj.xy) * 10.0);
            return 1.0 - edge.x * edge.y * brushes;
        }
    }
    return 1.0;
#endif
}

#if !defined(PROBE) && !defined(TERRAIN) && !defined(FOLIAGE)
// Nothing real has a perfectly sharp edge. Where the plane of a face goes on into thin air a few
// centimetres further, the face ends: there the normal leans over, so the edge catches the light,
// and it is worn.
void softenEdges(inout Surface s, float3 P, float3 geomN, float2 pixel) {
    const float away = distance(P, CameraPos.xyz);
    const float near = 1.0 - smoothstep(14.0, 24.0, away);
    if (near <= 0.0) return;
    const float3 up = abs(geomN.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0);
    const float3 T = normalize(cross(up, geomN)), B = cross(geomN, T);
    const float uneven = valueNoise(P * 7.0) * 0.65 + valueNoise(P * 23.0) * 0.35;
    const float wide = lerp(0.012, 0.055, uneven * uneven) + 0.0012 * away;  // m; further off no thinner than a pixel
    const float turn = ign(pixel, frameIndex()) * 1.0471976;
    float3 over = 0.0;
    [unroll] for (int i = 0; i < 6; ++i) {
        float sn, cs;
        sincos(i * 1.0471976 + turn, sn, cs);
        const float3 dir = T * cs + B * sn;
        const float2 at = projectToUv(P + dir * wide * (i & 1 ? 1.0 : 0.6), ViewProj).xy;
        // Measured from the middle of the texel, and square to the face: a floor that runs away from the eye is flat.
        const float2 texel = (floor(at * RenderSize.xy) + 0.5) * RenderSize.zw;
        const float3 there = worldFromDepth(texel, SceneDepth.SampleLevel(SceneDepthSampler, texel, 0).r, InvViewProj);
        over += dir * saturate((dot(P - there, geomN) - 0.004 - 0.0006 * away) * 200.0);
    }
    const float edge = saturate(length(over) * 0.4) * near;
    if (edge <= 0.0) return;
    s.normal = normalize(s.normal + over * 0.45 * near);
    const float worn = edge * smoothstep(0.35, 0.7, uneven);
    s.albedo = lerp(s.albedo, s.albedo * 1.3 + 0.012, worn);
    s.roughness = lerp(s.roughness, max(s.roughness, 0.7), worn);
}
#endif

float4 main(PSInput input) : SV_Target0 {
#ifdef TERRAIN
    input.normal = terrainNormal(input.worldPos);  // the vertex shader has none; shadows bias along it
#endif
    Surface s = readSurface(input);
    int dbg = (int)Options2.z;
    if (dbg == 8) {  // lighting only: every surface a neutral grey clay
        s.albedo = 0.6;
        s.metallic = 0.0;
        s.emissive = 0.0;
    }
    float2 pixel = input.position.xy;
    float2 screenUv = pixel * RenderSize.zw;
    float noise = ign(pixel, frameIndex());
    float3 result;
    float debugShadow = 1.0;
    float3 debugReflection = 0.0;
#if !defined(PROBE)
    // The instance's baked reflection probe (low 4 bits: index + 1, 0 none) and the mask of the
    // light volumes its bounds touch (the bits above).
    uint localCode = (uint)(input.wet.w + 0.5);
    int localProbe = (int)(localCode & 15u) - 1;
    uint volumeMask = localCode >> 4;
    float localWeight = 0.0;
    float volumeWeight = 0.0;
#endif

    if (input.emissive.w > 0.5) {
        result = s.albedo + s.emissive;  // unlit
    } else {
#if !defined(PROBE) && !defined(TERRAIN) && !defined(FOLIAGE)
        if (ProbeParams.z > 0.0 && input.seam.w <= 0.0 && input.emissive.w < 0.3)
            softenEdges(s, input.worldPos, normalize(input.frontFace ? input.normal : -input.normal), pixel);
#endif
        float3 n = s.normal;
        float3 v = normalize(CameraPos.xyz - input.worldPos);
        float NoV = max(dot(n, v), 1e-4);
        float a = s.roughness * s.roughness;
        float3 diffuseColor = s.albedo * (1.0 - s.metallic);
        float3 f0 = lerp(0.04, s.albedo, s.metallic);
        float2 ab = envBRDFApprox(s.roughness, NoV);
        float3 specWeight = f0 * ab.x + ab.y;
#if defined(TERRAIN)
        const float shine = gSilt;  // silt keeps its film where water lies on it
#else
        const float shine = gShine;
#endif
        specWeight *= shine;
        // Energy compensation for multiple scattering on rough metals.
        float3 energy = 1.0 + f0 * (1.0 / max(ab.x + ab.y, 1e-3) - 1.0);

#ifdef PROBE
        float ssao = 1.0;
#else
        float ssao = Options.x > 0.5 ? SsaoTex.SampleLevel(SsaoTexSampler, screenUv, 0).r : 1.0;
#endif
        float ao = min(ssao, s.occlusion);

        float3 direct = 0.0;
        int count = (int)FogParams.w;
        [loop] for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
            if (i >= count) break;
            Light light = Lights[i];
            float3 toLight = light.positionRadius.xyz - input.worldPos;
            float dist = length(toLight);
            if (dist >= light.positionRadius.w) continue;
            float3 l = toLight / max(dist, 1e-4);
            float NoL = dot(n, l);
            if (NoL <= 0.0) continue;

            float atten = lightFalloff(dist, light.positionRadius.w, Ambient.w) * spotFactor(light, l);
            if (atten <= 0.0) continue;
            float shadow = sampleShadow(light, input.worldPos, normalize(input.normal), noise, 16);
            if (shadow > 0.0 && dist > 0.8) shadow *= contactShadow(input.worldPos, normalize(input.normal), l, noise);
            debugShadow = min(debugShadow, shadow);
            if (shadow <= 0.0) continue;

            // pi * intensity keeps "intensity 1 lights a white wall at 1 m to white".
            float3 radiance = light.colorIntensity.rgb * light.colorIntensity.a * PI * atten * shadow;

            float3 h = normalize(l + v);
            float NoH = saturate(dot(n, h));
            float VoH = saturate(dot(v, h));
            // Sphere light: widen the lobe by the emitter's angular size.
            float aLight = saturate(a + light.params.w / (2.0 * max(dist, 0.05)));
            float normalization = pow2(a / max(aLight, 1e-4));
            float3 F = F_Schlick(f0, VoH);
            float3 spec = D_GGX(NoH, aLight) * normalization * V_SmithGGXCorrelated(NoV, NoL, a) * F * energy * shine;
            float3 diff = diffuseColor * INV_PI * (1.0 - F);
            direct += (diff + spec) * radiance * NoL;
        }

        RoomDay day = roomDay(input.worldPos + normalize(input.normal) * 0.5);
        // Sun: a directional light with a small angular size.
        if (SunDirection.w > 0.5) {
            float3 l = SunDirection.xyz;
            float NoL = dot(n, l);
            if (NoL > 0.0) {
                float shadow = sampleSunShadow(input.worldPos, normalize(input.normal), noise, 16);
                if (shadow > 0.0) shadow *= contactShadow(input.worldPos, normalize(input.normal), l, noise);
                if (shadow > 0.0) shadow *= cloudShadow(input.worldPos);
                // Its shadows end some way off, and a far wall in a hall would stand in full sun.
                if (day.inside > 0.0) {
                    float beyond = saturate(length(CameraPos.xyz - input.worldPos) / max(CascadeSplits[max((int)SunParams.x - 1, 0)], 1.0) * 4.0 - 2.6);
                    shadow *= 1.0 - day.inside * beyond * (1.0 - saturate(day.amount * 2.0 - 0.5));
                }
                debugShadow = min(debugShadow, shadow);
                if (shadow > 0.0) {
                    float3 h = normalize(l + v);
                    float NoH = saturate(dot(n, h));
                    float VoH = saturate(dot(v, h));
                    float aLight = saturate(a + SunParams.z * 0.5);
                    float normalization = pow2(a / max(aLight, 1e-4));
                    float3 F = F_Schlick(f0, VoH);
                    float3 spec = D_GGX(NoH, aLight) * normalization * V_SmithGGXCorrelated(NoV, NoL, a) * F * energy * shine;
                    float3 diff = diffuseColor * INV_PI * (1.0 - F);
                    direct += (diff + spec) * SunColor.rgb * shadow * NoL;
                }
            }
        }

        // Ambient: hemisphere-tinted constant light, plus what the reflection probe saw
        // around us: the blurriest mip approximates the light bounced onto this surface,
        // the mip matching the roughness gives the reflection.
        float3 ambient = Ambient.rgb * (0.8 + 0.2 * n.y);
        float3 bounce = 0.0;
        float3 reflection = ambient;
        // Rough lobes lean towards the normal (Frostbite's dominant direction).
        float3 r = reflect(-v, n);
        r = normalize(lerp(n, r, (1.0 - a) * (sqrt(1.0 - a) + a)));
        if (Probe.w > 0.0) {
            bounce = sampleProbe(input.worldPos, n, Probe.w) * ProbeParams.y;
            // The probe already contains the ambient light falling on the surroundings, so it
            // replaces the constant term (which would wash every reflection out evenly).
            reflection = sampleProbe(input.worldPos, r, s.roughness * Probe.w) * ProbeParams.x;
        }
        if (SkyLight.x > 0.0) {  // outdoors: the sky as it is now, cool from above, the ground's own colour from below
            // And what ground and walls throw to and fro: it comes from all round, so that what turns its back to the sun is not black.
            float3 sky = SkyMap.SampleLevel(SkyMapSampler, skyMapUv(n), SkyMapParams.y).rgb;
            float3 thrown = SkyMap.SampleLevel(SkyMapSampler, skyMapUv(float3(0.0, 1.0, 0.0)), SkyMapParams.y).rgb;
            float3 open = sky + thrown * ProbeParams.y, mirrored = SKY_MAP(r, skyMapLod(a)).rgb * ProbeParams.x;
#if !defined(PROBE) && !defined(TERRAIN) && !defined(FOLIAGE)
            // What walks about close by is where the probe is, which has seen the walls round it: between those the open
            // sky would make a dark suit shine like silver from all sides.
            [branch] if (input.seam.w > 0.0 && Probe.w > 0.0) {
                float close = 1.0 - smoothstep(5.0, 14.0, length(input.worldPos - Probe.xyz));
                open = lerp(open, min(open, bounce + 0.35 * open), close);
                mirrored = lerp(mirrored, min(mirrored, reflection), close);
            }
#endif
            ambient = lerp(ambient, open, SkyLight.x);
            bounce *= 1.0 - SkyLight.x;
            reflection = lerp(reflection, mirrored, SkyLight.x);
        }
#if !defined(PROBE)
        // Baked reflection probe of this mesh: box projected, fading into the camera probe.
        if (localProbe >= 0 && localProbe < (int)LocalInfo.x) {
            LocalProbe lp = LocalProbes[localProbe];
            localWeight = boxWeight(quatRotateInv(lp.rotation, input.worldPos - lp.center.xyz), lp.extents.xyz, lp.center.w);
            if (localWeight > 0.0) {
                reflection = lerp(reflection, sampleLocalProbe(lp, input.worldPos, r, s.roughness * LocalInfo.y) * ProbeParams.x, localWeight);
                bounce = lerp(bounce, sampleLocalProbe(lp, input.worldPos, n, LocalInfo.y) * ProbeParams.y, localWeight);
            }
        }
        // Light probe volumes: the baked irradiance replaces the flat ambient and the bounce.
        if (volumeMask != 0) {
            float3 baked = volumesAmbient(volumeMask, input.worldPos, n, volumeWeight);
            volumeWeight = saturate(volumeWeight);
            if (volumeWeight > 0.0) {
                ambient = lerp(ambient, baked, volumeWeight);
                bounce *= 1.0 - volumeWeight;
                if (Probe.w <= 0.0 && localWeight <= 0.0) reflection = ambient;
            }
        }
#endif
        if (RoomParams.x > 0.0 && SkyLight.x <= 0.0) {  // rooms the sky does not reach
            float dim = 1.0 - roomAt(input.worldPos, normalize(input.normal)).y;
            ambient *= dim;
            bounce *= dim;
            reflection *= dim;
        } else if (RoomParams.x > 0.0) {
            if (day.inside > 0.0) {
                float3 sky = SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb;
                ambient = lerp(ambient, sky * roomOnto(day, n), day.inside);
                reflection = lerp(reflection, sky * roomSeen(day, r) * ProbeParams.x, day.inside);
            }
        }
        float3 ambientDiffuse = (ambient + bounce) * diffuseColor * ao;

#ifndef PROBE
        float4 found = 0.0;
        // How much of what it finds would show: hardly any from straight above on something dull. That is not looked for.
        float shows = max(specWeight.r, max(specWeight.g, specWeight.b)) * saturate(1.0 - (s.roughness - 0.25) / 0.35);
        if (Options.y > 0.5 && s.roughness < 0.6 && shows > 0.012) {
            float conf;
            // A grain that is not a mirror itself would send each pixel's ray somewhere else, and the picture sparkle.
            float calm = 0.85 * smoothstep(0.06, 0.25, s.roughness);
#ifdef WEATHER
            calm = max(calm, 0.65 * gStream);  // nor a creek's ripples, which are smaller than a pixel towards the far bank
#endif
            float3 traced = normalize(lerp(n, normalize(input.normal) * (input.frontFace ? 1.0 : -1.0), calm));
            // Each frame another ray out of the lobe of a surface this rough: what is mirrored goes soft with its
            // distance and is drawn out towards the eye, and a reflection has no edge like a stencil.
            float2 dice = fourOf(pixel, frameIndex());
            float turn = dice.x * 6.2831853, wide = dice.y;
            float spread = min(s.roughness * s.roughness, 0.16) * 0.9 * sqrt(wide / (1.02 - wide)) * 0.6;
            float3 side = normalize(cross(traced, abs(traced.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0)));
            traced = normalize(traced + (side * cos(turn) + cross(traced, side) * sin(turn)) * min(spread, 0.25));
            float3 ssr = traceReflection(input.worldPos, traced, v, s.roughness, noise, kSelfBias, conf);
            conf *= smoothstep(0.012, 0.024, shows);
            // A lamp in a dull floor is a glow and no spark: one ray in many that hits it would be a white dot.
            float most = lerp(64.0, 3.0, smoothstep(0.05, 0.20, s.roughness));
            ssr *= min(1.0, most / max(max(ssr.r, max(ssr.g, ssr.b)), 1e-4));
            found = float4(ssr, 1.0) * conf;
        }
        found = sharedByFour(found, pixel);
        reflection = reflection * (1.0 - found.a) + max(found.rgb, 0.0);
#endif
        float specAO = saturate(pow(NoV + ao, exp2(-16.0 * a - 1.0)) - 1.0 + ao);
        float3 ambientSpec = reflection * specWeight * energy * specAO;

        result = direct + ambientDiffuse + ambientSpec + s.emissive;
        debugReflection = ambientSpec;
    }

    if (FogParams.z > 0.5 && FogParams.z < 1.5) {
        float dist = length(CameraPos.xyz - input.worldPos);
        if (SkyLight.y > 0.5) {
            float3 dir = (input.worldPos - CameraPos.xyz) / max(dist, 1e-4);
            float left = hazeLeft(CameraPos.xyz, dir, dist);
            result = result * left + SKY_HAZE(dir) * (1.0 - left);
        } else {
            float t = exp(-FogColor.w * max(dist - FogParams.x, 0.0));
            result = result * t + FogColor.rgb * (1.0 - t);
        }
    }

    if (dbg == 1) result = s.albedo;
    else if (dbg == 2) result = s.normal * 0.5 + 0.5;
    else if (dbg == 3) result = s.roughness;
    else if (dbg == 4) result = s.metallic;
#ifndef PROBE
    else if (dbg == 5) result = (Options.x > 0.5 ? SsaoTex.SampleLevel(SsaoTexSampler, screenUv, 0).r : 1.0) * s.occlusion;
#endif
    else if (dbg == 6) result = debugShadow;
    else if (dbg == 7) result = debugReflection;
#if !defined(PROBE)
    else if (dbg == 10) {  // light complexity: lights reaching this pixel (the sun counts as one)
        int count = (int)FogParams.w;
        float n = SunDirection.w > 0.5 ? 1.0 : 0.0;
        [loop] for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
            if (i >= count) break;
            Light light = Lights[i];
            float3 toLight = light.positionRadius.xyz - input.worldPos;
            float dist = length(toLight);
            if (dist < light.positionRadius.w && spotFactor(light, toLight / max(dist, 1e-4)) > 0.0) n += 1.0;
        }
        float shade = 0.55 + 0.45 * saturate(dot(s.normal, normalize(float3(0.3, 1.0, 0.5))));
        result = srgbToLinear(heatColor(n / 8.0)) * shade;
    } else if (dbg == 11) {  // probe influence
        float shade = 0.5 + 0.5 * saturate(dot(s.normal, normalize(float3(0.3, 1.0, 0.5))));
        float3 c = float3(0.18, 0.18, 0.18);
        if (localProbe >= 0) c = lerp(c, probeColor(localProbe), localWeight);
        c = lerp(c, c * 0.55 + float3(0.0, 0.35, 0.45), volumeWeight * 0.6);
        result = srgbToLinear(c) * shade;
    }
#endif
    else if (dbg == 9) {  // depth: white near the camera, fading to black with distance
        float d = length(CameraPos.xyz - input.worldPos);
        float x = 1.0 - saturate(log2(1.0 + d) / log2(1.0 + min(max(Jitter.w, 1.0), 100.0)));  // 0..100 m
        result = pow(x, 2.2);  // shown as sRGB: an even grey ramp
    }

    return float4(max(result, 0.0), s.alpha);
}

#endif
