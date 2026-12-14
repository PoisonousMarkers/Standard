#include <doctest/doctest.h>
#include "game/FirstPersonController.h"
#include "scene/World.h"

using namespace sd;

namespace {

constexpr float kDt = 1.0f / 60.0f;

Entity addBox(World& w, const vec3& center, const vec3& half, u32 layer = kLayerDefault) {
    Entity e = w.create(Transform{center});
    w.add<Collider>(e, Collider::box(half, layer));
    return e;
}

Entity addSphere(World& w, const vec3& center, float radius, u32 layer = kLayerDefault) {
    Entity e = w.create(Transform{center});
    w.add<Collider>(e, Collider::sphere(radius, layer));
    return e;
}

bool contains(const std::vector<Entity>& v, Entity e) {
    for (Entity x : v)
        if (x == e) return true;
    return false;
}

void step(FirstPersonController& c, World& w, const Input& in, int steps) {
    for (int i = 0; i < steps; ++i) c.fixedUpdate(w, in, kDt);
}

} // namespace

TEST_CASE("raycast returns the nearest hit with distance, point and normal") {
    World w;
    Entity far = addBox(w, {0, 0, -10}, vec3(1.0f));
    Entity near = addBox(w, {0, 0, -5}, vec3(1.0f));
    Ray ray{{0, 0, 0}, {0, 0, -1}};

    RayHit hit = w.raycast(ray, 100.0f);
    REQUIRE(hit);
    CHECK(hit.entity == near);
    CHECK(hit.distance == doctest::Approx(4.0f));
    CHECK(hit.point.z == doctest::Approx(-4.0f));
    CHECK(hit.normal.z == doctest::Approx(1.0f));
    CHECK(hit.normal.x == doctest::Approx(0.0f));

    // Too short to reach anything.
    CHECK_FALSE(w.raycast(ray, 3.5f));

    // From the side: enters through the +X face.
    RayHit side = w.raycast(Ray{{5, 0.2f, -10}, {-1, 0, 0}}, 100.0f);
    REQUIRE(side);
    CHECK(side.entity == far);
    CHECK(side.distance == doctest::Approx(4.0f));
    CHECK(side.normal.x == doctest::Approx(1.0f));

    // Diagonal ray: the face of entry is the one crossed last.
    vec3 dir = glm::normalize(vec3(1.0f, 0.0f, -4.0f));
    RayHit diag = w.raycast(Ray{{0, 0, 0}, dir}, 100.0f);
    REQUIRE(diag);
    CHECK(diag.entity == near);
    CHECK(diag.normal.z == doctest::Approx(1.0f));
    CHECK(diag.point.z == doctest::Approx(-4.0f));
    CHECK(diag.point.x == doctest::Approx(1.0f));
}

TEST_CASE("raycast against a sphere collider gives the sphere normal") {
    World w;
    Entity s = addSphere(w, {0, 0, -5}, 1.0f);
    RayHit hit = w.raycast(Ray{{0, 0, 0}, {0, 0, -1}}, 100.0f);
    REQUIRE(hit);
    CHECK(hit.entity == s);
    CHECK(hit.distance == doctest::Approx(4.0f));
    CHECK(hit.normal.z == doctest::Approx(1.0f));

    RayHit offset = w.raycast(Ray{{0.5f, 0, 0}, {0, 0, -1}}, 100.0f);
    REQUIRE(offset);
    CHECK(glm::length(offset.normal) == doctest::Approx(1.0f));
    CHECK(offset.normal.x == doctest::Approx(0.5f));
}

TEST_CASE("a ray starting inside a box reports distance zero") {
    World w;
    Entity box = addBox(w, {0, 0, 0}, vec3(1.0f));
    RayHit hit = w.raycast(Ray{{0.2f, 0, 0}, {1, 0, 0}}, 10.0f);
    REQUIRE(hit);
    CHECK(hit.entity == box);
    CHECK(hit.distance == doctest::Approx(0.0f));
    CHECK(hit.normal.x == doctest::Approx(-1.0f));
}

