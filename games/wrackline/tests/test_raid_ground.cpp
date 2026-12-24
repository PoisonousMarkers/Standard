// The ground of a raid as the simulation sees it: that everything on it can be reached, stands free,
// and that machines and player have somewhere to go when the tide comes.
#include "LootFiles.h"
#include "RaidGround.h"
#include "Robots.h"
#include "RaidSea.h"
#include "TideGround.h"
#include <cstdio>
#include <map>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

struct Ground {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics}, wide{world, physics};
    Art art; // nothing is drawn
    Tuning tuning;
    RaidGround ground;
    wl::Field field = ground.field();
    RaidMap map = ground.map();
    size_t boxes = 0;

    Ground() {
        field.build(world, art);
        physics.sync();
        for ([[maybe_unused]] const Entity e : world.view<RigidBody>()) ++boxes;
        REQUIRE(nav.build(field.nav));
        REQUIRE(wide.build(field.wideNav));
    }
    const Navigation& meshFor(RobotKind k) const { return k == RobotKind::Bulwark ? wide : nav; }
    // On the mesh or right beside it, and connected with the start.
    bool reached(const Navigation& n, const vec3& p, float near = 0.6f) const {
        const auto at = n.nearestPoint(p, vec3(near, 0.6f, near));
        const auto from = n.nearestPoint(field.start.position, vec3(2.0f));
        return at && from && flat(*at, p) <= near && n.isReachable(*from, *at);
    }
    RayHit down(float x, float z, float from = 12.5f) { return physics.raycast(Ray{{x, from, z}, {0, -1, 0}}, 40.0f, kLayerWorld); }
    // Room for a body of this size, standing there.
    bool free(const vec3& p, const vec3& half, float yaw = 0.0f) { return physics.overlapBox(p + vec3(0, half.y + 0.05f, 0), half, glm::angleAxis(yaw, math::kUp), kLayerWorld).empty(); }
};

// Building it takes a while, so the cases of one run share it. Nobody leaves the water up.
Ground& ground() {
    static Ground g;
    g.nav.setFloodLevel(-100.0f);
    g.wide.setFloodLevel(-100.0f);
    return g;
}

// A player who follows a line of points at a run.
struct Walker {
    Ground& g;
    Entity body = g.world.create("Walker");
    PlayerMotor motor;
    PlayerInput in;
    float seconds = 0.0f, health = 100.0f;
    explicit Walker(Ground& ground, const vec3& at) : g(ground), motor(ground.physics, at, body, ground.tuning.move) { hold(0.5f); }
    ~Walker() { g.world.destroyImmediate(body); }
    void step() {
        health -= motor.step(in, Footing{}, 0.0f, false, kDt).fallDamage;
        in.jumpPressed = false;
        seconds += kDt;
    }
    void hold(float time) {
        in.move = {0, 0};
        in.jumpHeld = false;
        for (float t = 0.0f; t < time; t += kDt) step();
    }
    // False when it gets stuck. `jump`: up whatever is in the way.
    bool to(const vec3& p, bool jump = false, bool sprint = false, float near = 0.4f) {
        const float limit = flat(motor.feet(), p) / 2.0f + 4.0f;
        in.move = {0, 1};
        in.sprint = sprint;
        for (float t = 0.0f; t < limit; t += kDt) {
            const vec3 off = p - motor.feet();
            if (glm::length(vec2(off.x, off.z)) < near && std::abs(off.y) < 1.0f) return true;
            in.yaw = std::atan2(-off.x, -off.z);
            in.jumpHeld = jump;
            in.jumpPressed = jump && motor.state() == MoveState::Ground && motor.horizontalSpeed() < 1.0f && t > 0.3f;
            step();
        }
        return false;
    }
    bool along(const std::vector<vec3>& path, bool sprint = false) {
        for (const vec3& p : path)
            if (!to(p, false, sprint)) {
                CAPTURE(p.x);
                CAPTURE(p.z);
                FAIL_CHECK("stuck at ", motor.feet().x, " ", motor.feet().y, " ", motor.feet().z);
                return false;
            }
        return true;
    }
};
} // namespace

