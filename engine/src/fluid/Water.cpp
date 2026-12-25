#include "fluid/Water.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sd {

WaterWaves WaterWaves::build(float height, float length, float speed, float windAngle) {
    WaterWaves w;
    if (height <= 0.0f || length <= 0.0f) return w;
    // Each train is shorter, lower and turned a little off the wind. The amplitudes
    // follow the wavelengths (same steepness), scaled to add up to `height`.
    constexpr float kLength[kWaterWaveCount] = {1.0f, 0.63f, 0.41f, 0.27f, 0.17f, 0.11f};
    constexpr float kTurn[kWaterWaveCount] = {0.0f, 24.0f, -17.0f, 49.0f, -38.0f, 71.0f}; // degrees
    constexpr float kPhase[kWaterWaveCount] = {0.0f, 1.3f, 4.1f, 2.2f, 5.6f, 3.4f};
    float total = 0.0f;
    for (float l : kLength) total += l;
    for (int i = 0; i < kWaterWaveCount; ++i) {
        WaterWave& wave = w.waves[static_cast<size_t>(i)];
        const float angle = glm::radians(windAngle + kTurn[i]);
        wave.direction = {std::cos(angle), std::sin(angle)};
        const float lambda = length * kLength[i];
        wave.wavenumber = 2.0f * math::kPi / lambda;
        wave.frequency = std::sqrt(9.81f * wave.wavenumber) * speed; // deep water: longer waves run faster
        wave.amplitude = height * kLength[i] / total;
        wave.phase = kPhase[i];
    }
    return w;
}

float WaterWaves::height(float x, float z, float time) const {
    float h = 0.0f;
    for (const WaterWave& w : waves) {
        if (w.amplitude == 0.0f) continue;
        h += w.amplitude * std::sin((w.direction.x * x + w.direction.y * z) * w.wavenumber - w.frequency * time + w.phase);
    }
    return h;
}

float WaterWaves::sample(float x, float z, float time, vec3& normal) const {
    float h = 0.0f, dx = 0.0f, dz = 0.0f;
    for (const WaterWave& w : waves) {
        if (w.amplitude == 0.0f) continue;
        const float a = (w.direction.x * x + w.direction.y * z) * w.wavenumber - w.frequency * time + w.phase;
        h += w.amplitude * std::sin(a);
        const float slope = w.amplitude * w.wavenumber * std::cos(a);
        dx += slope * w.direction.x;
        dz += slope * w.direction.y;
    }
    normal = glm::normalize(vec3(-dx, 1.0f, -dz));
    return h;
}

float WaterWaves::maxHeight() const {
    float h = 0.0f;
    for (const WaterWave& w : waves) h += std::abs(w.amplitude);
    return h;
}

void RippleGrid::configure(int resolution, float cell) {
    resolution = std::clamp(resolution, 8, 1024);
    cell = std::max(cell, 1e-3f);
    if (resolution == m_resolution && cell == m_cell) return;
    m_resolution = resolution;
    m_cell = cell;
    const size_t n = static_cast<size_t>(resolution) * static_cast<size_t>(resolution);
    m_height.assign(n, 0.0f);
    m_previous.assign(n, 0.0f);
    m_scratch.assign(n, 0.0f);
    m_active = false;
    m_calmSteps = 0;
    ++m_revision;
}

void RippleGrid::clear() {
    std::fill(m_height.begin(), m_height.end(), 0.0f);
    std::fill(m_previous.begin(), m_previous.end(), 0.0f);
    if (m_active) ++m_revision;
    m_active = false;
    m_calmSteps = 0;
}

void RippleGrid::centreOn(vec2 xz) {
    if (m_resolution == 0) return;
    const float half = 0.5f * static_cast<float>(m_resolution) * m_cell;
    // Whole cells, so the heights never have to be resampled.
    const vec2 origin = glm::floor((xz - vec2(half)) / m_cell + 0.5f) * m_cell;
    if (origin == m_origin) return;
    const int sx = static_cast<int>(std::lround((origin.x - m_origin.x) / m_cell));
    const int sz = static_cast<int>(std::lround((origin.y - m_origin.y) / m_cell));
    m_origin = origin;
    if (!m_active) return;
    const int n = m_resolution;
    auto scroll = [&](std::vector<float>& field) {
        std::fill(m_scratch.begin(), m_scratch.end(), 0.0f);
        for (int z = 0; z < n; ++z) {
            const int fromZ = z + sz;
            if (fromZ < 0 || fromZ >= n) continue;
            const int x0 = std::max(0, -sx), x1 = std::min(n, n - sx);
            if (x0 >= x1) continue;
            std::memcpy(&m_scratch[static_cast<size_t>(z * n + x0)], &field[static_cast<size_t>(fromZ * n + x0 + sx)],
                        static_cast<size_t>(x1 - x0) * sizeof(float));
        }
        field.swap(m_scratch);
    };
    scroll(m_height);
    scroll(m_previous);
    ++m_revision;
}

