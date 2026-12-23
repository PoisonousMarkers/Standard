#include "ThreatFx.h"

namespace wl {

namespace {
constexpr float kPaintedEdge = 0.96f; // tools/warn_ring.py

void sheet(MeshData& m, const vec3& a, const vec3& b, const vec3& c, const vec3& d, const vec3& n, float low = 1.0f, float high = 0.0f) {
    const u32 first = static_cast<u32>(m.vertices.size());
    for (const auto& [p, uv] : {std::pair{a, vec2(0, low)}, {b, vec2(1, low)}, {c, vec2(1, high)}, {d, vec2(0, high)}}) m.vertices.push_back({p, n, uv});
    for (const u32 i : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u}) m.indices.push_back(first + i);
}
} // namespace

MeshData threatDecal() {
    MeshData m;
    const float h = 1.0f / kPaintedEdge;
    sheet(m, {-h, 0, h}, {h, 0, h}, {h, 0, -h}, {-h, 0, -h}, math::kUp);
    return m;
}

MeshData threatMouth(int sides) {
    MeshData m;
    m.vertices.push_back({vec3(0.0f), -math::kUp, {0.5f, 0.5f}});
    for (int i = 0; i <= sides; ++i) {
        const float a = math::kTau * static_cast<float>(i) / static_cast<float>(sides);
        m.vertices.push_back({{std::cos(a), 0.0f, std::sin(a)}, -math::kUp, {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
    }
    for (u32 i = 1; i <= static_cast<u32>(sides); ++i)
        for (const u32 k : {0u, i, i + 1}) m.indices.push_back(k);
    return m;
}

MeshData threatSheets(float up, float from) {
    MeshData m;
    for (int i = 0; i < 3; ++i) {
        const float a = math::kPi * static_cast<float>(i) / 3.0f;
        const vec3 side(0.5f * std::cos(a), 0.0f, 0.5f * std::sin(a)), half(0, 0.5f, 0);
        sheet(m, -side - half, side - half, side + half, -side + half, glm::normalize(glm::cross(side, half)), from + up, from);
    }
    return m;
}

MeshData threatStar(bool everyWay) {
    MeshData m;
    const float h = 0.5f;
    sheet(m, {-h, -h, 0}, {h, -h, 0}, {h, h, 0}, {-h, h, 0}, {0, 0, 1});
    if (!everyWay) return m;
    sheet(m, {0, -h, -h}, {0, -h, h}, {0, h, h}, {0, h, -h}, {1, 0, 0});
    sheet(m, {-h, 0, h}, {h, 0, h}, {h, 0, -h}, {-h, 0, -h}, math::kUp);
    return m;
}

Material threatPaint(const TextureRef& picture, const vec3& colour, float power) {
    Material m;
    m.unlit = true;
    m.castShadows = false;
    m.albedo = picture;
    m.color = vec4(colour, 0.998f); // under one: drawn over the ground, by the picture's alpha
    m.emissive = colour;
    m.emissiveIntensity = power;
    return m;
}

} // namespace wl
