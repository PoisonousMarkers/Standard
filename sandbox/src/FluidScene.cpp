#include "FluidScene.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sd::sandbox {

namespace {
constexpr float kEyeHeight = 1.6f;
constexpr size_t kMaxThrown = 24;

// The pool: sunk into the floor, 10 x 8 m and 1.2 m deep, its water just under the rim.
const vec3 kPoolCentre{-8.0f, 0.0f, -1.0f};
const vec2 kPoolSize{10.0f, 8.0f};
constexpr float kPoolDepth = 1.2f;
constexpr float kPoolSurface = -0.12f;

// The tank: inner 6 x 3 m, walls 1.7 m, glass towards the visitor.
const vec3 kTankCentre{6.0f, 0.0f, -1.0f};
const vec2 kTankSize{6.0f, 3.0f};
constexpr float kTankWall = 1.7f;

const vec4 kStone = color::hex(0xc9bb9c, 1.0f);
const vec4 kDarkStone = color::hex(0x8d8371, 1.0f);
const vec4 kWood = color::hex(0xb98450, 1.0f);

// What the right mouse button throws.
const char* const kThrowPresets[] = {"water", "honey", "slime", "milk", "oil"};
constexpr int kThrowPresetCount = static_cast<int>(sizeof(kThrowPresets) / sizeof(kThrowPresets[0]));
} // namespace

Entity FluidScene::addStatic(const char* name, const vec3& centre, const vec3& size, const vec4& tint, const quat& rotation) {
    Entity e = world().create(Transform{centre, rotation, size}, name);
    Material m{tint};
    m.roughness = 0.8f;
    world().add<MeshRenderer>(e, m_cube, m);
    world().add<RigidBody>(e, RigidBody::fixed());
    world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    return e;
}

Entity FluidScene::addCrate(const vec3& centre, float size, float density, const vec4& tint) {
    Entity e = world().create(Transform{centre, quat(1, 0, 0, 0), vec3(size)}, "Crate");
    world().add<MeshRenderer>(e, m_cube, Material{tint});
    world().add<RigidBody>(e, RigidBody::dynamic(density * size * size * size));
    world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    return e;
}

Entity FluidScene::addBall(const vec3& centre, float radius, float density, const vec4& tint) {
    Entity e = world().create(Transform{centre, quat(1, 0, 0, 0), vec3(radius * 2.0f)}, "Ball");
    Material m{tint};
    m.roughness = 0.35f;
    world().add<MeshRenderer>(e, m_sphere, m);
    world().add<RigidBody>(e, RigidBody::dynamic(density * 4.18879f * radius * radius * radius));
    world().add<CollisionShape>(e, CollisionShape::sphere(0.5f));
    return e;
}

