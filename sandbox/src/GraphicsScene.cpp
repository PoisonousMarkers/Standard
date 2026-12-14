// Graphics showcase: a foggy stone cellar at night, built to exercise the renderer.
//   - procedural PBR textures (cobbles with puddles, brick, wood, brass) with normal,
//     roughness/metal and AO maps
//   - a flickering lantern (shadowed point light) and moonlight through a barred window
//     (shadowed spot light) scattering in volumetric fog
//   - metal spheres from mirror to matte for screen-space reflections
// Keys: WASD + mouse walk, F5 quality preset, F6 fog, F7 SSAO, F8 SSR, F9 TAA,
// F10 bloom, F11 shadows, B motion blur, N depth of field, V debug view, T tonemapper,
// G grade preset, H hide help, Esc quit. SD_GFX_SHOT=0..3 starts at a fixed camera pose.
#include "GraphicsScene.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace sd::sandbox {

namespace {

// --- Tiny procedural texture kit -----------------------------------------------------

float hash2(int x, int y, int seed) {
    u32 h = static_cast<u32>(x) * 374761393u + static_cast<u32>(y) * 668265263u + static_cast<u32>(seed) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffff) / static_cast<float>(0xffffff);
}

// Tileable value noise with period `period` cells.
float tileNoise(float x, float y, int period, int seed) {
    int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto h = [&](int a, int b) { return hash2(((a % period) + period) % period, ((b % period) + period) % period, seed); };
    float a = h(xi, yi), b = h(xi + 1, yi), c = h(xi, yi + 1), d = h(xi + 1, yi + 1);
    return glm::mix(glm::mix(a, b, fx), glm::mix(c, d, fx), fy);
}

float fbm(float u, float v, int basePeriod, int octaves, int seed) {
    float sum = 0, amp = 0.5f, norm = 0;
    int period = basePeriod;
    for (int o = 0; o < octaves; ++o) {
        sum += tileNoise(u * period, v * period, period, seed + o * 17) * amp;
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / norm;
}

struct Maps {
    int size;
    std::vector<float> height;
    std::vector<vec3> albedo;    // sRGB
    std::vector<float> rough;
    std::vector<float> metal;
    std::vector<float> ao;
    explicit Maps(int n) : size(n), height(n * n), albedo(n * n), rough(n * n, 0.6f), metal(n * n, 0.0f), ao(n * n, 1.0f) {}
};

u8 to8(float v) { return static_cast<u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

struct MaterialImages {
    Image albedo, normal, mr, ao;
};

MaterialImages bake(const Maps& m, float bumpStrength) {
    const int n = m.size;
    MaterialImages out;
    for (Image* img : {&out.albedo, &out.normal, &out.mr, &out.ao}) {
        img->width = img->height = static_cast<u32>(n);
        img->pixels.resize(static_cast<size_t>(n) * n * 4);
    }
    auto H = [&](int x, int y) { return m.height[((y + n) % n) * n + ((x + n) % n)]; };
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            size_t i = static_cast<size_t>(y) * n + x;
            u8* a = &out.albedo.pixels[i * 4];
            a[0] = to8(m.albedo[i].r);
            a[1] = to8(m.albedo[i].g);
            a[2] = to8(m.albedo[i].b);
            a[3] = 255;
            // Tangent-space normal, +Y = up in the image (OpenGL / glTF convention).
            float dx = (H(x + 1, y) - H(x - 1, y)) * 0.5f * bumpStrength;
            float dy = (H(x, y + 1) - H(x, y - 1)) * 0.5f * bumpStrength;
            vec3 nn = glm::normalize(vec3(-dx, dy, 1.0f));
            u8* p = &out.normal.pixels[i * 4];
            p[0] = to8(nn.x * 0.5f + 0.5f);
            p[1] = to8(nn.y * 0.5f + 0.5f);
            p[2] = to8(nn.z * 0.5f + 0.5f);
            p[3] = 255;
            u8* r = &out.mr.pixels[i * 4];
            r[0] = 255;
            r[1] = to8(m.rough[i]);
            r[2] = to8(m.metal[i]);
            r[3] = 255;
            u8* o = &out.ao.pixels[i * 4];
            o[0] = o[1] = o[2] = to8(m.ao[i]);
            o[3] = 255;
        }
    }
    return out;
}

