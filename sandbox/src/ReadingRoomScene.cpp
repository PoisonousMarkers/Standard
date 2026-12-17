#include "ReadingRoomScene.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>

namespace sd::sandbox {

namespace {

// The room, in metres: x runs from the windows (west, -) to the east wall, z from the
// fireplace (north, -) to the south wall.
constexpr float kHalfX = 4.5f, kHalfZ = 3.6f, kHeight = 3.5f, kWall = 0.38f;
constexpr float kWindowZ[] = {-2.2f, 0.0f, 2.2f};
constexpr float kWindowWidth = 1.36f, kSill = 0.42f, kWindowTop = 2.95f;
constexpr float kRail = 0.92f; // chair rail height
constexpr float kShotSeconds = 8.0f, kFade = 0.5f;

float ease(float t) { return t * t * (3.0f - 2.0f * t); }

Material flat(u32 hex, float roughness, float metallic = 0.0f) {
    Material m;
    m.color = color::hex(hex, 1.0f);
    m.roughness = roughness;
    m.metallic = metallic;
    return m;
}

void scaleUv(MeshData& mesh, float tile) {
    for (Vertex& v : mesh.vertices) v.uv /= tile;
}

// A curtain: a sheet in folds, hanging from the top, drawn on both sides.
MeshData curtain(float width, float height, int folds, int seed) {
    MeshData m;
    const int nx = folds * 14, ny = 24;
    auto point = [&](float u, float v) {
        const float a = u * folds * 6.2831853f, s = static_cast<float>(seed);
        const float gather = 0.72f + 0.28f * v; // pulled together at the top
        const float depth = 0.05f * (0.65f + 0.35f * std::sin(u * 9.0f + s)) * (0.7f + 0.5f * v);
        return vec3((u - 0.5f) * width * gather + 0.012f * std::sin(a * 2.0f + v * 3.0f + s),
                    height * (1.0f - v), depth * std::sin(a + 0.5f * std::sin(v * 4.0f + s)));
    };
    for (int side = 0; side < 2; ++side) {
        const u32 base = static_cast<u32>(m.vertices.size());
        const float sign = side ? -1.0f : 1.0f;
        for (int j = 0; j <= ny; ++j)
            for (int i = 0; i <= nx; ++i) {
                const float u = static_cast<float>(i) / nx, v = static_cast<float>(j) / ny, e = 0.001f;
                const vec3 n = glm::normalize(glm::cross(point(u + e, v) - point(u - e, v), point(u, v - e) - point(u, v + e))) * sign;
                m.vertices.push_back({point(u, v) + n * 0.0015f, n, vec2(u * width * 1.6f, v * height) / 0.06f});
            }
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const u32 q = base + static_cast<u32>(j * (nx + 1) + i), r = q + static_cast<u32>(nx) + 1;
                if (side)
                    for (u32 k : {q, q + 1, r + 1, q, r + 1, r}) m.indices.push_back(k);
                else
                    for (u32 k : {q, r + 1, q + 1, q, r, r + 1}) m.indices.push_back(k);
            }
    }
    return m;
}

} // namespace

// --- Building blocks ---------------------------------------------------------------------

Entity ReadingRoomScene::add(const char* entityName, const MeshData& mesh, const Material& mat, vec3 position, float yaw) {
    Transform t{position};
    t.rotation = glm::angleAxis(glm::radians(yaw), vec3(0, 1, 0));
    Entity e = world().create(t, entityName);
    world().add<MeshRenderer>(e, app().renderer().createMesh(mesh), mat);
    return e;
}

void ReadingRoomScene::solid(vec3 center, vec3 size) {
    Entity e = world().create(Transform{center}, "Collider");
    world().add<Collider>(e, Collider::box(size * 0.5f, kLayerWall));
}

Material ReadingRoomScene::surface(const char* photo, const char* resolution, room::MaterialImages (*procedural)(int), int size) {
    auto& r = app().renderer();
    Material m;
    m.metallic = m.roughness = 1.0f; // the maps carry the values
    if (photo && !m_assets.empty()) {
        const std::string base = m_assets + "textures/" + photo;
        const std::string end = std::string("_") + resolution + ".jpg";
        m.albedo = r.loadTexture(base + "_diff" + end, true);
        m.normalMap = r.loadTexture(base + "_nor_gl" + end, false);
        m.metallicRoughness = r.loadTexture(base + "_arm" + end, false);
        m.occlusion = m.metallicRoughness;
        if (m.albedo && m.normalMap && m.metallicRoughness) return m;
    }
    const room::MaterialImages images = procedural(size);
    m.albedo = r.createTexture(images.albedo, true);
    m.normalMap = r.createTexture(images.normal, false);
    m.metallicRoughness = r.createTexture(images.mr, false);
    m.occlusion = m.metallicRoughness;
    return m;
}

bool ReadingRoomScene::hasOwn(const std::string& asset) const {
    return !m_assets.empty() && SDL_GetPathInfo((assets::root() + m_assets + "blender/" + asset + ".glb").c_str(), nullptr);
}

bool ReadingRoomScene::prop(const std::string& asset, vec3 position, float yaw, float scale, const Tweak& tweak) {
    if (m_assets.empty()) return false;
    const ModelRef model = app().renderer().loadModel(hasOwn(asset) ? m_assets + "blender/" + asset + ".glb" : m_assets + asset + "/" + asset + "_2k.gltf");
    if (!model) return false;
    Transform t{position};
    t.rotation = glm::angleAxis(glm::radians(yaw), vec3(0, 1, 0));
    t.scale = vec3(scale);
    for (const ModelPart& part : model->parts) {
        Material m = part.material;
        if (tweak && !tweak(part.name, m)) continue;
        Entity e = world().create(Transform::fromMatrix(t.matrix() * part.transform), asset);
        world().add<MeshRenderer>(e, part.mesh, m);
    }
    return true;
}

// --- The room ------------------------------------------------------------------------------

