#include "RoomMaterials.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>

namespace sd::sandbox::room {

namespace {

float hash2(int x, int y, int seed) {
    u32 h = static_cast<u32>(x) * 374761393u + static_cast<u32>(y) * 668265263u + static_cast<u32>(seed) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffff) / static_cast<float>(0xffffff);
}

int wrap(int a, int n) { return ((a % n) + n) % n; }

// Value noise over cells; repeats every (px, py) cells.
float noise(float x, float y, int px, int py, int seed) {
    const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
    fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    const int x0 = wrap(xi, px), x1 = wrap(xi + 1, px), y0 = wrap(yi, py), y1 = wrap(yi + 1, py);
    return glm::mix(glm::mix(hash2(x0, y0, seed), hash2(x1, y0, seed), fx),
                    glm::mix(hash2(x0, y1, seed), hash2(x1, y1, seed), fx), fy);
}

// u, v in 0..1 over the texture; px, py = cells across it in the first octave.
float fbm(float u, float v, int px, int py, int octaves, int seed) {
    float sum = 0, amp = 0.5f, total = 0;
    for (int o = 0; o < octaves; ++o, px *= 2, py *= 2, amp *= 0.5f) {
        sum += noise(u * px, v * py, px, py, seed + o * 17) * amp;
        total += amp;
    }
    return sum / total;
}

struct Texel {
    vec3 albedo{0.5f}; // sRGB
    float height = 0;  // metres
    float rough = 0.5f, metal = 0, ao = 1;
};

u8 to8(float v) { return static_cast<u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

void parallelRows(int n, const std::function<void(int)>& row) {
    const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&, t] {
            for (int y = t; y < n; y += threads) row(y);
        });
    for (std::thread& t : pool) t.join();
}

// Evaluates a texture function (u, v in 0..1) and derives the normal map from its heights.
MaterialImages bake(int n, float metres, const std::function<Texel(float, float)>& f) {
    std::vector<Texel> texels(static_cast<size_t>(n) * n);
    parallelRows(n, [&](int y) {
        for (int x = 0; x < n; ++x) texels[static_cast<size_t>(y) * n + x] = f((x + 0.5f) / n, (y + 0.5f) / n);
    });
    MaterialImages out;
    for (Image* img : {&out.albedo, &out.normal, &out.mr}) {
        img->width = img->height = static_cast<u32>(n);
        img->pixels.resize(static_cast<size_t>(n) * n * 4);
    }
    const float perTexel = n / metres;
    auto height = [&](int x, int y) { return texels[static_cast<size_t>(wrap(y, n)) * n + wrap(x, n)].height; };
    parallelRows(n, [&](int y) {
        for (int x = 0; x < n; ++x) {
            const size_t i = static_cast<size_t>(y) * n + x;
            const Texel& t = texels[i];
            const float dx = (height(x + 1, y) - height(x - 1, y)) * 0.5f * perTexel;
            const float dy = (height(x, y + 1) - height(x, y - 1)) * 0.5f * perTexel;
            const vec3 nn = glm::normalize(vec3(-dx, dy, 1.0f)) * 0.5f + 0.5f; // +Y up in the image
            const u8 a[4] = {to8(t.albedo.r), to8(t.albedo.g), to8(t.albedo.b), 255};
            const u8 b[4] = {to8(nn.x), to8(nn.y), to8(nn.z), 255};
            const u8 c[4] = {to8(t.ao), to8(t.rough), to8(t.metal), 255};
            std::copy(a, a + 4, &out.albedo.pixels[i * 4]);
            std::copy(b, b + 4, &out.normal.pixels[i * 4]);
            std::copy(c, c + 4, &out.mr.pixels[i * 4]);
        }
    });
    return out;
}