TEST_CASE("raid ground: what it costs") {
    Ground& g = ground();
    std::printf("raid ground: %zu boxes; navmesh %.0f ms, %zu tiles, %zu polygons; the Bulwark's %.0f ms, %zu tiles, %zu polygons\n", g.boxes, static_cast<double>(g.nav.lastBuildMs()), g.nav.tileCount(),
                g.nav.polygonCount(), static_cast<double>(g.wide.lastBuildMs()), g.wide.tileCount(), g.wide.polygonCount());
    CHECK(g.boxes < 600);
}

TEST_CASE("raid ground: heights as asked for are heights as built, and no slope is too steep") {
    Ground& g = ground();
    for (const RaidSite& s : RaidGround::sites()) {
        CAPTURE(std::string(s.name));
        CHECK(s.from - s.to >= 45.0f);
        CHECK(s.from - s.to <= 55.0f);
        CHECK(RaidGround::height(s.middle()) == s.height);
    }
    for (float z = RaidGround::kShore - 0.5f; z > RaidGround::kBarrage; z -= 1.0f) {
        CAPTURE(z);
        const float slope = math::degrees(std::atan(std::abs(RaidGround::height(z - 0.5f) - RaidGround::height(z + 0.5f))));
        CHECK(slope < 14.0f);
        // The two lanes, and the embankment beside its few blocks.
        for (const float x : {-37.5f, -36.0f, -34.5f, 26.5f, 28.0f, 29.5f, 37.5f, 40.0f, 42.0f}) {
            const RayHit hit = g.down(x, z);
            REQUIRE(hit);
            CAPTURE(x);
            CHECK(hit.point.y == doctest::Approx(RaidGround::height(x, z)).epsilon(0.003));
        }
    }
    CHECK(RaidGround::height(0, -390) == -8.0f);
    CHECK(RaidGround::height(40, -390) == -4.0f);
}

TEST_CASE("raid ground: there is a floor everywhere, and walls all round") {
    Ground& g = ground();
    for (float x = -44.95f; x < 45.0f; x += 0.7f)
        for (float z = RaidGround::kBarrage + 0.05f; z < RaidGround::kShore; z += 0.7f) {
            const RayHit hit = g.down(x, z);
            if (!hit || hit.point.y < RaidGround::height(x, z) - 0.02f) FAIL_CHECK("a hole at ", x, " ", z);
        }
    // From high water, and from as high as anything to stand on.
    for (const float y : {7.0f, 9.5f, 12.5f})
        for (float z = RaidGround::kBarrage + 1.0f; z < RaidGround::kShore; z += 1.0f)
            for (const float side : {-1.0f, 1.0f}) {
                const RayHit hit = g.physics.raycast(Ray{{side * 44.0f, y, z}, {side, 0, 0}}, 3.0f, kLayerWorld);
                REQUIRE(hit);
                CHECK(std::abs(hit.point.x) <= RaidGround::kHalfWidth + 0.01f);
            }
    // Nothing one can stand on is close under the top of the walls: a climb is 2.2 m at most.
    for (float x = -44.5f; x < 45.0f; x += 0.5f)
        for (float z = RaidGround::kBarrage + 0.5f; z < RaidGround::kShore; z += 0.5f) {
            if (std::min({x + 45.0f, 45.0f - x, z - RaidGround::kBarrage, RaidGround::kShore - z}) > 3.0f) continue;
            if (g.down(x, z).point.y > 13.0f - 3.6f) FAIL_CHECK("a step over the wall at ", x, " ", z);
        }
}

