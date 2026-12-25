// Fluids: the particle solver, its colliders, water volumes, and the FluidSystem that
// ties them to a scene and its physics. No GPU or window needed.
#include <doctest/doctest.h>
#include "app/Scene.h"
#include "core/Jobs.h"
#include "fluid/Fluid.h"
#include "fluid/FluidCollision.h"
#include "fluid/FluidSolver.h"
#include "fluid/FluidSystem.h"
#include "fluid/Water.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include "scripting/ScriptEngine.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace sd;

namespace {

constexpr float kDt = 1.0f / 60.0f;

float maxSpeed(const FluidSolver& s) {
    float m = 0.0f;
    for (const vec3& v : s.velocities()) m = std::max(m, glm::length(v));
    return m;
}

bool allFinite(const FluidSolver& s) {
    for (const vec3& p : s.positions())
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    return true;
}

// Share of the particles inside the box.
float shareInside(const FluidSolver& s, const AABB& box) {
    size_t n = 0;
    for (const vec3& p : s.positions()) n += box.contains(p) ? 1 : 0;
    return s.empty() ? 0.0f : static_cast<float>(n) / static_cast<float>(s.count());
}

void run(Scene& scene, int steps) {
    for (int i = 0; i < steps; ++i) {
        scene.fluids().step(kDt);
        scene.physics().step(kDt);
    }
}

// Static box with its top face at y = 0.
Entity addFloor(World& w, float halfSize = 20.0f) {
    Entity e = w.create(Transform{{0.0f, -0.5f, 0.0f}}, "Floor");
    w.add<RigidBody>(e, RigidBody::fixed());
    w.add<CollisionShape>(e, CollisionShape::box({halfSize, 0.5f, halfSize}));
    return e;
}

Entity addBox(World& w, const vec3& centre, const vec3& half, const RigidBody& rb) {
    Entity e = w.create(Transform{centre}, "Box");
    w.add<RigidBody>(e, rb);
    w.add<CollisionShape>(e, CollisionShape::box(half));
    return e;
}

// A Fluid entity at the origin, kept in a box of the given inner size standing on y = 0.
Entity addContainedFluid(World& w, const vec3& boundsSize, const vec3& fillSize, const vec3& fillCentre, Fluid fluid = {}) {
    Entity e = w.create(Transform{}, "Fluid");
    fluid.boundsSize = boundsSize;
    fluid.boundsOffset = {0.0f, boundsSize.y * 0.5f, 0.0f};
    fluid.fillSize = fillSize;
    fluid.fillOffset = fillCentre;
    w.add<Fluid>(e, fluid);
    return e;
}

} // namespace

// ---------------------------------------------------------------------------------------
// Colliders
// ---------------------------------------------------------------------------------------

TEST_CASE("fluid colliders: signed distance and normal of box, sphere and capsule") {
    float d = 0.0f;
    vec3 n;

    const FluidCollider box = FluidCollider::box({1.0f, 2.0f, 3.0f}, quat(1, 0, 0, 0), {0.5f, 1.0f, 2.0f});
    REQUIRE(box.distance({1.0f, 3.4f, 3.0f}, 1.0f, d, n));
    CHECK(d == doctest::Approx(0.4f));
    CHECK(n.y == doctest::Approx(1.0f));
    REQUIRE(box.distance({1.3f, 2.0f, 3.0f}, 1.0f, d, n)); // inside, nearest face +x
    CHECK(d == doctest::Approx(-0.2f));
    CHECK(n.x == doctest::Approx(1.0f));
    CHECK_FALSE(box.distance({1.0f, 5.0f, 3.0f}, 1.0f, d, n)); // too far to matter

    // Turned 90 degrees around Y its long side lies along X.
    const FluidCollider turned = FluidCollider::box({0.0f, 0.0f, 0.0f}, glm::angleAxis(math::radians(90.0f), vec3(0, 1, 0)), {0.5f, 1.0f, 2.0f});
    REQUIRE(turned.distance({2.3f, 0.0f, 0.0f}, 1.0f, d, n));
    CHECK(d == doctest::Approx(0.3f).epsilon(0.01));
    CHECK(std::abs(n.x) == doctest::Approx(1.0f).epsilon(0.01));
    CHECK(turned.bounds.max.x == doctest::Approx(2.0f).epsilon(0.01));

    const FluidCollider ball = FluidCollider::sphere({0.0f, 1.0f, 0.0f}, 0.5f);
    REQUIRE(ball.distance({0.0f, 1.8f, 0.0f}, 1.0f, d, n));
    CHECK(d == doctest::Approx(0.3f));
    CHECK(n.y == doctest::Approx(1.0f));
    REQUIRE(ball.distance({0.2f, 1.0f, 0.0f}, 1.0f, d, n));
    CHECK(d == doctest::Approx(-0.3f));

    const FluidCollider pill = FluidCollider::capsule({0.0f, 0.0f, 0.0f}, quat(1, 0, 0, 0), 0.25f, 0.5f);
    REQUIRE(pill.distance({0.5f, 0.3f, 0.0f}, 1.0f, d, n)); // beside the cylinder part
    CHECK(d == doctest::Approx(0.25f));
    CHECK(n.x == doctest::Approx(1.0f));
    REQUIRE(pill.distance({0.0f, 1.0f, 0.0f}, 1.0f, d, n)); // above the top cap
    CHECK(d == doctest::Approx(0.25f));
    CHECK(n.y == doctest::Approx(1.0f));
}

TEST_CASE("fluid colliders: hull, triangle mesh and height field") {
    float d = 0.0f;
    vec3 n;

    // A unit cube as a hull (12 triangles).
    const MeshData cube = primitives::cube();
    std::vector<vec3> soup;
    for (u32 i : cube.indices) soup.push_back(cube.vertices[i].position);
    FluidCollider hull = FluidCollider::hull({0.0f, 0.0f, 0.0f}, quat(1, 0, 0, 0), FluidShapeData::hull(soup));
    REQUIRE(hull.distance({0.0f, 0.8f, 0.0f}, 1.0f, d, n));
    CHECK(d == doctest::Approx(0.3f).epsilon(0.01));
    CHECK(n.y == doctest::Approx(1.0f).epsilon(0.01));
    REQUIRE(hull.distance({0.0f, 0.0f, 0.4f}, 1.0f, d, n));
    CHECK(d == doctest::Approx(-0.1f).epsilon(0.02));

    // One big triangle pair as a mesh: a floor at y = 0.
    const std::vector<vec3> points = {{-5, 0, -5}, {5, 0, -5}, {5, 0, 5}, {-5, 0, 5}};
    const std::vector<u32> indices = {0, 2, 1, 0, 3, 2};
    FluidCollider mesh = FluidCollider::mesh({0.0f, 0.0f, 0.0f}, quat(1, 0, 0, 0), FluidShapeData::mesh(points, indices));
    REQUIRE(mesh.distance({1.0f, 0.2f, -2.0f}, 0.5f, d, n));
    CHECK(d == doctest::Approx(0.2f).epsilon(0.01));
    CHECK(std::abs(n.y) == doctest::Approx(1.0f).epsilon(0.01));
    CHECK_FALSE(mesh.distance({1.0f, 2.0f, -2.0f}, 0.5f, d, n));

    // A 5 x 5 height field, 1 m cells, a slope rising 0.5 m per metre along X.
    const int samples = 5;
    std::vector<float> heights(static_cast<size_t>(samples * samples));
    for (int z = 0; z < samples; ++z)
        for (int x = 0; x < samples; ++x) heights[static_cast<size_t>(z * samples + x)] = 0.5f * static_cast<float>(x);
    FluidCollider field = FluidCollider::heightField({0.0f, 0.0f, 0.0f}, FluidShapeData::heightField(heights, samples, vec2(1.0f)));
    REQUIRE(field.distance({2.0f, 1.5f, 2.0f}, 1.0f, d, n));
    CHECK(d > 0.3f);
    CHECK(d < 0.5f); // 0.5 above the slope, a little less along its normal
    CHECK(n.y > 0.8f);
    CHECK(n.x < -0.3f);
    REQUIRE(field.distance({2.0f, 0.8f, 2.0f}, 1.0f, d, n)); // under the ground
    CHECK(d < 0.0f);
}

