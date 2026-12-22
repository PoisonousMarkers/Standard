// Building Hollow Hill: the terrain, the Keeper's House, the walls, the Old Grove and the
// Lower Row. Props are primitives until the models thread's .glb files land in
// assets/models/ (placeModel() uses a model when its file exists).
#include "Orchard.h"
#include "TreeMesh.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace ho {

namespace {

constexpr float kTerrainHalf = 120.0f;
constexpr int kTerrainRes = 257;
constexpr float kTerrainHeight = 40.0f;

quat yawQuat(float degrees) { return glm::angleAxis(glm::radians(degrees), math::kUp); }

float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// The shape of the hill in world metres: rising to the north (-Z), a shelf for the Lower
// Row, a level yard by the house, the Old Grove's plateau at the top, and the valley falling
// away to the south.
float hillHeight(float x, float z) {
    float h = 6.0f + 0.12f * std::max(0.0f, 40.0f - z);           // the slope up the hill
    h -= 0.2f * std::max(0.0f, z - 40.0f);                         // down into the valley
    h += 0.0022f * x * x;                                          // a shallow bowl across it
    h += 1.6f * std::sin(x * 0.045f + 1.3f) * smooth01((-z - 10.0f) / 30.0f); // rolling flanks up top
    // Shelves: the Lower Row (z ~ 2), the house yard and the Old Grove plateau.
    const auto shelf = [&](float zc, float halfDepth, float strength) {
        const float w = 1.0f - smooth01((std::abs(z - zc) - halfDepth) / 6.0f);
        const float target = 6.0f + 0.12f * (40.0f - zc) + 0.0022f * x * x;
        h = glm::mix(h, target, w * strength);
    };
    shelf(2.0f, 3.5f, 0.75f);
    shelf(16.0f, 6.0f, 0.6f * (1.0f - smooth01((x - 24.0f) / 8.0f)));
    if (z < -36.0f) h = glm::mix(h, 6.0f + 0.12f * 76.0f + 0.0022f * x * x, smooth01((-36.0f - z) / 6.0f));
    h += 0.35f * terrain::fbm(vec2(x, z) * 0.06f, 4, 5);
    return std::clamp(h, 0.5f, kTerrainHeight - 1.0f);
}

} // namespace

Entity OrchardScene::part(Entity parent, const MeshRef& mesh, const vec3& pos, const vec3& scale, uint32_t color, const quat& rot,
                          float roughness) {
    Entity e = world().create(Transform{pos, rot, scale});
    Material m{color::hex(color, 1.0f)};
    m.roughness = roughness;
    m.macroVariation = 0.4f;
    world().add<MeshRenderer>(e, mesh, m);
    if (parent != kNullEntity) world().setParent(e, parent, false);
    return e;
}

// A static box the player can't walk through.
Entity OrchardScene::solidBox(const vec3& centre, const vec3& half, uint32_t color, float yawDeg, const char* name) {
    Entity e = world().create(Transform{centre, yawQuat(yawDeg), half * 2.0f}, name);
    Material m{color::hex(color, 1.0f)};
    m.roughness = 0.9f;
    m.macroVariation = 0.6f;
    world().add<MeshRenderer>(e, m_cube, m);
    RigidBody body;
    body.type = RigidBody::Type::Static;
    world().add<RigidBody>(e, body);
    world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f))); // scaled by the transform
    return e;
}

ModelRef OrchardScene::optionalModel(const std::string& file) {
    const std::string path = "models/" + file;
    if (!SDL_GetPathInfo((assets::root() + path).c_str(), nullptr)) return {};
    ModelRef model = app().renderer().loadModel(path);
    registerLods(file, model);
    return model;
}

Entity OrchardScene::placeModel(const std::string& file, const vec3& pos, float yawDeg, float scale, const char* name) {
    const std::string path = "models/" + file;
    if (!SDL_GetPathInfo((assets::root() + path).c_str(), nullptr)) return kNullEntity;
    ModelRef model = app().renderer().loadModel(path);
    if (!model) return kNullEntity;
    Entity e = world().create(Transform{pos, yawQuat(yawDeg), vec3(scale)}, name);
    world().add<ModelRenderer>(e, ModelRenderer{model});
    registerLods(file, model);
    if (m_lods.contains(model.get())) m_lodProps.push_back({e, pos, model});
    return e;
}

void OrchardScene::setShown(Entity e, bool shown) {
    if (e == kNullEntity) return;
    if (auto* mr = world().tryGet<MeshRenderer>(e)) mr->visible = shown;
    if (auto* model = world().tryGet<ModelRenderer>(e)) model->visible = shown;
}

void OrchardScene::staticCollider(const vec3& centre, const vec3& half, float yawDeg, const char* name) {
    Entity col = world().create(Transform{centre, yawQuat(yawDeg), half * 2.0f}, name);
    RigidBody body;
    body.type = RigidBody::Type::Static;
    world().add<RigidBody>(col, body);
    world().add<CollisionShape>(col, CollisionShape::box(vec3(0.5f)));
}

float OrchardScene::ground(float x, float z) { return terrain::height(world(), x, z, 0.0f); }

