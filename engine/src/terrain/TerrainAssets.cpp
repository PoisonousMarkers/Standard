#include "terrain/TerrainAssets.h"
#include <algorithm>
#include <cmath>

namespace sd::terrain {

namespace {

u32 hash32(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float unit(u32 h) { return static_cast<float>(h & 0xFFFFFF) / static_cast<float>(0xFFFFFF); }

// Value noise that repeats every `period` lattice cells, so textures tile.
float tileNoise(float x, float y, int period, u32 seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    auto at = [&](int cx, int cy) {
        const u32 px = static_cast<u32>(((cx % period) + period) % period), py = static_cast<u32>(((cy % period) + period) % period);
        return unit(hash32(px * 0x9E3779B1U ^ hash32(py + seed * 0x85EBCA6BU)));
    };
    return glm::mix(glm::mix(at(ix, iy), at(ix + 1, iy), tx), glm::mix(at(ix, iy + 1), at(ix + 1, iy + 1), tx), ty);
}

// u, v in [0, 1); `cells` lattice cells across the texture at the first octave.
float tileFbm(float u, float v, int cells, int octaves, u32 seed) {
    float sum = 0.0f, amp = 0.5f, total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += tileNoise(u * static_cast<float>(cells), v * static_cast<float>(cells), cells, seed + static_cast<u32>(i) * 31u) * amp;
        total += amp;
        amp *= 0.5f;
        cells *= 2;
    }
    return sum / total;
}

u8 toByte(float v) { return static_cast<u8>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }

struct Texel {
    vec3 color;
    float height;
    float roughness;
};

Texel shade(int kind, float u, float v) {
    Texel t{vec3(0.5f), 0.5f, 1.0f};
    switch (kind) {
    case 0: { // grass: short streaks over soft clumps
        const float clumps = tileFbm(u, v, 6, 4, 11);
        const float streaks = tileNoise(u * 96.0f, v * 24.0f, 96, 12) * 0.6f + tileNoise(u * 40.0f, v * 160.0f, 160, 13) * 0.4f;
        t.height = std::clamp(clumps * 0.6f + streaks * 0.5f, 0.0f, 1.0f);
        t.color = glm::mix(vec3(0.16f, 0.27f, 0.07f), vec3(0.36f, 0.50f, 0.15f), t.height);
        t.color = glm::mix(t.color, vec3(0.42f, 0.44f, 0.16f), std::clamp((tileFbm(u, v, 4, 3, 14) - 0.55f) * 3.0f, 0.0f, 1.0f) * 0.5f);
        t.roughness = 0.95f;
        break;
    }
    case 1: { // dirt: clumpy soil with small stones
        const float soil = tileFbm(u, v, 8, 5, 21);
        const float stones = std::clamp((tileNoise(u * 48.0f, v * 48.0f, 48, 22) - 0.72f) * 6.0f, 0.0f, 1.0f);
        t.height = std::clamp(soil * 0.7f + stones * 0.5f, 0.0f, 1.0f);
        t.color = glm::mix(vec3(0.24f, 0.16f, 0.10f), vec3(0.43f, 0.32f, 0.20f), soil);
        t.color = glm::mix(t.color, vec3(0.50f, 0.47f, 0.42f), stones * 0.8f);
        t.roughness = 0.95f - stones * 0.2f;
        break;
    }
    case 2: { // rock: ridged noise for cracks and ledges
        const float a = tileFbm(u, v, 5, 5, 31);
        const float ridged = 1.0f - std::abs(tileFbm(u, v, 7, 4, 32) * 2.0f - 1.0f);
        const float cracks = std::pow(ridged, 6.0f);
        t.height = std::clamp(a * 0.8f + 0.2f - cracks * 0.6f, 0.0f, 1.0f);
        t.color = glm::mix(vec3(0.30f, 0.29f, 0.28f), vec3(0.56f, 0.54f, 0.50f), a);
        t.color *= 1.0f - cracks * 0.55f;
        t.color = glm::mix(t.color, vec3(0.38f, 0.40f, 0.30f), std::clamp((tileFbm(u, v, 3, 3, 33) - 0.6f) * 4.0f, 0.0f, 1.0f) * 0.35f); // lichen
        t.roughness = 0.82f;
        break;
    }
    case 3: { // sand: wind ripples
        const float warp = tileFbm(u, v, 4, 3, 41);
        const float ripples = std::sin((v * 14.0f + warp * 1.5f) * 6.2831853f) * 0.5f + 0.5f;
        const float grain = tileNoise(u * 128.0f, v * 128.0f, 128, 42);
        t.height = std::clamp(ripples * 0.6f + grain * 0.25f + warp * 0.15f, 0.0f, 1.0f);
        t.color = glm::mix(vec3(0.62f, 0.52f, 0.34f), vec3(0.80f, 0.71f, 0.50f), t.height);
        t.roughness = 0.9f;
        break;
    }
    case 4: { // snow: soft drifts, slightly sparkly
        const float drifts = tileFbm(u, v, 5, 4, 51);
        const float grain = tileNoise(u * 96.0f, v * 96.0f, 96, 52);
        t.height = std::clamp(drifts * 0.85f + grain * 0.15f, 0.0f, 1.0f);
        t.color = glm::mix(vec3(0.78f, 0.82f, 0.90f), vec3(0.95f, 0.96f, 0.98f), t.height);
        t.roughness = 0.55f + grain * 0.25f;
        break;
    }
    default: { // forest floor: dark soil, needles and leaf litter
        const float soil = tileFbm(u, v, 7, 5, 61);
        const float litter = std::clamp((tileNoise(u * 64.0f, v * 20.0f, 64, 62) * 0.5f + tileNoise(u * 22.0f, v * 70.0f, 70, 63) * 0.5f - 0.5f) * 4.0f, 0.0f, 1.0f);
        t.height = std::clamp(soil * 0.6f + litter * 0.4f, 0.0f, 1.0f);
        t.color = glm::mix(vec3(0.12f, 0.10f, 0.06f), vec3(0.24f, 0.20f, 0.10f), soil);
        t.color = glm::mix(t.color, vec3(0.36f, 0.25f, 0.10f), litter * 0.7f);
        t.color = glm::mix(t.color, vec3(0.14f, 0.22f, 0.08f), std::clamp((tileFbm(u, v, 4, 3, 64) - 0.55f) * 4.0f, 0.0f, 1.0f) * 0.6f); // moss
        t.roughness = 0.95f;
        break;
    }
    }
    return t;
}

float bumpStrength(int kind) {
    static const float k[] = {2.0f, 3.0f, 5.0f, 2.0f, 1.2f, 3.0f};
    return k[std::clamp(kind, 0, 5)];
}

// Appends a ring-capped frustum around +Y (radius r0 at y0, r1 at y1), smooth sides.
void addCone(MeshData& out, float y0, float r0, float y1, float r1, int sides, bool capBottom) {
    const u32 base = static_cast<u32>(out.vertices.size());
    const float slope = (r0 - r1) / std::max(y1 - y0, 1.0e-4f);
    for (int i = 0; i <= sides; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(sides) * 6.2831853f;
        const float c = std::cos(a), s = std::sin(a);
        const vec3 n = glm::normalize(vec3(c, slope, s));
        const float u = static_cast<float>(i) / static_cast<float>(sides);
        out.vertices.push_back({vec3(c * r0, y0, s * r0), n, vec2(u, 1.0f)});
        out.vertices.push_back({vec3(c * r1, y1, s * r1), n, vec2(u, 0.0f)});
    }
    for (int i = 0; i < sides; ++i) {
        const u32 a = base + static_cast<u32>(i) * 2, b = a + 1, c = a + 2, d = a + 3;
        out.indices.insert(out.indices.end(), {a, b, c, c, b, d});
    }
    if (capBottom && r0 > 0.0f) {
        const u32 centre = static_cast<u32>(out.vertices.size());
        out.vertices.push_back({vec3(0.0f, y0, 0.0f), vec3(0.0f, -1.0f, 0.0f), vec2(0.5f)});
        for (int i = 0; i <= sides; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(sides) * 6.2831853f;
            out.vertices.push_back({vec3(std::cos(a) * r0, y0, std::sin(a) * r0), vec3(0.0f, -1.0f, 0.0f), vec2(0.5f)});
        }
        for (int i = 0; i < sides; ++i) out.indices.insert(out.indices.end(), {centre, centre + 1 + static_cast<u32>(i), centre + 2 + static_cast<u32>(i)});
    }
}

} // namespace

const std::vector<std::string>& builtinLayerKinds() {
    static const std::vector<std::string> kinds{"grass", "dirt", "rock", "sand", "snow", "forest"};
    return kinds;
}

bool builtinLayerImages(const std::string& kind, u32 size, Image& albedo, Image& normal) {
    const auto& kinds = builtinLayerKinds();
    const auto it = std::find(kinds.begin(), kinds.end(), kind);
    if (it == kinds.end() || size == 0) return false;
    const int k = static_cast<int>(it - kinds.begin());
    albedo.width = albedo.height = normal.width = normal.height = size;
    albedo.pixels.resize(static_cast<size_t>(size) * size * 4);
    normal.pixels.resize(static_cast<size_t>(size) * size * 4);
    std::vector<float> heights(static_cast<size_t>(size) * size);
    const float inv = 1.0f / static_cast<float>(size);
    for (u32 y = 0; y < size; ++y)
        for (u32 x = 0; x < size; ++x) {
            const Texel t = shade(k, (static_cast<float>(x) + 0.5f) * inv, (static_cast<float>(y) + 0.5f) * inv);
            const size_t i = static_cast<size_t>(y) * size + x;
            heights[i] = t.height;
            albedo.pixels[i * 4 + 0] = toByte(t.color.r);
            albedo.pixels[i * 4 + 1] = toByte(t.color.g);
            albedo.pixels[i * 4 + 2] = toByte(t.color.b);
            albedo.pixels[i * 4 + 3] = toByte(t.height);
            normal.pixels[i * 4 + 3] = toByte(t.roughness);
        }
    // Normal from the height (wrapping, so it tiles too). Green is up in the image (-v).
    const float strength = bumpStrength(k) * static_cast<float>(size) / 256.0f;
    for (u32 y = 0; y < size; ++y)
        for (u32 x = 0; x < size; ++x) {
            auto h = [&](u32 px, u32 py) { return heights[static_cast<size_t>(py % size) * size + (px % size)]; };
            const float dx = (h(x + 1, y) - h(x + size - 1, y)) * 0.5f * strength;
            const float dy = (h(x, y + 1) - h(x, y + size - 1)) * 0.5f * strength;
            const vec3 n = glm::normalize(vec3(-dx, dy, 1.0f));
            const size_t i = static_cast<size_t>(y) * size + x;
            normal.pixels[i * 4 + 0] = toByte(n.x * 0.5f + 0.5f);
            normal.pixels[i * 4 + 1] = toByte(n.y * 0.5f + 0.5f);
            normal.pixels[i * 4 + 2] = toByte(n.z * 0.5f + 0.5f);
        }
    return true;
}

Image halveImage(const Image& image) {
    Image out;
    out.width = std::max(image.width / 2, 1u);
    out.height = std::max(image.height / 2, 1u);
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    if (image.width % 2 == 0 && image.height % 2 == 0) { // the usual one, twenty times as fast
        const size_t row = static_cast<size_t>(image.width) * 4;
        u8* to = out.pixels.data();
        for (u32 y = 0; y < out.height; ++y) {
            const u8* a = image.pixels.data() + 2 * y * row;
            const u8* b = a + row;
            for (u32 x = 0; x < out.width; ++x, a += 8, b += 8, to += 4)
                for (int c = 0; c < 4; ++c) to[c] = static_cast<u8>((a[c] + a[c + 4] + b[c] + b[c + 4] + 2) / 4);
        }
        return out;
    }
    for (u32 y = 0; y < out.height; ++y)
        for (u32 x = 0; x < out.width; ++x)
            for (u32 c = 0; c < 4; ++c) {
                u32 sum = 0;
                for (u32 k = 0; k < 4; ++k) {
                    const u32 sx = std::min(x * 2 + (k & 1u), image.width - 1), sy = std::min(y * 2 + (k >> 1), image.height - 1);
                    sum += image.pixels[(static_cast<size_t>(sy) * image.width + sx) * 4 + c];
                }
                out.pixels[(static_cast<size_t>(y) * out.width + x) * 4 + c] = static_cast<u8>((sum + 2) / 4);
            }
    return out;
}

Image resizeImage(const Image& image, u32 width, u32 height) {
    if (image.width == 0 || image.height == 0 || width == 0 || height == 0) return {};
    if (image.width == width && image.height == height) return image;
    Image src = image;
    while (src.width >= width * 2 && src.height >= height * 2) src = halveImage(src);
    if (src.width == width && src.height == height) return src;
    Image out;
    out.width = width;
    out.height = height;
    out.pixels.resize(static_cast<size_t>(width) * height * 4);
    for (u32 y = 0; y < height; ++y)
        for (u32 x = 0; x < width; ++x) {
            // Texel centres, wrapping at the border: these are tiling textures.
            const float fx = (static_cast<float>(x) + 0.5f) * static_cast<float>(src.width) / static_cast<float>(width) - 0.5f;
            const float fy = (static_cast<float>(y) + 0.5f) * static_cast<float>(src.height) / static_cast<float>(height) - 0.5f;
            const float bx = std::floor(fx), by = std::floor(fy);
            const float tx = fx - bx, ty = fy - by;
            auto wrap = [](float v, u32 n) { return static_cast<u32>((static_cast<int>(v) % static_cast<int>(n) + static_cast<int>(n)) % static_cast<int>(n)); };
            const u32 x0 = wrap(bx, src.width), x1 = wrap(bx + 1.0f, src.width), y0 = wrap(by, src.height), y1 = wrap(by + 1.0f, src.height);
            for (u32 c = 0; c < 4; ++c) {
                auto at = [&](u32 px, u32 py) { return static_cast<float>(src.pixels[(static_cast<size_t>(py) * src.width + px) * 4 + c]); };
                const float v = glm::mix(glm::mix(at(x0, y0), at(x1, y0), tx), glm::mix(at(x0, y1), at(x1, y1), tx), ty);
                out.pixels[(static_cast<size_t>(y) * width + x) * 4 + c] = static_cast<u8>(std::lround(std::clamp(v, 0.0f, 255.0f)));
            }
        }
    return out;
}

MeshData grassTuftMesh(u32 seed) {
    MeshData mesh;
    u32 state = hash32(seed) | 1u;
    auto rnd = [&]() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return unit(state);
    };
    constexpr int kBlades = 7;
    constexpr int kSegments = 3;
    for (int b = 0; b < kBlades; ++b) {
        const float angle = (static_cast<float>(b) + rnd() * 0.8f) / static_cast<float>(kBlades) * 6.2831853f;
        const float spread = 0.03f + rnd() * 0.12f;
        const vec3 root(std::cos(angle) * spread, 0.0f, std::sin(angle) * spread);
        const float facing = rnd() * 6.2831853f;
        const vec3 side(std::cos(facing), 0.0f, std::sin(facing));
        const vec3 lean = glm::normalize(vec3(-side.z, 0.0f, side.x) * (rnd() - 0.5f) * 2.0f + vec3(std::cos(angle), 0.0f, std::sin(angle)) * 0.6f);
        const float height = 0.35f + rnd() * 0.3f;
        const float width = 0.022f + rnd() * 0.012f;
        const float curve = 0.08f + rnd() * 0.16f;
        const vec3 normal = glm::normalize(glm::cross(side, vec3(0.0f, 1.0f, 0.0f)));
        const u32 base = static_cast<u32>(mesh.vertices.size());
        for (int s = 0; s <= kSegments; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(kSegments);
            const vec3 centre = root + vec3(0.0f, height * t, 0.0f) + lean * (curve * t * t);
            const float w = width * (1.0f - t * 0.85f);
            if (s == kSegments) {
                mesh.vertices.push_back({centre, normal, vec2(0.5f, 1.0f)});
            } else {
                mesh.vertices.push_back({centre - side * w, normal, vec2(0.0f, t)});
                mesh.vertices.push_back({centre + side * w, normal, vec2(1.0f, t)});
            }
        }
        for (int s = 0; s < kSegments - 1; ++s) {
            const u32 a = base + static_cast<u32>(s) * 2;
            mesh.indices.insert(mesh.indices.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
        }
        const u32 a = base + static_cast<u32>(kSegments - 1) * 2;
        mesh.indices.insert(mesh.indices.end(), {a, a + 1, a + 2});
    }
    return mesh;
}

const std::vector<std::string>& builtinFoliageKinds() {
    static const std::vector<std::string> kinds{"tree", "bush", "rock"};
    return kinds;
}

bool builtinFoliageMesh(const std::string& kind, std::vector<FoliagePartData>& parts) {
    parts.clear();
    if (kind == "tree") {
        FoliagePartData trunk;
        addCone(trunk.mesh, 0.0f, 0.16f, 2.0f, 0.09f, 8, true);
        trunk.color = vec3(0.33f, 0.23f, 0.15f);
        trunk.roughness = 0.9f;
        FoliagePartData canopy;
        addCone(canopy.mesh, 1.1f, 1.25f, 2.6f, 0.35f, 10, true);
        addCone(canopy.mesh, 2.1f, 0.95f, 3.6f, 0.2f, 10, true);
        addCone(canopy.mesh, 3.1f, 0.62f, 4.6f, 0.0f, 10, true);
        canopy.color = vec3(0.13f, 0.30f, 0.12f);
        canopy.roughness = 0.85f;
        parts.push_back(std::move(trunk));
        parts.push_back(std::move(canopy));
        return true;
    }
    if (kind == "bush" || kind == "rock") {
        const bool rock = kind == "rock";
        FoliagePartData part;
        part.mesh = primitives::sphere(0.5f, rock ? 10 : 12, rock ? 7 : 8);
        for (Vertex& v : part.mesh.vertices) {
            // Lumpy: push each vertex in or out by a hash of its direction.
            const vec3 d = glm::normalize(v.position);
            const u32 h = hash32(static_cast<u32>(std::lround((d.x + 2.0f) * 37.0f)) * 131u + static_cast<u32>(std::lround((d.y + 2.0f) * 41.0f)) * 17u +
                                 static_cast<u32>(std::lround((d.z + 2.0f) * 43.0f)));
            const float bump = 1.0f + (unit(h) - 0.5f) * (rock ? 0.35f : 0.25f);
            v.position = d * 0.5f * bump * (rock ? vec3(1.2f, 0.7f, 1.0f) : vec3(1.0f, 0.75f, 1.0f));
            v.position.y += rock ? 0.18f : 0.3f;
        }
        part.color = rock ? vec3(0.42f, 0.41f, 0.39f) : vec3(0.16f, 0.33f, 0.12f);
        part.roughness = rock ? 0.8f : 0.9f;
        parts.push_back(std::move(part));
        return true;
    }
    return false;
}

} // namespace sd::terrain