void FluidScene::buildPool() {
    const vec3 c = kPoolCentre;
    const vec2 half = kPoolSize * 0.5f;
    // The floor is four slabs around the pool's hole, and the pool's bed.
    const float slab = kPoolDepth + 0.4f, far = 30.0f;
    const vec4 floorTint = color::hex(0x8a7f6c, 1.0f);
    const float x0 = c.x - half.x, x1 = c.x + half.x, z0 = c.z - half.y, z1 = c.z + half.y;
    Entity slabs[4] = {
        addStatic("Floor", {(x0 - far) * 0.5f, -slab * 0.5f, 0.0f}, {x0 + far, slab, 2.0f * far}, floorTint),
        addStatic("Floor", {(x1 + far) * 0.5f, -slab * 0.5f, 0.0f}, {far - x1, slab, 2.0f * far}, floorTint),
        addStatic("Floor", {c.x, -slab * 0.5f, (z1 + far) * 0.5f}, {kPoolSize.x, slab, far - z1}, floorTint),
        addStatic("Floor", {c.x, -slab * 0.5f, (z0 - far) * 0.5f}, {kPoolSize.x, slab, z0 + far}, floorTint),
    };
    for (Entity e : slabs) world().get<MeshRenderer>(e).material.macroVariation = 0.6f;
    addStatic("Pool Bed", {c.x, -kPoolDepth - 0.2f, c.z}, {kPoolSize.x, 0.4f, kPoolSize.y}, color::hex(0x9fb8b8, 1.0f));
    // A light rim around it.
    const float rim = 0.35f, lip = 0.06f;
    const vec4 rimTint = color::hex(0xe2dccb, 1.0f);
    addStatic("Pool Rim", {c.x, lip * 0.5f, z0 - rim * 0.5f}, {kPoolSize.x + 2.0f * rim, lip, rim}, rimTint);
    addStatic("Pool Rim", {c.x, lip * 0.5f, z1 + rim * 0.5f}, {kPoolSize.x + 2.0f * rim, lip, rim}, rimTint);
    addStatic("Pool Rim", {x0 - rim * 0.5f, lip * 0.5f, c.z}, {rim, lip, kPoolSize.y}, rimTint);
    addStatic("Pool Rim", {x1 + rim * 0.5f, lip * 0.5f, c.z}, {rim, lip, kPoolSize.y}, rimTint);
    // A tiled bed, so the depth of the water shows.
    for (int z = 0; z < 8; ++z)
        for (int x = 0; x < 10; ++x) {
            if ((x + z) % 2) continue;
            Entity tile = world().create(Transform{{x0 + 0.5f + static_cast<float>(x), -kPoolDepth + 0.01f, z0 + 0.5f + static_cast<float>(z)},
                                                   quat(1, 0, 0, 0), {1.0f, 0.02f, 1.0f}}, "Pool Tile");
            world().add<MeshRenderer>(tile, m_cube, Material{color::hex(0x3f7f95, 1.0f)});
        }
    // Steps down into it, to wade in.
    for (int i = 0; i < 3; ++i) {
        const float top = -0.3f * static_cast<float>(i + 1);
        const float h = kPoolDepth + top;
        addStatic("Pool Step", {x1 - 0.3f - 0.6f * static_cast<float>(i), -kPoolDepth + h * 0.5f, z1 - 1.0f}, {0.6f, h, 2.0f}, kStone);
    }

    m_pool = world().create(Transform{{c.x, kPoolSurface, c.z}}, "Pool");
    WaterVolume water;
    water.size = kPoolSize;
    water.depth = kPoolDepth + kPoolSurface;
    water.waveHeight = 0.03f;
    water.waveLength = 2.6f;
    water.windAngle = 25.0f;
    water.rippleCell = 0.08f;
    water.look.color = color::hex(0x2a9fc0);
    water.look.tintDistance = 1.6f;
    world().add<WaterVolume>(m_pool, water);

    // Things to float: wood rides high, the red ball higher, the dark block goes down.
    addCrate({c.x - 1.0f, 0.6f, c.z + 1.4f}, 0.7f, 450.0f, kWood);
    addCrate({c.x + 1.8f, 0.9f, c.z - 0.8f}, 0.5f, 600.0f, color::hex(0xa87545, 1.0f));
    addCrate({c.x - 2.6f, 0.5f, c.z - 1.6f}, 0.9f, 300.0f, color::hex(0xc9995f, 1.0f));
    addBall({c.x + 1.0f, 0.7f, c.z + 2.4f}, 0.35f, 180.0f, color::hex(0xd0483f, 1.0f));
    addBall({c.x + 0.2f, 1.2f, c.z + 0.2f}, 0.25f, 700.0f, color::hex(0xe9c84a, 1.0f));
    addCrate({c.x + 3.0f, 0.6f, c.z + 1.6f}, 0.5f, 2400.0f, color::hex(0x4a4d52, 1.0f));
}

