// Terrain surface: up to eight material layers blended by two painted weight maps.
// Included by mesh.frag.hlsl when TERRAIN is defined (it declares SplatMap0/1, LayerAlbedo,
// LayerNormal and TerrainHeight). Must match TerrainFS in engine/src/render/TerrainRenderer.cpp.
#ifndef SD_TERRAIN_SURFACE_HLSLI
#define SD_TERRAIN_SURFACE_HLSLI

#define TERRAIN_LAYERS 8

cbuffer TerrainFS : register(b2, space3) {  // b1 is LocalLightingFS (mesh.frag.hlsl)
    float4 TerrainOrigin;   // xyz world position of the corner, w height scale (m)
    float4 TerrainGrid;     // xy size (m), z 1 / resolution, w layer count
    float4 TerrainOptions;  // x triplanar, y anti-tiling, z macro variation
    float4 LayerParams[TERRAIN_LAYERS];  // x repeats per metre, y roughness, z normal strength, w height blend
    float4 LayerTint[TERRAIN_LAYERS];    // rgb linear tint
};

// Heightmap uv of a world position: sample i sits at the centre of texel i.
float2 terrainUv(float3 worldPos) {
    float texel = TerrainGrid.z;
    float2 t = (worldPos.xz - TerrainOrigin.xz) / TerrainGrid.xy;  // 0..1 across the terrain
    return t * (1.0 - texel) + 0.5 * texel;
}

// Surface normal from the heightmap (central differences one sample apart: smooth within a cell).
float3 terrainNormal(float3 worldPos) {
    float texel = TerrainGrid.z;
    float2 uv = terrainUv(worldPos);
    float hl = TerrainHeight.SampleLevel(TerrainHeightSampler, uv - float2(texel, 0.0), 0).r;
    float hr = TerrainHeight.SampleLevel(TerrainHeightSampler, uv + float2(texel, 0.0), 0).r;
    float hd = TerrainHeight.SampleLevel(TerrainHeightSampler, uv - float2(0.0, texel), 0).r;
    float hu = TerrainHeight.SampleLevel(TerrainHeightSampler, uv + float2(0.0, texel), 0).r;
    float2 cell = TerrainGrid.xy * texel / (1.0 - texel);
    float2 slope = float2(hr - hl, hu - hd) * TerrainOrigin.w / (2.0 * cell);
    return normalize(float3(-slope.x, 1.0, -slope.y));
}

// Anti-tiling offsets for a projection (see makeTileSample), with the gradients handed in:
// derivatives are taken once outside the layer loop.
TileSample terrainTile(float2 uv, float2 dx, float2 dy, float amount) {
    TileSample t;
    t.on = amount > 0.0;
    t.dx = dx;
    t.dy = dy;
    float index = noise2(uv * 0.6) * 8.0;
    float i = floor(index);
    float f = frac(index);
    t.uvA = uv + sin(float2(3.0, 7.0) * i) * amount;
    t.uvB = uv + sin(float2(3.0, 7.0) * (i + 1.0)) * amount;
    t.w = smoothstep(0.25, 0.75, f);
    return t;
}