// Wood seen along (metres) and across (metres) the grain. `id` picks the board.
struct Wood {
    float tone;  // 0 dark late wood .. 1 light early wood
    float pores; // 0 .. 1
};
Wood wood(float along, float across, int id, float ringWidth) {
    const float ox = hash2(id, 3, 5) * 40.0f, oy = hash2(id, 7, 5) * 40.0f;
    const int P = 1 << 20;
    // Rings are cut at a shallow angle, so they run along the board and drift into cathedrals.
    const float drift = noise(along * 1.6f + ox, across * 7.0f + oy, P, P, 21) * 0.05f +
                        noise(along * 5.0f + ox, across * 30.0f + oy, P, P, 22) * 0.008f;
    const float ring = (across + drift) / ringWidth + hash2(id, 1, 9) * 7.0f;
    const float saw = ring - std::floor(ring);
    const float late = glm::smoothstep(0.45f, 0.92f, saw) * (1.0f - glm::smoothstep(0.92f, 1.0f, saw));
    const float fibre = noise(along * 14.0f + ox, across * 900.0f + oy, P, P, 23) * 0.6f +
                        noise(along * 50.0f + ox, across * 2200.0f + oy, P, P, 24) * 0.4f;
    Wood w;
    w.tone = std::clamp(1.0f - late * 0.55f - (fibre - 0.5f) * 0.5f, 0.0f, 1.0f);
    w.pores = glm::smoothstep(0.66f, 0.8f, noise(along * 45.0f + ox, across * 1500.0f + oy, P, P, 25)) * (0.4f + 0.6f * late);
    return w;
}

} // namespace

MaterialImages herringboneOak(int size) {
    const float metres = 2.16f, w = 0.09f;
    const int n = 6, cells = 24; // a block is n cells long; the pattern repeats every 2n cells
    return bake(size, metres, [=](float u, float v) {
        const float x = u * cells, y = v * cells;
        const int i = static_cast<int>(x), j = static_cast<int>(y);
        const int k = wrap(i - j, 2 * n);
        const bool horizontal = k < n;
        const float fx = x - i, fy = y - j;
        // Position on the block: along 0..n, across 0..1 cells.
        const float along = horizontal ? k + fx : (2 * n - 1 - k) + fy;
        const float across = horizontal ? fy : fx;
        const int id = horizontal ? wrap(i - k, cells) * 64 + wrap(j, cells)
                                  : 5000 + wrap(i, cells) * 64 + wrap(j - (2 * n - 1 - k), cells);
        const Wood g = wood(along * w, across * w, id, 0.011f + 0.01f * hash2(id, 2, 3));
        const float edge = std::min({along, n - along, across, 1.0f - across}) * w; // metres to the block's edge
        const float gap = 1.0f - glm::smoothstep(0.0002f, 0.0009f, edge);
        const float bevel = glm::smoothstep(0.0f, 0.0022f, edge);
        const float shade = 0.78f + 0.34f * hash2(id, 4, 3);
        const vec3 hue = glm::mix(vec3(1.0f, 0.97f, 0.92f), vec3(1.03f, 0.94f, 0.83f), hash2(id, 5, 3));
        Texel t;
        t.albedo = glm::mix(vec3(0.36f, 0.225f, 0.125f), vec3(0.62f, 0.435f, 0.27f), g.tone) * shade * hue;
        t.albedo *= (1.0f - 0.35f * g.pores);
        t.albedo = glm::mix(t.albedo, vec3(0.07f, 0.045f, 0.03f), gap);
        // Each block sits at its own slight angle: reflections break at the joints.
        const float tiltA = (hash2(id, 8, 3) - 0.5f) * 0.0035f, tiltB = (hash2(id, 9, 3) - 0.5f) * 0.006f;
        t.height = bevel * 0.0005f + (along * tiltA + across * tiltB) * w - g.pores * 0.00002f + g.tone * 0.00001f;
        const float smudge = fbm(u, v, 3, 3, 5, 71);
        t.rough = 0.2f + 0.16f * glm::smoothstep(0.4f, 0.75f, smudge) + 0.1f * g.pores + 0.4f * gap;
        t.ao = 1.0f - 0.6f * gap;
        return t;
    });
}