void FluidScene::buildTank() {
    const vec3 c = kTankCentre;
    const float t = 0.3f;
    const vec2 half = kTankSize * 0.5f;
    addStatic("Tank Wall", {c.x, kTankWall * 0.5f, c.z - half.y - t * 0.5f}, {kTankSize.x + 2.0f * t, kTankWall, t}, kStone);
    addStatic("Tank Wall", {c.x - half.x - t * 0.5f, kTankWall * 0.5f, c.z}, {t, kTankWall, kTankSize.y}, kStone);
    addStatic("Tank Wall", {c.x + half.x + t * 0.5f, kTankWall * 0.5f, c.z}, {t, kTankWall, kTankSize.y}, kStone);
    // Glass towards the visitor: the liquid shows through it.
    Entity glass = addStatic("Tank Glass", {c.x, kTankWall * 0.5f, c.z + half.y + 0.05f}, {kTankSize.x + 2.0f * t, kTankWall, 0.1f}, kStone);
    Material glassMaterial{vec4(0.75f, 0.9f, 0.95f, 0.14f)};
    glassMaterial.roughness = 0.05f;
    world().get<MeshRenderer>(glass).material = glassMaterial;
    // Things in the water's way.
    addStatic("Tank Pillar", {c.x - 0.2f, 0.6f, c.z - 0.7f}, {0.4f, 1.2f, 0.4f}, kDarkStone);
    addStatic("Tank Pillar", {c.x + 0.9f, 0.6f, c.z + 0.7f}, {0.4f, 1.2f, 0.4f}, kDarkStone);
    addStatic("Tank Ramp", {c.x + 2.2f, 0.12f, c.z}, {1.4f, 0.3f, kTankSize.y}, kDarkStone, glm::angleAxis(math::radians(14.0f), vec3(0.0f, 0.0f, 1.0f)));
    addCrate({c.x + 0.4f, 0.2f, c.z - 0.2f}, 0.38f, 350.0f, kWood);
    addCrate({c.x + 1.5f, 0.2f, c.z - 0.9f}, 0.32f, 500.0f, color::hex(0xa87545, 1.0f));
    addBall({c.x + 0.2f, 0.2f, c.z + 0.9f}, 0.2f, 250.0f, color::hex(0xd0483f, 1.0f));

    m_tankWater = world().create(Transform{{c.x, 0.0f, c.z}}, "Tank Water");
    Fluid water = Fluid::preset("water");
    water.maxParticles = 9000;
    // The wall of water at the left end; releaseDam() puts it back.
    water.fillSize = {1.5f, 1.35f, kTankSize.y - 0.1f};
    water.fillOffset = {-half.x + 0.8f, 0.72f, 0.0f};
    world().add<Fluid>(m_tankWater, water);
}

void FluidScene::buildStream() {
    // A channel from a block at the back down to the rim of the pool.
    const float z = -3.0f;
    const float highX = 2.2f, lowX = kPoolCentre.x + kPoolSize.x * 0.5f - 0.25f;
    const float highY = 1.7f, lowY = 0.16f;
    const float run = highX - lowX, drop = highY - lowY;
    const float length = std::sqrt(run * run + drop * drop);
    const float angle = std::atan2(drop, run);
    const quat tilt = glm::angleAxis(angle, vec3(0.0f, 0.0f, 1.0f));
    const vec3 mid{(highX + lowX) * 0.5f, (highY + lowY) * 0.5f, z};
    const vec3 up = tilt * vec3(0.0f, 1.0f, 0.0f);
    addStatic("Channel", mid - up * 0.08f, {length, 0.16f, 1.0f}, kDarkStone, tilt);
    addStatic("Channel Side", mid + up * 0.12f + vec3(0.0f, 0.0f, 0.56f), {length, 0.56f, 0.12f}, kStone, tilt);
    addStatic("Channel Side", mid + up * 0.12f - vec3(0.0f, 0.0f, 0.56f), {length, 0.56f, 0.12f}, kStone, tilt);
    // The block it comes out of, with a basin on top.
    addStatic("Spring", {highX + 0.9f, highY * 0.5f - 0.05f, z}, {1.8f, highY - 0.1f, 1.24f}, kStone);
    addStatic("Spring Back", {highX + 1.9f, highY + 0.4f, z}, {0.2f, 1.0f, 1.24f}, kStone);
    addStatic("Spring Side", {highX + 0.9f, highY + 0.2f, z + 0.56f}, {1.8f, 0.6f, 0.12f}, kStone);
    addStatic("Spring Side", {highX + 0.9f, highY + 0.2f, z - 0.56f}, {1.8f, 0.6f, 0.12f}, kStone);
    // Stones in the channel break the stream up.
    addStatic("Channel Stone", mid + up * 0.1f + vec3(0.9f, 0.1f, 0.2f), {0.3f, 0.25f, 0.3f}, kStone, tilt * glm::angleAxis(0.6f, vec3(0, 1, 0)));
    addStatic("Channel Stone", mid + up * 0.1f + vec3(-1.1f, -0.25f, -0.22f), {0.28f, 0.22f, 0.34f}, kStone, tilt * glm::angleAxis(-0.4f, vec3(0, 1, 0)));

    m_stream = world().create(Transform{{0.0f, 0.0f, 0.0f}}, "Stream");
    Fluid water = Fluid::preset("water");
    water.maxParticles = 4000;
    water.lifetime = 14.0f;  // what misses the pool does not pile up on the floor
    water.allowSleep = false;
    world().add<Fluid>(m_stream, water);

    Entity pipe = world().create(Transform{{highX + 1.4f, highY + 0.75f, z}}, "Pipe");
    FluidEmitter emitter;
    emitter.fluid = m_stream;
    emitter.radius = 0.2f;
    emitter.speed = 2.0f;
    emitter.direction = {-0.5f, -1.0f, 0.0f};
    world().add<FluidEmitter>(pipe, emitter);
    Entity spout = world().create(Transform{{highX + 1.62f, highY + 0.8f, z}, quat(1, 0, 0, 0), {0.5f, 0.36f, 0.36f}}, "Spout");
    world().add<MeshRenderer>(spout, m_cube, Material{color::hex(0x5b6168, 1.0f)});
}

