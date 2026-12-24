#include <doctest/doctest.h>
#include "scene/World.h"
#include <set>
#include <string>
#include <vector>

using namespace sd;

namespace {
struct Tag {
    int id = 0;
};
} // namespace

TEST_SUITE("world") {

TEST_CASE("World::create with a transform seeds PreviousTransform with the same value") {
    World w;
    Transform t;
    t.position = {1, 2, 3};
    t.scale = {2, 2, 2};
    Entity e = w.create(t, "Seeded");
    CHECK(w.get<Transform>(e).position.y == doctest::Approx(2.0f));
    const auto& prev = w.get<PreviousTransform>(e).value;
    CHECK(prev.position.x == doctest::Approx(1.0f));
    CHECK(prev.position.z == doctest::Approx(3.0f));
    CHECK(prev.scale.x == doctest::Approx(2.0f));
    CHECK(w.get<Name>(e).value == "Seeded");
}

TEST_CASE("World::create without a name adds no Name component") {
    World w;
    Entity e = w.create();
    CHECK(w.has<PreviousTransform>(e));
    CHECK_FALSE(w.has<Name>(e));
    CHECK(w.findByName("") == kNullEntity);
}

TEST_CASE("World::findByName returns null for an unknown name and finds each named entity") {
    World w;
    Entity a = w.create("A");
    Entity b = w.create("B");
    CHECK(w.findByName("A") == a);
    CHECK(w.findByName("B") == b);
    CHECK(w.findByName("C") == kNullEntity);
    CHECK(w.findByName("a") == kNullEntity); // case-sensitive
}

TEST_CASE("World::findByName after destroy and flush no longer finds the entity") {
    World w;
    Entity e = w.create("Doomed");
    Entity keep = w.create("Keeper");
    w.destroy(e);
    CHECK(w.pendingDestroy(e));
    CHECK(w.valid(e)); // still alive until the flush
    w.flushDestroyed();
    CHECK_FALSE(w.valid(e));
    CHECK_FALSE(w.pendingDestroy(e));
    CHECK(w.findByName("Doomed") == kNullEntity);
    CHECK(w.findByName("Keeper") == keep);
}

TEST_CASE("World::destroy called twice queues the entity only once") {
    World w;
    Entity e = w.create();
    Entity other = w.create();
    w.destroy(e);
    w.destroy(e);
    w.flushDestroyed();
    CHECK_FALSE(w.valid(e));
    CHECK(w.valid(other));
    CHECK(w.size() == 1);
}

TEST_CASE("World handles the null entity and stale handles without crashing") {
    World w;
    CHECK_FALSE(w.valid(kNullEntity));
    CHECK_FALSE(w.pendingDestroy(kNullEntity));
    w.destroy(kNullEntity);
    w.destroyImmediate(kNullEntity);
    w.flushDestroyed();
    CHECK(w.size() == 0);

    Entity e = w.create();
    w.destroyImmediate(e);
    CHECK_FALSE(w.valid(e));
    w.destroy(e); // stale: ignored
    CHECK_FALSE(w.pendingDestroy(e));
    w.destroyImmediate(e); // stale: ignored
    w.flushDestroyed();
    CHECK(w.size() == 0);
}

TEST_CASE("World stale handle stays invalid after its slot is recycled") {
    World w;
    Entity old = w.create("Old");
    w.destroyImmediate(old);
    Entity fresh = w.create("Fresh");
    CHECK(w.valid(fresh));
    CHECK_FALSE(w.valid(old));
    CHECK(fresh != old);
    // Destroying the stale handle must not hit the new entity.
    w.destroy(old);
    w.flushDestroyed();
    CHECK(w.valid(fresh));
    CHECK(w.findByName("Fresh") == fresh);
}

TEST_CASE("World pending destroy of an entity already destroyed immediately is harmless") {
    World w;
    Entity e = w.create();
    w.destroy(e);
    w.destroyImmediate(e);
    CHECK_FALSE(w.valid(e));
    Entity fresh = w.create(); // may reuse the slot with a new version
    w.flushDestroyed();
    CHECK(w.valid(fresh));
    CHECK(w.size() == 1);
}

TEST_CASE("World::clear removes all entities and pending destroys") {
    World w;
    Entity a = w.create("A");
    w.create("B");
    w.destroy(a);
    w.clear();
    CHECK(w.size() == 0);
    CHECK_FALSE(w.valid(a));
    CHECK_FALSE(w.pendingDestroy(a));
    CHECK(w.findByName("B") == kNullEntity);
    w.flushDestroyed(); // nothing left to do
    Entity c = w.create("C");
    CHECK(w.findByName("C") == c);
    CHECK(w.size() == 1);
}

TEST_CASE("World tryGet returns null for a missing component and a pointer when present") {
    World w;
    Entity e = w.create();
    CHECK(w.tryGet<Tag>(e) == nullptr);
    w.add<Tag>(e, Tag{7});
    Tag* t = w.tryGet<Tag>(e);
    REQUIRE(t != nullptr);
    CHECK(t->id == 7);
    t->id = 9;
    CHECK(w.get<Tag>(e).id == 9);
}

TEST_CASE("World::add replaces an existing component instead of failing") {
    World w;
    Entity e = w.create();
    w.add<Tag>(e, Tag{1});
    w.add<Tag>(e, Tag{2});
    CHECK(w.get<Tag>(e).id == 2);
    w.add<Transform>(e, Transform{{4, 5, 6}});
    CHECK(w.get<Transform>(e).position.x == doctest::Approx(4.0f));
}

TEST_CASE("World const view reads components without modifying them") {
    World w;
    for (int i = 0; i < 4; ++i) w.add<Tag>(w.create(), Tag{i});
    const World& cw = w;
    int sum = 0;
    for (auto [e, t] : cw.view<const Tag>().each()) {
        (void)e;
        sum += t.id;
    }
    CHECK(sum == 0 + 1 + 2 + 3);
}

TEST_CASE("World snapshotTransforms copies rotation and scale for every entity") {
    World w;
    std::vector<Entity> es;
    for (int i = 0; i < 5; ++i) es.push_back(w.create());
    for (size_t i = 0; i < es.size(); ++i) {
        auto& t = w.get<Transform>(es[i]);
        t.position = {static_cast<float>(i), 0, 0};
        t.rotation = glm::angleAxis(math::radians(10.0f * static_cast<float>(i)), math::kUp);
        t.scale = vec3(1.0f + static_cast<float>(i));
    }
    w.snapshotTransforms();
    for (size_t i = 0; i < es.size(); ++i) {
        const auto& cur = w.get<Transform>(es[i]);
        const auto& prev = w.get<PreviousTransform>(es[i]).value;
        CHECK(prev.position.x == doctest::Approx(cur.position.x));
        CHECK(prev.scale.y == doctest::Approx(cur.scale.y));
        CHECK(glm::dot(prev.rotation, cur.rotation) == doctest::Approx(1.0f));
    }
}

TEST_CASE("World interpolation between snapshots blends position rotation and scale") {
    World w;
    Entity e = w.create();
    w.snapshotTransforms(); // previous = identity at origin
    auto& t = w.get<Transform>(e);
    t.position = {4, 0, -8};
    t.rotation = glm::angleAxis(math::radians(90.0f), math::kUp);
    t.scale = {3, 3, 3};
    const auto& prev = w.get<PreviousTransform>(e).value;
    CHECK(prev.position.x == doctest::Approx(0.0f));

    Transform q = Transform::lerp(prev, t, 0.25f);
    CHECK(q.position.x == doctest::Approx(1.0f));
    CHECK(q.position.z == doctest::Approx(-2.0f));
    CHECK(q.scale.x == doctest::Approx(1.5f));
    CHECK(glm::angle(q.rotation) == doctest::Approx(math::radians(22.5f)).epsilon(1e-3));

    // A second snapshot makes the current state the new previous one.
    w.snapshotTransforms();
    Transform still = Transform::lerp(w.get<PreviousTransform>(e).value, t, 0.5f);
    CHECK(still.position.x == doctest::Approx(4.0f));
}

TEST_CASE("World setTransformImmediate prevents interpolation smear") {
    World w;
    Entity e = w.create();
    w.get<Transform>(e).position = {1, 0, 0};
    w.snapshotTransforms();
    Transform target;
    target.position = {100, 0, 0};
    target.scale = {2, 2, 2};
    w.setTransformImmediate(e, target);
    const auto& prev = w.get<PreviousTransform>(e).value;
    Transform mid = Transform::lerp(prev, w.get<Transform>(e), 0.5f);
    CHECK(mid.position.x == doctest::Approx(100.0f));
    CHECK(mid.scale.z == doctest::Approx(2.0f));
}

TEST_CASE("World setTransformImmediate works on an entity without PreviousTransform") {
    World w;
    Entity e = w.create();
    w.remove<PreviousTransform>(e);
    w.setTransformImmediate(e, Transform{{5, 6, 7}});
    CHECK(w.get<Transform>(e).position.y == doctest::Approx(6.0f));
    CHECK_FALSE(w.has<PreviousTransform>(e));
    w.snapshotTransforms(); // skips it without crashing
    CHECK_FALSE(w.has<PreviousTransform>(e));
}

TEST_CASE("World handles thousands of entities with deferred destruction") {
    World w;
    constexpr int kCount = 5000;
    std::vector<Entity> es;
    es.reserve(kCount);
    for (int i = 0; i < kCount; ++i) {
        Entity e = w.create();
        w.add<Tag>(e, Tag{i});
        es.push_back(e);
    }
    CHECK(w.size() == static_cast<size_t>(kCount));
    std::set<Entity> unique(es.begin(), es.end());
    CHECK(unique.size() == static_cast<size_t>(kCount));

    for (int i = 0; i < kCount; i += 3) w.destroy(es[static_cast<size_t>(i)]);
    CHECK(w.size() == static_cast<size_t>(kCount));
    w.flushDestroyed();
    const size_t destroyed = (kCount + 2) / 3;
    CHECK(w.size() == static_cast<size_t>(kCount) - destroyed);
    size_t alive = 0;
    for (auto [e, t] : w.view<Tag>().each()) {
        (void)e;
        CHECK(t.id % 3 != 0);
        ++alive;
    }
    CHECK(alive == static_cast<size_t>(kCount) - destroyed);

    // Recreate after flush: recycled slots must not resurrect old handles.
    for (size_t i = 0; i < destroyed; ++i) w.create();
    CHECK(w.size() == static_cast<size_t>(kCount));
    for (int i = 0; i < kCount; i += 3) CHECK_FALSE(w.valid(es[static_cast<size_t>(i)]));
}

TEST_CASE("Collider::box and Collider::sphere set shape size and layer with sane defaults") {
    Collider b = Collider::box({1, 2, 3}, kLayerWall);
    CHECK(b.shape == Collider::Shape::Box);
    CHECK(b.halfExtents.y == doctest::Approx(2.0f));
    CHECK(b.layer == kLayerWall);
    CHECK(b.enabled);
    CHECK_FALSE(b.isTrigger);

    Collider s = Collider::sphere(0.75f);
    CHECK(s.shape == Collider::Shape::Sphere);
    CHECK(s.radius == doctest::Approx(0.75f));
    CHECK(s.layer == kLayerDefault);
}

TEST_CASE("collision layer constants are distinct single bits and kLayerAll covers them") {
    const u32 layers[] = {kLayerDefault, kLayerWall, kLayerInteractable, kLayerTrigger};
    u32 combined = 0;
    for (u32 l : layers) {
        CHECK(l != 0u);
        CHECK((l & (l - 1u)) == 0u); // power of two
        CHECK((combined & l) == 0u); // no overlap with earlier layers
        combined |= l;
        CHECK((kLayerAll & l) == l);
    }
}

TEST_CASE("PointLightComponent and renderer components default to visible or enabled") {
    PointLightComponent light;
    CHECK(light.enabled);
    CHECK(light.intensity == doctest::Approx(1.0f));
    CHECK(light.radius == doctest::Approx(10.0f));
    MeshRenderer mr;
    CHECK(mr.visible);
    CHECK_FALSE(mr.mesh);
    ModelRenderer model;
    CHECK(model.visible);
    CHECK(model.tint.a == doctest::Approx(1.0f));
}

TEST_CASE("World raycast and overlap on an empty world find nothing") {
    World w;
    RayHit hit = w.raycast(Ray{{0, 0, 0}, {0, 0, -1}}, 100.0f);
    CHECK_FALSE(hit);
    CHECK(hit.entity == kNullEntity);
    CHECK(w.overlapSphere(Sphere{{0, 0, 0}, 10.0f}).empty());
    w.create(); // entity without a collider is ignored too
    CHECK_FALSE(w.raycast(Ray{{0, 0, 0}, {0, 0, -1}}, 100.0f));
}

TEST_CASE("World raycast ignores colliders beyond maxDistance") {
    World w;
    Entity e = w.create(Transform{{0, 0, -10}});
    w.add<Collider>(e, Collider::box({1, 1, 1}));
    CHECK_FALSE(w.raycast(Ray{{0, 0, 0}, {0, 0, -1}}, 5.0f));
    RayHit hit = w.raycast(Ray{{0, 0, 0}, {0, 0, -1}}, 20.0f);
    REQUIRE(hit);
    CHECK(hit.entity == e);
    CHECK(hit.distance == doctest::Approx(9.0f));
}

TEST_CASE("World colliderBounds of an invalid entity is an empty box") {
    World w;
    AABB b = w.colliderBounds(kNullEntity);
    CHECK(b.min.x == doctest::Approx(0.0f));
    CHECK(b.max.x == doctest::Approx(0.0f));
}

} // TEST_SUITE

