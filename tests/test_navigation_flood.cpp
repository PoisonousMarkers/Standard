// Rising water on the navmesh: Navigation::setFloodLevel and nearestHighGround.
#include <doctest/doctest.h>
#include "app/Scene.h"
#include "navigation/Navigation.h"
#include "physics/PhysicsComponents.h"
#include <chrono>
#include <filesystem>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

Entity addBox(World& w, const vec3& lo, const vec3& hi) {
    const Entity e = w.create(Transform{(lo + hi) * 0.5f});
    w.add<RigidBody>(e, RigidBody::fixed());
    w.add<CollisionShape>(e, CollisionShape::box((hi - lo) * 0.5f));
    return e;
}

// Stairs of 0.25 m a metre and a half, from 0 m at x = 0 up to 5 m at x = 30, 12 m wide.
void buildStairs(World& w) {
    for (int i = 0; i < 20; ++i) addBox(w, {1.5f * static_cast<float>(i), -2.0f, 0.0f}, {1.5f * static_cast<float>(i + 1), 0.25f * static_cast<float>(i + 1), 12.0f});
}

NavMeshSettings banded() {
    NavMeshSettings s;
    s.bandHeight = 1.0f;
    return s;
}

// The lowest ground there is, looked for along the stairs.
float lowest(const Navigation& nav) {
    for (float x = 0.5f; x < 30.0f; x += 0.25f)
        if (const auto p = nav.nearestPoint({x, 0.25f + x / 6.0f, 6.0f}, vec3(0.12f, 0.4f, 0.12f))) return p->y;
    return 1.0e9f;
}
} // namespace

TEST_CASE("navigation flood: bands close from below and open again as they were") {
    Scene scene;
    buildStairs(scene.world());
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build(banded()));
    const size_t all = nav.polygonCount();
    CHECK(nav.floodedPolygonCount() == 0);
    const std::vector<vec3> before = nav.findPath({1, 0.3f, 6}, {29, 5, 6});
    REQUIRE(before.size() >= 2);

    size_t flooded = 0;
    for (const float level : {1.0f, 2.0f, 3.0f, 4.0f}) {
        CAPTURE(level);
        nav.setFloodLevel(level - 0.01f); // not the whole band yet
        CHECK(nav.floodedPolygonCount() == flooded);
        nav.setFloodLevel(level);
        CHECK(nav.floodedPolygonCount() > flooded);
        flooded = nav.floodedPolygonCount();
        // To within a voxel and the way the band's edge is simplified.
        CHECK(lowest(nav) >= level - 0.3f);
        CHECK(lowest(nav) <= level + 0.4f);
        CHECK(nav.findPath({1, 0.3f, 6}, {29, 5, 6}).empty());
        CHECK_FALSE(nav.findPath({28, 4.8f, 2}, {29, 5, 10}).empty());
    }
    CHECK(nav.polygonCount() == all); // closed, not taken away
    for (const float level : {3.0f, 2.0f, 1.0f, 0.0f}) {
        nav.setFloodLevel(level);
        CHECK(lowest(nav) <= level + 0.4f);
    }
    CHECK(nav.floodedPolygonCount() == 0);
    const std::vector<vec3> after = nav.findPath({1, 0.3f, 6}, {29, 5, 6});
    REQUIRE(after.size() == before.size());
    for (size_t i = 0; i < after.size(); ++i) CHECK(after[i] == before[i]);
}

TEST_CASE("navigation flood: without bands the level does nothing") {
    Scene scene;
    buildStairs(scene.world());
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build());
    nav.setFloodLevel(100.0f);
    CHECK(nav.floodedPolygonCount() == 0);
    CHECK_FALSE(nav.findPath({1, 0.3f, 6}, {29, 5, 6}).empty());
}