MaterialImages walnut(int size) {
    const float metres = 1.2f;
    return bake(size, metres, [=](float u, float v) {
        // Four veneers side by side, mirrored along V so that the texture tiles.
        const int board = static_cast<int>(u * 4.0f);
        const Wood g = wood((0.5f - std::abs(v - 0.5f)) * metres, u * metres, 900 + board, 0.02f);
        const float shade = 0.85f + 0.25f * hash2(board, 1, 77);
        Texel t;
        t.albedo = glm::mix(vec3(0.17f, 0.10f, 0.065f), vec3(0.40f, 0.265f, 0.175f), g.tone) * shade * (1.0f - 0.3f * g.pores);
        t.height = -g.pores * 0.00003f + g.tone * 0.00001f;
        t.rough = 0.34f + 0.12f * fbm(u, v, 4, 4, 4, 81) + 0.12f * g.pores;
        return t;
    });
}

MaterialImages marble(int size) {
    return bake(size, 2.0f, [](float u, float v) {
        const float wx = fbm(u, v, 3, 3, 6, 31) - 0.5f, wy = fbm(u, v, 3, 3, 6, 41) - 0.5f;
        auto vein = [&](int cells, float warp, float width, int seed) {
            const float r = std::abs(fbm(u + wx * warp, v + wy * warp, cells, cells, 4, seed) - 0.5f);
            return 1.0f - glm::smoothstep(0.0f, width, r);
        };
        const float big = vein(2, 0.35f, 0.035f, 51) * fbm(u, v, 4, 4, 3, 61);
        const float fine = vein(5, 0.22f, 0.018f, 52) * fbm(u, v, 5, 5, 3, 62);
        const float cloud = fbm(u + wx * 0.3f, v + wy * 0.3f, 3, 3, 5, 53);
        Texel t;
        t.albedo = glm::mix(vec3(0.90f, 0.89f, 0.87f), vec3(0.74f, 0.74f, 0.745f), glm::smoothstep(0.35f, 0.8f, cloud) * 0.7f);
        t.albedo = glm::mix(t.albedo, vec3(0.42f, 0.43f, 0.45f), std::clamp(big * 1.3f + fine * 0.7f, 0.0f, 0.85f));
        t.rough = 0.12f + 0.08f * fbm(u, v, 6, 6, 4, 63);
        return t;
    });
}

MaterialImages plaster(int size) {
    return bake(size, 2.0f, [](float u, float v) {
        const float roll = fbm(u, v, 180, 180, 3, 91), wave = fbm(u, v, 6, 6, 4, 92);
        Texel t;
        t.albedo = vec3(0.93f, 0.925f, 0.91f) * (0.97f + 0.05f * wave);
        t.height = roll * 0.00035f + wave * 0.0012f;
        t.rough = 0.72f + 0.12f * roll;
        return t;
    });
}

MaterialImages wool(int size) {
    const int threads = 64; // pairs across the tile
    return bake(size, 0.25f, [=](float u, float v) {
        // A 2/2 twill that turns round every eight threads.
        const float x = u * threads, y = v * threads;
        const int column = static_cast<int>(x) / 8;
        const float diagonal = (column & 1 ? x : -x) + y;
        const float s = diagonal / 4.0f - std::floor(diagonal / 4.0f);
        const bool warpOnTop = s < 0.5f;
        const float fibre = fbm(u, v, 256, 256, 3, 101);
        const float acrossThread = warpOnTop ? x - std::floor(x) : y - std::floor(y);
        const float round = std::sqrt(std::max(0.0f, 1.0f - (acrossThread * 2 - 1) * (acrossThread * 2 - 1)));
        Texel t;
        t.albedo = vec3(warpOnTop ? 0.96f : 0.74f) * (0.72f + 0.2f * round + 0.16f * fibre);
        t.height = round * 0.0006f + fibre * 0.0005f;
        t.rough = 0.92f;
        t.ao = 0.65f + 0.35f * round;
        return t;
    });
}