void OrchardScene::buildWorld() {
    Renderer& r = app().renderer();
    m_cube = r.createMesh(primitives::cube());
    m_sphere = r.createMesh(primitives::sphere(0.5f, 14, 9));
    m_fruitMesh = r.createMesh(primitives::sphere(1.0f, 10, 7));
    m_flowerModel = optionalModel("meadow_flower.glb"); // before spring needs them
    m_leafModels = {optionalModel("leaf_cluster_spring.glb"), optionalModel("leaf_cluster_summer.glb"), optionalModel("leaf_cluster_autumn.glb")};
    m_sprayModel = optionalModel("blossom_spray.glb");
    m_appleModel = optionalModel("apple.glb");
    m_rowTreeModels = {optionalModel("apple_tree_spring.glb"), optionalModel("apple_tree_summer.glb"), optionalModel("apple_tree_autumn.glb"),
                       optionalModel("apple_tree_winter.glb")};
    buildTerrain();
    buildBackdrop();
    buildHouse();
    buildWalls();
    buildOldGrove();
    buildRow();
    buildLowerRows();
    buildProps();
}

void OrchardScene::buildTerrain() {
    m_terrain = world().create(Transform{{-kTerrainHalf, 0.0f, -kTerrainHalf}}, "Hollow Hill");
    Terrain& t = world().add<Terrain>(m_terrain);
    t.size = vec2(kTerrainHalf * 2.0f);
    t.heightScale = kTerrainHeight;
    t.resolution = kTerrainRes;
    TerrainLayer grass = TerrainLayer::builtin("grass", 5.0f);
    grass.color = color::hex(0xb7bd7a);
    TerrainLayer dirt = TerrainLayer::builtin("dirt", 3.0f);
    dirt.color = color::hex(0xd9b98a);
    TerrainLayer rock = TerrainLayer::builtin("rock", 6.0f);
    rock.color = color::hex(0xb9b2a2);
    TerrainLayer meadow = TerrainLayer::builtin("grass", 7.0f);
    meadow.color = color::hex(0xc8c97f);
    t.layers = {grass, dirt, rock, meadow};
    t.macroVariation = 0.6f;
    TerrainData& data = t.ensureData();
    const int res = data.resolution();
    std::vector<float> heights(static_cast<size_t>(res * res));
    const vec2 cell = data.cellSize();
    for (int iz = 0; iz < res; ++iz)
        for (int ix = 0; ix < res; ++ix)
            heights[static_cast<size_t>(iz * res + ix)] =
                hillHeight(static_cast<float>(ix) * cell.x - kTerrainHalf, static_cast<float>(iz) * cell.y - kTerrainHalf);
    data.setHeights(data.fullRect(), heights);
    // Paint: meadow on the open hill, rock on the steep bits, the worn path up the middle.
    const terrain::TerrainPaintRule rules[] = {{.layer = 3, .minHeight = 0.0f, .maxHeight = 7.5f}, {.layer = 2, .minSlope = 28.0f}};
    terrain::autoPaint(data, rules, 3);
    const auto local = [](float x, float z) { return vec2(x + kTerrainHalf, z + kTerrainHalf); };
    for (float z = 46.0f; z > -36.0f; z -= 1.5f) {
        const float x = 1.2f * std::sin(z * 0.08f) + (z < 22.0f && z > 8.0f ? 0.06f * (22.0f - z) * (z - 8.0f) : 0.0f);
        terrain::paint(data, {.center = local(x, z), .radius = 1.6f, .strength = 1.0f, .falloff = 0.6f}, 1);
    }
    for (float x = 1.5f; x < 9.0f; x += 1.0f) terrain::paint(data, {.center = local(x, 16.0f), .radius = 1.4f, .falloff = 0.6f}, 1);
    terrain::paint(data, {.center = local(6.5f, 11.5f), .radius = 2.0f, .falloff = 0.7f}, 1); // by the trough

    FoliageLayer blades;
    blades.density = 2.2f;
    blades.scale = {0.4f, 0.75f};
    blades.colorVariation = 0.22f;
    blades.slope = {0.0f, 32.0f};
    blades.layerMask = (1u << 0) | (1u << 3);
    blades.cullDistance = 45.0f;
    blades.color = color::hex(0xcfd08c);
    blades.wind = 0.7f;
    FoliageLayer flowers;
    flowers.mesh = "builtin:bush";
    flowers.density = 0.012f;
    flowers.layerMask = 1u << 3;
    flowers.cullDistance = 90.0f;
    flowers.color = color::hex(0x8fae5a);
    // Wildflowers through the meadow (the mockup's daisies and buttercups) and a few stones.
    FoliageLayer daisies;
    daisies.name = "Daisies";
    daisies.mesh = "models/meadow_flower.glb"; // tools/make_flowers.py
    daisies.density = 1.1f;
    daisies.scale = {0.8f, 1.3f};
    daisies.layerMask = (1u << 0) | (1u << 3);
    daisies.slope = {0.0f, 30.0f};
    daisies.cullDistance = kFlowerDistance;
    daisies.color = color::hex(0xf6f1e4);
    daisies.castShadows = false;
    FoliageLayer buttercups = daisies;
    buttercups.name = "Buttercups";
    buttercups.density = 0.45f;
    buttercups.color = color::hex(0xf0c640);
    FoliageLayer stones;
    stones.name = "Stones";
    stones.mesh = "builtin:rock";
    stones.density = 0.006f;
    stones.scale = {0.25f, 0.6f};
    stones.layerMask = (1u << 0) | (1u << 3);
    stones.cullDistance = 70.0f;
    stones.color = color::hex(0xb4ad9c);
    t.foliage = {blades, flowers, daisies, buttercups, stones};
    terrain::scatterFoliage(data, 0, blades, 11);
    terrain::scatterFoliage(data, 1, flowers, 12);
    terrain::scatterFoliage(data, 2, daisies, 13);
    terrain::scatterFoliage(data, 3, buttercups, 14);
    terrain::scatterFoliage(data, 4, stones, 15);
    // Keep the yard, the path and the row clear of bushes.
    for (const vec3& c : {vec3(10, 0, 16), vec3(0, 0, 2), vec3(0, 0, -36)})
        terrain::eraseFoliage(data, {.center = local(c.x, c.z), .radius = c.z == 2.0f ? 26.0f : 9.0f, .falloff = 0.0f}, 1);
}

