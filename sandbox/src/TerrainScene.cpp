#include "TerrainScene.h"
#include <cmath>
#include <cstdio>

namespace sd::sandbox {

namespace {
constexpr float kEyeHeight = 1.6f;
constexpr float kSize = 256.0f;
const vec3 kOrigin{-kSize * 0.5f, 0.0f, -kSize * 0.5f};
} // namespace

Entity TerrainScene::addAgent(const vec3& feet, const vec4& tint, float speed) {
    Entity e = world().create(Transform{feet}, "Agent");
    NavAgent agent;
    agent.radius = 0.35f;
    agent.height = 1.7f;
    agent.maxSpeed = speed;
    agent.acceleration = 10.0f;
    agent.stoppingDistance = 0.5f;
    world().add<NavAgent>(e, agent);
    Entity body = world().create(Transform{{0.0f, 0.85f, 0.0f}, quat(1, 0, 0, 0), {0.6f, 1.7f, 0.6f}}, "Agent Body");
    world().add<MeshRenderer>(body, m_cube, Material{tint});
    world().setParent(body, e, false);
    return e;
}

void TerrainScene::onEnter() {
    m_cube = app().renderer().createMesh(primitives::cube());

    environment.sun = true;
    environment.sky = true;
    environment.sunDirection = glm::normalize(vec3(-0.55f, -0.62f, -0.35f));
    environment.sunIntensity = 3.2f;
    environment.sunColor = color::hex(0xfff1dc);
    environment.ambient = color::hex(0x7f8fa8);
    environment.ambientIntensity = 0.6f;
    environment.clearColor = color::hex(0x9fc0e4);
    environment.fog = true;
    environment.fogColor = color::hex(0xa9c3de);
    environment.fogDensity = 0.0035f;
    environment.fogHeightFalloff = 0.03f;
    environment.fogNoise = 0.0f;
    camera.farPlane = 700.0f;

    m_terrain = world().create(Transform{kOrigin}, "Terrain");
    Terrain& t = world().add<Terrain>(m_terrain);
    t.size = vec2(kSize);
    t.heightScale = 48.0f;
    t.resolution = 257;
    t.textureSize = 256;
    t.layers = {TerrainLayer::builtin("grass", 3.0f), TerrainLayer::builtin("dirt", 3.0f), TerrainLayer::builtin("rock", 6.0f),
                TerrainLayer::builtin("forest", 3.5f), TerrainLayer::builtin("snow", 5.0f)};
    TerrainData& data = t.ensureData();

    terrain::TerrainGenerate gen;
    gen.seed = 11;
    gen.frequency = 0.011f;
    gen.amplitude = 0.95f;
    gen.valley = 1.0f;
    gen.valleyWidth = 0.22f;
    terrain::generateFbm(data, gen);
    // A few rounds of erosion over everything soften the noise into slopes with scree.
    terrain::erode(data, {.center = vec2(kSize * 0.5f), .radius = kSize, .strength = 1.0f, .falloff = 0.0f}, 6, 38.0f);

    const terrain::TerrainPaintRule rules[] = {
        {.layer = 3, .minSlope = 0.0f, .maxSlope = 26.0f, .minHeight = 9.0f, .maxHeight = 24.0f, .blend = 5.0f, .noise = 0.6f}, // forest floor
        {.layer = 1, .minSlope = 0.0f, .maxSlope = 90.0f, .minHeight = -10.0f, .maxHeight = 3.2f, .blend = 1.5f, .noise = 0.25f}, // valley path
        {.layer = 4, .minSlope = 0.0f, .maxSlope = 50.0f, .minHeight = 33.0f, .maxHeight = 1000.0f, .blend = 4.0f, .noise = 0.3f}, // snow
        {.layer = 2, .minSlope = 31.0f, .maxSlope = 90.0f, .blend = 6.0f, .noise = 0.15f}, // rock on the steep parts
    };
    terrain::autoPaint(data, rules, 5);

    FoliageLayer grass;
    grass.name = "Grass";
    grass.mesh = "builtin:grass";
    grass.density = 1.6f;
    grass.scale = {0.9f, 1.7f};
    grass.slope = {0.0f, 30.0f};
    grass.height = {3.0f, 30.0f};
    grass.layerMask = (1u << 0) | (1u << 3);
    grass.cullDistance = 42.0f;
    grass.colorVariation = 0.35f;
    FoliageLayer trees;
    trees.name = "Pines";
    trees.mesh = "builtin:tree";
    trees.density = 0.018f;
    trees.scale = {0.8f, 1.6f};
    trees.slope = {0.0f, 28.0f};
    trees.height = {5.0f, 30.0f};
    trees.layerMask = (1u << 0) | (1u << 3);
    trees.cullDistance = 260.0f;
    trees.colorVariation = 0.3f;
    trees.collider = true;
    trees.colliderRadius = 0.2f;
    trees.colliderHeight = 3.0f;
    FoliageLayer rocks;
    rocks.name = "Rocks";
    rocks.mesh = "builtin:rock";
    rocks.density = 0.006f;
    rocks.scale = {0.6f, 2.4f};
    rocks.slope = {0.0f, 45.0f};
    rocks.layerMask = (1u << 1) | (1u << 2);
    rocks.cullDistance = 180.0f;
    FoliageLayer bushes;
    bushes.name = "Bushes";
    bushes.mesh = "builtin:bush";
    bushes.density = 0.012f;
    bushes.scale = {0.7f, 1.5f};
    bushes.slope = {0.0f, 32.0f};
    bushes.height = {3.0f, 26.0f};
    bushes.layerMask = (1u << 0) | (1u << 3);
    bushes.cullDistance = 120.0f;
    bushes.colorVariation = 0.3f;
    t.foliage = {grass, trees, rocks, bushes};
    for (u32 i = 0; i < t.foliage.size(); ++i) terrain::scatterFoliage(data, i, t.foliage[i], 100 + i);

    // Start on the valley floor near the south end, looking up the valley.
    vec3 start{0.0f, 0.0f, 70.0f};
    float lowest = 1.0e9f;
    for (float x = -40.0f; x <= 40.0f; x += 2.0f) {
        const float h = terrain::height(world(), x, start.z);
        if (h < lowest) {
            lowest = h;
            start.x = x;
        }
    }
    start.y = lowest + 0.1f;
    m_player = std::make_unique<CharacterController>(physics(), start);
    camera.position = start + vec3(0.0f, kEyeHeight, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);

    // Navmesh over the part of the valley around the start (the terrain's height field body
    // is its source, like any static body).
    NavMeshSettings settings;
    settings.agentRadius = 0.35f;
    settings.agentHeight = 1.7f;
    settings.maxClimb = 0.4f;
    settings.maxSlopeDegrees = 40.0f;
    settings.cellSize = 0.4f;
    settings.cellHeight = 0.25f;
    settings.bounds = {vec3(start.x - 45.0f, -5.0f, start.z - 75.0f), vec3(start.x + 45.0f, 60.0f, start.z + 20.0f)};
    if (!navigation().build(settings)) SD_WARN("TerrainScene: navmesh build failed");
    navigation().setSeed(7);
    navigation().setTileBudget(2);

    const vec4 blue = color::hex(0x4f8fd0, 1.0f);
    const vec3 offsets[] = {{-4.0f, 0.0f, -14.0f}, {5.0f, 0.0f, -22.0f}, {-2.0f, 0.0f, -34.0f}, {3.0f, 0.0f, -8.0f}};
    for (const vec3& o : offsets) {
        vec3 p = start + o;
        p.y = terrain::height(world(), p.x, p.z);
        if (auto on = navigation().nearestPoint(p)) p = *on;
        m_agents.push_back(addAgent(p, blue, 3.0f));
    }
}

void TerrainScene::onExit() { app().window().setRelativeMouse(false); }

void TerrainScene::sculpt(float amount, bool smooth) {
    if (!m_hasAim || !world().valid(m_terrain)) return;
    TerrainData& data = world().get<Terrain>(m_terrain).ensureData();
    const TerrainBrush brush{.center = vec2(m_aim.x - kOrigin.x, m_aim.z - kOrigin.z), .radius = m_brushRadius, .strength = 1.0f, .falloff = 0.8f};
    if (smooth) terrain::smooth(data, brush);
    else terrain::raise(data, brush, amount);
}

void TerrainScene::fixedUpdate(float dt) {
    Input& in = app().input();
    const vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
    const vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    vec3 wish = right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
    if (glm::dot(wish, wish) > 0.0f) wish = glm::normalize(wish) * (in.held(SDL_SCANCODE_LSHIFT) ? 9.0f : 4.5f);
    m_player->fixedUpdate(wish, in.pressedSinceLastStep(SDL_SCANCODE_SPACE), dt);

    // The brush: exact against the heightmap, no physics needed.
    const terrain::TerrainHit hit = terrain::raycast(world(), Ray{camera.position, camera.forward()}, 120.0f);
    m_hasAim = static_cast<bool>(hit);
    if (hit) {
        m_aim = hit.point;
        m_aimNormal = hit.normal;
    }
    if (in.held(MouseButton::Left)) sculpt(6.0f * dt, false);
    if (in.held(MouseButton::Right)) sculpt(-6.0f * dt, false);
    if (in.held(SDL_SCANCODE_F)) sculpt(0.0f, true);

    // Agents walk up and down the valley: each picks a new reachable spot when it arrives.
    for (Entity e : m_agents) {
        if (!navigation().arrived(e)) continue;
        if (auto p = navigation().randomPoint(world().get<Transform>(e).position, 45.0f)) navigation().setDestination(e, *p);
    }
}

void TerrainScene::update(float dt) {
    (void)dt;
    Input& in = app().input();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) {
        app().setScene(makeShowcase());
        return;
    }
    if (in.pressed(SDL_SCANCODE_F2)) navigation().setDebugDraw(!navigation().debugDraw());
    if (in.pressed(SDL_SCANCODE_LEFTBRACKET)) m_brushRadius = std::max(1.0f, m_brushRadius - 1.0f);
    if (in.pressed(SDL_SCANCODE_RIGHTBRACKET)) m_brushRadius = std::min(30.0f, m_brushRadius + 1.0f);
    if (!app().window().relativeMouse()) app().window().setRelativeMouse(true);
    const vec2 d = in.mouseDelta();
    m_yaw -= d.x * 0.0022f;
    m_pitch = math::clamp(m_pitch - d.y * 0.0022f, -1.45f, 1.45f);
}

