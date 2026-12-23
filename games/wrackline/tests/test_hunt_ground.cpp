// Faults found by sending made-up players over the whole ground (tools/ground_hunt.cpp), each made small.
#include "LootFiles.h"
#include "PlayerMotor.h"
#include "RaidGame.h"
#include <functional>
#include <memory>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

// Somebody on a floor with whatever a test builds on it. Forward is -Z.
struct Mover {
    World world;
    PhysicsWorld physics{world};
    MovementTuning t;
    Entity player = world.create("Player");
    std::unique_ptr<PlayerMotor> motor;
    Footing footing;
    PlayerInput in;

    Mover() { box({-50, -1, -50}, {50, 0, 50}); }
    void box(const vec3& lo, const vec3& hi) {
        const Entity e = world.create(Transform{0.5f * (lo + hi)});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(0.5f * (hi - lo)));
    }
    void start(const vec3& feet) {
        physics.sync();
        motor = std::make_unique<PlayerMotor>(physics, feet, player, t);
    }
    void run(float seconds) {
        for (float s = 0.0f; s < seconds; s += kDt) {
            motor->step(in, footing, 0.0f, false, kDt);
            physics.step(kDt);
            in.jumpPressed = in.crouchPressed = in.rollPressed = false;
        }
    }
    vec3 feet() const { return motor->feet(); }
};
} // namespace

TEST_CASE("hunt: the sea fills a room to over its door, and a swimmer still gets out by it") {
    Mover b;
    // 6 x 6 m and 9 m high, with a door of 1.4 by 2.4 m in the side at z = -3.
    b.box({-3.5f, 0, -3.5f}, {-0.7f, 9, -3}), b.box({0.7f, 0, -3.5f}, {3.5f, 9, -3}), b.box({-0.7f, 2.4f, -3.5f}, {0.7f, 9, -3});
    b.box({-3.5f, 0, 3}, {3.5f, 9, 3.5f}), b.box({-3.5f, 0, -3}, {-3, 9, 3}), b.box({3, 0, -3}, {3.5f, 9, 3}), b.box({-3.5f, 9, -3.5f}, {3.5f, 9.3f, 3.5f});
    for (const float water : {2.3f, 3.0f, 5.0f, 7.5f}) {
        CAPTURE(water);
        b.footing.waterSurface = water;
        b.start({0.3f, water - 1.3f, 0});
        b.in = {};
        b.run(1.0f);
        REQUIRE(b.motor->state() == MoveState::Swim);
        b.in.move = {0, 1};
        b.run(14.0f);
        CHECK(b.feet().z < -4.5f);
        CHECK(b.feet().y == doctest::Approx(water - 1.3f).epsilon(0.05)); // and is up again
    }
    // Nobody dives at a wall that goes all the way down, nor where the hands find a ledge.
    b.footing.waterSurface = 5.0f;
    b.start({2.0f, 3.7f, 0});
    b.in.move = {0, 1};
    b.run(4.0f);
    CHECK(b.feet().z > -3.0f);
    CHECK(b.feet().y == doctest::Approx(3.7f).epsilon(0.05));
}

TEST_CASE("hunt: a swimmer climbs onto a jetty that stands on legs, and does not dive under it") {
    Mover b;
    b.box({-3, 3.0f, -8}, {3, 3.4f, -4});
    b.footing.waterSurface = 3.0f;
    b.start({0, 1.7f, 0});
    b.in.move = {0, 1};
    b.run(5.0f);
    CHECK(b.feet().y == doctest::Approx(1.7f).epsilon(0.05));
    b.in.jumpHeld = b.in.jumpPressed = true;
    b.run(2.5f);
    CHECK(b.feet().y > 3.3f);
}