void ReadingRoomScene::buildShell() {
    // Floor: herringbone laid at 45 degrees to the walls.
    {
        MeshData d = primitives::plane(2 * kHalfX + 0.8f, 2 * kHalfZ + 0.8f, 1);
        for (Vertex& v : d.vertices) v.uv = vec2(v.position.x + v.position.z, v.position.z - v.position.x) * 0.70710678f / 2.16f;
        add("Floor", d, m_oak);
        MeshData slab = primitives::box(vec3(kHalfX + 0.6f, 0.1f, kHalfZ + 0.6f));
        add("Slab", slab, flat(0x40382f, 0.9f), {0, -0.101f, 0});
    }
    Material ceiling = m_plaster;
    ceiling.color = color::hex(0xf4f1ea, 1.0f);
    add("Ceiling", room::bevelBox({2 * kHalfX + 1.0f, 0.3f, 2 * kHalfZ + 1.0f}, 0.001f, 2.0f), ceiling, {0, kHeight + 0.15f, 0});

    Material wall = m_plaster;
    wall.color = color::hex(0x8fa08d, 1.0f); // sage
    auto box = [&](const char* label, vec3 lo, vec3 hi, const Material& m, float bevel = 0.001f) {
        add(label, room::bevelBox(hi - lo, bevel, 2.0f), m, (lo + hi) * 0.5f);
        solid((lo + hi) * 0.5f, hi - lo);
    };
    const float X = kHalfX, Z = kHalfZ, H = kHeight, t = kWall;
    box("Wall N", {-X - t, 0, -Z - t}, {X + t, H, -Z}, wall);
    box("Wall S", {-X - t, 0, Z}, {X + t, H, Z + t}, wall);
    box("Wall E", {X, 0, -Z}, {X + t, H, Z}, wall);
    // West wall: piers between the windows, with the wall below and above them.
    box("Wall W low", {-X - t, 0, -Z}, {-X, kSill, Z}, wall);
    box("Wall W high", {-X - t, kWindowTop, -Z}, {-X, H, Z}, wall);
    float z = -Z;
    for (float w : kWindowZ) {
        box("Pier", {-X - t, kSill, z}, {-X, kWindowTop, w - kWindowWidth * 0.5f}, wall);
        z = w + kWindowWidth * 0.5f;
    }
    box("Pier", {-X - t, kSill, z}, {-X, kWindowTop, Z}, wall);

    // Mouldings: (distance from the wall, height), listed from top to bottom.
    auto run = [&](const std::vector<vec2>& profile, vec3 a, vec3 b, vec3 out) {
        add("Moulding", room::moulding(profile, a, b, out), m_trim);
    };
    const std::vector<vec2> skirting = {{0.0f, 0.2f}, {0.008f, 0.2f}, {0.014f, 0.19f}, {0.014f, 0.176f}, {0.022f, 0.165f}, {0.024f, 0.15f}, {0.024f, 0.0f}};
    const std::vector<vec2> rail = {{0.0f, 0.05f}, {0.03f, 0.05f}, {0.036f, 0.043f}, {0.036f, 0.032f}, {0.024f, 0.022f}, {0.016f, 0.008f}, {0.01f, 0.0f}, {0.0f, 0.0f}};
    const std::vector<vec2> crown = {{0.17f, 0.0f}, {0.17f, -0.018f}, {0.155f, -0.024f}, {0.135f, -0.034f}, {0.11f, -0.055f}, {0.085f, -0.085f},
                                     {0.062f, -0.115f}, {0.045f, -0.135f}, {0.03f, -0.145f}, {0.03f, -0.165f}, {0.018f, -0.175f}, {0.012f, -0.2f}, {0.0f, -0.205f}};
    struct Side { vec3 a, b, out; };
    const Side sides[] = {{{-X, 0, -Z}, {X, 0, -Z}, {0, 0, 1}}, {{-X, 0, Z}, {X, 0, Z}, {0, 0, -1}},
                          {{X, 0, -Z}, {X, 0, Z}, {-1, 0, 0}}, {{-X, 0, -Z}, {-X, 0, Z}, {1, 0, 0}}};
    for (const Side& s : sides) {
        run(crown, s.a + vec3(0, H, 0), s.b + vec3(0, H, 0), s.out);
        run(skirting, s.a, s.b, s.out);
    }
    // Wainscot on the east and south walls: a painted panel with raised frames under a rail.
    const std::vector<vec2> frame = {{0.0f, 0.022f}, {0.01f, 0.022f}, {0.016f, 0.016f}, {0.012f, 0.008f}, {0.004f, 0.0f}, {0.0f, 0.0f}};
    for (int i : {1, 2}) {
        const Side& s = sides[i];
        const vec3 along = glm::normalize(s.b - s.a);
        const float length = glm::length(s.b - s.a);
        const vec3 size = glm::abs(along) * length + glm::abs(s.out) * 0.012f + vec3(0, kRail, 0);
        add("Wainscot", room::bevelBox(size, 0.001f, 2.0f), m_trim, (s.a + s.b) * 0.5f + s.out * 0.006f + vec3(0, kRail * 0.5f, 0));
        run(rail, s.a + vec3(0, kRail, 0) + s.out * 0.012f, s.b + vec3(0, kRail, 0) + s.out * 0.012f, s.out);
        const int panels = static_cast<int>(std::round(length / 0.95f));
        const float pitch = length / panels, inset = 0.09f, low = 0.3f, high = kRail - 0.1f;
        for (int k = 0; k < panels; ++k) {
            const vec3 p0 = s.a + along * (k * pitch + inset) + s.out * 0.012f, p1 = s.a + along * ((k + 1) * pitch - inset) + s.out * 0.012f;
            run(frame, p0 + vec3(0, low, 0), p1 + vec3(0, low, 0), s.out);
            run(frame, p0 + vec3(0, high, 0), p1 + vec3(0, high, 0), s.out);
            for (vec3 p : {p0, p1 - along * 0.022f})
                add("Panel", room::bevelBox(glm::abs(along) * 0.022f + glm::abs(s.out) * 0.016f + vec3(0, high - low + 0.022f, 0), 0.006f), m_trim,
                    p + along * 0.011f + s.out * 0.006f + vec3(0, (low + high) * 0.5f + 0.011f, 0));
        }
    }
    // Ceiling rose.
    add("Rose", room::lathe({{0.0f, -0.05f}, {0.06f, -0.05f}, {0.09f, -0.035f}, {0.16f, -0.03f}, {0.2f, -0.045f}, {0.24f, -0.03f}, {0.3f, -0.022f},
                             {0.35f, -0.03f}, {0.38f, -0.015f}, {0.42f, -0.012f}, {0.43f, 0.0f}}, 96), m_trim, {0.3f, H, 0.2f});

    // The garden outside.
    Material lawn = surface(nullptr, "", room::grass, 1024);
    lawn.antiTiling = 1.0f;
    MeshData ground = primitives::plane(160.0f, 160.0f, 1);
    for (Vertex& v : ground.vertices) v.uv = vec2(v.position.x, v.position.z) / 3.0f;
    add("Lawn", ground, lawn, {-60.0f, -0.45f, 0});
    Material leaves = lawn;
    leaves.normalMap = nullptr;
    leaves.color = color::hex(0xe0d8a8, 1.0f);
    auto& r = app().renderer();
    const MeshRef hedge = r.createMesh(room::foliage({1.3f, 1.5f, 2.6f}, 11000, 0.092f, 5)), treetop = r.createMesh(room::foliage({2.6f, 2.4f, 2.6f}, 15000, 0.138f, 9));
    auto plant = [&](const MeshRef& mesh, vec3 at, float yaw, float scale) {
        Entity e = world().create(Transform{at, glm::angleAxis(yaw, vec3(0, 1, 0)), vec3(scale)}, "Garden");
        world().add<MeshRenderer>(e, mesh, leaves);
    };
    for (int i = 0; i < 9; ++i) plant(hedge, {-17.0f - 0.5f * (i % 2), 0.35f, -18.0f + i * 4.4f}, 0.1f * (i % 3) + (i % 2) * 3.14f, 1.0f + 0.07f * (i % 4));
    const vec3 trees[] = {{-25.0f, 4.6f, -11.0f}, {-29.0f, 5.4f, -3.0f}, {-24.0f, 4.4f, 5.5f}, {-31.0f, 5.8f, 13.0f}, {-34.0f, 6.0f, -19.0f}};
    for (int i = 0; i < 5; ++i) {
        const float size = 1.25f + 0.18f * (i % 3);
        plant(treetop, trees[i], i * 1.9f, size);
        plant(treetop, trees[i] + vec3(0.9f, 1.9f, 1.4f - 0.7f * i), i * 2.7f + 1.0f, size * 0.72f);
        add("Trunk", room::lathe({{0.34f, -0.5f}, {0.22f, 0.4f}, {0.18f, trees[i].y}}, 16), flat(0x5c4b3a, 0.9f), {trees[i].x, 0, trees[i].z});
    }
    add("Terrace", room::bevelBox({2.4f, 0.2f, 12.0f}, 0.02f, 2.0f), flat(0xa59c8c, 0.85f), {-X - t - 1.25f, -0.2f, 0});
}

