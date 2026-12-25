// Rigid-body physics (PhysicsWorld over Jolt). No GPU or window needed.
#include <doctest/doctest.h>
#include "physics/CharacterController.h"
#include "physics/PhysicsWorld.h"
#include "render/Mesh.h"
#include "scene/World.h"
#include <cmath>
#include <vector>

using namespace sd;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Static box floor with its top face at y = 0.
Entity addFloor(World& w, float halfSize = 20.0f) {
    Entity e = w.create(Transform{{0.0f, -0.5f, 0.0f}}, "Floor");
    w.add<RigidBody>(e, RigidBody::fixed());
    w.add<CollisionShape>(e, CollisionShape::box({halfSize, 0.5f, halfSize}));
    return e;
}

Entity addBall(World& w, const vec3& position, float radius = 0.5f, const RigidBody& rb = {}) {
    Entity e = w.create(Transform{position}, "Ball");
    w.add<RigidBody>(e, rb);
    w.add<CollisionShape>(e, CollisionShape::sphere(radius));
    return e;
}

Entity addCrate(World& w, const vec3& position, const vec3& half = vec3(0.5f), const RigidBody& rb = {}) {
    Entity e = w.create(Transform{position}, "Crate");
    w.add<RigidBody>(e, rb);
    w.add<CollisionShape>(e, CollisionShape::box(half));
    return e;
}

void run(PhysicsWorld& p, int steps) {
    for (int i = 0; i < steps; ++i) p.step(kDt);
}

bool hasEvent(const std::vector<ContactEvent>& events, ContactEvent::Type type, Entity x, Entity y) {
    for (const ContactEvent& ev : events)
        if (ev.type == type && ((ev.a == x && ev.b == y) || (ev.a == y && ev.b == x))) return true;
    return false;
}

} // namespace

TEST_CASE("physics: a world without bodies allocates nothing and steps for free") {
    World w;
    PhysicsWorld p(w);
    w.create("Just an entity");
    run(p, 10);
    CHECK(p.bodyCount() == 0);
    CHECK(p.activeBodyCount() == 0);
    CHECK(p.contacts().empty());
    CHECK_FALSE(p.raycast(Ray{{0, 5, 0}, {0, -1, 0}}, 100.0f));
    CHECK(p.gravity().y == doctest::Approx(-9.81f));
}

TEST_CASE("physics: a dropped sphere falls and comes to rest on a static floor") {
    World w;
    PhysicsWorld p(w);
    Entity floor = addFloor(w);
    Entity ball = addBall(w, {0.0f, 4.0f, 0.0f}, 0.5f);

    p.step(kDt);
    CHECK(p.bodyCount() == 2);
    CHECK(p.hasBody(ball));
    CHECK(p.hasBody(floor));
    // The Transform is driven by the simulation: it has started to fall.
    CHECK(w.get<Transform>(ball).position.y < 4.0f);
    CHECK(p.linearVelocity(ball).y < 0.0f);

    // Half a second in: free fall, about g * t^2 / 2 = 1.2 m lower.
    run(p, 29);
    CHECK(w.get<Transform>(ball).position.y == doctest::Approx(4.0f - 0.5f * 9.81f * 0.25f).epsilon(0.05));

    run(p, 300);
    const Transform& t = w.get<Transform>(ball);
    CHECK(t.position.y == doctest::Approx(0.5f).epsilon(0.04)); // resting: centre one radius above the floor
    CHECK(std::abs(t.position.x) < 0.01f);
    CHECK(std::abs(t.position.z) < 0.01f);
    CHECK(glm::length(p.linearVelocity(ball)) < 0.05f);
    CHECK(p.sleeping(ball));
    CHECK(p.activeBodyCount() == 0);
    // The floor never moved.
    CHECK(w.get<Transform>(floor).position.y == doctest::Approx(-0.5f));
}