TEST_CASE("World children and roots are in id order until a sibling index is set") {
    World w;
    Entity parent = w.create("parent");
    Entity a = w.create("a"), b = w.create("b"), c = w.create("c");
    for (Entity e : {a, b, c}) w.setParent(e, parent, false);
    CHECK(w.children(parent) == std::vector<Entity>{a, b, c});
    CHECK(w.roots() == std::vector<Entity>{parent});
    CHECK(w.siblingIndex(b) == 1);
    CHECK_FALSE(w.has<SiblingIndex>(a));

    w.setSiblingIndex(c, 0);
    CHECK(w.children(parent) == std::vector<Entity>{c, a, b});
    CHECK(w.get<SiblingIndex>(c).value == 0);
    CHECK(w.get<SiblingIndex>(b).value == 2);

    w.setSiblingIndex(c, 99); // clamped to the end
    CHECK(w.children(parent) == std::vector<Entity>{a, b, c});
    w.setSiblingIndex(a, -5); // clamped to the front (already there)
    CHECK(w.children(parent) == std::vector<Entity>{a, b, c});
    w.setSiblingIndex(a, 1);
    CHECK(w.children(parent) == std::vector<Entity>{b, a, c});
    CHECK(w.siblingIndex(a) == 1);

    // A new sibling has no index yet: it comes last.
    Entity d = w.create("d");
    w.setParent(d, parent, false);
    CHECK(w.children(parent) == std::vector<Entity>{b, a, c, d});
}