void ReadingRoomScene::buildWindow(float z) {
    const float x = -kHalfX - kWall * 0.62f, w = kWindowWidth, h = kWindowTop - kSill, mid = (kSill + kWindowTop) * 0.5f;
    auto bar = [&](vec3 p, vec3 s, float bevel = 0.004f) { add("Window frame", room::bevelBox(s, bevel), m_trim, p); };
    for (float s : {-1.0f, 1.0f}) bar({x, mid, z + s * (w * 0.5f - 0.03f)}, {0.07f, h, 0.06f});
    bar({x, kSill + 0.035f, z}, {0.07f, 0.07f, w});
    bar({x, kWindowTop - 0.03f, z}, {0.07f, 0.06f, w});
    bar({x, mid, z}, {0.055f, h, 0.07f}); // the two casements meet
    for (float s : {-1.0f, 1.0f})
        for (int i = 1; i < 4; ++i) bar({x, kSill + h * i / 4.0f, z + s * w * 0.25f}, {0.032f, 0.024f, w * 0.5f - 0.06f}, 0.006f);
    bar({x, kSill + h * 0.75f, z}, {0.075f, 0.06f, w});
    // Reveal lining, marble sill and casing.
    const float front = -kHalfX, back = x + 0.035f, depth = front - back;
    for (float s : {-1.0f, 1.0f}) bar({(front + back) * 0.5f, mid, z + s * (w * 0.5f - 0.005f)}, {depth, h, 0.012f}, 0.001f);
    bar({(front + back) * 0.5f, kWindowTop - 0.005f, z}, {depth, 0.012f, w}, 0.001f);
    add("Sill", room::bevelBox({depth + 0.07f, 0.035f, w + 0.14f}, 0.008f, 2.0f), m_marble, {(front + back) * 0.5f + 0.035f, kSill + 0.0175f, z});
    for (float s : {-1.0f, 1.0f}) bar({front + 0.012f, mid + 0.04f, z + s * (w * 0.5f + 0.045f)}, {0.026f, h + 0.02f, 0.1f}, 0.008f);
    bar({front + 0.014f, kWindowTop + 0.05f, z}, {0.032f, 0.11f, w + 0.24f}, 0.01f);
    // Brass handles.
    add("Handle", room::bevelBox({0.02f, 0.13f, 0.018f}, 0.007f), m_brass, {x + 0.05f, 1.35f, z});
    add("Handle", room::bevelBox({0.016f, 0.016f, 0.1f}, 0.007f), m_brass, {x + 0.065f, 1.35f, z + 0.04f});
}