// ---------------------------------------------------------------------------------------
// The solver
// ---------------------------------------------------------------------------------------

TEST_CASE("fluid solver: a column of water collapses, keeps its volume and comes to rest") {
    FluidSolver solver;
    solver.params.radius = 0.05f;
    const AABB tankBox{{-1.0f, 0.0f, -0.25f}, {1.0f, 3.0f, 0.25f}};
    FluidCollider tank = FluidCollider::container(tankBox);
    // 0.6 x 1.2 x 0.5 m of water at one end: 360 litres.
    const size_t n = solver.addBox(AABB{{-1.0f, 0.0f, -0.25f}, {-0.4f, 1.2f, 0.25f}});
    CHECK(n == solver.count());
    CHECK(n > 300);
    CHECK(n < 420);
    CHECK(solver.particleVolume() * static_cast<float>(n) == doctest::Approx(0.36f).epsilon(0.12));
    CHECK(solver.spacing() == doctest::Approx(0.1f));

    float topDuring = 0.0f, fastest = 0.0f;
    for (int i = 0; i < 480; ++i) {
        solver.step(kDt, {&tank, 1});
        if (i == 30) topDuring = solver.bounds().max.y;
        fastest = std::max(fastest, maxSpeed(solver));
        REQUIRE(allFinite(solver));
    }
    CHECK(solver.count() == n);              // nothing lost
    CHECK(shareInside(solver, AABB{tankBox.min - vec3(0.01f), tankBox.max + vec3(0.01f)}) == 1.0f);
    CHECK(topDuring < 1.2f);                 // it fell
    CHECK(fastest > 1.0f);                   // and ran along the floor
    CHECK(fastest < 12.0f);                  // without exploding
    // At rest: 0.36 m3 over a 2 x 0.5 m floor is 0.36 m deep.
    CHECK(solver.bounds().max.y == doctest::Approx(0.36f).epsilon(0.2));
    CHECK(solver.stats().avgDensity == doctest::Approx(1.0f).epsilon(0.06));
    CHECK(solver.stats().maxDensity < 1.1f);
    CHECK(maxSpeed(solver) < 0.4f);
    CHECK(solver.stats().neighbours > 10.0f);
}

TEST_CASE("fluid solver: the result does not depend on the worker threads") {
    auto simulate = [](JobSystem* jobs) {
        FluidSolver solver;
        solver.setJobSystem(jobs);
        const FluidCollider tank = FluidCollider::container(AABB{{-1.0f, 0.0f, -0.5f}, {1.0f, 3.0f, 0.5f}});
        const FluidCollider ball = FluidCollider::sphere({0.3f, 0.2f, 0.0f}, 0.3f);
        FluidCollider colliders[] = {tank, ball};
        solver.addBox(AABB{{-1.0f, 0.0f, -0.5f}, {-0.3f, 1.0f, 0.5f}});
        for (int i = 0; i < 90; ++i) solver.step(kDt, colliders);
        return std::vector<vec3>(solver.positions().begin(), solver.positions().end());
    };
    const std::vector<vec3> alone = simulate(nullptr);
    JobSystem jobs(3);
    const std::vector<vec3> shared = simulate(&jobs);
    REQUIRE(alone.size() == shared.size());
    REQUIRE(alone.size() > 500);
    bool same = true;
    for (size_t i = 0; i < alone.size(); ++i) same = same && alone[i] == shared[i];
    CHECK(same);
}

TEST_CASE("fluid solver: liquid stays out of every kind of collider") {
    const MeshData cube = primitives::cube();
    std::vector<vec3> soup;
    for (u32 i : cube.indices) soup.push_back(cube.vertices[i].position * 0.6f);
    const std::vector<vec3> quad = {{-0.4f, 0, -0.4f}, {0.4f, 0, -0.4f}, {0.4f, 0, 0.4f}, {-0.4f, 0, 0.4f}};
    const std::vector<u32> quadIndices = {0, 2, 1, 0, 3, 2};

    std::vector<FluidCollider> obstacles;
    obstacles.push_back(FluidCollider::box({0.0f, 0.3f, 0.0f}, glm::angleAxis(0.5f, vec3(0, 0, 1)), {0.3f, 0.2f, 0.3f}));
    obstacles.push_back(FluidCollider::sphere({0.0f, 0.35f, 0.0f}, 0.35f));
    obstacles.push_back(FluidCollider::capsule({0.0f, 0.3f, 0.0f}, glm::angleAxis(1.2f, vec3(1, 0, 0)), 0.2f, 0.3f));
    obstacles.push_back(FluidCollider::hull({0.0f, 0.3f, 0.0f}, glm::angleAxis(0.7f, vec3(0, 1, 0)), FluidShapeData::hull(soup)));
    const char* names[] = {"box", "sphere", "capsule", "hull"};

    for (size_t k = 0; k < obstacles.size(); ++k) {
        CAPTURE(names[k]);
        FluidSolver solver;
        FluidCollider colliders[] = {FluidCollider::container(AABB{{-0.7f, 0.0f, -0.7f}, {0.7f, 4.0f, 0.7f}}), obstacles[k]};
        solver.addBox(AABB{{-0.5f, 1.0f, -0.5f}, {0.5f, 1.6f, 0.5f}}); // falls onto the obstacle
        float deepest = 0.0f;
        for (int i = 0; i < 150; ++i) {
            solver.step(kDt, colliders);
            for (const vec3& p : solver.positions()) {
                float d = 0.0f;
                vec3 n;
                if (obstacles[k].distance(p, 0.0f, d, n)) deepest = std::min(deepest, d);
            }
        }
        REQUIRE(allFinite(solver));
        CHECK(deepest > -0.03f); // at most a fraction of a particle radius inside
        CHECK(maxSpeed(solver) < 8.0f);
    }

    // A one-sided sheet (a triangle mesh) holds what lands on it.
    {
        FluidSolver solver;
        FluidCollider colliders[] = {FluidCollider::container(AABB{{-0.4f, -2.0f, -0.4f}, {0.4f, 4.0f, 0.4f}}),
                                           FluidCollider::mesh({0.0f, 0.5f, 0.0f}, quat(1, 0, 0, 0), FluidShapeData::mesh(quad, quadIndices))};
        solver.addBox(AABB{{-0.3f, 0.8f, -0.3f}, {0.3f, 1.2f, 0.3f}});
        for (int i = 0; i < 150; ++i) solver.step(kDt, colliders);
        CHECK(solver.bounds().min.y > 0.5f);
    }
}

