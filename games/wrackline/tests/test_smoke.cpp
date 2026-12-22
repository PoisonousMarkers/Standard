// The fog: what a cloud measures, and what machines do that have one in the way.
#include "Fight.h"
#include "Smoke.h"

using namespace wl;

namespace {
// Machines that have to look through the smoke.
struct Foggy : Fight {
    Smoke smoke;
    Foggy() {
        ctx.smoked = [this](const vec3& from, const vec3& to) { return smoke.blocks(from, to, tuning.gadgets.seesThrough); };
    }
    void fog(const vec3& at, float seconds) {
        smoke.add(at, tuning.gadgets.fogWidth, 0.0f, seconds);
    }
    void stepFoggy() {
        smoke.step(kDt);
        step();
    }
    void runFoggy(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) stepFoggy();
    }
    float untilFoggy(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return t;
            stepFoggy();
        }
        return -1.0f;
    }
};
} // namespace

TEST_CASE("smoke: a cloud grows to its width, stays full and is gone when its time is over") {
    Smoke s;
    s.add({0, 0, 0}, 6.0f, 0.8f, 15.0f);
    REQUIRE(s.clouds().size() == 1);
    CHECK(s.clouds()[0].radius() == doctest::Approx(0.0f));
    float before = 0.0f, most = 0.0f;
    for (int i = 0; i < 48; ++i) {
        s.step(kDt);
        const float r = s.clouds()[0].radius();
        CHECK(r >= before);
        most = std::max(most, r - before);
        before = r;
    }
    CHECK(before == doctest::Approx(3.0f).epsilon(0.001));
    CHECK(most < 0.15f); // no jump
    for (int i = 0; i < static_cast<int>(14.1f * 60.0f); ++i) s.step(kDt);
    REQUIRE(s.clouds().size() == 1); // 14.9 s
    CHECK(s.clouds()[0].radius() == doctest::Approx(3.0f));
    for (int i = 0; i < 9; ++i) s.step(kDt);
    CHECK(s.clouds().empty());
    CHECK(s.through({-5, 1, 0}, {5, 1, 0}) == 0.0f);
}

TEST_CASE("smoke: metres of it on a line, and overlaps count once") {
    Smoke s;
    CHECK(s.through({-9, 0, 0}, {9, 0, 0}) == 0.0f);
    s.add({0, 0, 0}, 6.0f, 0.0f, 15.0f);
    CHECK(s.through({-9, 0, 0}, {9, 0, 0}) == doctest::Approx(6.0f));
    CHECK(s.through({9, 0, 0}, {-9, 0, 0}) == doctest::Approx(6.0f));
    CHECK(s.through({0, 0, 0}, {9, 0, 0}) == doctest::Approx(3.0f));      // from inside
    CHECK(s.through({-1, 0, 0}, {1, 0, 0}) == doctest::Approx(2.0f));     // all of it inside
    CHECK(s.through({-9, 0, 0}, {-4, 0, 0}) == 0.0f);                     // ends before it
    CHECK(s.through({4, 0, 0}, {9, 0, 0}) == 0.0f);                       // begins behind it
    CHECK(s.through({-9, 0, 3.1f}, {9, 0, 3.1f}) == 0.0f);                // past it
    CHECK(s.through({-9, 1.5f, 0}, {9, 1.5f, 0}) == doctest::Approx(2.0f * std::sqrt(9.0f - 2.25f)));
    CHECK(s.through({1, 1, 1}, {1, 1, 1}) == 0.0f);
    s.add({2, 0, 0}, 6.0f, 0.0f, 15.0f);  // half over the first
    CHECK(s.through({-9, 0, 0}, {9, 0, 0}) == doctest::Approx(8.0f));
    s.add({0.5f, 0, 0}, 2.0f, 0.0f, 15.0f); // inside both
    CHECK(s.through({-9, 0, 0}, {9, 0, 0}) == doctest::Approx(8.0f));
    s.add({20, 0, 0}, 4.0f, 0.0f, 15.0f); // on its own
    CHECK(s.through({-9, 0, 0}, {30, 0, 0}) == doctest::Approx(12.0f));
    CHECK(s.through({30, 0, 0}, {-9, 0, 0}) == doctest::Approx(12.0f));
    CHECK(s.blocks({-9, 0, 0}, {9, 0, 0}, 7.9f));
    CHECK_FALSE(s.blocks({-9, 0, 0}, {9, 0, 0}, 8.1f));
    s.clear();
    CHECK_FALSE(s.blocks({-9, 0, 0}, {9, 0, 0}, 0.0f));
}