// Cobblestones (Voronoi cells) with water pooled in the gaps and low spots.
Maps makeCobbles(int n) {
    Maps m(n);
    const int cells = 6;
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float u = (x + 0.5f) / n * cells, v = (y + 0.5f) / n * cells;
            int cx = static_cast<int>(u), cy = static_cast<int>(v);
            float d1 = 9, d2 = 9;
            int id = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    int gx = cx + i, gy = cy + j;
                    int wx = ((gx % cells) + cells) % cells, wy = ((gy % cells) + cells) % cells;
                    vec2 p(gx + 0.15f + 0.7f * hash2(wx, wy, 1), gy + 0.15f + 0.7f * hash2(wx, wy, 2));
                    float d = glm::length(p - vec2(u, v));
                    if (d < d1) {
                        d2 = d1;
                        d1 = d;
                        id = wx * 31 + wy;
                    } else if (d < d2) {
                        d2 = d;
                    }
                }
            float edge = d2 - d1;                         // 0 at the gap between stones
            float stone = glm::smoothstep(0.02f, 0.22f, edge);
            float detail = fbm(static_cast<float>(x) / n, static_cast<float>(y) / n, 8, 4, 7);
            size_t k = static_cast<size_t>(y) * n + x;
            m.height[k] = stone * (0.75f + 0.25f * hash2(id, 0, 3)) + detail * 0.15f;
            float tone = 0.55f + 0.45f * hash2(id, 1, 4);
            vec3 base = glm::mix(vec3(0.33f, 0.31f, 0.29f), vec3(0.45f, 0.42f, 0.38f), tone) * (0.8f + 0.4f * detail);
            vec3 grout = vec3(0.12f, 0.11f, 0.1f);
            // Puddles: low areas of a large noise.
            float wet = glm::smoothstep(0.52f, 0.6f, fbm(static_cast<float>(x) / n, static_cast<float>(y) / n, 2, 3, 11));
            float puddle = std::max(wet, (1.0f - stone) * 0.8f);
            m.albedo[k] = glm::mix(grout, base, stone) * (1.0f - 0.45f * puddle);
            m.rough[k] = glm::mix(glm::mix(0.95f, 0.7f, stone), 0.06f, puddle);
            m.ao[k] = glm::mix(0.45f, 1.0f, stone);
            if (wet > 0.5f) m.height[k] = std::max(m.height[k], 0.55f); // water levels the surface
        }
    }
    return m;
}

Maps makeBricks(int n) {
    Maps m(n);
    const int rows = 8, cols = 4;
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float v = (y + 0.5f) / n * rows;
            int row = static_cast<int>(v);
            float u = (x + 0.5f) / n * cols + (row % 2) * 0.5f;
            int col = static_cast<int>(std::floor(u));
            float fu = u - col, fv = v - row;
            float mortarX = std::min(fu, 1 - fu) * 2.0f, mortarY = std::min(fv, 1 - fv) * 2.0f;
            float edge = std::min(mortarX * 2.2f, mortarY);
            float brick = glm::smoothstep(0.05f, 0.18f, edge);
            float detail = fbm(static_cast<float>(x) / n, static_cast<float>(y) / n, 16, 4, 21);
            int id = (col % cols + cols) % cols + row * 7;
            size_t k = static_cast<size_t>(y) * n + x;
            m.height[k] = brick * (0.85f + 0.15f * detail) - (1 - brick) * 0.1f;
            vec3 tone = glm::mix(vec3(0.42f, 0.2f, 0.14f), vec3(0.55f, 0.32f, 0.22f), hash2(id, 0, 5));
            tone *= 0.75f + 0.5f * detail;
            float soot = glm::smoothstep(0.4f, 0.8f, fbm(static_cast<float>(x) / n, static_cast<float>(y) / n, 3, 3, 9));
            tone = glm::mix(tone, vec3(0.08f, 0.07f, 0.06f), soot * 0.6f);
            m.albedo[k] = glm::mix(vec3(0.3f, 0.29f, 0.27f), tone, brick);
            m.rough[k] = glm::mix(0.95f, 0.78f, brick);
            m.ao[k] = glm::mix(0.35f, 1.0f, brick);
        }
    }
    return m;
}