MaterialImages leather(int size) {
    const int cells = 130;
    return bake(size, 0.4f, [=](float u, float v) {
        const float wx = fbm(u, v, 12, 12, 3, 111) * 2.5f, wy = fbm(u, v, 12, 12, 3, 112) * 2.5f;
        const float x = u * cells + wx, y = v * cells + wy;
        const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
        float d1 = 9, d2 = 9;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const int wi = wrap(cx + i, cells), wj = wrap(cy + j, cells);
                const vec2 p(cx + i + 0.1f + 0.8f * hash2(wi, wj, 1), cy + j + 0.1f + 0.8f * hash2(wi, wj, 2));
                const float d = glm::length(p - vec2(x, y));
                if (d < d1) d2 = d1, d1 = d;
                else d2 = std::min(d2, d);
            }
        const float pebble = glm::smoothstep(0.0f, 0.35f, d2 - d1), worn = fbm(u, v, 4, 4, 5, 113);
        Texel t;
        t.albedo = vec3(0.95f) * (0.72f + 0.2f * pebble + 0.16f * worn);
        t.height = pebble * 0.00022f;
        t.rough = 0.36f + 0.2f * (1.0f - pebble) + 0.14f * worn;
        t.ao = 0.8f + 0.2f * pebble;
        return t;
    });
}

MaterialImages grass(int size) {
    return bake(size, 3.0f, [](float u, float v) {
        const float blades = fbm(u, v, 220, 220, 2, 121), patches = fbm(u, v, 4, 4, 5, 122);
        Texel t;
        t.albedo = glm::mix(vec3(0.21f, 0.235f, 0.11f), vec3(0.47f, 0.48f, 0.26f), blades * 0.6f + patches * 0.4f);
        t.height = blades * 0.02f;
        t.rough = 0.9f;
        return t;
    });
}

// --- Meshes ----------------------------------------------------------------------------

namespace {

// A grid over each face of a box, shaped by `place` (unit cube position, face normal -> vertex).
template <class F>
MeshData boxGrid(int cuts, F&& place) {
    MeshData m;
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            vec3 n(0.0f), a(0.0f), b(0.0f);
            n[axis] = static_cast<float>(side);
            a[(axis + 1) % 3] = 1.0f;
            b = glm::cross(n, a);
            const u32 base = static_cast<u32>(m.vertices.size());
            for (int j = 0; j <= cuts; ++j)
                for (int i = 0; i <= cuts; ++i) m.vertices.push_back(place(n, a, b, i, j));
            const u32 row = static_cast<u32>(cuts) + 1;
            for (u32 j = 0; j + 1 < row; ++j)
                for (u32 i = 0; i + 1 < row; ++i) {
                    const u32 q = base + j * row + i;
                    for (u32 k : {q, q + 1, q + row + 1, q, q + row + 1, q + row}) m.indices.push_back(k);
                }
        }
    return m;
}

// V runs along the grain axis, or along whatever axis is left on the end faces.
vec2 boxUv(vec3 p, vec3 n, float tile, int grain) {
    const vec3 an = glm::abs(n);
    const int face = an.x > 0.5f ? 0 : an.y > 0.5f ? 1 : 2;
    const int v = face != grain ? grain : (grain == 1 ? 2 : 1), u = 3 - face - v;
    return vec2(p[u], v == 1 ? -p.y : p[v]) / tile;
}

} // namespace

MeshData bevelBox(vec3 size, float bevel, float tile, int grain) {
    const vec3 h = size * 0.5f;
    const float r = std::min({bevel, h.x * 0.98f, h.y * 0.98f, h.z * 0.98f});
    const int arc = r > 0.015f ? 4 : 2, cuts = arc * 2 + 1; // grid lines bunched up on the rounded edges
    return boxGrid(cuts, [&](vec3 n, vec3 a, vec3 b, int i, int j) {
        // Angle from the face normal, 0..45 degrees on either side of the flat part.
        auto edge = [&](int k) {
            return k <= arc ? -std::tan((1.0f - static_cast<float>(k) / arc) * 0.7853982f)
                            : std::tan((static_cast<float>(k - arc - 1) / arc) * 0.7853982f);
        };
        const float ea = edge(i), eb = edge(j);
        const vec3 dir = glm::normalize(n + a * ea + b * eb);
        const vec3 corner = n + a * (i <= arc ? -1.0f : 1.0f) + b * (j <= arc ? -1.0f : 1.0f);
        Vertex v;
        v.position = corner * (h - r) + dir * r;
        v.normal = dir;
        v.uv = boxUv(v.position, n, tile, grain);
        return v;
    });
}