void TerrainScene::render(Renderer& renderer, float alpha) {
    camera.position = m_player->interpolatedFeet(alpha) + vec3(0.0f, kEyeHeight, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
    Scene::render(renderer, alpha);
    if (m_hasAim) {
        // Brush ring lying on the ground.
        const vec4 c = color::hex(0xffe27a, 1.0f);
        constexpr int kSegments = 48;
        std::vector<DebugLine> lines;
        vec3 prev{0.0f};
        for (int i = 0; i <= kSegments; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(kSegments) * math::kTau;
            vec3 p = m_aim + vec3(std::cos(a), 0.0f, std::sin(a)) * m_brushRadius;
            p.y = terrain::height(world(), p.x, p.z, m_aim.y) + 0.08f;
            if (i > 0) lines.push_back({prev, p, c});
            prev = p;
        }
        renderer.drawLines(lines);
    }
}

void TerrainScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    const vec2 centre = size * 0.5f;
    ov.rect(centre - vec2(3.0f), vec2(6.0f), {0, 0, 0, 0.5f});
    ov.rect(centre - vec2(2.0f), vec2(4.0f), {1, 1, 1, 0.8f});

    const TerrainData* data = world().valid(m_terrain) ? world().get<Terrain>(m_terrain).dataIfAny() : nullptr;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Terrain %dx%d  Foliage %zu  Draws %u  Tris %uk  Navmesh %zu polys", data ? data->resolution() : 0,
                  data ? data->resolution() : 0, data ? data->foliageCount() : size_t{0}, r.stats().drawCalls, r.stats().triangles / 1000u,
                  navigation().polygonCount());
    const vec2 bs = ov.measureText(buf, 2.0f);
    ov.rect({size.x - bs.x - 20.0f, 6.0f}, {bs.x + 16.0f, bs.y + 12.0f}, {0, 0, 0, 0.45f});
    ov.text({size.x - bs.x - 12.0f, 12.0f}, buf, color::hex(0x9fd3ff, 1.0f), 2.0f);

    const char* help = "WASD walk  Shift run  Space jump  LMB raise  RMB lower  F smooth  [ ] brush size  F2 navmesh  1 showcase";
    const vec2 ts = ov.measureText(help, 2.0f);
    ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
}

} // namespace sd::sandbox