TEST_CASE("fluid solver: a moving collider pushes the liquid and takes its share back") {
    FluidSolver solver;
    FluidCollider colliders[] = {FluidCollider::container(AABB{{-1.0f, 0.0f, -0.3f}, {1.0f, 3.0f, 0.3f}}),
                                 FluidCollider::box({-0.9f, 0.5f, 0.0f}, quat(1, 0, 0, 0), {0.1f, 0.5f, 0.3f})};
    colliders[1].dynamic = true;
    solver.addBox(AABB{{-0.7f, 0.0f, -0.3f}, {0.9f, 0.3f, 0.3f}});
    for (int i = 0; i < 60; ++i) solver.step(kDt, colliders); // settle
    const float before = solver.bounds().max.x;
    vec3 impulse(0.0f);
    // The paddle sweeps 0.6 m to the right in half a second.
    for (int i = 0; i < 30; ++i) {
        colliders[1].position.x += 1.2f * kDt;
        colliders[1].linearVelocity = {1.2f, 0.0f, 0.0f};
        colliders[1].impulse = vec3(0.0f);
        colliders[1].updateBounds();
        solver.step(kDt, colliders);
        impulse += colliders[1].impulse;
    }
    CHECK(solver.bounds().min.x > -0.25f);  // swept ahead of the paddle (its face is at -0.2)
    CHECK(solver.bounds().max.y > 0.4f);    // piled up
    CHECK(impulse.x < -1.0f);               // the water pushed back, in kg m/s
    CHECK(before == doctest::Approx(0.95f).epsilon(0.1));
}

