#include "NavScene.h"
#include <cmath>
#include <cstdio>

namespace sd::sandbox {

namespace {
constexpr float kEyeHeight = 1.6f;
const vec3 kStart{6.0f, 0.0f, 14.5f};
} // namespace

Entity NavScene::addBlock(const vec3& centre, const vec3& size, const vec4& tint, const quat& rotation) {
    Entity e = world().create(Transform{centre, rotation, size}, "Block");
    world().add<MeshRenderer>(e, m_cube, Material{tint});
    world().add<RigidBody>(e, RigidBody::fixed());
    world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    return e;
}

Entity NavScene::addAgent(const vec3& feet, const vec4& tint, float speed) {
    Entity e = world().create(Transform{feet}, "Agent");
    NavAgent agent;
    agent.radius = 0.35f;
    agent.height = 1.7f;
    agent.maxSpeed = speed;
    agent.acceleration = 12.0f;
    agent.stoppingDistance = 0.4f;
    world().add<NavAgent>(e, agent);
    // The body and a "nose" are children, so the agent's Transform stays at its feet.
    Entity body = world().create(Transform{{0.0f, 0.85f, 0.0f}, quat(1, 0, 0, 0), {0.6f, 1.7f, 0.6f}}, "Agent Body");
    world().add<MeshRenderer>(body, m_cube, Material{tint});
    world().setParent(body, e, false);
    Entity nose = world().create(Transform{{0.0f, 1.4f, -0.35f}, quat(1, 0, 0, 0), {0.2f, 0.15f, 0.2f}}, "Agent Nose");
    world().add<MeshRenderer>(nose, m_cube, Material{color::hex(0x1b1d22, 1.0f)});
    world().setParent(nose, e, false);
    return e;
}

void NavScene::onEnter() {
    m_cube = app().renderer().createMesh(primitives::cube());
    environment.clearColor = color::hex(0xa9c1d9);
    environment.ambient = color::hex(0x6a7280);
    environment.sun = true;
    environment.sunDirection = glm::normalize(vec3(-0.4f, -0.85f, -0.3f));
    environment.sunIntensity = 2.4f;

    const vec4 ground = color::hex(0x6d7366, 1.0f);
    const vec4 wall = color::hex(0xb3a58c, 1.0f);
    const vec4 stone = color::hex(0x8f8a80, 1.0f);
    const vec4 crate = color::hex(0x9a6b3f, 1.0f);

    // 32 x 32 m yard with an outer wall.
    addBlock({0.0f, -0.5f, 0.0f}, {32.0f, 1.0f, 32.0f}, ground);
    addBlock({0.0f, 1.0f, -16.0f}, {32.0f, 2.0f, 0.4f}, wall);
    addBlock({0.0f, 1.0f, 16.0f}, {32.0f, 2.0f, 0.4f}, wall);
    addBlock({-16.0f, 1.0f, 0.0f}, {0.4f, 2.0f, 32.0f}, wall);
    addBlock({16.0f, 1.0f, 0.0f}, {0.4f, 2.0f, 32.0f}, wall);

    // Maze walls: two long east-west walls with openings at alternating ends, and a few stubs.
    addBlock({-3.0f, 1.0f, 6.0f}, {26.0f, 2.0f, 0.4f}, wall);  // opening on the east end
    addBlock({3.0f, 1.0f, -4.0f}, {26.0f, 2.0f, 0.4f}, wall);  // opening on the west end
    addBlock({-6.0f, 1.0f, 1.0f}, {0.4f, 2.0f, 4.0f}, wall);
    addBlock({5.0f, 1.0f, 1.0f}, {0.4f, 2.0f, 4.0f}, wall);
    addBlock({0.0f, 1.0f, 11.0f}, {0.4f, 2.0f, 6.0f}, wall);

    // A raised deck in the north part, reached by a ramp from the west and stairs from the east.
    const float top = 1.5f;
    addBlock({0.0f, top * 0.5f, -10.0f}, {8.0f, top, 5.0f}, stone);
    const float angle = math::radians(18.0f);
    const float run = top / std::tan(angle);
    const float length = top / std::sin(angle);
    const vec3 slopeNormal{-std::sin(angle), std::cos(angle), 0.0f};
    addBlock(vec3(-4.0f - run * 0.5f, top * 0.5f, -10.0f) - slopeNormal * 0.15f, {length, 0.3f, 3.0f}, stone,
             glm::angleAxis(angle, vec3(0.0f, 0.0f, 1.0f)));
    for (int i = 0; i < 6; ++i) {
        const float h = top - 0.25f * static_cast<float>(i + 1);
        addBlock({4.0f + 0.45f * static_cast<float>(i) + 0.225f, h * 0.5f, -10.0f}, {0.45f, h, 3.0f}, stone);
    }

    // Crates to walk around.
    const vec3 crates[] = {{-10.0f, 0.5f, 10.0f}, {-9.0f, 0.5f, 12.5f}, {9.0f, 0.5f, 11.0f}, {-11.0f, 0.5f, -1.0f},
                           {10.5f, 0.5f, 1.5f},   {-2.0f, 0.5f, -12.5f}, {12.0f, 0.5f, -12.0f}};
    for (const vec3& c : crates) addBlock(c, vec3(1.0f), crate, glm::angleAxis(c.x * 0.37f, vec3(0.0f, 1.0f, 0.0f)));

    NavMeshSettings settings;
    settings.agentRadius = 0.35f;
    settings.agentHeight = 1.7f;
    settings.maxClimb = 0.35f;
    settings.cellSize = 0.15f;
    if (!navigation().build(settings)) SD_WARN("NavScene: navmesh build failed");
    navigation().setSeed(42);
    navigation().setDebugDraw(true); // F2 hides it

    const vec4 blue = color::hex(0x4f8fd0, 1.0f);
    const vec3 starts[] = {{-12.0f, 0.0f, 12.0f}, {12.0f, 0.0f, 12.0f}, {-12.0f, 0.0f, -12.0f}, {12.0f, 0.0f, -8.0f},
                           {0.0f, 0.0f, 2.0f},    {-8.0f, 0.0f, -1.0f}};
    for (const vec3& p : starts) m_wanderers.push_back(addAgent(p, blue, 2.5f));
    m_follower = addAgent({-3.0f, 0.0f, 12.0f}, color::hex(0xe0883a, 1.0f), 4.5f);
    world().get<NavAgent>(m_follower).stoppingDistance = 2.0f; // keeps a little distance

    m_player = std::make_unique<CharacterController>(physics(), kStart);
    camera.position = kStart + vec3(0.0f, kEyeHeight, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
}

void NavScene::onExit() { app().window().setRelativeMouse(false); }

void NavScene::sendTo(const vec3& point) {
    auto target = navigation().nearestPoint(point);
    if (!target) return;
    m_marker = *target;
    m_hasMarker = true;
    for (Entity e : m_wanderers) navigation().setDestination(e, *target);
}

void NavScene::toggleBarrier() {
    const vec3 centre{-13.0f, 1.0f, -4.0f}, half{3.0f, 1.0f, 0.3f}; // closes the west opening
    if (m_barrierId) {
        navigation().removeObstacle(m_barrierId);
        m_barrierId = 0;
        world().destroy(m_barrier);
        m_barrier = kNullEntity;
        return;
    }
    m_barrierId = navigation().addBoxObstacle(centre, half);
    // Drawn only: the obstacle is a navmesh carve, not a physics body.
    m_barrier = world().create(Transform{centre, quat(1, 0, 0, 0), half * 2.0f}, "Barrier");
    world().add<MeshRenderer>(m_barrier, m_cube, Material{color::hex(0xc84a3c, 0.85f)});
}

void NavScene::fixedUpdate(float dt) {
    Input& in = app().input();
    const vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
    const vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    vec3 wish = right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
    if (glm::dot(wish, wish) > 0.0f) wish = glm::normalize(wish) * (in.held(SDL_SCANCODE_LSHIFT) ? 6.5f : 4.0f);
    m_player->fixedUpdate(wish, in.pressedSinceLastStep(SDL_SCANCODE_SPACE), dt);

    if (m_sendQueued || in.pressedSinceLastStep(SDL_SCANCODE_G)) {
        const RayHit hit = physics().raycast(Ray{camera.position, camera.forward()}, 100.0f);
        if (hit) sendTo(hit.point);
    }
    m_sendQueued = false;

    // Wanderers that are done pick a new random spot nearby.
    for (Entity e : m_wanderers) {
        if (!navigation().arrived(e)) continue;
        if (auto p = navigation().randomPoint(world().get<Transform>(e).position, 10.0f)) navigation().setDestination(e, *p);
    }
    // The follower re-targets the player a few times a second and keeps its distance.
    m_followTimer -= dt;
    if (m_followTimer <= 0.0f) {
        m_followTimer = 0.25f;
        const vec3 feet = m_player->feet();
        if (glm::distance(world().get<Transform>(m_follower).position, feet) > 3.0f) navigation().setDestination(m_follower, feet);
    }
}

void NavScene::update(float dt) {
    (void)dt;
    Input& in = app().input();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) {
        app().setScene(makeShowcase());
        return;
    }
    if (in.pressed(SDL_SCANCODE_F2)) navigation().setDebugDraw(!navigation().debugDraw());
    if (in.pressed(SDL_SCANCODE_B)) toggleBarrier();
    if (in.pressed(MouseButton::Left)) m_sendQueued = true;
    if (!app().window().relativeMouse()) app().window().setRelativeMouse(true);
    const vec2 d = in.mouseDelta();
    m_yaw -= d.x * 0.0022f;
    m_pitch = math::clamp(m_pitch - d.y * 0.0022f, -1.45f, 1.45f);
}

void NavScene::render(Renderer& renderer, float alpha) {
    camera.position = m_player->interpolatedFeet(alpha) + vec3(0.0f, kEyeHeight, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
    Scene::render(renderer, alpha);
    if (m_hasMarker) {
        const vec4 c = color::hex(0x7dff9a, 1.0f);
        const vec3 p = m_marker + vec3(0.0f, 0.05f, 0.0f);
        const DebugLine lines[] = {{p - vec3(0.4f, 0, 0), p + vec3(0.4f, 0, 0), c},
                                   {p - vec3(0, 0, 0.4f), p + vec3(0, 0, 0.4f), c},
                                   {p, p + vec3(0, 1.0f, 0), c}};
        renderer.drawLines(lines);
    }
}

void NavScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    const vec2 centre = size * 0.5f;
    ov.rect(centre - vec2(3.0f), vec2(6.0f), {0, 0, 0, 0.5f});
    ov.rect(centre - vec2(2.0f), vec2(4.0f), {1, 1, 1, 0.8f});

    char buf[128];
    std::snprintf(buf, sizeof(buf), "Navmesh %zu tiles, %zu polys (%.1f ms)  Agents %zu  Obstacles %zu",
                  navigation().tileCount(), navigation().polygonCount(), static_cast<double>(navigation().lastBuildMs()),
                  navigation().agentCount(), navigation().obstacleCount());
    const vec2 bs = ov.measureText(buf, 2.0f);
    ov.rect({size.x - bs.x - 20.0f, 6.0f}, {bs.x + 16.0f, bs.y + 12.0f}, {0, 0, 0, 0.45f});
    ov.text({size.x - bs.x - 12.0f, 12.0f}, buf, color::hex(0x9fd3ff, 1.0f), 2.0f);

    const char* help = "WASD walk  Mouse look  LMB/G send agents to crosshair  B barrier  F2 navmesh  1 showcase";
    const vec2 ts = ov.measureText(help, 2.0f);
    ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
}

} // namespace sd::sandbox
