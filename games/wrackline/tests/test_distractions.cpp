// Crates to tip and cables to cut: breaking them, what is left, and where they stand.
#include "Distractions.h"
#include "Fight.h"
#include "Sim.h"

using namespace wl;

namespace {
const Distractions::Spot kCrate{BreakKind::Crate, {-20, 0, -35}, 0.0f}, kCable{BreakKind::Cable, {-10, 0, -35}, 0.0f};

struct Things : YardWorld {
    Distractions things;
    Things() {
        things.build(world, physics, art, {kCrate, kCable});
        physics.sync();
    }
    void run(float seconds) {
        for (float t = 0; t < seconds; t += kDt) physics.step(kDt);
    }
    RayHit look(const vec3& from, const vec3& to, u32 mask = kLayerWorld | kLayerRobotPart) {
        return physics.raycast(Ray{from, glm::normalize(to - from)}, glm::length(to - from), mask);
    }
    std::vector<Entity> named(const char* name) {
        std::vector<Entity> all;
        for (auto [e, n] : world.view<Name>().each())
            if (n.value == name) all.push_back(e);
        return all;
    }
    int moving(const char* name) {
        int n = 0;
        for (const Entity e : named(name)) n += physics.hasBody(e) && world.get<RigidBody>(e).type == RigidBody::Type::Dynamic && glm::length(physics.linearVelocity(e)) > 0.05f;
        return n;
    }
};
const vec3 kNorth{0, 0, -1};
} // namespace

TEST_CASE("distractions: a crate stands in the way, falls the way it is meant to and stays there") {
    Things t;
    const vec3 from(-20, 1.0f, -32), to(-20, 1.0f, -38);
    const RayHit hit = t.look(from, to);
    REQUIRE(hit);
    CHECK(hit.point.z == doctest::Approx(-34.6f).epsilon(0.001));
    const auto broken = t.things.shot(hit.entity, {0, 0, 1}); // from behind, all the same
    REQUIRE(broken);
    CHECK(broken->kind == BreakKind::Crate);
    CHECK(broken->at == kCrate.at);
    CHECK_FALSE(t.things.shot(hit.entity, kNorth)); // once
    CHECK_FALSE(t.look(from, to));                  // out of the way at once
    t.run(4.0f);
    const Transform& lies = t.world.get<Transform>(hit.entity);
    const vec3 up = lies.rotation * math::kUp;
    CHECK(up.z < -0.98f);
    CHECK(lies.position.z < -35.6f);
    CHECK(lies.position.y == doctest::Approx(0.4f).epsilon(0.05));
    CHECK(std::abs(lies.position.x + 20.0f) < 0.3f);
    CHECK(t.moving("Crate") == 0);
    for (const Entity e : t.named("Crate")) {
        const vec3 p = t.world.get<Transform>(e).position;
        CHECK(p.y > 0.0f);
        CHECK(p.y < 1.0f);
        CHECK(flat(p, kCrate.at) < 4.5f);
    }
    const vec3 there = lies.position;
    t.run(20.0f);
    CHECK(glm::length(t.world.get<Transform>(hit.entity).position - there) < 0.01f);
}

TEST_CASE("distractions: a cable is cut in the middle and its halves hang from the posts") {
    Things t;
    const RayHit hit = t.look({-10.1f, 1.68f, -32}, {-10.1f, 1.68f, -38});
    REQUIRE(hit);
    CHECK_FALSE(t.things.shot(t.look({-10.8f, 1.0f, -32}, {-10.8f, 1.0f, -38}).entity, kNorth)); // a post holds
    const auto broken = t.things.shot(hit.entity, kNorth);
    REQUIRE(broken);
    CHECK(broken->kind == BreakKind::Cable);
    t.run(8.0f);
    CHECK(t.moving("Cable") == 0);
    CHECK_FALSE(t.look({-10.1f, 1.68f, -32}, {-10.1f, 1.68f, -38}));
    CHECK(t.look({-10.8f, 1.0f, -32}, {-10.8f, 1.0f, -38})); // the posts stay
    int hang = 0;
    for (const Entity e : t.named("Cable")) {
        if (t.world.get<RigidBody>(e).type != RigidBody::Type::Dynamic) continue;
        const vec3 p = t.world.get<Transform>(e).position;
        CHECK(std::abs(std::abs(p.x + 10.0f) - 0.74f) < 0.1f); // straight down from an end
        CHECK(p.y > 1.0f);
        CHECK(p.y < 1.95f);
        ++hang;
    }
    CHECK(hang == 6);
}

