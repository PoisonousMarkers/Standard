#pragma once
// The short waves of open water, as pictures that tile: a wind sea built from its spectrum, every
// wave running at its own speed as real ones do. Two tiles, a wide one for waves of 20 m to 0.6 m
// and a narrow one for those down to a hand's breadth. Only for how water looks: what floats goes
// by the wave trains of fluid/Water.h.
//
// A texel holds slope along x and z, the square of the slope, and the height. The small mips keep
// the mean of the squares: what a distant pixel can't show of the slopes it still knows the spread
// of, and turns into roughness instead of flicker.
#include "core/Types.h"
#include "math/Math.h"
#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace sd {

class SeaWaves {
public:
    static constexpr int kSize = 128, kTiles = 2, kMips = 8;
    static constexpr std::array<float, kTiles> kMetres{23.0f, 4.7f};
    // Stored values are in multiples of the whole sea's spread of slopes (height: of the wide
    // tile's spread of heights), 1 in the texture being this many of them.
    static constexpr float kRange = 5.0f;

    SeaWaves();
    // The sea at this time. windAngle: degrees round Y the waves run to, as WaterVolume has it.
    void update(float seconds, float windAngle);

    // RGBA, 16 bits signed, all mips of one tile behind one another, the largest first.
    const std::vector<std::int16_t>& texels(int tile) const { return m_texels[static_cast<size_t>(tile)]; }
    // Spread (rms) of the wide tile's heights in metres, when the spread of all slopes is 1.
    float heightSpread() const { return m_heightSpread; }

private:
    using Complex = std::complex<float>;
    struct Wave {
        Complex to{}, from{}; // the wave running along k, and the one against it
        float kx = 0.0f, kz = 0.0f, frequency = 0.0f;
    };
    void build(float windAngle);
    void transform(std::vector<Complex>& field);

    std::array<std::vector<Wave>, kTiles> m_waves;
    std::array<std::vector<std::int16_t>, kTiles> m_texels;
    std::vector<Complex> m_slope[kTiles], m_height, m_scratch;
    std::array<Complex, kSize> m_turns{};
    std::array<int, kSize> m_order{};
    std::vector<vec4> m_mip;
    float m_wind = 1.0e9f, m_heightSpread = 1.0f;
};

} // namespace sd