TEST_CASE("raid ground: start, exits and things can be reached on foot and stand free") {
    Ground& g = ground();
    CHECK(g.reached(g.nav, g.field.start.position));
    CHECK(g.free(g.field.start.position, {0.4f, 0.9f, 0.4f}));
    std::map<ExitKind, int> kinds;
    for (const ExitPlace& e : g.map.exits) {
        CAPTURE(e.name);
        ++kinds[e.kind];
        for (const vec3& p : {e.at, e.board}) {
            if (&p == &e.board && (e.kind == ExitKind::Gate || e.kind == ExitKind::Hatch)) continue;
            CHECK(g.reached(g.nav, p));
            CHECK(p.y == doctest::Approx(RaidGround::height(p.x, p.z)));
            CHECK(g.free(p, {0.4f, 0.9f, 0.4f}));
        }
        // The car comes down to its place and the boat rises with the water: nothing over them.
        if (e.kind == ExitKind::Skip) {
            CHECK(g.free(e.board, {1.2f, 10.0f, 1.2f}));
            CHECK(g.free(e.board + vec3(3.4f, 0, 0), {0.4f, 10.0f, 0.4f})); // its mast
        }
        if (e.kind == ExitKind::Boat) {
            CHECK(g.free(e.board, {1.4f, 8.0f, 2.8f}));
            CHECK(g.free(e.at, {1.0f, 8.0f, 1.0f}));
        }
        if (e.kind == ExitKind::Hatch) CHECK(g.free(e.at, {1.8f, 2.0f, 1.8f}));
    }
    CHECK(kinds == std::map<ExitKind, int>{{ExitKind::Gate, 1}, {ExitKind::Skip, 3}, {ExitKind::Boat, 3}, {ExitKind::Hatch, 1}});

    const LootData data = shippedLoot();
    int keys = 0;
    for (const RaidThing& t : g.ground.things()) {
        CAPTURE(t.item);
        CAPTURE(t.at.z);
        const wl::ItemDef* d = data.find(t.item);
        REQUIRE(d);
        CHECK(t.count >= 1);
        CHECK(t.count <= d->stack);
        CHECK(g.reached(g.nav, t.at));
        CHECK(g.free(t.at, {0.4f, 0.4f, 0.4f}));
        if (t.item != kHatchKey) continue;
        ++keys;
        for (const ExitPlace& e : g.map.exits)
            if (e.kind == ExitKind::Hatch) CHECK(std::string(RaidGround::siteAt(e.at.z)) == RaidGround::siteAt(t.at.z));
    }
    CHECK(keys == 1);
    for (const RaidLoot& l : g.ground.loot()) {
        CAPTURE(l.id);
        CHECK(g.reached(g.nav, l.at));
    }
}

TEST_CASE("raid ground: every place for a case is free, level and can be opened from its front") {
    Ground& g = ground();
    const LootData data = shippedLoot();
    int high = 0;
    for (const Loot::Site& s : g.ground.lootSites()) {
        CAPTURE(s.id);
        REQUIRE(data.sites.count(s.id) == 1);
        const LootSite& site = data.sites.at(s.id);
        CHECK(site.places.size() >= 5);
        CHECK(site.places.size() <= 8);
        CHECK(site.casesMin >= 1);
        CHECK(site.casesMax <= 3);
        CHECK(site.name == RaidGround::siteAt(s.origin.z));
        for (const auto& [id, other] : data.sites) // the same things in them as on the real one
            if (id != s.id && other.name == site.name) CHECK(other.kinds == site.kinds);
        for (const auto& [place, piece] : site.places) {
            const Container& kind = *data.container(piece);
            const vec3 half = kind.half();
            CAPTURE(piece);
            const vec3 p = place.position + s.origin;
            const quat turn = glm::angleAxis(place.yaw, math::kUp);
            CAPTURE(place.position.x);
            CAPTURE(place.position.z);
            CHECK(std::string(RaidGround::siteAt(p.z)) == site.name);
            CHECK(g.physics.overlapBox(p + vec3(0, half.y + 0.02f, 0), half, turn, kLayerWorld).empty());
            for (const vec3& corner : {vec3(1, 0.5f, 1), vec3(-1, 0.5f, 1), vec3(1, 0.5f, -1), vec3(-1, 0.5f, -1)}) {
                const RayHit hit = g.physics.raycast(Ray{p + turn * (corner * vec3(half.x - 0.05f, 1.0f, half.z - 0.05f)), vec3(0, -1, 0)}, 2.0f, kLayerWorld);
                REQUIRE(hit);
                CHECK(hit.distance == doctest::Approx(0.5f).epsilon(0.02));
            }
            const vec3 front = p + turn * vec3(0, 0, -half.z - 0.6f);
            CHECK(g.free(front, {0.35f, 0.9f, 0.35f}));
            if (place.position.y > 0.1f) ++high; // the climbs are walked below
            else CHECK(g.reached(g.nav, front, 0.8f));
        }
    }
    CHECK(high == 1);
    // Put out by the loot itself, a few at each site.
    Loot loot(g.world, g.physics, g.art, data);
    std::map<std::string, int> most;
    for (u64 seed = 1; seed < 40; ++seed) {
        loot.start(seed, g.ground.lootSites());
        std::map<std::string, int> n;
        for (const Loot::Case& c : loot.cases()) ++n[c.site];
        CHECK(n.size() == 7);
        for (const auto& [id, cases] : n) {
            CHECK(cases >= 1);
            CHECK(cases <= 3);
            most[id] = std::max(most[id], cases);
        }
    }
    CHECK(most["raid_causeway"] == 2);
    CHECK(most["raid_outfall"] == 3);
}

