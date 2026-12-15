#pragma once
// Baked lighting: what the editor's "Bake Lighting" captures offline and saves next to
// the scene (<scene>.lighting), so games light a level without capturing it every frame.
//
//   - Reflection probes: one prefiltered cube map per ReflectionProbe entity (box
//     projected, blended into the camera probe at the box's edges).
//   - A light probe volume: a grid of irradiance probes (spherical harmonics, 3 bands)
//     over a LightProbeVolume entity's box; it replaces the flat ambient light inside it.
//
// The renderer uses them while the matching entities exist (keys are entity ids, which a
// scene keeps when it is loaded into an empty world):
//
//   scene.bakedLighting = BakedLighting::loadShared(BakedLighting::pathForScene("levels/cave.scene.json")); // levels/cave.lighting
//   // the Application hands Scene::bakedLighting to the renderer every frame
//
// Nothing here touches the GPU: the renderer uploads the data (Renderer::setBakedLighting).
#include "core/Types.h"
#include "math/Math.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace sd {

// Spherical harmonics up to band 2 (9 coefficients), RGB. Coefficient i is the
// projection of a function on the sphere onto the real SH basis function i, ordered
// (l, m) = (0,0) (1,-1) (1,0) (1,1) (2,-2) (2,-1) (2,0) (2,1) (2,2).
struct SH9 {
    std::array<vec3, 9> c{};
    bool operator==(const SH9&) const = default;
};

namespace sh {
// The 9 real SH basis functions at a unit direction.
std::array<float, 9> basis(const vec3& dir);
// Adds a radiance sample from `dir` (unit) with weight (solid angle) `weight`.
void addSample(SH9& sh, const vec3& dir, const vec3& radiance, float weight);
// The projected function at `dir` (L2 reconstruction of the radiance).
vec3 evaluate(const SH9& sh, const vec3& dir);
// Irradiance on a surface facing `normal` (cosine-convolved, Ramamoorthi & Hanrahan):
// a constant radiance L gives pi * L. Divide by pi for "ambient radiance".
vec3 irradiance(const SH9& sh, const vec3& normal);
// The band-0 and band-1 terms only (4 coefficients), the rest zeroed.
SH9 toL1(const SH9& sh);
SH9 lerp(const SH9& a, const SH9& b, float t);
SH9 scaled(const SH9& sh, float k);

// Cube map conventions (D3D / Vulkan, as the GPU addresses cube faces): faces
// +X -X +Y -Y +Z -Z; texel (x, y) of a size x size face, y = 0 at the top.
vec3 cubeDirection(int face, float x, float y, u32 size); // x, y in texels (centre = +0.5); normalised
float texelSolidAngle(u32 x, u32 y, u32 size);
// Projects a cube map (6 faces of size x size RGBA floats, face-major, rows top-down)
// onto SH, each texel weighted by its solid angle.
SH9 projectCube(const float* rgba, u32 size);
} // namespace sh

// One reflection probe's cube map: RGBA16F texels of every mip, mip-major then face
// (mip 0 faces +X..-Z, then mip 1...), rows top-down. Mip i is prefiltered for
// roughness i / (mips - 1).
struct BakedReflectionProbe {
    u32 key = 0;         // the ReflectionProbe entity's id
    vec3 position{0.0f}; // where it was captured from (the box projection centre)
    u32 size = 0;        // texels per face edge at mip 0
    u32 mips = 0;
    SH9 irradiance;      // the probe's mip 0 projected on SH (tools; the diffuse light at its centre)
    std::vector<u16> texels;

    // Half-floats a cube of this size and mip count holds.
    static size_t texelCount(u32 size, u32 mips);
    bool valid() const { return size > 0 && mips > 0 && texels.size() == texelCount(size, mips); }
};

// A grid of irradiance probes over a box: probe (x, y, z) sits at
// min + (max - min) * (x, y, z) / (counts - 1) (the centre for a count of 1).
struct BakedLightVolume {
    u32 key = 0;          // the LightProbeVolume entity's id
    vec3 min{0.0f}, max{0.0f};
    ivec3 counts{0};      // probes per axis (1..64)
    std::vector<SH9> probes; // x fastest, then y, then z

    bool valid() const;
    size_t index(int x, int y, int z) const;
    vec3 probePosition(int x, int y, int z) const;
    // Trilinear blend of the eight probes around `p` (clamped into the box).
    SH9 sample(const vec3& p) const;
};

struct BakedLighting {
    std::vector<BakedReflectionProbe> probes; // all the same size and mip count
    BakedLightVolume volume;                  // volume.valid() if there is one

    bool empty() const { return probes.empty() && !volume.valid(); }
    const BakedReflectionProbe* findProbe(u32 key) const;

    // Where a scene's baked lighting lives: "levels/cave.scene.json" -> "levels/cave.lighting"
    // (".json" and ".scene" dropped, ".lighting" added; next to the scene's .navmesh).
    static std::string pathForScene(const std::string& scenePath);
    // Binary file ("SDLB", version 1). False (and an error) if it can't be written / read.
    bool save(const std::string& path, std::string* error = nullptr) const;
    static bool load(const std::string& path, BakedLighting& out, std::string* error = nullptr);
    // load() into a shared object for Scene::bakedLighting; nullptr if the file is missing or bad.
    static std::shared_ptr<const BakedLighting> loadShared(const std::string& path);
};

// Half-float conversion (IEEE 754 binary16), for probe texels.
u16 floatToHalf(float f);
float halfToFloat(u16 h);

} // namespace sd
