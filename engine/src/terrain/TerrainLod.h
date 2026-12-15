#pragma once
// Level of detail for terrain rendering: a quadtree of chunks, each drawn with the same
// 33 x 33 vertex patch, finer near the camera. Neighbouring chunks differ by at most one
// level, and a chunk next to a coarser one uses an index buffer that skips every other
// vertex along that edge, so the surface has no cracks. CPU only (the renderer and the
// tests use it).
#include "terrain/TerrainData.h"
#include <vector>

namespace sd {

// Edges of a chunk whose neighbour is one level coarser.
enum TerrainStitch : u8 {
    kStitchMinX = 1 << 0,
    kStitchMaxX = 1 << 1,
    kStitchMinZ = 1 << 2,
    kStitchMaxZ = 1 << 3,
};

struct TerrainChunk {
    int level = 0;  // 0 = finest: one vertex per sample; each level above doubles the spacing
    int x = 0;      // chunk coordinates at that level
    int z = 0;
    u8 stitch = 0;  // TerrainStitch bits
    float minHeight = 0.0f, maxHeight = 0.0f; // metres, for culling

    // First sample and samples between vertices.
    int sampleX() const { return (x * TerrainData::kPatchQuads) << level; }
    int sampleZ() const { return (z * TerrainData::kPatchQuads) << level; }
    int step() const { return 1 << level; }
};

namespace terrain {

// Chooses the chunks to draw for a camera at `cameraLocal` (terrain space). A chunk is
// split while the camera is closer than 1.5 * lodDistance times its size. The result
// covers the terrain exactly once, with stitch flags set.
void selectChunks(const TerrainData& data, const vec3& cameraLocal, float lodDistance, std::vector<TerrainChunk>& out);

// Local-space bounds of a chunk.
AABB chunkBounds(const TerrainData& data, const TerrainChunk& chunk);

// Triangle list for a (quads + 1)^2 vertex grid (vertex index = z * (quads + 1) + x),
// counter-clockwise seen from +Y. Edges named in `stitch` use only the even vertices.
// `quads` must be even.
std::vector<u16> patchIndices(int quads, u8 stitch);

} // namespace terrain

} // namespace sd