TEST_CASE("fluid solver: add respects the cap, removeIf keeps the rest in order") {
    FluidSolver solver;
    for (int i = 0; i < 10; ++i) CHECK(solver.add({static_cast<float>(i), 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 10));
    CHECK_FALSE(solver.add({99.0f, 0.0f, 0.0f}, vec3(0.0f), 10));
    CHECK(solver.count() == 10);
    solver.removeIf([&](size_t i) { return static_cast<int>(solver.positions()[i].x) % 2 == 1; });
    REQUIRE(solver.count() == 5);
    for (size_t i = 0; i < 5; ++i) {
        CHECK(solver.positions()[i].x == doctest::Approx(static_cast<float>(i * 2)));
        CHECK(solver.velocities()[i].y == doctest::Approx(1.0f));
    }
    CHECK(solver.addSphere({0.0f, 5.0f, 0.0f}, 0.3f) > 50);
    CHECK(solver.addBox(AABB{{0, 0, 0}, {1, 1, 1}}, vec3(0.0f), solver.count() + 20) == 20); // the limit is the total
    solver.clear();
    CHECK(solver.empty());
    solver.step(kDt, {}); // nothing to do, nothing to crash on
}

TEST_CASE("fluid presets: every name gives a liquid that stays stable") {
    CHECK(Fluid::presetNames().size() >= 8);
    CHECK(Fluid::preset("Honey").viscosity > Fluid::preset("water").viscosity);
    CHECK(Fluid::preset("LAVA").look.emissiveIntensity > 0.0f);
    CHECK(Fluid::preset("no such thing").density == doctest::Approx(Fluid::preset("water").density));
    for (const std::string& name : Fluid::presetNames()) {
        CAPTURE(name);
        Scene scene;
        Fluid f = Fluid::preset(name);
        f.allowSleep = false;
        Entity e = addContainedFluid(scene.world(), {1.0f, 3.0f, 0.6f}, {0.4f, 0.6f, 0.5f}, {-0.25f, 0.35f, 0.0f}, f);
        float fastest = 0.0f;
        for (int i = 0; i < 150; ++i) {
            scene.fluids().step(kDt);
            fastest = std::max(fastest, maxSpeed(*scene.fluids().solver(e)));
        }
        const FluidSolver& solver = *scene.fluids().solver(e);
        REQUIRE(allFinite(solver));
        CHECK(solver.count() > 80);
        CHECK(fastest < 8.0f);
        CHECK(solver.stats().maxDensity < 1.15f);
        CHECK(solver.bounds().min.y > -0.01f);
    }
}

// ---------------------------------------------------------------------------------------
// The system: fluids in a scene
// ---------------------------------------------------------------------------------------

TEST_CASE("fluid system: a scene without liquids costs nothing") {
    Scene scene;
    scene.world().create(Transform{}, "Just an entity");
    run(scene, 5);
    CHECK(scene.fluids().fluidCount() == 0);
    CHECK(scene.fluids().waterVolumeCount() == 0);
    CHECK(scene.fluids().totalParticles() == 0);
    CHECK(scene.fluids().time() == 0.0f);
    CHECK_FALSE(scene.fluids().sampleWater({0.0f, 0.0f, 0.0f}));
    CHECK_FALSE(scene.fluids().wet({0.0f, 0.0f, 0.0f}));
}

TEST_CASE("fluid system: the fill is placed, follows edits until it runs, and rests on physics bodies") {
    Scene scene;
    World& w = scene.world();
    addFloor(w);
    Entity e = w.create(Transform{{2.0f, 0.0f, 0.0f}}, "Puddle");
    Fluid f;
    f.fillSize = {0.6f, 0.4f, 0.6f};
    f.fillOffset = {0.0f, 0.5f, 0.0f};
    f.boundsSize = {1.0f, 4.0f, 1.0f};
    f.boundsOffset = {0.0f, 2.0f, 0.0f};
    w.add<Fluid>(e, f);

    scene.fluids().sync();
    const size_t n = scene.fluids().particleCount(e);
    CHECK(n > 100);
    CHECK(n < 200);
    CHECK(scene.fluids().totalParticles() == n);
    const FluidSolver* solver = scene.fluids().solver(e);
    REQUIRE(solver);
    CHECK(solver->bounds().min.x > 1.7f - 0.01f);
    CHECK(solver->bounds().max.x < 2.3f + 0.01f);
    CHECK(solver->bounds().min.y > 0.3f - 0.01f);
    CHECK(scene.fluids().countInBox(AABB{{1.5f, 0.0f, -0.5f}, {2.5f, 1.0f, 0.5f}}) == n);
    CHECK(scene.fluids().litresInBox(AABB{{1.5f, 0.0f, -0.5f}, {2.5f, 1.0f, 0.5f}}, e) == doctest::Approx(144.0f).epsilon(0.2));
    CHECK(scene.fluids().wet({2.0f, 0.5f, 0.0f}));
    CHECK_FALSE(scene.fluids().wet({0.0f, 0.5f, 0.0f}));

    // Still untouched: moving the entity and resizing the fill re-place it.
    w.get<Transform>(e).position.x = 3.0f;
    w.get<Fluid>(e).fillSize.y = 0.8f;
    scene.fluids().sync();
    CHECK(scene.fluids().particleCount(e) > n);
    CHECK(scene.fluids().solver(e)->bounds().min.x > 2.7f - 0.01f);

    run(scene, 120);
    solver = scene.fluids().solver(e);
    // It fell onto the floor body and stayed inside its bounds.
    CHECK(solver->bounds().min.y > -0.02f);
    CHECK(solver->bounds().min.y < 0.1f);
    CHECK(solver->bounds().min.x > 2.5f - 0.01f);
    CHECK(solver->bounds().max.x < 3.5f + 0.01f);
    CHECK(scene.fluids().colliderCount() >= 1);
    // Running liquid is no longer re-placed by edits.
    const size_t running = scene.fluids().particleCount(e);
    w.get<Fluid>(e).fillSize.y = 0.2f;
    run(scene, 1);
    CHECK(scene.fluids().particleCount(e) == running);

    // reset() starts over from the fill.
    scene.fluids().reset();
    scene.fluids().sync();
    CHECK(scene.fluids().solver(e)->bounds().min.y > 0.3f);

    w.remove<Fluid>(e);
    run(scene, 1);
    CHECK(scene.fluids().fluidCount() == 0);
    CHECK(scene.fluids().solver(e) == nullptr);
}

TEST_CASE("fluid system: liquid placed inside a solid is dropped, not shot out") {
    Scene scene;
    World& w = scene.world();
    addFloor(w);
    addBox(w, {0.0f, 0.5f, 0.0f}, {0.3f, 0.5f, 0.3f}, RigidBody::fixed()); // a pillar in the middle of the fill
    Entity e = addContainedFluid(w, {1.4f, 3.0f, 1.4f}, {1.2f, 0.6f, 1.2f}, {0.0f, 0.35f, 0.0f});
    scene.fluids().sync();
    const size_t placed = scene.fluids().particleCount(e);
    float fastest = 0.0f;
    for (int i = 0; i < 30; ++i) {
        run(scene, 1);
        fastest = std::max(fastest, maxSpeed(*scene.fluids().solver(e)));
    }
    CHECK(scene.fluids().particleCount(e) < placed);       // the pillar's share is gone
    CHECK(scene.fluids().particleCount(e) > placed / 2);
    CHECK(fastest < 4.0f);
    CHECK(scene.fluids().countInBox(AABB{{-0.2f, 0.0f, -0.2f}, {0.2f, 1.0f, 0.2f}}) == 0);
}

TEST_CASE("fluid system: emitters pour at their rate, stop at their limit and at the cap") {
    Scene scene;
    World& w = scene.world();
    Entity liquid = w.create(Transform{}, "Liquid");
    Fluid f;
    f.maxParticles = 400;
    f.boundsSize = {2.0f, 6.0f, 2.0f};
    f.boundsOffset = {0.0f, 3.0f, 0.0f};
    w.add<Fluid>(liquid, f);
    Entity tap = w.create(Transform{{0.0f, 3.0f, 0.0f}}, "Tap");
    FluidEmitter emitter;
    emitter.fluid = liquid;
    emitter.radius = 0.1f; // a centre particle and four around it per layer
    emitter.speed = 2.0f;  // a layer every 0.05 s
    w.add<FluidEmitter>(tap, emitter);

    run(scene, 60);
    const size_t afterOneSecond = scene.fluids().particleCount(liquid);
    CHECK(afterOneSecond == scene.fluids().emitted(tap));
    CHECK(afterOneSecond >= 95);
    CHECK(afterOneSecond <= 110);
    // It went down, at speed.
    CHECK(scene.fluids().solver(liquid)->bounds().min.y < 1.5f);

    w.get<FluidEmitter>(tap).enabled = false;
    run(scene, 30);
    CHECK(scene.fluids().particleCount(liquid) == afterOneSecond);

    w.get<FluidEmitter>(tap).enabled = true;
    w.get<FluidEmitter>(tap).limit = static_cast<int>(afterOneSecond) + 20;
    run(scene, 60);
    CHECK(scene.fluids().emitted(tap) == afterOneSecond + 20);

    w.get<FluidEmitter>(tap).limit = 0;
    run(scene, 300);
    CHECK(scene.fluids().particleCount(liquid) == 400); // the Fluid's cap

    // An emitter without a target feeds the first Fluid.
    Entity second = w.create(Transform{{0.5f, 3.0f, 0.5f}}, "Second Tap");
    w.add<FluidEmitter>(second, FluidEmitter{});
    scene.fluids().clear(liquid);
    w.get<FluidEmitter>(tap).enabled = false;
    run(scene, 30);
    CHECK(scene.fluids().emitted(second) > 0);
    CHECK(scene.fluids().particleCount(liquid) > 0);
}

TEST_CASE("fluid system: drains, lifetime and the kill height remove liquid") {
    Scene scene;
    World& w = scene.world();
    addFloor(w);
    Entity e = addContainedFluid(w, {1.0f, 3.0f, 1.0f}, {0.8f, 0.4f, 0.8f}, {0.0f, 0.25f, 0.0f});
    run(scene, 30);
    const size_t n = scene.fluids().particleCount(e);
    REQUIRE(n > 200);

    // A plughole in one corner empties the basin over time.
    Entity drain = w.create(Transform{{0.35f, 0.1f, 0.35f}}, "Drain");
    FluidDrain d;
    d.size = {0.3f, 0.3f, 0.3f};
    w.add<FluidDrain>(drain, d);
    run(scene, 20);
    const size_t early = scene.fluids().drained(drain);
    CHECK(early > 0);
    CHECK(scene.fluids().particleCount(e) == n - early);
    run(scene, 400);
    CHECK(scene.fluids().particleCount(e) < n / 2);
    w.get<FluidDrain>(drain).enabled = false;
    const size_t left = scene.fluids().particleCount(e);
    run(scene, 30);
    CHECK(scene.fluids().particleCount(e) == left);

    // Lifetime: everything is older than a second by now.
    w.get<Fluid>(e).lifetime = 1.0f;
    run(scene, 2);
    CHECK(scene.fluids().particleCount(e) == 0);

    // Kill height: liquid without a floor under it falls out of the world.
    Scene open;
    Entity falling = open.world().create(Transform{}, "Falling");
    Fluid f;
    f.fillSize = {0.4f, 0.4f, 0.4f};
    f.killHeight = -3.0f;
    open.world().add<Fluid>(falling, f);
    run(open, 20);
    CHECK(open.fluids().particleCount(falling) > 0);
    run(open, 80);
    CHECK(open.fluids().particleCount(falling) == 0);
}

TEST_CASE("fluid system: resting liquid goes to sleep and wakes when something changes") {
    Scene scene;
    World& w = scene.world();
    addFloor(w);
    Entity e = addContainedFluid(w, {0.8f, 3.0f, 0.8f}, {0.7f, 0.3f, 0.7f}, {0.0f, 0.2f, 0.0f});
    run(scene, 60);
    CHECK_FALSE(scene.fluids().asleep(e));
    run(scene, 600);
    CHECK(scene.fluids().asleep(e));
    const vec3 resting = scene.fluids().solver(e)->positions()[0];
    run(scene, 30);
    CHECK(scene.fluids().solver(e)->positions()[0] == resting); // not simulated

    // New liquid wakes it.
    CHECK(scene.fluids().spawnSphere(e, {0.0f, 1.5f, 0.0f}, 0.15f) > 0);
    run(scene, 2);
    CHECK_FALSE(scene.fluids().asleep(e));
    run(scene, 700);
    CHECK(scene.fluids().asleep(e));

    // So does a body arriving, and a push.
    Entity crate = addBox(w, {0.0f, 1.0f, 0.0f}, vec3(0.1f), RigidBody::dynamic(2.0f));
    run(scene, 40);
    CHECK_FALSE(scene.fluids().asleep(e));
    w.destroy(crate);
    run(scene, 800);
    CHECK(scene.fluids().asleep(e));
    scene.fluids().addBlast({0.0f, 0.0f, 0.0f}, 1.0f, 3.0f);
    run(scene, 2);
    CHECK_FALSE(scene.fluids().asleep(e));
    CHECK(maxSpeed(*scene.fluids().solver(e)) > 0.2f);

    // A liquid that may not sleep never does.
    w.get<Fluid>(e).allowSleep = false;
    run(scene, 700);
    CHECK_FALSE(scene.fluids().asleep(e));

    // Frozen liquid stays where it is.
    w.get<Fluid>(e).simulate = false;
    const vec3 frozen = scene.fluids().solver(e)->positions()[0];
    scene.fluids().addVelocity({0.0f, 0.0f, 0.0f}, 2.0f, {3.0f, 0.0f, 0.0f});
    run(scene, 10);
    CHECK(scene.fluids().solver(e)->positions()[0] == frozen);
}

TEST_CASE("fluid system: spawning, pushing and counting liquid") {
    Scene scene;
    World& w = scene.world();
    addFloor(w);
    Entity a = w.create(Transform{}, "A");
    Fluid f;
    f.maxParticles = 300;
    w.add<Fluid>(a, f);
    Entity b = w.create(Transform{}, "B");
    w.add<Fluid>(b, Fluid::preset("oil"));

    CHECK(scene.fluids().spawnBox(kNullEntity, AABB{{0, 0, 0}, {1, 1, 1}}) == 0); // not a Fluid
    const size_t inA = scene.fluids().spawnBox(a, AABB{{-2.0f, 0.0f, -0.25f}, {-1.5f, 0.5f, 0.25f}});
    const size_t inB = scene.fluids().spawnSphere(b, {2.0f, 0.4f, 0.0f}, 0.3f, {0.0f, 2.0f, 0.0f});
    CHECK(inA > 80);
    CHECK(inB > 60);
    CHECK(scene.fluids().particleCount(a) == inA);
    CHECK(scene.fluids().totalParticles() == inA + inB);
    CHECK(scene.fluids().countInBox(AABB{{-3, -1, -1}, {0, 2, 1}}) == inA);
    CHECK(scene.fluids().countInBox(AABB{{-3, -1, -1}, {0, 2, 1}}, b) == 0);
    CHECK(scene.fluids().countInSphere({2.0f, 0.4f, 0.0f}, 0.5f) == inB);
    CHECK(scene.fluids().countInSphere({2.0f, 0.4f, 0.0f}, 0.5f, a) == 0);
    // The cap holds for spawns too.
    CHECK(scene.fluids().spawnBox(a, AABB{{-2.0f, 1.0f, -1.0f}, {0.0f, 2.0f, 1.0f}}) == 300 - inA);
    CHECK(scene.fluids().particleCount(a) == 300);

    // A push moves only what is in reach, and only the liquid asked for.
    scene.fluids().addVelocity({2.0f, 0.4f, 0.0f}, 1.0f, {5.0f, 0.0f, 0.0f}, a);
    CHECK(maxSpeed(*scene.fluids().solver(b)) == doctest::Approx(2.0f));
    scene.fluids().addVelocity({2.0f, 0.4f, 0.0f}, 1.0f, {5.0f, 0.0f, 0.0f});
    CHECK(maxSpeed(*scene.fluids().solver(b)) > 4.0f);
    scene.fluids().clear(b);
    CHECK(scene.fluids().particleCount(b) == 0);
    run(scene, 5);
    CHECK(scene.fluids().particleCount(b) == 0); // cleared liquid is not refilled
}

TEST_CASE("fluid system: liquid pushes dynamic bodies, and only if it may") {
    for (const bool push : {true, false}) {
        CAPTURE(push);
        Scene scene;
        World& w = scene.world();
        addFloor(w);
        Fluid f;
        f.pushBodies = push;
        // A dam break along +X towards a light crate.
        Entity e = addContainedFluid(w, {4.0f, 4.0f, 0.6f}, {0.8f, 1.0f, 0.5f}, {-1.55f, 0.55f, 0.0f}, f);
        Entity crate = addBox(w, {0.5f, 0.15f, 0.0f}, vec3(0.15f), RigidBody::dynamic(4.0f));
        run(scene, 150);
        REQUIRE(allFinite(*scene.fluids().solver(e)));
        const float moved = w.get<Transform>(crate).position.x - 0.5f;
        if (push) CHECK(moved > 0.25f);
        else CHECK(std::abs(moved) < 0.02f);
        // Either way the liquid does not pass through it.
        const Transform& t = w.get<Transform>(crate);
        CHECK(scene.fluids().countInSphere(t.position, 0.08f) == 0);
    }
}

TEST_CASE("fluid system: layers decide what a liquid collides with") {
    Scene scene;
    World& w = scene.world();
    Entity floor = addFloor(w);
    w.get<RigidBody>(floor).layer = kLayerWall;
    Fluid f;
    f.fillSize = {0.3f, 0.3f, 0.3f};
    f.fillOffset = {0.0f, 0.5f, 0.0f};
    f.killHeight = -50.0f;
    Entity lands = w.create(Transform{{-1.0f, 0.0f, 0.0f}}, "Lands");
    f.collidesWith = kLayerWall;
    w.add<Fluid>(lands, f);
    Entity ghost = w.create(Transform{{1.0f, 0.0f, 0.0f}}, "Ghost");
    f.collidesWith = kLayerTrigger;
    w.add<Fluid>(ghost, f);
    run(scene, 90);
    CHECK(scene.fluids().solver(lands)->bounds().min.y > -0.02f);
    CHECK(scene.fluids().solver(ghost)->bounds().max.y < -1.0f); // fell through the floor
}

TEST_CASE("fluid system: user colliders and legacy Colliders hold liquid") {
    Scene scene;
    World& w = scene.world();
    // No physics bodies at all: a plain Collider as the floor, a user collider as a wall.
    Entity floor = w.create(Transform{{0.0f, -0.5f, 0.0f}}, "Floor");
    Collider c;
    c.shape = Collider::Shape::Box;
    c.halfExtents = {5.0f, 0.5f, 5.0f};
    w.add<Collider>(floor, c);
    scene.fluids().colliders().push_back(FluidCollider::box({0.6f, 0.5f, 0.0f}, quat(1, 0, 0, 0), {0.1f, 0.5f, 3.0f}));
    Entity e = w.create(Transform{}, "Liquid");
    Fluid f;
    f.fillSize = {0.6f, 0.5f, 0.4f};
    f.fillOffset = {0.0f, 0.3f, 0.0f};
    f.boundsSize = {6.0f, 4.0f, 0.5f};
    f.boundsOffset = {0.0f, 2.0f, 0.0f};
    w.add<Fluid>(e, f);
    run(scene, 150);
    const FluidSolver& solver = *scene.fluids().solver(e);
    CHECK(solver.bounds().min.y > -0.02f);   // on the Collider
    CHECK(solver.bounds().max.x < 0.5f);     // behind the wall
    CHECK(solver.bounds().min.x < -0.8f);    // and free to spread the other way
}

// ---------------------------------------------------------------------------------------
// Water volumes
// ---------------------------------------------------------------------------------------

TEST_CASE("water waves: bounded by their height, the normal follows the slope, calm water is flat") {
    const WaterWaves waves = WaterWaves::build(0.5f, 8.0f, 1.0f, 30.0f);
    CHECK(waves.maxHeight() == doctest::Approx(0.5f).epsilon(0.02));
    CHECK_FALSE(waves.calm());
    float lowest = 0.0f, highest = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        const float x = static_cast<float>(i % 50) * 0.7f, z = static_cast<float>(i / 50) * 0.9f, t = static_cast<float>(i) * 0.013f;
        const float h = waves.height(x, z, t);
        lowest = std::min(lowest, h);
        highest = std::max(highest, h);
    }
    CHECK(highest <= 0.5f + 1e-3f);
    CHECK(lowest >= -0.5f - 1e-3f);
    CHECK(highest > 0.2f);
    CHECK(lowest < -0.2f);

    // The normal agrees with finite differences of the height.
    const float x = 3.3f, z = -1.7f, t = 2.5f, e = 0.01f;
    vec3 n;
    const float h = waves.sample(x, z, t, n);
    CHECK(h == doctest::Approx(waves.height(x, z, t)));
    const float dx = (waves.height(x + e, z, t) - waves.height(x - e, z, t)) / (2.0f * e);
    const float dz = (waves.height(x, z + e, t) - waves.height(x, z - e, t)) / (2.0f * e);
    const vec3 expected = glm::normalize(vec3(-dx, 1.0f, -dz));
    CHECK(glm::length(n - expected) < 0.01f);
    // They move.
    CHECK(waves.height(x, z, t) != doctest::Approx(waves.height(x, z, t + 0.5f)));

    const WaterWaves flat = WaterWaves::build(0.0f, 8.0f, 1.0f, 0.0f);
    CHECK(flat.calm());
    CHECK(flat.height(1.0f, 2.0f, 3.0f) == 0.0f);
}