TEST_CASE("raid ground: machines stand on their own mesh and can drive their whole way") {
    Ground& g = ground();
    std::map<std::string, std::string> at;
    for (const Post& p : g.field.posts) {
        CAPTURE(p.id);
        CHECK(at.emplace(p.id, RaidGround::siteAt(p.at.position.z)).second);
        CHECK(std::string(RaidGround::siteAt(p.at.position.z)) != "Causeway");
        CHECK(p.home.contains(p.at.position));
        if (p.kind == RobotKind::Lark) {
            CHECK(p.route.empty());
            CHECK(p.at.position.y > RaidGround::height(p.at.position.z) + 6.0f);
            CHECK(g.free(p.at.position, vec3(1.5f)));
            continue;
        }
        if (p.kind == RobotKind::Gantry) {
            // It has no mesh: straight on from stop to stop, 11.7 m wide, over what is no higher than cover to climb.
            REQUIRE(p.route.size() >= 4);
            for (size_t i = 0; i < p.route.size(); ++i) {
                const vec3 &a = p.route[i], &b = p.route[(i + 1) % p.route.size()];
                CHECK(p.home.contains(a));
                CHECK(a.y >= p.route[0].y); // that is where it waits for the sea
                for (float u = 0.0f; u < 1.0f; u += 1.0f / flat(a, b)) {
                    const vec3 at = math::lerp(a, b, u), low = std::max(RaidGround::height(at.x, at.z - 8.0f), RaidGround::height(at.x, at.z + 8.0f)) * math::kUp;
                    CAPTURE(at.x);
                    CAPTURE(at.z);
                    CHECK(g.free({at.x, low.y + 1.2f, at.z}, {5.7f, 0.8f, 5.4f}, std::atan2(b.x - a.x, b.z - a.z)));
                    // None of the ways out are in reach of its circle.
                    for (const ExitPlace& e : g.map.exits) CHECK(flat(e.at, at) > 20.0f);
                }
            }
            CHECK(flat(p.at.position, g.field.start.position) > 60.0f);
            continue;
        }
        const Navigation& n = g.meshFor(p.kind);
        const float room = p.kind == RobotKind::Bulwark ? 1.3f : 0.8f;
        REQUIRE(p.route.size() >= 4);
        for (size_t i = 0; i < p.route.size(); ++i) {
            const vec3 &a = p.route[i], &b = p.route[(i + 1) % p.route.size()];
            CAPTURE(i);
            CHECK(p.home.contains(a));
            CHECK(g.reached(n, a, 0.3f));
            CHECK(g.free(a, {room, 0.8f, room}));
            float length = 0.0f;
            const std::vector<vec3> path = n.findPath(a, b);
            REQUIRE(path.size() >= 2);
            for (size_t k = 1; k < path.size(); ++k) length += flat(path[k - 1], path[k]);
            CHECK(length < 1.4f * flat(a, b));
            for (const vec3& k : path) CHECK(p.home.contains(k));
        }
        // The start has nobody in sight.
        CHECK(flat(p.at.position, g.field.start.position) > 60.0f);
    }
    CHECK(at.size() == 10);
}