MeshData cushion(vec3 size, float bevel, float puff, float tile) {
    const vec3 h = size * 0.5f;
    const int cuts = 20;
    auto surface = [&](vec3 n, vec3 a, vec3 b, float s, float t) {
        const vec3 cube = n + a * s + b * t;                        // on the unit cube
        const vec3 p = cube * h, inner = glm::clamp(p, -(h - bevel), h - bevel);
        const vec3 d = p - inner;
        vec3 q = inner + (glm::dot(d, d) > 1e-12f ? glm::normalize(d) * bevel : vec3(0.0f));
        return q + n * (puff * (1.0f - s * s) * (1.0f - t * t));
    };
    return boxGrid(cuts, [&](vec3 n, vec3 a, vec3 b, int i, int j) {
        // More grid lines towards the edges.
        auto spread = [&](int k) { return std::sin((static_cast<float>(k) / cuts - 0.5f) * 3.14159265f); };
        const float s = spread(i), t = spread(j), e = 0.004f;
        const vec3 p = surface(n, a, b, s, t);
        const vec3 ds = surface(n, a, b, std::min(s + e, 1.0f), t) - surface(n, a, b, std::max(s - e, -1.0f), t);
        const vec3 dt = surface(n, a, b, s, std::min(t + e, 1.0f)) - surface(n, a, b, s, std::max(t - e, -1.0f));
        vec3 nn = glm::cross(ds, dt);
        // On the rounded rim the two faces share the normal of the rounding.
        const vec3 q = (n + a * s + b * t) * h, d = q - glm::clamp(q, -(h - bevel), h - bevel);
        const vec3 rim = glm::dot(d, d) > 1e-12f ? glm::normalize(d) : n;
        const float flat = glm::smoothstep(0.0f, 0.35f, std::min(1.0f - std::abs(s), 1.0f - std::abs(t)));
        Vertex v;
        v.position = p;
        v.normal = glm::normalize(glm::mix(rim, glm::dot(nn, nn) > 0.0f ? glm::normalize(nn) : n, flat));
        v.uv = boxUv(p, n, tile, 1);
        return v;
    });
}

MeshData lathe(const std::vector<vec2>& profile, int segments) {
    MeshData m;
    auto segmentNormal = [&](size_t i) {
        const vec2 d = profile[i + 1] - profile[i];
        return glm::length(d) > 1e-7f ? glm::normalize(vec2(d.y, -d.x)) : vec2(1.0f, 0.0f);
    };
    float length = 0.0f;
    for (size_t i = 0; i + 1 < profile.size(); ++i) {
        const vec2 own = segmentNormal(i);
        auto blend = [&](size_t other) { // smooth unless the corner is sharper than 40 degrees
            const vec2 o = segmentNormal(other);
            return glm::dot(o, own) > 0.766f ? glm::normalize(o + own) : own;
        };
        const vec2 n0 = i > 0 ? blend(i - 1) : own, n1 = i + 2 < profile.size() ? blend(i + 1) : own;
        const u32 base = static_cast<u32>(m.vertices.size());
        const float next = length + glm::length(profile[i + 1] - profile[i]);
        for (int s = 0; s <= segments; ++s) {
            const float a = 6.2831853f * s / segments, c = std::cos(a), sn = std::sin(a);
            auto put = [&](vec2 p, vec2 n, float v) {
                m.vertices.push_back({vec3(p.x * c, p.y, p.x * sn), vec3(n.x * c, n.y, n.x * sn), vec2(static_cast<float>(s) / segments, v)});
            };
            put(profile[i], n0, length);
            put(profile[i + 1], n1, next);
        }
        for (int s = 0; s < segments; ++s) {
            const u32 q = base + static_cast<u32>(s) * 2;
            for (u32 k : {q, q + 1, q + 3, q, q + 3, q + 2}) m.indices.push_back(k);
        }
        length = next;
    }
    return m;
}