void OrchardScene::buildHouse() {
    // The Keeper's House: grey field stone, a slate roof, the door on the path side.
    const vec3 c{12.0f, 0.0f, 16.0f};
    const float y = ground(c.x, c.z);
    Entity house = placeModel("keepers_house.glb", {c.x, y, c.z}, -90.0f, 1.0f, "Keeper's House");
    if (house == kNullEntity) {
        house = world().create(Transform{{c.x, y, c.z}, yawQuat(-90.0f)}, "Keeper's House");
        part(house, m_cube, {0, 1.4f, 0}, {6.0f, 2.8f, 4.4f}, 0xb7b0a2, quat(1, 0, 0, 0), 0.95f);
        part(house, m_cube, {0, 0.15f, 0}, {6.3f, 0.3f, 4.7f}, 0x8a8273); // plinth
        for (float s : {-1.0f, 1.0f})
            part(house, m_cube, {0, 3.45f, s * 1.25f}, {6.5f, 0.16f, 2.9f}, 0x56606a,
                 glm::angleAxis(glm::radians(s * 36.0f), vec3(1, 0, 0)), 0.8f);
        part(house, m_cube, {0, 3.3f, 0}, {5.9f, 1.3f, 0.12f}, 0xb7b0a2);
        part(house, m_cube, {2.0f, 4.3f, -0.6f}, {0.6f, 1.4f, 0.6f}, 0x8a8273); // chimney
        part(house, m_cube, {-0.8f, 1.05f, 2.22f}, {1.0f, 2.1f, 0.08f}, 0x5b3d26);  // door (faces local +Z)
        Entity window = part(house, m_cube, {1.5f, 1.6f, 2.22f}, {0.9f, 0.8f, 0.06f}, 0xe2a72e);
        world().get<MeshRenderer>(window).material.emissive = color::hex(0xe2a72e);
        world().get<MeshRenderer>(window).material.emissiveIntensity = 0.25f;
    }
    RigidBody body;
    body.type = RigidBody::Type::Static;
    world().add<RigidBody>(house, body);
    CollisionShape shape = CollisionShape::box({3.1f, 1.6f, 2.3f});
    shape.offset = {0, 1.6f, 0};
    world().add<CollisionShape>(house, shape);
    // Local +Z of the house faces world -X after the -90 degree turn.
    const bool modelled = world().tryGet<ModelRenderer>(house) != nullptr;
    m_houseDoor = modelled ? vec3(c.x - 2.3f, y, c.z - 0.15f) : vec3(c.x - 2.3f, y, c.z + 0.8f);
    // Mabry's note on the door, and the shears hanging beside it.
    m_noteEntity = part(kNullEntity, m_cube, m_houseDoor + vec3(-0.06f, 1.45f, 0.05f), {0.02f, 0.28f, 0.2f}, 0xf6e7c8);
    // The shears hang on a nail: the model lies flat, so stand its thin axis out from the door.
    m_doorShears = placeModel("shears.glb", m_houseDoor + vec3(-0.1f, 1.12f, 0.12f), 0.0f, 1.0f, "Shears on the door");
    if (m_doorShears != kNullEntity) {
        world().get<Transform>(m_doorShears).rotation =
            glm::angleAxis(glm::radians(110.0f), vec3(1, 0, 0)) * glm::angleAxis(glm::radians(90.0f), vec3(0, 0, 1));
    } else {
        m_doorShears = part(kNullEntity, m_cube, m_houseDoor + vec3(-0.08f, 1.2f, -0.35f), {0.03f, 0.3f, 0.06f}, 0xa8312a);
        world().get<Transform>(m_doorShears).rotation = glm::angleAxis(glm::radians(20.0f), vec3(1, 0, 0));
    }
}