TEST_CASE("physics: what is fixed in place gets its body once, and is looked at again without the tag") {
    World w;
    PhysicsWorld p(w);
    const Entity floor = addFloor(w);
    w.add<FixedInPlace>(floor);
    const Entity ball = addBall(w, {0.0f, 2.0f, 0.0f});
    run(p, 180);
    CHECK(p.bodyCount() == 2);
    CHECK(w.get<Transform>(ball).position.y == doctest::Approx(0.5f).epsilon(0.02));

    // One that comes later is there too, also for a ray before the next step.
    const Entity shelf = w.create(Transform{{5.0f, 1.0f, 0.0f}});
    w.add<FixedInPlace>(shelf);
    w.add<RigidBody>(shelf, RigidBody::fixed());
    w.add<CollisionShape>(shelf, CollisionShape::box(vec3(0.5f)));
    CHECK(p.raycast(Ray{{5.0f, 5.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 10.0f).entity == shelf);

    // Without the tag it can be moved.
    w.remove<FixedInPlace>(shelf);
    w.get<Transform>(shelf).position.x = 8.0f;
    run(p, 1);
    CHECK(p.raycast(Ray{{5.0f, 5.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 10.0f).entity == floor);
    CHECK(p.raycast(Ray{{8.0f, 5.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 10.0f).entity == shelf);

    w.destroyImmediate(floor);
    p.wake(ball);
    run(p, 60);
    CHECK(p.bodyCount() == 2);
    CHECK(w.get<Transform>(ball).position.y < 0.0f);
}

TEST_CASE("physics: gravity can be changed and scaled per body") {
    World w;
    PhysicsWorld p(w);
    p.setGravity({0.0f, 2.0f, 0.0f}); // upward
    Entity riser = addBall(w, {0, 0, 0});
    RigidBody floaty;
    floaty.gravityScale = 0.0f;
    Entity floater = addBall(w, {5, 0, 0}, 0.5f, floaty);
    run(p, 60);
    CHECK(w.get<Transform>(riser).position.y > 0.5f);
    CHECK(w.get<Transform>(floater).position.y == doctest::Approx(0.0f));
}

TEST_CASE("physics: destroying an entity or removing a component removes its body") {
    World w;
    PhysicsWorld p(w);
    addFloor(w);
    Entity a = addBall(w, {0, 2, 0});
    Entity b = addBall(w, {3, 2, 0});
    Entity c = addBall(w, {6, 2, 0});
    p.step(kDt);
    REQUIRE(p.bodyCount() == 4);

    w.destroy(a); // deferred: still there until the flush
    CHECK(p.hasBody(a));
    w.flushDestroyed();
    CHECK_FALSE(p.hasBody(a));
    CHECK(p.bodyCount() == 3);

    w.remove<RigidBody>(b);
    CHECK_FALSE(p.hasBody(b));
    w.remove<CollisionShape>(c);
    CHECK_FALSE(p.hasBody(c));
    CHECK(p.bodyCount() == 1);

    // The entities without a body no longer move, and rays no longer see them.
    const float y = w.get<Transform>(b).position.y;
    run(p, 30);
    CHECK(w.get<Transform>(b).position.y == y);
    CHECK_FALSE(p.raycast(Ray{{3, 10, 0}, {0, -1, 0}}, 9.0f));

    // Adding the component back makes a new body.
    w.add<RigidBody>(b);
    run(p, 30);
    CHECK(p.hasBody(b));
    CHECK(w.get<Transform>(b).position.y < y);

    w.clear();
    CHECK(p.bodyCount() == 0);
    run(p, 2);
}

TEST_CASE("physics: raycast returns the nearest body with distance, point and normal") {
    World w;
    PhysicsWorld p(w);
    Entity floor = addFloor(w);
    Entity far = addCrate(w, {0, 1, -10}, vec3(1.0f), RigidBody::fixed());
    Entity near = addCrate(w, {0, 1, -5}, vec3(1.0f), RigidBody::fixed(kLayerWall));
    Entity ball = addBall(w, {6, 1, -5}, 1.0f, RigidBody::fixed());
    Entity zone = addCrate(w, {0, 1, -2}, vec3(0.5f), RigidBody::sensor());

    // No step yet: the query creates the bodies itself.
    Ray ray{{0, 1, 0}, {0, 0, -1}};
    RayHit hit = p.raycast(ray, 100.0f);
    REQUIRE(hit);
    CHECK(hit.entity == near);
    CHECK(hit.distance == doctest::Approx(4.0f).epsilon(0.001));
    CHECK(hit.point.z == doctest::Approx(-4.0f).epsilon(0.001));
    CHECK(hit.normal.z == doctest::Approx(1.0f));
    CHECK(hit.layer == kLayerWall);

    CHECK_FALSE(p.raycast(ray, 3.0f));                         // too short (and the sensor is skipped)
    CHECK(p.raycast(ray, 100.0f, kLayerDefault).entity == far); // layer mask
    CHECK(p.raycast(ray, 100.0f, kLayerAll, near).entity == far); // ignore
    RayHit sensorHit = p.raycast(ray, 100.0f, kLayerAll, kNullEntity, true);
    CHECK(sensorHit.entity == zone);
    CHECK(sensorHit.distance == doctest::Approx(1.5f).epsilon(0.001));

    RayHit down = p.raycast(Ray{{3, 5, 3}, {0, -1, 0}}, 100.0f);
    CHECK(down.entity == floor);
    CHECK(down.distance == doctest::Approx(5.0f).epsilon(0.001));
    CHECK(down.normal.y == doctest::Approx(1.0f));

    // Sphere: hit point and normal on the curved surface.
    RayHit side = p.raycast(Ray{{6, 1, 0}, {0, 0, -1}}, 100.0f);
    CHECK(side.entity == ball);
    CHECK(side.distance == doctest::Approx(4.0f).epsilon(0.001));
    CHECK(side.normal.z == doctest::Approx(1.0f).epsilon(0.001));

    CHECK_FALSE(p.raycast(Ray{{0, 50, 0}, {0, 1, 0}}, 100.0f)); // nothing up there
}

TEST_CASE("physics: contact begin and end events between two entities") {
    World w;
    PhysicsWorld p(w);
    Entity floor = addFloor(w);
    Entity ball = addBall(w, {0.0f, 2.0f, 0.0f});

    int beginCalls = 0;
    ContactEvent first;
    p.setContactCallback([&](const ContactEvent& ev) {
        if (ev.type == ContactEvent::Type::Begin && beginCalls++ == 0) first = ev;
    });

    bool began = false;
    int stepOfBegin = -1;
    for (int i = 0; i < 120 && !began; ++i) {
        p.step(kDt);
        if (hasEvent(p.contacts(), ContactEvent::Type::Begin, ball, floor)) {
            began = true;
            stepOfBegin = i;
        }
    }
    REQUIRE(began);
    CHECK(stepOfBegin > 20); // it had to fall 1.5 m first (about 0.55 s)
    CHECK(beginCalls == 1);
    CHECK(p.touching(ball, floor));
    CHECK(p.touching(floor, ball));
    // Pairs come ordered by entity id, the normal pointing from a to b.
    CHECK(first.a == floor);
    CHECK(first.b == ball);
    CHECK(first.normal.y == doctest::Approx(1.0f).epsilon(0.01));
    CHECK(std::abs(first.point.y) < 0.1f);
    CHECK(first.speed > 3.0f); // hit at about 5.4 m/s

    // Resting on the floor: no new events.
    run(p, 120);
    CHECK(beginCalls == 1);
    CHECK(p.contacts().empty());

    // Kick it up: the contact ends.
    p.addImpulse(ball, {0.0f, 6.0f, 0.0f});
    bool ended = false;
    for (int i = 0; i < 30 && !ended; ++i) {
        p.step(kDt);
        ended = hasEvent(p.contacts(), ContactEvent::Type::End, ball, floor);
    }
    CHECK(ended);
    CHECK_FALSE(p.touching(ball, floor));
}

TEST_CASE("physics: a sensor reports bodies passing through without blocking them") {
    World w;
    PhysicsWorld p(w);
    Entity zone = addCrate(w, {0, 5, 0}, {2.0f, 0.5f, 2.0f}, RigidBody::sensor());
    Entity ball = addBall(w, {0, 8, 0}, 0.25f);
    bool entered = false, left = false;
    for (int i = 0; i < 180; ++i) {
        p.step(kDt);
        entered = entered || hasEvent(p.contacts(), ContactEvent::Type::Begin, zone, ball);
        left = left || hasEvent(p.contacts(), ContactEvent::Type::End, zone, ball);
    }
    CHECK(entered);
    CHECK(left);
    CHECK(w.get<Transform>(ball).position.y < 0.0f); // fell straight through
}

TEST_CASE("physics: a kinematic body follows its Transform and pushes dynamic bodies") {
    World w;
    PhysicsWorld p(w);
    addFloor(w);
    Entity pusher = addCrate(w, {-3.0f, 0.5f, 0.0f}, vec3(0.5f), RigidBody::kinematic());
    Entity crate = addCrate(w, {0.0f, 0.5f, 0.0f});
    run(p, 30);
    const float crateStart = w.get<Transform>(crate).position.x;
    CHECK(crateStart == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(w.get<Transform>(pusher).position.y == doctest::Approx(0.5f)); // gravity doesn't move it

    // Gameplay moves the Transform 2 m/s to the right for two seconds.
    for (int i = 0; i < 120; ++i) {
        w.get<Transform>(pusher).position.x += 2.0f * kDt;
        p.step(kDt);
        // The Transform stays exactly what gameplay set...
        CHECK(w.get<Transform>(pusher).position.y == 0.5f);
    }
    const float pusherX = w.get<Transform>(pusher).position.x;
    CHECK(pusherX == doctest::Approx(1.0f).epsilon(0.001));
    // ...the body is there too (the ray from above finds it at the new place)...
    RayHit hit = p.raycast(Ray{{pusherX, 5.0f, 0.0f}, {0, -1, 0}}, 10.0f);
    CHECK(hit.entity == pusher);
    CHECK(hit.distance == doctest::Approx(4.0f).epsilon(0.01));
    CHECK(p.raycast(Ray{{-3.0f, 5.0f, 0.0f}, {0, -1, 0}}, 4.4f).entity != pusher);
    // ...and it shoved the crate ahead of it.
    CHECK(w.get<Transform>(crate).position.x > pusherX + 0.9f);

    // Once the Transform stops changing, the body stops too.
    run(p, 30);
    CHECK(glm::length(p.linearVelocity(pusher)) == doctest::Approx(0.0f));
    CHECK(w.get<Transform>(pusher).position.x == pusherX);
}

TEST_CASE("physics: body control: velocity, impulse, force, teleport") {
    World w;
    PhysicsWorld p(w);
    p.setGravity(vec3(0.0f));
    RigidBody rb;
    rb.linearDamping = 0.0f;
    rb.angularDamping = 0.0f;
    rb.mass = 2.0f;
    Entity e = addBall(w, {0, 0, 0}, 0.5f, rb);

    // Usable straight after creation, before the first step.
    p.setLinearVelocity(e, {3.0f, 0.0f, 0.0f});
    CHECK(p.hasBody(e));
    CHECK(p.linearVelocity(e).x == doctest::Approx(3.0f));
    run(p, 60);
    CHECK(w.get<Transform>(e).position.x == doctest::Approx(3.0f).epsilon(0.01));

    p.setLinearVelocity(e, vec3(0.0f));
    p.addImpulse(e, {0.0f, 4.0f, 0.0f}); // 4 kg m/s on 2 kg = 2 m/s
    CHECK(p.linearVelocity(e).y == doctest::Approx(2.0f));

    p.setLinearVelocity(e, vec3(0.0f));
    for (int i = 0; i < 60; ++i) {
        p.addForce(e, {0.0f, 0.0f, 10.0f}); // 10 N on 2 kg for 1 s = 5 m/s
        p.step(kDt);
    }
    CHECK(p.linearVelocity(e).z == doctest::Approx(5.0f).epsilon(0.01));

    p.setAngularVelocity(e, {0.0f, 1.5f, 0.0f});
    CHECK(p.angularVelocity(e).y == doctest::Approx(1.5f));

    p.setLinearVelocity(e, vec3(0.0f));
    p.setAngularVelocity(e, vec3(0.0f));
    Transform there{{10.0f, 20.0f, 30.0f}};
    p.teleport(e, there);
    CHECK(w.get<Transform>(e).position == there.position);
    CHECK(w.get<PreviousTransform>(e).value.position == there.position); // no interpolation smear
    run(p, 5);
    CHECK(w.get<Transform>(e).position.y == doctest::Approx(20.0f));
    CHECK(p.raycast(Ray{{10, 25, 30}, {0, -1, 0}}, 10.0f).entity == e);

    // Writing the Transform directly moves the body as well.
    w.get<Transform>(e).position = {-5.0f, 0.0f, 0.0f};
    run(p, 2);
    CHECK(w.get<Transform>(e).position.x == doctest::Approx(-5.0f));
    CHECK(p.raycast(Ray{{-5, 5, 0}, {0, -1, 0}}, 10.0f).entity == e);

    // No body: harmless.
    Entity plain = w.create();
    p.addImpulse(plain, {1, 1, 1});
    p.setLinearVelocity(plain, {1, 1, 1});
    CHECK(p.linearVelocity(plain) == vec3(0.0f));
    CHECK_FALSE(p.hasBody(plain));
}

TEST_CASE("physics: collision layers decide which bodies collide") {
    World w;
    PhysicsWorld p(w);
    addFloor(w); // kLayerDefault
    RigidBody ghost;
    ghost.layer = kLayerInteractable;
    ghost.collidesWith = kLayerWall; // not the default-layer floor
    Entity through = addBall(w, {0, 1, 0}, 0.5f, ghost);
    Entity resting = addBall(w, {4, 1, 0});
    run(p, 120);
    CHECK(w.get<Transform>(through).position.y < -2.0f);
    CHECK(w.get<Transform>(resting).position.y == doctest::Approx(0.5f).epsilon(0.05));
}

TEST_CASE("physics: continuous bodies don't tunnel through thin walls") {
    World w;
    PhysicsWorld p(w);
    p.setGravity(vec3(0.0f));
    Entity wall = addCrate(w, {0.0f, 0.0f, -10.0f}, {3.0f, 3.0f, 0.05f}, RigidBody::fixed(kLayerWall));
    RigidBody bullet;
    bullet.continuous = true;
    bullet.linearDamping = 0.0f;
    Entity fast = addBall(w, {0.0f, 0.0f, 0.0f}, 0.1f, bullet);
    RigidBody plain;
    plain.linearDamping = 0.0f;
    Entity discrete = addBall(w, {1.0f, 0.0f, 0.3f}, 0.1f, plain);
    // 90 m/s = 1.5 m per step, far more than the wall is thick.
    p.setLinearVelocity(fast, {0.0f, 0.0f, -90.0f});
    p.setLinearVelocity(discrete, {0.0f, 0.0f, -90.0f});
    bool hitWall = false;
    for (int i = 0; i < 30; ++i) {
        p.step(kDt);
        hitWall = hitWall || hasEvent(p.contacts(), ContactEvent::Type::Begin, wall, fast);
    }
    CHECK(hitWall);
    CHECK(w.get<Transform>(fast).position.z > -10.0f);     // stopped by the wall
    CHECK(w.get<Transform>(discrete).position.z < -20.0f); // stepped right over it
}

TEST_CASE("physics: edited components are picked up (shape, scale, type)") {
    World w;
    PhysicsWorld p(w);
    addFloor(w);
    Entity crate = addCrate(w, {0.0f, 0.5f, 0.0f});
    run(p, 60);
    CHECK(w.get<Transform>(crate).position.y == doctest::Approx(0.5f).epsilon(0.02));
    CHECK(p.raycast(Ray{{0, 10, 0}, {0, -1, 0}}, 20.0f).distance == doctest::Approx(9.0f).epsilon(0.01));

    // Twice as tall: the ray from above now hits one metre... the body is rebuilt and pushed out.
    w.get<Transform>(crate).scale = {1.0f, 2.0f, 1.0f};
    w.get<Transform>(crate).position.y = 1.0f;
    run(p, 60);
    CHECK(p.bodyCount() == 2);
    CHECK(p.raycast(Ray{{0, 10, 0}, {0, -1, 0}}, 20.0f).distance == doctest::Approx(8.0f).epsilon(0.01));

    // Freeze it in mid-air by making it static.
    p.teleport(crate, Transform{{0.0f, 6.0f, 0.0f}});
    w.get<RigidBody>(crate).type = RigidBody::Type::Static;
    run(p, 60);
    CHECK(w.get<Transform>(crate).position.y == doctest::Approx(6.0f));
}

TEST_CASE("physics: capsule, convex hull and triangle mesh shapes") {
    World w;
    PhysicsWorld p(w);
    // Floor made of a triangle mesh (a plane facing up).
    Entity floor = w.create("Mesh floor");
    w.add<RigidBody>(floor, RigidBody::fixed());
    w.add<CollisionShape>(floor, CollisionShape::mesh(primitives::plane(20.0f, 20.0f, 1)));

    Entity capsule = w.create(Transform{{0, 3, 0}});
    RigidBody upright;
    upright.lockRotation = true;
    w.add<RigidBody>(capsule, upright);
    w.add<CollisionShape>(capsule, CollisionShape::capsule(0.3f, 0.6f));

    Entity hull = w.create(Transform{{3, 3, 0}});
    w.add<RigidBody>(hull);
    w.add<CollisionShape>(hull, CollisionShape::convexHull(primitives::cube(1.0f)));

    run(p, 240);
    CHECK(w.get<Transform>(capsule).position.y == doctest::Approx(0.9f).epsilon(0.05)); // halfHeight + radius
    CHECK(w.get<Transform>(hull).position.y == doctest::Approx(0.5f).epsilon(0.05));
    RayHit hit = p.raycast(Ray{{-5, 4, -5}, {0, -1, 0}}, 10.0f);
    CHECK(hit.entity == floor);
    CHECK(hit.distance == doctest::Approx(4.0f).epsilon(0.001));
}

TEST_CASE("physics: two identical worlds stepped the same way stay identical") {
    auto build = [](World& w) {
        std::vector<Entity> out;
        addFloor(w);
        // A small pyramid plus balls dropped onto it: plenty of contacts.
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i < 4 - row; ++i)
                out.push_back(addCrate(w, {(i - 0.5f * (3 - row)) * 1.05f, 0.5f + row * 1.0f, 0.0f}));
        for (int i = 0; i < 5; ++i) {
            RigidBody rb;
            rb.restitution = 0.5f;
            out.push_back(addBall(w, {-2.0f + i * 0.9f, 6.0f + i * 0.7f, 0.1f * i}, 0.3f, rb));
        }
        return out;
    };
    World w1, w2;
    PhysicsWorld p1(w1), p2(w2);
    std::vector<Entity> e1 = build(w1), e2 = build(w2);
    REQUIRE(e1.size() == e2.size());

    size_t events1 = 0, events2 = 0;
    for (int step = 0; step < 240; ++step) {
        if (step == 90) { // the same shove in both
            p1.addImpulse(e1[0], {4.0f, 2.0f, 1.0f});
            p2.addImpulse(e2[0], {4.0f, 2.0f, 1.0f});
        }
        p1.step(kDt);
        p2.step(kDt);
        events1 += p1.contacts().size();
        events2 += p2.contacts().size();
        REQUIRE(p1.contacts().size() == p2.contacts().size());
    }
    CHECK(events1 > 10);
    CHECK(events1 == events2);
    bool moved = false;
    for (size_t i = 0; i < e1.size(); ++i) {
        const Transform& a = w1.get<Transform>(e1[i]);
        const Transform& b = w2.get<Transform>(e2[i]);
        // Bit-for-bit equal, not just close.
        CHECK(a.position == b.position);
        CHECK(a.rotation == b.rotation);
        moved = moved || glm::length(a.position - vec3(0.0f, 0.5f, 0.0f)) > 0.01f;
    }
    CHECK(moved);
}

TEST_CASE("physics: character controller walks, climbs a step, jumps and is blocked by walls") {
    World w;
    PhysicsWorld p(w);
    Entity floor = addFloor(w);
    addCrate(w, {0.0f, 1.5f, -6.0f}, {5.0f, 1.5f, 0.5f}, RigidBody::fixed(kLayerWall)); // wall, face at z = -5.5
    addCrate(w, {4.0f, 0.15f, 0.0f}, {1.0f, 0.15f, 1.0f}, RigidBody::fixed());           // 0.3 m step at x = 3..5

    CharacterController body(p, {0.0f, 0.5f, 0.0f});
    auto walk = [&](const vec3& v, bool jump, int steps) {
        for (int i = 0; i < steps; ++i) {
            body.fixedUpdate(v, jump, kDt);
            p.step(kDt);
        }
    };

    // Falls to the floor and stands on it.
    walk(vec3(0.0f), false, 60);
    CHECK(body.onGround());
    CHECK(body.feet().y == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(std::abs(body.feet().y) < 0.05f);
    CHECK(body.groundEntity() == floor);
    CHECK(body.groundNormal().y == doctest::Approx(1.0f).epsilon(0.01));

    // Walks at the wanted speed.
    walk({0.0f, 0.0f, -3.0f}, false, 60);
    CHECK(body.feet().z < -2.3f);
    CHECK(body.feet().z > -3.1f);
    CHECK(body.velocity().z == doctest::Approx(-3.0f).epsilon(0.05));
    // The interpolated position lies between the last two steps.
    CHECK(body.interpolatedFeet(0.5f).z > body.feet().z);

    // The wall stops it one radius short.
    walk({0.0f, 0.0f, -3.0f}, false, 120);
    CHECK(body.feet().z == doctest::Approx(-5.5f + 0.3f).epsilon(0.02));
    CHECK(body.onGround());

    // Jump: leaves the ground, comes back.
    body.setFeet({0.0f, 0.0f, 0.0f});
    walk(vec3(0.0f), false, 10);
    walk(vec3(0.0f), true, 1);
    walk(vec3(0.0f), false, 15);
    CHECK_FALSE(body.onGround());
    CHECK(body.feet().y > 0.5f);
    walk(vec3(0.0f), false, 90);
    CHECK(body.onGround());
    CHECK(std::abs(body.feet().y) < 0.05f);

    // Walks up the 0.3 m step without jumping.
    walk({3.0f, 0.0f, 0.0f}, false, 80);
    CHECK(body.feet().x > 3.3f);
    CHECK(body.feet().y == doctest::Approx(0.3f).epsilon(0.05));
    CHECK(body.onGround());
}

TEST_CASE("physics: a character crouches under a ceiling, is moved along a path and takes new speeds") {
    World w;
    PhysicsWorld p(w);
    addFloor(w);
    addCrate(w, {0.0f, 1.9f, -4.0f}, {2.0f, 0.5f, 2.0f}, RigidBody::fixed()); // underside at 1.4 m, z = -6..-2
    CharacterSettings settings;
    settings.height = 1.8f;
    CharacterController body(p, {0.0f, 0.0f, 0.0f}, settings);
    auto walk = [&](const vec3& v, int steps) {
        for (int i = 0; i < steps; ++i) {
            body.fixedUpdate(v, false, kDt);
            p.step(kDt);
        }
    };
    walk(vec3(0.0f), 30);

    // Standing, the ceiling stops it.
    walk({0.0f, 0.0f, -3.0f}, 90);
    CHECK(body.feet().z > -2.0f);

    // Lower, it fits, and the feet stay where they were.
    const vec3 before = body.feet();
    CHECK(body.setHeight(1.2f));
    CHECK(glm::length(body.feet() - before) < 1.0e-3f);
    CHECK(body.settings().height == doctest::Approx(1.2f));
    walk({0.0f, 0.0f, -3.0f}, 60);
    CHECK(body.feet().z < -3.0f);
    CHECK(body.onGround());

    // No room to stand up in there: refused, and it stays low.
    CHECK_FALSE(body.setHeight(1.8f));
    CHECK(body.settings().height == doctest::Approx(1.2f));
    CHECK_FALSE(body.setHeight(0.0f));
    walk({0.0f, 0.0f, 3.0f}, 90);
    CHECK(body.setHeight(1.8f));
    CHECK(body.settings().height == doctest::Approx(1.8f));

    // moveFeet blends from where it was; setFeet jumps there.
    const vec3 from = body.feet();
    const vec3 to = from + vec3(0.0f, 0.5f, 0.0f);
    body.moveFeet(to);
    CHECK(glm::length(body.feet() - to) < 1.0e-3f);
    CHECK(glm::length(body.interpolatedFeet(0.5f) - (from + vec3(0.0f, 0.25f, 0.0f))) < 1.0e-3f);
    body.setFeet({3.0f, 0.0f, 0.0f});
    CHECK(body.interpolatedFeet(0.0f).x == doctest::Approx(3.0f));

    // New gravity counts from the next step, the body itself is kept.
    CharacterSettings floaty = body.settings();
    floaty.gravityScale = 0.0f;
    floaty.height = 5.0f; // ignored
    body.setMovement(floaty);
    CHECK(body.settings().height == doctest::Approx(1.8f));
    body.setFeet({3.0f, 2.0f, 0.0f});
    body.setVelocity(vec3(0.0f));
    walk(vec3(0.0f), 30);
    CHECK(body.feet().y == doctest::Approx(2.0f).epsilon(0.01));
    floaty.gravityScale = 1.0f;
    body.setMovement(floaty);
    walk(vec3(0.0f), 90);
    CHECK(body.onGround());
}

TEST_CASE("physics: a character pushes dynamic bodies and can outlive stepping order") {
    World w;
    auto p = std::make_unique<PhysicsWorld>(w);
    addFloor(w);
    Entity crate = addCrate(w, {0.0f, 0.5f, -2.0f});
    CharacterSettings settings;
    settings.pushForce = 400.0f;
    auto body = std::make_unique<CharacterController>(*p, vec3(0.0f), settings);
    for (int i = 0; i < 180; ++i) {
        body->fixedUpdate({0.0f, 0.0f, -2.0f}, false, kDt);
        p->step(kDt);
    }
    CHECK(w.get<Transform>(crate).position.z < -2.3f); // shoved along
    // Destroying the physics world first must be safe.
    p.reset();
    body.reset();
}

TEST_CASE("physics: a body on the Default layer takes the entity's Layer") {
    World w;
    PhysicsWorld p(w);
    Entity crate = addCrate(w, {0, 1, -5}, vec3(1.0f), RigidBody::fixed());
    w.add<EntityLayer>(crate, EntityLayer{2}); // Interactable
    Entity wall = addCrate(w, {0, 1, -10}, vec3(1.0f), RigidBody::fixed(kLayerWall));
    w.add<EntityLayer>(wall, EntityLayer{2}); // the body's own layer wins: it isn't Default
    const Ray ray{{0, 1, 0}, {0, 0, -1}};
    RayHit hit = p.raycast(ray, 100.0f, kLayerInteractable);
    REQUIRE(hit);
    CHECK(hit.entity == crate);
    CHECK(hit.layer == kLayerInteractable);
    CHECK(p.raycast(ray, 100.0f, kLayerWall).entity == wall);
    CHECK_FALSE(p.raycast(ray, 100.0f, kLayerDefault));

    // Changing the Layer moves the body at the next step.
    w.get<EntityLayer>(crate).index = 0;
    run(p, 1);
    CHECK(p.raycast(ray, 100.0f, kLayerDefault).entity == crate);
}