// The real ones, with nobody about.
TEST_CASE("raid ground: the real machines drive their rounds, and up to the embankment when called there") {
    Ground& g = ground();
    std::mt19937 rng{7};
    std::vector<FxEvent> fx;
    RobotContext c;
    c.world = &g.world, c.physics = &g.physics, c.nav = &g.nav, c.wideNav = &g.wide, c.art = &g.art, c.tuning = &g.tuning, c.fx = &fx, c.rng = &rng;
    c.hurtPlayer = [](float, const vec3&) { FAIL_CHECK("somebody was hurt"); };
    c.player.feet = c.playerThen.feet = {0, 8, 26};
    std::vector<std::unique_ptr<Robot>> robots;
    for (const Post& p : g.field.posts) robots.push_back(std::make_unique<Robot>(c, static_cast<int>(robots.size()) + 1, p.kind, p.at.position, p.at.yaw, p.home, p.route));
    std::vector<std::vector<bool>> seen;
    for (const Post& p : g.field.posts) seen.emplace_back(p.route.size(), false);
    const auto run = [&](float seconds, const std::function<void()>& each) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            for (auto& r : robots) r->step(c, kDt);
            fx.clear();
            g.physics.step(kDt);
            c.time += kDt;
            each();
        }
    };
    run(260.0f, [&] {
        for (size_t i = 0; i < robots.size(); ++i) {
            const Post& p = g.field.posts[i];
            for (size_t k = 0; k < p.route.size(); ++k)
                if (glm::length(robots[i]->position() - p.route[k]) < 2.0f) seen[i][k] = true;
        }
    });
    for (size_t i = 0; i < robots.size(); ++i) {
        const Post& p = g.field.posts[i];
        CAPTURE(p.id);
        CHECK(robots[i]->mood() == Mood::Working);
        CHECK(p.home.contains(robots[i]->position()));
        for (size_t k = 0; k < p.route.size(); ++k) {
            CAPTURE(k);
            CHECK(seen[i][k]);
        }
    }
    // Something up there that wants looking at. A Locker does not listen; it has the Drover's mesh. A Gantry comes as near as its round goes.
    const auto stays = [](RobotKind k) { return k == RobotKind::Lark || k == RobotKind::Gantry; };
    std::vector<float> nearest(robots.size(), 1.0e9f);
    const auto up = [&](size_t i) {
        const float at = g.field.posts[i].home.centre().z;
        return vec3(39.5f, RaidGround::height(39.5f, at), at);
    };
    run(60.0f, [&] {
        for (size_t i = 0; i < robots.size(); ++i) {
            if (!robots[i]->hears() || stays(g.field.posts[i].kind)) continue;
            robots[i]->attend(c, up(i));
            nearest[i] = std::min(nearest[i], glm::length(robots[i]->position() - up(i)));
        }
    });
    for (size_t i = 0; i < robots.size(); ++i) {
        if (!robots[i]->hears() || stays(g.field.posts[i].kind)) continue;
        CAPTURE(g.field.posts[i].id);
        CHECK(nearest[i] < 8.0f); // a Bulwark stops at 7
        CHECK(robots[i]->position().y > RaidGround::height(0, robots[i]->position().z) + 3.0f);
    }
    for (auto& r : robots) r->remove(c);
    g.world.flushDestroyed(); // the other cases use this ground too
    g.physics.sync();
}

TEST_CASE("raid ground: crates and cables stand free, near a machine's way and not in it") {
    Ground& g = ground();
    REQUIRE(g.field.distractions.size() >= 6);
    for (const Distractions::Spot& s : g.field.distractions) {
        CAPTURE(s.at.x);
        CAPTURE(s.at.z);
        CHECK(g.reached(g.nav, s.at));
        const vec3 ahead = yawForward(s.yaw);
        if (s.kind == BreakKind::Crate) CHECK(g.free(s.at + ahead * 0.7f, {0.45f, 0.8f, 1.2f}, s.yaw)); // with room to fall
        else CHECK(g.free(s.at, {1.0f, 1.1f, 0.4f}, s.yaw));
        float nearest = 1.0e9f;
        for (const Post& p : g.field.posts)
            for (size_t i = 0; i < p.route.size(); ++i) {
                const vec3 &a = p.route[i], &b = p.route[(i + 1) % p.route.size()];
                const std::vector<vec3> path = p.kind == RobotKind::Gantry ? std::vector<vec3>{a, b} : g.meshFor(p.kind).findPath(a, b);
                if (p.kind == RobotKind::Gantry) { // a foot must not come down on it
                    for (float u = 0.0f; u < 1.0f; u += 0.02f) CHECK(flat(s.at, math::lerp(a, b, u)) > 7.5f);
                }
                for (size_t k = 1; k < path.size(); ++k) {
                    const vec3 way = path[k] - path[k - 1];
                    const float t = math::saturate(glm::dot(s.at - path[k - 1], way) / std::max(glm::dot(way, way), 1.0e-4f));
                    nearest = std::min(nearest, flat(s.at, path[k - 1] + way * t));
                }
            }
        CHECK(nearest > 1.8f);
        CHECK(nearest < 16.0f);
    }
}

