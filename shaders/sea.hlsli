// Open water: the wind sea out of SeaWaves.h over the wave trains of water.hlsli, and the ground under it.
// Shared by water.vert.hlsl and water.frag.hlsl, which declare SeaTiles and SeaBed first.
#ifndef SD_SEA_HLSLI
#define SD_SEA_HLSLI

static const float2 kSeaTile = float2(23.0, 4.7);  // SeaWaves::kMetres
static const float kSeaRange = 5.0;                // SeaWaves::kRange

// World height of the ground under the sea.
float seaGround(float2 xz) {
    if (SeaBedHeight.y <= 0.0) return WaterCentre.y - WaterShape.z;
    return SeaBedHeight.x + SeaBedHeight.y * SeaBed.SampleLevel(SeaBedSampler, (xz - SeaBedAt.xy) * SeaBedAt.zw, 0).r;
}

// Waves grow small where the ground comes up. x: the long trains, y: the short waves.
float2 seaShallows(float depth) { return float2(0.08 + 0.92 * saturate(depth * 3.0), 0.22 + 0.78 * saturate(depth * 9.0)); }

// Gusts: patches some tens of metres wide where the wind ruffles the water, and smoother water between them.
float seaRuffle(float2 xz, float time) {
    float2 along = float2(dot(xz, SeaWind.xy) - time * 1.6, dot(xz, float2(-SeaWind.y, SeaWind.x)));
    float n = valueNoise(float3(along.x * 0.021, along.y * 0.043, time * 0.03)) * 0.65 + valueNoise(float3(along.x * 0.07, along.y * 0.16, 7.0 + time * 0.05)) * 0.35;
    return lerp(0.38, 1.25, smoothstep(0.25, 0.72, n));
}

#endif
