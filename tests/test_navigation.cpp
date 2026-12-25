#include <doctest/doctest.h>
#include "app/Scene.h"
#include "navigation/Navigation.h"
#include "physics/PhysicsComponents.h"
#include "scene/Reflection.h"
#include "scripting/ScriptEngine.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

Entity addBox(World& w, const vec3& centre, const vec3& half) {
    Entity e = w.create(Transform{centre});
    w.add<RigidBody>(e, RigidBody::fixed());
    w.add<CollisionShape>(e, CollisionShape::box(half));
    return e;
}

// 20 x 20 m floor (top at y = 0) split by a 2 m high wall along z = 0 with a 2 m
// wide gap at x in [-1, 1], plus a 4 m tall pillar (an island on top) at (7, 7).
void buildLevel(World& w) {
    addBox(w, {0.0f, -0.5f, 0.0f}, {10.0f, 0.5f, 10.0f});
    addBox(w, {-5.5f, 1.0f, 0.0f}, {4.5f, 1.0f, 0.2f});
    addBox(w, {5.5f, 1.0f, 0.0f}, {4.5f, 1.0f, 0.2f});
    addBox(w, {7.0f, 2.0f, 7.0f}, {1.5f, 2.0f, 1.5f});
}

float pathLength(const std::vector<vec3>& p) {
    float len = 0.0f;
    for (size_t i = 1; i < p.size(); ++i) len += glm::distance(p[i - 1], p[i]);
    return len;
}

// Every segment that crosses z = 0 does so inside the gap.
bool crossesOnlyThroughGap(const std::vector<vec3>& p) {
    for (size_t i = 1; i < p.size(); ++i) {
        const vec3 a = p[i - 1], b = p[i];
        if ((a.z < 0.0f) == (b.z < 0.0f)) continue;
        const float t = a.z / (a.z - b.z);
        const float x = a.x + (b.x - a.x) * t;
        if (std::abs(x) > 1.0f) return false;
    }
    return true;
}

fs::path tempFile(const char* name) {
    return fs::temp_directory_path() /
           (std::string("sd_nav_") + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + name);
}
} // namespace

TEST_CASE("navigation: builds a navmesh from static boxes") {
    Scene scene;
    Navigation& nav = scene.navigation();
    CHECK_FALSE(nav.hasNavMesh());
    CHECK_FALSE(nav.build()); // nothing to build from
    buildLevel(scene.world());
    // A dynamic body is not level geometry.
    Entity crate = scene.world().create(Transform{{-5.0f, 0.5f, -5.0f}});
    scene.world().add<RigidBody>(crate);
    scene.world().add<CollisionShape>(crate, CollisionShape::box(vec3(0.5f)));
    REQUIRE(nav.build());
    CHECK(nav.hasNavMesh());
    CHECK(nav.tileCount() > 0);
    CHECK(nav.polygonCount() > 0);
    for (float x = -9.4f; x <= 9.4f; x += 0.5f)
        for (float z = -9.4f; z <= 9.4f; z += 0.5f) {
            const bool inWall = std::abs(z) < 0.7f && std::abs(x) > 0.6f;
            const bool inPillar = std::abs(x - 7.0f) < 1.9f && std::abs(z - 7.0f) < 1.9f;
            if (inWall || inPillar) continue;
            auto q = nav.nearestPoint({x, 0.0f, z}, vec3(0.1f, 0.5f, 0.1f));
            CHECK_MESSAGE(q.has_value(), "hole at ", x, ", ", z);
        }
    // The floor is walkable at y = 0, the wall and the crate are not in the way of nearest().
    auto p = nav.nearestPoint({3.0f, 0.5f, 5.0f});
    REQUIRE(p);
    CHECK(p->y == doctest::Approx(0.0f).epsilon(0.2));
    // Far away from anything: nothing.
    CHECK_FALSE(nav.nearestPoint({100.0f, 0.0f, 100.0f}));
    nav.clear();
    CHECK_FALSE(nav.hasNavMesh());
}