TEST_CASE("raycast filters: layer mask, ignore, triggers, disabled, pending destroy") {
    World w;
    Entity wall = addBox(w, {0, 0, -3}, vec3(1.0f), kLayerWall);
    Entity prop = addBox(w, {0, 0, -8}, vec3(1.0f), kLayerInteractable);
    Ray ray{{0, 0, 0}, {0, 0, -1}};

    CHECK(w.raycast(ray, 100.0f).entity == wall);
    CHECK(w.raycast(ray, 100.0f, kLayerInteractable).entity == prop);
    CHECK(w.raycast(ray, 100.0f, kLayerWall | kLayerInteractable).entity == wall);
    CHECK_FALSE(w.raycast(ray, 100.0f, kLayerTrigger));
    CHECK(w.raycast(ray, 100.0f, kLayerAll, wall).entity == prop);

    SUBCASE("triggers are skipped unless asked for") {
        w.get<Collider>(wall).isTrigger = true;
        CHECK(w.raycast(ray, 100.0f).entity == prop);
        CHECK(w.raycast(ray, 100.0f, kLayerAll, kNullEntity, true).entity == wall);
    }
    SUBCASE("disabled colliders are ignored") {
        w.get<Collider>(wall).enabled = false;
        CHECK(w.raycast(ray, 100.0f).entity == prop);
    }
    SUBCASE("entities pending destroy are ignored") {
        w.destroy(wall);
        CHECK(w.raycast(ray, 100.0f).entity == prop);
        CHECK_FALSE(contains(w.overlapSphere(Sphere{{0, 0, -3}, 0.5f}), wall));
    }
}

TEST_CASE("overlapSphere finds boxes and spheres, with mask and trigger filter") {
    World w;
    Entity box = addBox(w, {2, 0, 0}, vec3(0.5f), kLayerWall);
    Entity ball = addSphere(w, {-2, 0, 0}, 0.5f);
    Entity zone = addBox(w, {0, 2, 0}, vec3(0.5f), kLayerTrigger);
    w.get<Collider>(zone).isTrigger = true;
    Entity away = addBox(w, {20, 0, 0}, vec3(0.5f));

    auto all = w.overlapSphere(Sphere{{0, 0, 0}, 1.6f});
    CHECK(all.size() == 3);
    CHECK(contains(all, box));
    CHECK(contains(all, ball));
    CHECK(contains(all, zone));
    CHECK_FALSE(contains(all, away));

    auto walls = w.overlapSphere(Sphere{{0, 0, 0}, 1.6f}, kLayerWall);
    CHECK(walls.size() == 1);
    CHECK(contains(walls, box));

    auto solid = w.overlapSphere(Sphere{{0, 0, 0}, 1.6f}, kLayerAll, false);
    CHECK(solid.size() == 2);
    CHECK_FALSE(contains(solid, zone));

    CHECK(w.overlapSphere(Sphere{{0, 0, 0}, 1.0f}).empty());

    w.get<Collider>(box).enabled = false;
    CHECK_FALSE(contains(w.overlapSphere(Sphere{{0, 0, 0}, 1.6f}), box));
}

TEST_CASE("collider bounds apply offset and scale, and ignore rotation") {
    World w;
    Transform t;
    t.position = {1, 2, 3};
    t.scale = {2, 4, 6};
    t.rotation = glm::angleAxis(0.7f, math::kUp);
    Entity e = w.create(t);
    Collider c = Collider::box(vec3(0.5f));
    c.offset = {0, 1, 0};
    w.add<Collider>(e, c);

    AABB b = w.colliderBounds(e);
    CHECK(b.min.x == doctest::Approx(0.0f));
    CHECK(b.max.x == doctest::Approx(2.0f));
    CHECK(b.min.y == doctest::Approx(1.0f));
    CHECK(b.max.y == doctest::Approx(5.0f));
    CHECK(b.min.z == doctest::Approx(0.0f));
    CHECK(b.max.z == doctest::Approx(6.0f));

    // The scaled extents are what raycasts see.
    RayHit hit = w.raycast(Ray{{1, 3, 20}, {0, 0, -1}}, 100.0f);
    REQUIRE(hit);
    CHECK(hit.distance == doctest::Approx(14.0f));

    // Sphere radius uses the largest scale component.
    Entity s = w.create(t);
    w.add<Collider>(s, Collider::sphere(0.5f));
    AABB sb = w.colliderBounds(s);
    CHECK(sb.halfExtents().x == doctest::Approx(3.0f));
    CHECK(sb.center().y == doctest::Approx(2.0f));

    CHECK(w.colliderBounds(w.create()).halfExtents().x == doctest::Approx(0.0f));
}

