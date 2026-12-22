#include "Fight.h"

using namespace wl;

namespace {
// Where a shot meets the ground.
vec3 lands(const Fight::Shot& s) { return s.from + s.direction * (s.from.y / -s.direction.y); }

// A Lark that has seen the player, over an open stretch.
struct LarkFight : Fight {
    Zone open{{-60, -45}, {40, -25}};
    Robot& lark;
    LarkFight(float away = 25.0f) : lark(add(RobotKind::Lark, {-15.0f + away, 9.0f, -35.0f}, 0.5f * math::kPi, open)) { me.feet = {-15, 0, -35}; }
};
} // namespace

TEST_CASE("a Lark circles out of reach and leaves you alone until it sees you") {
    Fight f;
    Robot& l = f.add(RobotKind::Lark, {39, 7.5f, 5}, 0.0f, f.yard.arena);
    f.run(10.0f);
    CHECK(l.mood() == Mood::Working);
    CHECK(f.count(Fx::LarkWarning) == 0);
    CHECK(f.shots.empty());
    CHECK(l.position().y > 5.5f);
    CHECK(l.position().y < 9.5f);
    f.me.feet = {21, 0, -10.5f};
    const float seen = f.until([&] { return l.mood() == Mood::Hostile; }, 10.0f);
    MESSAGE("saw after " << seen << " s");
    REQUIRE(seen >= 0.0f);
    for (float t = 0; t < 20.0f; t += kDt) {
        f.step();
        CHECK_UNARY(f.yard.arena.contains(l.position()));
        CHECK_UNARY(l.position().y > 4.0f);
        CHECK_UNARY(l.position().y < 13.0f);
    }
}

TEST_CASE("a Lark warns, then walks twelve pairs of shots along one straight line") {
    LarkFight f;
    REQUIRE(f.until([&] { return f.lark.warning(); }, 15.0f) >= 0.0f);
    CHECK(f.shots.empty());
    CHECK(f.count(Fx::LarkWarning) == 1);
    const float warned = f.until([&] { return f.lark.diving(); }, 2.0f);
    CHECK(warned == doctest::Approx(0.8f).epsilon(0.05));
    const vec3 stood = f.me.feet;
    f.me.velocity = {0, 0, 5}; // walks off the line; it must not follow
    REQUIRE(f.until([&] { return f.lark.climbing(); }, 8.0f) >= 0.0f);
    REQUIRE(f.shots.size() == 24);
    const vec3 first = 0.5f * (lands(f.shots[0]) + lands(f.shots[1])), last = 0.5f * (lands(f.shots[22]) + lands(f.shots[23]));
    const vec3 way = glm::normalize(last - first);
    MESSAGE("shots over " << flat(first, last) << " m of ground in " << f.shots.back().time - f.shots[0].time << " s");
    CHECK(flat(first, last) == doctest::Approx(11.0f).epsilon(0.1));
    int close = 0;
    for (size_t i = 0; i < 24; i += 2) {
        const vec3 at = 0.5f * (lands(f.shots[i]) + lands(f.shots[i + 1]));
        const vec3 off = at - stood;
        CHECK(std::abs(off.x * way.z - off.z * way.x) < 0.15f); // through where you stood
        CHECK(f.shots[i].damage == doctest::Approx(4.0f));
        CHECK(flat(lands(f.shots[i]), lands(f.shots[i + 1])) < 0.6f);
        close += flat(at, stood) < 1.0f;
    }
    CHECK(close == 2); // what standing still would cost
}

TEST_CASE("a Lark climbs away after its pass and takes its time before the next") {
    LarkFight f;
    REQUIRE(f.until([&] { return f.lark.climbing(); }, 20.0f) >= 0.0f);
    const float ended = f.time;
    float highest = 0.0f;
    const float again = f.until([&] { highest = std::max(highest, f.lark.position().y); return f.lark.warning(); }, 20.0f);
    MESSAGE("climbed to " << highest << " m, next warning after " << again << " s");
    CHECK(highest > 11.0f);
    CHECK(highest < 13.5f);
    CHECK(again >= 5.9f);
    CHECK(f.time - ended < 14.0f);
}

TEST_CASE("a Lark does not dive while something solid is over you") {
    LarkFight f;
    const Entity roof = f.world.create(Transform{f.me.feet + vec3(0, 3.2f, 0), quat(1, 0, 0, 0), vec3(4.0f, 0.2f, 4.0f)}, "Roof");
    RigidBody rb = RigidBody::fixed();
    rb.layer = kLayerWorld;
    f.world.add<RigidBody>(roof, rb);
    f.world.add<CollisionShape>(roof, CollisionShape::box(vec3(0.5f)));
    f.physics.sync();
    f.run(20.0f);
    CHECK(f.count(Fx::LarkWarning) == 0);
    CHECK(f.shots.empty());
    f.me.feet += vec3(4, 0, 0);
    CHECK(f.until([&] { return f.lark.warning(); }, 15.0f) >= 0.0f);
}

TEST_CASE("a Lark that loses a fan spins into the ground, and its duct stays on until then") {
    for (const char* fan : {"part_fan_L", "part_fan_R"}) {
        CAPTURE(fan);
        LarkFight f;
        f.run(1.0f);
        const float height = f.lark.position().y, yaw = f.lark.yaw();
        CHECK(f.hit(f.lark, fan, 35).partBroke);
        CHECK_FALSE(f.lark.dead());
        CHECK(f.debris() == 1); // the blades only
        f.run(0.4f);
        CHECK(std::abs(std::remainder(f.lark.yaw() - yaw, math::kTau)) > 0.8f);
        const float fell = f.until([&] { return f.lark.finished(); }, 5.0f);
        MESSAGE("down from " << height << " m after " << fell + 0.4f << " s");
        CHECK(fell > 0.4f);
        CHECK(fell + 0.4f < 2.0f);
        CHECK(f.lark.dead());
        CHECK(f.debris() >= 7); // breaks up into its own parts
        CHECK(f.shots.empty());
        f.run(1.5f);
        for (auto e : f.world.registry().view<Debris, Transform>()) CHECK(f.world.get<Transform>(e).position.y > -0.2f);
    }
}

TEST_CASE("a Lark's camera is its weak spot, and shooting it down ends its dive") {
    LarkFight f;
    REQUIRE(f.until([&] { return f.lark.diving(); }, 20.0f) >= 0.0f);
    CHECK(f.hit(f.lark, "weak_camera", 10).damage == doctest::Approx(25.0f));
    CHECK(f.hit(f.lark, "weak_camera", 10).killed);
    const size_t fired = f.shots.size();
    CHECK(f.until([&] { return f.lark.finished(); }, 4.0f) >= 0.0f);
    CHECK(f.shots.size() == fired);
    CHECK(f.count(Fx::RobotDown) == 1);
}