void RippleGrid::disturb(vec2 xz, float radius, float depth) {
    if (m_resolution == 0 || depth == 0.0f) return;
    const int n = m_resolution;
    radius = std::max(radius, m_cell * 1.5f);
    const vec2 local = (xz - m_origin) / m_cell;
    const float r = radius / m_cell;
    const int x0 = std::max(1, static_cast<int>(std::floor(local.x - r))), x1 = std::min(n - 2, static_cast<int>(std::ceil(local.x + r)));
    const int z0 = std::max(1, static_cast<int>(std::floor(local.y - r))), z1 = std::min(n - 2, static_cast<int>(std::ceil(local.y + r)));
    bool touched = false;
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const float dx = static_cast<float>(x) - local.x, dz = static_cast<float>(z) - local.y;
            const float d = std::sqrt(dx * dx + dz * dz) / r;
            if (d >= 1.0f) continue;
            const float falloff = 0.5f + 0.5f * std::cos(d * math::kPi);
            // Moved now and before alike: a dent at rest. In the new height alone it would be a speed as
            // well, and the whole surface inside the ring would go on rising or sinking as one plate.
            const size_t at = static_cast<size_t>(z * n + x);
            m_height[at] -= depth * falloff;
            m_previous[at] -= depth * falloff;
            touched = true;
        }
    if (touched) {
        m_active = true;
        m_calmSteps = 0;
        ++m_revision;
    }
}

void RippleGrid::step(float dt, float speed, float damping) {
    if (!m_active || m_resolution == 0 || dt <= 0.0f) return;
    const int n = m_resolution;
    // The explicit scheme is stable while a ring crosses less than 0.7 cells per step.
    const float c = std::min(speed, 0.65f * m_cell / dt);
    const float k = c * c * dt * dt / (m_cell * m_cell);
    const float keep = std::exp(-std::max(damping, 0.0f) * dt);
    float biggest = 0.0f;
    constexpr int kEdge = 8; // cells over which rings die away at the window's edge
    for (int z = 1; z < n - 1; ++z) {
        const float* h = &m_height[static_cast<size_t>(z * n)];
        const float* up = h - n;
        const float* down = h + n;
        const float* previous = &m_previous[static_cast<size_t>(z * n)];
        float* out = &m_scratch[static_cast<size_t>(z * n)];
        const int edgeZ = std::min(z, n - 1 - z);
        for (int x = 1; x < n - 1; ++x) {
            const float laplacian = h[x - 1] + h[x + 1] + up[x] + down[x] - 4.0f * h[x];
            float next = h[x] + (h[x] - previous[x]) * keep + k * laplacian;
            const int edge = std::min(edgeZ, std::min(x, n - 1 - x));
            if (edge < kEdge) next *= static_cast<float>(edge) / static_cast<float>(kEdge);
            out[x] = next;
            biggest = std::max(biggest, std::abs(next));
        }
    }
    // The border stays at rest.
    for (int i = 0; i < n; ++i) {
        m_scratch[static_cast<size_t>(i)] = 0.0f;
        m_scratch[static_cast<size_t>((n - 1) * n + i)] = 0.0f;
        m_scratch[static_cast<size_t>(i * n)] = 0.0f;
        m_scratch[static_cast<size_t>(i * n + n - 1)] = 0.0f;
    }
    m_previous.swap(m_height);
    m_height.swap(m_scratch);
    ++m_revision;
    // Half a second below a tenth of a millimetre: at rest.
    m_calmSteps = biggest < 1e-4f ? m_calmSteps + 1 : 0;
    if (m_calmSteps > 30) clear();
}

float RippleGrid::height(vec2 xz) const {
    if (!m_active || m_resolution == 0) return 0.0f;
    const int n = m_resolution;
    const vec2 local = (xz - m_origin) / m_cell;
    const float last = static_cast<float>(n - 1);
    if (!(local.x >= 0.0f && local.y >= 0.0f && local.x < last && local.y < last)) return 0.0f; // outside, or NaN
    const int x = static_cast<int>(local.x), z = static_cast<int>(local.y);
    const float fx = local.x - static_cast<float>(x), fz = local.y - static_cast<float>(z);
    const float* h = &m_height[static_cast<size_t>(z * n + x)];
    return math::lerp(math::lerp(h[0], h[1], fx), math::lerp(h[n], h[n + 1], fx), fz);
}

} // namespace sd