TEST_CASE("raid ground: a lost pack lies on dry ground that can be walked to, wherever you fell") {
    Ground& g = ground();
    const float line = RaidRules{}.times.wrackLine;
    for (const vec3& fell : {vec3(-60, 0, -500), vec3(-44.9f, -8, -413), vec3(0, 0, -200), vec3(40, 1, -300), vec3(44.9f, 5, -20), vec3(12, 8, 27), vec3(10, 6, -34)}) {
        const vec3 at = g.map.wrack(fell, line);
        CHECK(at.y == doctest::Approx(line).epsilon(0.01));
        CHECK(at.y > TideChart::kStart);
        CHECK(g.reached(g.nav, at, 1.0f));
        CHECK(g.down(at.x, at.z).point.y == doctest::Approx(at.y).epsilon(0.01));
    }
}

TEST_CASE("raid ground: the player can run from the start to the Outfall and to every exit") {
    Ground& g = ground();
    const vec3 start = g.field.start.position;
    const vec3 end{0, -8, -398};
    {
        Walker w(g, start);
        REQUIRE(w.along(g.nav.findPath(start, end)));
        const float jog = w.seconds;
        CHECK(w.motor.feet().y == doctest::Approx(-8.0f).epsilon(0.01));
        CHECK(jog < 125.0f);
        CHECK(jog > 80.0f);
        w.seconds = 0.0f;
        REQUIRE(w.along(g.nav.findPath(end, start), true));
        std::printf("raid ground: from the start to the Outfall in %.0f s at a jog, and back in %.0f s sprinting when the breath lasts\n", static_cast<double>(jog), static_cast<double>(w.seconds));
        CHECK(w.health == 100.0f);
    }
    for (const ExitPlace& e : g.map.exits) {
        CAPTURE(e.name);
        Walker w(g, start);
        CHECK(w.along(g.nav.findPath(start, e.at)));
        CHECK(w.to(e.board));
        CHECK(flat(w.motor.feet(), e.board) < 0.6f);
        CHECK(w.health == 100.0f);
    }
    // Up on the embankment at the Outfall, and home along it.
    const vec3 up{40, -4, -400};
    Walker w(g, end);
    REQUIRE(w.along(g.nav.findPath(end, up)));
    CHECK(w.motor.feet().y == doctest::Approx(-4.0f).epsilon(0.01));
    std::vector<vec3> home;
    for (float z = -400.0f; z < -44.0f; z += 8.0f) home.push_back({40, RaidGround::height(40, z), z});
    CHECK(w.along(home));
    CHECK(w.motor.feet().y == doctest::Approx(5.0f).epsilon(0.01));
}