void OrchardScene::buildWalls() {
    // The dry-stone wall across the hill above the row: rounded grey field stones.
    auto wall = [&](vec3 a, vec3 b, float height) {
        const vec3 d = b - a;
        const float len = glm::length(vec2(d.x, d.z));
        // The modelled dry-stone section is 3.3 m long, front to +Z: lay them end to end,
        // a little sunk so the slope never shows daylight underneath.
        constexpr float kSection = 3.1f;
        const int sections = std::max(1, static_cast<int>(std::round(len / kSection)));
        const float yawDeg = glm::degrees(std::atan2(-d.z, d.x));
        bool modelled = true;
        for (int i = 0; i < sections && modelled; ++i) {
            const vec3 p = a + d * ((static_cast<float>(i) + 0.5f) / static_cast<float>(sections));
            modelled = placeModel("terrace_wall.glb", {p.x, ground(p.x, p.z) - 0.12f, p.z}, yawDeg + (i % 2 ? 180.0f : 0.0f), 1.0f,
                                  "Dry-stone wall") != kNullEntity;
        }
        if (modelled) {
            const vec3 mid = (a + b) * 0.5f;
            staticCollider({mid.x, ground(mid.x, mid.z) + 0.5f, mid.z}, {len * 0.5f, 0.7f, 0.35f}, yawDeg, "Wall collider");
            return;
        }
        const int stones = static_cast<int>(len / 0.55f);
        for (int i = 0; i <= stones; ++i) {
            const float t = static_cast<float>(i) / std::max(stones, 1);
            const vec3 p = a + d * t;
            const float gy = ground(p.x, p.z);
            for (int layer = 0; layer < 3; ++layer) {
                const float jitter = m_rng.range(-0.08f, 0.08f);
                const float s = m_rng.range(0.42f, 0.62f) * (1.0f - 0.15f * layer);
                const uint32_t shade = layer == 2 ? 0xa59f92 : (i + layer) % 3 == 0 ? 0x9a958a : 0xb3aea2;
                Entity stone = part(kNullEntity, m_sphere, {p.x + jitter, gy + 0.18f + layer * height / 3.0f, p.z + jitter},
                                    {s * 1.25f, s * 0.7f, s}, shade, yawQuat(m_rng.range(0.0f, 180.0f)), 0.95f);
                if (layer == 2 && m_rng.uniform() < 0.35f) world().get<MeshRenderer>(stone).material.color = color::hex(0x7d8f55, 1.0f); // moss
            }
        }
        // One collider for the whole run.
        const vec3 mid = (a + b) * 0.5f;
        Entity col = world().create(Transform{{mid.x, ground(mid.x, mid.z) + 0.5f, mid.z},
                                              glm::angleAxis(std::atan2(-d.z, d.x), math::kUp), vec3(len, 1.4f, 0.7f)}, "Wall collider");
        RigidBody body;
        body.type = RigidBody::Type::Static;
        world().add<RigidBody>(col, body);
        world().add<CollisionShape>(col, CollisionShape::box(vec3(0.5f)));
    };
    // The bee wall west of the path: three skeps in bee boles, facing the row.
    const vec3 bees{-14.25f, 0.0f, -10.5f};
    const bool beeWall = placeModel("bee_wall.glb", {bees.x, ground(bees.x, bees.z) - 0.08f, bees.z}, 0.0f, 1.0f, "Bee wall") != kNullEntity;
    if (beeWall) {
        staticCollider({bees.x, ground(bees.x, bees.z) + 0.9f, bees.z}, {1.7f, 0.9f, 0.45f}, 0.0f, "Bee wall collider");
        wall({-30.0f, 0, -10.5f}, {bees.x - 1.7f, 0, -10.5f}, 1.1f);
        wall({bees.x + 1.7f, 0, -10.5f}, {-3.0f, 0, -10.5f}, 1.1f);
        wall({3.0f, 0, -10.5f}, {30.0f, 0, -10.5f}, 1.1f);
        m_skeps.clear();
        for (float dx : {-1.1f, 0.0f, 1.1f}) m_skeps.push_back({bees.x + dx, ground(bees.x + dx, bees.z) + 0.8f, bees.z + 0.1f});
    } else {
        wall({-30.0f, 0, -10.5f}, {-3.0f, 0, -10.5f}, 1.1f);
        wall({3.0f, 0, -10.5f}, {30.0f, 0, -10.5f}, 1.1f);
        m_skeps = {{-16.0f, 0, -9.3f}, {-12.5f, 0, -9.3f}};
    }
    // Primitive skeps on the wall's sunny side when there is no bee wall model.
    for (vec3& s : m_skeps) {
        if (beeWall) break;
        s.y = ground(s.x, s.z);
        if (placeModel("skep.glb", s, 0.0f, 1.0f, "Skep") != kNullEntity) continue;
        Entity skep = world().create(Transform{s}, "Skep");
        part(skep, m_cube, {0, 0.25f, 0}, {0.6f, 0.5f, 0.6f}, 0x8a7d6c);
        for (int i = 0; i < 4; ++i)
            part(skep, m_sphere, {0, 0.62f + i * 0.13f, 0}, vec3(0.62f - i * 0.12f, 0.2f, 0.62f - i * 0.12f), 0xd8b45f, quat(1, 0, 0, 0), 0.9f);
    }
    // The songbird's post at the west end of the wall.
    m_birdPost = {-24.0f, 0.0f, -9.6f};
    m_birdPost.y = ground(m_birdPost.x, m_birdPost.z);
    part(kNullEntity, m_cube, m_birdPost + vec3(0, 0.8f, 0), {0.14f, 1.6f, 0.14f}, 0x7a5c3a);
    m_birdPost.y += 1.6f;
}

