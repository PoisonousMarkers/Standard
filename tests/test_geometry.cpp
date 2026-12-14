#include <doctest/doctest.h>
#include "math/Geometry.h"

using namespace sd;

TEST_CASE("sphere vs AABB contact pushes the sphere out of a wall") {
    AABB wall{{0, 0, -1}, {1, 2, 1}};
    Sphere s{{-0.3f, 1.0f, 0.0f}, 0.5f};
    auto c = geom::contact(s, wall);
    REQUIRE(c.has_value());
    CHECK(c->normal.x == doctest::Approx(-1.0f));
    CHECK(c->depth == doctest::Approx(0.2f));
    s.center += c->normal * c->depth;
    auto after = geom::contact(s, wall);
    CHECK((!after || after->depth < 1e-4f));
}

TEST_CASE("sphere fully inside a box is pushed out along the shortest axis") {
    AABB box{{-1, -1, -1}, {1, 1, 1}};
    Sphere s{{0.0f, 0.9f, 0.0f}, 0.25f};
    auto c = geom::contact(s, box);
    REQUIRE(c.has_value());
    CHECK(c->normal.y == doctest::Approx(1.0f));
    CHECK(c->depth == doctest::Approx(0.35f));
}

TEST_CASE("no contact when separated") {
    CHECK_FALSE(geom::contact(Sphere{{5, 0, 0}, 1}, AABB{{-1, -1, -1}, {1, 1, 1}}).has_value());
    CHECK_FALSE(geom::contact(Sphere{{5, 0, 0}, 1}, Sphere{{0, 0, 0}, 1}).has_value());
    CHECK_FALSE(geom::overlaps(AABB{{0, 0, 0}, {1, 1, 1}}, AABB{{2, 0, 0}, {3, 1, 1}}));
}

TEST_CASE("AABB vs AABB resolves along the least-overlap axis") {
    AABB a{{0.8f, 0, 0}, {1.8f, 1, 1}};
    AABB b{{0, 0, 0}, {1, 1, 1}};
    auto c = geom::contact(a, b);
    REQUIRE(c.has_value());
    CHECK(c->normal.x == doctest::Approx(1.0f));
    CHECK(c->depth == doctest::Approx(0.2f));
}

TEST_CASE("slide removes only the velocity into the surface") {
    vec3 v = geom::slide({1, 0, -1}, {0, 0, 1});
    CHECK(v.x == doctest::Approx(1.0f));
    CHECK(v.z == doctest::Approx(0.0f));
    vec3 away = geom::slide({0, 0, 1}, {0, 0, 1});
    CHECK(away.z == doctest::Approx(1.0f));
}

TEST_CASE("raycasts hit boxes and spheres at the right distance") {
    Ray r{{0, 0, 5}, {0, 0, -1}};
    auto hb = geom::raycast(r, AABB{{-1, -1, -1}, {1, 1, 1}});
    REQUIRE(hb.has_value());
    CHECK(*hb == doctest::Approx(4.0f));
    auto hs = geom::raycast(r, Sphere{{0, 0, 0}, 1});
    REQUIRE(hs.has_value());
    CHECK(*hs == doctest::Approx(4.0f));
    CHECK_FALSE(geom::raycast(Ray{{0, 5, 5}, {0, 0, -1}}, AABB{{-1, -1, -1}, {1, 1, 1}}).has_value());
}
