#include "YardWorld.h"

using namespace wl;

namespace {
float yawTo(const vec3& from, const vec3& to) { return std::atan2(-(to.x - from.x), -(to.z - from.z)); }
float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

// Runs through a list of points the way a player holding W would.
struct Runner {
    YardWorld y;
    int climbs = 0, slides = 0, jumps = 0;
    float damage = 0.0f, seconds = 0.0f, longestStop = 0.0f, stopped = 0.0f;

    void step() {
        const vec3 before = y.motor->feet();
        y.stepPlayer();
        y.physics.step(kDt);
        climbs += y.ev.climbStarted;
        slides += y.ev.slideStarted;
        jumps += y.ev.jumped;
        damage += y.ev.fallDamage;
        seconds += kDt;
        // Standing still while asking to move is snagging. A climb is not.
        const bool stuck = y.motor->state() != MoveState::Climb && flat(before, y.motor->feet()) < 0.8f * kDt;
        stopped = stuck ? stopped + kDt : 0.0f;
        longestStop = std::max(longestStop, stopped);
    }
    // jumpAt: x at which to press jump on the way (going either way).
    bool to(const vec3& target, bool sprint, bool holdJump = false, float jumpAt = 1.0e9f, float limit = 12.0f) {
        const float before = y.motor->feet().x;
        bool jumped = false;
        for (float t = 0.0f; t < limit; t += kDt) {
            const vec3 feet = y.motor->feet();
            if (flat(feet, target) < 0.5f) return true;
            y.in.yaw = yawTo(feet, target);
            y.in.move = {0, 1};
            y.in.sprint = sprint;
            y.in.jumpHeld = holdJump;
            if (!jumped && jumpAt < 1.0e8f && (before < jumpAt ? feet.x >= jumpAt : feet.x <= jumpAt)) {
                y.in.jumpPressed = jumped = true;
            }
            step();
        }
        const vec3 p = y.motor->feet();
        MESSAGE("gave up at " << p.x << " " << p.y << " " << p.z << ", " << moveStateName(y.motor->state()));
        return false;
    }
};
} // namespace

TEST_CASE("every start is on open ground in its own area") {
    YardWorld y;
    for (int i = 0; i < static_cast<int>(wl::Area::Count); ++i) {
        const wl::Area a = static_cast<wl::Area>(i);
        const Spot s = y.yard.start(a);
        CAPTURE(std::string(areaName(a)));
        CHECK(y.yard.areaAt(s.position) == a);
        y.place(s.position, s.yaw);
        CHECK(y.motor->grounded());
        CHECK(y.motor->feet().y == doctest::Approx(0.0f).epsilon(0.03));
        CHECK(flat(y.motor->feet(), s.position) < 0.05f); // nothing pushed it
        // Free to walk forward from there.
        y.in.move = {0, 1};
        for (int k = 0; k < 40; ++k) y.stepPlayer();
        CHECK(flat(y.motor->feet(), s.position) > 1.1f); // the firing lane has its counter there
    }
}

TEST_CASE("every bandage lies on open ground, away from where you start") {
    YardWorld y;
    REQUIRE_FALSE(y.yard.bandageSpots.empty());
    for (const vec3& p : y.yard.bandageSpots) {
        CAPTURE(p.x);
        CAPTURE(p.z);
        y.place(p);
        CHECK(y.motor->grounded());
        CHECK(y.motor->feet().y == doctest::Approx(0.0f).epsilon(0.03));
        CHECK(flat(y.motor->feet(), p) < 0.05f); // nothing pushed it
        for (int a = 0; a < static_cast<int>(wl::Area::Count); ++a) CHECK(flat(p, y.yard.start(static_cast<wl::Area>(a)).position) > 1.5f);
    }
}