void ReadingRoomScene::buildFireplace() {
    const float back = -kHalfZ, w = 1.75f, depth = 0.34f, top = 1.22f;
    auto slab = [&](vec3 p, vec3 s, float bevel, const Material& m) { add("Fireplace", room::bevelBox(s, bevel, 2.0f), m, p); };
    // Chimney breast.
    Material wall = m_plaster;
    wall.color = color::hex(0x8fa08d, 1.0f);
    slab({0, (top + kHeight) * 0.5f, back + 0.12f}, {w + 0.1f, kHeight - top, 0.24f}, 0.004f, wall);
    add("Moulding", room::moulding({{0.13f, 0.0f}, {0.13f, -0.018f}, {0.1f, -0.034f}, {0.07f, -0.07f}, {0.04f, -0.11f}, {0.025f, -0.14f}, {0.02f, -0.17f}, {0.0f, -0.18f}},
                                   {-w * 0.5f - 0.05f, kHeight, back + 0.24f}, {w * 0.5f + 0.05f, kHeight, back + 0.24f}, {0, 0, 1}), m_trim);
    // Marble surround.
    for (float s : {-1.0f, 1.0f}) {
        slab({s * (w * 0.5f - 0.16f), 0.56f, back + depth * 0.5f}, {0.32f, 1.12f, depth}, 0.006f, m_marble);
        slab({s * (w * 0.5f - 0.16f), 0.09f, back + depth * 0.5f + 0.015f}, {0.35f, 0.18f, depth + 0.03f}, 0.01f, m_marble);
        slab({s * (w * 0.5f - 0.16f), 0.6f, back + depth + 0.006f}, {0.2f, 0.7f, 0.02f}, 0.008f, m_marble);
        slab({s * (w * 0.5f - 0.16f), 1.05f, back + depth + 0.012f}, {0.26f, 0.09f, 0.03f}, 0.012f, m_marble);
    }
    slab({0, 1.0f, back + depth * 0.5f}, {w - 0.6f, 0.24f, depth}, 0.006f, m_marble);
    slab({0, 1.145f, back + depth * 0.5f + 0.02f}, {w + 0.06f, 0.05f, depth + 0.05f}, 0.016f, m_marble);
    slab({0, 1.195f, back + depth * 0.5f + 0.04f}, {w + 0.2f, 0.05f, depth + 0.12f}, 0.014f, m_marble);
    slab({0, 0.015f, back + depth + 0.2f}, {w + 0.2f, 0.03f, 0.5f}, 0.008f, m_marble); // hearth
    // Fire box: iron plates, a grate, logs and embers.
    const Material soot = flat(0x0d0c0b, 0.9f);
    slab({0, 0.45f, back + 0.02f}, {w - 0.62f, 0.9f, 0.03f}, 0.002f, soot);
    for (float s : {-1.0f, 1.0f}) slab({s * (w * 0.5f - 0.33f), 0.45f, back + depth * 0.5f}, {0.02f, 0.9f, depth - 0.04f}, 0.002f, soot);
    slab({0, 0.04f, back + depth * 0.5f}, {w - 0.62f, 0.02f, depth}, 0.002f, soot);
    for (int i = 0; i < 9; ++i) slab({-0.32f + i * 0.08f, 0.13f, back + 0.19f}, {0.016f, 0.016f, 0.26f}, 0.005f, m_iron);
    for (float s : {-1.0f, 1.0f}) {
        slab({s * 0.35f, 0.13f, back + 0.19f}, {0.022f, 0.2f, 0.022f}, 0.005f, m_iron);
        slab({s * 0.35f, 0.2f, back + 0.32f}, {0.022f, 0.36f, 0.022f}, 0.005f, m_iron);
        add("Finial", primitives::sphere(0.024f, 24, 16), m_brass, {s * 0.35f, 0.4f, back + 0.32f});
    }
    Material bark = m_walnut;
    bark.color = color::hex(0x8a7a6c, 1.0f);
    bark.roughness = 1.6f;
    const std::vector<vec2> log = {{0.0f, -0.27f}, {0.048f, -0.27f}, {0.054f, -0.262f}, {0.05f, -0.1f}, {0.056f, 0.05f}, {0.051f, 0.262f}, {0.046f, 0.27f}, {0.0f, 0.27f}};
    const vec3 logs[] = {{0.0f, 0.225f, 0.13f}, {0.02f, 0.225f, 0.25f}, {-0.01f, 0.32f, 0.19f}};
    for (int i = 0; i < 3; ++i) {
        Entity e = add("Log", room::lathe(log, 20), bark, vec3(0, 0, back) + logs[i]);
        world().get<Transform>(e).rotation = glm::angleAxis(1.5708f + 0.12f * (i - 1), vec3(0, 0, 1)) * glm::angleAxis(0.15f * (i - 1), vec3(1, 0, 0));
    }
    // Coals, from ash grey to glowing.
    std::mt19937 rng(4);
    auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    const MeshRef coal = app().renderer().createMesh(room::cushion(vec3(0.05f, 0.036f, 0.044f), 0.014f, 0.004f, 1.0f));
    for (int i = 0; i < 90; ++i) {
        Material m = flat(0x100d0c, 0.95f);
        const float heat = real(0.0f, 1.0f);
        m.emissive = color::hex(heat > 0.6f ? 0xff6a1a : 0xe03a08);
        const float yaw = real(0, 6.28f);
        Entity e = world().create(Transform{{real(-0.3f, 0.3f), real(0.14f, 0.185f), back + 0.19f + real(-0.1f, 0.1f)},
                                            glm::normalize(quat(std::cos(yaw), real(-0.4f, 0.4f), std::sin(yaw), real(-0.4f, 0.4f))), vec3(real(0.6f, 1.2f))}, "Coal");
        world().add<MeshRenderer>(e, coal, m);
        m_coals.push_back({e, 3.5f * heat * heat * heat});
    }
    // Flames: thin tongues that stretch as they rise.
    m_flames = world().create(Transform{{0, 0.2f, back + 0.2f}}, "Flames");
    ParticleEmitter flames = ParticleEmitter::preset("fire");
    flames.shape = EmitterShape::Box;
    flames.boxSize = {0.46f, 0.03f, 0.14f};
    flames.direction = {0, 1, 0};
    flames.angle = 9.0f;
    flames.rate = 150.0f;
    flames.lifetime = {0.25f, 0.6f};
    flames.speed = {0.35f, 0.75f};
    flames.gravity = -0.12f;
    flames.size = {0.05f, 0.11f};
    flames.renderMode = ParticleRenderMode::Stretched;
    flames.stretch = 0.16f;
    flames.intensity = 2.2f;
    flames.softness = 0.04f;
    flames.prewarm = true;
    flames.autoPlay = false;
    world().add<ParticleEmitter>(m_flames, flames);
    m_fire = world().create(Transform{{0, 0.42f, back + 0.3f}}, "Fire light");
    PointLightComponent fire;
    fire.color = color::hex(0xff9a55);
    fire.radius = 7.0f;
    fire.sourceRadius = 0.09f;
    world().add<PointLightComponent>(m_fire, fire);
    solid({0, 0.6f, back + 0.3f}, {w + 0.2f, 1.2f, 0.6f});

    // A large mirror over the mantel, in a gilt frame.
    if (hasOwn("ornate_mirror") && prop("ornate_mirror", {0, 1.235f, back + 0.256f}, 0.0f, 0.95f)) return;
    const vec3 c{0, 2.16f, back + 0.262f};
    const vec2 half{0.56f, 0.68f};
    add("Mirror", room::bevelBox({half.x * 2, half.y * 2, 0.012f}, 0.003f), flat(0xf2f4f3, 0.015f, 1.0f), c);
    Material gilt = flat(0xd9a441, 0.3f, 1.0f);
    const std::vector<vec2> section = {{0.0f, 0.09f}, {0.018f, 0.088f}, {0.034f, 0.078f}, {0.04f, 0.066f}, {0.034f, 0.054f}, {0.026f, 0.046f}, {0.03f, 0.036f}, {0.028f, 0.026f}, {0.018f, 0.014f}, {0.012f, 0.0f}};
    for (int side = 0; side < 4; ++side) {
        // One mitred length per side, turned about the view axis.
        const bool upright = side & 1;
        const float run = upright ? half.y : half.x, off = upright ? half.x : half.y;
        MeshData m = room::moulding(section, {-run, 0, 0}, {run, 0, 0}, {0, 0, 1});
        for (Vertex& v : m.vertices) v.position.x += glm::sign(v.position.x) * v.position.y; // mitre
        Entity e = add("Mirror frame", m, gilt, c);
        Transform& t = world().get<Transform>(e);
        t.rotation = glm::angleAxis(side * 1.5707963f, vec3(0, 0, 1));
        t.position = c + t.rotation * vec3(0, off - 0.006f, 0);
    }
}