TEST_CASE("distractions: by hand, only what is near and before you") {
    Things t;
    const vec3 at = kCrate.at;
    CHECK(t.things.inReach(at + vec3(0, 0, 1.7f), kNorth) == BreakKind::Crate);
    REQUIRE(t.things.ahead(at + vec3(0, 0, 1.7f), kNorth));
    CHECK(t.things.ahead(at + vec3(0, 0, 1.7f), kNorth)->at == at + vec3(0, 1.5f, 0)); // on top of it
    CHECK_FALSE(t.things.ahead(at + vec3(0, 0, 1.9f), kNorth));
    CHECK_FALSE(t.things.inReach(at + vec3(0, 0, 1.9f), kNorth));
    CHECK_FALSE(t.things.inReach(at + vec3(0, 0, 1.5f), -kNorth));
    CHECK(t.things.inReach(at + vec3(0, 0, 1.5f), yawForward(math::radians(55.0f))));
    CHECK_FALSE(t.things.inReach(at + vec3(0, 0, 1.5f), yawForward(math::radians(65.0f))));
    CHECK_FALSE(t.things.use(at + vec3(0, 0, 1.9f), kNorth));
    const auto broken = t.things.use(at + vec3(0, 0, 1.5f), kNorth);
    REQUIRE(broken);
    CHECK(broken->kind == BreakKind::Crate);
    CHECK_FALSE(t.things.inReach(at + vec3(0, 0, 1.5f), kNorth)); // broken
    CHECK_FALSE(t.things.use(at + vec3(0, 0, 1.5f), kNorth));
    // The nearest of two.
    t.things.build(t.world, t.physics, t.art, {{BreakKind::Crate, {-20, 0, -35}, 0.0f}, {BreakKind::Cable, {-20, 0, -33.4f}, 0.0f}});
    CHECK(t.things.inReach({-20, 0, -33.3f + 0.7f}, kNorth) == BreakKind::Cable);
    CHECK(t.things.inReach({-20, 0, -34.0f}, kNorth) == BreakKind::Crate);
}

TEST_CASE("distractions: starting over makes everything whole, as often as you like") {
    Things t;
    t.world.flushDestroyed();
    const size_t entities = t.world.size();
    const size_t joints = t.physics.jointCount();
    for (int i = 0; i < 5; ++i) {
        const RayHit crate = t.look({-20, 1.0f, -32}, {-20, 1.0f, -38});
        const RayHit cable = t.look({-10.1f, 1.68f, -32}, {-10.1f, 1.68f, -38});
        REQUIRE(crate);
        REQUIRE(cable);
        CHECK(crate.point.z == doctest::Approx(-34.6f).epsilon(0.001));
        CHECK(cable.point.z == doctest::Approx(-34.96f).epsilon(0.001));
        REQUIRE(t.things.shot(crate.entity, kNorth));
        REQUIRE(t.things.use(kCable.at + vec3(0, 0, 1), kNorth));
        t.run(i % 2 ? 0.2f : 2.0f); // also while it falls
        CHECK(t.world.size() == entities);
        CHECK(t.physics.jointCount() == joints + 6);
        t.things.reset();
        t.run(0.5f);
        t.world.flushDestroyed();
        CHECK(t.world.size() == entities);
        CHECK(t.physics.jointCount() == joints);
        CHECK(t.moving("Crate") + t.moving("Cable") == 0);
    }
    t.things.build(t.world, t.physics, t.art, {kCrate, kCable}); // a second time replaces the first
    t.world.flushDestroyed();
    CHECK(t.world.size() == entities);
}