TEST_CASE("raid ground: what is meant to be climbed can be climbed") {
    Ground& g = ground();
    struct Climb { const char* what; vec3 from; std::vector<vec3> by; };
    std::vector<Climb> climbs{{"the lightship's deck, from the shore", {-0.5f, 3, -73}, {{-0.5f, 4.7f, -77}, {-0.5f, 6.5f, -79.5f}, {-7, 6.5f, -80}}},
                              {"and from the sea", {-15.7f, 3, -93}, {{-15.7f, 4.7f, -89}, {-15.7f, 6.5f, -86.5f}}},
                              {"the pumphouse's pipe bank", {-38, 0, -149}, {{-42.2f, 0.9f, -149}, {-41, 1.8f, -151.5f}}},
                              {"the high sluice", {-42.5f, -2, -210}, {{-42.5f, -0.4f, -214.5f}, {-42.5f, 1, -217}}},
                              {"the drums' shelf", {-38, -4, -268}, {{-40.7f, -3, -268}, {-42.5f, -1.1f, -268}}},
                              {"the outfall's step", {-37, -8, -379}, {{-40.5f, -6.5f, -379}, {-42.5f, -4.6f, -379}}}};
    for (size_t i = 1; i < 7; ++i) { // the embankment from each site
        const float y = RaidGround::sites()[i].height, up = RaidGround::height(40, RaidGround::sites()[i].middle()), z = RaidGround::sites()[i].middle() - 17.5f;
        climbs.push_back({RaidGround::sites()[i].name, {31.0f, y, z}, {{34.7f, 0.5f * (y + up), z}, {37.5f, up, z}}});
    }
    for (const Climb& c : climbs) {
        CAPTURE(std::string(c.what));
        Walker w(g, c.from);
        for (const vec3& p : c.by) {
            CAPTURE(p.y);
            REQUIRE(w.to(p, true));
            w.hold(1.2f);
            CAPTURE(w.motor.feet().x);
            CAPTURE(w.motor.feet().z);
            CHECK(w.motor.feet().y == doctest::Approx(p.y).epsilon(0.02));
        }
    }
}

// Whatever you can get to you can leave: a mesh for somebody who climbs, and no ground that is cut off from it.
TEST_CASE("raid ground: walking off the embankment does not hurt") {
    Ground& g = ground();
    for (size_t i = 1; i < RaidGround::sites().size(); ++i) {
        const float z = RaidGround::sites()[i].middle() - 21.0f; // past the ramp and the blocks to climb
        CAPTURE(z);
        Walker w(g, {38.0f, RaidGround::height(38.0f, z), z});
        CHECK(w.to({33.0f, RaidGround::height(33.0f, z), z}));
        CHECK(w.health == 100.0f);
    }
}

TEST_CASE("raid ground: there is no hole to get stuck in") {
    Ground& g = ground();
    Navigation climber(g.world, g.physics);
    NavMeshSettings s = g.field.nav;
    s.agentRadius = 0.4f;
    s.agentHeight = 1.3f;
    s.maxClimb = 2.0f;
    s.maxSlopeDegrees = 45.0f;
    s.cellSize = 0.2f;
    s.minRegionSize = 1.0f;
    REQUIRE(climber.build(s));
    const vec3 start = *climber.nearestPoint(g.field.start.position);
    int looked = 0;
    for (float x = -44.5f; x < 45.0f; x += 0.75f)
        for (float z = RaidGround::kBarrage + 0.5f; z < RaidGround::kShore; z += 0.75f) {
            const auto p = climber.nearestPoint({x, RaidGround::height(x, z), z}, {0.3f, 0.3f, 0.3f});
            if (!p || !g.free(*p, {0.05f, 0.5f, 0.05f})) continue; // the mesh goes on inside a box
            ++looked;
            if (!climber.isReachable(start, *p)) FAIL_CHECK("cut off: ", p->x, " ", p->y, " ", p->z);
        }
    CHECK(looked > 40000);
}

TEST_CASE("raid ground: at every hour each machine has high ground to go to") {
    Ground& g = ground();
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring}) {
        const RealTide tide(RaidRules{}, d);
        const double end = static_cast<double>(RaidRules{}.timesFor(d).length);
        for (double t = 0.0; t <= end; t += 10.0) {
            const float water = tide.height(t);
            floodGround(water, g.nav, g.wide);
            for (const Post& p : g.field.posts) {
                if (p.kind == RobotKind::Lark || p.kind == RobotKind::Gantry) continue; // that one goes to the deep
                const Navigation& n = g.meshFor(p.kind);
                for (const vec3& at : p.route) {
                    if (water - at.y > 1.0f) continue; // left long ago
                    const auto high = n.nearestHighGround(at, std::max(water, tide.height(t + 240.0)) - kPickerHull + 0.1f, 1200.0f);
                    CAPTURE(p.id);
                    CAPTURE(t);
                    REQUIRE(high);
                    CHECK(high->highEnough);
                }
            }
        }
    }
}

