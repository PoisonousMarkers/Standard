#include "render/SeaWaves.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace sd {

namespace {

constexpr float kLongest = 4.2f;     // metres: the waves with the most height
constexpr float kSplit = 0.75f;      // metres: longer waves are the wide tile's
constexpr float kTension = 7.4e-5f;  // of water, over its density (m3/s2): ripples of a few cm run faster for it
constexpr float kAgainst = 0.06f;    // share of the waves' height that runs against the wind

// cos and sin of an angle, right to a thousandth: there are 32,000 of these a frame, and std::polar took half the time.
std::complex<float> turned(float angle) {
    const float turns = angle * (0.5f / math::kPi);
    const float x = turns - std::floor(turns + 0.5f);      // -0.5 .. 0.5 of a turn
    const auto wave = [](float t) {                        // sin of t turns, t -0.5 .. 0.5
        const float y = 8.0f * t - 16.0f * t * std::abs(t); // a parabola, then its error taken out
        return 0.225f * (y * std::abs(y) - y) + y;
    };
    const float c = x + 0.25f;
    return {wave(c > 0.5f ? c - 1.0f : c), wave(x)};
}

} // namespace

SeaWaves::SeaWaves() {
    constexpr int bits = 7;
    static_assert(1 << bits == kSize);
    for (int i = 0; i < kSize; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b) r |= ((i >> b) & 1) << (bits - 1 - b);
        m_order[static_cast<size_t>(i)] = r;
        const float a = 2.0f * math::kPi * static_cast<float>(i) / kSize;
        m_turns[static_cast<size_t>(i)] = {std::cos(a), std::sin(a)};
    }
    const size_t n = static_cast<size_t>(kSize) * kSize;
    size_t all = 0;
    for (int m = 0; m < kMips; ++m) all += (n >> (2 * m)) * 4;
    for (int t = 0; t < kTiles; ++t) {
        m_slope[t].resize(n);
        m_texels[static_cast<size_t>(t)].resize(all);
    }
    m_height.resize(n);
    m_scratch.resize(n);
    m_mip.resize(n);
}

void SeaWaves::build(float windAngle) {
    m_wind = windAngle;
    const float wind = glm::radians(windAngle);
    std::mt19937 random(20251);
    std::normal_distribution<float> normal;
    const float peak = 2.0f * math::kPi / kLongest, split = 2.0f * math::kPi / kSplit;
    double slopes = 0.0, heights = 0.0;
    for (int t = 0; t < kTiles; ++t) {
        auto& waves = m_waves[static_cast<size_t>(t)];
        waves.assign(static_cast<size_t>(kSize) * kSize, {});
        const float step = 2.0f * math::kPi / kMetres[static_cast<size_t>(t)];
        // Height of the wave with this k, as the wind raises it: as steep in every octave, none much longer
        // than the longest; long ones run with the wind, short ones every way.
        const auto raised = [&](float kx, float kz) {
            const float k = std::sqrt(kx * kx + kz * kz);
            if (k < 1e-4f) return 0.0f;
            float power = std::exp(-1.25f * (peak / k) * (peak / k)) / (k * k * k * k);
            const float over = std::log2(k / split); // the two tiles share the octave round the split
            const float wide = std::clamp(0.5f - over, 0.0f, 1.0f);
            power *= t == 0 ? wide : 1.0f - wide;
            const float end = static_cast<float>(kSize) * 0.5f * step; // nothing at the finest the tile can hold
            power *= std::clamp((end - k) / (0.35f * end), 0.0f, 1.0f);
            float turn = std::atan2(kz, kx) - wind;
            const float along = std::cos(turn), tight = math::lerp(5.0f, 1.2f, std::clamp(std::log2(k / peak) / 4.0f, 0.0f, 1.0f));
            power *= std::pow(std::max(0.5f + 0.5f * along, 0.0f), 2.0f * tight) * tight + (along < 0.0f ? kAgainst * kAgainst : 0.0f);
            return std::sqrt(power) * step;
        };
        const auto wrap = [](int i) { return i < kSize / 2 ? i : i - kSize; };
        for (int z = 0; z < kSize; ++z)
            for (int x = 0; x < kSize; ++x) {
                if (x == kSize / 2 || z == kSize / 2) continue; // has no partner that runs the other way
                Wave& w = waves[static_cast<size_t>(z * kSize + x)];
                w.kx = static_cast<float>(wrap(x)) * step;
                w.kz = static_cast<float>(wrap(z)) * step;
                const float k2 = w.kx * w.kx + w.kz * w.kz, k = std::sqrt(k2);
                w.frequency = std::sqrt(9.81f * k + kTension * k2 * k);
                w.to = Complex(normal(random), normal(random)) * raised(w.kx, w.kz);
            }
        for (int z = 0; z < kSize; ++z)
            for (int x = 0; x < kSize; ++x) {
                Wave& w = waves[static_cast<size_t>(z * kSize + x)];
                w.from = std::conj(waves[static_cast<size_t>(((kSize - z) % kSize) * kSize + (kSize - x) % kSize)].to);
                const double power = 2.0 * std::norm(w.to);
                slopes += power * static_cast<double>(w.kx * w.kx + w.kz * w.kz);
                if (t == 0) heights += power;
            }
    }
    const float scale = slopes > 0.0 ? static_cast<float>(1.0 / std::sqrt(slopes)) : 0.0f;
    m_heightSpread = std::max(static_cast<float>(std::sqrt(heights)) * scale, 1e-4f);
    for (auto& waves : m_waves)
        for (Wave& w : waves) {
            w.to *= scale;
            w.from *= scale;
        }
}

