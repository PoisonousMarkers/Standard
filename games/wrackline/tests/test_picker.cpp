#include "Fight.h"

using namespace wl;

namespace {
// A Picker 20 m down an empty lane from the player.
struct PickerFight : Fight {
    Robot& picker;
    PickerFight(float away = 20.0f) : picker(add(RobotKind::Picker, {-40.0f + away, 0, -35.0f}, 0.5f * math::kPi, kOpen)) { me.feet = {-40, 0, -35}; }
    float away() const { return flat(picker.position(), me.feet); }
    // Between its back and you, seen from it: 1 when its battery points right at you.
    float shows() const { return glm::dot(-yawForward(picker.yaw()), glm::normalize(vec3(me.feet.x - picker.position().x, 0, me.feet.z - picker.position().z))); }
};
} // namespace

TEST_CASE("a Picker roams until it sees you") {
    Fight f;
    Robot& p = f.add(RobotKind::Picker, {33, 0, -24}, 0.0f, f.yard.arena, f.yard.pickerSpots);
    float travelled = 0.0f;
    vec3 before = p.position();
    for (float t = 0; t < 12.0f; t += kDt) {
        f.step();
        travelled += flat(before, p.position());
        before = p.position();
        CHECK_UNARY(f.yard.arena.contains(p.position()));
    }
    CHECK(p.mood() == Mood::Working);
    CHECK(travelled > 10.0f);
    CHECK(f.pulses.empty());
}

TEST_CASE("a Picker weaves up to you, warns and fires six flat pulses") {
    PickerFight f;
    REQUIRE(f.until([&] { return f.picker.mood() == Mood::Hostile; }, 3.0f) >= 0.0f);
    const float start = f.time;
    float left = 0.0f, right = 0.0f, travelled = 0.0f;
    vec3 before = f.picker.position();
    const float reached = f.until([&] {
        left = std::min(left, f.picker.position().z + 35.0f), right = std::max(right, f.picker.position().z + 35.0f);
        travelled += flat(before, f.picker.position());
        before = f.picker.position();
        return f.picker.warning();
    }, 12.0f);
    MESSAGE("warns " << reached << " s after it saw you, " << f.away() << " m away; weaved from " << left << " to " << right << " m; average " << travelled / (f.time - start) << " m/s");
    REQUIRE(reached >= 0.0f);
    CHECK(right - left > 1.5f);
    CHECK(f.away() == doctest::Approx(5.0f).epsilon(0.1));
    CHECK(f.pulses.empty());
    CHECK(f.count(Fx::PulseCharge) == 1);
    const float warned = f.until([&] { return !f.pulses.empty(); }, 2.0f);
    CHECK(warned == doctest::Approx(0.6f).epsilon(0.05));
    REQUIRE(f.pulses.size() == 6);
    float lo = 10.0f, hi = -10.0f;
    for (const Fight::Shot& s : f.pulses) {
        CHECK(s.damage == doctest::Approx(4.0f));
        CHECK(s.height == doctest::Approx(0.35f).epsilon(0.05));
        CHECK(s.from.y > 0.36f);
        CHECK(std::abs(s.direction.y) < 1e-4f);
        // where it is after 5 m, as an angle from the middle
        const vec3 at = s.from + s.direction * 4.4f - f.picker.position();
        const float angle = std::remainder(std::atan2(-at.x, -at.z) - f.picker.yaw(), math::kTau);
        lo = std::min(lo, angle), hi = std::max(hi, angle);
    }
    CHECK(glm::degrees(hi - lo) == doctest::Approx(40.0f).epsilon(0.08));
}

TEST_CASE("a Picker drives off with its battery toward you, then comes back") {
    PickerFight f;
    REQUIRE(f.until([&] { return f.picker.leaving(); }, 15.0f) >= 0.0f);
    float shown = 0.0f, furthest = 0.0f;
    const float gone = f.until([&] { shown += f.shows() > 0.7f ? kDt : 0.0f; furthest = std::max(furthest, f.away()); return !f.picker.leaving(); }, 5.0f);
    MESSAGE("gone for " << gone << " s, " << furthest << " m away, battery in sight for " << shown << " s");
    CHECK(gone == doctest::Approx(2.0f).epsilon(0.05));
    CHECK(shown > 1.2f);
    CHECK(furthest > 11.0f);
    const size_t fired = f.pulses.size();
    CHECK(f.until([&] { return f.pulses.size() > fired; }, 10.0f) >= 0.0f);
}