TEST_CASE("distractions: they stand clear of everything in the yard") {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    const Art art;
    const Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    const size_t before = world.size();
    sim.tryGadgets();
    const auto spots = sim.distractions().spots();
    REQUIRE(spots.size() == 7);
    CHECK(world.size() > before);
    const Yard& y = sim.yard();
    const auto clear = [&](const vec3& p, const vec3& from, const vec3& to) { // metres from a stretch of a way
        const vec2 a(from.x, from.z), d = vec2(to.x, to.z) - a, q(p.x, p.z);
        return glm::length(q - a - d * math::saturate(glm::dot(q - a, d) / std::max(glm::dot(d, d), 1.0e-6f)));
    };
    std::vector<Entity> own;
    for (auto [e, n] : world.view<Name>().each())
        if (n.value == "Crate" || n.value == "Cable") own.push_back(e);
    for (const auto& s : spots) {
        INFO("the one at ", s.at.x, ", ", s.at.z);
        // Nothing else of the yard within its own box: wall, cover, target.
        const vec3 half = s.kind == BreakKind::Crate ? vec3(0.42f, 0.7f, 0.42f) : vec3(0.85f, 1.0f, 0.1f);
        for (const Entity e : physics.overlapBox(s.at + vec3(0, half.y + 0.1f, 0), half, glm::angleAxis(s.yaw, math::kUp), kLayerWorld, false))
            CHECK(std::find(own.begin(), own.end(), e) != own.end());
        // Room for a crate to fall into.
        if (s.kind == BreakKind::Crate) {
            const vec3 lies = s.at + yawForward(s.yaw) * 1.4f + vec3(0, 0.5f, 0);
            CHECK(physics.overlapBox(lies, {0.5f, 0.4f, 0.8f}, glm::angleAxis(s.yaw, math::kUp), kLayerWorld, false).empty());
        }
        for (const vec3& b : y.bandageSpots) CHECK(flat(b, s.at) > 3.0f);
        for (int a = 0; a < static_cast<int>(wl::Area::Count); ++a) CHECK(flat(y.start(static_cast<wl::Area>(a)).position, s.at) > 3.0f);
        for (const vec3& p : y.pickerSpots) CHECK(flat(p, s.at) > 2.5f);
        // The ways the Drovers really drive.
        for (const auto* route : {&y.penRoute, &y.arenaRoute})
            for (size_t i = 0; i < route->size(); ++i) {
                const auto way = nav.findPath((*route)[i], (*route)[(i + 1) % route->size()]);
                REQUIRE(way.size() >= 2);
                for (size_t k = 1; k < way.size(); ++k) CHECK(clear(s.at, way[k - 1], way[k]) > 2.2f);
            }
        // A machine gets near enough to look at it, and you can stand before it.
        const auto standing = [&](float side) { return nav.nearestPoint(s.at + yawForward(s.yaw) * side, {0.6f, 1.0f, 0.6f}).has_value(); };
        CHECK((standing(1.4f) || (s.kind == BreakKind::Cable && standing(-1.4f)))); // a cable has no front
    }
}

TEST_CASE("distractions: not through a wall") {
    YardWorld y;
    Distractions things;
    things.build(y.world, y.physics, y.art, {{BreakKind::Crate, {-40, 0, 1.2f}, 0.0f}}); // inside the pen, by its wall
    y.physics.sync();
    CHECK(things.inReach({-40, 0, -0.3f}, {0, 0, 1}));
    CHECK_FALSE(things.inReach({-40, 0, 2.8f}, {0, 0, -1})); // from outside
    CHECK_FALSE(things.use({-40, 0, 2.8f}, {0, 0, -1}));
}