TEST_CASE("navigation: path goes around a wall through the gap") {
    Scene scene;
    buildLevel(scene.world());
    REQUIRE(scene.navigation().build());
    const vec3 from{-6.0f, 0.0f, -5.0f}, to{-6.0f, 0.0f, 5.0f};
    const std::vector<vec3> path = scene.navigation().findPath(from, to);
    REQUIRE(path.size() >= 3); // at least one corner at the gap
    CHECK(glm::distance(path.front(), from) < 0.3f);
    CHECK(glm::distance(path.back(), to) < 0.3f);
    CHECK(crossesOnlyThroughGap(path));
    CHECK(pathLength(path) > 10.5f); // longer than the straight line through the wall
    CHECK(scene.navigation().isReachable(from, to));

    // Raycast along the surface stops at the wall.
    NavRayHit hit = scene.navigation().raycast(from, to);
    CHECK(hit);
    CHECK(hit.point.z < 0.0f);
    CHECK(hit.point.z > -1.0f);
    CHECK(std::abs(hit.normal.z) > 0.9f);
    CHECK_FALSE(scene.navigation().raycast({-6.0f, 0.0f, -5.0f}, {-2.0f, 0.0f, -3.0f}));
}

TEST_CASE("navigation: unreachable target gives no path") {
    Scene scene;
    buildLevel(scene.world());
    REQUIRE(scene.navigation().build());
    const vec3 top{7.0f, 4.0f, 7.0f}; // pillar top: walkable, but cut off from the floor
    REQUIRE(scene.navigation().nearestPoint(top));
    CHECK(scene.navigation().findPath({-5.0f, 0.0f, -5.0f}, top).empty());
    CHECK_FALSE(scene.navigation().isReachable({-5.0f, 0.0f, -5.0f}, top));
    const std::vector<vec3> partial = scene.navigation().findPath({-5.0f, 0.0f, -5.0f}, top, true);
    CHECK_FALSE(partial.empty()); // to the closest point next to the pillar
    // Off the navmesh entirely.
    CHECK(scene.navigation().findPath({-5.0f, 0.0f, -5.0f}, {50.0f, 0.0f, 50.0f}).empty());
}

TEST_CASE("navigation: a very long way is found to its end") {
    Scene scene;
    World& w = scene.world();
    // Walls 2 m apart that are open at one end and then at the other: some 7 km to walk, more polygons than one search takes.
    addBox(w, {0.0f, -0.5f, 0.0f}, {60.0f, 0.5f, 60.0f});
    for (int i = 0; i < 59; ++i) addBox(w, {i % 2 ? -1.0f : 1.0f, 1.0f, -58.0f + 2.0f * static_cast<float>(i)}, {59.0f, 1.0f, 0.1f});
    REQUIRE(scene.navigation().build());
    const vec3 from{0.0f, 0.0f, -59.0f}, to{0.0f, 0.0f, 59.0f};
    const std::vector<vec3> path = scene.navigation().findPath(from, to);
    REQUIRE_FALSE(path.empty());
    CHECK(glm::distance(path.back(), to) < 0.5f);
    CHECK(pathLength(path) > 5000.0f);
    CHECK(scene.navigation().isReachable(from, to));
}

TEST_CASE("navigation: nearest point and random points within a radius") {
    Scene scene;
    buildLevel(scene.world());
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build());
    auto n = nav.nearestPoint({-3.0f, 1.0f, 0.0f}); // inside the wall: pushed out to the side
    REQUIRE(n);
    CHECK(std::abs(n->z) >= 0.2f + 0.4f - 0.25f);
    CHECK(n->y == doctest::Approx(0.0f).epsilon(0.2));

    nav.setSeed(1234);
    const vec3 centre{-5.0f, 0.0f, -5.0f};
    for (int i = 0; i < 50; ++i) {
        auto p = nav.randomPoint(centre, 2.0f);
        REQUIRE(p);
        const float d = std::hypot(p->x - centre.x, p->z - centre.z);
        CHECK(d <= 2.0f + 1e-3f);
        CHECK(nav.isReachable(centre, *p));
    }
    // Same seed, same sequence.
    nav.setSeed(7);
    const vec3 a = *nav.randomPoint(centre, 3.0f);
    nav.setSeed(7);
    CHECK(glm::distance(a, *nav.randomPoint(centre, 3.0f)) < 1e-5f);
    CHECK(nav.randomPoint());
    CHECK_FALSE(nav.randomPoint({100.0f, 0.0f, 100.0f}, 2.0f));
}

