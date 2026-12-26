#pragma once
// Heightmap terrain data: heights, painted material weights and foliage instances, on the
// CPU. A Terrain component (terrain/Terrain.h) shares one of these with the renderer, the
// physics and the editor's brushes.
//
//   TerrainData data(257, {200, 200}, 40);          // 257 x 257 samples, 200 m square, 40 m tall
//   terrain::raise(data, {.center = {100, 100}, .radius = 20}, 5.0f);   // terrain/TerrainTools.h
//   float h = data.height(100, 100);                // metres above the terrain's origin
//   data.save("levels/valley.terrain");
//
// Space: local metres. x runs 0..size.x, z runs 0..size.y, y is up; sample (ix, iz) sits at
// (ix, iz) * cellSize(). Heights are 16 bit (0..heightScale). Every sample has up to eight
// material weights (bytes, summing to 255).
//
// Changes are tracked per channel with a revision counter and the rectangle of samples
// they touched, so each consumer (GPU textures, collision, navmesh) updates only what
// changed: remember revision(channel), later ask dirtySince(channel, thatRevision).
#include "core/Types.h"
#include "math/Geometry.h"
#include "math/Math.h"
#include <array>
#include <span>
#include <string>
#include <vector>

namespace sd {

// A rectangle of samples: x0 <= x < x1, z0 <= z < z1.
struct TerrainRect {
    int x0 = 0, z0 = 0, x1 = 0, z1 = 0;

    bool empty() const { return x1 <= x0 || z1 <= z0; }
    int width() const { return x1 > x0 ? x1 - x0 : 0; }
    int depth() const { return z1 > z0 ? z1 - z0 : 0; }
    size_t count() const { return static_cast<size_t>(width()) * static_cast<size_t>(depth()); }
    // The smallest rectangle holding both (an empty one doesn't count).
    TerrainRect merged(const TerrainRect& o) const;
    TerrainRect clipped(const TerrainRect& bounds) const;
    TerrainRect grown(int samples) const { return {x0 - samples, z0 - samples, x1 + samples, z1 + samples}; }
    bool contains(const TerrainRect& o) const { return o.x0 >= x0 && o.z0 >= z0 && o.x1 <= x1 && o.z1 <= z1; }
    friend bool operator==(const TerrainRect&, const TerrainRect&) = default;
};

// One placed plant / rock. `layer` indexes the terrain's FoliageLayer list.
struct FoliageInstance {
    vec3 position{0.0f}; // local metres; y follows the ground
    float scale = 1.0f;
    float rotation = 0.0f; // radians around +Y
    u32 layer = 0;
    friend bool operator==(const FoliageInstance&, const FoliageInstance&) = default;
};

// A copy of everything inside a rectangle (heights, weights, the foliage of the cells it
// touches): what the editor's undo stores before and after a brush stroke.
struct TerrainRegion {
    TerrainRect rect;
    std::vector<u16> heights;
    std::vector<u8> splat; // kMaxLayers bytes per sample
    struct Cell {
        int index = 0;
        std::vector<FoliageInstance> instances;
    };
    std::vector<Cell> foliage;
    size_t bytes() const;
};

enum class TerrainChannel : u8 { Height, Splat, Foliage };

class TerrainData {
public:
    static constexpr int kMaxLayers = 8;
    static constexpr int kPatchQuads = 32;      // a render chunk is 33 x 33 vertices
    static constexpr u32 kFileMagic = 0x52544453; // "SDTR"
    static constexpr u32 kFileVersion = 1;
    static constexpr float kFoliageCell = 16.0f; // metres; foliage is stored in a grid of such cells

    TerrainData() : TerrainData(129, vec2(100.0f), 20.0f) {}
    TerrainData(int resolution, vec2 size, float heightScale);

    // Resolutions are kPatchQuads * 2^n + 1: 33, 65, 129, 257, 513, 1025, 2049.
    static int validResolution(int wanted);

    int resolution() const { return m_resolution; }
    vec2 size() const { return m_size; }
    float heightScale() const { return m_heightScale; }
    vec2 cellSize() const { return m_size / static_cast<float>(m_resolution - 1); }
    TerrainRect fullRect() const { return {0, 0, m_resolution, m_resolution}; }
    // Local bounds: the footprint, and the lowest to the highest sample.
    AABB bounds() const;

    // Change the footprint / height range: the shape stays, scaled (foliage moves along).
    void setDimensions(vec2 size, float heightScale);
    // Change the sample count: heights and weights are resampled (bilinear).
    void setResolution(int resolution);

    // --- Heights ---
    u16 rawHeight(int ix, int iz) const { return m_heights[index(ix, iz)]; }
    float sampleHeight(int ix, int iz) const { return static_cast<float>(rawHeight(ix, iz)) * m_heightScale / 65535.0f; }
    std::span<const u16> rawHeights() const { return m_heights; }
    // Height in metres at a local position (bilinear; positions outside are clamped to the edge).
    float height(float x, float z) const;
    // Height on the full-resolution triangles used for drawing and collision.
    float surfaceHeight(float x, float z) const;
    // Unit surface normal at a local position.
    vec3 normal(float x, float z) const;
    // Slope in degrees (0 flat .. 90 vertical).
    float slope(float x, float z) const;
    // First hit of a ray (local space, normalized direction) within maxDistance.
    bool raycast(const Ray& ray, float maxDistance, float& distance, vec3* hitNormal = nullptr) const;

