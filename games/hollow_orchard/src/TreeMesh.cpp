#include "TreeMesh.h"
#include <algorithm>
#include <cmath>

namespace ho {

using sd::MeshData;
using sd::Vertex;

namespace {

constexpr int kSides = 7;

vec3 perpendicular(const vec3& d) {
    const vec3 a = std::abs(d.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    return glm::normalize(glm::cross(d, a));
}

float hash01(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0xffffff) / static_cast<float>(0x1000000);
}

void tube(MeshData& m, const vec3& a, const vec3& b, float ra, float rb, float v0) {
    const vec3 axis = b - a;
    const float len = glm::length(axis);
    if (len < 1e-4f) return;
    const vec3 d = axis / len;
    const vec3 u = perpendicular(d), w = glm::cross(d, u);
    const auto base = static_cast<uint32_t>(m.vertices.size());
    for (int ring = 0; ring < 2; ++ring) {
        const vec3 c = ring == 0 ? a : b;
        const float r = ring == 0 ? ra : rb;
        for (int s = 0; s <= kSides; ++s) {
            const float ang = sd::math::kTau * static_cast<float>(s) / kSides;
            const vec3 n = u * std::cos(ang) + w * std::sin(ang);
            Vertex v{};
            v.position = c + n * r;
            v.normal = glm::normalize(n + d * ((ra - rb) / len)); // tilt for the taper
            v.uv = {static_cast<float>(s) / kSides, v0 + (ring == 0 ? 0.0f : len * 2.0f)};
            m.vertices.push_back(v);
        }
    }
    for (uint32_t s = 0; s < kSides; ++s) {
        const uint32_t i0 = base + s, i1 = base + s + 1, j0 = base + kSides + 1 + s, j1 = j0 + 1;
        m.indices.insert(m.indices.end(), {i0, j0, i1, i1, j0, j1});
    }
    // A little cap at the far end so tips aren't open.
    const auto capCentre = static_cast<uint32_t>(m.vertices.size());
    Vertex cv{};
    cv.position = b + d * rb * 0.6f;
    cv.normal = d;
    cv.uv = {0.5f, v0};
    m.vertices.push_back(cv);
    for (uint32_t s = 0; s < kSides; ++s) m.indices.insert(m.indices.end(), {base + kSides + 1 + s, capCentre, base + kSides + 2 + s});
}

// A lumpy low-poly ball: a UV sphere whose rings are pushed in and out a little.
void clump(MeshData& m, const vec3& c, const vec3& radii, uint32_t seed) {
    constexpr int seg = 9, rings = 6;
    const auto base = static_cast<uint32_t>(m.vertices.size());
    for (int r = 0; r <= rings; ++r) {
        const float phi = sd::math::kPi * static_cast<float>(r) / rings;
        for (int s = 0; s <= seg; ++s) {
            const float th = sd::math::kTau * static_cast<float>(s) / seg;
            const vec3 n{std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th)};
            const float bump = 0.86f + 0.28f * hash01(seed * 131u + static_cast<uint32_t>((r * (seg + 1) + (s % seg)) * 7));
            Vertex v{};
            v.position = c + n * radii * (r == 0 || r == rings ? 1.0f : bump);
            v.normal = n;
            v.uv = {static_cast<float>(s) / seg, static_cast<float>(r) / rings};
            m.vertices.push_back(v);
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            const uint32_t a = base + static_cast<uint32_t>(r * (seg + 1) + s), b = a + seg + 1;
            m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
}

} // namespace

// Drawn thicker than the simulation's pipe-model radius, trunk most of all, so the trees
// read as old orchard stock (the GDD mockup); cutting still uses the simulated radius.
float drawnRadius(const Tree& tree, size_t i, float r) {
    const int order = tree.limbs[i].order;
    return r * (order == 0 ? 1.75f : order == 1 ? 1.3f : 1.0f);
}

MeshData branchMesh(const Tree& tree, const std::vector<int>* limbs, const vec3& origin) {
    MeshData m;
    auto add = [&](size_t i) {
        float ra = drawnRadius(tree, i, tree.radius[i]);
        const float rb = drawnRadius(tree, i, std::max(tree.tipRadius[i], 0.004f));
        if (i == 0) ra *= 1.35f; // root flare
        tube(m, tree.start[i] - origin, tree.end[i] - origin, ra, rb, static_cast<float>(i) * 0.37f);
    };
    if (limbs)
        for (int i : *limbs) add(static_cast<size_t>(i));
    else
        for (size_t i = 0; i < tree.limbs.size(); ++i) add(i);
    return m;
}

namespace {

// The canopy around one tip: a main clump and two smaller ones beside it, so the crown
// breaks up into lobes rather than a string of balls.
template <typename Fn>
void forEachLobe(const Tree& tree, size_t i, float s, float droop, uint32_t seed, Fn&& fn) {
    const vec3 d = tree.limbs[i].dir;
    const vec3 u = perpendicular(d), w = glm::cross(d, u);
    vec3 c = tree.end[i] - d * (s * 0.35f);
    c.y -= droop * 0.18f;
    fn(c, s, seed);
    for (int k = 0; k < 2; ++k) {
        const float ang = sd::math::kTau * hash01(seed + 11u * static_cast<uint32_t>(k + 1));
        const vec3 off = (u * std::cos(ang) + w * std::sin(ang)) * (s * 0.75f) - d * (s * 0.45f);
        fn(c + off + vec3(0, -droop * 0.1f, 0), s * (0.55f + 0.15f * hash01(seed + 97u * static_cast<uint32_t>(k + 1))), seed + 7u * static_cast<uint32_t>(k + 1));
    }
}

// A small flattened dab: one flower or a few petals' worth of colour.
void dab(MeshData& m, const vec3& c, const vec3& n, float r) {
    const vec3 u = perpendicular(n), w = glm::cross(n, u);
    const auto base = static_cast<uint32_t>(m.vertices.size());
    Vertex centre{};
    centre.position = c + n * (r * 0.35f);
    centre.normal = n;
    m.vertices.push_back(centre);
    constexpr int petals = 5;
    for (int k = 0; k < petals; ++k) {
        const float ang = sd::math::kTau * static_cast<float>(k) / petals;
        Vertex v{};
        v.position = c + (u * std::cos(ang) + w * std::sin(ang)) * r;
        v.normal = glm::normalize(n * 0.8f + (v.position - c) / r * 0.2f);
        m.vertices.push_back(v);
    }
    for (uint32_t k = 0; k < petals; ++k) { // both windings: there is no double-sided material
        m.indices.insert(m.indices.end(), {base, base + 1 + k, base + 1 + (k + 1) % petals});
        m.indices.insert(m.indices.end(), {base, base + 1 + (k + 1) % petals, base + 1 + k});
    }
}

} // namespace

MeshData clumpMesh(const Tree& tree, float amount, float droop, float size, uint32_t salt, const std::vector<int>* limbs,
                   const vec3& origin) {
    MeshData m;
    if (amount <= 0.01f) return m;
    for (int t : tips(tree)) {
        if (limbs && std::find(limbs->begin(), limbs->end(), t) == limbs->end()) continue;
        const size_t i = static_cast<size_t>(t);
        if (tree.limbs[i].order == 0) continue;
        const uint32_t seed = tree.seed * 977u + static_cast<uint32_t>(t) * 31u + salt;
        const float s = size * amount * (0.75f + 0.5f * hash01(seed));
        forEachLobe(tree, i, s, droop, seed, [&](const vec3& c, float r, uint32_t sd) {
            clump(m, c - origin, vec3(r, r * (0.72f - 0.2f * droop), r), sd);
        });
    }
    return m;
}

MeshData blossomMesh(const Tree& tree, float amount, float leafSize, uint32_t salt) {
    MeshData m;
    if (amount <= 0.01f) return m;
    for (int t : tips(tree)) {
        const size_t i = static_cast<size_t>(t);
        if (tree.limbs[i].order == 0) continue;
        // Flowers sit on the outside of the leaf lobes (same seeds as clumpMesh with salt 1).
        const uint32_t leafSeed = tree.seed * 977u + static_cast<uint32_t>(t) * 31u + 1u;
        const float s = leafSize * (0.75f + 0.5f * hash01(leafSeed));
        forEachLobe(tree, i, s, 0.0f, leafSeed, [&](const vec3& c, float r, uint32_t sd) {
            const int flowers = static_cast<int>(std::round(16.0f * amount));
            for (int k = 0; k < flowers; ++k) {
                const uint32_t h = sd * 2654435761u + salt * 977u + static_cast<uint32_t>(k) * 7919u;
                const float th = sd::math::kTau * hash01(h), y = hash01(h + 1u) * 1.6f - 0.5f; // mostly the upper, outer side
                const vec3 n = glm::normalize(vec3(std::cos(th) * std::sqrt(std::max(0.0f, 1.0f - y * y)), y,
                                                   std::sin(th) * std::sqrt(std::max(0.0f, 1.0f - y * y))));
                dab(m, c + n * r * 0.97f, n, 0.1f + 0.05f * hash01(h + 2u)); // larger than life, to read through the paint
            }
        });
    }
    return m;
}

} // namespace ho