TEST_CASE("water ripples: a splash spreads as rings, fades, and the window follows a point") {
    RippleGrid grid;
    grid.configure(64, 0.1f);
    grid.centreOn({0.0f, 0.0f});
    CHECK_FALSE(grid.active());
    CHECK(grid.height({0.0f, 0.0f}) == 0.0f);
    const u32 revision = grid.revision();

    grid.disturb({0.0f, 0.0f}, 0.4f, 0.2f);
    CHECK(grid.active());
    CHECK(grid.revision() != revision);
    CHECK(grid.height({0.0f, 0.0f}) < -0.1f);
    CHECK(grid.height({1.5f, 0.0f}) == doctest::Approx(0.0f));

    for (int i = 0; i < 40; ++i) grid.step(kDt);
    // The ring has travelled out; the centre has come back up.
    float ring = 0.0f;
    for (float r = 0.8f; r < 2.6f; r += 0.1f) ring = std::max(ring, std::abs(grid.height({r, 0.0f})));
    CHECK(ring > 0.004f);
    CHECK(std::abs(grid.height({0.0f, 0.0f})) < 0.12f);
    // It is the same in every direction.
    CHECK(grid.height({1.5f, 0.0f}) == doctest::Approx(grid.height({0.0f, 1.5f})).epsilon(0.05));

    // Scrolling the window keeps what is still inside it where it was.
    const float before = grid.height({1.0f, 0.5f});
    grid.centreOn({1.2f, 0.0f});
    CHECK(grid.height({1.0f, 0.5f}) == doctest::Approx(before));
    CHECK(grid.origin().x == doctest::Approx(-3.2f + 1.2f));

    for (int i = 0; i < 1500 && grid.active(); ++i) grid.step(kDt);
    CHECK_FALSE(grid.active()); // it died away
    CHECK(grid.height({1.0f, 0.5f}) == doctest::Approx(0.0f));
}