Maps makeWood(int n) {
    Maps m(n);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float u = static_cast<float>(x) / n, v = static_cast<float>(y) / n;
            float warp = fbm(u, v, 4, 3, 31) * 3.0f;
            float grain = 0.5f + 0.5f * std::sin((u * 24.0f + warp) * 6.2831853f);
            float fine = fbm(u, v * 0.25f, 32, 2, 33);
            int plank = static_cast<int>(v * 4);
            float seam = std::min(std::fmod(v * 4, 1.0f), 1 - std::fmod(v * 4, 1.0f));
            float gap = glm::smoothstep(0.0f, 0.03f, seam);
            size_t k = static_cast<size_t>(y) * n + x;
            vec3 dark(0.18f, 0.1f, 0.05f), light(0.42f, 0.26f, 0.13f);
            vec3 c = glm::mix(dark, light, grain * 0.6f + fine * 0.4f) * (0.8f + 0.4f * hash2(plank, 0, 6));
            m.albedo[k] = c * glm::mix(0.3f, 1.0f, gap);
            m.height[k] = grain * 0.15f + gap * 0.6f;
            m.rough[k] = 0.55f + 0.3f * fine;
            m.ao[k] = glm::mix(0.5f, 1.0f, gap);
        }
    }
    return m;
}

Maps makeBrass(int n) {
    Maps m(n);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float u = static_cast<float>(x) / n, v = static_cast<float>(y) / n;
            float tarnish = glm::smoothstep(0.45f, 0.75f, fbm(u, v, 4, 4, 41));
            float scratches = fbm(u * 0.1f, v, 64, 2, 43);
            size_t k = static_cast<size_t>(y) * n + x;
            m.albedo[k] = glm::mix(vec3(0.95f, 0.78f, 0.45f), vec3(0.35f, 0.3f, 0.2f), tarnish);
            m.metal[k] = glm::mix(1.0f, 0.4f, tarnish);
            m.rough[k] = glm::mix(0.22f + 0.15f * scratches, 0.75f, tarnish);
            m.height[k] = scratches * 0.05f;
        }
    }
    return m;
}

} // namespace

void GraphicsScene::makeMaterial(Material& out, const char* kind) {
    auto& r = app().renderer();
    Maps maps = std::string(kind) == "cobbles" ? makeCobbles(512)
              : std::string(kind) == "bricks" ? makeBricks(512)
              : std::string(kind) == "wood"   ? makeWood(512)
                                              : makeBrass(256);
    float bump = std::string(kind) == "cobbles" ? 6.0f : std::string(kind) == "bricks" ? 5.0f : 2.0f;
    MaterialImages img = bake(maps, bump);
    out.color = vec4(1.0f);
    out.albedo = r.createTexture(img.albedo, true);
    out.normalMap = r.createTexture(img.normal, false);
    out.metallicRoughness = r.createTexture(img.mr, false);
    out.occlusion = r.createTexture(img.ao, false);
    out.metallic = 1.0f;  // the maps carry the values
    out.roughness = 1.0f;
}

// Box with UVs scaled to world size so textures tile at `tile` metres.
MeshRef GraphicsScene::tiledBox(vec3 size, float tile) {
    MeshData d = primitives::box(size * 0.5f);
    for (Vertex& v : d.vertices) {
        vec3 an = glm::abs(v.normal);
        vec2 uv = an.y > 0.5f ? vec2(v.position.x, v.position.z) : an.x > 0.5f ? vec2(v.position.z, -v.position.y)
                                                                                : vec2(v.position.x, -v.position.y);
        v.uv = uv / tile;
    }
    return app().renderer().createMesh(d);
}

