#include <doctest/doctest.h>
#include "core/FixedTimestep.h"
#include "math/Geometry.h"

using namespace sd;

namespace {
int drainSteps(FixedTimestep& ts, double frame) {
    ts.advance(frame);
    int n = 0;
    while (ts.step()) ++n;
    return n;
}
} // namespace

TEST_SUITE("edge_cases") {

// ---------------- FixedTimestep ----------------

TEST_CASE("FixedTimestep treats negative frame time as zero") {
    FixedTimestep ts(0.1);
    CHECK(drainSteps(ts, -5.0) == 0);
    CHECK(ts.alpha() == doctest::Approx(0.0));
    CHECK(drainSteps(ts, 0.15) == 1);
    CHECK(ts.alpha() == doctest::Approx(0.5));
}

TEST_CASE("FixedTimestep with zero frame time runs no steps") {
    FixedTimestep ts(1.0 / 60.0);
    for (int i = 0; i < 10; ++i) CHECK(drainSteps(ts, 0.0) == 0);
    CHECK(ts.totalSteps() == 0);
}

TEST_CASE("FixedTimestep spiral-of-death clamp: steps are capped and the backlog is dropped") {
    // 0.25 s per frame cap, 10 ms steps, at most 8 steps: a 0.25 s frame has 25 steps of work.
    FixedTimestep ts(0.01, 0.25, 8);
    CHECK(drainSteps(ts, 10.0) == 8);
    CHECK(ts.alpha() == doctest::Approx(0.0)); // the extra time was discarded
    CHECK(ts.totalSteps() == 8);
    // Nothing carried over to the next frame.
    CHECK(drainSteps(ts, 0.0) == 0);
    // The per-frame step counter reset, so a normal frame runs normally again.
    CHECK(drainSteps(ts, 0.035) == 3);
    CHECK(ts.totalSteps() == 11);
}

TEST_CASE("FixedTimestep frame time is clamped to maxFrameSeconds before accumulating") {
    // Large step cap so only the frame clamp applies: 1 s frame clamped to 0.25 s = 2 steps of 0.1.
    FixedTimestep ts(0.1, 0.25, 100);
    CHECK(drainSteps(ts, 1.0) == 2);
    CHECK(ts.alpha() == doctest::Approx(0.5));
}

TEST_CASE("FixedTimestep alpha stays between 0 and 1 across many uneven frames") {
    FixedTimestep ts(1.0 / 60.0);
    const double frames[] = {0.001, 0.016, 0.033, 0.007, 0.1, 0.0167, 0.05, 0.002};
    for (int round = 0; round < 20; ++round) {
        for (double f : frames) {
            drainSteps(ts, f);
            CHECK(ts.alpha() >= 0.0);
            CHECK(ts.alpha() < 1.0);
        }
    }
}

TEST_CASE("FixedTimestep totalSteps counts every step and setStepSeconds changes the rate") {
    FixedTimestep ts(0.1, 1.0, 100);
    CHECK(ts.stepSeconds() == doctest::Approx(0.1));
    CHECK(drainSteps(ts, 0.55) == 5);
    CHECK(ts.totalSteps() == 5);
    ts.setStepSeconds(0.025);
    CHECK(ts.stepSeconds() == doctest::Approx(0.025));
    // ~0.05 left over + 0.06 new = ~0.11 -> four 25 ms steps (margin avoids rounding at the boundary).
    CHECK(drainSteps(ts, 0.06) == 4);
    CHECK(ts.totalSteps() == 9);
}

TEST_CASE("FixedTimestep step returns false once per frame and then resumes") {
    FixedTimestep ts(0.1, 1.0, 2);
    ts.advance(0.15);
    CHECK(ts.step());
    CHECK_FALSE(ts.step());
    CHECK_FALSE(ts.step()); // still nothing to do
    ts.advance(0.1);
    CHECK(ts.step());
    CHECK_FALSE(ts.step());
}

// ---------------- Geometry ----------------

TEST_CASE("AABB helpers fromCenterHalf center halfExtents and closestPoint agree") {
    AABB b = AABB::fromCenterHalf({1, 2, 3}, {0.5f, 1, 2});
    CHECK(b.min.x == doctest::Approx(0.5f));
    CHECK(b.max.z == doctest::Approx(5.0f));
    CHECK(b.center().y == doctest::Approx(2.0f));
    CHECK(b.halfExtents().z == doctest::Approx(2.0f));
    vec3 c = b.closestPoint({10, 2, -10});
    CHECK(c.x == doctest::Approx(1.5f));
    CHECK(c.y == doctest::Approx(2.0f));
    CHECK(c.z == doctest::Approx(1.0f));
    vec3 inside = b.closestPoint({1, 2, 3});
    CHECK(inside.x == doctest::Approx(1.0f));
}

TEST_CASE("AABB contains is inclusive on its faces") {
    AABB b{{0, 0, 0}, {1, 1, 1}};
    CHECK(b.contains({0, 0, 0}));
    CHECK(b.contains({1, 1, 1}));
    CHECK(b.contains({1, 0.5f, 0}));
    CHECK_FALSE(b.contains({1.0001f, 0.5f, 0.5f}));
    CHECK_FALSE(b.contains({0.5f, -0.0001f, 0.5f}));
}

TEST_CASE("degenerate point AABB contains only its point and overlaps boxes around it") {
    AABB p{{2, 2, 2}, {2, 2, 2}};
    CHECK(p.contains({2, 2, 2}));
    CHECK_FALSE(p.contains({2, 2, 2.01f}));
    CHECK(p.halfExtents().x == doctest::Approx(0.0f));
    CHECK(geom::overlaps(p, p));
    CHECK(geom::overlaps(p, AABB{{1, 1, 1}, {3, 3, 3}}));
    CHECK_FALSE(geom::overlaps(p, AABB{{3, 3, 3}, {4, 4, 4}}));
}

TEST_CASE("raycast hits a degenerate point AABB on its axis") {
    AABB p{{0, 0, 0}, {0, 0, 0}};
    auto hit = geom::raycast(Ray{{-5, 0, 0}, {1, 0, 0}}, p);
    REQUIRE(hit.has_value());
    CHECK(*hit == doctest::Approx(5.0f));
    CHECK_FALSE(geom::raycast(Ray{{-5, 0.1f, 0}, {1, 0, 0}}, p).has_value());
}

TEST_CASE("raycast against a flat zero-thickness AABB hits the plane") {
    AABB wall{{-1, -1, 0}, {1, 1, 0}}; // zero depth along z
    auto hit = geom::raycast(Ray{{0, 0, 4}, {0, 0, -1}}, wall);
    REQUIRE(hit.has_value());
    CHECK(*hit == doctest::Approx(4.0f));
    // A ray in the plane but outside its extent misses.
    CHECK_FALSE(geom::raycast(Ray{{5, 0, 0}, {0, 1, 0}}, wall).has_value());
}

TEST_CASE("zero-length ray direction hits a box only when the origin is inside") {
    AABB b{{-1, -1, -1}, {1, 1, 1}};
    auto inside = geom::raycast(Ray{{0, 0, 0}, {0, 0, 0}}, b);
    REQUIRE(inside.has_value());
    CHECK(*inside == doctest::Approx(0.0f));
    CHECK_FALSE(geom::raycast(Ray{{5, 0, 0}, {0, 0, 0}}, b).has_value());
}

TEST_CASE("zero-length ray direction hits a sphere only when the origin is inside") {
    Sphere s{{0, 0, 0}, 1.0f};
    auto inside = geom::raycast(Ray{{0.2f, 0, 0}, {0, 0, 0}}, s);
    REQUIRE(inside.has_value());
    CHECK(*inside == doctest::Approx(0.0f));
    CHECK_FALSE(geom::raycast(Ray{{3, 0, 0}, {0, 0, 0}}, s).has_value());
}

TEST_CASE("raycasts pointing away from a shape miss it") {
    AABB b{{-1, -1, -1}, {1, 1, 1}};
    Sphere s{{0, 0, 0}, 1.0f};
    CHECK_FALSE(geom::raycast(Ray{{0, 0, 5}, {0, 0, 1}}, b).has_value());
    CHECK_FALSE(geom::raycast(Ray{{0, 0, 5}, {0, 0, 1}}, s).has_value());
}

TEST_CASE("raycast from inside a sphere reports distance zero") {
    Sphere s{{0, 0, 0}, 2.0f};
    auto hit = geom::raycast(Ray{{0.5f, 0, 0}, {1, 0, 0}}, s);
    REQUIRE(hit.has_value());
    CHECK(*hit == doctest::Approx(0.0f));
}

TEST_CASE("raycast grazing a sphere tangentially counts as a hit") {
    Sphere s{{0, 1, 0}, 1.0f};
    auto hit = geom::raycast(Ray{{-5, 0, 0}, {1, 0, 0}}, s);
    REQUIRE(hit.has_value());
    CHECK(*hit == doctest::Approx(5.0f));
    CHECK_FALSE(geom::raycast(Ray{{-5, -0.01f, 0}, {1, 0, 0}}, s).has_value());
}

TEST_CASE("raycast along a box edge is a hit") {
    AABB b{{0, 0, 0}, {1, 1, 1}};
    auto hit = geom::raycast(Ray{{-3, 1, 1}, {1, 0, 0}}, b);
    REQUIRE(hit.has_value());
    CHECK(*hit == doctest::Approx(3.0f));
}

TEST_CASE("touching AABBs overlap with zero contact depth") {
    AABB a{{0, 0, 0}, {1, 1, 1}};
    AABB b{{1, 0, 0}, {2, 1, 1}};
    CHECK(geom::overlaps(a, b));
    auto c = geom::contact(a, b);
    REQUIRE(c.has_value());
    CHECK(c->depth == doctest::Approx(0.0f));
    CHECK(c->normal.x == doctest::Approx(-1.0f));
}

TEST_CASE("concentric spheres contact falls back to an up normal with full depth") {
    Sphere a{{1, 2, 3}, 0.5f};
    Sphere b{{1, 2, 3}, 0.25f};
    auto c = geom::contact(a, b);
    REQUIRE(c.has_value());
    CHECK(c->normal.x == doctest::Approx(0.0f));
    CHECK(c->normal.y == doctest::Approx(1.0f));
    CHECK(c->normal.z == doctest::Approx(0.0f));
    CHECK(c->depth == doctest::Approx(0.75f));
}

TEST_CASE("sphere-sphere contact normal points from b to a and depth is the overlap") {
    Sphere a{{1.5f, 0, 0}, 1.0f};
    Sphere b{{0, 0, 0}, 1.0f};
    auto c = geom::contact(a, b);
    REQUIRE(c.has_value());
    CHECK(c->normal.x == doctest::Approx(1.0f));
    CHECK(c->depth == doctest::Approx(0.5f));
    CHECK_FALSE(geom::contact(Sphere{{2.01f, 0, 0}, 1.0f}, b).has_value());
}

TEST_CASE("spheres exactly touching overlap with zero depth") {
    Sphere a{{2, 0, 0}, 1.0f};
    Sphere b{{0, 0, 0}, 1.0f};
    CHECK(geom::overlaps(a, b));
    auto c = geom::contact(a, b);
    REQUIRE(c.has_value());
    CHECK(c->depth == doctest::Approx(0.0f));
}

TEST_CASE("zero-radius sphere overlaps a box only when its centre is inside") {
    AABB b{{0, 0, 0}, {1, 1, 1}};
    CHECK(geom::overlaps(Sphere{{0.5f, 0.5f, 0.5f}, 0.0f}, b));
    CHECK(geom::overlaps(Sphere{{1, 0.5f, 0.5f}, 0.0f}, b)); // on the face
    CHECK_FALSE(geom::overlaps(Sphere{{1.1f, 0.5f, 0.5f}, 0.0f}, b));
}

TEST_CASE("sphere centred exactly on a box corner gets a contact") {
    AABB b{{0, 0, 0}, {1, 1, 1}};
    auto c = geom::contact(Sphere{{1, 1, 1}, 0.5f}, b);
    REQUIRE(c.has_value());
    CHECK(c->depth > 0.0f);
    CHECK(glm::length(c->normal) == doctest::Approx(1.0f));
}

TEST_CASE("slide with a zero velocity or a parallel velocity is unchanged") {
    vec3 n{0, 1, 0};
    vec3 z = geom::slide(vec3(0.0f), n);
    CHECK(glm::length(z) == doctest::Approx(0.0f));
    vec3 along = geom::slide({3, 0, -2}, n);
    CHECK(along.x == doctest::Approx(3.0f));
    CHECK(along.z == doctest::Approx(-2.0f));
    vec3 away = geom::slide({0, 5, 0}, n);
    CHECK(away.y == doctest::Approx(5.0f));
}

} // TEST_SUITE