TEST_CASE("navigation: an agent walks to its destination and stops") {
    Scene scene;
    World& w = scene.world();
    buildLevel(w);
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build());
    Entity npc = w.create(Transform{{-6.0f, 0.0f, -5.0f}}, "npc");
    NavAgent agent;
    agent.maxSpeed = 4.0f;
    w.add<NavAgent>(npc, agent);
    CHECK(nav.arrived(npc)); // no destination yet
    CHECK_FALSE(nav.setDestination(w.create(), {0, 0, 0})); // no NavAgent
    const vec3 goal{-6.0f, 0.0f, 5.0f};
    REQUIRE(nav.setDestination(npc, goal)); // before its first step: remembered
    CHECK_FALSE(nav.arrived(npc));

    float minZWallX = 0.0f;
    int steps = 0;
    for (; steps < 60 * 15 && !nav.arrived(npc); ++steps) {
        nav.step(kDt);
        const vec3 p = w.get<Transform>(npc).position;
        if (std::abs(p.z) < 0.3f) minZWallX = std::max(minZWallX, std::abs(p.x));
    }
    CHECK(nav.arrived(npc));
    CHECK(steps < 60 * 15);
    const vec3 end = w.get<Transform>(npc).position;
    CHECK(std::hypot(end.x - goal.x, end.z - goal.z) <= agent.stoppingDistance + 0.15f);
    CHECK(end.y == doctest::Approx(0.0f).epsilon(0.2));
    CHECK(minZWallX < 1.0f); // went through the gap
    CHECK(nav.agentCount() == 1);
    // Stays put once arrived.
    for (int i = 0; i < 60; ++i) nav.step(kDt);
    CHECK(glm::distance(w.get<Transform>(npc).position, end) < 0.3f);

    // stop() mid-way.
    REQUIRE(nav.setDestination(npc, {-6.0f, 0.0f, -5.0f}));
    for (int i = 0; i < 30; ++i) nav.step(kDt);
    CHECK(glm::length(nav.velocity(npc)) > 0.5f);
    nav.stop(npc);
    CHECK(nav.arrived(npc));
    for (int i = 0; i < 60; ++i) nav.step(kDt);
    CHECK(glm::length(nav.velocity(npc)) < 0.05f);

    // Removing the component (or the entity) takes it out of the crowd.
    w.remove<NavAgent>(npc);
    nav.step(kDt);
    CHECK(nav.agentCount() == 0);
}

TEST_CASE("navigation: two agents crossing do not overlap") {
    Scene scene;
    World& w = scene.world();
    addBox(w, {0.0f, -0.5f, 0.0f}, {10.0f, 0.5f, 10.0f});
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build());
    Entity a = w.create(Transform{{-5.0f, 0.0f, 0.0f}});
    Entity b = w.create(Transform{{5.0f, 0.0f, 0.05f}});
    w.add<NavAgent>(a);
    w.add<NavAgent>(b);
    REQUIRE(nav.setDestination(a, {5.0f, 0.0f, 0.0f}));
    REQUIRE(nav.setDestination(b, {-5.0f, 0.0f, 0.0f}));
    float closest = 1e9f;
    for (int i = 0; i < 60 * 10; ++i) {
        nav.step(kDt);
        closest = std::min(closest, glm::distance(w.get<Transform>(a).position, w.get<Transform>(b).position));
    }
    CHECK(closest > 0.8f * (0.4f + 0.4f));
    CHECK(nav.arrived(a));
    CHECK(nav.arrived(b));
}

