#pragma once
// The surface of a WaterVolume: wind waves as a sum of sine wave trains, the same on the
// CPU (buoyancy, queries, tests) and in the shader, plus a grid of interactive ripples
// (the wave equation on a height field) for what objects and splashes do to the surface.
#include "core/Types.h"
#include "math/Math.h"
#include "render/Liquid.h"
#include <array>
#include <span>
#include <vector>

namespace sd {

struct WaterWaves {
    std::array<WaterWave, kWaterWaveCount> waves{};

    // height: metres from the resting surface to the highest crests. length: metres
    // between the longest waves' crests. speed: 1 = as deep water moves. windAngle:
    // degrees around Y the waves travel toward (0 = +X, 90 = +Z).
    static WaterWaves build(float height, float length, float speed, float windAngle);

    // Metres above the resting surface at world (x, z).
    float height(float x, float z, float time) const;
    // Height and the surface normal there (unit length, y up).
    float sample(float x, float z, float time, vec3& normal) const;
    // Sum of the amplitudes: no crest is higher.
    float maxHeight() const;
    bool calm() const { return maxHeight() <= 0.0f; }
};

// Ripples on a square window of the surface. The window can follow a point (the camera)
// over a lake that is larger than it: the heights scroll with it.
class RippleGrid {
public:
    // resolution: cells per side. cell: metres per cell.
    void configure(int resolution, float cell);
    int resolution() const { return m_resolution; }
    float cell() const { return m_cell; }
    // World (x, z) of the first height.
    vec2 origin() const { return m_origin; }
    // Centre the window on (x, z), in whole cells; what scrolls out is lost.
    void centreOn(vec2 xz);

    // Push the surface down (positive `depth`, metres) or up (negative) around (x, z),
    // fading out to nothing at `radius`. The dent then travels outwards as rings.
    void disturb(vec2 xz, float radius, float depth);
    // Advance by dt seconds. speed: m/s the rings travel (limited by the cell size).
    // damping: share of the motion lost per second.
    void step(float dt, float speed = 2.5f, float damping = 0.6f);

    // Metres above the resting surface at world (x, z); 0 outside the window.
    float height(vec2 xz) const;
    std::span<const float> heights() const { return m_height; }
    // False while the whole window is at rest (nothing to step, draw or upload).
    bool active() const { return m_active; }
    // Changes whenever the heights do.
    u32 revision() const { return m_revision; }
    void clear();

private:
    int m_resolution = 0;
    float m_cell = 0.1f;
    vec2 m_origin{0.0f};
    std::vector<float> m_height, m_previous, m_scratch;
    bool m_active = false;
    u32 m_revision = 0;
    int m_calmSteps = 0;
};

} // namespace sd