// One projection of one layer: albedo + height in `albedo`, normal + roughness in `normal`.
// Explicit gradients: this runs inside loops and branches.
#define TERRAIN_SAMPLE(tex, t, uv, layer)                                                         \
    ((t).on ? lerp(tex.SampleGrad(tex##Sampler, float3((t).uvA, layer), (t).dx, (t).dy),          \
                   tex.SampleGrad(tex##Sampler, float3((t).uvB, layer), (t).dx, (t).dy), (t).w)   \
            : tex.SampleGrad(tex##Sampler, float3(uv, layer), (t).dx, (t).dy))

Surface readSurface(PSInput input) {
    Surface s;
    float3 geomN = normalize(input.normal);
    float2 uv = terrainUv(input.worldPos);
    float4 w0 = SplatMap0.SampleLevel(SplatMap0Sampler, uv, 0);
    float4 w1 = SplatMap1.SampleLevel(SplatMap1Sampler, uv, 0);
    float weights[TERRAIN_LAYERS] = {w0.r, w0.g, w0.b, w0.a, w1.r, w1.g, w1.b, w1.a};
    int count = (int)TerrainGrid.w;

    // Steep ground is textured from the side, so the texture doesn't stretch down cliffs.
    // A step between two height samples is steeper than the smooth normal, which looks further, knows.
    float3 facet = cross(ddx(input.worldPos), ddy(input.worldPos));
    facet *= (facet.y < 0.0 ? -1.0 : 1.0) / max(length(facet), 1e-9);
    const float3 slopeN = facet.y < geomN.y ? facet : geomN;
    float steep = saturate((0.72 - slopeN.y) * 4.0) * TerrainOptions.x;
    float2 sideBlend = pow(abs(slopeN.xz), 4.0);
    sideBlend /= max(sideBlend.x + sideBlend.y, 1e-4);

    float3 dpx = ddx(input.worldPos), dpy = ddy(input.worldPos);

    float3 albedo = 0.0;
    float3 normal = 0.0;
    float roughness = 0.0;
    float relief = 0.0;
    float total = 0.0;
    [loop] for (int i = 0; i < TERRAIN_LAYERS; ++i) {
        float w = weights[i];
        if (i >= count || w < 0.004) continue;
        float4 params = LayerParams[i];
        float layer = (float)i;

        // Top projection (texture v runs along +Z; the normal map's green is "up" = -v).
        float2 uvTop = input.worldPos.xz * params.x;
        TileSample tile = terrainTile(uvTop, dpx.xz * params.x, dpy.xz * params.x, TerrainOptions.y);
        float4 a = TERRAIN_SAMPLE(LayerAlbedo, tile, uvTop, layer);
        float4 n = TERRAIN_SAMPLE(LayerNormal, tile, uvTop, layer);
        float2 tn = (n.xy * 2.0 - 1.0) * params.z;
        float3 worldN = float3(geomN.x + tn.x, geomN.y, geomN.z - tn.y);

        if (steep > 0.0) {
            float4 sa = 0.0;
            float4 sn = 0.0;
            float3 sideN = 0.0;
            if (sideBlend.x > 0.01) {
                float2 uvX = float2(input.worldPos.z, -input.worldPos.y) * params.x;
                TileSample tx = terrainTile(uvX, float2(dpx.z, -dpx.y) * params.x, float2(dpy.z, -dpy.y) * params.x, TerrainOptions.y);
                float4 xa = TERRAIN_SAMPLE(LayerAlbedo, tx, uvX, layer);
                float4 xn = TERRAIN_SAMPLE(LayerNormal, tx, uvX, layer);
                float2 t2 = (xn.xy * 2.0 - 1.0) * params.z;
                sa += xa * sideBlend.x;
                sn += xn * sideBlend.x;
                sideN += float3(geomN.x, geomN.y + t2.y, geomN.z + t2.x) * sideBlend.x;
            }
            if (sideBlend.y > 0.01) {
                float2 uvZ = float2(input.worldPos.x, -input.worldPos.y) * params.x;
                TileSample tz = terrainTile(uvZ, float2(dpx.x, -dpx.y) * params.x, float2(dpy.x, -dpy.y) * params.x, TerrainOptions.y);
                float4 za = TERRAIN_SAMPLE(LayerAlbedo, tz, uvZ, layer);
                float4 zn = TERRAIN_SAMPLE(LayerNormal, tz, uvZ, layer);
                float2 t2 = (zn.xy * 2.0 - 1.0) * params.z;
                sa += za * sideBlend.y;
                sn += zn * sideBlend.y;
                sideN += float3(geomN.x + t2.x, geomN.y + t2.y, geomN.z) * sideBlend.y;
            }
            float norm = max((sideBlend.x > 0.01 ? sideBlend.x : 0.0) + (sideBlend.y > 0.01 ? sideBlend.y : 0.0), 1e-4);
            a = lerp(a, sa / norm, steep);
            n = lerp(n, sn / norm, steep);
            worldN = lerp(worldN, sideN / norm, steep);
        }

        // Height blend: where two layers meet, the one that stands higher shows through first.
        float h = lerp(1.0, 0.15 + 1.7 * a.a, params.w);
        float b = pow(w, 1.0 + 2.0 * params.w) * h * h;
        albedo += a.rgb * LayerTint[i].rgb * b;
        normal += worldN * b;
        roughness += params.y * n.a * b;
        relief += a.a * b;
        total += b;
    }
    if (total <= 0.0) {
        albedo = 0.5;
        normal = geomN;
        roughness = 0.9;
        total = 1.0;
    }
    s.albedo = albedo / total;
    s.alpha = 1.0;
    s.normal = normalize(normal / total);
    s.metallic = 0.0;
    s.roughness = roughness / total;
    s.occlusion = 1.0;
    s.emissive = 0.0;

    // Macro variation: large world-space blotches, so distant hills aren't one flat colour.
    if (TerrainOptions.z > 0.0) {
        float3 q = float3(input.worldPos.xz * 0.045, 0.3);
        float m = valueNoise(q) * 0.6 + valueNoise(q * 3.1 + 11.3) * 0.4;
        s.albedo *= lerp(1.0, 0.7 + 0.6 * m, TerrainOptions.z);
    }
#ifdef WEATHER
    gHolds = 1.0 - smoothstep(0.17, 0.36, s.roughness);
    gStream = 1.0 - smoothstep(0.09, 0.20, s.roughness);
    applyWeather(s.albedo, s.roughness, s.normal, s.occlusion, s.metallic, input.worldPos, geomN, 1.0, saturate(relief / total));
#endif

    float3 dndu = ddx(s.normal), dndv = ddy(s.normal);
    float variance = 0.25 * (dot(dndu, dndu) + dot(dndv, dndv));
    float a2 = saturate(pow2(s.roughness * s.roughness) + min(2.0 * variance, 0.18));
    s.roughness = clamp(sqrt(sqrt(a2)), 0.045, 1.0);
    return s;
}

#endif
