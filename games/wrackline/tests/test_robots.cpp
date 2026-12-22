#include "Fight.h"

using namespace wl;

TEST_CASE("a Lark circles, then calls the others") {
    Fight f;
    Robot& l = f.add(RobotKind::Lark, {39, 7.5f, 5}, 0.0f, f.yard.arena);
    f.run(10.0f);
    CHECK(f.count(Fx::LarkCall) == 0);
    CHECK(l.position().y > 5.5f);
    CHECK(l.position().y < 9.5f);
    f.me.feet = {21, 0, -10.5f};
    const float seen = f.until([&] { return l.mood() == Mood::Hostile; }, 10.0f);
    REQUIRE(seen >= 0.0f);
    const float called = f.until([&] { return f.count(Fx::LarkCall) > 0; }, 10.0f);
    MESSAGE("saw after " << seen << " s, called after " << called << " s");
    CHECK(called >= 2.9f);
    CHECK(called < 5.0f);
    for (float t = 0; t < 10.0f; t += kDt) {
        f.step();
        CHECK_UNARY(f.yard.arena.contains(l.position()));
        CHECK_UNARY(l.position().y > 5.0f);
    }
}

TEST_CASE("a Lark without its fan falls") {
    Fight f;
    Robot& l = f.add(RobotKind::Lark, {30, 7.5f, 5}, 0.0f, f.yard.arena);
    f.run(1.0f);
    CHECK(f.hit(l, "fan ring", 35).partBroke);
    CHECK_FALSE(l.dead()); // 17 of its 45
    const float fell = f.until([&] { return l.finished(); }, 5.0f);
    MESSAGE("down after " << fell << " s");
    CHECK(fell > 0.8f);
    CHECK(fell < 3.0f);
    f.run(1.5f);
    for (auto e : f.world.registry().view<Debris, Transform>()) CHECK(f.world.get<Transform>(e).position.y > -0.2f);
}

TEST_CASE("a Picker runs, drops its load and crawls") {
    Fight f;
    Robot& p = f.add(RobotKind::Picker, {33, 0, -24}, 0.0f, f.yard.arena, f.yard.pickerSpots);
    f.run(4.0f);
    CHECK(p.mood() == Mood::Working);
    f.me.feet = p.position() + vec3(-5, 0, 0);
    f.run(0.5f);
    float travelled = 0.0f, fastest = 0.0f, turns = 0.0f;
    vec3 before = p.position(), way(0.0f);
    for (float t = 0; t < 8.0f; t += kDt) {
        f.step();
        f.me.feet = p.position() + glm::normalize(vec3(f.me.feet.x - p.position().x, 0, f.me.feet.z - p.position().z)) * 7.0f; // chased
        const vec3 d = p.position() - before;
        before = p.position();
        const float step = glm::length(vec2(d.x, d.z));
        travelled += step;
        fastest = std::max(fastest, step / kDt);
        if (step > 0.03f) {
            const vec3 now = d / step;
            if (glm::length(way) > 0.5f) turns += std::acos(math::clamp(glm::dot(now, way), -1.0f, 1.0f));
            way = now;
        }
        CHECK_UNARY(f.yard.arena.contains(p.position()));
    }
    MESSAGE("average " << travelled / 8.0f << " m/s, fastest " << fastest << ", turned " << glm::degrees(turns) << " degrees");
    CHECK(travelled / 8.0f > 3.5f);
    CHECK(fastest < 6.6f);
    CHECK(turns > 3.0f);
    const int before2 = f.debris();
    f.hit(p, "body", 5);
    CHECK(f.debris() == before2 + 1); // its load
    f.hit(p, "body", 5);
    CHECK(f.debris() == before2 + 1); // only once
    CHECK(f.hit(p, "leg", 30).partBroke);
    f.run(1.0f);
    before = p.position();
    f.run(2.0f);
    CHECK(flat(before, p.position()) / 2.0f < 1.3f);
    CHECK(f.hit(p, "hip joint", 30).killed);
}

TEST_CASE("a target board falls and stands up again") {
    Fight f;
    Robot& b = f.add(RobotKind::Board, f.yard.targetSpots[0], 0.5f * math::kPi, f.yard.range);
    f.step();
    f.hit(b, "board", 200);
    CHECK_FALSE(b.dead());
    CHECK(f.hit(b, "board", 50).killed);
    f.run(1.0f);
    CHECK(b.dead());
    f.run(2.0f);
    CHECK_FALSE(b.dead());
    CHECK_FALSE(b.finished());
    CHECK(b.body().core == doctest::Approx(240.0f));
    CHECK(f.count(Fx::BoardDown) == 1);
    CHECK(f.count(Fx::BoardUp) == 1);
    CHECK(f.hit(b, "bullseye", 10).damage == doctest::Approx(25.0f));
}