TEST_CASE("setActive toggles mesh, model, light and collider together") {
    World w;
    Entity e = w.create();
    w.add<MeshRenderer>(e);
    w.add<ModelRenderer>(e);
    w.add<PointLightComponent>(e);
    w.add<Collider>(e, Collider::box(vec3(0.5f)));

    w.setActive(e, false);
    CHECK_FALSE(w.get<MeshRenderer>(e).visible);
    CHECK_FALSE(w.get<ModelRenderer>(e).visible);
    CHECK_FALSE(w.get<PointLightComponent>(e).enabled);
    CHECK_FALSE(w.get<Collider>(e).enabled);
    CHECK_FALSE(w.raycast(Ray{{0, 0, 5}, {0, 0, -1}}, 100.0f));

    w.setActive(e, true);
    CHECK(w.get<MeshRenderer>(e).visible);
    CHECK(w.get<ModelRenderer>(e).visible);
    CHECK(w.get<PointLightComponent>(e).enabled);
    CHECK(w.get<Collider>(e).enabled);

    // Entities with only some of the components (or none) are fine.
    Entity bare = w.create();
    w.setActive(bare, false);
    Entity lightOnly = w.create();
    w.add<PointLightComponent>(lightOnly);
    w.setActive(lightOnly, false);
    CHECK_FALSE(w.get<PointLightComponent>(lightOnly).enabled);
    w.setActive(kNullEntity, false);
}

TEST_CASE("controller walks forward along -Z at walk speed, faster with shift") {
    World w;
    FirstPersonController c;
    c.setPosition({0, 0, 0});
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    step(c, w, in, 120);
    CHECK(c.feet().x == doctest::Approx(0.0f));
    CHECK(c.feet().y == doctest::Approx(0.0f));
    CHECK(c.feet().z < -5.0f);
    CHECK(c.feet().z > -6.01f);
    CHECK(glm::length(c.velocity()) == doctest::Approx(c.walkSpeed).epsilon(0.01));

    in.onKey(SDL_SCANCODE_LSHIFT, true);
    step(c, w, in, 60);
    CHECK(glm::length(c.velocity()) == doctest::Approx(c.walkSpeed * c.runMultiplier).epsilon(0.01));

    // Movement is relative to yaw: facing -X after a quarter turn left.
    FirstPersonController turned;
    turned.setYawPitch(math::kPi * 0.5f, 0.0f);
    in.onKey(SDL_SCANCODE_LSHIFT, false);
    step(turned, w, in, 60);
    CHECK(turned.feet().x < -2.0f);
    CHECK(turned.feet().z == doctest::Approx(0.0f));
}

TEST_CASE("controller stops at a wall with clearance of its radius") {
    World w;
    // Wall face at z = -3.
    addBox(w, {0, 1.5f, -3.5f}, {5.0f, 1.5f, 0.5f}, kLayerWall);
    FirstPersonController c;
    c.setPosition({0, 0, 0});
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    step(c, w, in, 300);
    float clearance = c.feet().z - (-3.0f);
    CHECK(clearance >= c.radius - 0.01f);
    CHECK(clearance <= c.radius + 0.02f);
    CHECK(c.feet().y == doctest::Approx(0.0f));
    CHECK(std::abs(c.velocity().z) < 0.7f);
}

TEST_CASE("controller slides along a wall, keeping the parallel component") {
    World w;
    // Wall face at x = 2, running along Z.
    addBox(w, {2.5f, 1.5f, -10.0f}, {0.5f, 1.5f, 30.0f}, kLayerWall);
    FirstPersonController c;
    c.setPosition({0, 0, 0});
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    in.onKey(SDL_SCANCODE_D, true);
    step(c, w, in, 180);
    float parallel = c.walkSpeed * 0.70710678f; // normalized diagonal
    CHECK(c.feet().x <= 2.0f - c.radius + 0.02f);
    CHECK(c.feet().x >= 2.0f - c.radius - 0.02f);
    CHECK(c.velocity().z == doctest::Approx(-parallel).epsilon(0.02));
    // 3 s at ~2.12 m/s, minus the ramp-up.
    CHECK(c.feet().z < -5.5f);

    float z0 = c.feet().z;
    step(c, w, in, 60);
    CHECK(c.feet().z - z0 == doctest::Approx(-parallel).epsilon(0.02));
}