void ReadingRoomScene::buildBookcase(float x, float width, int seed) {
    const float back = -kHalfZ, depth = 0.34f, top = 2.75f, board = 0.03f;
    auto part = [&](vec3 p, vec3 s, bool alongX) { add("Bookcase", room::bevelBox(s, 0.003f, 1.2f, alongX ? 0 : 1), m_walnut, p); };
    const float z = back + depth * 0.5f;
    for (float s : {-1.0f, 1.0f}) part({x + s * (width * 0.5f - board * 0.5f), top * 0.5f, z}, {board, top, depth}, false);
    part({x, top * 0.5f, back + 0.01f}, {width - 0.02f, top, 0.015f}, false);
    part({x, top + 0.02f, z + 0.02f}, {width + 0.06f, 0.05f, depth + 0.06f}, true);
    part({x, 0.06f, z}, {width - 0.04f, 0.12f, depth - 0.03f}, true);
    solid({x, top * 0.5f, z}, {width, top, depth});

    // Books, one mesh per cloth or leather.
    struct Cover { u32 hex; float rough; };
    const Cover covers[] = {{0x5b1f1c, 0.42f}, {0x23364a, 0.5f}, {0x2f4535, 0.48f}, {0x7a5a32, 0.45f}, {0x3a2a20, 0.4f}, {0xb59f7a, 0.7f}, {0x1f1f22, 0.45f}, {0x6d3a22, 0.4f}};
    std::vector<MeshData> bound(std::size(covers));
    MeshData pages, gold;
    std::mt19937 rng(static_cast<u32>(seed));
    auto real = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    const int shelves = 7;
    const float step = (top - 0.12f) / shelves, inside = width - 2 * board;
    for (int s = 0; s < shelves; ++s) {
        const float y = 0.12f + s * step;
        part({x, y + board * 0.5f, z - 0.005f}, {inside, board, depth - 0.03f}, true);
        const float base = y + board, left = x - inside * 0.5f + 0.006f, right = x + inside * 0.5f - 0.006f;
        float at = left;
        const float stop = (s + seed) % 3 == 0 ? right - real(0.25f, 0.5f) : right; // some shelves have room left
        while (at < stop - 0.05f) {
            // A run of matching volumes, then something else.
            const int cover = static_cast<int>(real(0.0f, static_cast<float>(std::size(covers)) - 0.01f));
            const int volumes = real(0, 1) < 0.35f ? static_cast<int>(real(4, 9)) : 1;
            const float h = real(0.2f, std::min(0.3f, step - board - 0.02f)), d = real(0.15f, 0.215f), thick = real(0.018f, 0.045f);
            for (int v = 0; v < volumes && at + thick < stop; ++v) {
                const float front = back + depth - 0.045f - real(0.0f, 0.012f);
                Transform t{{at + thick * 0.5f, base + h * 0.5f, front - d * 0.5f}};
                if (volumes == 1 && real(0, 1) < 0.12f) t.rotation = glm::angleAxis(real(-0.07f, 0.0f), vec3(0, 0, 1));
                bound[cover].append(room::bevelBox({thick - 0.0015f, h, d}, std::min(0.007f, thick * 0.35f), 0.4f), t.matrix());
                Transform inner = t;
                inner.position.y += 0.0012f;
                inner.position.z -= 0.003f;
                pages.append(primitives::box(vec3(thick - 0.007f, h, d - 0.012f) * 0.5f), inner.matrix());
                for (float band : {0.16f, 0.2f, 0.72f, 0.86f}) {
                    Transform b = t;
                    b.position += t.rotation * vec3(0, (band - 0.5f) * h, d * 0.5f - 0.0028f);
                    gold.append(primitives::box(vec3(thick * 0.82f, band == 0.72f ? 0.016f : 0.0022f, 0.0065f) * 0.5f), b.matrix());
                }
                at += thick;
            }
            at += real(0.0f, 0.004f);
        }
    }
    for (size_t i = 0; i < bound.size(); ++i) {
        if (bound[i].indices.empty()) continue;
        Material m = m_iron; // the leather grain, recoloured
        m.color = color::hex(covers[i].hex, 1.0f);
        m.metallic = 0.0f;
        m.roughness = covers[i].rough * 1.9f;
        add("Books", bound[i], m);
    }
    add("Pages", pages, flat(0xd9ccb0, 0.9f));
    add("Gilding", gold, flat(0xcf9d45, 0.32f, 1.0f));
}

void ReadingRoomScene::buildConsole(vec3 console) {
    auto wood = [&](vec3 p, vec3 s) { add("Console", room::bevelBox(s, 0.004f, 1.2f, 2), m_walnut, console + p); };
    wood({0, 0.8f, 0}, {0.46f, 0.036f, 2.0f});
    wood({0.01f, 0.72f, 0}, {0.4f, 0.12f, 1.88f});
    for (float s : {-1.0f, 1.0f})
        for (float e : {-1.0f, 1.0f}) {
            add("Console leg", room::lathe({{0.0f, 0.0f}, {0.014f, 0.0f}, {0.016f, 0.02f}, {0.027f, 0.6f}, {0.03f, 0.68f}, {0.0f, 0.68f}}, 24), m_walnut, console + vec3(0.01f + 0.16f * e, 0, 0.88f * s));
            add("Ferrule", room::lathe({{0.0f, 0.0f}, {0.0165f, 0.0f}, {0.0185f, 0.08f}, {0.0f, 0.08f}}, 24), m_brass, console + vec3(0.01f + 0.16f * e, 0, 0.88f * s));
        }
    for (int i = 0; i < 3; ++i) add("Pull", primitives::sphere(0.013f, 24, 16), m_brass, console + vec3(-0.2f, 0.72f, -0.62f + 0.62f * i));
    solid(console + vec3(0, 0.45f, 0), {0.5f, 0.9f, 2.0f});
}