TEST_CASE("the course can be run from start to end without getting stuck") {
    Runner r;
    const Spot s = r.y.yard.start(wl::Area::Course);
    r.y.place(s.position, s.yaw);
    // First leg: over the hurdles, under the low roof, round the tall wall.
    for (const float wall : {-47.0f, -41.0f, -35.0f, -28.0f}) {
        CAPTURE(wall);
        REQUIRE(r.to({wall + 3.5f, 0, 17}, true, false, wall - 0.65f));
    }
    CHECK(r.climbs == 4);
    REQUIRE(r.to({-18.5f, 0, 17}, true));
    r.y.in.crouchPressed = true;
    REQUIRE(r.to({-9.2f, 0, 17}, false));
    CHECK(r.slides == 1);
    CHECK(r.y.motor->crouched()); // no room to stand in there
    REQUIRE(r.to({-5, 0, 15.2f}, true));
    CHECK_FALSE(r.y.motor->crouched()); // sprinting gets you up
    REQUIRE(r.to({-1, 0, 15.2f}, true));
    REQUIRE(r.to({10, 0, 20}, true));
    REQUIRE(r.to({18.5f, 0, 29}, true));
    MESSAGE("first leg " << r.seconds << " s, longest stop " << r.longestStop << " s, stamina " << r.y.motor->stamina());
    CHECK(r.longestStop < 0.25f);
    CHECK(r.damage == 0.0f);
    // Second leg: up the ramp, over the 4 m gap jogging and the 6 m gap sprinting, down the long ramp.
    REQUIRE(r.to({-3, 3, 29}, false, true, -0.7f));
    REQUIRE(r.to({-10, 3, 29}, true, true));
    CHECK(r.y.motor->feet().y > 2.7f);
    REQUIRE(r.to({-20, 3, 29}, true, true, -10.7f));
    CHECK(r.y.motor->feet().y > 2.7f);
    REQUIRE(r.to({-46, 0, 29}, true));
    CHECK(r.y.motor->feet().y < 0.1f);
    MESSAGE("whole course " << r.seconds << " s, longest stop " << r.longestStop << " s");
    CHECK(r.longestStop < 0.25f);
    CHECK(r.damage == 0.0f);
}

TEST_CASE("yellow edges can be climbed and red ones cannot") {
    struct Wall { vec3 from, to; bool climbs; };
    const Wall walls[] = {
        {{-37, 0, 17}, {-34.5f, 1.2f, 17}, true},   // tallest low climb
        {{-30, 0, 17}, {-27, 2.0f, 17}, true},      // high climb
        {{-6, 0, 19}, {-3.5f, 2.4f, 19}, false},   // too tall
        {{-28, 0, -13.5f}, {-26, 1.1f, -13.5f}, true}, // pen cover
        {{49.5f, 0, -13.7f}, {46, 1.7f, -13.7f}, true}, // rubble of the ruin
        {{30, 0, 31.5f}, {30, 3.0f, 35}, false},    // drop tower, open side
    };
    for (const Wall& w : walls) {
        CAPTURE(w.from.x);
        YardWorld y;
        y.place(w.from, yawTo(w.from, w.to));
        y.in.move = {0, 1};
        float top = 0.0f;
        bool climbed = false, against = false;
        for (int i = 0; i < 180; ++i) {
            const vec3 before = y.motor->feet();
            y.in.jumpPressed = y.in.jumpHeld = against && !climbed;
            y.stepPlayer();
            against = i > 20 && flat(before, y.motor->feet()) < 0.002f;
            climbed = climbed || y.ev.climbStarted;
            if (y.motor->grounded() && i > 5) top = std::max(top, y.motor->feet().y);
        }
        CHECK(climbed == w.climbs);
        if (w.climbs) CHECK(top == doctest::Approx(w.to.y).epsilon(0.05));
        else CHECK(top < 0.1f);
    }
}

TEST_CASE("the ruin's roof is reached over the rubble") {
    Runner r;
    r.y.place({49.5f, 0, -13.7f}, yawTo({49.5f, 0, -13.7f}, {42, 0, -13.7f}));
    REQUIRE(r.to({46.5f, 1.7f, -13.7f}, false, false, 47.9f));
    REQUIRE(r.to({43, 3.5f, -13.7f}, false, false, 46.1f));
    CHECK(r.y.motor->feet().y == doctest::Approx(3.5f).epsilon(0.03));
}