void OrchardScene::buildOldGrove() {
    // Mabry's first trees at the top of the hill, behind a locked iron gate.
    m_gate = {0.0f, 0.0f, -36.0f};
    m_gate.y = ground(m_gate.x, m_gate.z);
    auto wallBlock = [&](float x0, float x1, float z0, float z1) {
        const vec3 c{(x0 + x1) * 0.5f, 0.0f, (z0 + z1) * 0.5f};
        // Taller dry-stone than the terrace walls: the same section at 1.6x.
        const bool alongX = x1 - x0 > z1 - z0;
        const float len = alongX ? x1 - x0 : z1 - z0;
        constexpr float kSection = 3.1f * 1.6f;
        const int sections = std::max(1, static_cast<int>(std::round(len / kSection)));
        bool modelled = true;
        for (int i = 0; i < sections && modelled; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(sections);
            const vec3 p = alongX ? vec3(x0 + (x1 - x0) * t, 0.0f, c.z) : vec3(c.x, 0.0f, z0 + (z1 - z0) * t);
            modelled = placeModel("terrace_wall.glb", {p.x, ground(p.x, p.z) - 0.15f, p.z}, (alongX ? 0.0f : 90.0f) + (i % 2 ? 180.0f : 0.0f),
                                  1.6f * len / (static_cast<float>(sections) * kSection) * 1.0f, "Old Grove wall") != kNullEntity;
        }
        if (modelled) {
            staticCollider({c.x, ground(c.x, c.z) + 0.9f, c.z}, {(x1 - x0) * 0.5f, 1.0f, (z1 - z0) * 0.5f}, 0.0f, "Old Grove wall collider");
            return;
        }
        solidBox({c.x, ground(c.x, c.z) + 0.6f, c.z}, {(x1 - x0) * 0.5f, 0.9f, (z1 - z0) * 0.5f}, 0xa8a296, 0.0f, "Old Grove wall");
    };
    wallBlock(-16.0f, -1.4f, -36.4f, -35.6f);
    wallBlock(1.4f, 16.0f, -36.4f, -35.6f);
    wallBlock(-16.4f, -15.6f, -56.0f, -36.0f);
    wallBlock(15.6f, 16.4f, -56.0f, -36.0f);
    // The gate: wrought iron between ashlar pillars (front to +Z, toward the hill).
    if (placeModel("grove_gate.glb", m_gate + vec3(0, -0.05f, 0), 0.0f, 1.0f, "Old Grove gate") == kNullEntity) {
        for (float x : {-1.5f, 1.5f}) part(kNullEntity, m_cube, m_gate + vec3(x, 1.1f, 0), {0.35f, 2.2f, 0.35f}, 0x8f897c);
        for (int i = 0; i < 9; ++i)
            part(kNullEntity, m_cube, m_gate + vec3(-1.2f + i * 0.3f, 1.0f, 0), {0.04f, 1.9f, 0.04f}, 0x2e2f33, quat(1, 0, 0, 0), 0.5f);
        part(kNullEntity, m_cube, m_gate + vec3(0, 1.85f, 0), {2.6f, 0.06f, 0.06f}, 0x2e2f33);
        part(kNullEntity, m_cube, m_gate + vec3(0, 0.3f, 0), {2.6f, 0.06f, 0.06f}, 0x2e2f33);
    }
    Entity gateBlock = world().create(Transform{m_gate + vec3(0, 1.0f, 0), quat(1, 0, 0, 0), {2.8f, 2.0f, 0.2f}}, "Old Grove gate");
    RigidBody body;
    body.type = RigidBody::Type::Static;
    world().add<RigidBody>(gateBlock, body);
    world().add<CollisionShape>(gateBlock, CollisionShape::box(vec3(0.5f)));
    // The grave: a weathered headstone, seen through the bars.
    m_grave = {2.6f, 0.0f, -41.5f};
    m_grave.y = ground(m_grave.x, m_grave.z);
    if (placeModel("mabry_grave.glb", m_grave + vec3(0, -0.04f, 0), 10.0f, 1.0f, "Mabry's grave") == kNullEntity) {
        Entity stone = part(kNullEntity, m_cube, m_grave + vec3(0, 0.45f, 0), {0.7f, 0.9f, 0.16f}, 0x9b968b,
                            glm::angleAxis(glm::radians(4.0f), vec3(0, 0, 1)) * yawQuat(10.0f), 0.95f);
        world().get<MeshRenderer>(stone).material.macroVariation = 1.0f;
        part(kNullEntity, m_sphere, m_grave + vec3(0, 0.9f, 0), {0.7f, 0.25f, 0.16f}, 0x9b968b, yawQuat(10.0f), 0.95f);
        part(kNullEntity, m_cube, m_grave + vec3(0, 0.04f, 0.8f), {0.9f, 0.08f, 1.6f}, 0x6f8f43); // the mound
    }
    // The Old Grove: enormous, very old, and perfect.
    const vec3 grove[4] = {{-9.0f, 0, -44.0f}, {8.5f, 0, -47.0f}, {-4.0f, 0, -51.5f}, {10.0f, 0, -40.0f}};
    for (int i = 0; i < 4; ++i) {
        vec3 p = grove[i];
        p.y = ground(p.x, p.z);
        addTree(makeTree(i % 3, 40, 900u + static_cast<uint32_t>(i), true), p, m_rng.range(0.0f, 6.28f), "an Old Grove tree", false, 1.55f);
        // The modelled Old Grove tree: nine metres across, symmetric, too perfect.
        TreeSlot& slot = m_trees.back();
        if (Entity model = placeModel("old_grove_apple.glb", vec3(0.0f), 0.0f, 1.0f / slot.scale, "Old Grove tree model"); model != kNullEntity) {
            world().setParent(model, slot.root, false);
            slot.model = model;
            std::erase_if(m_lodProps, [&](const LodProp& p) { return p.entity == model; }); // placed in tree space
            const ModelRef full = world().get<ModelRenderer>(model).model;
            m_lodProps.push_back({model, p, full});
            if (!m_groveLooks[0]) buildGroveLooks(full);
        }
    }
}