TEST_CASE("smoke: without any function set nothing is in it") {
    const RobotContext c;
    CHECK_FALSE(c.inSmoke({-9, 0, 0}, {9, 0, 0}));
}

TEST_CASE("smoke: a Drover does not notice you across a cloud, and does when it is gone") {
    Foggy f;
    f.me.feet = {-10, 0, -35};
    Robot& d = f.add(RobotKind::Drover, {-24, 0, -35}, kEast, kOpen);
    f.fog({-17, 0, -35}, 6.0f);
    for (float t = 0; t < 5.9f; t += kDt) {
        f.stepFoggy();
        CHECK_UNARY(d.mood() == Mood::Working);
        CHECK_UNARY(d.notice() == 0.0f);
    }
    const float after = f.untilFoggy([&] { return d.mood() == Mood::Hostile; }, 6.0f);
    MESSAGE("hostile " << after << " s later");
    CHECK(after > 0.1f);
}

TEST_CASE("smoke: a Drover sees you through a wisp of it, not through more") {
    for (const float deep : {0.8f, 2.8f}) {
        Foggy f;
        f.me.feet = {-10, 0, -35};
        Robot& d = f.add(RobotKind::Drover, {-24, 0, -35}, kEast, kOpen);
        // The line goes past the middle of a ball halfway, `deep` metres of it inside.
        const float height = 0.5f * (d.eye().y + f.me.chest().y);
        f.fog({-17, 0, -35 + std::sqrt(9.0f - height * height - 0.25f * deep * deep)}, 100.0f);
        CHECK(f.smoke.through(d.eye(), f.me.chest()) == doctest::Approx(deep).epsilon(0.2));
        f.runFoggy(6.0f);
        CHECK((d.mood() == Mood::Hostile) == (deep < f.tuning.gadgets.seesThrough));
    }
}

TEST_CASE("smoke: in a cloud you are hidden from its edge to its middle, but not from close by") {
    Smoke s;
    s.add({0, 0, 0}, 6.0f, 0.0f, 15.0f);
    const vec3 lark(12, 8, 0);
    for (const float out : {0.0f, 1.0f, 2.0f, 2.5f}) CHECK(s.blocks(lark, {out, 1.1f, 0}, 1.5f)); // also from above
    CHECK_FALSE(s.blocks(lark, {3.2f, 1.1f, 0}, 1.5f));
    CHECK_FALSE(s.blocks({1.2f, 1, 0}, {0, 1, 0}, 1.5f)); // it bumps into you
}