void ReadingRoomScene::furnish() {
    // Rug with a border.
    {
        const vec3 at{0.35f, 0.0f, 0.35f};
        auto field = [&](vec2 size, float y, u32 hex) {
            Material m = m_rug;
            m.color = color::hex(hex, 1.0f);
            add("Rug", room::bevelBox({size.x, 0.012f, size.y}, 0.005f, 0.25f), m, at + vec3(0, y, 0));
        };
        field({3.7f, 2.7f}, 0.0060f, 0x8c8577);
        field({3.5f, 2.5f}, 0.0066f, 0x3a4350);
        field({3.34f, 2.34f}, 0.0072f, 0xd8cdb8);
    }
    // Curtains and their poles.
    const float pole = kWindowTop + 0.16f;
    for (float wz : kWindowZ) {
        for (float s : {-1.0f, 1.0f}) {
            Entity e = add("Curtain", curtain(0.46f, pole - 0.025f, 6, static_cast<int>(wz * 3 + s * 7)), m_linen, {-kHalfX + 0.13f, 0.015f, wz + s * (kWindowWidth * 0.5f + 0.16f)});
            world().get<Transform>(e).rotation = glm::angleAxis(1.5707963f, vec3(0, 1, 0));
        }
        Entity rod = add("Curtain pole", room::lathe({{0.0f, -0.96f}, {0.026f, -0.955f}, {0.03f, -0.94f}, {0.022f, -0.925f}, {0.012f, -0.92f}, {0.012f, 0.92f}, {0.022f, 0.925f}, {0.03f, 0.94f}, {0.026f, 0.955f}, {0.0f, 0.96f}}, 24),
                         m_brass, {-kHalfX + 0.13f, pole, wz});
        world().get<Transform>(rod).rotation = glm::angleAxis(1.5707963f, vec3(1, 0, 0));
    }
    // A marble bust on its plinth, in the light of the first window.
    const vec3 plinth{-3.15f, 0, -2.75f};
    add("Plinth", room::bevelBox({0.46f, 0.1f, 0.46f}, 0.012f, 2.0f), m_marble, plinth + vec3(0, 0.05f, 0));
    add("Plinth", room::bevelBox({0.36f, 0.92f, 0.36f}, 0.008f, 2.0f), m_marble, plinth + vec3(0, 0.56f, 0));
    add("Plinth", room::bevelBox({0.44f, 0.07f, 0.44f}, 0.016f, 2.0f), m_marble, plinth + vec3(0, 1.055f, 0));
    solid(plinth + vec3(0, 0.5f, 0), {0.46f, 1.6f, 0.46f});
    if (!prop("marble_bust_01", plinth + vec3(0, 1.09f, 0), 25.0f, 1.15f))
        add("Orb", primitives::sphere(0.2f, 96, 48), m_marble, plinth + vec3(0, 1.29f, 0));

    const Tweak noFringe = [](const std::string& part, Material& m) {
        (void)part;
        return m.color.a > 0.999f || m.metallicRoughness == nullptr;
    };
    prop("sofa_03", {0.35f, 0, 2.35f}, 180.0f, 1.0f, noFringe);
    solid({0.35f, 0.45f, 2.35f}, {2.7f, 0.9f, 0.95f});
    prop("throw_pillows_01", {0.35f, 0.66f, 2.36f}, 180.0f);
    prop("modern_coffee_table_01", {0.35f, 0.013f, 0.55f}, 90.0f, 1.12f);
    solid({0.35f, 0.25f, 0.55f}, {1.35f, 0.5f, 0.68f});
    prop("chess_set", {0.12f, 0.449f, 0.55f}, 8.0f, 0.95f);
    // Whisky in cut crystal next to the chess, if it is there.
    const Tweak whisky = [](const std::string&, Material& m) {
        if (m.glass && m.ior < 1.45f) {
            m.albedo = {}; // one colour all through, which shadow rays can read too
            m.color = color::hex(0xe8ab5c, 0.75f);
            m.tintDistance = 0.045f;
        }
        return true;
    };
    const bool decanter = hasOwn("decanter_set") && prop("decanter_set", {0.74f, 0.449f, 0.55f}, 200.0f, 0.9f, whisky);
    prop("brass_goblets", decanter ? vec3(-0.42f, 1.22f, -3.2f) : vec3(0.76f, 0.449f, 0.5f), 35.0f, 0.62f);
    prop("mid_century_lounge_chair", {-1.95f, 0, 0.25f}, 80.0f);
    solid({-1.95f, 0.45f, 0.25f}, {0.95f, 0.9f, 0.95f});
    prop("Ottoman_01", {2.45f, 0, 0.2f}, -78.0f);
    solid({2.45f, 0.3f, 0.2f}, {0.7f, 0.6f, 0.9f});
    prop("side_table_01", {-2.15f, 0, 1.35f}, 90.0f);
    solid({-2.15f, 0.3f, 1.35f}, {0.5f, 0.6f, 0.6f});
    prop("Camera_01", {-2.18f, 0.551f, 1.45f}, 60.0f);
    prop("ceramic_vase_01", {-2.2f, 0.551f, 1.2f}, 0.0f, 0.75f);
    prop("vintage_grandfather_clock_01", {kHalfX - 0.24f, 0, 2.35f}, -90.0f, 1.0f, noFringe);
    solid({kHalfX - 0.22f, 1.1f, 2.35f}, {0.45f, 2.2f, 0.65f});
    prop("potted_plant_01", {-3.75f, 0, 2.95f}, 140.0f, 1.2f);
    prop("potted_plant_04", {-kHalfX - 0.06f, kSill + 0.035f, 0.35f}, 60.0f, 1.0f);
    prop("brass_vase_01", {1.25f, 0.03f, -3.08f}, 0.0f);
    // On the mantel.
    prop("ceramic_vase_03", {-0.7f, 1.22f, -3.22f}, 0.0f, 0.95f);
    prop("horse_statue_01", {0.72f, 1.22f, -3.22f}, 20.0f, 1.35f);
    prop("brass_vase_03", {0.5f, 1.22f, -3.24f}, 0.0f, 1.0f);

    // A telescope looking out of the middle window.
    if (hasOwn("telescope") && prop("telescope", {-3.5f, 0, -0.35f}, -78.0f)) solid({-3.5f, 0.7f, -0.35f}, {0.8f, 1.4f, 0.8f});

    // A desk against the east wall, or a console, with a lamp, books and a tea set.
    const bool desk = hasOwn("writing_desk") && prop("writing_desk", {kHalfX - 0.4f, 0, -0.75f}, -90.0f);
    const vec3 console{kHalfX - (desk ? 0.4f : 0.26f), 0, -0.75f};
    const float deck = desk ? 0.772f : 0.818f;
    if (desk) solid(console + vec3(0, 0.39f, 0), {0.78f, 0.78f, 1.52f});
    else buildConsole(console);
    prop("book_encyclopedia_set_01", console + vec3(0.06f, deck, desk ? 0.2f : 0.42f), -90.0f);
    if (!hasOwn("armillary_sphere") || !prop("armillary_sphere", console + vec3(0.02f, deck, -0.13f), -70.0f, 0.9f))
        prop("tea_set_01", console + vec3(0, deck, -0.12f), -90.0f, 0.85f);
    // Its clamp grips the end of the desk top; the console has nothing it fits.
    if (desk) prop("desk_lamp_arm_01", console + vec3(0.12f, deck - 0.002f, -0.735f), 180.0f);
    else prop("desk_lamp_arm_01", console + vec3(0.02f, deck + 0.09f, -0.75f), -60.0f, 0.8f);
    for (int i = 0; i < 3; ++i) {
        const float pz = -1.75f + i * 1.0f;
        prop("fancy_picture_frame_01", {kHalfX - 0.005f, i == 1 ? 2.02f : 1.95f, pz}, -90.0f, i == 1 ? 1.7f : 1.25f);
    }
    // Pendant over the rug.
    const float hang = 1.25f;
    prop("Chandelier_02", {0.3f, kHeight - 0.04f - 0.91f * hang, 0.2f}, 0.0f, hang);
    auto lamp = [&](vec3 at, float power, float radius, float source) {
        PointLightComponent l;
        l.color = color::hex(0xffd8a6);
        l.radius = radius;
        l.sourceRadius = source;
        Entity e = world().create(Transform{at}, "Lamp");
        world().add<PointLightComponent>(e, l);
        m_lamps.push_back(e);
        m_lampPower.push_back(power);
    };
    lamp({0.3f, kHeight - 0.04f - 0.62f * hang, 0.2f}, 2.4f, 9.0f, 0.12f);
    lamp(console + (desk ? vec3(0.12f, deck + 0.62f, -0.48f) : vec3(-0.12f, deck + 0.42f, -0.62f)), 0.5f, 4.0f, 0.03f);
}

// --- Scene -----------------------------------------------------------------------------------