TEST_CASE("navigation flood: tiles rebuilt under water stay closed") {
    Scene scene;
    buildStairs(scene.world());
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build(banded()));
    nav.setFloodLevel(2.0f);
    const u32 id = nav.addCylinderObstacle({5, 0, 6}, 0.5f, 3.0f);
    CHECK(nav.updateTiles() > 0);
    CHECK(lowest(nav) >= 1.7f);
    nav.removeObstacle(id);
    CHECK(nav.updateTiles() > 0);
    CHECK(lowest(nav) >= 1.7f);
    nav.setFloodLevel(-1.0f);
    CHECK(lowest(nav) < 0.6f);
    // A level set before the build counts too.
    nav.setFloodLevel(3.0f);
    REQUIRE(nav.build(banded()));
    CHECK(lowest(nav) >= 2.7f);
}

TEST_CASE("navigation flood: a file opens at the level of whoever loads it") {
    const fs::path file = fs::temp_directory_path() / ("sd_flood_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".navmesh");
    {
        Scene scene;
        buildStairs(scene.world());
        REQUIRE(scene.navigation().build(banded()));
        scene.navigation().setFloodLevel(3.0f);
        REQUIRE(scene.navigation().save(file.string()));
    }
    Scene dry;
    REQUIRE(dry.navigation().load(file.string()));
    CHECK(dry.navigation().settings().bandHeight == 1.0f);
    CHECK(dry.navigation().floodedPolygonCount() == 0);
    CHECK(lowest(dry.navigation()) < 0.6f);
    Scene wet;
    wet.navigation().setFloodLevel(2.0f);
    REQUIRE(wet.navigation().load(file.string()));
    CHECK(lowest(wet.navigation()) >= 1.7f);
    fs::remove(file);
}

TEST_CASE("navigation flood: the nearest high ground by walking") {
    Scene scene;
    World& w = scene.world();
    buildStairs(w);
    addBox(w, {2.0f, -2.0f, 14.0f}, {8.0f, 4.0f, 20.0f}); // closer, higher, and no way up
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build(banded()));
    const vec3 from(1.0f, 0.25f, 6.0f);
    const auto up = nav.nearestHighGround(from, 3.0f, 100.0f);
    REQUIRE(up);
    CHECK(up->highEnough);
    CHECK(up->point.y >= 3.0f);
    CHECK(up->point.y < 4.3f);
    CHECK(nav.isReachable(from, up->point));
    CHECK(up->distance > 10.0f);
    CHECK(up->distance < 35.0f);
    // Someone is there already.
    const auto next = nav.nearestHighGround(from, 3.0f, 100.0f, [&](const vec3& p) { return glm::distance(p, up->point) > 1.0f; });
    REQUIRE(next);
    CHECK(glm::distance(next->point, up->point) > 1.0f);
    // Nothing is that high: the best there is.
    const auto top = nav.nearestHighGround(from, 50.0f, 100.0f);
    REQUIRE(top);
    CHECK_FALSE(top->highEnough);
    CHECK(top->point.y > 4.0f);
    CHECK_FALSE(nav.nearestHighGround({200, 0, 200}, 0.0f, 100.0f));
}

TEST_CASE("navigation flood: an agent under water waits and walks on when it falls") {
    Scene scene;
    World& w = scene.world();
    buildStairs(w);
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build(banded()));
    const Entity e = w.create(Transform{{2.0f, 0.5f, 6.0f}});
    w.add<NavAgent>(e);
    const auto run = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) nav.step(kDt);
    };
    REQUIRE(nav.setDestination(e, {28, 5, 6}));
    run(0.5f);
    nav.setFloodLevel(3.0f);
    run(0.2f);
    const vec3 stuck = w.get<Transform>(e).position;
    CHECK(nav.agentCount() == 0);
    run(2.0f);
    CHECK(w.get<Transform>(e).position == stuck);
    nav.setFloodLevel(0.0f);
    run(0.1f);
    CHECK(nav.agentCount() == 1);
    REQUIRE(nav.setDestination(e, {28, 5, 6}));
    run(12.0f);
    CHECK(nav.arrived(e));
    CHECK(w.get<Transform>(e).position.x > 27.0f);

    // The place it is going to goes under: it stops asking for it.
    REQUIRE(nav.setDestination(e, {2, 0.5f, 6}));
    run(1.0f);
    nav.setFloodLevel(2.0f);
    run(12.0f);
    CHECK(nav.arrived(e));
    CHECK(w.get<Transform>(e).position.y >= 1.7f);
}