TEST_CASE("controller does not tunnel through a 0.1 m wall while running") {
    World w;
    addBox(w, {0, 1.5f, -2.0f}, {5.0f, 1.5f, 0.05f}, kLayerWall);
    FirstPersonController c;
    c.setPosition({0, 0, 0});
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    in.onKey(SDL_SCANCODE_LSHIFT, true);
    for (int i = 0; i < 120; ++i) {
        c.fixedUpdate(w, in, kDt);
        CHECK(c.feet().z >= -1.95f + c.radius - 0.01f);
    }

    SUBCASE("even with a very high speed and a long step") {
        FirstPersonController fast;
        fast.walkSpeed = 40.0f;
        fast.setPosition({0, 0, 0});
        for (int i = 0; i < 120; ++i) fast.fixedUpdate(w, in, 1.0f / 20.0f);
        CHECK(fast.feet().z >= -1.95f + fast.radius - 0.01f);
    }
}

TEST_CASE("controller collides with sphere colliders and ignores triggers, masks and floors") {
    World w;
    Input in;
    in.onKey(SDL_SCANCODE_W, true);

    SUBCASE("sphere prop blocks") {
        addSphere(w, {0, 0.6f, -3.0f}, 0.6f);
        FirstPersonController c;
        c.setPosition({0, 0, 0});
        step(c, w, in, 240);
        CHECK(c.feet().z > -3.0f);
        CHECK(c.feet().y == doctest::Approx(0.0f));
    }
    SUBCASE("triggers, disabled colliders and other layers do not block") {
        Entity a = addBox(w, {0, 1.5f, -2.0f}, {5.0f, 1.5f, 0.2f}, kLayerWall);
        w.get<Collider>(a).isTrigger = true;
        Entity b = addBox(w, {0, 1.5f, -3.0f}, {5.0f, 1.5f, 0.2f}, kLayerWall);
        w.get<Collider>(b).enabled = false;
        addBox(w, {0, 1.5f, -4.0f}, {5.0f, 1.5f, 0.2f}, kLayerInteractable);
        FirstPersonController c;
        c.setPosition({0, 0, 0});
        step(c, w, in, 240);
        CHECK(c.feet().z < -8.0f);
    }
    SUBCASE("a floor slab under the feet never pushes the player") {
        addBox(w, {0, -0.5f, 0}, {20.0f, 0.5f, 20.0f});
        FirstPersonController c;
        c.setPosition({0, 0, 0});
        step(c, w, in, 120);
        CHECK(c.feet().y == doctest::Approx(0.0f));
        CHECK(c.feet().x == doctest::Approx(0.0f));
        CHECK(c.feet().z < -5.0f);
    }
}

TEST_CASE("locked controller ignores input") {
    World w;
    FirstPersonController c;
    c.setPosition({1, 0, 2});
    c.setLocked(true);
    CHECK(c.locked());
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    in.onKey(SDL_SCANCODE_D, true);
    step(c, w, in, 60);
    CHECK(c.feet().x == doctest::Approx(1.0f));
    CHECK(c.feet().z == doctest::Approx(2.0f));

    c.look({100.0f, 50.0f});
    CHECK(c.yaw() == doctest::Approx(0.0f));
    CHECK(c.pitch() == doctest::Approx(0.0f));

    // Locking mid-stride: the velocity decays to zero and the player comes to rest.
    c.setLocked(false);
    step(c, w, in, 60);
    CHECK(glm::length(c.velocity()) > 2.0f);
    c.setLocked(true);
    step(c, w, in, 120);
    CHECK(glm::length(c.velocity()) == doctest::Approx(0.0f));
    vec3 rest = c.feet();
    step(c, w, in, 10);
    CHECK(c.feet().x == doctest::Approx(rest.x));
    CHECK(c.feet().z == doctest::Approx(rest.z));
}

