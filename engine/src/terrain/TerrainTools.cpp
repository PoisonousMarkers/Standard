#include "terrain/TerrainTools.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sd {

namespace {

u32 hash32(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float lattice(int x, int y, u32 seed) {
    const u32 h = hash32(static_cast<u32>(x) * 0x9E3779B1U ^ hash32(static_cast<u32>(y) + seed * 0x85EBCA6BU));
    return static_cast<float>(h & 0xFFFFFF) / static_cast<float>(0xFFFFFF);
}

// Smooth value noise in [0, 1].
float valueNoise(vec2 p, u32 seed) {
    const float fx = std::floor(p.x), fy = std::floor(p.y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    float tx = p.x - fx, ty = p.y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    return glm::mix(glm::mix(lattice(ix, iy, seed), lattice(ix + 1, iy, seed), tx),
                    glm::mix(lattice(ix, iy + 1, seed), lattice(ix + 1, iy + 1, seed), tx), ty);
}

// Small deterministic generator (xorshift) for scattering.
struct Rng {
    u32 state;
    explicit Rng(u32 seed) : state(hash32(seed) | 1u) {}
    float next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state & 0xFFFFFF) / static_cast<float>(0x1000000);
    }
};

float smoothRange(float v, float lo, float hi, float blend) {
    blend = std::max(blend, 1.0e-4f);
    const float a = std::clamp((v - (lo - blend * 0.5f)) / blend, 0.0f, 1.0f);
    const float b = std::clamp(((hi + blend * 0.5f) - v) / blend, 0.0f, 1.0f);
    return std::min(a, b);
}

FoliageInstance makeInstance(const FoliageLayer& layer, u32 layerIndex, float x, float z, Rng& rng) {
    FoliageInstance f;
    f.position = vec3(x, 0.0f, z);
    f.scale = glm::mix(layer.scale.x, layer.scale.y, rng.next());
    f.rotation = layer.randomRotation ? rng.next() * 6.2831853f : 0.0f;
    f.layer = layerIndex;
    return f;
}

} // namespace