void FluidScene::buildCrucible() {
    const vec3 c{5.5f, 0.0f, -8.0f};
    const vec4 iron = color::hex(0x3a3836, 1.0f);
    const float inner = 2.2f, wall = 0.9f, t = 0.25f;
    addStatic("Crucible Wall", {c.x, wall * 0.5f, c.z - inner * 0.5f - t * 0.5f}, {inner + 2.0f * t, wall, t}, iron);
    addStatic("Crucible Wall", {c.x, wall * 0.5f, c.z + inner * 0.5f + t * 0.5f}, {inner + 2.0f * t, wall, t}, iron);
    addStatic("Crucible Wall", {c.x - inner * 0.5f - t * 0.5f, wall * 0.5f, c.z}, {t, wall, inner}, iron);
    addStatic("Crucible Wall", {c.x + inner * 0.5f + t * 0.5f, wall * 0.5f, c.z}, {t, wall, inner}, iron);
    addStatic("Crucible Rock", {c.x - 0.3f, 0.2f, c.z + 0.2f}, {0.6f, 0.5f, 0.5f}, kDarkStone, glm::angleAxis(0.5f, glm::normalize(vec3(0.3f, 1.0f, 0.2f))));
    // A chute it runs down.
    const quat tilt = glm::angleAxis(math::radians(24.0f), vec3(0.0f, 0.0f, 1.0f));
    addStatic("Chute", {c.x + 1.75f, 1.55f, c.z}, {2.4f, 0.14f, 0.8f}, iron, tilt);
    addStatic("Chute Side", {c.x + 1.75f, 1.72f, c.z + 0.44f}, {2.4f, 0.4f, 0.1f}, iron, tilt);
    addStatic("Chute Side", {c.x + 1.75f, 1.72f, c.z - 0.44f}, {2.4f, 0.4f, 0.1f}, iron, tilt);
    addStatic("Chute Post", {c.x + 2.9f, 1.05f, c.z}, {0.3f, 2.1f, 0.8f}, iron);

    m_lava = world().create(Transform{{c.x, 0.0f, c.z}}, "Lava");
    Fluid lava = Fluid::preset("lava");
    lava.maxParticles = 3200;
    lava.fillSize = {inner - 0.1f, 0.3f, inner - 0.1f};
    lava.fillOffset = {0.0f, 0.2f, 0.0f};
    world().add<Fluid>(m_lava, lava);

    Entity tap = world().create(Transform{{c.x + 2.45f, 2.75f, c.z}}, "Lava Tap");
    FluidEmitter emitter;
    emitter.fluid = m_lava;
    emitter.radius = 0.2f;
    emitter.speed = 1.2f;
    world().add<FluidEmitter>(tap, emitter);

    // The lava lights its surroundings.
    Entity glow = world().create(Transform{{c.x, 1.3f, c.z}}, "Lava Glow");
    PointLightComponent light;
    light.color = color::hex(0xff7a2a);
    light.intensity = 5.0f;
    light.radius = 9.0f;
    light.castShadows = false;
    world().add<PointLightComponent>(glow, light);
}