void GraphicsScene::onEnter() {
    auto& r = app().renderer();
    m_baseSettings = r.settings();

    Material cobbles, bricks, wood, brass;
    makeMaterial(cobbles, "cobbles");
    makeMaterial(bricks, "bricks");
    makeMaterial(wood, "wood");
    makeMaterial(brass, "brass");
    // Break up the tiling: shifted cobbles, and large-scale blotches on everything.
    cobbles.antiTiling = 1.0f;
    cobbles.macroVariation = 0.7f;
    cobbles.detailScale = 3.7f;
    cobbles.detailStrength = 0.35f;
    cobbles.wetness = 0.2f;         // a damp cellar floor with standing water
    cobbles.puddles = 0.45f;
    bricks.macroVariation = 0.8f;   // offsets would misalign the courses, so blotches only
    wood.macroVariation = 0.5f;

    environment.clearColor = color::hex(0x0a0d14);
    environment.ambient = color::hex(0x161b26);
    environment.ambientIntensity = 0.6f;
    environment.fog = true;
    environment.fogColor = color::hex(0x0b0e15);
    environment.fogStart = 1.0f;
    environment.fogEnd = 60.0f;
    environment.fogNoise = 0.7f;
    environment.fogAnisotropy = 0.65f;
    environment.fogLightScattering = 0.5f;
    environment.post.exposureTarget = 0.12f;
    environment.post.vignette = 0.35f;
    environment.post.filmGrain = 0.02f;
    environment.post.bloomIntensity = 0.05f;
    environment.post.focusDistance = 2.5f;
    environment.post.aperture = 1.8f;
    environment.post.shadowTint = vec3(-0.01f, 0.0f, 0.03f);
    environment.post.highlightTint = vec3(0.03f, 0.01f, -0.02f);

    World& w = world();
    const float W = 10.0f, D = 14.0f, H = 4.0f, t = 0.4f;
    // Reflections line up with the cellar walls.
    environment.probeBoxMin = vec3(-W * 0.5f, 0.0f, -D * 0.5f);
    environment.probeBoxMax = vec3(W * 0.5f, H, D * 0.5f);
    auto box = [&](const char* name, vec3 center, vec3 size, const Material& m, float tile) {
        Entity e = w.create(Transform{center}, name);
        w.add<MeshRenderer>(e, tiledBox(size, tile), m);
        w.add<Collider>(e, Collider::box(size * 0.5f, kLayerWall));
        return e;
    };

    box("Floor", {0, -0.1f, 0}, {W, 0.2f, D}, cobbles, 2.5f);
    box("Ground", {0, -0.105f, 0}, {80.0f, 0.2f, 80.0f}, cobbles, 2.5f); // outside, just under the cellar floor
    box("Ceiling", {0, H + 0.1f, 0}, {W, 0.2f, D}, wood, 3.0f);
    box("Wall E", {W * 0.5f + t * 0.5f, H * 0.5f, 0}, {t, H, D}, bricks, 2.0f);
    box("Wall N", {0, H * 0.5f, -D * 0.5f - t * 0.5f}, {W + 2 * t, H, t}, bricks, 2.0f);
    box("Wall S", {0, H * 0.5f, D * 0.5f + t * 0.5f}, {W + 2 * t, H, t}, bricks, 2.0f);
    // West wall with a window opening (y 1.6..3.0, z -2..0) and three bars.
    const float wx = -W * 0.5f - t * 0.5f;
    box("Wall W low", {wx, 0.8f, 0}, {t, 1.6f, D}, bricks, 2.0f);
    box("Wall W high", {wx, 3.5f, 0}, {t, 1.0f, D}, bricks, 2.0f);
    box("Wall W a", {wx, 2.3f, -4.5f}, {t, 1.4f, 5.0f}, bricks, 2.0f);
    box("Wall W b", {wx, 2.3f, 3.5f}, {t, 1.4f, 7.0f}, bricks, 2.0f);
    Material iron;
    iron.color = color::hex(0x2a2a2c, 1.0f);
    iron.metallic = 1.0f;
    iron.roughness = 0.55f;
    for (int i = 0; i < 3; ++i) box("Bar", {wx, 2.3f, -1.5f + i * 0.5f}, {0.06f, 1.4f, 0.06f}, iron, 1.0f);

    // Beams.
    for (int i = 0; i < 4; ++i) box("Beam", {0, H - 0.2f, -5.0f + i * 3.4f}, {W, 0.3f, 0.35f}, wood, 2.0f);

    // Table and barrels-ish crates.
    box("Table", {1.8f, 0.8f, -2.5f}, {2.2f, 0.12f, 1.1f}, wood, 1.5f);
    for (vec3 p : {vec3(0.85f, 0.37f, -2.05f), vec3(2.75f, 0.37f, -2.05f), vec3(0.85f, 0.37f, -2.95f), vec3(2.75f, 0.37f, -2.95f)})
        box("Leg", p, {0.1f, 0.74f, 0.1f}, wood, 1.0f);
    box("Crate", {-3.6f, 0.45f, -5.6f}, {0.9f, 0.9f, 0.9f}, wood, 1.0f);
    box("Crate", {-3.4f, 1.25f, -5.5f}, {0.7f, 0.7f, 0.7f}, wood, 1.0f);
    box("Crate", {3.9f, 0.5f, 4.5f}, {1.0f, 1.0f, 1.0f}, wood, 1.0f);

    // Sphere row: mirror chrome -> rough iron, gold, textured brass.
    MeshRef sphere = r.createMesh(primitives::sphere(0.5f, 64, 32));
    for (int i = 0; i < 5; ++i) {
        Material m;
        m.color = color::hex(0xd8d8dc, 1.0f);
        m.metallic = 1.0f;
        m.roughness = 0.05f + i * 0.2f;
        Entity e = w.create(Transform{{-2.4f + i * 1.1f, 0.45f, 2.5f}, quat(1, 0, 0, 0), vec3(0.8f)}, "Sphere");
        w.add<MeshRenderer>(e, sphere, m);
    }
    {
        Material gold;
        gold.color = color::hex(0xffd27a, 1.0f);
        gold.metallic = 1.0f;
        gold.roughness = 0.25f;
        Entity e = w.create(Transform{{3.6f, 0.45f, 2.5f}, quat(1, 0, 0, 0), vec3(0.8f)}, "Gold");
        w.add<MeshRenderer>(e, sphere, gold);
        Material plastic;
        plastic.color = color::hex(0x8a1c1c, 1.0f);
        plastic.roughness = 0.3f;
        Entity p = w.create(Transform{{-3.6f, 0.45f, 2.5f}, quat(1, 0, 0, 0), vec3(0.8f)}, "Lacquer");
        w.add<MeshRenderer>(p, sphere, plastic);
    }

    // The lantern on the table: brass frame, glass, flame.
    const vec3 lantern{1.4f, 0.86f, -2.4f};
    MeshRef cube = r.createMesh(primitives::cube());
    auto part = [&](vec3 offset, vec3 size, const Material& m, bool shadows = true) {
        Material mm = m;
        mm.castShadows = shadows;
        Entity e = w.create(Transform{lantern + offset, quat(1, 0, 0, 0), size}, "Lantern");
        w.add<MeshRenderer>(e, cube, mm);
    };
    part({0, 0.02f, 0}, {0.22f, 0.04f, 0.22f}, brass);
    part({0, 0.38f, 0}, {0.24f, 0.05f, 0.24f}, brass);
    for (vec3 c : {vec3(-0.1f, 0.2f, -0.1f), vec3(0.1f, 0.2f, -0.1f), vec3(-0.1f, 0.2f, 0.1f), vec3(0.1f, 0.2f, 0.1f)})
        part(c, {0.02f, 0.34f, 0.02f}, brass);
    Material glass;
    glass.color = vec4(0.9f, 0.95f, 1.0f, 0.12f);
    glass.roughness = 0.05f;
    part({0, 0.2f, 0}, {0.19f, 0.32f, 0.19f}, glass, false);
    Material flame;
    flame.color = vec4(1.0f, 0.7f, 0.35f, 1.0f);
    flame.emissive = color::hex(0xffa040);
    flame.emissiveIntensity = 30.0f;
    flame.unlit = true;
    m_flame = w.create(Transform{lantern + vec3(0, 0.17f, 0), quat(1, 0, 0, 0), vec3(0.03f, 0.07f, 0.03f)}, "Flame");
    w.add<MeshRenderer>(m_flame, cube, flame);

    m_lanternLight = w.create(Transform{lantern + vec3(0, 0.2f, 0)}, "Lantern light");
    PointLightComponent pl;
    pl.color = color::hex(0xffb060);
    pl.intensity = 3.0f;
    pl.radius = 12.0f;
    pl.sourceRadius = 0.03f;
    w.add<PointLightComponent>(m_lanternLight, pl);

    // Moonlight: the directional light, through the barred window. The walls and ceiling
    // shadow everything else (cascaded shadow maps).
    environment.sun = true;
    environment.sunDirection = glm::normalize(vec3(3.8f, -3.7f, 0.4f));
    environment.sunColor = color::hex(0x8fb0ff);
    environment.sunIntensity = 1.6f;
    environment.sunAngle = 0.55f;
    environment.sunVolumetric = 1.8f;

    // A dim red ember in the far corner for colour contrast.
    PointLightComponent ember;
    ember.color = color::hex(0xff3010);
    ember.intensity = 0.6f;
    ember.radius = 4.0f;
    ember.castShadows = false;
    w.add<PointLightComponent>(w.create(Transform{{3.8f, 0.3f, -6.2f}}, "Ember"), ember);

    m_player.setPosition({-1.0f, 0.0f, 5.5f});
    m_player.lookAt({1.4f, 1.0f, -2.4f});
    if (const char* shot = SDL_getenv("SD_GFX_SHOT")) applyShot(std::atoi(shot));
    // SD_GFX_OPTS: comma list for automated captures, e.g. "low,nofog,dof,blur,aces,view=2".
    if (const char* opts = SDL_getenv("SD_GFX_OPTS")) {
        RenderSettings& s = r.settings();
        std::string o = std::string(",") + opts + ",";
        auto has = [&](const char* k) { return o.find(std::string(",") + k + ",") != std::string::npos; };
        if (has("low")) s = RenderSettings::forQuality(Quality::Low);
        if (has("medium")) s = RenderSettings::forQuality(Quality::Medium);
        if (has("ultra")) s = RenderSettings::forQuality(Quality::Ultra);
        if (has("nofog")) s.volumetricFog = false;
        if (has("nossao")) s.ssao = false;
        if (has("nossr")) s.ssr = false;
        if (has("noprobe")) s.reflectionProbe = false;
        if (has("nocontact")) s.contactShadows = false;
        if (has("notaa")) s.antiAliasing = AntiAliasing::None;
        if (has("noshadows")) s.shadows = false;
        if (has("nobloom")) s.bloom = false;
        if (has("dof")) s.depthOfField = true;
        if (has("blur")) s.motionBlur = true;
        if (has("aces")) environment.post.tonemapper = Tonemapper::ACES;
        if (has("nohelp")) m_showHelp = false;
        if (auto p = o.find(",view="); p != std::string::npos)
            s.debugView = static_cast<RenderSettings::Debug>(std::atoi(o.c_str() + p + 6));
        if (has("spin")) m_spin = true;
        if (has("day")) {
            // Afternoon sun and sky instead of moonlight (pair with SD_GFX_SHOT=4 to stand outside).
            environment.sky = true;
            environment.sunDirection = glm::normalize(vec3(0.55f, -0.45f, 0.35f));
            environment.sunColor = color::hex(0xfff1dc);
            environment.sunIntensity = 4.0f;
            environment.sunVolumetric = 1.0f;
            environment.fogNoise = 0.3f;
            environment.fogDensity = 0.004f;
            environment.fogColor = color::hex(0x5d6c80);
            environment.ambient = color::hex(0x2a3442);
            environment.post.exposureTarget = 0.18f;
            environment.post.vignette = 0.2f;
            environment.post.shadowTint = vec3(0.0f);
            environment.post.highlightTint = vec3(0.0f);
        }
        if (has("bench")) {
            // Time each quality preset (run with --novsync), log the averages, quit.
            m_bench = true;
            m_spin = true;
            s = RenderSettings::forQuality(Quality::Low);
        }
    }
    m_player.applyToCamera(camera, 1.0f);
    app().renderer().resetHistory();
}

