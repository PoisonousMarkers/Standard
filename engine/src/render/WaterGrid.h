#pragma once
// The grid a water volume's surface is drawn with. Its vertices are made in water.vert.hlsl
// from their index, so this is only a handful of numbers: the same maths on the CPU, for
// the renderer's counts and the tests.
//
// A volume up to 160 m across is an even grid. On larger water (a lake, the sea) an even
// grid would be too coarse to show waves (5.6 m cells at 900 m), so there the lines of the
// grid are close together around the camera and spread out with distance. It is still one
// rectangular grid, so there are no seams, and one draw.
#include "core/Types.h"
#include "math/Math.h"
#include <algorithm>
#include <cmath>

namespace sd {

struct WaterGrid {
    static constexpr u32 kMaxCells = 160;       // per side of an even grid
    static constexpr float kCell = 0.2f;        // metres per cell where an even grid can afford it
    static constexpr float kLargeSize = 160.0f; // metres: volumes longer than this follow the camera
    static constexpr float kCoreCell = 0.5f;    // metres per cell around the camera
    static constexpr float kCoreCells = 16.0f;  // of that size, to either side
    // From there on a cell is this much wider than the one before it, so that its width
    // is about 3.5% of its distance.
    static constexpr float kGrowth = 0.035f;

    vec2 half{1.0f};       // of the volume, metres
    ivec2 cells{8};        // along the volume's x and z
    vec2 centre{0.0f};     // where the lines are closest together, in the volume's own axes
    vec2 before{0.0f};     // cells between the -half side and the centre
    bool followsCamera = false;

    // size: of the volume. eye: the camera in the volume's own axes (x, z).
    static WaterGrid build(const vec2& size, const vec2& eye) {
        WaterGrid g;
        g.half = size * 0.5f;
        const float longest = std::max(size.x, size.y);
        if (longest <= kLargeSize) {
            g.cells = ivec2(static_cast<int>(std::clamp(static_cast<u32>(std::ceil(longest / kCell)), 8u, kMaxCells)));
            return g;
        }
        g.followsCamera = true;
        // In whole cells: the lines near the camera stay where they are in the world while it
        // moves, or the waves would swim.
        g.centre = glm::clamp(glm::floor(eye / kCoreCell + 0.5f) * kCoreCell, -g.half, g.half);
        for (int axis = 0; axis < 2; ++axis) {
            g.before[axis] = cellsTo(g.half[axis] + g.centre[axis]);
            g.cells[axis] = static_cast<int>(g.before[axis] + cellsTo(g.half[axis] - g.centre[axis]));
        }
        return g;
    }

    // Metres from the centre to the k-th line beside it (k >= 0), and the width of a cell there.
    static float reach(float k) {
        const float outer = std::max(k - kCoreCells, 0.0f);
        return (std::min(k, kCoreCells) + (std::exp(outer * kGrowth) - 1.0f) / kGrowth) * kCoreCell;
    }
    static float cellAt(float k) { return kCoreCell * std::exp(std::max(k - kCoreCells, 0.0f) * kGrowth); }

    // Place of line i (0 .. cells[axis]) along an axis of the volume, in metres.
    float line(int axis, int i) const {
        if (!followsCamera) return (static_cast<float>(i) / static_cast<float>(cells[axis]) * 2.0f - 1.0f) * half[axis];
        const float k = static_cast<float>(i) - before[axis];
        const float at = centre[axis] + (k < 0.0f ? -reach(-k) : reach(k));
        return std::clamp(at, -half[axis], half[axis]);
    }

    u32 triangles() const { return static_cast<u32>(cells.x) * static_cast<u32>(cells.y) * 2u; }

private:
    // The fewest lines that get `distance` metres away from the centre.
    static float cellsTo(float distance) {
        const float d = distance / kCoreCell;
        const float k = d <= kCoreCells ? d : kCoreCells + std::log(1.0f + (d - kCoreCells) * kGrowth) / kGrowth;
        float whole = std::ceil(k);
        if (reach(whole) < distance) whole += 1.0f; // rounding
        return whole;
    }
};

} // namespace sd