TEST_CASE("smoke: a Bulwark keeps its line where it last saw you, and starts no other while the smoke is there") {
    Foggy f;
    f.widen();
    f.tuning.robots.shellsAfter = 1000.0f; // only the rail here
    f.me.feet = {30, 0, -45};
    Robot& b = f.add(RobotKind::Bulwark, {30, 0, -58}, math::kPi, f.yard.heavy);
    REQUIRE(f.untilFoggy([&] { return b.warning(); }, 20.0f) >= 0.0f);
    f.runFoggy(0.2f);
    REQUIRE(b.warning());
    const vec3 seen = f.me.feet;
    const vec3 to = glm::normalize(seen - b.position());
    f.fog(b.position() + to * 6.5f, 14.0f);
    f.me.velocity = {4, 0, 0}; // off along the smoke; the line must stay
    REQUIRE(f.untilFoggy([&] { return !f.rails.empty(); }, 3.0f) >= 0.0f);
    f.me.velocity = vec3(0.0f);
    const float moved = flat(f.me.feet, seen);
    f.me.feet = seen; // back behind the smoke for good
    const Fight::Shot& shot = f.rails[0];
    const vec3 off = seen - shot.from;
    const float past = std::abs(off.x * shot.direction.z - off.z * shot.direction.x) / glm::length(vec2(shot.direction.x, shot.direction.z));
    MESSAGE("you went " << moved << " m; the line went " << past << " m past where you stood");
    CHECK(moved > 3.0f);
    CHECK(past < 0.8f);
    const int charges = f.count(Fx::RailCharge);
    CHECK(charges == 1);
    const vec3 stands = b.position();
    int blocked = 0, charged = 0;
    while (!f.smoke.clouds().empty()) {
        f.me.feet = f.smoke.clouds()[0].at + (f.smoke.clouds()[0].at - b.position()) * 0.6f; // it drives; keep the cloud between you
        f.me.feet.y = 0.0f;
        const bool hidden = f.smoke.blocks(b.eye(), f.me.chest(), f.tuning.gadgets.seesThrough);
        const int before = f.count(Fx::RailCharge);
        f.stepFoggy();
        blocked += hidden;
        charged += hidden && f.count(Fx::RailCharge) > before;
    }
    MESSAGE("out of sight for " << blocked << " steps; it moved " << flat(stands, b.position()) << " m");
    CHECK(blocked > 500);
    CHECK(charged == 0);
    // And with a clear view it does again.
    for (int i = 0; i < 24; ++i) {
        f.me.feet = f.yard.heavy.clamp(b.position() + yawForward(b.yaw() + math::kTau * static_cast<float>(i) / 24.0f) * 13.0f, 2.0f);
        const vec3 way = f.me.chest() - b.eye();
        if (!f.physics.raycast(Ray{b.eye(), glm::normalize(way)}, glm::length(way), kLayerWorld)) break;
    }
    CHECK(f.untilFoggy([&] { return f.count(Fx::RailCharge) > charges; }, 20.0f) >= 0.0f);
}

TEST_CASE("smoke: a Lark calls its dive off when it loses you while it warns") {
    for (const bool foggy : {false, true}) {
        Foggy f;
        Robot& l = f.add(RobotKind::Lark, {10.0f, 9.0f, -35.0f}, 0.5f * math::kPi, {{-60, -45}, {40, -25}});
        f.me.feet = {-15, 0, -35};
        REQUIRE(f.untilFoggy([&] { return l.warning(); }, 15.0f) >= 0.0f);
        f.runFoggy(0.3f);
        REQUIRE(l.warning());
        if (foggy) f.fog(f.me.feet, 4.0f);
        const float dives = f.untilFoggy([&] { return l.diving(); }, 3.9f);
        CHECK((dives < 0.0f) == foggy);
        CHECK(f.shots.empty());
        if (!foggy) continue;
        CHECK_FALSE(l.warning());
        CHECK(f.untilFoggy([&] { return l.diving(); }, 15.0f) >= 0.0f); // later it does
    }
}

TEST_CASE("smoke: at the edge of a cloud a Lark makes up its mind") {
    for (const float out : {0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f}) {
        CAPTURE(out);
        Foggy f;
        Robot& l = f.add(RobotKind::Lark, {10.0f, 9.0f, -35.0f}, 0.5f * math::kPi, {{-60, -45}, {40, -25}});
        f.me.feet = {-15, 0, -35};
        REQUIRE(f.untilFoggy([&] { return l.mood() == Mood::Hostile; }, 15.0f) >= 0.0f);
        f.fog(f.me.feet + vec3(out, 0, 0), 15.0f);
        const int before = f.count(Fx::LarkWarning);
        f.runFoggy(14.5f);
        CHECK(f.count(Fx::LarkWarning) - before <= 2); // no warning after warning that comes to nothing
        if (out <= 2.0f) CHECK(f.shots.empty());
    }
}