void GraphicsScene::applyShot(int shot) {
    m_fixedShot = true;
    m_player.captureMouse = false;
    switch (shot) {
    default:
    case 0: m_player.setPosition({-1.0f, 0.0f, 5.5f}); m_player.lookAt({1.4f, 1.0f, -2.4f}); break;
    case 1: m_player.setPosition({2.6f, 0.0f, 0.4f}); m_player.lookAt({-4.8f, 2.0f, -1.2f}); break;      // window shafts
    case 2: m_player.setPosition({0.2f, -0.6f, 5.0f}); m_player.lookAt({0.0f, 0.3f, 2.5f}); break;      // spheres + puddles
    case 3: m_player.setPosition({2.2f, -0.6f, -0.9f}); m_player.lookAt({1.4f, 0.9f, -2.4f}); break;    // lantern close-up
    case 4: m_player.setPosition({-17.0f, 0.0f, 10.0f}); m_player.lookAt({-5.0f, 3.0f, -1.0f}); break;  // outside, sky
    case 5: m_player.setPosition({12.0f, 0.0f, 14.0f}); m_player.lookAt({-6.0f, 7.0f, -4.0f}); break;  // outside, towards the sun
    }
}

void GraphicsScene::onExit() { app().window().setRelativeMouse(false); }