void OrchardScene::buildRow() {
    // The Lower Row: ten trees of mixed ages and the three starting varieties. The third is
    // choked with crossing limbs (day 1, morning); Mabry kept the rest immaculate.
    static const char* ordinals[] = {"first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth"};
    const int varieties[10] = {0, 2, 0, 1, 0, 2, 1, 0, 2, 1};
    const int ages[10] = {12, 9, 14, 7, 11, 16, 8, 13, 10, 12};
    for (int i = 0; i < 10; ++i) {
        const float x = -20.0f + static_cast<float>(i) * 4.4f;
        const float z = 2.0f + std::sin(static_cast<float>(i) * 1.7f) * 0.35f;
        const bool choked = i == 2;
        Tree tree = makeTree(varieties[i], ages[i], 100u + static_cast<uint32_t>(i), true, choked ? 3 : 0);
        tree.water = 62.0f + m_rng.range(-6.0f, 6.0f);
        tree.health = 82.0f + m_rng.range(-5.0f, 5.0f);
        tree.soil = 2;
        if (choked) m_chokedIndex = static_cast<int>(m_trees.size());
        addTree(std::move(tree), {x, ground(x, z), z}, m_rng.range(0.0f, 6.28f), std::string("the ") + ordinals[i] + " tree", true);
    }
    // The dry sapling by the trough (day 1, afternoon): watering visibly lifts its leaves.
    Tree sapling = makeTree(0, 1, 77u, true);
    sapling.water = 8.0f;
    sapling.health = 55.0f;
    const vec3 sp{4.6f, 0.0f, 10.2f};
    m_saplingIndex = static_cast<int>(m_trees.size());
    addTree(std::move(sapling), {sp.x, ground(sp.x, sp.z), sp.z}, 0.4f, "the sapling by the trough", true);
}

void OrchardScene::buildProps() {
    // The trough and the full can beside it.
    m_trough = {6.6f, 0.0f, 11.4f};
    m_trough.y = ground(m_trough.x, m_trough.z);
    if (placeModel("trough.glb", m_trough, 0.0f, 1.0f, "Trough") == kNullEntity) {
        solidBox(m_trough + vec3(0, 0.35f, 0), {0.9f, 0.35f, 0.4f}, 0x8a8273, 0.0f, "Trough");
        Entity water = part(kNullEntity, m_cube, m_trough + vec3(0, 0.66f, 0), {1.6f, 0.04f, 0.6f}, 0x6fa3a0, quat(1, 0, 0, 0), 0.1f);
        world().get<MeshRenderer>(water).material.color.a = 1.0f;
    }
    // The crate stack by the house wall.
    m_crate = {9.0f, 0.0f, 20.0f};
    m_crate.y = ground(m_crate.x, m_crate.z);
    if (placeModel("fruit_crate.glb", m_crate, 0.0f, 1.0f, "Crate") != kNullEntity) {
        // Two empties stacked by the wall, one waiting full from Mabry's last picking.
        placeModel("fruit_crate.glb", m_crate + vec3(0.02f, 0.26f, 0.0f), 4.0f, 1.0f, "Crate");
        placeModel("fruit_crate_full.glb", {m_crate.x + 0.62f, ground(m_crate.x + 0.62f, m_crate.z), m_crate.z}, -8.0f, 1.0f, "Crate");
        staticCollider(m_crate + vec3(0.31f, 0.26f, 0.0f), {0.58f, 0.26f, 0.2f}, 0.0f, "Crate collider");
    } else {
        for (int i = 0; i < 2; ++i) solidBox(m_crate + vec3(i * 0.62f, 0.22f, 0), {0.3f, 0.22f, 0.22f}, 0xa07a4a, 8.0f * i, "Crate");
    }
}

mat4 OrchardScene::treeMatrix(const TreeSlot& slot) const {
    return glm::translate(mat4(1.0f), slot.base) * glm::mat4_cast(yawQuat(glm::degrees(slot.yaw))) * glm::scale(mat4(1.0f), vec3(slot.scale));
}

void OrchardScene::addTree(Tree tree, const vec3& base, float yaw, std::string label, bool interactive, float scale) {
    TreeSlot slot;
    slot.tree = std::move(tree);
    slot.base = base;
    slot.yaw = yaw;
    slot.label = std::move(label);
    slot.interactive = interactive;
    slot.scale = scale;
    slot.root = world().create(Transform{base, yawQuat(glm::degrees(yaw)), vec3(scale)}, interactive ? "Apple tree" : "Old Grove tree");
    // The trunk blocks the player.
    RigidBody body;
    body.type = RigidBody::Type::Static;
    world().add<RigidBody>(slot.root, body);
    CollisionShape trunk = CollisionShape::capsule(0.18f, 0.6f);
    trunk.offset = {0, 0.8f, 0};
    world().add<CollisionShape>(slot.root, trunk);
    auto child = [&](const char* name) {
        Entity e = world().create(name);
        world().setParent(e, slot.root, false);
        return e;
    };
    slot.bark = child("Bark");
    slot.leaves = child("Leaves");
    slot.blossom = child("Blossom");
    Material bark{color::hex(0x66564a, 1.0f)}; // grey-brown: the low sun adds the red
    bark.roughness = 0.95f;
    bark.macroVariation = 0.5f;
    world().add<MeshRenderer>(slot.bark, MeshRef{}, bark);
    Material leaf{color::hex(0x6f9c4a, 1.0f)};
    leaf.roughness = 0.9f;
    leaf.macroVariation = 0.8f;
    world().add<MeshRenderer>(slot.leaves, MeshRef{}, leaf);
    Material bloom{color::hex(0xf5dde0, 1.0f)};
    bloom.roughness = 0.9f;
    bloom.emissive = color::hex(0xf2c6cf);
    bloom.emissiveIntensity = 0.08f;
    world().add<MeshRenderer>(slot.blossom, MeshRef{}, bloom);
    updateGeometry(slot.tree);
    m_trees.push_back(std::move(slot));
}

