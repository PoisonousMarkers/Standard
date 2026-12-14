// Physics depth: joints, shape casts and overlaps, raycastAll, parented bodies,
// debug lines, mesh shapes in scene files, Luau bindings. No GPU or window needed.
#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "physics/PhysicsWorld.h"
#include "render/Mesh.h"
#include "render/MeshLibrary.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace sd;

namespace {

constexpr float kDt = 1.0f / 60.0f;

void run(PhysicsWorld& p, int steps) {
    for (int i = 0; i < steps; ++i) p.step(kDt);
}

Entity addFloor(World& w) {
    Entity e = w.create(Transform{{0.0f, -0.5f, 0.0f}}, "Floor");
    w.add<RigidBody>(e, RigidBody::fixed());
    w.add<CollisionShape>(e, CollisionShape::box({20.0f, 0.5f, 20.0f}));
    return e;
}

Entity addBox(World& w, const vec3& position, const vec3& half = vec3(0.5f), const RigidBody& rb = {}) {
    Entity e = w.create(Transform{position}, "Box");
    w.add<RigidBody>(e, rb);
    w.add<CollisionShape>(e, CollisionShape::box(half));
    return e;
}

Entity addBall(World& w, const vec3& position, float radius = 0.25f, const RigidBody& rb = {}) {
    Entity e = w.create(Transform{position}, "Ball");
    w.add<RigidBody>(e, rb);
    w.add<CollisionShape>(e, CollisionShape::sphere(radius));
    return e;
}

vec3 pos(World& w, Entity e) { return w.get<Transform>(e).position; }

} // namespace