TEST_CASE("water volume: sampling, depth and the edge of the volume") {
    Scene scene;
    World& w = scene.world();
    Entity lake = w.create(Transform{{10.0f, 2.0f, 0.0f}}, "Lake");
    WaterVolume water;
    water.size = {20.0f, 10.0f};
    water.depth = 3.0f;
    water.waveHeight = 0.0f;
    water.flow = {0.5f, 0.0f, 0.0f};
    w.add<WaterVolume>(lake, water);

    const WaterSample under = scene.fluids().sampleWater({10.0f, 1.0f, 0.0f});
    REQUIRE(under);
    CHECK(under.volume == lake);
    CHECK(under.surfaceHeight == doctest::Approx(2.0f));
    CHECK(under.depth == doctest::Approx(1.0f));
    CHECK(under.submerged());
    CHECK(under.normal.y == doctest::Approx(1.0f));
    CHECK(under.flow.x == doctest::Approx(0.5f));
    CHECK(scene.fluids().underwater({10.0f, 1.0f, 0.0f}));
    CHECK(scene.fluids().waterDepth({10.0f, 1.0f, 0.0f}) == doctest::Approx(1.0f));

    const WaterSample above = scene.fluids().sampleWater({10.0f, 5.0f, 0.0f});
    REQUIRE(above);
    CHECK(above.depth == doctest::Approx(-3.0f));
    CHECK_FALSE(above.submerged());
    CHECK(scene.fluids().waterDepth({10.0f, 5.0f, 0.0f}) == 0.0f);

    CHECK_FALSE(scene.fluids().sampleWater({10.0f, -1.5f, 0.0f})); // under the bed
    CHECK_FALSE(scene.fluids().sampleWater({-1.0f, 1.0f, 0.0f}));  // beside it
    CHECK_FALSE(scene.fluids().sampleWater({10.0f, 1.0f, 6.0f}));

    // Turned a quarter around Y, the long side lies along Z.
    w.get<Transform>(lake).rotation = glm::angleAxis(math::radians(90.0f), vec3(0, 1, 0));
    CHECK(scene.fluids().sampleWater({10.0f, 1.0f, 8.0f}));
    CHECK_FALSE(scene.fluids().sampleWater({18.0f, 1.0f, 0.0f}));
    w.get<Transform>(lake).rotation = quat(1, 0, 0, 0);

    // With waves the surface moves, stays within the wave height, and meets the border at rest.
    w.get<WaterVolume>(lake).waveHeight = 0.4f;
    w.get<WaterVolume>(lake).waveLength = 6.0f;
    float lowest = 10.0f, highest = -10.0f;
    for (int i = 0; i < 120; ++i) {
        run(scene, 1);
        const float h = scene.fluids().sampleWater({10.0f, 0.0f, 0.0f}).surfaceHeight;
        lowest = std::min(lowest, h);
        highest = std::max(highest, h);
    }
    CHECK(highest > 2.05f);
    CHECK(lowest < 1.95f);
    CHECK(highest <= 2.4f + 1e-3f);
    CHECK(lowest >= 1.6f - 1e-3f);
    CHECK(scene.fluids().sampleWater({0.01f, 0.0f, 0.0f}).surfaceHeight == doctest::Approx(2.0f).epsilon(0.005));
    CHECK(scene.fluids().time() == doctest::Approx(2.0f));
}