void OrchardScene::refreshAllTrees() {
    for (TreeSlot& s : m_trees) {
        s.meshDirty = true;
        refreshTree(s);
    }
    refreshDecor();
    refreshMeadow();
}

// Leaves, blossom and fruit follow the season and the tree's water; the branch mesh is
// rebuilt when the tree changed.
void OrchardScene::refreshTree(TreeSlot& slot) {
    const Season season = m_cal.season();
    const int d = m_cal.dayOfSeason();
    float leaves = 1.0f, blossom = 0.0f;
    vec3 leafColour = color::hex(0x5f8f43);
    switch (season) {
    case Season::Spring:
        leaves = d <= 2 ? 0.35f + 0.15f * d : 0.75f + 0.04f * d;
        leafColour = color::hex(0x9cc47a);
        blossom = slot.interactive && !slot.tree.resting && d >= 3 && d <= 7 && slot.tree.buds > 0 ? (d == 7 ? 0.6f : 1.0f) : 0.0f;
        if (!slot.interactive) blossom = d >= 3 && d <= 7 ? 1.0f : 0.0f;
        // Apple blossom comes with the first leaves, so the leaf clumps stay small while it shows.
        if (blossom > 0.0f) leaves = std::max(leaves, 0.85f); // the flowers sit on the leaves
        break;
    case Season::Summer: leafColour = color::hex(0x4f7a3a); break;
    case Season::Autumn: {
        const float turn = std::clamp((d - 3) / 5.0f, 0.0f, 1.0f);
        leafColour = glm::mix(color::hex(0x6b8a3a), color::hex(0xd98e32), turn);
        leaves = 1.0f - 0.35f * std::clamp((d - 6) / 2.0f, 0.0f, 1.0f);
        break;
    }
    case Season::Winter: leaves = 0.0f; break;
    }
    // Thirsty trees go dull and droop; the Old Grove never does.
    const float thirst = slot.interactive ? std::clamp((35.0f - slot.tree.water) / 30.0f, 0.0f, 1.0f) : 0.0f;
    leafColour = glm::mix(leafColour, color::hex(0x9a9a52), thirst * 0.7f);
    leafColour *= 0.85f + 0.15f * std::clamp(slot.tree.health / 100.0f, 0.0f, 1.0f);
    world().get<MeshRenderer>(slot.leaves).material.color = vec4(leafColour, 1.0f);
    if (slot.model != kNullEntity) { // a whole-tree model stands in
        for (Entity e : {slot.bark, slot.leaves, slot.blossom}) setShown(e, false);
        slot.meshDirty = false;
        // In leaf from the first of spring to the last of autumn, every tree alike.
        const GroveLook look = blossom > 0.0f              ? GroveLook::Blossom
                               : season == Season::Spring ? GroveLook::Leaf
                               : season == Season::Summer ? GroveLook::Summer
                               : season == Season::Autumn ? GroveLook::Autumn
                                                          : GroveLook::Winter;
        for (LodProp& p : m_lodProps)
            if (p.entity == slot.model) {
                p.full = m_groveLooks[static_cast<size_t>(look)];
                world().get<ModelRenderer>(p.entity).model = lodModel(p.full, p.level);
            }
        return;
    }

    Renderer& r = app().renderer();
    const float droop = std::round(thirst * 4.0f) / 4.0f;
    if (slot.meshDirty) {
        updateGeometry(slot.tree);
        world().get<MeshRenderer>(slot.bark).mesh = r.createMesh(branchMesh(slot.tree));
    }
    if (slot.meshDirty || std::abs(slot.shownLeaves - leaves) > 0.01f || slot.shownDroop != droop) {
        const float size = slot.tree.age < 3.0f ? 0.2f : 0.36f;
        MeshData m = clumpMesh(slot.tree, leaves, droop, size, 1u);
        world().get<MeshRenderer>(slot.leaves).mesh = m.vertices.empty() ? MeshRef{} : r.createMesh(m);
        world().get<MeshRenderer>(slot.leaves).visible = !m.vertices.empty();
        slot.shownLeaves = leaves;
        slot.shownDroop = droop;
    }
    if (slot.meshDirty || std::abs(slot.shownBlossom - blossom) > 0.01f) {
        MeshData m = blossomMesh(slot.tree, blossom, (slot.tree.age < 3.0f ? 0.2f : 0.36f) * leaves, 7u);
        world().get<MeshRenderer>(slot.blossom).mesh = m.vertices.empty() ? MeshRef{} : r.createMesh(m);
        world().get<MeshRenderer>(slot.blossom).visible = !m.vertices.empty();
        slot.shownBlossom = blossom;
    }
    // Leaf-card clusters (and blossom sprays) from the art set replace the clumps where they exist.
    const int leafModel = season == Season::Spring ? 0 : season == Season::Summer ? 1 : season == Season::Autumn ? 2 : -1;
    if (m_leafModels[0]) {
        setShown(slot.leaves, false);
        setShown(slot.blossom, false);
        const vec3 tintRgb = glm::mix(vec3(1.0f), vec3(0.95f, 0.9f, 0.55f), thirst * 0.6f) * (0.85f + 0.15f * std::clamp(slot.tree.health / 100.0f, 0.0f, 1.0f));
        updateClusters(slot, leafModel < 0 ? 0.0f : leaves, droop, blossom, vec4(tintRgb, 1.0f));
    }
    slot.meshDirty = false;
    syncFruit(slot);
}