void GraphicsScene::fixedUpdate(float dt) {
    if (!m_fixedShot) m_player.fixedUpdate(world(), app().input(), dt);
}

void GraphicsScene::update(float dt) {
    Input& in = app().input();
    RenderSettings& s = app().renderer().settings();
    PostProcess& pp = environment.post;
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_F5)) {
        int q = (static_cast<int>(s.quality) + 1) % 4;
        s = RenderSettings::forQuality(static_cast<Quality>(q));
    }
    if (in.pressed(SDL_SCANCODE_F6)) s.volumetricFog = !s.volumetricFog;
    if (in.pressed(SDL_SCANCODE_F7)) s.ssao = !s.ssao;
    if (in.pressed(SDL_SCANCODE_F8)) s.ssr = !s.ssr;
    if (in.pressed(SDL_SCANCODE_F9))
        s.antiAliasing = s.antiAliasing == AntiAliasing::TAA ? AntiAliasing::None : AntiAliasing::TAA;
    if (in.pressed(SDL_SCANCODE_F10)) s.bloom = !s.bloom;
    if (in.pressed(SDL_SCANCODE_F11)) s.shadows = !s.shadows;
    if (in.pressed(SDL_SCANCODE_R)) s.reflectionProbe = !s.reflectionProbe;
    if (in.pressed(SDL_SCANCODE_B)) s.motionBlur = !s.motionBlur;
    if (in.pressed(SDL_SCANCODE_N)) s.depthOfField = !s.depthOfField;
    if (in.pressed(SDL_SCANCODE_V)) s.debugView = static_cast<RenderSettings::Debug>((static_cast<int>(s.debugView) + 1) % 8);
    if (in.pressed(SDL_SCANCODE_T)) pp.tonemapper = static_cast<Tonemapper>((static_cast<int>(pp.tonemapper) + 1) % 4);
    if (in.pressed(SDL_SCANCODE_H)) m_showHelp = !m_showHelp;

    if (m_bench) updateBench();
    if (!m_fixedShot) m_player.update(in, app().window(), dt);
    if (m_spin) m_player.setYawPitch(m_player.yaw() + dt * 1.5f, m_player.pitch()); // camera motion for blur tests

    // Flicker: two noise frequencies on intensity, a slight sway of the flame.
    m_time += dt;
    float flicker = 0.85f + 0.1f * std::sin(m_time * 13.0f) * std::sin(m_time * 7.3f + 1.0f) +
                    0.05f * std::sin(m_time * 31.0f);
    world().get<PointLightComponent>(m_lanternLight).intensity = 3.0f * flicker;
    world().get<MeshRenderer>(m_flame).material.emissiveIntensity = 30.0f * flicker;
}