TEST_CASE("World::setSiblingIndex orders roots and ignores invalid entities") {
    World w;
    Entity a = w.create("a"), b = w.create("b"), c = w.create("c");
    Entity child = w.create("child");
    w.setParent(child, b, false);
    w.setSiblingIndex(c, 0);
    CHECK(w.roots() == std::vector<Entity>{c, a, b});
    CHECK_FALSE(w.has<SiblingIndex>(child)); // only the siblings of the moved entity are numbered
    w.setSiblingIndex(kNullEntity, 0);
    CHECK(w.siblingIndex(kNullEntity) == -1);
    // Unparenting puts the entity among the roots; its old index sorts it with theirs.
    w.setParent(child, kNullEntity, false);
    CHECK(w.roots().size() == 4);
    CHECK(w.siblingIndex(child) == 3);
}

TEST_CASE("World::destroyWithChildren takes the whole tree, children first") {
    World w;
    std::vector<std::string> gone;
    w.registry().on_destroy<Name>().connect<+[](std::vector<std::string>& out, entt::registry& reg, Entity e) {
        out.push_back(reg.get<Name>(e).value);
    }>(gone);
    Entity root = w.create("root"), a = w.create("a"), b = w.create("b"), leaf = w.create("leaf"), other = w.create("other");
    w.setParent(a, root, false);
    w.setParent(b, root, false);
    w.setParent(leaf, a, false);
    w.setSiblingIndex(b, 0); // b before a
    w.destroyWithChildren(root);
    for (Entity e : {root, a, b, leaf}) CHECK(w.pendingDestroy(e));
    CHECK_FALSE(w.pendingDestroy(other));
    CHECK(w.pendingDestroyCount() == 4);
    w.flushDestroyed();
    CHECK(gone == std::vector<std::string>{"b", "leaf", "a", "root"});
    CHECK(w.size() == 1);
    CHECK(w.pendingDestroyCount() == 0);

    // Several at once, one inside another, one no longer there.
    Entity p = w.create("p"), c = w.create("c"), q = w.create("q");
    w.setParent(c, p, false);
    const Entity list[] = {c, root, p, q, q};
    w.destroyWithChildren(list);
    CHECK(w.pendingDestroyCount() == 3);
    w.flushDestroyed();
    CHECK(w.size() == 1);
}

