#include "terrain/TerrainLod.h"
#include <algorithm>

namespace sd::terrain {

namespace {

struct Leaf {
    int level, x, z;
};

float distanceToBox(const AABB& b, const vec3& p) { return glm::length(p - b.closestPoint(p)); }

AABB nodeBounds(const TerrainData& data, int level, int cx, int cz) {
    const vec2 cell = data.cellSize();
    const float size = static_cast<float>(TerrainData::kPatchQuads << level);
    float lo = 0.0f, hi = 0.0f;
    data.chunkRange(level, cx, cz, lo, hi);
    return {vec3(static_cast<float>(cx) * size * cell.x, lo, static_cast<float>(cz) * size * cell.y),
            vec3(static_cast<float>(cx + 1) * size * cell.x, hi, static_cast<float>(cz + 1) * size * cell.y)};
}

} // namespace

AABB chunkBounds(const TerrainData& data, const TerrainChunk& chunk) {
    AABB b = nodeBounds(data, chunk.level, chunk.x, chunk.z);
    b.min.y = chunk.minHeight;
    b.max.y = chunk.maxHeight;
    return b;
}

void selectChunks(const TerrainData& data, const vec3& cameraLocal, float lodDistance, std::vector<TerrainChunk>& out) {
    out.clear();
    const int levels = data.chunkLevels();
    if (levels <= 0) return;
    const float k = 1.5f * std::max(lodDistance, 0.05f);
    const vec2 cell = data.cellSize();

    std::vector<Leaf> leaves;
    std::vector<Leaf> stack{{levels - 1, 0, 0}};
    while (!stack.empty()) {
        const Leaf n = stack.back();
        stack.pop_back();
        const AABB b = nodeBounds(data, n.level, n.x, n.z);
        const float size = static_cast<float>(TerrainData::kPatchQuads << n.level) * std::max(cell.x, cell.y);
        if (n.level > 0 && distanceToBox(b, cameraLocal) < size * k) {
            for (int i = 0; i < 4; ++i) stack.push_back({n.level - 1, n.x * 2 + (i & 1), n.z * 2 + (i >> 1)});
        } else {
            leaves.push_back(n);
        }
    }

    // Restrict the tree: split any leaf that touches one more than a level finer, until
    // none does. `grid` holds the level of the leaf covering each finest-level cell.
    const int n0 = data.chunksPerSide(0);
    std::vector<int> grid(static_cast<size_t>(n0) * static_cast<size_t>(n0), 0);
    auto fill = [&]() {
        for (const Leaf& l : leaves) {
            const int span = 1 << l.level;
            for (int z = l.z * span; z < (l.z + 1) * span; ++z)
                for (int x = l.x * span; x < (l.x + 1) * span; ++x) grid[static_cast<size_t>(z) * static_cast<size_t>(n0) + static_cast<size_t>(x)] = l.level;
        }
    };
    auto levelAt = [&](int x, int z, int fallback) {
        if (x < 0 || z < 0 || x >= n0 || z >= n0) return fallback;
        return grid[static_cast<size_t>(z) * static_cast<size_t>(n0) + static_cast<size_t>(x)];
    };
    // Lowest level among the cells just outside one edge (0..3: -X, +X, -Z, +Z).
    auto edgeLevels = [&](const Leaf& l, int edge, int& lowest, int& highest) {
        const int span = 1 << l.level;
        const int x0 = l.x * span, z0 = l.z * span;
        lowest = highest = l.level;
        for (int i = 0; i < span; ++i) {
            int x = x0 + i, z = z0 + i;
            if (edge == 0) x = x0 - 1;
            else if (edge == 1) x = x0 + span;
            else if (edge == 2) z = z0 - 1;
            else z = z0 + span;
            const int v = levelAt(x, z, l.level);
            lowest = std::min(lowest, v);
            highest = std::max(highest, v);
        }
    };
    for (bool changed = true; changed;) {
        changed = false;
        fill();
        std::vector<Leaf> next;
        next.reserve(leaves.size());
        for (const Leaf& l : leaves) {
            bool split = false;
            for (int edge = 0; edge < 4 && !split && l.level > 1; ++edge) {
                int lowest = 0, highest = 0;
                edgeLevels(l, edge, lowest, highest);
                split = lowest < l.level - 1;
            }
            if (split) {
                for (int i = 0; i < 4; ++i) next.push_back({l.level - 1, l.x * 2 + (i & 1), l.z * 2 + (i >> 1)});
                changed = true;
            } else {
                next.push_back(l);
            }
        }
        leaves.swap(next);
    }
    fill();

    out.reserve(leaves.size());
    for (const Leaf& l : leaves) {
        TerrainChunk c;
        c.level = l.level;
        c.x = l.x;
        c.z = l.z;
        for (int edge = 0; edge < 4; ++edge) {
            int lowest = 0, highest = 0;
            edgeLevels(l, edge, lowest, highest);
            if (highest > l.level) c.stitch = static_cast<u8>(c.stitch | (1u << edge));
        }
        data.chunkRange(l.level, l.x, l.z, c.minHeight, c.maxHeight);
        out.push_back(c);
    }
    // A stable order (fine chunks first, then by position) so frames and tests repeat.
    std::sort(out.begin(), out.end(), [](const TerrainChunk& a, const TerrainChunk& b) {
        if (a.level != b.level) return a.level < b.level;
        return a.z != b.z ? a.z < b.z : a.x < b.x;
    });
}

std::vector<u16> patchIndices(int quads, u8 stitch) {
    std::vector<u16> out;
    if (quads < 2 || (quads & 1)) return out;
    out.reserve(static_cast<size_t>(quads) * static_cast<size_t>(quads) * 6);
    const int row = quads + 1;
    auto vertex = [&](int x, int z) { return static_cast<u16>(z * row + x); };
    // A 2 x 2 block on a stitched edge leaves out the midpoint of that side.
    for (int bz = 0; bz < quads; bz += 2)
        for (int bx = 0; bx < quads; bx += 2) {
            const u16 centre = vertex(bx + 1, bz + 1);
            u16 ring[8];
            int n = 0;
            ring[n++] = vertex(bx, bz);
            if (!(bx == 0 && (stitch & kStitchMinX))) ring[n++] = vertex(bx, bz + 1);
            ring[n++] = vertex(bx, bz + 2);
            if (!(bz + 2 == quads && (stitch & kStitchMaxZ))) ring[n++] = vertex(bx + 1, bz + 2);
            ring[n++] = vertex(bx + 2, bz + 2);
            if (!(bx + 2 == quads && (stitch & kStitchMaxX))) ring[n++] = vertex(bx + 2, bz + 1);
            ring[n++] = vertex(bx + 2, bz);
            if (!(bz == 0 && (stitch & kStitchMinZ))) ring[n++] = vertex(bx + 1, bz);
            if (n == 8) {
                // Match Jolt's height field diagonal so the drawn ground meets the feet on uneven cells.
                for (int z = bz; z < bz + 2; ++z)
                    for (int x = bx; x < bx + 2; ++x) {
                        const u16 v00 = vertex(x, z), v01 = vertex(x, z + 1), v11 = vertex(x + 1, z + 1), v10 = vertex(x + 1, z);
                        out.insert(out.end(), {v00, v01, v11, v00, v11, v10});
                    }
                continue;
            }
            // A fan joins the remaining vertices to the coarser neighbour.
            for (int i = 0; i < n; ++i) {
                out.push_back(centre);
                out.push_back(ring[i]);
                out.push_back(ring[(i + 1) % n]);
            }
        }
    return out;
}

} // namespace sd::terrain