float TerrainBrush::weight(float x, float z) const {
    if (radius <= 0.0f) return 0.0f;
    const float d = glm::length(vec2(x, z) - center) / radius;
    if (d >= 1.0f) return 0.0f;
    const float inner = 1.0f - std::clamp(falloff, 0.0f, 1.0f);
    if (d <= inner) return 1.0f;
    const float t = (d - inner) / std::max(1.0f - inner, 1.0e-5f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

namespace terrain {

TerrainRect brushRect(const TerrainData& data, const TerrainBrush& brush) {
    return data.rectFor(brush.center - brush.radius, brush.center + brush.radius);
}

namespace {

// Runs fn(x, z, weight, height&) over the brush and writes the heights back.
template <typename Fn> TerrainRect sculpt(TerrainData& data, const TerrainBrush& brush, Fn&& fn) {
    const TerrainRect rect = brushRect(data, brush);
    if (rect.empty() || brush.strength == 0.0f) return {};
    std::vector<float> heights;
    data.getHeights(rect, heights);
    const vec2 cell = data.cellSize();
    bool any = false;
    for (int z = rect.z0; z < rect.z1; ++z)
        for (int x = rect.x0; x < rect.x1; ++x) {
            const float w = brush.weight(static_cast<float>(x) * cell.x, static_cast<float>(z) * cell.y) * brush.strength;
            if (w <= 0.0f) continue;
            fn(x, z, w, heights[static_cast<size_t>(z - rect.z0) * static_cast<size_t>(rect.width()) + static_cast<size_t>(x - rect.x0)]);
            any = true;
        }
    if (!any) return {};
    data.setHeights(rect, heights);
    return rect;
}

} // namespace

TerrainRect raise(TerrainData& data, const TerrainBrush& brush, float amount) {
    return sculpt(data, brush, [&](int, int, float w, float& h) { h += amount * w; });
}

TerrainRect flatten(TerrainData& data, const TerrainBrush& brush, float targetHeight) {
    return sculpt(data, brush, [&](int, int, float w, float& h) { h = glm::mix(h, targetHeight, std::min(w, 1.0f)); });
}

TerrainRect noise(TerrainData& data, const TerrainBrush& brush, float amplitude, float frequency, u32 seed) {
    const vec2 cell = data.cellSize();
    return sculpt(data, brush, [&](int x, int z, float w, float& h) {
        const vec2 p = vec2(static_cast<float>(x) * cell.x, static_cast<float>(z) * cell.y) * frequency;
        h += amplitude * (fbm(p, 4, seed) * 2.0f - 1.0f) * w;
    });
}

TerrainRect smooth(TerrainData& data, const TerrainBrush& brush) {
    const TerrainRect rect = brushRect(data, brush);
    if (rect.empty()) return {};
    const TerrainRect outer = rect.grown(1).clipped(data.fullRect());
    std::vector<float> src;
    data.getHeights(outer, src);
    const int ow = outer.width();
    auto at = [&](int x, int z) {
        x = std::clamp(x, outer.x0, outer.x1 - 1);
        z = std::clamp(z, outer.z0, outer.z1 - 1);
        return src[static_cast<size_t>(z - outer.z0) * static_cast<size_t>(ow) + static_cast<size_t>(x - outer.x0)];
    };
    return sculpt(data, brush, [&](int x, int z, float w, float& h) {
        float sum = 0.0f;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) sum += at(x + dx, z + dz);
        h = glm::mix(h, sum / 9.0f, std::min(w, 1.0f));
    });
}

TerrainRect erode(TerrainData& data, const TerrainBrush& brush, int iterations, float talusDegrees) {
    const TerrainRect rect = brushRect(data, brush);
    if (rect.empty()) return {};
    std::vector<float> h;
    data.getHeights(rect, h);
    const int w = rect.width(), d = rect.depth();
    const vec2 cell = data.cellSize();
    const float talus = std::tan(glm::radians(std::clamp(talusDegrees, 1.0f, 89.0f)));
    std::vector<float> weights(h.size());
    for (int z = 0; z < d; ++z)
        for (int x = 0; x < w; ++x)
            weights[static_cast<size_t>(z) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                brush.weight(static_cast<float>(x + rect.x0) * cell.x, static_cast<float>(z + rect.z0) * cell.y) * std::min(brush.strength, 1.0f);
    std::vector<float> delta(h.size());
    static const int kDx[4] = {1, -1, 0, 0}, kDz[4] = {0, 0, 1, -1};
    for (int it = 0; it < iterations; ++it) {
        std::fill(delta.begin(), delta.end(), 0.0f);
        for (int z = 0; z < d; ++z)
            for (int x = 0; x < w; ++x) {
                const size_t i = static_cast<size_t>(z) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (weights[i] <= 0.0f) continue;
                for (int k = 0; k < 4; ++k) {
                    const int nx = x + kDx[k], nz = z + kDz[k];
                    if (nx < 0 || nz < 0 || nx >= w || nz >= d) continue;
                    const size_t j = static_cast<size_t>(nz) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                    if (weights[j] <= 0.0f) continue;
                    const float allowed = talus * (kDx[k] != 0 ? cell.x : cell.y);
                    const float diff = h[i] - h[j];
                    if (diff <= allowed) continue;
                    // Slide a part of the excess downhill; what leaves here arrives there.
                    const float moved = 0.125f * (diff - allowed) * std::min(weights[i], weights[j]);
                    delta[i] -= moved;
                    delta[j] += moved;
                }
            }
        for (size_t i = 0; i < h.size(); ++i) h[i] += delta[i];
    }
    data.setHeights(rect, h);
    return rect;
}

TerrainRect paint(TerrainData& data, const TerrainBrush& brush, int layer) {
    if (layer < 0 || layer >= TerrainData::kMaxLayers) return {};
    const TerrainRect rect = brushRect(data, brush);
    if (rect.empty()) return {};
    constexpr size_t kL = TerrainData::kMaxLayers;
    std::vector<u8> out(rect.count() * kL);
    const vec2 cell = data.cellSize();
    bool any = false;
    for (int z = rect.z0; z < rect.z1; ++z)
        for (int x = rect.x0; x < rect.x1; ++x) {
            const u8* src = data.splat(x, z);
            u8* dst = &out[(static_cast<size_t>(z - rect.z0) * static_cast<size_t>(rect.width()) + static_cast<size_t>(x - rect.x0)) * kL];
            const float w = std::min(brush.weight(static_cast<float>(x) * cell.x, static_cast<float>(z) * cell.y) * brush.strength, 1.0f);
            if (w <= 0.0f) {
                std::memcpy(dst, src, kL);
                continue;
            }
            any = true;
            // Painted to full strength the layer owns the sample outright (no residue left).
            float sum = 0.0f;
            float values[kL];
            for (size_t i = 0; i < kL; ++i) {
                values[i] = static_cast<float>(src[i]) * (1.0f - w) + (static_cast<int>(i) == layer ? 255.0f * w : 0.0f);
                sum += values[i];
            }
            for (size_t i = 0; i < kL; ++i) dst[i] = static_cast<u8>(std::lround(values[i] * 255.0f / std::max(sum, 1.0f)));
        }
    if (!any) return {};
    data.setSplat(rect, out);
    return rect;
}

float fbm(vec2 p, int octaves, u32 seed, float lacunarity, float gain) {
    float sum = 0.0f, amplitude = 0.5f, total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += valueNoise(p, seed + static_cast<u32>(i) * 101u) * amplitude;
        total += amplitude;
        p = p * lacunarity + vec2(17.3f, 9.1f);
        amplitude *= gain;
    }
    return total > 0.0f ? sum / total : 0.0f;
}

void generateFbm(TerrainData& data, const TerrainGenerate& params) {
    const int res = data.resolution();
    const vec2 cell = data.cellSize();
    const vec2 size = data.size();
    std::vector<float> heights(static_cast<size_t>(res) * static_cast<size_t>(res));
    const float phase = static_cast<float>(params.seed % 97u);
    for (int z = 0; z < res; ++z)
        for (int x = 0; x < res; ++x) {
            const vec2 p(static_cast<float>(x) * cell.x, static_cast<float>(z) * cell.y);
            float h = fbm(p * params.frequency, params.octaves, params.seed);
            h = h * h * (3.0f - 2.0f * h); // more contrast: flatter lowlands, clearer ridges
            if (params.valley > 0.0f) {
                const float meander = 0.07f * std::sin(p.y / size.y * 8.2f + phase) + 0.03f * std::sin(p.y / size.y * 21.0f + phase * 1.7f);
                const float d = std::abs(p.x / size.x - 0.5f + meander) / std::max(params.valleyWidth, 1.0e-3f);
                float profile = std::clamp((d - 0.25f) / 0.75f, 0.0f, 1.0f);
                profile = profile * profile * (3.0f - 2.0f * profile);
                h = glm::mix(h, h * profile * 1.35f + 0.04f + 0.03f * fbm(p * params.frequency * 4.0f, 3, params.seed + 9u), params.valley);
            }
            heights[static_cast<size_t>(z) * static_cast<size_t>(res) + static_cast<size_t>(x)] =
                std::clamp(h * params.amplitude, 0.0f, 1.0f) * data.heightScale();
        }
    data.setHeights(data.fullRect(), heights);
}

void autoPaint(TerrainData& data, std::span<const TerrainPaintRule> rules, u32 seed) {
    const int res = data.resolution();
    const vec2 cell = data.cellSize();
    constexpr size_t kL = TerrainData::kMaxLayers;
    std::vector<u8> out(static_cast<size_t>(res) * static_cast<size_t>(res) * kL);
    for (int z = 0; z < res; ++z)
        for (int x = 0; x < res; ++x) {
            const float px = static_cast<float>(x) * cell.x, pz = static_cast<float>(z) * cell.y;
            const float slope = data.slope(px, pz);
            const float h = data.sampleHeight(x, z);
            float w[kL] = {1.0f, 0, 0, 0, 0, 0, 0, 0};
            for (const TerrainPaintRule& rule : rules) {
                if (rule.layer < 0 || rule.layer >= static_cast<int>(kL)) continue;
                float jitter = 0.0f;
                if (rule.noise > 0.0f) jitter = (fbm(vec2(px, pz) * 0.15f, 3, seed + static_cast<u32>(rule.layer)) - 0.5f) * 2.0f * rule.noise;
                const float m = smoothRange(slope + jitter * 20.0f, rule.minSlope, rule.maxSlope, rule.blend) *
                                smoothRange(h + jitter * 0.25f * data.heightScale(), rule.minHeight, rule.maxHeight, rule.blend);
                if (m <= 0.0f) continue;
                for (float& v : w) v *= 1.0f - m;
                w[rule.layer] += m;
            }
            u8* dst = &out[(static_cast<size_t>(z) * static_cast<size_t>(res) + static_cast<size_t>(x)) * kL];
            for (size_t i = 0; i < kL; ++i) dst[i] = static_cast<u8>(std::lround(std::clamp(w[i], 0.0f, 1.0f) * 255.0f));
        }
    data.setSplat(data.fullRect(), out);
}

bool foliageAllowed(const TerrainData& data, const FoliageLayer& layer, float x, float z) {
    const vec2 size = data.size();
    if (x < 0.0f || z < 0.0f || x > size.x || z > size.y) return false;
    const float h = data.height(x, z);
    if (h < layer.height.x || h > layer.height.y) return false;
    const float slope = data.slope(x, z);
    if (slope < layer.slope.x || slope > layer.slope.y) return false;
    const int dominant = data.dominantLayer(x, z);
    return (layer.layerMask & (1u << dominant)) != 0;
}

int placeFoliage(TerrainData& data, const TerrainBrush& brush, u32 layerIndex, const FoliageLayer& layer, u32 seed) {
    if (brush.radius <= 0.0f || layer.density <= 0.0f) return 0;
    Rng rng(seed * 0x9E3779B1U + layerIndex * 7919u + 17u);
    const float expected = layer.density * std::clamp(brush.strength, 0.0f, 1.0f) * 3.14159265f * brush.radius * brush.radius;
    int count = static_cast<int>(expected);
    if (rng.next() < expected - static_cast<float>(count)) ++count; // sparse layers: one now and then
    int added = 0;
    for (int i = 0; i < count; ++i) {
        const float r = std::sqrt(rng.next()) * brush.radius;
        const float a = rng.next() * 6.2831853f;
        const float x = brush.center.x + std::cos(a) * r, z = brush.center.y + std::sin(a) * r;
        const float keep = rng.next();
        const FoliageInstance f = makeInstance(layer, layerIndex, x, z, rng);
        if (keep > brush.weight(x, z) || !foliageAllowed(data, layer, x, z)) continue;
        data.addFoliage(f);
        ++added;
    }
    return added;
}

int eraseFoliage(TerrainData& data, const TerrainBrush& brush, int layerIndex) {
    return data.removeFoliage(brush.center, brush.radius, layerIndex);
}

int scatterFoliage(TerrainData& data, u32 layerIndex, const FoliageLayer& layer, u32 seed, float densityScale) {
    const vec2 size = data.size();
    data.removeFoliage(size * 0.5f, glm::length(size), static_cast<int>(layerIndex));
    const float density = layer.density * densityScale;
    if (density <= 0.0f) return 0;
    // One candidate per jittered grid cell: even coverage without clumps.
    const float step = 1.0f / std::sqrt(density);
    Rng rng(seed * 0x9E3779B1U + layerIndex * 7919u + 3u);
    int added = 0;
    for (float z = 0.0f; z < size.y; z += step)
        for (float x = 0.0f; x < size.x; x += step) {
            const float px = x + rng.next() * step, pz = z + rng.next() * step;
            const FoliageInstance f = makeInstance(layer, layerIndex, px, pz, rng);
            if (!foliageAllowed(data, layer, px, pz)) continue;
            data.addFoliage(f);
            ++added;
        }
    return added;
}

} // namespace terrain

} // namespace sd