void GraphicsScene::updateBench() {
    static const char* kNames[] = {"Low", "Medium", "High", "Ultra"};
    const u64 now = SDL_GetTicksNS();
    ++m_benchFrames;
    if (m_benchFrames == 60) m_benchStart = now; // skip warm-up (target and pipeline creation)
    if (m_benchFrames == 360) {
        double ms = (now - m_benchStart) * 1e-6 / 300.0;
        const RenderStats& st = app().renderer().stats();
        SD_INFO("BENCH {} ({}x{}): {:.2f} ms/frame ({:.0f} fps), {} draws, {} shadowed lights", kNames[m_benchPreset],
                st.renderSize.x, st.renderSize.y, ms, 1000.0 / ms, st.drawCalls, st.shadowedLights);
        m_benchFrames = 0;
        if (++m_benchPreset == 4) {
            app().quit();
            return;
        }
        app().renderer().settings() = RenderSettings::forQuality(static_cast<Quality>(m_benchPreset));
    }
}

void GraphicsScene::render(Renderer& renderer, float alpha) {
    m_player.applyToCamera(camera, alpha);
    Scene::render(renderer, alpha);
}

void GraphicsScene::renderOverlay(Renderer& r) {
    if (!m_showHelp) return;
    Overlay2D& ov = r.overlay();
    const RenderSettings& s = r.settings();
    static const char* kQuality[] = {"Low", "Medium", "High", "Ultra"};
    static const char* kTone[] = {"AgX", "ACES", "Reinhard", "None"};
    static const char* kDebug[] = {"-", "albedo", "normals", "roughness", "metallic", "AO", "shadows", "reflections"};
    auto onoff = [](bool b) { return b ? "on" : "off"; };
    std::string line1 = std::string("F5 quality ") + kQuality[static_cast<int>(s.quality)] + "   F6 fog " +
                        onoff(s.volumetricFog) + "   F7 SSAO " + onoff(s.ssao) + "   F8 SSR " + onoff(s.ssr) +
                        "   F9 TAA " + onoff(s.antiAliasing == AntiAliasing::TAA) + "   F10 bloom " + onoff(s.bloom) +
                        "   F11 shadows " + onoff(s.shadows);
    std::string line2 = std::string("R reflections ") + onoff(s.reflectionProbe) + "   B motion blur " + onoff(s.motionBlur) + "   N DoF " + onoff(s.depthOfField) +
                        "   T tonemap " + kTone[static_cast<int>(environment.post.tonemapper)] + "   V view " +
                        kDebug[static_cast<int>(s.debugView)] + "   H hide";
    vec2 size = vec2(r.frameSize());
    ov.rect({0, size.y - 52.0f}, {size.x, 52.0f}, {0, 0, 0, 0.45f});
    ov.text({12, size.y - 44.0f}, line1, {1, 1, 1, 0.85f}, 1.5f);
    ov.text({12, size.y - 22.0f}, line2, {1, 1, 1, 0.85f}, 1.5f);
}

} // namespace sd::sandbox