void FluidScene::onEnter() {
    auto& r = app().renderer();
    m_cube = r.createMesh(primitives::cube());
    m_sphere = r.createMesh(primitives::sphere(0.5f, 24, 12));

    environment.sun = true;
    environment.sky = true;
    environment.sunDirection = glm::normalize(vec3(0.55f, -0.62f, 0.38f));
    environment.sunIntensity = 3.6f;
    environment.sunColor = color::hex(0xffedd2);
    environment.ambient = color::hex(0x6f86a8);
    environment.ambientIntensity = 0.4f;
    environment.clearColor = color::hex(0x9fc0e4);

    addStatic("Back Wall", {0.0f, 2.0f, -12.5f}, {40.0f, 4.0f, 0.6f}, kStone);

    buildPool();
    buildTank();
    buildStream();
    buildCrucible();

    // SD_FLUID_VIEW picks where you start (screenshots and the render test): 0 where
    // a visitor starts, 1 the pool, 2 the tank, 3 the stream, 4 the lava, 5 the whole
    // courtyard from above.
    struct View {
        vec3 feet;
        float yaw, pitch;
        float lift = 0.0f; // metres the eye is raised by (a vantage point, for pictures)
    };
    const View views[] = {{{-0.4f, 0.0f, 7.0f}, 0.12f, -0.24f},
                          {{-1.8f, 0.0f, 4.4f}, 0.85f, -0.42f},
                          {{6.2f, 0.0f, 3.6f}, 0.0f, -0.2f},
                          {{1.0f, 0.0f, 1.2f}, 0.25f, -0.5f, 2.2f},
                          {{4.4f, 0.0f, -4.4f}, -0.3f, -0.22f},
                          {{1.5f, 0.0f, 8.5f}, 0.3f, -0.42f, 3.4f}};
    int view = 0;
    if (const char* v = SDL_getenv("SD_FLUID_VIEW")) view = math::clamp(std::atoi(v), 0, 5);
    m_yaw = views[view].yaw;
    m_pitch = views[view].pitch;
    m_lift = views[view].lift;
    m_player = std::make_unique<CharacterController>(physics(), views[view].feet);
    camera.position = views[view].feet + vec3(0.0f, kEyeHeight + m_lift, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
}

void FluidScene::onExit() { app().window().setRelativeMouse(false); }

void FluidScene::releaseDam() {
    if (!world().valid(m_tankWater)) return;
    const Fluid& water = world().get<Fluid>(m_tankWater);
    fluids().clear(m_tankWater);
    fluids().spawnBox(m_tankWater, AABB::fromCenterHalf(kTankCentre + water.fillOffset, water.fillSize * 0.5f));
}

void FluidScene::throwCrate() {
    const vec3 dir = camera.forward();
    Entity e = addCrate(camera.position + dir * 0.8f, 0.4f, 500.0f, kWood);
    physics().setLinearVelocity(e, dir * 9.0f + m_player->velocity());
    m_thrown.push_back(e);
    if (m_thrown.size() > kMaxThrown) {
        world().destroy(m_thrown.front());
        m_thrown.erase(m_thrown.begin());
    }
}

void FluidScene::throwLiquid() {
    if (m_thrownLiquids.empty()) m_thrownLiquids.assign(static_cast<size_t>(kThrowPresetCount), kNullEntity);
    Entity& liquid = m_thrownLiquids[static_cast<size_t>(m_preset)];
    if (!world().valid(liquid)) {
        liquid = world().create(Transform{}, kThrowPresets[m_preset]);
        Fluid f = Fluid::preset(kThrowPresets[m_preset]);
        f.maxParticles = 2500;
        f.lifetime = 40.0f;
        world().add<Fluid>(liquid, f);
        fluids().sync();
    }
    const vec3 dir = camera.forward();
    fluids().spawnSphere(liquid, camera.position + dir * 1.0f, 0.32f, dir * 7.0f + m_player->velocity());
}

void FluidScene::fixedUpdate(float dt) {
    Input& in = app().input();
    const vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
    const vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    vec3 wish = right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
    // Wading is slower than walking.
    const vec3 feet = m_player->feet();
    const float wade = fluids().waterDepth(feet + vec3(0.0f, 0.05f, 0.0f));
    const float pace = (in.held(SDL_SCANCODE_LSHIFT) ? 7.5f : 4.0f) * (wade > 0.3f ? 0.6f : 1.0f);
    if (glm::dot(wish, wish) > 0.0f) wish = glm::normalize(wish) * pace;
    m_player->fixedUpdate(wish, in.pressedSinceLastStep(SDL_SCANCODE_SPACE), dt);

    // The player is not a physics body: a capsule of our own keeps the liquids out of
    // them, and their legs leave rings in the pool.
    std::vector<FluidCollider>& colliders = fluids().colliders();
    colliders.clear();
    FluidCollider body = FluidCollider::capsule(feet + vec3(0.0f, 0.9f, 0.0f), quat(1, 0, 0, 0), 0.35f, 0.55f);
    body.linearVelocity = m_player->velocity();
    colliders.push_back(body);
    const float speed = glm::length(vec2(body.linearVelocity.x, body.linearVelocity.z));
    if (wade > 0.0f && wade < 1.5f && speed > 0.5f) fluids().splash(feet, 0.012f * std::min(speed, 6.0f), 0.45f);
}

void FluidScene::update(float dt) {
    (void)dt;
    Input& in = app().input();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) {
        app().setScene(makeShowcase());
        return;
    }
    if (in.pressed(SDL_SCANCODE_F2)) fluids().setDebugDraw(!fluids().debugDraw());
    if (in.pressed(SDL_SCANCODE_G)) releaseDam();
    if (in.pressed(SDL_SCANCODE_Q)) m_preset = (m_preset + 1) % kThrowPresetCount;
    if (in.pressed(MouseButton::Left)) throwCrate();
    if (in.pressed(MouseButton::Right)) throwLiquid();
    if (in.pressed(SDL_SCANCODE_E)) {
        // A splash where you look: on the pool, or a push into the particle liquids.
        const Ray ray{camera.position, camera.forward()};
        const float surface = kPoolSurface;
        if (ray.direction.y < -0.02f) {
            const float t = (surface - ray.origin.y) / ray.direction.y;
            const vec3 p = ray.origin + ray.direction * t;
            if (t > 0.0f && t < 40.0f && fluids().sampleWater(p)) fluids().splash(p, 0.25f, 0.6f);
        }
        const RayHit hit = physics().raycast(ray, 30.0f);
        if (hit) fluids().addBlast(hit.point, 1.6f, 6.0f);
    }
    if (!app().window().relativeMouse()) app().window().setRelativeMouse(true);
    const vec2 d = in.mouseDelta();
    m_yaw -= d.x * 0.0022f;
    m_pitch = math::clamp(m_pitch - d.y * 0.0022f, -1.45f, 1.45f);
}