// The rule they will follow (TideRetreat.h), on this ground, for a whole raid: nobody is caught.
TEST_CASE("raid ground: machines that leave when the water reaches their hull get to the bank") {
    Ground& g = ground();
    const auto kinds = standInKinds(g.tuning.robots);
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring}) {
        const RealTide tide(RaidRules{}, d);
        struct Machine {
            const Post* post;
            const Navigation* nav;
            float hull, speed;
            vec3 at;
            TideRetreat rule;
            std::vector<vec3> path;
            float since = 10.0f;
            bool stranded = false;
        };
        std::vector<Machine> all;
        for (const Post& p : g.field.posts) {
            if (p.kind == RobotKind::Lark || p.kind == RobotKind::Gantry) continue;
            const StandInKind& k = kinds[p.kind == RobotKind::Bulwark ? 2 : p.kind == RobotKind::Drover ? 0 : 1];
            RetreatNumbers numbers;
            numbers.hull = k.hull;
            const float speed = p.kind == RobotKind::Locker ? g.tuning.locker.speed : k.hurry;
            all.push_back({&p, &g.meshFor(p.kind), k.hull, speed, p.at.position, TideRetreat(numbers), {}});
        }
        const double end = static_cast<double>(RaidRules{}.timesFor(d).length);
        constexpr float dt = 0.1f;
        float wettest = 0.0f;
        // From low water on: they start at their posts.
        for (double t = 0.4 * end; t < end; t += static_cast<double>(dt)) {
            const float water = tide.height(t);
            floodGround(water, g.nav, g.wide);
            const TideClock clock = tide.clock(t);
            for (Machine& m : all) {
                std::vector<vec3> taken;
                for (const Machine& o : all)
                    if (&o != &m) taken.push_back(o.rule.goal());
                const auto state = m.rule.step(m.at, clock, *m.nav, taken, dt);
                m.stranded = m.stranded || state == TideRetreat::State::Stranded;
                if (!m.stranded) wettest = std::max(wettest, water - m.at.y - m.hull);
                if (state != TideRetreat::State::Leaving) continue;
                m.since += dt;
                if (m.since > 1.0f || m.path.empty()) m.path = m.nav->findPath(m.at, m.rule.goal(), true), m.since = 0.0f;
                float go = m.speed * dt;
                while (go > 0.0f && !m.path.empty()) {
                    const float left = glm::length(m.path.front() - m.at);
                    if (left <= go) m.at = m.path.front(), m.path.erase(m.path.begin()), go -= left;
                    else m.at += (m.path.front() - m.at) * (go / left), go = 0.0f;
                }
            }
        }
        for (const Machine& m : all) {
            CAPTURE(m.post->id);
            CAPTURE(m.at.x);
            CAPTURE(m.at.z);
            CHECK_FALSE(m.stranded);
            CHECK(m.at.y > 6.0f); // the bank
        }
        std::printf("raid ground, %s: water over a hull on the way out at most %.2f m\n", RaidRules{}.rules(d).name.c_str(), static_cast<double>(wettest));
        CHECK(wettest < 0.9f);
    }
}

TEST_CASE("raid ground: the boats get their water within their hours on every setting") {
    Ground& g = ground();
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring}) {
        const RaidRules rules;
        const RealTide tide(rules, d);
        StandInPack pack;
        const Raid raid(rules, d, tide, g.map, pack, 1);
        for (size_t i = 0; i < raid.exits(); ++i) {
            CAPTURE(raid.place(i).name);
            const Raid::Window w = raid.window(i);
            CHECK(w.to - w.from > 60.0);
            if (raid.place(i).kind != ExitKind::Boat) continue;
            CHECK(tide.height(w.from) - raid.place(i).at.y == doctest::Approx(raid.times().boatDepth).epsilon(0.01));
            CHECK(tide.height(w.to + static_cast<double>(raid.times().boatWait)) - raid.place(i).at.y > raid.times().boatDepth);
        }
    }
}