TEST_CASE("a Picker loses three pulses with each side, and rams without any") {
    PickerFight f;
    CHECK(f.hit(f.picker, "part_emitter_L", 30).partBroke);
    REQUIRE(f.until([&] { return !f.pulses.empty(); }, 15.0f) >= 0.0f);
    CHECK(f.pulses.size() == 3);
    CHECK(f.hit(f.picker, "part_emitter_R", 30).partBroke);
    f.pulses.clear();
    CHECK_FALSE(f.picker.dead());
    CHECK(f.until([&] { return f.hurt > 0.0f; }, 15.0f) >= 0.0f);
    CHECK(f.hurt == doctest::Approx(10.0f));
    CHECK(f.pulses.empty());
    f.run(0.5f);
    CHECK(f.hurt == doctest::Approx(10.0f)); // once
}

TEST_CASE("a step aside beats a Picker's ram") {
    PickerFight f;
    f.hit(f.picker, "part_emitter_L", 30);
    f.hit(f.picker, "part_emitter_R", 30);
    REQUIRE(f.until([&] { return f.picker.rushes(); }, 15.0f) >= 0.0f);
    const vec3 way = yawForward(f.picker.yaw());
    f.me.velocity = vec3(-way.z, 0, way.x) * 4.0f;
    f.until([&] { return !f.picker.rushes(); }, 4.0f);
    CHECK(f.hurt == 0.0f);
}

TEST_CASE("a Picker short of a wheel crawls and still fires") {
    PickerFight f(16.0f);
    f.run(0.7f);
    CHECK(f.hit(f.picker, "part_wheel_FL", 25).partBroke);
    CHECK_FALSE(f.picker.dead());
    f.run(1.0f);
    const vec3 before = f.picker.position();
    f.run(1.0f);
    CHECK(flat(before, f.picker.position()) < 1.3f);
    CHECK(flat(before, f.picker.position()) > 0.8f);
    CHECK(f.until([&] { return f.pulses.size() == 6; }, 12.0f) >= 0.0f);
}

TEST_CASE("a Picker shuts down on its belly in pieces of its own") {
    for (const char* part : {"body", "weak_battery"}) {
        CAPTURE(part);
        PickerFight f;
        f.run(1.0f);
        const bool battery = std::string(part) == "weak_battery";
        CHECK(f.hit(f.picker, part, 24.0f).killed == battery);
        if (!battery) CHECK(f.hit(f.picker, part, 40.0f).killed);
        const float down = f.until([&] { return f.picker.finished(); }, 4.0f);
        MESSAGE("lies still after " << down << " s, " << f.debris() << " loose pieces");
        CHECK(down > 0.5f);
        CHECK(down < 2.5f);
        CHECK(f.debris() >= (battery ? 3 : 2));
        CHECK(f.pulses.empty());
        f.run(1.0f);
        for (auto e : f.world.registry().view<Debris, Transform>()) CHECK(f.world.get<Transform>(e).position.y > -0.2f);
    }
}

TEST_CASE("robots take turns: no more than two start an attack in a second") {
    Fight f;
    f.me.feet = {-10, 0, -35};
    const Zone wide{{-59, -39.5f}, {30, -31}};
    for (const float x : {-4.0f, 2.0f}) f.add(RobotKind::Picker, {x, 0, -33.0f}, 0.5f * math::kPi, wide);
    for (const float x : {-30.0f, 8.0f}) f.add(RobotKind::Drover, {x, 0, -35.0f}, x < 0 ? kEast : -kEast, wide);
    f.add(RobotKind::Lark, {10, 9, -35}, 0.0f, wide);
    f.run(25.0f);
    std::vector<float> starts;
    for (const auto& [t, e] : f.log)
        if (e == Fx::PulseCharge || e == Fx::BarrelsSpin || e == Fx::LarkWarning) starts.push_back(t);
    MESSAGE(starts.size() << " attacks in 25 s");
    CHECK(starts.size() > 12);
    for (size_t i = 2; i < starts.size(); ++i) CHECK(starts[i] - starts[i - 2] > 0.99f);
}