void OrchardScene::updateClusters(TreeSlot& slot, float leaves, float droop, float blossom, const vec4& tint) {
    const Season season = m_cal.season();
    const ModelRef& leafModel = m_leafModels[static_cast<size_t>(season == Season::Spring ? 0 : season == Season::Summer ? 1 : 2)];
    std::vector<int> tipList;
    for (int t : tips(slot.tree))
        if (slot.tree.limbs[static_cast<size_t>(t)].order > 0) tipList.push_back(t);
    auto ensure = [&](std::vector<Entity>& list, size_t count, const ModelRef& model, const char* name) {
        while (list.size() > count) {
            world().destroy(list.back());
            list.pop_back();
        }
        while (list.size() < count) {
            Entity e = world().create(name);
            world().add<ModelRenderer>(e, ModelRenderer{model});
            world().setParent(e, slot.root, false);
            list.push_back(e);
        }
        for (Entity e : list) world().get<ModelRenderer>(e).model = lodModel(model, slot.lod);
    };
    const bool showLeaves = leaves > 0.01f;
    ensure(slot.clusters, showLeaves ? tipList.size() : 0, leafModel, "Leaf cluster");
    const bool showSprays = blossom > 0.01f && m_sprayModel;
    ensure(slot.sprays, showSprays ? tipList.size() : 0, m_sprayModel, "Blossom spray");
    const float size = (slot.tree.age < 3.0f ? 0.5f : 1.05f) * leaves;
    for (size_t k = 0; k < slot.clusters.size(); ++k) {
        const size_t i = static_cast<size_t>(tipList[k]);
        const uint32_t h = slot.tree.seed * 977u + static_cast<uint32_t>(i) * 31u;
        vec3 dir = glm::normalize(glm::mix(slot.tree.limbs[i].dir, vec3(0, -1, 0), 0.15f + droop * 0.45f));
        const float roll = static_cast<float>(h % 628u) * 0.01f;
        Transform& t = world().get<Transform>(slot.clusters[k]);
        t.position = slot.tree.end[i] - slot.tree.limbs[i].dir * 0.06f;
        t.rotation = glm::rotation(vec3(0, 1, 0), dir) * glm::angleAxis(roll, vec3(0, 1, 0));
        t.scale = vec3(size * (0.85f + 0.3f * static_cast<float>((h >> 8) % 100u) * 0.01f));
        world().get<ModelRenderer>(slot.clusters[k]).tint = tint;
    }
    for (size_t k = 0; k < slot.sprays.size(); ++k) {
        const size_t i = static_cast<size_t>(tipList[k]);
        const uint32_t h = slot.tree.seed * 613u + static_cast<uint32_t>(i) * 17u;
        // On the outside of the cluster, facing up and out.
        const vec3 out = glm::normalize(slot.tree.limbs[i].dir + vec3(0, 0.6f, 0));
        Transform& t = world().get<Transform>(slot.sprays[k]);
        t.position = slot.tree.end[i] + out * (0.22f * size / 0.78f);
        t.rotation = glm::rotation(vec3(0, 1, 0), out) * glm::angleAxis(static_cast<float>(h % 628u) * 0.01f, vec3(0, 1, 0));
        t.scale = vec3(1.4f * blossom);
    }
}

void OrchardScene::syncFruit(TreeSlot& slot) {
    Tree& t = slot.tree;
    for (Entity e : slot.fruit)
        if (e != kNullEntity) world().destroy(e);
    slot.fruit.assign(t.fruit.size(), kNullEntity);
    if (t.fruit.empty()) return;
    const float ripe = ripeness(t, dayOfYear());
    const vec3 unripe = color::hex(0x8fb04a);
    const vec3 ripeColour = color::hex(kVarieties[static_cast<size_t>(t.variety)].fruitColor);
    const vec3 colour = glm::mix(unripe, ripeColour, ripe);
    // A touch larger than life, so a crop reads from the path.
    const float radius = (0.016f + 0.045f * t.fruitSize) / slot.scale;
    for (size_t i = 0; i < t.fruit.size(); ++i) {
        if (t.fruit[i].picked) continue;
        if (m_appleModel && ripe >= 0.5f) {
            // The modelled apple (8 cm, origin at its foot) hangs from the fruiting point.
            const float s = 1.35f / slot.scale;
            Entity e = world().create(Transform{fruitPosition(t, t.fruit[i]) - vec3(0.0f, 0.095f * s, 0.0f),
                                                glm::angleAxis(t.fruit[i].angle, vec3(0, 1, 0)), vec3(s)});
            world().add<ModelRenderer>(e, ModelRenderer{lodModel(m_appleModel, slot.fruitLod)});
            world().setParent(e, slot.root, false);
            slot.fruit[i] = e;
            continue;
        }
        Entity e = world().create(Transform{fruitPosition(t, t.fruit[i]), quat(1, 0, 0, 0), vec3(radius)});
        Material m{vec4(colour, 1.0f)};
        m.roughness = 0.45f;
        world().add<MeshRenderer>(e, m_fruitMesh, m);
        world().setParent(e, slot.root, false);
        slot.fruit[i] = e;
    }
}

} // namespace ho
