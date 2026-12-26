#include "LootFiles.h"
#include "PlayerMotor.h"
#include "SiteFile.h"
#include "Tide.h"
#include <algorithm>
#include <cmath>
#include <string_view>

using namespace wl;

namespace {
struct Waterfront {
    World world;
    PhysicsWorld physics{world};
    MovementTuning tuning;
    Entity player = world.create("Swimmer");

    void box(const vec3& lo, const vec3& hi) {
        const Entity e = world.create(Transform{0.5f * (lo + hi)});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(0.5f * (hi - lo)));
    }
    void swim(PlayerMotor& motor, float water, vec2 move, int frames, bool jump = false) {
        PlayerInput in;
        in.move = move;
        in.jumpHeld = jump;
        constexpr float dt = 1.0f / 60.0f;
        for (int i = 0; i < frames; ++i) {
            motor.step(in, Footing{water}, 0.0f, false, dt);
            physics.step(dt);
        }
    }
};
} // namespace

TEST_CASE("flats water: leave the flooded Settling Ponds hut through its store door") {
    const auto& plans = sitePlans();
    const auto ponds = std::find_if(plans.begin(), plans.end(), [](const SitePlan& p) { return std::string_view(p.key) == "ponds"; });
    REQUIRE(ponds != plans.end());
    const auto site = readSite(*ponds, dataText("../sites/ponds.json"), shippedLoot().containers);
    REQUIRE(site.has_value());
    Waterfront b;
    for (const auto& box : site->solids) b.box(box.lo, box.hi);
    b.physics.sync();

    // At the start the sea already reaches the roof here. At last water it covers the whole hut.
    const vec3 start = site->at + vec3(53, 0.1f, 1);
    PlayerMotor motor(b.physics, start, b.player, b.tuning);
    for (const float water : {site->at.y + 2.3f, TideChart::kStart, TideChart::kHigh}) {
        CAPTURE(water);
        motor.teleport(start);
        b.swim(motor, water, {0, 0}, 120);
        REQUIRE(motor.state() == MoveState::Swim);
        b.swim(motor, water, {0, -1}, 360);
        CHECK(motor.feet().z > site->at.z + 6.0f);
        b.swim(motor, water, {0, 0}, 300);
        CHECK(std::abs(motor.feet().y - (water - 1.3f)) < 0.1f);
    }
}

TEST_CASE("flats water: stay at the surface against walls and both high and climbable jetties") {
    Waterfront b;
    b.box({-10, -1, -20}, {10, 0, 10});
    b.box({-8, 0, -5}, {-1, 9, -4});
    b.box({-1, 3, -12}, {1, 5, -4}); // above the swimmer's reach, clear underneath
    b.box({1, 3, -12}, {8, 3.4f, -4});
    b.physics.sync();
    PlayerMotor motor(b.physics, {-3, 1.7f, 0}, b.player, b.tuning);
    for (const float x : {-3.0f, 0.0f, 3.0f}) {
        CAPTURE(x);
        motor.teleport({x, 1.7f, 0});
        b.swim(motor, 3.0f, {0, 1}, 300);
        CHECK(motor.feet().z > -4.0f);
        CHECK(motor.feet().z < -3.5f);
        CHECK(std::abs(motor.feet().y - 1.7f) < 0.1f);
    }
    b.swim(motor, 3.0f, {0, 1}, 120, true);
    CHECK(motor.feet().y > 3.3f);
    CHECK(motor.feet().z < -4.0f);
}