TEST_CASE("World::destroyWithChildren survives a parent cycle from a corrupt file") {
    World w;
    Entity a = w.create("a"), b = w.create("b");
    w.add<Parent>(a, Parent{b});
    w.add<Parent>(b, Parent{a});
    w.destroyWithChildren(a);
    w.flushDestroyed();
    CHECK(w.size() == 0);

    // And a very deep hierarchy.
    Entity top = w.create(), last = top;
    for (int i = 0; i < 50000; ++i) {
        Entity e = w.create();
        w.add<Parent>(e, Parent{last});
        last = e;
    }
    w.destroyWithChildren(top);
    w.flushDestroyed();
    CHECK(w.size() == 0);
}

TEST_CASE("World::destroy from a destroy hook joins the running flush") {
    World w;
    struct Owner {
        Entity owned = kNullEntity;
    };
    w.registry().on_destroy<Owner>().connect<+[](World& world, entt::registry& reg, Entity e) { world.destroy(reg.get<Owner>(e).owned); }>(w);
    // Enough of them that the pending list has to grow while it is walked.
    for (int i = 0; i < 100; ++i) {
        const Entity owned = w.create();
        w.destroy(w.create());
        const Entity owner = w.create();
        w.add<Owner>(owner, Owner{owned});
        w.destroy(owner);
    }
    w.flushDestroyed();
    CHECK(w.size() == 0);
    CHECK(w.pendingDestroyCount() == 0);
}

TEST_CASE("World::pendingDestroy tells a recycled entity from the old one") {
    World w;
    const Entity old = w.create();
    w.destroy(old);
    w.destroyImmediate(old);
    const Entity fresh = w.create(); // takes the same slot
    REQUIRE(entt::to_entity(fresh) == entt::to_entity(old));
    CHECK_FALSE(w.pendingDestroy(fresh));
    CHECK_FALSE(w.pendingDestroy(kNullEntity));
    w.flushDestroyed();
    CHECK(w.valid(fresh));
    w.destroy(fresh);
    CHECK(w.pendingDestroy(fresh));
    w.clear();
    CHECK_FALSE(w.pendingDestroy(fresh));
}
