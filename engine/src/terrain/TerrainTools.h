#pragma once
// Sculpting, painting and scattering on a TerrainData: what the editor's brushes do, also
// usable from game code and scripts. Positions are local metres (see TerrainData.h).
// Every function returns the rectangle of samples it changed (empty if none).
//
//   TerrainBrush brush{.center = {50, 50}, .radius = 8, .strength = 1, .falloff = 0.5f};
//   terrain::raise(data, brush, 2.0f);      // a 2 m hill
//   terrain::smooth(data, brush);
//   terrain::paint(data, brush, 1);         // material layer 1
//   terrain::placeFoliage(data, brush, 0, grassLayer, seed);
#include "terrain/Terrain.h"
#include "terrain/TerrainData.h"
#include <span>

namespace sd {

struct TerrainBrush {
    vec2 center{0.0f};      // local x, z
    float radius = 5.0f;    // metres
    float strength = 1.0f;  // 0..1 multiplier
    float falloff = 0.5f;   // 0 = hard disc .. 1 = smooth all the way to the centre

    // 0..1 at a local position: 1 in the core, fading to 0 at the radius.
    float weight(float x, float z) const;
};

namespace terrain {

// The samples a brush can touch.
TerrainRect brushRect(const TerrainData& data, const TerrainBrush& brush);

// Adds `amount` metres at the brush centre (negative lowers), less toward the edge.
TerrainRect raise(TerrainData& data, const TerrainBrush& brush, float amount);
// Moves each sample toward the average of its neighbours.
TerrainRect smooth(TerrainData& data, const TerrainBrush& brush);
// Moves each sample toward `targetHeight` (metres); strength 1 reaches it in the core.
TerrainRect flatten(TerrainData& data, const TerrainBrush& brush, float targetHeight);
// Adds fBm noise of +- amplitude metres; `frequency` in cycles per metre.
TerrainRect noise(TerrainData& data, const TerrainBrush& brush, float amplitude, float frequency = 0.05f, u32 seed = 1);
// Thermal erosion: material slides down slopes steeper than `talusDegrees`.
TerrainRect erode(TerrainData& data, const TerrainBrush& brush, int iterations = 4, float talusDegrees = 35.0f);
// Moves weight to `layer` (the others shrink in proportion; weights keep summing to 1).
TerrainRect paint(TerrainData& data, const TerrainBrush& brush, int layer);

// Fractal noise in [0, 1].
float fbm(vec2 p, int octaves = 5, u32 seed = 1, float lacunarity = 2.0f, float gain = 0.5f);

// Whole-terrain generation: fBm hills, optionally with a valley carved along Z through the middle.
struct TerrainGenerate {
    u32 seed = 1;
    float frequency = 0.012f; // cycles per metre of the largest features
    int octaves = 6;
    float amplitude = 1.0f;   // fraction of heightScale the hills use
    float valley = 0.0f;      // 0 none .. 1: a deep valley along Z through the middle
    float valleyWidth = 0.25f; // fraction of size.x
};
void generateFbm(TerrainData& data, const TerrainGenerate& params = {});

// Painting by rule, in order: where a rule matches (slope in degrees, height in local
// metres) its layer takes over, blending over `blend` degrees / metres at the limits.
struct TerrainPaintRule {
    int layer = 0;
    float minSlope = 0.0f, maxSlope = 90.0f;
    float minHeight = -1.0e6f, maxHeight = 1.0e6f;
    float blend = 4.0f;
    float noise = 0.0f; // 0..1: breaks up the border with noise
};
void autoPaint(TerrainData& data, std::span<const TerrainPaintRule> rules, u32 seed = 1);

// True if an instance of `layer` may stand at a local position (slope, height, material).
bool foliageAllowed(const TerrainData& data, const FoliageLayer& layer, float x, float z);
// Scatters instances of foliage layer `layerIndex` inside the brush: about
// density * strength * area of them, kept only where foliageAllowed(). The same seed and
// brush give the same instances. Returns how many were added.
int placeFoliage(TerrainData& data, const TerrainBrush& brush, u32 layerIndex, const FoliageLayer& layer, u32 seed);
// Removes instances inside the brush (layerIndex < 0: every layer). Returns how many.
int eraseFoliage(TerrainData& data, const TerrainBrush& brush, int layerIndex = -1);
// Scatters a layer over the whole terrain (replacing its instances); `densityScale`
// multiplies the layer's density. Returns how many were placed.
int scatterFoliage(TerrainData& data, u32 layerIndex, const FoliageLayer& layer, u32 seed, float densityScale = 1.0f);

} // namespace terrain

} // namespace sd