TEST_SUITE("physics joints") {

TEST_CASE("a hinge turns about its axis and respects its limits") {
    World w;
    PhysicsWorld p(w);
    p.setGravity(vec3(0.0f));
    // A 1 x 2 x 0.1 door hinged to the world along its left edge.
    Entity door = addBox(w, {0.5f, 1.0f, 0.0f}, {0.5f, 1.0f, 0.05f});
    PhysicsJoint hinge = PhysicsJoint::hinge(kNullEntity, {-0.5f, 0.0f, 0.0f}, {0, 1, 0});
    hinge.limited = true;
    hinge.minLimit = -30.0f;
    hinge.maxLimit = 30.0f;
    w.add<PhysicsJoint>(door, hinge);
    p.sync();
    REQUIRE(p.hasJoint(door));
    CHECK(p.jointCount() == 1);

    p.setAngularVelocity(door, {0.0f, 6.0f, 0.0f}); // swing hard toward +angle
    float maxAngle = 0.0f;
    for (int i = 0; i < 120; ++i) {
        p.step(kDt);
        maxAngle = std::max(maxAngle, std::abs(p.jointPosition(door)));
        // The hinge line stays put: the door's left edge is at the origin.
        const Transform& t = w.get<Transform>(door);
        const vec3 edge = t.position + t.rotation * vec3(-0.5f, 0.0f, 0.0f);
        CHECK(glm::length(edge - vec3(0.0f, 1.0f, 0.0f)) < 0.03f);
    }
    CHECK(maxAngle > 25.0f);
    CHECK(maxAngle < 33.0f);
    // It only ever rotated about Y.
    const vec3 up = w.get<Transform>(door).rotation * vec3(0, 1, 0);
    CHECK(up.y > 0.999f);
}

TEST_CASE("a hinge motor spins a turntable at its speed") {
    World w;
    PhysicsWorld p(w);
    Entity table = addBox(w, {0.0f, 0.5f, 0.0f}, {1.5f, 0.1f, 1.5f}, RigidBody::dynamic(20.0f));
    PhysicsJoint j = PhysicsJoint::hinge(kNullEntity, {0, 0, 0}, {0, 1, 0});
    j.motor = true;
    j.motorSpeed = 90.0f; // degrees per second
    w.add<PhysicsJoint>(table, j);
    run(p, 60);
    CHECK(p.angularVelocity(table).y == doctest::Approx(glm::radians(90.0f)).epsilon(0.05));
    CHECK(pos(w, table).y == doctest::Approx(0.5f).epsilon(0.01)); // gravity doesn't pull it off

    // Motor edits apply in place (no rebuild): reverse it.
    w.get<PhysicsJoint>(table).motorSpeed = -45.0f;
    run(p, 60);
    CHECK(p.angularVelocity(table).y == doctest::Approx(glm::radians(-45.0f)).epsilon(0.05));
    w.get<PhysicsJoint>(table).motor = false;
    run(p, 1);
    CHECK(p.hasJoint(table));
}

TEST_CASE("a slider keeps its body on the axis, within limits, without turning") {
    World w;
    PhysicsWorld p(w);
    Entity drawer = addBox(w, {0.0f, 2.0f, 0.0f}, vec3(0.3f));
    PhysicsJoint j = PhysicsJoint::slider(kNullEntity, {1, 0, 0});
    j.limited = true;
    j.minLimit = -1.0f;
    j.maxLimit = 1.0f;
    w.add<PhysicsJoint>(drawer, j);
    for (int i = 0; i < 90; ++i) {
        p.addForce(drawer, {30.0f, 20.0f, -15.0f});
        p.addTorque(drawer, {1.0f, 2.0f, 3.0f});
        p.step(kDt);
    }
    const Transform& t = w.get<Transform>(drawer);
    CHECK(t.position.y == doctest::Approx(2.0f).epsilon(0.01));
    CHECK(std::abs(t.position.z) < 0.01f);
    CHECK(t.position.x == doctest::Approx(1.0f).epsilon(0.03)); // pushed to the +1 m limit
    CHECK(std::abs(glm::dot(t.rotation, quat(1, 0, 0, 0))) > 0.999f);
    CHECK(p.jointPosition(drawer) == doctest::Approx(1.0f).epsilon(0.03));

    // Motor on a slider drives it back.
    w.get<PhysicsJoint>(drawer).motor = true;
    w.get<PhysicsJoint>(drawer).motorSpeed = -2.0f;
    run(p, 90);
    CHECK(w.get<Transform>(drawer).position.x == doctest::Approx(-1.0f).epsilon(0.03));
}

TEST_CASE("a distance joint keeps a pendulum at its length; a rope allows slack") {
    World w;
    PhysicsWorld p(w);
    // Ball 2 m below a world point, pushed sideways: it swings on a 2 m rod.
    Entity ball = addBall(w, {0.0f, 3.0f, 0.0f});
    w.add<PhysicsJoint>(ball, PhysicsJoint::distance(kNullEntity, -1.0f, -1.0f, vec3(0.0f), {0.0f, 5.0f, 0.0f}));
    p.sync();
    p.setLinearVelocity(ball, {4.0f, 0.0f, 0.0f});
    float maxX = 0.0f;
    for (int i = 0; i < 120; ++i) {
        p.step(kDt);
        CHECK(glm::length(pos(w, ball) - vec3(0, 5, 0)) == doctest::Approx(2.0f).epsilon(0.02));
        maxX = std::max(maxX, std::abs(pos(w, ball).x));
    }
    CHECK(maxX > 0.5f);

    // Slack rope (min 0, max 3) between two balls: the lower one falls until taut.
    Entity top = addBall(w, {5.0f, 5.0f, 0.0f}, 0.25f, RigidBody::kinematic());
    Entity hanging = addBall(w, {5.0f, 4.0f, 0.0f});
    w.add<PhysicsJoint>(hanging, PhysicsJoint::distance(top, 0.0f, 3.0f));
    run(p, 120);
    CHECK(glm::length(pos(w, hanging) - pos(w, top)) == doctest::Approx(3.0f).epsilon(0.02));
    CHECK(pos(w, hanging).y == doctest::Approx(2.0f).epsilon(0.02));
}

TEST_CASE("fixed joints hold bodies together; point and cone joints pivot") {
    World w;
    PhysicsWorld p(w);
    addFloor(w);
    // Fixed to the world: hangs in the air.
    Entity stuck = addBox(w, {-3.0f, 3.0f, 0.0f});
    w.add<PhysicsJoint>(stuck, PhysicsJoint::fixed());
    // Two boxes glued side by side, dropped together onto the floor at an angle.
    Entity a = addBox(w, {0.0f, 3.0f, 0.0f});
    Entity b = addBox(w, {1.2f, 3.0f, 0.0f});
    w.add<PhysicsJoint>(b, PhysicsJoint::fixed(a));
    p.sync();
    p.setAngularVelocity(a, {0.0f, 0.0f, 2.0f});
    run(p, 180);
    CHECK(glm::length(pos(w, stuck) - vec3(-3, 3, 0)) < 0.01f);
    const Transform& ta = w.get<Transform>(a);
    const Transform& tb = w.get<Transform>(b);
    // b is still 1.2 m along a's local +X, with the same orientation.
    CHECK(glm::length(tb.position - (ta.position + ta.rotation * vec3(1.2f, 0, 0))) < 0.03f);
    CHECK(std::abs(glm::dot(ta.rotation, tb.rotation)) > 0.999f);
    CHECK(ta.position.y < 2.0f); // they fell

    // Ball socket: a bar hanging from its top end swings but the end stays put.
    Entity bar = addBox(w, {5.0f, 3.0f, 0.0f}, {0.1f, 1.0f, 0.1f});
    w.add<PhysicsJoint>(bar, PhysicsJoint::point(kNullEntity, {0.0f, 1.0f, 0.0f}));
    // Cone: same, but the bar may swing at most 20 degrees from vertical.
    Entity coned = addBox(w, {8.0f, 3.0f, 0.0f}, {0.1f, 1.0f, 0.1f});
    w.add<PhysicsJoint>(coned, PhysicsJoint::cone(kNullEntity, {0.0f, 1.0f, 0.0f}, {0, 1, 0}, 20.0f));
    p.sync();
    p.setLinearVelocity(bar, {3.0f, 0.0f, 1.0f});
    p.setLinearVelocity(coned, {3.0f, 0.0f, 1.0f});
    float maxSwing = 0.0f, coneSwing = 0.0f;
    for (int i = 0; i < 120; ++i) {
        p.step(kDt);
        const Transform& t = w.get<Transform>(bar);
        CHECK(glm::length(t.position + t.rotation * vec3(0, 1, 0) - vec3(5, 4, 0)) < 0.03f);
        maxSwing = std::max(maxSwing, glm::degrees(std::acos(std::clamp((t.rotation * vec3(0, 1, 0)).y, -1.0f, 1.0f))));
        const Transform& c = w.get<Transform>(coned);
        CHECK(glm::length(c.position + c.rotation * vec3(0, 1, 0) - vec3(8, 4, 0)) < 0.03f);
        coneSwing = std::max(coneSwing, glm::degrees(std::acos(std::clamp((c.rotation * vec3(0, 1, 0)).y, -1.0f, 1.0f))));
    }
    CHECK(maxSwing > 30.0f);
    CHECK(coneSwing > 15.0f);
    CHECK(coneSwing < 23.0f);
}

TEST_CASE("a joint breaks past its force threshold and reports it") {
    World w;
    PhysicsWorld p(w);
    // 10 kg hanging from a point joint: about 98 N. The weak one breaks, the strong one holds.
    Entity weak = addBox(w, {0.0f, 5.0f, 0.0f}, vec3(0.25f), RigidBody::dynamic(10.0f));
    PhysicsJoint j = PhysicsJoint::point(kNullEntity, {0.0f, 0.25f, 0.0f});
    j.breakForce = 50.0f;
    w.add<PhysicsJoint>(weak, j);
    Entity strong = addBox(w, {3.0f, 5.0f, 0.0f}, vec3(0.25f), RigidBody::dynamic(10.0f));
    j.breakForce = 500.0f;
    w.add<PhysicsJoint>(strong, j);

    std::vector<JointBreakEvent> seen;
    p.setJointBreakCallback([&](const JointBreakEvent& ev) { seen.push_back(ev); });
    bool reported = false;
    for (int i = 0; i < 30; ++i) {
        p.step(kDt);
        for (const JointBreakEvent& ev : p.jointBreaks()) reported = reported || ev.entity == weak;
    }
    REQUIRE(seen.size() == 1);
    CHECK(reported);
    CHECK(seen[0].entity == weak);
    CHECK(seen[0].other == kNullEntity);
    CHECK(seen[0].force > 50.0f);
    CHECK(w.get<PhysicsJoint>(weak).broken);
    CHECK_FALSE(p.hasJoint(weak));
    CHECK(pos(w, weak).y < 4.5f); // falling
    CHECK(p.hasJoint(strong));
    CHECK(p.jointForce(strong) == doctest::Approx(98.1f).epsilon(0.1));
    CHECK(pos(w, strong).y == doctest::Approx(5.0f).epsilon(0.01));

    // Clearing `broken` rejoins it where it is now.
    w.get<PhysicsJoint>(weak).broken = false;
    w.get<PhysicsJoint>(weak).breakForce = 0.0f;
    run(p, 1);
    CHECK(p.hasJoint(weak));
}

TEST_CASE("joints go away with their component or either body, and connected bodies don't collide") {
    World w;
    PhysicsWorld p(w);
    p.setGravity(vec3(0.0f));
    // Two overlapping boxes joined by a point joint: without collideConnected they
    // don't push each other apart.
    Entity a = addBox(w, {0.0f, 0.0f, 0.0f});
    Entity b = addBox(w, {0.5f, 0.0f, 0.0f});
    w.add<PhysicsJoint>(b, PhysicsJoint::point(a, {0, 0, 0}));
    run(p, 30);
    CHECK(glm::length(pos(w, a) - vec3(0, 0, 0)) < 0.01f);
    CHECK(glm::length(pos(w, b) - vec3(0.5f, 0, 0)) < 0.01f);
    CHECK_FALSE(p.touching(a, b));

    w.destroyImmediate(a);
    CHECK_FALSE(p.hasJoint(b));
    CHECK(p.jointCount() == 0);
    CHECK(w.has<PhysicsJoint>(b)); // the component stays; it just has nothing to hold

    Entity c = addBox(w, {3.0f, 0.0f, 0.0f});
    w.add<PhysicsJoint>(c, PhysicsJoint::fixed());
    p.sync();
    CHECK(p.hasJoint(c));
    w.remove<PhysicsJoint>(c);
    CHECK_FALSE(p.hasJoint(c));
    w.add<PhysicsJoint>(c, PhysicsJoint::fixed());
    run(p, 1);
    CHECK(p.hasJoint(c));
    w.remove<RigidBody>(c);
    CHECK_FALSE(p.hasJoint(c));
}

TEST_CASE("shape casts find the first body and respect layers, ignore and sensors") {
    World w;
    PhysicsWorld p(w);
    addFloor(w);
    Entity wall = addBox(w, {0.0f, 1.0f, -5.0f}, {2.0f, 1.0f, 0.25f}, RigidBody::fixed(kLayerWall));
    Entity sensor = addBox(w, {0.0f, 1.0f, -2.0f}, {2.0f, 1.0f, 0.25f}, RigidBody::sensor());
    p.sync();

    RayHit hit = p.sphereCast({0.0f, 1.0f, 0.0f}, 0.5f, {0, 0, -1}, 20.0f);
    REQUIRE(hit);
    CHECK(hit.entity == wall);
    CHECK(hit.distance == doctest::Approx(5.0f - 0.25f - 0.5f).epsilon(0.02));
    CHECK(hit.point.z == doctest::Approx(-4.75f).epsilon(0.02));
    CHECK(hit.normal.z == doctest::Approx(1.0f).epsilon(0.02));
    CHECK(hit.layer == kLayerWall);

    CHECK(p.sphereCast({0.0f, 1.0f, 0.0f}, 0.5f, {0, 0, -1}, 20.0f, kLayerAll, kNullEntity, true).entity == sensor);
    CHECK_FALSE(p.sphereCast({0.0f, 1.0f, 0.0f}, 0.5f, {0, 0, -1}, 20.0f, kLayerDefault)); // wall is on kLayerWall
    CHECK_FALSE(p.sphereCast({0.0f, 1.0f, 0.0f}, 0.5f, {0, 0, -1}, 3.0f));                  // too short
    CHECK_FALSE(p.sphereCast({0.0f, 1.0f, 0.0f}, 0.5f, {0, 0, -1}, 20.0f, kLayerAll, wall));

    // A box cast down lands on the floor: its bottom (0.3 below the centre) touches y = 0.
    hit = p.boxCast({8.0f, 5.0f, 8.0f}, vec3(0.3f), quat(1, 0, 0, 0), {0, -1, 0}, 10.0f);
    REQUIRE(hit);
    CHECK(hit.distance == doctest::Approx(4.7f).epsilon(0.02));
    CHECK(hit.normal.y == doctest::Approx(1.0f).epsilon(0.02));

    // Capsule (0.3 radius, 0.5 half height) dropped: lowest point 0.8 below the centre.
    hit = p.capsuleCast({-8.0f, 5.0f, 8.0f}, 0.3f, 0.5f, quat(1, 0, 0, 0), {0, -1, 0}, 10.0f);
    REQUIRE(hit);
    CHECK(hit.distance == doctest::Approx(4.2f).epsilon(0.02));
    // Lying on its side (rotated 90 degrees about Z) it reaches only 0.3 down.
    hit = p.capsuleCast({-8.0f, 5.0f, 8.0f}, 0.3f, 0.5f, glm::angleAxis(glm::radians(90.0f), vec3(0, 0, 1)), {0, -1, 0}, 10.0f);
    REQUIRE(hit);
    CHECK(hit.distance == doctest::Approx(4.7f).epsilon(0.02));

    // Starting inside something: distance 0.
    hit = p.sphereCast({0.0f, 1.0f, -5.0f}, 0.2f, {1, 0, 0}, 5.0f, kLayerWall);
    REQUIRE(hit);
    CHECK(hit.entity == wall);
    CHECK(hit.distance == doctest::Approx(0.0f));
}

TEST_CASE("overlap queries return the bodies touching a shape, by layer and sensor flag") {
    World w;
    PhysicsWorld p(w);
    Entity a = addBall(w, {0.0f, 0.0f, 0.0f}, 0.5f, RigidBody::fixed());
    Entity b = addBall(w, {1.5f, 0.0f, 0.0f}, 0.5f, RigidBody::fixed(kLayerInteractable));
    Entity trigger = addBox(w, {0.0f, 1.5f, 0.0f}, vec3(0.5f), RigidBody::sensor());
    addBall(w, {10.0f, 0.0f, 0.0f}, 0.5f, RigidBody::fixed()); // far away

    std::vector<Entity> all = p.overlapSphere({0.75f, 0.5f, 0.0f}, 1.0f);
    CHECK(all.size() == 3);
    CHECK(std::is_sorted(all.begin(), all.end(), [](Entity x, Entity y) { return static_cast<u32>(x) < static_cast<u32>(y); }));
    CHECK(std::find(all.begin(), all.end(), trigger) != all.end());
    std::vector<Entity> noSensors = p.overlapSphere({0.75f, 0.5f, 0.0f}, 1.0f, kLayerAll, false);
    CHECK(noSensors == std::vector<Entity>{a, b});
    CHECK(p.overlapSphere({0.75f, 0.5f, 0.0f}, 1.0f, kLayerInteractable) == std::vector<Entity>{b});
    CHECK(p.overlapSphere({5.0f, 0.0f, 0.0f}, 1.0f).empty());

    CHECK(p.overlapBox({1.5f, 0.0f, 0.0f}, vec3(0.2f)) == std::vector<Entity>{b});
    // A thin box rotated 45 degrees reaches a, which the unrotated one misses.
    const vec3 half(1.2f, 0.05f, 0.05f);
    CHECK(p.overlapBox({1.3f, 1.3f, 0.0f}, half, quat(1, 0, 0, 0), kLayerAll, false).empty());
    const quat diag = glm::angleAxis(glm::radians(45.0f), vec3(0, 0, 1));
    CHECK(p.overlapBox({0.9f, 0.9f, 0.0f}, half, diag, kLayerAll, false) == std::vector<Entity>{a});
}

TEST_CASE("raycastAll returns every body along the ray, nearest first") {
    World w;
    PhysicsWorld p(w);
    std::vector<Entity> boxes;
    const float zs[4] = {-7.0f, -2.0f, -9.0f, -4.0f};
    for (float z : zs) boxes.push_back(addBox(w, {0.0f, 0.0f, z}, vec3(0.25f), RigidBody::fixed()));
    Entity sensor = addBox(w, {0.0f, 0.0f, -5.5f}, vec3(0.25f), RigidBody::sensor());

    const Ray ray{{0, 0, 0}, {0, 0, -1}};
    std::vector<RayHit> hits = p.raycastAll(ray, 100.0f);
    REQUIRE(hits.size() == 4);
    CHECK(hits[0].entity == boxes[1]);
    CHECK(hits[1].entity == boxes[3]);
    CHECK(hits[2].entity == boxes[0]);
    CHECK(hits[3].entity == boxes[2]);
    for (size_t i = 0; i < hits.size(); ++i) {
        CHECK(hits[i].normal.z == doctest::Approx(1.0f).epsilon(0.01));
        if (i > 0) CHECK(hits[i].distance > hits[i - 1].distance);
    }
    CHECK(hits[0].distance == doctest::Approx(1.75f).epsilon(0.01));

    CHECK(p.raycastAll(ray, 100.0f, kLayerAll, kNullEntity, true).size() == 5);
    CHECK(p.raycastAll(ray, 100.0f, kLayerAll, kNullEntity, true)[2].entity == sensor);
    CHECK(p.raycastAll(ray, 5.0f).size() == 2);
    CHECK(p.raycastAll(ray, 100.0f, kLayerAll, boxes[1]).size() == 3);
    CHECK(p.raycastAll(ray, 100.0f, kLayerWall).empty());
    // The nearest of raycastAll is raycast's hit.
    CHECK(p.raycast(ray, 100.0f).entity == hits[0].entity);
}

TEST_CASE("static and kinematic bodies under a parent follow its world transform") {
    World w;
    PhysicsWorld p(w);
    Entity group = w.create(Transform{{5.0f, 0.0f, 0.0f}, glm::angleAxis(glm::radians(90.0f), vec3(0, 1, 0)), vec3(2.0f)}, "Group");
    Entity shelf = w.create(Transform{{1.0f, 1.0f, 0.0f}}, "Shelf"); // local: 2 m along the group's +X (scaled)
    w.setParent(shelf, group, false);
    w.add<RigidBody>(shelf, RigidBody::fixed());
    w.add<CollisionShape>(shelf, CollisionShape::box(vec3(0.25f)));
    p.sync();
    // Group rotation turns local +X into world -Z, and its scale doubles everything:
    // the shelf sits at (5, 2, -2) with half extents 0.5.
    RayHit hit = p.raycast(Ray{{5.0f, 10.0f, -2.0f}, {0, -1, 0}}, 20.0f);
    REQUIRE(hit);
    CHECK(hit.entity == shelf);
    CHECK(hit.point.y == doctest::Approx(2.5f).epsilon(0.01));
    CHECK_FALSE(p.raycast(Ray{{1.0f, 10.0f, 0.0f}, {0, -1, 0}}, 20.0f)); // not at its local position

    // Moving the parent moves the static child's body at the next step; the
    // child's own (local) Transform is never overwritten.
    w.get<Transform>(group).position.x = 8.0f;
    run(p, 1);
    CHECK(p.raycast(Ray{{8.0f, 10.0f, -2.0f}, {0, -1, 0}}, 20.0f).entity == shelf);
    CHECK(w.get<Transform>(shelf).position == vec3(1.0f, 1.0f, 0.0f));

    // A kinematic child rides along with a moving parent (and carries what's on it).
    Entity platform = w.create(Transform{{0.0f, 0.0f, 0.0f}}, "Platform");
    Entity deck = w.create(Transform{{0.0f, 1.0f, 0.0f}}, "Deck");
    w.setParent(deck, platform, false);
    w.add<RigidBody>(deck, RigidBody::kinematic());
    w.add<CollisionShape>(deck, CollisionShape::box({2.0f, 0.1f, 2.0f}));
    Entity crate = addBox(w, {-20.0f, 1.35f, 0.0f}, vec3(0.25f));
    w.get<Transform>(platform).position = vec3(-20.0f, 0.0f, 0.0f);
    run(p, 30);
    for (int i = 0; i < 60; ++i) {
        w.get<Transform>(platform).position.y += 0.02f;
        p.step(kDt);
    }
    CHECK(p.raycast(Ray{{-21.5f, 10.0f, 0.0f}, {0, -1, 0}}, 20.0f).point.y == doctest::Approx(2.3f).epsilon(0.02));
    CHECK(pos(w, crate).y == doctest::Approx(2.45f).epsilon(0.03));
    CHECK(w.get<Transform>(deck).position == vec3(0.0f, 1.0f, 0.0f));

    // A dynamic body under a parent is taken out of the hierarchy, keeping its pose.
    Entity loose = w.create(Transform{{0.0f, 3.0f, 0.0f}}, "Loose");
    w.setParent(loose, group, false); // world: (5, 6, 0)
    w.add<RigidBody>(loose);
    w.add<CollisionShape>(loose, CollisionShape::sphere(0.25f));
    p.sync();
    CHECK(w.parent(loose) == kNullEntity);
    CHECK(glm::length(pos(w, loose) - vec3(8.0f, 6.0f, 0.0f)) < 1e-4f);
}

TEST_CASE("debug lines draw shapes, contacts and joints in state colours") {
    World w;
    PhysicsWorld p(w);
    std::vector<DebugLine> lines;
    p.debugLines(lines);
    CHECK(lines.empty());

    addFloor(w);
    Entity crate = addBox(w, {0.0f, 0.5f, 0.0f});
    p.setDebugDraw(true);
    CHECK(p.debugDraw());
    run(p, 2);
    p.debugLines(lines);
    // Two boxes (12 edges each) and contact crosses (3 lines each) between them.
    const auto count = [&](const vec4& c) {
        return std::count_if(lines.begin(), lines.end(), [&](const DebugLine& l) { return glm::length(l.color - c) < 0.01f; });
    };
    CHECK(count(vec4(0.62f, 0.62f, 0.62f, 1.0f)) == 12);     // static
    CHECK(count(vec4(0.35f, 1.0f, 0.45f, 1.0f)) == 12);      // awake dynamic
    CHECK(count(vec4(1.0f, 0.2f, 0.2f, 1.0f)) % 3 == 0);
    CHECK(count(vec4(1.0f, 0.2f, 0.2f, 1.0f)) >= 3);         // contact points

    w.add<PhysicsJoint>(crate, PhysicsJoint::hinge(kNullEntity, {0, 0.5f, 0}, {1, 0, 0}));
    run(p, 1);
    lines.clear();
    p.debugLines(lines);
    CHECK(count(vec4(0.2f, 0.95f, 1.0f, 1.0f)) == 1); // hinge axis
    CHECK(count(vec4(1.0f, 0.55f, 0.1f, 1.0f)) == 7); // two anchor crosses + the link

    // A sleeping body turns blue.
    w.remove<PhysicsJoint>(crate);
    run(p, 200);
    CHECK(p.sleeping(crate));
    lines.clear();
    p.debugLines(lines);
    CHECK(count(vec4(0.35f, 0.55f, 1.0f, 1.0f)) == 12);
}

TEST_CASE("hull and mesh shapes are saved by their source and rebuilt on load") {
    // From the built-in library mesh, and from a model file.
    MeshLibrary library;
    MeshData rock = primitives::sphere(0.5f, 8, 4);
    library.setData("rock", rock);
    CHECK(library.data("rock") != nullptr);
    CHECK(library.data("cube") != nullptr);
    CHECK(library.data("nope") == nullptr);

    World w;
    Entity hull = w.create(Transform{{0.0f, 2.0f, 0.0f}}, "Hull");
    w.add<RigidBody>(hull);
    w.add<CollisionShape>(hull, CollisionShape::fromMesh(library, "rock"));
    Entity level = w.create(Transform{{0.0f, 0.0f, 0.0f}, quat(1, 0, 0, 0), vec3(10.0f, 1.0f, 10.0f)}, "Level");
    w.add<RigidBody>(level, RigidBody::fixed());
    w.add<CollisionShape>(level, CollisionShape::fromMesh(library, "plane", CollisionShape::Type::Mesh));
    assets::setRoot(SD_TEST_DATA_DIR);
    Entity model = w.create(Transform{{5.0f, 2.0f, 0.0f}}, "Model");
    w.add<RigidBody>(model, RigidBody::fixed());
    w.add<CollisionShape>(model, CollisionShape::fromModel("cube.glb", CollisionShape::Type::Mesh));
    REQUIRE(w.get<CollisionShape>(hull).geometry);
    REQUIRE(w.get<CollisionShape>(model).geometry);
    CHECK(w.get<CollisionShape>(hull).geometry->source == "mesh:rock");
    CHECK(w.get<CollisionShape>(model).geometry->source == "model:cube.glb");
    CHECK(w.get<CollisionShape>(hull).geometry->points.size() == rock.vertices.size());
    // A model geometry is shared while in use.
    CHECK(CollisionShape::fromModel("cube.glb").geometry == w.get<CollisionShape>(model).geometry);

    SerializeContext ctx;
    ctx.meshes = &library;
    const std::string text = sceneToString(w, {}, ctx);
    CHECK(text.find("\"Geometry\": \"mesh:rock\"") != std::string::npos);
    CHECK(text.find("\"Geometry\": \"model:cube.glb\"") != std::string::npos);

    World loaded;
    REQUIRE(sceneFromString(text, loaded, nullptr, ctx).ok());
    const CollisionShape& h = loaded.get<CollisionShape>(loaded.findByName("Hull"));
    const CollisionShape& l = loaded.get<CollisionShape>(loaded.findByName("Level"));
    const CollisionShape& m = loaded.get<CollisionShape>(loaded.findByName("Model"));
    CHECK(h.type == CollisionShape::Type::ConvexHull);
    REQUIRE(h.geometry);
    CHECK(h.geometry->points == w.get<CollisionShape>(hull).geometry->points);
    CHECK(l.type == CollisionShape::Type::Mesh);
    REQUIRE(l.geometry);
    CHECK(l.geometry->indices == w.get<CollisionShape>(level).geometry->indices);
    REQUIRE(m.geometry);
    CHECK(m.geometry->points.size() == w.get<CollisionShape>(model).geometry->points.size());

    // The loaded shapes work: the hull rests on the mesh plane, a ray hits the model's cube.
    PhysicsWorld p(loaded);
    run(p, 120);
    CHECK(loaded.get<Transform>(loaded.findByName("Hull")).position.y == doctest::Approx(0.5f).epsilon(0.05));
    // (cube.glb's node puts its 2 m cube around (1, 2, 3); the entity adds (5, 2, 0).)
    RayHit hit = p.raycast(Ray{{6.0f, 10.0f, 3.0f}, {0, -1, 0}}, 20.0f);
    CHECK(hit.entity == loaded.findByName("Model"));
    CHECK(hit.point.y == doctest::Approx(5.0f).epsilon(0.01));
    assets::setRoot("");

    // Joints round-trip too, with their other entity remapped.
    World jw;
    Entity ja = jw.create("A");
    Entity jb = jw.create("B");
    PhysicsJoint joint = PhysicsJoint::hinge(ja, {0.1f, 0.2f, 0.3f}, {0, 0, 1});
    joint.limited = true;
    joint.minLimit = -10.0f;
    joint.motor = true;
    joint.motorSpeed = 12.0f;
    joint.breakForce = 99.0f;
    jw.add<PhysicsJoint>(jb, joint);
    World jl;
    jl.create("Existing"); // shifts ids
    REQUIRE(sceneFromString(sceneToString(jw), jl).ok());
    const PhysicsJoint& back = jl.get<PhysicsJoint>(jl.findByName("B"));
    PhysicsJoint expected = joint;
    expected.other = jl.findByName("A");
    CHECK(back == expected);
}

TEST_CASE("Luau: joints and the new queries") {
    World w;
    PhysicsWorld p(w);
    ScriptEngine scripts(w, p);
    addFloor(w);
    Entity a = addBox(w, {0.0f, 3.0f, 0.0f});
    w.get<Name>(a).value = "A";
    Entity b = addBox(w, {2.0f, 3.0f, 0.0f});
    w.get<Name>(b).value = "B";
    Entity door = addBox(w, {5.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 0.05f});
    w.get<Name>(door).value = "Door";

    REQUIRE(scripts.run(R"lua(
        local a, b, door = world.find("A"), world.find("B"), world.find("Door")
        physics.fixed(a, nil)
        physics.distance(b, a, 0, 2.5, { breakForce = 1e6 })
        physics.hinge(door, nil, vec3(-0.5, 0, 0), vec3(0, 1, 0), { min = -20, max = 20 })
        physics.setMotor(door, 90, 100)
    )lua", "joints"));
    REQUIRE(w.has<PhysicsJoint>(b));
    CHECK(w.get<PhysicsJoint>(b).type == PhysicsJoint::Type::Distance);
    CHECK(w.get<PhysicsJoint>(b).other == a);
    CHECK(w.get<PhysicsJoint>(b).maxDistance == doctest::Approx(2.5f));
    CHECK(w.get<PhysicsJoint>(b).breakForce == doctest::Approx(1e6f));
    const PhysicsJoint& dj = w.get<PhysicsJoint>(door);
    CHECK(dj.type == PhysicsJoint::Type::Hinge);
    CHECK(dj.limited);
    CHECK(dj.minLimit == doctest::Approx(-20.0f));
    CHECK(dj.motor);
    CHECK(dj.motorSpeed == doctest::Approx(90.0f));
    CHECK(dj.motorForce == doctest::Approx(100.0f));
    run(p, 120);
    CHECK(p.jointCount() == 3);
    CHECK(glm::length(pos(w, a) - vec3(0, 3, 0)) < 0.01f);                   // fixed to the world
    CHECK(glm::length(pos(w, b) - pos(w, a)) == doctest::Approx(2.5f).epsilon(0.02)); // rope taut
    CHECK(p.jointPosition(door) == doctest::Approx(20.0f).epsilon(0.1));     // motor drove it to the limit

    REQUIRE(scripts.run(R"lua(
        local door = world.find("Door")
        local angle = physics.jointPosition(door)
        assert(angle > 15 and angle < 22, "angle " .. angle)
        assert(physics.jointBroken(door) == false)
        physics.removeJoint(door)

        local hits = physics.raycastAll(vec3(-5, 3, 0), vec3(1, 0, 0), 20)
        assert(#hits == 1 and hits[1].entity == world.find("A"), "raycastAll " .. #hits)
        local s = physics.sphereCast(vec3(0, 10, 0), 0.4, vec3(0, -1, 0), 20)
        assert(s and s.entity == world.find("A"), "sphereCast")
        assert(math.abs(s.distance - (10 - 3.5 - 0.4)) < 0.05, "sphereCast distance " .. s.distance)
        local bc = physics.boxCast(vec3(10, 5, 10), vec3(0.5, 0.5, 0.5), vec3(0, -1, 0), 20)
        assert(bc and bc.entity == world.find("Floor") and math.abs(bc.distance - 4.5) < 0.05, "boxCast")
        local cc = physics.capsuleCast(vec3(10, 5, 10), 0.3, 0.5, vec3(0, -1, 0), 20, world.find("Floor"))
        assert(cc == nil, "capsuleCast ignores the floor")
        local near = physics.overlapSphere(vec3(0, 3, 0), 0.6)
        assert(#near == 1 and near[1] == world.find("A"), "overlapSphere")
        local none = physics.overlapBox(vec3(0, 3, 0), vec3(0.5, 0.5, 0.5), 2)
        assert(#none == 0, "overlapBox layer mask")
        physics.joint("cone", world.find("B"), world.find("A"), { anchor = vec3(0, 0.5, 0), axis = vec3(0, 1, 0), coneAngle = 30 })
    )lua", "queries"));
    CHECK(scripts.errorCount() == 0);
    CHECK_FALSE(w.has<PhysicsJoint>(door));
    CHECK(w.get<PhysicsJoint>(b).type == PhysicsJoint::Type::Cone);
    CHECK(w.get<PhysicsJoint>(b).coneAngle == doctest::Approx(30.0f));

    // Errors are script errors, not crashes.
    CHECK_FALSE(scripts.run("physics.joint('spring', world.find('A'))", "bad kind"));
    CHECK_FALSE(scripts.run("physics.setMotor(world.find('Floor'), 1)", "no joint"));
    CHECK_FALSE(scripts.run("physics.sphereCast(vec3(0,0,0), 1, vec3(0,0,0))", "zero dir"));
}

} // TEST_SUITE