// Waves to places (an inverse Fourier transform without the division), rows then columns. Whole rows
// are added to one another, so that the compiler can take several numbers at a time.
void SeaWaves::transform(std::vector<Complex>& field) {
    for (int pass = 0; pass < 2; ++pass) {
        for (int z = 0; z < kSize; ++z)
            std::copy_n(&field[static_cast<size_t>(m_order[static_cast<size_t>(z)] * kSize)], kSize, &m_scratch[static_cast<size_t>(z * kSize)]);
        for (int half = 1; half < kSize; half *= 2)
            for (int first = 0; first < kSize; first += 2 * half)
                for (int i = 0; i < half; ++i) {
                    const Complex turn = m_turns[static_cast<size_t>(i * (kSize / (2 * half)))];
                    const float c = turn.real(), s = turn.imag();
                    auto* a = reinterpret_cast<float*>(&m_scratch[static_cast<size_t>((first + i) * kSize)]);
                    auto* b = reinterpret_cast<float*>(&m_scratch[static_cast<size_t>((first + i + half) * kSize)]);
                    for (int x = 0; x < 2 * kSize; x += 2) {
                        const float re = b[x] * c - b[x + 1] * s, im = b[x] * s + b[x + 1] * c;
                        b[x] = a[x] - re;
                        b[x + 1] = a[x + 1] - im;
                        a[x] += re;
                        a[x + 1] += im;
                    }
                }
        for (int z = 0; z < kSize; ++z)
            for (int x = 0; x < kSize; ++x) field[static_cast<size_t>(x * kSize + z)] = m_scratch[static_cast<size_t>(z * kSize + x)];
    }
}

void SeaWaves::update(float seconds, float windAngle) {
    if (windAngle != m_wind) build(windAngle);
    const size_t n = static_cast<size_t>(kSize) * kSize;
    constexpr Complex i(0.0f, 1.0f);
    for (int t = 0; t < kTiles; ++t) {
        const auto& waves = m_waves[static_cast<size_t>(t)];
        for (size_t j = 0; j < n; ++j) {
            const Wave& w = waves[j];
            const Complex turn = turned(w.frequency * seconds);
            const Complex h = w.to * std::conj(turn) + w.from * turn;
            // Two real fields at once: slope along x in the real part, along z in the other; the height likewise.
            m_slope[t][j] = i * h * w.kx - h * w.kz;
            if (t == 0) m_height[j] = h;
            else m_height[j] += i * h;
        }
        transform(m_slope[t]);
    }
    transform(m_height);

    constexpr float unit = 32767.0f / kRange;
    const auto pack = [](float v) { return static_cast<std::int16_t>(std::clamp(v, -32767.0f, 32767.0f)); };
    for (int t = 0; t < kTiles; ++t) {
        std::int16_t* out = m_texels[static_cast<size_t>(t)].data();
        for (size_t j = 0; j < n; ++j) {
            const Complex s = m_slope[t][j];
            const float h = (t == 0 ? m_height[j].real() : m_height[j].imag()) / m_heightSpread;
            m_mip[j] = vec4(s.real(), s.imag(), (s.real() * s.real() + s.imag() * s.imag()) / kRange, h);
        }
        for (int size = kSize; size >= 1; size /= 2) {
            const size_t count = static_cast<size_t>(size) * static_cast<size_t>(size);
            for (size_t j = 0; j < count; ++j)
                for (int c = 0; c < 4; ++c) *out++ = pack(m_mip[j][c] * unit);
            for (int z = 0; z < size / 2; ++z)
                for (int x = 0; x < size / 2; ++x) {
                    const size_t from = static_cast<size_t>(2 * z * size + 2 * x), below = from + static_cast<size_t>(size);
                    m_mip[static_cast<size_t>(z * (size / 2) + x)] = (m_mip[from] + m_mip[from + 1] + m_mip[below] + m_mip[below + 1]) * 0.25f;
                }
        }
    }
}

} // namespace sd