void ReadingRoomScene::onEnter() {
    auto& r = app().renderer();
    m_baseSettings = r.settings();
    app().setDebugOverlayVisible(false);
    RenderSettings& s = r.settings();
    s.rayTracing = true;
    s.antiAliasing = AntiAliasing::DLSS;
    s.dlssMode = DlssMode::Performance;
    s.rtSamples = 1;
    s.rtBounces = 3;
    s.depthOfField = true;

    // The downloaded models: SD_SHOWCASE_ASSETS, or build/showcase_assets next to the build's bin folder.
    const char* env = SDL_getenv("SD_SHOWCASE_ASSETS");
    for (const std::string& dir : {std::string(env ? env : ""), assets::root() + "showcase_assets", assets::baseDir() + "../../../showcase_assets"}) {
        if (dir.empty() || (!SDL_GetPathInfo((dir + "/textures").c_str(), nullptr) && !SDL_GetPathInfo((dir + "/blender").c_str(), nullptr))) continue;
        // Asset paths are relative to the assets folder, so climb out of it when it is elsewhere.
        std::error_code error;
        const auto relative = std::filesystem::relative(dir, assets::root(), error);
        if (error || relative.empty()) continue; // another drive
        m_assets = relative.generic_string() + "/";
        break;
    }
    if (m_assets.empty()) SD_WARN("Reading room: no models found. Run tools/fetch_showcase_assets.py to download them.");

    m_oak = surface(nullptr, "", room::herringboneOak, 4096);
    m_walnut = surface(nullptr, "", room::walnut, 2048);
    m_marble = surface(nullptr, "", room::marble, 2048);
    m_plaster = surface(nullptr, "", room::plaster, 2048);
    m_rug = surface(nullptr, "", room::wool, 1024);
    m_linen = m_rug;
    m_linen.color = color::hex(0xe9e2d2, 1.0f);
    m_linen.normalScale = 0.3f;
    m_trim = flat(0xeeebe3, 0.38f);
    m_brass = flat(0xe0b25c, 0.24f, 1.0f);
    m_iron = surface(nullptr, "", room::leather, 1024);
    m_iron.color = color::hex(0x2a2a2b, 1.0f);

    environment.ambient = color::hex(0x2a2a2c);
    environment.sun = true;
    environment.sky = true;
    environment.groundColor = color::hex(0x5d6b3c);
    environment.fog = false;
    environment.post.autoExposure = true;
    environment.post.vignette = 0.22f;
    environment.post.filmGrain = 0.012f;
    environment.post.chromaticAberration = 0.12f;
    environment.post.bloomIntensity = 0.018f;
    environment.post.contrast = 1.12f;
    environment.post.saturation = 1.06f;
    environment.post.focalLength = 50.0f;
    environment.probeFollowsCamera = false;
    environment.probePosition = {0.3f, 1.6f, 0.2f};
    environment.probeBoxMin = {-kHalfX, 0, -kHalfZ};
    environment.probeBoxMax = {kHalfX, kHeight, kHalfZ};

    buildShell();
    for (float z : kWindowZ) buildWindow(z);
    buildFireplace();
    buildBookcase(-2.0f, 1.5f, 3);
    buildBookcase(1.9f, 1.5f, 8);
    buildBookcase(3.37f, 1.5f, 12);
    furnish();

    m_shots = {
        // from, to, looking from, looking to, fov, focus, f-stop, evening
        {{3.6f, 1.45f, 2.9f}, {3.0f, 1.5f, 2.95f}, {-1.6f, 1.15f, -1.2f}, {-1.9f, 1.2f, -1.3f}, 52, 5.0f, 8.0f, false},
        {{1.35f, 0.16f, 1.5f}, {0.7f, 0.2f, 1.55f}, {-2.6f, 0.45f, -0.6f}, {-2.8f, 0.5f, -0.6f}, 40, 3.0f, 4.0f, false},
        {{0.62f, 0.68f, 1.05f}, {0.4f, 0.66f, 1.12f}, {0.08f, 0.49f, 0.5f}, {0.06f, 0.49f, 0.5f}, 32, 0.0f, 4.0f, false},
        {{-2.15f, 1.5f, -1.85f}, {-2.45f, 1.45f, -1.65f}, {-3.15f, 1.38f, -2.75f}, {-3.15f, 1.38f, -2.75f}, 34, 0.0f, 3.5f, false},
        {{0.2f, 1.58f, -0.5f}, {-0.2f, 1.6f, -0.8f}, {0.05f, 1.92f, -3.4f}, {0.0f, 1.92f, -3.4f}, 50, 3.2f, 11.0f, false},
        {{-0.55f, 0.95f, 1.35f}, {-0.75f, 0.9f, 1.15f}, {-2.1f, 0.6f, 0.6f}, {-2.1f, 0.6f, 0.6f}, 40, 0.0f, 4.0f, false},
        {{2.4f, 1.35f, -1.9f}, {2.6f, 1.3f, -1.5f}, {4.3f, 0.92f, -0.65f}, {4.3f, 0.92f, -0.6f}, 46, 1.9f, 8.0f, false},
        {{1.25f, 0.72f, 1.2f}, {1.1f, 0.68f, 1.25f}, {0.68f, 0.565f, 0.5f}, {0.66f, 0.565f, 0.5f}, 32, 0.0f, 4.0f, false},
        {{-2.0f, 1.35f, -1.75f}, {-2.3f, 1.4f, -1.7f}, {-3.55f, 1.1f, -0.2f}, {-3.6f, 1.15f, -0.2f}, 44, 0.0f, 4.0f, false},
        {{-3.6f, 1.5f, 2.4f}, {-3.2f, 1.45f, 2.5f}, {1.4f, 1.2f, -1.15f}, {1.6f, 1.2f, -1.1f}, 52, 4.8f, 8.0f, true},
        {{0.95f, 0.75f, -1.0f}, {0.6f, 0.75f, -1.2f}, {0.0f, 0.5f, -3.3f}, {0.0f, 0.5f, -3.3f}, 38, 0.0f, 4.0f, true},
        {{0.1f, 0.62f, 1.2f}, {0.35f, 0.64f, 1.2f}, {0.4f, 0.52f, 0.5f}, {0.5f, 0.52f, 0.5f}, 36, 0.0f, 4.0f, true},
    };
    m_player.setPosition({2.6f, 0.0f, 1.2f});
    m_player.lookAt({-2.0f, 1.2f, -1.0f});
    m_player.captureMouse = false;
    // SD_ROOM_SHOT=0.. holds the middle of one shot, for captures.
    if (const char* shot = SDL_getenv("SD_ROOM_SHOT")) {
        m_shot = static_cast<size_t>(std::atoi(shot)) % m_shots.size();
        m_frozen = true;
        m_showHelp = false;
    }
    applyShot(m_shot);
    // SD_ROOM_LOOK="x z tx ty tz" stands there, zoomed in on a point, for captures.
    if (const char* look = SDL_getenv("SD_ROOM_LOOK")) {
        vec3 at{0.0f}, target{0.0f};
        if (std::sscanf(look, "%f %f %f %f %f", &at.x, &at.z, &target.x, &target.y, &target.z) == 5) {
            m_player.setPosition(at);
            m_player.lookAt(target);
            m_tour = false;
            m_holdZoom = true;
            m_showHelp = false;
        }
    }
}