MeshData moulding(const std::vector<vec2>& profile, vec3 a, vec3 b, vec3 out) {
    MeshData m;
    const vec3 along = glm::normalize(b - a);
    const float total = glm::length(b - a);
    // Counter-clockwise from the room whichever way the wall runs.
    const bool flip = glm::dot(glm::cross(along, vec3(0, 1, 0)), out) < 0.0f;
    float v = 0.0f;
    for (size_t i = 0; i + 1 < profile.size(); ++i) {
        const vec2 d = profile[i + 1] - profile[i];
        const vec2 n2 = glm::normalize(vec2(-d.y, d.x));
        auto smooth = [&](size_t other) {
            const vec2 e = profile[other + 1] - profile[other];
            const vec2 o = glm::normalize(vec2(-e.y, e.x));
            return glm::dot(o, n2) > 0.766f ? glm::normalize(o + n2) : n2;
        };
        const vec2 na = i > 0 ? smooth(i - 1) : n2, nb = i + 2 < profile.size() ? smooth(i + 1) : n2;
        const u32 base = static_cast<u32>(m.vertices.size());
        const float next = v + glm::length(d);
        auto put = [&](vec3 at, vec2 p, vec2 n, float u, float w) {
            m.vertices.push_back({at + out * p.x + vec3(0, p.y, 0), glm::normalize(out * n.x + vec3(0, n.y, 0)), vec2(w, u)});
        };
        put(a, profile[i], na, 0, v);
        put(b, profile[i], na, total, v);
        put(b, profile[i + 1], nb, total, next);
        put(a, profile[i + 1], nb, 0, next);
        if (!flip)
            for (u32 k : {0u, 2u, 1u, 0u, 3u, 2u}) m.indices.push_back(base + k);
        else
            for (u32 k : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(base + k);
        v = next;
    }
    return m;
}

MeshData foliage(vec3 radius, int leaves, float leafSize, int seed) {
    MeshData m;
    m.vertices.reserve(static_cast<size_t>(leaves) * 8);
    for (int i = 0; i < leaves; ++i) {
        auto rnd = [&](int k) { return hash2(i, k, seed); };
        const float z = rnd(0) * 2.0f - 1.0f, a = rnd(1) * 6.2831853f, flat = std::sqrt(1.0f - z * z);
        const vec3 out(flat * std::cos(a), z, flat * std::sin(a));
        // Clumps: the crown's surface goes in and out, with leaves through its outer layer.
        const float clump = 0.72f + 0.4f * noise(out.x * 3.0f + 8.0f, out.y * 3.0f + out.z * 4.0f + 16.0f, 64, 64, seed + 3);
        const vec3 at = out * radius * clump * (0.82f + 0.2f * std::sqrt(rnd(2)));
        const vec3 n = glm::normalize(out + vec3(rnd(3) - 0.5f, rnd(4) - 0.1f, rnd(5) - 0.5f) * 1.5f);
        const vec3 t = glm::normalize(glm::cross(n, vec3(rnd(6) - 0.5f, rnd(7) - 0.5f, rnd(8) - 0.5f) + vec3(0.01f)));
        const vec3 b = glm::cross(n, t);
        const float size = leafSize * (0.6f + 0.8f * rnd(9));
        const vec2 uv(rnd(10), rnd(11)); // one colour a leaf
        for (float side : {1.0f, -1.0f}) {
            const u32 base = static_cast<u32>(m.vertices.size());
            // Lit by the crown as a whole, so neighbours don't flicker between light and dark.
            const vec3 normal = glm::normalize(n * side + out * 0.8f);
            for (vec3 q : {-t * size, -b * size * 0.45f, t * size, b * size * 0.45f}) m.vertices.push_back({at + q, normal, uv});
            if (side > 0)
                for (u32 k : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(base + k);
            else
                for (u32 k : {0u, 2u, 1u, 0u, 3u, 2u}) m.indices.push_back(base + k);
        }
    }
    return m;
}

} // namespace sd::sandbox::room
