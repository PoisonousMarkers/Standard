// Water the size of a level: the grid it is drawn with, a level that goes up and down
// every step, and what it costs with a level's static bodies around. No GPU needed.
#include <doctest/doctest.h>
#include "app/Scene.h"
#include "fluid/Fluid.h"
#include "fluid/FluidSystem.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/WaterGrid.h"
#include "terrain/Terrain.h"
#include <cmath>

using namespace sd;

namespace {

constexpr float kDt = 1.0f / 60.0f;

void run(Scene& scene, int steps) {
    for (int i = 0; i < steps; ++i) {
        scene.fluids().step(kDt);
        scene.physics().step(kDt);
    }
}

Entity addSea(World& w, float size, float height) {
    Entity e = w.create(Transform{{0.0f, height, 0.0f}}, "Sea");
    WaterVolume water;
    water.size = {size, size};
    water.depth = 18.0f;
    w.add<WaterVolume>(e, water);
    return e;
}

Entity addBody(World& w, const vec3& at, const vec3& half, const RigidBody& rb) {
    Entity e = w.create(Transform{at});
    w.add<CollisionShape>(e, CollisionShape::box(half));
    w.add<RigidBody>(e, rb);
    return e;
}

} // namespace

TEST_CASE("water grid: small volumes keep their even grid wherever the camera is") {
    const vec2 sizes[] = {{1.0f, 1.0f}, {12.0f, 5.0f}, {40.0f, 40.0f}, {160.0f, 90.0f}};
    const int cells[] = {8, 60, 160, 160};
    for (int i = 0; i < 4; ++i) {
        for (const vec2& eye : {vec2(0.0f), vec2(30.0f, -4.0f)}) {
            const WaterGrid g = WaterGrid::build(sizes[i], eye);
            CHECK_FALSE(g.followsCamera);
            CHECK(g.cells == ivec2(cells[i]));
            for (int axis = 0; axis < 2; ++axis) {
                CHECK(g.line(axis, 0) == doctest::Approx(-0.5f * sizes[i][axis]));
                CHECK(g.line(axis, cells[i] / 2) == doctest::Approx(0.0f));
                CHECK(g.line(axis, cells[i]) == doctest::Approx(0.5f * sizes[i][axis]));
            }
        }
    }
}

TEST_CASE("water grid: a sea is covered edge to edge, fine near the camera, from anywhere") {
    const vec2 size(900.0f, 700.0f);
    for (const vec2& eye : {vec2(0.0f), vec2(123.4f, -87.6f), vec2(450.0f, 350.0f), vec2(-449.9f, 10.0f), vec2(2000.0f, -2000.0f)}) {
        CAPTURE(eye.x);
        CAPTURE(eye.y);
        const WaterGrid g = WaterGrid::build(size, eye);
        CHECK(g.followsCamera);
        CHECK(g.triangles() < 110000u);
        for (int axis = 0; axis < 2; ++axis) {
            const float half = 0.5f * size[axis];
            const float at = std::clamp(eye[axis], -half, half);
            CHECK(g.line(axis, 0) == -half);
            CHECK(g.line(axis, g.cells[axis]) == half);
            for (int i = 0; i < g.cells[axis]; ++i) {
                const float a = g.line(axis, i), b = g.line(axis, i + 1);
                REQUIRE(b >= a); // in order: no folds, and as one grid no gaps
                const float nearest = a <= at && at <= b ? 0.0f : std::min(std::abs(a - at), std::abs(b - at));
                REQUIRE(b - a <= WaterGrid::kCoreCell * 1.001f + 0.037f * nearest);
            }
        }
    }
}

TEST_CASE("water grid: the lines near the camera stay put while it moves") {
    // Every line within 6 m of the eye is a multiple of the cell size, so a step of the
    // camera changes which lines there are, never where they are.
    for (float x = 100.0f; x < 102.0f; x += 0.07f) {
        const WaterGrid g = WaterGrid::build(vec2(900.0f), vec2(x, 0.0f));
        CHECK(std::abs(g.centre.x - x) <= 0.5f * WaterGrid::kCoreCell + 1e-4f);
        for (int i = 0; i <= g.cells.x; ++i) {
            const float at = g.line(0, i);
            if (std::abs(at - x) > 6.0f) continue;
            const float cells = at / WaterGrid::kCoreCell;
            REQUIRE(std::abs(cells - std::round(cells)) < 1e-3f);
        }
    }
}

TEST_CASE("large water: the level can move every step, and what floats goes with it") {
    Scene scene;
    World& w = scene.world();
    const Entity sea = addSea(w, 900.0f, 0.0f);
    w.get<WaterVolume>(sea).waveHeight = 0.0f;
    // One near the middle, one far out: both must float (ripples only follow the camera).
    const Entity close = addBody(w, {5.0f, 0.0f, 0.0f}, vec3(0.3f), RigidBody::dynamic(108.0f));
    const Entity far = addBody(w, {-400.0f, 0.0f, 390.0f}, vec3(0.3f), RigidBody::dynamic(108.0f));
    run(scene, 240);
    CHECK(scene.fluids().floatingBodies() == 2);
    CHECK(w.get<Transform>(close).position.y == doctest::Approx(0.0f).epsilon(0.05));
    // Down 1 m in 20 s, as fast as a spring tide gets, then up again.
    for (int way : {-1, 1}) {
        for (int i = 0; i < 1200; ++i) {
            w.get<Transform>(sea).position.y += static_cast<float>(way) / 1200.0f;
            run(scene, 1);
            if (i % 100) continue;
            const float level = w.get<Transform>(sea).position.y;
            const WaterSample s = scene.fluids().sampleWater({300.0f, level - 1.0f, -300.0f});
            REQUIRE(s);
            CHECK(s.surfaceHeight == doctest::Approx(level));
            CHECK(std::abs(w.get<Transform>(close).position.y - level) < 0.12f);
            CHECK(std::abs(w.get<Transform>(far).position.y - level) < 0.12f);
        }
    }
}

TEST_CASE("large water: static bodies are only gathered while there is particle liquid") {
    Scene scene;
    World& w = scene.world();
    addSea(w, 900.0f, 0.0f);
    Terrain& ground = w.add<Terrain>(w.create(Transform{{-450.0f, -6.0f, -450.0f}}));
    ground.size = {900.0f, 900.0f};
    ground.resolution = 129;
    ground.ensureData();
    for (int i = 0; i < 300; ++i) addBody(w, {(i % 20) * 40.0f - 380.0f, -5.0f, (i / 20) * 50.0f - 350.0f}, vec3(1.0f), RigidBody::fixed());
    for (int i = 0; i < 20; ++i) addBody(w, {i * 2.0f, 0.0f, 3.0f}, vec3(0.3f), RigidBody::dynamic(90.0f));
    run(scene, 60);
    CHECK(scene.fluids().colliderCount() == 20);
    CHECK(scene.fluids().floatingBodies() == 20);

    // Liquid that pours needs something to land on: everything is there again.
    const Entity tap = w.create(Transform{{0.0f, 5.0f, 0.0f}});
    w.add<Fluid>(tap, Fluid{});
    run(scene, 1);
    CHECK(scene.fluids().colliderCount() == 321);
    CHECK(scene.fluids().floatingBodies() == 20);
    w.remove<Fluid>(tap);
    run(scene, 1);
    CHECK(scene.fluids().colliderCount() == 20);
}