    // Copy a rectangle out / in, in metres, row by row (rect.width() values per row). The
    // rectangle is clipped to the terrain; `out` / `values` are for the rectangle as given.
    void getHeights(const TerrainRect& rect, std::vector<float>& out) const;
    void setHeights(const TerrainRect& rect, std::span<const float> values);
    void setRawHeights(const TerrainRect& rect, std::span<const u16> values);
    // Lowest / highest height (metres) of the render chunk (cx, cz) at a quadtree level:
    // level 0 chunks are kPatchQuads cells wide, each level above twice that.
    void chunkRange(int level, int cx, int cz, float& minHeight, float& maxHeight) const;
    int chunkLevels() const { return static_cast<int>(m_ranges.size()); } // levels of the quadtree
    int chunksPerSide(int level = 0) const { return ((m_resolution - 1) / kPatchQuads) >> level; }

    // --- Material weights ---
    // The kMaxLayers weights of a sample (sum 255).
    const u8* splat(int ix, int iz) const { return &m_splat[index(ix, iz) * kMaxLayers]; }
    std::span<const u8> rawSplat() const { return m_splat; }
    // Weight (0..1) of a layer at a local position (nearest sample).
    float layerWeight(int layer, float x, float z) const;
    // The layer with the largest weight at a local position.
    int dominantLayer(float x, float z) const;
    // Set the weights of a rectangle (kMaxLayers bytes per sample); each sample is rescaled to sum 255.
    void setSplat(const TerrainRect& rect, std::span<const u8> values);
    // Everything layer 0.
    void clearSplat();

    // --- Foliage ---
    int foliageCellsPerSide() const { return m_foliageCells; }
    int foliageCellAt(float x, float z) const;
    const std::vector<FoliageInstance>& foliageCell(int cell) const { return m_foliage[static_cast<size_t>(cell)]; }
    size_t foliageCount() const;
    // Number of instances of one layer.
    size_t foliageCount(u32 layer) const;
    // Adds an instance (y is set to the ground).
    void addFoliage(FoliageInstance instance);
    // Removes the instances inside a circle (layer < 0: of every layer); returns how many.
    int removeFoliage(vec2 center, float radius, int layer = -1);
    // Removes every instance of a layer and renumbers the layers above it (a layer was deleted).
    void removeFoliageLayer(u32 layer);
    void clearFoliage();
    // Calls fn(const FoliageInstance&) for every instance.
    template <typename Fn> void forEachFoliage(Fn&& fn) const {
        for (const auto& cell : m_foliage)
            for (const FoliageInstance& f : cell) fn(f);
    }

    // --- Change tracking ---
    u64 revision(TerrainChannel channel) const { return m_revision[static_cast<size_t>(channel)]; }
    // The rectangle of samples changed after `revision` (empty if nothing did; the whole
    // terrain if the history doesn't reach back that far).
    TerrainRect dirtySince(TerrainChannel channel, u64 revision) const;
    void markDirty(TerrainChannel channel, const TerrainRect& rect);
    // Changes when the resolution or the dimensions change (consumers then start over).
    u64 layoutRevision() const { return m_layoutRevision; }
    // While a stroke is being painted (the editor holds the mouse) costly consumers such as
    // the collision shape wait: beginEdit() ... endEdit().
    void beginEdit() { ++m_editing; }
    void endEdit() { if (m_editing > 0) --m_editing; }
    bool editing() const { return m_editing > 0; }

    // --- Undo ---
    TerrainRegion capture(const TerrainRect& rect) const;
    void restore(const TerrainRegion& region);

    // --- Files ---
    // The sidecar file: versioned binary with heights, weights and foliage. Full paths.
    bool save(const std::string& fullPath) const;
    bool load(const std::string& fullPath);
    // The same, to / from memory.
    std::vector<u8> serialize() const;
    bool deserialize(std::span<const u8> bytes);
    // Heights from a greyscale image (PNG 16 bit or 8 bit, any size; resampled to the
    // resolution, black = 0, white = heightScale).
    bool importHeightmap(std::span<const u8> imageFileBytes);
    bool importHeightmapFile(const std::string& fullPath);
    void setHeightsFromImage(std::span<const u16> pixels, int width, int height);

    // World-space rectangle helpers: the samples a local-space box (min/max x, z) touches.
    TerrainRect rectFor(vec2 min, vec2 max) const;

private:
    size_t index(int ix, int iz) const { return static_cast<size_t>(iz) * static_cast<size_t>(m_resolution) + static_cast<size_t>(ix); }
    void allocate();
    void updateRanges(const TerrainRect& rect);
    void snapFoliage(const TerrainRect& rect);
    void rebinFoliage(std::vector<FoliageInstance> all);

    int m_resolution = 0;
    vec2 m_size{100.0f};
    float m_heightScale = 20.0f;
    std::vector<u16> m_heights;
    std::vector<u8> m_splat;
    int m_foliageCells = 1;
    std::vector<std::vector<FoliageInstance>> m_foliage;

    struct Range {
        u16 min = 0, max = 0;
    };
    std::vector<std::vector<Range>> m_ranges; // [level][cz * chunksPerSide(level) + cx]

    struct DirtyEntry {
        u64 revision;
        TerrainRect rect;
    };
    std::array<u64, 3> m_revision{1, 1, 1};
    std::array<u64, 3> m_historyStart{0, 0, 0}; // changes at or before this revision are no longer itemised
    std::array<std::vector<DirtyEntry>, 3> m_dirty;
    u64 m_layoutRevision = 1;
    int m_editing = 0;
};

} // namespace sd