void FluidScene::render(Renderer& renderer, float alpha) {
    camera.position = m_player->interpolatedFeet(alpha) + vec3(0.0f, kEyeHeight + m_lift, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
    Scene::render(renderer, alpha);
}

void FluidScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    const vec2 centre = size * 0.5f;
    ov.rect(centre - vec2(3.0f), vec2(6.0f), {0, 0, 0, 0.5f});
    ov.rect(centre - vec2(2.0f), vec2(4.0f), {1, 1, 1, 0.8f});

    char buf[160];
    // A --frames run is compared with a golden image: leave the measured time out there.
    if (app().config().maxFrames > 0)
        std::snprintf(buf, sizeof(buf), "Particles %zu  Floating %zu  Right mouse: %s", fluids().totalParticles(), fluids().floatingBodies(),
                      kThrowPresets[m_preset]);
    else
        std::snprintf(buf, sizeof(buf), "Particles %zu  Fluid step %.1f ms  Floating %zu  Right mouse: %s", fluids().totalParticles(),
                      static_cast<double>(fluids().lastStepMs()), fluids().floatingBodies(), kThrowPresets[m_preset]);
    const vec2 bs = ov.measureText(buf, 2.0f);
    ov.rect({size.x - bs.x - 20.0f, 6.0f}, {bs.x + 16.0f, bs.y + 12.0f}, {0, 0, 0, 0.45f});
    ov.text({size.x - bs.x - 12.0f, 12.0f}, buf, color::hex(0x9fd3ff, 1.0f), 2.0f);

    const char* help = "WASD walk  Shift run  Space jump  LMB crate  RMB liquid  Q next liquid  E splash  G dam  F2 debug  1 showcase";
    const vec2 ts = ov.measureText(help, 2.0f);
    ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
}

} // namespace sd::sandbox