TEST_CASE("water volume: light bodies float at their draft, heavy ones sink, and the current carries them") {
    Scene scene;
    World& w = scene.world();
    // A basin: floor at y = 0, water 2 m deep.
    addFloor(w);
    Entity pool = w.create(Transform{{0.0f, 2.0f, 0.0f}}, "Pool");
    WaterVolume water;
    water.size = {12.0f, 12.0f};
    water.depth = 2.0f;
    water.waveHeight = 0.0f;
    w.add<WaterVolume>(pool, water);

    // 0.4 m cubes: 64 litres. Half the density of water floats half under.
    Entity wood = addBox(w, {-2.0f, 2.3f, 0.0f}, vec3(0.2f), RigidBody::dynamic(32.0f));
    Entity iron = addBox(w, {2.0f, 2.3f, 0.0f}, vec3(0.2f), RigidBody::dynamic(400.0f));
    RigidBody ballBody = RigidBody::dynamic(6.5f); // a 0.25 m ball is 65 litres: a tenth of water
    Entity ball = w.create(Transform{{0.0f, 0.6f, 2.0f}}, "Ball");
    w.add<RigidBody>(ball, ballBody);
    w.add<CollisionShape>(ball, CollisionShape::sphere(0.25f));

    run(scene, 600);
    CHECK(scene.fluids().floatingBodies() >= 2);
    const float woodY = w.get<Transform>(wood).position.y;
    CHECK(woodY == doctest::Approx(2.0f).epsilon(0.03)); // centre at the surface
    CHECK(glm::length(scene.physics().linearVelocity(wood)) < 0.1f);
    CHECK(w.get<Transform>(iron).position.y == doctest::Approx(0.2f).epsilon(0.1)); // on the bed
    const float ballY = w.get<Transform>(ball).position.y;
    CHECK(ballY > 2.05f); // released under water, it came up and rides high
    CHECK(ballY < 2.25f);

    // A current takes the floating crate along; the sunk one stays (friction on the bed).
    w.get<WaterVolume>(pool).flow = {1.0f, 0.0f, 0.0f};
    const float startX = w.get<Transform>(wood).position.x;
    run(scene, 180);
    CHECK(w.get<Transform>(wood).position.x > startX + 0.8f);
    CHECK(scene.physics().linearVelocity(wood).x == doctest::Approx(1.0f).epsilon(0.25));

    // Without buoyancy the wood sinks too.
    w.get<WaterVolume>(pool).flow = vec3(0.0f);
    w.get<WaterVolume>(pool).buoyancy = false;
    run(scene, 300);
    CHECK(w.get<Transform>(wood).position.y < 0.5f);
    CHECK(scene.fluids().floatingBodies() == 0);
}

TEST_CASE("water volume: bodies and splashes leave rings, particle liquid is absorbed") {
    Scene scene;
    World& w = scene.world();
    Entity pool = w.create(Transform{{0.0f, 1.0f, 0.0f}}, "Pool");
    WaterVolume water;
    water.size = {8.0f, 8.0f};
    water.depth = 1.0f;
    water.waveHeight = 0.0f;
    w.add<WaterVolume>(pool, water);
    run(scene, 2);
    CHECK(scene.fluids().sampleWater({1.0f, 0.0f, 1.0f}).surfaceHeight == doctest::Approx(1.0f));

    scene.fluids().splash({1.0f, 1.0f, 1.0f}, 0.2f, 0.4f);
    CHECK(scene.fluids().sampleWater({1.0f, 0.0f, 1.0f}).surfaceHeight < 0.95f);
    run(scene, 30);
    float disturbed = 0.0f;
    for (float r = 0.5f; r < 2.0f; r += 0.1f)
        disturbed = std::max(disturbed, std::abs(scene.fluids().sampleWater({1.0f + r, 0.2f, 1.0f}).surfaceHeight - 1.0f));
    CHECK(disturbed > 0.003f);
    // A splash outside the volume does nothing.
    scene.fluids().splash({30.0f, 1.0f, 0.0f}, 0.2f, 0.4f);

    // A crate dropped in makes rings of its own.
    run(scene, 900); // let the first ones die
    // (asked a little over the bed: a point right on it is under the water no more once that stands a hair higher)
    CHECK(std::abs(scene.fluids().sampleWater({-2.0f, 0.2f, -2.0f}).surfaceHeight - 1.0f) < 0.002f);
    addBox(w, {-2.0f, 1.6f, -2.0f}, vec3(0.25f), RigidBody::dynamic(60.0f));
    float rings = 0.0f;
    for (int i = 0; i < 90; ++i) {
        run(scene, 1);
        rings = std::max(rings, std::abs(scene.fluids().sampleWater({-1.2f, 0.2f, -2.0f}).surfaceHeight - 1.0f));
    }
    CHECK(rings > 0.002f);

    // Liquid poured in joins the water.
    Entity liquid = w.create(Transform{}, "Poured");
    w.add<Fluid>(liquid, Fluid{});
    scene.fluids().sync();
    const size_t poured = scene.fluids().spawnSphere(liquid, {2.0f, 2.0f, -2.0f}, 0.3f);
    REQUIRE(poured > 50);
    run(scene, 90);
    CHECK(scene.fluids().particleCount(liquid) == 0);

    // Unless the volume does not take it.
    w.get<WaterVolume>(pool).absorbFluid = false;
    w.get<Fluid>(liquid).killHeight = -5.0f;
    scene.fluids().spawnSphere(liquid, {2.0f, 2.0f, -2.0f}, 0.3f);
    run(scene, 40);
    CHECK(scene.fluids().particleCount(liquid) > 0);
}

// ---------------------------------------------------------------------------------------
// Editor and scripts
// ---------------------------------------------------------------------------------------

TEST_CASE("fluid components: reflection and a scene file round trip") {
    registerBuiltinComponents();
    for (const char* name : {"Fluid", "FluidEmitter", "FluidDrain", "WaterVolume"}) {
        CAPTURE(name);
        const ComponentInfo* info = components().find(name);
        REQUIRE(info);
        CHECK(info->inAddMenu);
    }
    CHECK(components().find("Fluid") == components().find<Fluid>());
    CHECK(components().find("Fluid")->findField("Particle Radius") != nullptr);
    CHECK(components().find("Fluid")->findField("Color") != nullptr);
    CHECK(components().find("WaterVolume")->findField("Wave Height") != nullptr);
    CHECK(components().find("FluidEmitter")->findField("Fluid") != nullptr);

    World world;
    Entity pond = world.create(Transform{{1.0f, 2.0f, 3.0f}}, "Pond");
    Fluid f = Fluid::preset("slime");
    f.particleRadius = 0.04f;
    f.maxParticles = 1234;
    f.fillSize = {1.0f, 0.5f, 2.0f};
    f.boundsSize = {3.0f, 3.0f, 3.0f};
    f.collidesWith = kLayerWall | kLayerDefault;
    f.look.emissiveIntensity = 2.5f;
    world.add<Fluid>(pond, f);
    Entity tap = world.create(Transform{{1.0f, 4.0f, 3.0f}}, "Tap");
    FluidEmitter emitter;
    emitter.fluid = pond;
    emitter.speed = 4.0f;
    emitter.spread = 12.0f;
    emitter.limit = 77;
    world.add<FluidEmitter>(tap, emitter);
    FluidDrain drain;
    drain.fluid = pond;
    drain.size = {0.5f, 0.25f, 0.75f};
    world.add<FluidDrain>(tap, drain);
    Entity lake = world.create(Transform{{-20.0f, 0.0f, 0.0f}}, "Lake");
    WaterVolume water;
    water.size = {30.0f, 40.0f};
    water.depth = 6.0f;
    water.waveHeight = 0.3f;
    water.flow = {0.2f, 0.0f, -0.1f};
    water.buoyancy = false;
    water.look.color = {0.2f, 0.3f, 0.1f};
    water.look.opacity = 0.4f;
    world.add<WaterVolume>(lake, water);

    const std::string text = sceneToString(world);
    World loaded;
    REQUIRE(sceneFromString(text, loaded));
    Entity pond2 = loaded.findByName("Pond"), tap2 = loaded.findByName("Tap"), lake2 = loaded.findByName("Lake");
    REQUIRE(loaded.valid(pond2));
    REQUIRE(loaded.valid(tap2));
    REQUIRE(loaded.valid(lake2));
    REQUIRE(loaded.has<Fluid>(pond2));
    CHECK(loaded.get<Fluid>(pond2) == f);
    REQUIRE(loaded.has<FluidEmitter>(tap2));
    FluidEmitter expectedEmitter = emitter;
    expectedEmitter.fluid = pond2; // references follow the entities
    CHECK(loaded.get<FluidEmitter>(tap2) == expectedEmitter);
    REQUIRE(loaded.has<FluidDrain>(tap2));
    CHECK(loaded.get<FluidDrain>(tap2).fluid == pond2);
    CHECK(loaded.get<FluidDrain>(tap2).size == drain.size);
    REQUIRE(loaded.has<WaterVolume>(lake2));
    CHECK(loaded.get<WaterVolume>(lake2) == water);
}

