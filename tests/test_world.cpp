#include <doctest/doctest.h>
#include "scene/World.h"

using namespace sd;

namespace {
struct Health {
    int hp = 3;
};
} // namespace

TEST_CASE("entities get a transform and can carry custom components") {
    World w;
    Entity e = w.create("Hero");
    CHECK(w.valid(e));
    CHECK(w.has<Transform>(e));
    CHECK(w.findByName("Hero") == e);
    w.add<Health>(e, Health{5});
    CHECK(w.get<Health>(e).hp == 5);
    w.remove<Health>(e);
    CHECK_FALSE(w.has<Health>(e));
}

TEST_CASE("destroy is deferred until flush, so it is safe while iterating") {
    World w;
    for (int i = 0; i < 10; ++i) w.add<Health>(w.create(), Health{i});
    for (auto [e, h] : w.view<Health>().each()) {
        if (h.hp % 2 == 0) w.destroy(e);
    }
    CHECK(w.size() == 10);
    w.flushDestroyed();
    CHECK(w.size() == 5);
    int count = 0;
    for (auto [e, h] : w.view<Health>().each()) {
        CHECK(h.hp % 2 == 1);
        ++count;
    }
    CHECK(count == 5);
}

TEST_CASE("snapshotTransforms stores the previous transform for interpolation") {
    World w;
    Entity e = w.create();
    w.get<Transform>(e).position = {1, 0, 0};
    w.snapshotTransforms();
    w.get<Transform>(e).position = {3, 0, 0};
    const auto& prev = w.get<PreviousTransform>(e).value;
    CHECK(prev.position.x == doctest::Approx(1.0f));
    Transform mid = Transform::lerp(prev, w.get<Transform>(e), 0.5f);
    CHECK(mid.position.x == doctest::Approx(2.0f));

    w.setTransformImmediate(e, Transform{{9, 0, 0}});
    CHECK(w.get<PreviousTransform>(e).value.position.x == doctest::Approx(9.0f));
}
