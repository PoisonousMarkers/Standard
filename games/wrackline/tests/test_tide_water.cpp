// The sea on the tide clock: its surface is where the clock says, and the player wades and
// swims in it.
#include <doctest/doctest.h>
#include "PlayerMotor.h"
#include "Tide.h"
#include "TideWater.h"
#include <algorithm>
#include <cmath>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
}

TEST_CASE("tide water: the surface follows the clock over the whole map") {
    World world;
    PhysicsWorld physics(world);
    FluidSystem fluids(world, physics);
    const TideChart chart;
    TideWater sea;
    sea.build(world, {0, 0}, 900.0f, chart.height(0.0));
    world.get<WaterVolume>(sea.entity()).waveHeight = 0.0f;
    for (float minute = 0.0f; minute <= 25.0f; minute += 0.5f) {
        const float level = chart.height(chart.at(minute));
        sea.follow(world, level);
        fluids.step(kDt);
        for (const vec2& at : {vec2(0, 0), vec2(-440, 440), vec2(449, -10)}) {
            const WaterSample s = fluids.sampleWater({at.x, level - 0.5f, at.y});
            REQUIRE(s);
            CHECK(s.surfaceHeight == doctest::Approx(level).epsilon(0.001));
        }
        // Wherever the tide is, the lowest ground is in the water and not under its bed.
        CHECK(fluids.sampleWater({0.0f, TideChart::kLow - 0.1f, 0.0f}));
    }
}

TEST_CASE("tide water: a player who stands still wades, then swims, then stands again") {
    World world;
    PhysicsWorld physics(world);
    FluidSystem fluids(world, physics);
    const Entity floor = world.create(Transform{{0, -0.5f, 0}, quat(1, 0, 0, 0), {40, 1, 40}});
    world.add<RigidBody>(floor, RigidBody::fixed());
    world.add<CollisionShape>(floor, CollisionShape::box(vec3(0.5f)));
    TideWater sea;
    sea.build(world, {0, 0}, 900.0f, -1.0f);
    physics.sync();
    const Entity player = world.create("Player");
    const MovementTuning tuning;
    PlayerMotor motor(physics, {0, 0, 0}, player, tuning);
    float level = -1.0f;
    const auto goTo = [&](float target) {
        while (std::abs(level - target) > 1e-4f) {
            level += std::clamp(target - level, -0.004f, 0.004f); // several times the tide's own speed
            sea.follow(world, level);
            fluids.step(kDt);
            Footing footing;
            const vec3 feet = motor.feet();
            if (const WaterSample s = fluids.sampleWater(feet)) footing.waterSurface = s.surfaceHeight;
            motor.step({}, footing, 0.0f, false, kDt);
            physics.step(kDt);
        }
    };
    goTo(0.6f);
    CHECK(motor.state() == MoveState::Ground);
    CHECK(motor.feet().y == doctest::Approx(0.0f).epsilon(0.05));
    goTo(3.0f);
    CHECK(motor.state() == MoveState::Swim);
    CHECK(std::abs(motor.feet().y - (3.0f - 1.3f)) < 0.25f); // hangs at the surface, waves and all
    goTo(-1.0f);
    CHECK(motor.state() == MoveState::Ground);
    CHECK(motor.feet().y == doctest::Approx(0.0f).epsilon(0.05));
}