TEST_CASE("navigation: an obstacle blocks a path until removed") {
    Scene scene;
    buildLevel(scene.world());
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build());
    const vec3 from{-5.0f, 0.0f, -5.0f}, to{-5.0f, 0.0f, 5.0f};
    REQUIRE(nav.isReachable(from, to));
    const u32 id = nav.addBoxObstacle({0.0f, 0.5f, 0.0f}, {1.2f, 0.5f, 0.6f});
    CHECK(nav.obstacleCount() == 1);
    CHECK(nav.isReachable(from, to)); // not applied until the tiles are rebuilt
    CHECK(nav.updateTiles() > 0);
    CHECK_FALSE(nav.isReachable(from, to));
    CHECK(nav.removeObstacle(id));
    CHECK_FALSE(nav.removeObstacle(id));
    nav.step(kDt); // step rebuilds dirty tiles too
    CHECK(nav.isReachable(from, to));

    // A cylinder in the gap does the same.
    nav.addCylinderObstacle({0.0f, 0.0f, 0.0f}, 1.0f, 1.5f);
    nav.updateTiles();
    CHECK_FALSE(nav.isReachable(from, to));
}

TEST_CASE("navigation: a static body added after the build rebuilds its tiles") {
    Scene scene;
    buildLevel(scene.world());
    Navigation& nav = scene.navigation();
    REQUIRE(nav.build());
    const vec3 from{-5.0f, 0.0f, -5.0f}, to{-5.0f, 0.0f, 5.0f};
    REQUIRE(nav.isReachable(from, to));
    Entity plug = addBox(scene.world(), {0.0f, 1.0f, 0.0f}, {1.2f, 1.0f, 0.3f}); // fills the gap
    scene.physics().sync();
    nav.step(kDt);
    CHECK_FALSE(nav.isReachable(from, to));
    scene.world().get<Transform>(plug).position.x = 6.0f; // moved away
    scene.physics().step(kDt);
    nav.step(kDt);
    CHECK(nav.isReachable(from, to));
}

TEST_CASE("navigation: save and load give the same paths") {
    const fs::path file = tempFile("level.navmesh");
    std::vector<vec3> before;
    {
        Scene scene;
        buildLevel(scene.world());
        REQUIRE(scene.navigation().build());
        before = scene.navigation().findPath({-6.0f, 0.0f, -5.0f}, {6.0f, 0.0f, 5.0f});
        REQUIRE_FALSE(before.empty());
        REQUIRE(scene.navigation().save(file.string()));
    }
    Scene other; // no geometry at all: everything comes from the file
    CHECK_FALSE(other.navigation().load((file.string() + ".missing")));
    REQUIRE(other.navigation().load(file.string()));
    CHECK(other.navigation().settings().agentRadius == doctest::Approx(NavMeshSettings{}.agentRadius));
    const std::vector<vec3> after = other.navigation().findPath({-6.0f, 0.0f, -5.0f}, {6.0f, 0.0f, 5.0f});
    REQUIRE(after.size() == before.size());
    for (size_t i = 0; i < before.size(); ++i) CHECK(glm::distance(before[i], after[i]) < 1e-4f);
    fs::remove(file);
    CHECK(Navigation::pathForScene("levels/cave.scene") == "levels/cave.navmesh");
    CHECK(Navigation::pathForScene("levels/cave.scene.json") == "levels/cave.navmesh");
}

TEST_CASE("navigation: NavMeshSource meshes are walkable without physics") {
    Scene scene;
    World& w = scene.world();
    Entity ground = w.create(Transform{{0.0f, -0.5f, 0.0f}, quat(1, 0, 0, 0), {12.0f, 1.0f, 12.0f}});
    w.add<MeshRenderer>(ground);
    w.add<NavMeshSource>(ground, NavMeshSource{"cube"});
    REQUIRE(scene.navigation().build());
    CHECK(scene.navigation().isReachable({-5.0f, 0.0f, -5.0f}, {5.0f, 0.0f, 5.0f}));
    NavMeshSettings s;
    s.includeMeshSources = false;
    CHECK_FALSE(scene.navigation().build(s));
}