TEST_CASE("the drop tower's platforms are reached by its ramps") {
    Runner r;
    r.y.place({19, 0, 36}, 0.0f);
    REQUIRE(r.to({31, 3, 36}, false));
    CHECK(r.y.motor->feet().y == doctest::Approx(3.0f).epsilon(0.02));
    REQUIRE(r.to({40, 5, 36}, false));
    CHECK(r.y.motor->feet().y == doctest::Approx(5.0f).epsilon(0.02));
    REQUIRE(r.to({51, 8, 36}, false));
    CHECK(r.y.motor->feet().y == doctest::Approx(8.0f).epsilon(0.02));
}

TEST_CASE("the tank: wade in, swim at the deep end, walk or climb out") {
    Runner r;
    r.y.place({26.5f, 0, 19.5f}, 0.0f);
    REQUIRE(r.to({36, 0, 19.5f}, false));
    CHECK(r.y.motor->state() == MoveState::Ground);
    CHECK(r.y.motor->waterDepth() == doctest::Approx(0.7f).epsilon(0.1));
    REQUIRE(r.to({52, 0, 19.5f}, false));
    CHECK(r.y.motor->state() == MoveState::Swim);
    CHECK(r.y.motor->feet().y > -2.0f);
    // Back out the way it came.
    REQUIRE(r.to({26.5f, 0, 19.5f}, false, false, 1.0e9f, 25.0f));
    CHECK(r.y.motor->feet().y > -0.05f);
    CHECK(r.longestStop < 0.5f);
    // Or over the far edge, straight from the deep water.
    r.y.place({53, -1.5f, 19.5f}, 0.0f);
    REQUIRE(r.to({58, 0, 19.5f}, false, true));
    CHECK(r.y.motor->feet().y > -0.05f);
}

TEST_CASE("robots can walk everywhere they are sent") {
    YardWorld y(true);
    MESSAGE("navmesh " << y.nav.lastBuildMs() << " ms, " << y.nav.polygonCount() << " polygons");
    for (size_t i = 0; i < y.yard.penRoute.size(); ++i) {
        CAPTURE(i);
        const vec3 a = y.yard.penRoute[i], b = y.yard.penRoute[(i + 1) % y.yard.penRoute.size()];
        const auto on = y.nav.nearestPoint(a);
        REQUIRE(on);
        INFO("nearest ", on->x, ", ", on->z);
        CHECK(flat(*on, a) < 0.15f);
        CHECK(std::abs(on->y) < 0.2f);
        CHECK(y.nav.isReachable(a, b));
    }
    for (size_t i = 0; i < y.yard.pickerSpots.size(); ++i) {
        CAPTURE(i);
        const vec3 a = y.yard.pickerSpots[i];
        const auto on = y.nav.nearestPoint(a);
        REQUIRE(on);
        CHECK(flat(*on, a) < 0.15f);
        CHECK(y.nav.isReachable(y.yard.pickerSpots[0], a));
    }
    for (size_t i = 0; i < y.yard.arenaRoute.size(); ++i) {
        CAPTURE(i);
        const auto on = y.nav.nearestPoint(y.yard.arenaRoute[i]);
        REQUIRE(on);
        CHECK(flat(*on, y.yard.arenaRoute[i]) < 0.15f);
        CHECK(y.nav.isReachable(y.yard.arenaRoute[i], y.yard.pickerSpots[0]));
    }
    Navigation wide{y.world, y.physics};
    REQUIRE(wide.build(y.yard.wideNavigation()));
    for (size_t i = 0; i < y.yard.heavyRoute.size(); ++i) {
        CAPTURE(i);
        const vec3 a = y.yard.heavyRoute[i], b = y.yard.heavyRoute[(i + 1) % y.yard.heavyRoute.size()];
        const auto on = wide.nearestPoint(a);
        REQUIRE(on);
        CHECK(flat(*on, a) < 0.15f);
        CHECK(wide.isReachable(a, b));
    }
    // Most of the floor of both fighting areas.
    for (const Zone& z : {y.yard.pen, y.yard.arena}) {
        int free = 0, all = 0;
        for (float x = z.min.x + 1; x < z.max.x; x += 1.0f)
            for (float k = z.min.y + 1; k < z.max.y; k += 1.0f) {
                const auto p = y.nav.nearestPoint({x, 0, k}, {0.3f, 0.5f, 0.3f});
                ++all;
                free += p.has_value();
            }
        CHECK(static_cast<float>(free) / static_cast<float>(all) > 0.75f);
    }
}
