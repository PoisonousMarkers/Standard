#pragma once
// The yard without a screen, for tests: world, physics, navmesh and a player to steer.
#include "Robots.h"
#include <doctest/doctest.h>
#include <deque>
#include <memory>

namespace wl {

inline constexpr float kDt = 1.0f / 60.0f;

struct YardWorld {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning;
    Yard yard;
    Entity player = world.create("Player");
    std::unique_ptr<PlayerMotor> motor;
    PlayerInput in;
    MotorEvents ev;

    explicit YardWorld(bool navmesh = false) {
        yard.build(world, art);
        physics.sync();
        if (navmesh) REQUIRE(nav.build(Yard::navigation()));
    }
    void place(const vec3& feet, float yaw = 0.0f) {
        motor = std::make_unique<PlayerMotor>(physics, feet, player, tuning.move);
        in = {};
        in.yaw = yaw;
        for (int i = 0; i < 20; ++i) stepPlayer();
    }
    void stepPlayer() {
        ev = motor->step(in, yard.footing(motor->feet()), in.aim ? 1.0f : 0.0f, false, kDt);
        in.jumpPressed = in.crouchPressed = in.sidestepPressed = false;
    }
};

} // namespace wl