TEST_CASE("navigation: Luau bindings") {
    Scene scene;
    buildLevel(scene.world());
    REQUIRE(scene.navigation().build());
    ScriptEngine& scripts = scene.scripts();
    CHECK(scripts.run(R"(
        local p = nav.findPath(vec3(-6, 0, -5), vec3(-6, 0, 5))
        assert(#p >= 3, "path corners")
        assert(nav.isReachable(vec3(-6, 0, -5), vec3(-6, 0, 5)))
        assert(#nav.findPath(vec3(-5, 0, -5), vec3(7, 4, 7)) == 0, "unreachable")
        local n = nav.nearest(vec3(3, 1, 5))
        assert(n ~= nil and math.abs(n.y) < 0.2, "nearest")
        assert(nav.nearest(vec3(100, 0, 100)) == nil)
        local r = nav.randomPoint(vec3(-5, 0, -5), 2)
        assert(r ~= nil and vector.magnitude(vec3(r.x + 5, 0, r.z + 5)) <= 2.001, "random")
        assert(nav.randomPoint() ~= nil)
        assert(nav.raycast(vec3(-6, 0, -5), vec3(-6, 0, 5)) ~= nil)
        local e = world.create("npc", vec3(-6, 0, -5))
        e:addNavAgent({maxSpeed = 5, stoppingDistance = 0.3, avoidance = false})
        assert(nav.arrived(e))
        assert(nav.setDestination(e, vec3(-6, 0, 5)))
        assert(not nav.arrived(e))
    )", "nav_test"));
    Entity npc = scene.world().findByName("npc");
    REQUIRE(scene.world().has<NavAgent>(npc));
    CHECK(scene.world().get<NavAgent>(npc).maxSpeed == doctest::Approx(5.0f));
    CHECK_FALSE(scene.world().get<NavAgent>(npc).avoidance);
    for (int i = 0; i < 60 * 15 && !scene.navigation().arrived(npc); ++i) scene.navigation().step(kDt);
    CHECK(scripts.run(R"(
        local e = world.find("npc")
        assert(nav.arrived(e))
        local v = nav.velocity(e)
        nav.setDestination(e, vec3(-6, 0, -5))
        nav.stop(e)
        assert(nav.arrived(e))
    )", "nav_test2"));
    CHECK_FALSE(scripts.run("nav.setDestination(vec3(0,0,0), vec3(0,0,0))", "bad")); // not an entity
}

TEST_CASE("navigation: NavAgent reflection round trip") {
    registerBuiltinComponents();
    const ComponentInfo* info = components().find("NavAgent");
    REQUIRE(info);
    CHECK(info->category == "Navigation");
    NavAgent a;
    a.radius = 0.6f;
    a.height = 2.2f;
    a.maxSpeed = 6.5f;
    a.acceleration = 20.0f;
    a.stoppingDistance = 0.75f;
    a.avoidance = false;
    a.faceMovement = false;
    Json j;
    info->toJson(&a, j, SerializeContext{});
    NavAgent b;
    info->fromJson(&b, j, SerializeContext{});
    CHECK(a == b);
    CHECK(components().find("NavMeshSource"));
}

TEST_CASE("navigation: time-sliced build matches build() and keeps the old navmesh until done") {
    Scene scene;
    buildLevel(scene.world());
    Navigation& nav = scene.navigation();
    NavMeshSettings s;
    s.tileSize = 16; // several tiles, so it takes several steps
    REQUIRE(nav.build(s));
    const size_t polys = nav.polygonCount();
    std::vector<vec3> tris;
    nav.debugTriangles(tris);
    CHECK(!tris.empty());
    CHECK(tris.size() % 3 == 0);

    nav.clear();
    REQUIRE(nav.beginBuild(s));
    CHECK(nav.building());
    CHECK(nav.buildProgress() == doctest::Approx(0.0f));
    int steps = 0;
    while (!nav.buildStep(0.0f)) { // one tile per step
        ++steps;
        CHECK_FALSE(nav.hasNavMesh()); // not until the end
        CHECK(nav.buildProgress() > 0.0f);
        CHECK(nav.buildProgress() < 1.0f);
    }
    CHECK(steps > 1);
    CHECK_FALSE(nav.building());
    CHECK(nav.buildSucceeded());
    CHECK(nav.polygonCount() == polys);
    CHECK(!nav.findPath({-5.0f, 0.0f, -5.0f}, {5.0f, 0.0f, 5.0f}).empty());

    // A cancelled rebuild leaves the navmesh as it was.
    REQUIRE(nav.beginBuild(s));
    nav.buildStep(0.0f);
    nav.cancelBuild();
    CHECK_FALSE(nav.building());
    CHECK(nav.polygonCount() == polys);
}

TEST_CASE("navigation: changes made while a build is spread over frames are not lost") {
    Scene scene;
    World& w = scene.world();
    buildLevel(w);
    const Entity crate = addBox(w, {-5.0f, 0.5f, -6.0f}, vec3(0.5f));
    Navigation& nav = scene.navigation();
    NavMeshSettings settings;
    settings.tileSize = 16; // several tiles, so it takes several steps
    REQUIRE(nav.beginBuild(settings));
    while (nav.buildProgress() < 0.9f) REQUIRE_FALSE(nav.buildStep(0.0f));
    // Its tiles are built by now: a new pillar, an obstacle, and a crate that is taken away.
    addBox(w, {-6.0f, 1.0f, -3.0f}, {0.8f, 1.0f, 0.8f});
    nav.addBoxObstacle({4.0f, 0.5f, -6.0f}, vec3(0.8f));
    w.destroy(crate);
    w.flushDestroyed();
    scene.physics().sync();
    while (!nav.buildStep(1000.0f)) {}
    REQUIRE(nav.buildSucceeded());
    CHECK(nav.dirtyTileCount() > 0);
    nav.updateTiles();
    CHECK_FALSE(nav.nearestPoint({-6.0f, 0.0f, -3.0f}, vec3(0.1f, 0.3f, 0.1f)));
    CHECK_FALSE(nav.nearestPoint({4.0f, 0.0f, -6.0f}, vec3(0.1f, 0.3f, 0.1f)));
    CHECK(nav.nearestPoint({-5.0f, 0.0f, -6.0f}, vec3(0.1f, 0.3f, 0.1f)));

    // Nothing happened during this one: nothing is left to do.
    REQUIRE(nav.build(settings));
    CHECK(nav.dirtyTileCount() == 0);
}

TEST_CASE("navigation: static bodies are tracked however they change") {
    Scene scene;
    World& w = scene.world();
    buildLevel(w);
    const Entity crate = addBox(w, {-5.0f, 0.5f, -6.0f}, vec3(0.6f));
    Navigation& nav = scene.navigation();
    NavMeshSettings settings;
    settings.layerMask = kLayerDefault;
    REQUIRE(nav.build(settings));
    const auto blocked = [&](const vec3& p) { // the search box touches polygons whose closest point is outside it
        const auto q = nav.nearestPoint(p, vec3(0.1f, 0.3f, 0.1f));
        return !q || glm::distance(vec2(q->x, q->z), vec2(p.x, p.z)) > 0.2f;
    };
    const auto tick = [&] {
        w.flushDestroyed();
        scene.physics().step(kDt);
        nav.step(kDt);
    };
    const vec3 a{-5.0f, 0.0f, -6.0f}, b{-5.0f, 0.0f, 5.0f};
    tick();
    CHECK(blocked(a));
    w.setTransformImmediate(crate, Transform{b + vec3(0.0f, 0.5f, 0.0f)}); // moved
    tick();
    CHECK_FALSE(blocked(a));
    CHECK(blocked(b));
    scene.physics().teleport(crate, Transform{a + vec3(0.0f, 0.5f, 0.0f)});
    nav.step(kDt);
    CHECK(blocked(a));
    CHECK_FALSE(blocked(b));
    w.get<RigidBody>(crate).layer = 1u << 5; // off the navmesh's layers
    tick();
    CHECK_FALSE(blocked(a));
    w.get<RigidBody>(crate).layer = kLayerDefault;
    tick();
    CHECK(blocked(a));
    w.destroy(crate); // counts as gone at once, before the flush
    nav.step(kDt);
    CHECK_FALSE(blocked(a));
    tick();
    CHECK_FALSE(blocked(a));
}