void ReadingRoomScene::onExit() {
    app().renderer().settings() = m_baseSettings;
    app().window().setRelativeMouse(false);
}

void ReadingRoomScene::applyShot(size_t index) {
    m_shot = index % m_shots.size();
    m_shotTime = m_frozen ? kShotSeconds * 0.5f : 0.0f;
    setEvening(m_shots[m_shot].evening);
    app().renderer().resetHistory();
}

void ReadingRoomScene::setEvening(bool evening) {
    m_evening = evening;
    environment.sunDirection = evening ? glm::normalize(vec3(0.86f, -0.1f, 0.5f)) : glm::normalize(vec3(0.78f, -0.56f, 0.3f));
    environment.sunColor = color::hex(evening ? 0xff9a5a : 0xfff0da);
    environment.sunIntensity = evening ? 0.0f : 9.0f;
    environment.sunAngle = 0.6f;
    environment.skyIntensity = evening ? 0.02f : 1.3f;
    environment.skyHaze = evening ? 1.5f : 1.0f;
    environment.post.exposureTarget = evening ? 0.14f : 0.25f;
    environment.post.highlightTint = evening ? vec3(0.02f, 0.005f, -0.01f) : vec3(0.0f);
    for (size_t i = 0; i < m_lamps.size(); ++i) world().get<PointLightComponent>(m_lamps[i]).intensity = evening ? m_lampPower[i] : 0.0f;
    world().get<PointLightComponent>(m_fire).intensity = evening ? 1.1f : 0.0f;
    if (auto* flames = world().tryGet<ParticleEmitter>(m_flames)) evening ? flames->play() : flames->stop();
    for (const auto& [coal, glow] : m_coals) world().get<MeshRenderer>(coal).material.emissiveIntensity = evening ? glow : 0.0f;
}

void ReadingRoomScene::fixedUpdate(float dt) {
    if (!m_tour) m_player.fixedUpdate(world(), app().input(), dt);
}

void ReadingRoomScene::update(float dt) {
    Input& in = app().input();
    RenderSettings& s = app().renderer().settings();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) {
        app().setScene(makeShowcase());
        return;
    }
    if (in.pressed(SDL_SCANCODE_R)) s.rayTracing = !s.rayTracing;
    if (in.pressed(SDL_SCANCODE_F)) s.depthOfField = !s.depthOfField;
    if (in.pressed(SDL_SCANCODE_H)) m_showHelp = !m_showHelp;
    if (in.pressed(SDL_SCANCODE_L)) setEvening(!m_evening);
    if (in.pressed(SDL_SCANCODE_U)) s.dlssMode = static_cast<DlssMode>((static_cast<int>(s.dlssMode) + 1) % 5);
    if (in.pressed(SDL_SCANCODE_TAB)) {
        m_tour = !m_tour;
        m_player.captureMouse = !m_tour;
        if (m_tour) app().window().setRelativeMouse(false);
        app().renderer().resetHistory();
    }
    if (m_tour && in.pressed(SDL_SCANCODE_RIGHT)) applyShot(m_shot + 1);
    if (m_tour && in.pressed(SDL_SCANCODE_LEFT)) applyShot(m_shot + m_shots.size() - 1);

    m_time += dt;
    if (m_tour) {
        if (!m_frozen) m_shotTime += dt;
        if (m_shotTime >= kShotSeconds) applyShot(m_shot + 1);
    } else {
        // Right mouse button (or left trigger): lean in for a closer look.
        const float wanted = m_holdZoom || in.held(MouseButton::Right) ? 1.0f : std::clamp(in.leftTrigger(), 0.0f, 1.0f);
        m_zoom = glm::mix(wanted, m_zoom, std::exp(-9.0f * dt));
        const float sensitivity = m_player.lookSensitivity;
        m_player.lookSensitivity = sensitivity * glm::mix(1.0f, 0.5f, m_zoom);
        m_player.update(in, app().window(), dt);
        m_player.lookSensitivity = sensitivity;
    }
    if (m_evening) {
        const float flicker = 0.86f + 0.1f * std::sin(m_time * 11.0f) * std::sin(m_time * 6.1f + 1.0f) + 0.05f * std::sin(m_time * 27.0f);
        world().get<PointLightComponent>(m_fire).intensity = 1.1f * flicker;
    }
}

void ReadingRoomScene::render(Renderer& renderer, float alpha) {
    camera.nearPlane = 0.05f;
    PostProcess& post = environment.post;
    post.autoFocus = !m_tour;
    if (m_tour) {
        const Shot& shot = m_shots[m_shot];
        const float t = glm::mix(m_shotTime / kShotSeconds, ease(m_shotTime / kShotSeconds), 0.35f);
        const vec3 target = glm::mix(shot.lookFrom, shot.lookTo, t);
        camera.position = glm::mix(shot.from, shot.to, t);
        camera.fovY = glm::radians(shot.fov);
        camera.lookAt(target);
        post.focusDistance = shot.focus > 0.0f ? shot.focus : glm::length(target - camera.position);
        post.aperture = shot.aperture;
    } else {
        camera.fovY = glm::radians(glm::mix(60.0f, 30.0f, m_zoom));
        m_player.applyToCamera(camera, alpha);
        post.focusDistance = 3.0f; // until the auto focus has seen something
        post.aperture = glm::mix(11.0f, 4.0f, m_zoom);
    }
    Scene::render(renderer, alpha);
}

void ReadingRoomScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    if (m_tour && !m_frozen) {
        const float edge = std::min(m_shotTime, kShotSeconds - m_shotTime);
        if (edge < kFade) ov.rect({0, 0}, size, {0, 0, 0, 1.0f - ease(std::max(edge, 0.0f) / kFade)});
    }
    if (!m_showHelp) return;
    static const char* kModes[] = {"native", "Quality", "Balanced", "Performance", "Ultra Performance"};
    const RenderSettings& s = r.settings();
    std::string line = std::string("R ray tracing ") + (s.rayTracing && r.rayTracingSupported() ? "on" : "off") + "   U DLSS " +
                       (r.dlssSupported() ? kModes[static_cast<int>(s.dlssMode)] : "not available") + "   L " + (m_evening ? "daylight" : "lamplight") +
                       (m_tour ? "   Left/Right shots   Tab walk around" : "   WASD walk   Right mouse zoom   Tab camera tour") + "   H hide   Esc quit";
    const float scale = std::max(1.5f, std::floor(size.y / 720.0f));
    ov.text({20, size.y - 14.0f * scale}, line, {1, 1, 1, 0.7f}, scale);
}

} // namespace sd::sandbox