TEST_CASE("fluid: Luau bindings") {
    Scene scene;
    World& w = scene.world();
    addFloor(w);
    ScriptEngine scripts(w, scene.physics());
    Entity tap = w.create(Transform{{5.0f, 3.0f, 5.0f}}, "Tap");
    w.add<FluidEmitter>(tap, FluidEmitter{});
    REQUIRE(scripts.run(R"(
        assert(type(fluid) == "table" and type(water) == "table")
        assert(fluid.count() == 0)
        assert(water.sample(vec3(0, 0, 0)) == nil)
        assert(water.depth(vec3(0, 0, 0)) == 0)
        assert(water.underwater(vec3(0, 0, 0)) == false)

        -- A liquid of our own.
        pool = fluid.create(vec3(0, 0, 0), "honey")
        assert(fluid.count(pool) == 0)
        local added = fluid.spawnBox(pool, vec3(-0.3, 0.1, -0.3), vec3(0.3, 0.5, 0.3))
        assert(added > 100 and added < 200, "added " .. tostring(added))
        assert(fluid.count(pool) == added and fluid.count() == added)
        assert(fluid.countInBox(vec3(-1, 0, -1), vec3(1, 1, 1)) == added)
        assert(fluid.countInBox(vec3(1, 1, 1), vec3(-1, 0, -1), pool) == added)   -- corners in any order
        assert(fluid.countInBox(vec3(2, 0, 2), vec3(3, 1, 3)) == 0)
        local litres = fluid.litresInBox(vec3(-1, 0, -1), vec3(1, 1, 1))
        assert(litres > 100 and litres < 200, "litres " .. tostring(litres))
        assert(fluid.countInSphere(vec3(0, 0.3, 0), 1) == added)
        assert(fluid.wet(vec3(0, 0.3, 0)) == true)
        assert(fluid.wet(vec3(3, 0.3, 0)) == false)
        assert(fluid.asleep(pool) == false)
        local ball = fluid.spawnSphere(pool, vec3(0, 2, 0), 0.2, vec3(0, -1, 0))
        assert(ball > 20)
        fluid.push(vec3(0, 2, 0), 0.5, vec3(3, 0, 0), pool)
        fluid.blast(vec3(0, 0.3, 0), 1, 2)

        -- Water.
        lake = water.create(vec3(20, 1, 0), 10, 10, 2)
        local s = water.sample(vec3(20, 0.25, 0))
        assert(s ~= nil and s.entity == lake)
        assert(math.abs(s.depth - 0.75) < 0.2, "depth " .. tostring(s.depth))
        assert(math.abs(s.height - 1) < 0.2)
        assert(s.normal.y > 0.8)
        assert(water.underwater(vec3(20, 0.25, 0)) == true)
        assert(water.underwater(vec3(20, 3, 0)) == false)
        assert(math.abs(water.height(vec3(20, 5, 0)) - 1) < 0.2)
        assert(water.height(vec3(40, 0, 0)) == nil)
        assert(water.depth(vec3(20, 3, 0)) == 0)
        water.splash(vec3(20, 1, 0), 0.2, 0.5)

        assert(not pcall(fluid.spawnBox, pool))
        assert(not pcall(fluid.create))
        assert(not pcall(water.create, vec3(0, 0, 0), 0, 5, 1))
        assert(not pcall(water.sample, 5))
        assert(not pcall(fluid.setEmitting, pool, true))   -- not an emitter
    )", "fluid"));
    const Entity pool = w.findByName("Fluid");
    REQUIRE(w.valid(pool));
    CHECK(w.get<Fluid>(pool).viscosity == doctest::Approx(Fluid::preset("honey").viscosity));
    CHECK(scene.fluids().particleCount(pool) > 120);
    CHECK(maxSpeed(*scene.fluids().solver(pool)) > 1.0f);
    CHECK(w.has<WaterVolume>(w.findByName("Water")));

    // The tap pours into the script's liquid until the script turns it off.
    run(scene, 30);
    REQUIRE(scripts.run(R"(
        local tap = world.find("Tap")
        assert(fluid.emitted(tap) > 0)
        fluid.setEmitting(tap, false)
        assert(fluid.drained(tap) == 0)
    )", "fluid tap"));
    CHECK_FALSE(w.get<FluidEmitter>(tap).enabled);
    const size_t count = scene.fluids().totalParticles();
    run(scene, 10);
    CHECK(scene.fluids().totalParticles() == count);
    REQUIRE(scripts.run("fluid.clear(world.find('Fluid')) assert(fluid.count() == 0) fluid.reset()", "fluid clear"));

    // A bare World has no FluidSystem: the bindings answer with nothing instead of failing.
    World bare;
    PhysicsWorld physics(bare);
    ScriptEngine plain(bare, physics);
    REQUIRE(plain.run(R"(
        assert(fluid.count() == 0)
        assert(fluid.wet(vec3(0, 0, 0)) == false)
        assert(water.sample(vec3(0, 0, 0)) == nil)
        assert(water.depth(vec3(0, 0, 0)) == 0)
        water.splash(vec3(0, 0, 0))
        fluid.reset()
    )", "bare"));
}

TEST_CASE("fluid solver: particles that are nowhere are refused or dropped") {
    FluidSolver solver;
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    CHECK_FALSE(solver.add(vec3(nan), vec3(0.0f)));
    CHECK_FALSE(solver.add(vec3(0.0f), vec3(0.0f, inf, 0.0f)));
    CHECK(solver.count() == 0);
    solver.addBox(AABB{vec3(-0.3f), vec3(0.3f)});
    const size_t count = solver.count();
    REQUIRE(count > 0);
    solver.params.gravity = vec3(0.0f, nan, 0.0f); // breaks every particle in one step
    solver.step(kDt, {});
    solver.params.gravity = vec3(0.0f, -9.81f, 0.0f);
    solver.step(kDt, {}); // used to stretch the grid without end
    CHECK(solver.count() < count);
    CHECK(solver.add(vec3(0.0f), vec3(0.0f)));
    solver.step(kDt, {});
    CHECK(solver.count() == 1);
}
