#include "render/CloudNoise.h"
#include "math/Math.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {

u32 mixed(u32 x, u32 y, u32 z, u32 seed) {
    u32 h = x * 0x8da6b343u ^ y * 0xd8163841u ^ z * 0xcb1ab31fu ^ seed * 0x9e3779b9u;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return h ^ (h >> 15);
}
float unit(u32 h) { return static_cast<float>(h >> 8) / 16777216.0f; }
u32 wrapped(int v, int n) { return static_cast<u32>(((v % n) + n) % n); }

// Gradient noise that repeats after `cells`, about -0.7 .. 0.7. p in cells.
float perlin(vec3 p, int cells, u32 seed) {
    const vec3 base = glm::floor(p), f = p - base;
    const vec3 u = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);
    const auto corner = [&](int x, int y, int z) {
        const u32 h = mixed(wrapped(static_cast<int>(base.x) + x, cells), wrapped(static_cast<int>(base.y) + y, cells), wrapped(static_cast<int>(base.z) + z, cells), seed);
        const float a = unit(h) * math::kTau, c = unit(h * 0x9e3779b9u + 77u) * 2.0f - 1.0f, s = std::sqrt(1.0f - c * c);
        return glm::dot(vec3(std::cos(a) * s, c, std::sin(a) * s), f - vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
    };
    const auto row = [&](int y, int z) { return glm::mix(corner(0, y, z), corner(1, y, z), u.x); };
    return glm::mix(glm::mix(row(0, 0), row(1, 0), u.y), glm::mix(row(0, 1), row(1, 1), u.y), u.z);
}

// 1 at scattered points, falling off round them: heaps like cauliflower.
float heaps(vec3 p, int cells, u32 seed) {
    const vec3 base = glm::floor(p), f = p - base;
    float near2 = 4.0f;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                const u32 h = mixed(wrapped(static_cast<int>(base.x) + x, cells), wrapped(static_cast<int>(base.y) + y, cells), wrapped(static_cast<int>(base.z) + z, cells), seed);
                const vec3 d = vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + vec3(unit(h), unit(h * 0x9e3779b9u + 1u), unit(h * 0x7feb352du + 2u)) - f;
                near2 = std::min(near2, glm::dot(d, d));
            }
    return 1.0f - std::min(std::sqrt(near2), 1.0f);
}

} // namespace

std::vector<u8> cloudNoise(u32 size) {
    std::vector<u8> out;
    std::vector<vec3> level(static_cast<size_t>(size) * size * size);
    for (u32 z = 0; z < size; ++z)
        for (u32 y = 0; y < size; ++y)
            for (u32 x = 0; x < size; ++x) {
                const vec3 p = (vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + 0.5f) / static_cast<float>(size);
                const float soft = perlin(p * 4.0f, 4, 1) * 0.62f + perlin(p * 8.0f, 8, 2) * 0.32f + perlin(p * 16.0f, 16, 3) * 0.16f;
                const float big = heaps(p * 4.0f, 4, 4) * 0.62f + heaps(p * 8.0f, 8, 5) * 0.27f + heaps(p * 16.0f, 16, 6) * 0.11f;
                const float mid = heaps(p * 6.0f, 6, 7) * 0.65f + heaps(p * 12.0f, 12, 8) * 0.35f;
                const float fine = heaps(p * 13.0f, 13, 9);
                level[(static_cast<size_t>(z) * size + y) * size + x] = vec3(0.5f + 0.85f * soft + 0.9f * (big - 0.48f), 0.5f + 1.35f * (mid - 0.48f), 0.5f + 1.35f * (fine - 0.48f));
            }
    for (u32 n = size;; n /= 2) {
        for (const vec3& v : level) {
            for (int c = 0; c < 3; ++c) out.push_back(static_cast<u8>(std::lround(math::saturate(v[c]) * 255.0f)));
            out.push_back(255);
        }
        if (n == 1) return out;
        const u32 h = n / 2;
        std::vector<vec3> half(static_cast<size_t>(h) * h * h);
        for (u32 z = 0; z < h; ++z)
            for (u32 y = 0; y < h; ++y)
                for (u32 x = 0; x < h; ++x) {
                    vec3 sum(0.0f);
                    for (u32 i = 0; i < 8; ++i) sum += level[(static_cast<size_t>(z * 2 + (i >> 2)) * n + y * 2 + ((i >> 1) & 1u)) * n + x * 2 + (i & 1u)];
                    half[(static_cast<size_t>(z) * h + y) * h + x] = sum / 8.0f;
                }
        level = std::move(half);
    }
}

} // namespace sd