TEST_CASE("look turns the view and clamps pitch") {
    FirstPersonController c;
    c.look({-100.0f, 0.0f}); // mouse left = turn left = positive yaw
    CHECK(c.yaw() == doctest::Approx(100.0f * c.lookSensitivity));
    CHECK(c.forward().x < 0.0f);

    c.look({0.0f, -100000.0f}); // far up
    CHECK(c.pitch() == doctest::Approx(c.pitchLimit));
    CHECK(c.forward().y > 0.9f);
    c.look({0.0f, 100000.0f});
    CHECK(c.pitch() == doctest::Approx(-c.pitchLimit));

    c.setYawPitch(0.3f, 5.0f);
    CHECK(c.pitch() == doctest::Approx(c.pitchLimit));

    c.setPosition({0, 0, 0});
    c.lookAt({-5.0f, c.eyeHeight, 0.0f});
    CHECK(c.yaw() == doctest::Approx(math::kPi * 0.5f));
    CHECK(c.pitch() == doctest::Approx(0.0f));
    CHECK(c.forward().x == doctest::Approx(-1.0f));
}

TEST_CASE("applyToCamera uses eye height and interpolates between fixed steps") {
    World w;
    FirstPersonController c;
    c.setPosition({2, 1, 3});
    c.setYawPitch(0.4f, -0.2f);
    Camera cam;
    c.applyToCamera(cam, 0.5f);
    CHECK(cam.position.x == doctest::Approx(2.0f));
    CHECK(cam.position.y == doctest::Approx(1.0f + c.eyeHeight));
    CHECK(cam.position.z == doctest::Approx(3.0f));
    vec3 f = cam.forward();
    CHECK(f.x == doctest::Approx(c.forward().x));
    CHECK(f.y == doctest::Approx(c.forward().y));
    CHECK(f.z == doctest::Approx(c.forward().z));
    CHECK(c.eyePosition().y == doctest::Approx(1.0f + c.eyeHeight));
    CHECK(c.viewRay().origin.y == doctest::Approx(1.0f + c.eyeHeight));

    c.setYawPitch(0.0f, 0.0f);
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    step(c, w, in, 30);
    vec3 before = c.feet();
    c.fixedUpdate(w, in, kDt);
    vec3 after = c.feet();
    REQUIRE(after.z < before.z);

    c.applyToCamera(cam, 0.0f);
    CHECK(cam.position.z == doctest::Approx(before.z));
    c.applyToCamera(cam, 1.0f);
    CHECK(cam.position.z == doctest::Approx(after.z));
    c.applyToCamera(cam, 0.25f);
    CHECK(cam.position.z == doctest::Approx(before.z + (after.z - before.z) * 0.25f));
    CHECK(cam.position.y == doctest::Approx(1.0f + c.eyeHeight));

    // setPosition resets interpolation.
    c.setPosition({0, 0, 0});
    c.applyToCamera(cam, 0.5f);
    CHECK(cam.position.z == doctest::Approx(0.0f));
}

TEST_CASE("interaction probe: walls block, range limits, only interact layers are returned") {
    World w;
    Entity prop = addBox(w, {0, 1.6f, -1.5f}, vec3(0.25f), kLayerInteractable);
    FirstPersonController c;
    c.setPosition({0, 0, 0});

    RayHit hit = c.probe(w);
    REQUIRE(hit);
    CHECK(hit.entity == prop);
    CHECK(hit.distance == doctest::Approx(1.25f));

    // Out of reach.
    c.setPosition({0, 0, 2.0f});
    CHECK_FALSE(c.probe(w));
    InteractionProbe longReach;
    longReach.maxDistance = 5.0f;
    CHECK(c.probe(w, longReach).entity == prop);

    // Looking away.
    c.setPosition({0, 0, 0});
    c.setYawPitch(math::kPi, 0.0f);
    CHECK_FALSE(c.probe(w));

    // A wall in between blocks the ray; a default-layer prop does not.
    c.setYawPitch(0.0f, 0.0f);
    Entity crate = addBox(w, {0, 1.6f, -0.8f}, {1.0f, 1.0f, 0.05f}, kLayerDefault);
    CHECK(c.probe(w).entity == prop);
    w.get<Collider>(crate).layer = kLayerWall;
    CHECK_FALSE(c.probe(w));
}
