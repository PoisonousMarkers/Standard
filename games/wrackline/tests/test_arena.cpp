// The mixed arena with its own robots, and what beats each of them there.
#include "Fight.h"

using namespace wl;

namespace {
vec3 middle(const Zone& z, float up) { return {0.5f * (z.min.x + z.max.x), up, 0.5f * (z.min.y + z.max.y)}; }

struct Arena : Fight {
    Robot &drover, &lark, &one, &two;
    Arena()
        : drover(add(RobotKind::Drover, yard.arenaRoute[0], 0.5f * math::kPi, yard.arena, yard.arenaRoute)), lark(add(RobotKind::Lark, {42, 7.5f, -10}, 0.5f * math::kPi, yard.arena)),
          one(add(RobotKind::Picker, yard.pickerSpots[0], 0.5f * math::kPi, yard.arena, yard.pickerSpots)), two(add(RobotKind::Picker, yard.pickerSpots[3], 0.5f * math::kPi, yard.arena, yard.pickerSpots)) {}
};
} // namespace

TEST_CASE("arena: all four robots find you in the open, and take turns") {
    Arena f;
    f.me.feet = {27, 0, -14};
    f.run(40.0f);
    MESSAGE(f.count(Fx::BarrelsSpin) << " bursts, " << f.count(Fx::LarkWarning) << " dives, " << f.count(Fx::PulseCharge) << " rushes in 40 s");
    CHECK(f.count(Fx::BarrelsSpin) >= 4);
    CHECK(f.count(Fx::LarkWarning) >= 2);
    CHECK(f.count(Fx::PulseCharge) >= 6);
    for (const auto& r : f.robots) CHECK_UNARY(f.yard.arena.contains(r->position()));
}

TEST_CASE("arena: under the roof the Lark circles and does not dive") {
    Arena f;
    f.me.feet = middle(f.yard.shelter, 0.0f);
    f.run(30.0f);
    CHECK(f.count(Fx::LarkWarning) == 0);
}

TEST_CASE("arena: up on a ledge the Pickers' pulses pass below you, and the Pickers stay down") {
    for (size_t i = 0; i < 4; ++i) {
        CAPTURE(i);
        Arena f;
        f.me.feet = middle(f.yard.ledges[i], 0.6f);
        f.run(25.0f);
        CHECK(f.pulses.size() >= 6);
        for (const Fight::Shot& s : f.pulses) CHECK_UNARY(s.height < 0.6f);
        CHECK(f.one.position().y < 0.2f);
        CHECK(f.two.position().y < 0.2f);
        CHECK(f.drover.position().y < 0.2f);
    }
}
