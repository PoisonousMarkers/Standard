// The real Flats: reading a site's file, and the ground made of all that are there. The whole map is built once,
// from the shipped files; what is wrong with one of those is said by name.
#include "FlatsGrowth.h"
#include "FlatsLand.h"
#include "Gantry.h"
#include "LineGun.h"
#include "LootFiles.h"
#include "OwnTemp.h"
#include "PlayerMotor.h"
#include "RaidGame.h"
#include "Roster.h"
#include "SiteView.h"
#include "TideGround.h"
#include "assets/Assets.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <map>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

const SitePlan& plan(const std::string& key) {
    for (const SitePlan& p : sitePlans())
        if (p.key == key) return p;
    FAIL("no plan for ", key);
    return sitePlans()[0];
}

// 40 x 40 m on ground of its own, with a trench across it, a wall, a ramp and a rack.
const char* const kSmall = R"({
  "name": "Small site", "ground": -4, "bounds": [-20, 20, -20, 20], "own_ground": true,
  "solids": [{"kind": "ground", "lo": [-20, -2, -20], "hi": [20, 0, 4]}, {"kind": "ground", "lo": [-20, -2, 8], "hi": [20, 0, 20]},
             {"kind": "ground", "lo": [-20, -3, 4], "hi": [20, -1.5, 8]},
             {"kind": "concrete", "lo": [5, 0, -10], "hi": [6, 3, -4]}, {"kind": "thin", "lo": [-6, 0, -10], "hi": [-5, 2, -4]}],
  "ramps": [{"kind": "ramp", "lo": [-3, -1.6, 4], "hi": [0, 0, 8], "axis": "z", "from": 0, "to": -1.5}],
  "turned": [{"kind": "concrete", "at": [12, 0.6, 12], "size": [4, 1.2, 0.6], "yaw": 90}],
  "posts": [{"id": "small drover", "kind": "Drover", "at": [-10, 0, -12], "yaw": 90, "route": [[-10, 0, -12], [-10, 0, 0]]},
            {"id": "small lark", "kind": "Lark", "at": [0, 6, 0]}],
  "loot": [{"piece": "wood_crate", "supply": true, "at": [10, 0, -15], "yaw": 180, "tier": 3, "label": "optics"}, {"piece": "crew_locker", "at": [14, 0, -15], "label": "copper, tools"},
           {"piece": "wall_box", "at": [17, 0, -15]}],
  "things": [{"item": "bandage", "count": 2, "at": [-15, 0, 15]}],
  "exits": [{"kind": "Hatch", "name": "Service hatch", "at": [-15, 0, -15]}],
  "shots": [{"name": "yard", "eye": [0, 2, 15], "look": [0, 1, 0], "minute": 9}]
})";

const std::vector<Container>& kinds() {
    static const std::vector<Container> all = shippedLoot().containers;
    return all;
}

SiteFile small() {
    std::string error;
    std::vector<std::string> wrong;
    const auto s = readSite(plan("cable-halls"), kSmall, kinds(), &error, &wrong);
    REQUIRE_MESSAGE(s, error);
    CHECK(wrong.empty());
    return *s;
}

struct Built {
    World world;
    PhysicsWorld physics{world};
    Art art; // nothing is drawn
    std::shared_ptr<const FlatsLand> land;
    wl::Field field;
    RaidMap map;

    explicit Built(std::shared_ptr<const FlatsLand> l) : land(std::move(l)), field(land->field()), map(land->map()) {
        field.build(world, art);
        physics.sync();
    }
    RayHit down(float x, float z, float from = 60.0f) { return physics.raycast(Ray{{x, from, z}, {0, -1, 0}}, 100.0f, kLayerWorld); }
};

void useAssets() { assets::setRoot(std::string(WL_DATA_DIR) + "/../"); }

// A raid without a screen.
struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    RaidRules rules;
    LootData data = shippedLoot();
    LandRef land;
    RaidGame game;
    explicit Play(LandRef l) : land(l), game(world, physics, nav, tuning, rules, data, art, l) {}
    void step() {
        game.step({}, {}, kDt);
        physics.step(kDt);
        game.sim().fx.clear();
        game.sim().marks.clear();
        game.events.clear();
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) step();
    }
};

// The shipped map. It takes seconds, so the cases of one run share it.
struct Whole : Play {
    std::shared_ptr<const FlatsLand> flats;
    wl::Field field;
    RaidMap map;
    const Navigation &wide, &small;
    explicit Whole(std::shared_ptr<const FlatsLand> l) : Play(l), flats(l), field(l->field()), map(l->map()), wide(*game.sim().context().wideNav), small(*game.sim().context().smallNav) {
        std::printf("flats: %zu sites, %zu machines; navmesh %.0f ms, %zu tiles, %zu polygons; the Bulwark's %.0f ms, %zu polygons; the Picker's %.0f ms, %zu polygons\n", l->files().size(), field.posts.size(),
                    static_cast<double>(nav.lastBuildMs()), nav.tileCount(), nav.polygonCount(), static_cast<double>(wide.lastBuildMs()), wide.polygonCount(), static_cast<double>(small.lastBuildMs()), small.polygonCount());
    }
    const Navigation& meshFor(RobotKind k) const { return k == RobotKind::Bulwark ? wide : k == RobotKind::Picker ? small : nav; }
    RayHit down(float x, float z) { return physics.raycast(Ray{{x, 60.0f, z}, {0, -1, 0}}, 100.0f, kLayerWorld); }
    std::optional<vec3> on(const Navigation& n, const vec3& p, float near) const { return n.nearestPoint(p, vec3(near, 1.0f, near)); }
};
std::filesystem::path kept() { return ownTemp() / "wrackline-test-ways"; }
Whole& flats() {
    static Whole w([] {
        useAssets();
        std::filesystem::remove_all(kept());
        return FlatsLand::load(kept().string());
    }());
    return w;
}
} // namespace

TEST_CASE("site detail: all the parts of a prop change together even when its distant model is shorter") {
    SiteDetail detail;
    const AABB farBox{{-1.98f, -0.2f, -0.7f}, {1.98f, 1.2f, 0.7f}};
    const AABB pipe{{-2.01f, -0.2f, -0.7f}, {2.01f, 1.2f, 0.7f}};
    const auto move = [&](float x) { return detail.select({x, 0.0f, 0.0f}, 1.0f); };

    detail.add({kNullEntity, SiteView::kFar}, farBox);
    CHECK(move(12.0f)); // only the distant model has arrived
    CHECK(detail.shown == SiteView::kFar);
    detail.add({kNullEntity, 0.0f}, pipe);
    CHECK(move(12.0f));
    CHECK(detail.shown == 0.0f);
    detail.add({kNullEntity, 0.0f}, farBox);
    CHECK(move(12.0f)); // the new part must be shown too

    CHECK(detail.bounds.max.x == pipe.max.x);
    CHECK_FALSE(move(152.0f)); // the eye lies between the two outlines' thresholds
    CHECK(move(154.0f));
    CHECK(detail.shown == SiteView::kFar);
    CHECK_FALSE(move(151.8f)); // a small backstep must not switch back
    CHECK(move(150.0f));
    CHECK(detail.shown == 0.0f);
}

TEST_CASE("site detail: a wider distant model cannot leave a gap at the swap") {
    SiteDetail detail;
    const vec3 eye{-151.8f, 0.0f, 0.0f};
    detail.add({kNullEntity, SiteView::kLittle}, {{-1.729f, -1.0f, -1.0f}, {2.233f, 2.5f, 1.5f}});
    detail.select(eye, 1.0f); // past the swap but the far version is still loading
    CHECK(detail.shown == SiteView::kLittle);
    detail.add({kNullEntity, SiteView::kFar}, {{-1.907f, -1.0f, -1.0f}, {2.233f, 2.5f, 1.5f}});
    detail.select(eye, 1.0f);
    CHECK(detail.shown == SiteView::kLittle);
    detail.select({-154.0f, 0.0f, 0.0f}, 1.0f);
    CHECK(detail.shown == SiteView::kFar);
}

TEST_CASE("site detail: a sight brings back the outline and the finer mesh") {
    SiteDetail detail;
    const AABB box{{-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    detail.add({kNullEntity, 0.0f}, box);
    detail.add({kNullEntity, SiteView::kLittle}, box);
    const vec3 eye{220.0f, 0.0f, 0.0f};
    detail.select(eye, 1.0f);
    CHECK(detail.shown < 0.0f);
    detail.select(eye, 0.5f);
    CHECK(detail.shown == SiteView::kLittle);
    detail.select(eye, 0.25f);
    CHECK(detail.shown == 0.0f);

    SiteDetail stone;
    stone.add({kNullEntity, 0.0f}, box, SiteDetail::Reach::NoFarModel);
    stone.select(eye, 0.5f);
    CHECK(stone.shown < 0.0f);
    stone.select({75.0f, 0.0f, 0.0f}, 1.0f);
    CHECK(stone.shown == 0.0f);

    SiteDetail fittings;
    fittings.add({kNullEntity, 0.0f}, box, SiteDetail::Reach::NearOnly);
    fittings.select(eye, 0.5f);
    CHECK(fittings.shown < 0.0f);
    fittings.select(eye, 0.25f);
    CHECK(fittings.shown == 0.0f);
}

TEST_CASE("site detail: backdrop materials stay on their authored side of the far boundary after loading") {
    SiteDetail roofs, wall, both;
    const AABB box{{-4.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 1.0f}};
    const vec3 inside{SiteView::kFar - 0.1f, 0.0f, 0.0f}, outside{SiteView::kFar, 0.0f, 0.0f};
    const auto backdrop = SiteDetail::Reach::Backdrop;
    roofs.add({kNullEntity, 0.0f}, box, backdrop);
    wall.add({kNullEntity, SiteView::kFar}, box, backdrop);
    roofs.select(outside, 1.0f, true); // while loading, an available version can stand in
    wall.select(inside, 1.0f, true);
    CHECK(roofs.shown == 0.0f);
    CHECK(wall.shown == SiteView::kFar);
    roofs.select(outside, 1.0f);
    wall.select(inside, 1.0f);
    CHECK(roofs.shown < 0.0f);
    CHECK(wall.shown < 0.0f);
    roofs.select(inside, 1.0f);
    wall.select(outside, 1.0f);
    CHECK(roofs.shown == 0.0f);
    CHECK(wall.shown == SiteView::kFar);

    both.add({kNullEntity, SiteView::kFar}, box, backdrop);
    both.add({kNullEntity, 0.0f}, box, backdrop);
    both.select(inside, 1.0f);
    CHECK(both.shown == 0.0f);
    both.select(outside, 1.0f);
    CHECK(both.shown >= 0.0f);
}

TEST_CASE("flats: weathering leaves the tide line and seams at their painted heights") {
    for (const char* name : {"cast", "cast_low", "barge", "hull", "lightship", "wreck"}) {
        CAPTURE(name);
        sd::Material wall;
        SiteView::soak(wall, name);
        CHECK(wall.macroVariation > 0.0f);
        CHECK(wall.antiTiling == 0.0f);
        CHECK(wall.detailScale == 0.0f);
    }
    sd::Material steel;
    SiteView::soak(steel, "steel");
    CHECK(steel.detailScale > 1.0f);
    for (const char* name : {"lamp", "blue", "glass", "floor", "weed", "shadow"}) {
        CAPTURE(name);
        sd::Material other;
        SiteView::soak(other, name);
        CHECK(other.macroVariation == 0.0f);
        CHECK(other.detailScale == 0.0f);
    }
}

TEST_CASE("flats: a step across a grass detail boundary does not swap blades back and forth") {
    useAssets();
    const auto bytes = assets::readBytes("sites/flats.plants");
    REQUIRE(bytes.has_value());
    std::vector<FlatsGrowth::Kind> kinds;
    std::vector<FlatsGrowth::Plant> plants;
    REQUIRE(FlatsGrowth::read(*bytes, kinds, plants));
    int checked = 0;
    for (const auto& grass : kinds) {
        if (grass.name != "cordgrass" && grass.name != "marram") {
            CHECK(grass.level(grass.from[0] + 0.01f, 0) == 1);
            continue;
        }
        ++checked;
        for (u8 i = 0; i < 3; ++i) {
            const float edge = grass.from[i];
            u8 nearLevel = grass.level(edge - 1.0f), farLevel = grass.level(edge + 1.0f);
            for (float offset : {0.08f, -0.06f, 0.0f, -0.09f, 0.1f}) {
                nearLevel = grass.level(edge + offset, nearLevel);
                farLevel = grass.level(edge + offset, farLevel);
                CHECK(nearLevel == i);
                CHECK(farLevel == i + 1);
            }
            CHECK(grass.level(edge + 0.3f, nearLevel) == i + 1);
            CHECK(grass.level(edge - 0.3f, farLevel) == i);
            CHECK(grass.level(edge) == i + 1); // first sight or independent still
            CHECK(grass.level(edge - 0.01f) == i);
        }
        CHECK(grass.level(3.0f, 3) == 0);
        CHECK(grass.level(55.0f, 0) == 3);
    }
    CHECK(checked == 2);
}

TEST_CASE("flats: distance thinning keeps stones and shells over the same patch of sloping sand") {
    useAssets();
    const auto bytes = assets::readBytes("sites/flats.plants");
    REQUIRE(bytes.has_value());
    std::vector<FlatsGrowth::Kind> kinds;
    std::vector<FlatsGrowth::Plant> plants;
    REQUIRE(FlatsGrowth::read(*bytes, kinds, plants));
    int checked = 0;
    for (const auto& k : kinds) {
        if (k.name != "cobbles" && k.name != "shells" && k.name != "mussels") continue;
        ++checked;
        const sd::Transform base{vec3(-188.0f, -7.0f, 380.0f), glm::angleAxis(0.3f, vec3(1, 0, 0))};
        const vec4 rim(0.8f, 0.08f, 0.5f, 1.0f);
        const vec4 nearPoint = base.matrix() * rim;
        for (float remaining : {1.0f, 0.5f, 0.0f}) {
            auto at = base;
            k.fade(at, 1.0f, remaining, 0.5f, rim.y);
            const vec4 p = at.matrix() * rim;
            CHECK(p.x == nearPoint.x);
            CHECK(p.z == nearPoint.z);
            CHECK(glm::dot(vec3(p) - base.position, base.up()) == doctest::Approx(rim.y * remaining).epsilon(0.00002));
        }
    }
    CHECK(checked == 3);
}

TEST_CASE("site file: places become the world's and degrees radians") {
    const SiteFile s = small();
    const vec3 o = mapPoint(280, 520, -4);
    CHECK(s.name == "Small site");
    CHECK(s.at == o);
    CHECK(s.bounds.min == vec2(o.x - 20.0f, o.z - 20.0f));
    REQUIRE(s.solids.size() == 5);
    CHECK(s.solids[3].lo == o + vec3(5, 0, -10));
    CHECK(s.solids[4].kind == SiteFile::Solid::Thin);
    REQUIRE(s.ramps.size() == 1);
    CHECK_FALSE(s.ramps[0].alongX);
    CHECK(s.ramps[0].to == doctest::Approx(-5.5f));
    CHECK(s.turned.at(0).yaw == doctest::Approx(0.5f * math::kPi));
    REQUIRE(s.machines.size() == 2);
    CHECK(s.machines[0].route.at(1) == o + vec3(-10, 0, 0));
    CHECK(s.machines[1].route.empty());
    CHECK(s.exits.at(0).board == s.exits[0].at);
    CHECK(s.shots.at(0).fov == 60.0f);
    CHECK_FALSE(s.start);
    // The highest ground that it brings; the trench is one.
    CHECK(*s.ground(o.x, o.z) == doctest::Approx(-4.0f));
    CHECK(*s.ground(o.x, o.z + 6.0f) == doctest::Approx(-5.5f));
    CHECK_FALSE(s.ground(o.x + 21.0f, o.z));
}

TEST_CASE("site file: a bad entry costs only itself, a bad file is refused with a reason") {
    std::string error;
    std::vector<std::string> wrong;
    const auto s = readSite(plan("ponds"), R"({"name": "Ponds", "ground": -2, "bounds": [-70, 70, -50, 50],
        "solids": [{"kind": "cheese", "lo": [0, 0, 0], "hi": [1, 1, 1]}, {"kind": "hull", "lo": [0, 0, 0], "hi": [1, 1, 1]}, {"kind": "hull", "lo": [2, 0, 0], "hi": [1, 1, 1]}],
        "posts": [{"id": "a", "kind": "Drover", "at": [0, 0, 0]}, {"id": "a", "kind": "Picker", "at": [1, 0, 0]}, {"kind": "Picker"}],
        "lamps": [{"at": [0, 4]}], "start": {"at": [1, 0, 2], "yaw": 180}, "loot": [{"piece": "loot_case", "at": [0, 0, 0]}, {"piece": "safe", "at": [3, 0, 0]}]})", kinds(), &error, &wrong);
    REQUIRE_MESSAGE(s, error);
    CHECK(s->solids.size() == 1);
    REQUIRE(s->machines.size() == 1);
    CHECK(s->machines[0].route.size() == 1); // it stands
    CHECK(s->lamps.empty());
    REQUIRE(s->start);
    CHECK(s->start->yaw == doctest::Approx(math::kPi));
    REQUIRE(wrong.size() == 6);
    CHECK(s->loot.size() == 1);
    CHECK(wrong[5].find("there is no \"loot_case\" in containers.json") != std::string::npos);
    CHECK(wrong[0].starts_with("solids[0]"));
    CHECK(wrong[0].find("cheese") != std::string::npos);

    for (const char* text : {"", "[]", "{", R"({"name": "x", "ground": -2, "solids": []})", R"({"name": "x", "ground": -2, "bounds": [5, -5, 0, 1], "solids": []})",
                             R"({"name": "x", "ground": 7, "bounds": [-5, 5, 0, 1], "solids": []})", R"({"name": "x", "ground": -2, "bounds": [-5, 5, 0, 1], "solids": 3})"}) {
        CAPTURE(text);
        error.clear();
        CHECK_FALSE(readSite(plan("ponds"), text, kinds(), &error));
        CHECK_FALSE(error.empty());
    }
}

TEST_CASE("flats: without any file it is still ground, with a way out") {
    const auto land = std::make_shared<FlatsLand>(std::vector<SiteFile>{}, std::vector<u8>{}, std::vector<u8>{});
    for (const vec2 p : {vec2(0, -400), vec2(-120, 30), vec2(210, 140), vec2(-20, 325)}) CHECK(land->height(p.x, p.y) == doctest::Approx(TideGround::height(p.x, p.y, kCreeksToday)).epsilon(0.02));
    const RaidMap m = land->map();
    REQUIRE(m.exits.size() == 1);
    CHECK(m.exits[0].kind == ExitKind::Gate);
    CHECK(land->start().position.z < -400.0f);
    CHECK(land->siteAt({0, 0, 0}).empty());
    const vec3 w = m.wrack({100.0f, -6.0f, 100.0f}, 6.0f);
    CHECK(w.y >= 6.0f);
    CHECK(w.z < 0.0f);
}

TEST_CASE("flats: the ground goes down under a site that brings its own, and every solid stops you") {
    const auto land = std::make_shared<FlatsLand>(std::vector<SiteFile>{small()}, std::vector<u8>{}, std::vector<u8>{});
    const vec3 o = mapPoint(280, 520, -4);
    CHECK(land->siteAt(o) == "Small site");
    CHECK(land->height(o.x, o.z) == doctest::Approx(-4.0f));
    CHECK(land->height(o.x + 10.0f, o.z + 6.0f) == doctest::Approx(-5.5f));
    CHECK(land->ground().height(o.x + 450.0f, o.z + 450.0f) + FlatsLand::kDatum < -7.5f);
    Built b(land);
    CHECK(b.down(o.x, o.z).point.y == doctest::Approx(-4.0f));
    CHECK(b.down(o.x + 10.0f, o.z + 6.0f).point.y == doctest::Approx(-5.5f));
    CHECK(b.down(o.x + 5.5f, o.z - 7.0f).point.y == doctest::Approx(-1.0f));
    CHECK(b.down(o.x - 1.5f, o.z + 6.0f).point.y == doctest::Approx(-4.75f).epsilon(0.01)); // half way down the ramp
    CHECK(b.down(o.x + 12.0f, o.z + 13.5f).point.y == doctest::Approx(-2.8f)); // turned by 90 degrees: along z
    CHECK(b.down(o.x + 13.5f, o.z + 12.0f).point.y == doctest::Approx(-4.0f));
    CHECK(std::abs(b.down(o.x + 40.0f, o.z).point.y - land->height(o.x + 40.0f, o.z)) < 0.05f);
    // Only the rack lets the Locker's rail through.
    size_t thin = 0;
    for ([[maybe_unused]] const auto e : b.world.view<ThinCover>()) ++thin;
    CHECK(thin == 1);
    CHECK(b.world.has<ThinCover>(b.down(o.x - 5.5f, o.z - 7.0f).entity));
    // The machine keeps to its round; the key for the hatch lies where the other things do.
    REQUIRE(b.field.posts.size() == 2);
    CHECK(b.field.posts[0].home.max.x < o.x + 10.0f);
    const auto things = land->things();
    CHECK(std::count_if(things.begin(), things.end(), [](const RaidThing& t) { return t.item == kHatchKey; }) == 1);
}

TEST_CASE("flats: the shipped files are sound") {
    useAssets();
    size_t there = 0;
    std::map<std::string, int> ids;
    for (const SitePlan& p : sitePlans()) {
        const auto text = assets::readText("sites/" + std::string(p.key) + ".json");
        if (!text) continue;
        ++there;
        CAPTURE(std::string(p.key));
        std::string error;
        std::vector<std::string> wrong;
        const auto s = readSite(p, *text, kinds(), &error, &wrong);
        REQUIRE_MESSAGE(s, error);
        for (const std::string& w : wrong) CHECK_MESSAGE(false, w);
        for (const SiteFile::Machine& m : s->machines) CHECK_MESSAGE(++ids[m.id] == 1, m.id);
        const LootData data = shippedLoot();
        for (const SiteFile::Thing& t : s->things) CHECK_MESSAGE(data.find(t.item), t.item);
        for (const SiteFile::Piece& l : s->loot) {
            size_t at = 0;
            for (std::string left = l.label; !left.empty(); left = at == std::string::npos ? "" : left.substr(at + 2)) {
                at = left.find(", ");
                const std::string word = left.substr(0, at);
                WARN_MESSAGE((word == "any" || data.labels.count(word) == 1), word); // it counts as "any"
            }
        }
    }
    CHECK(there >= 1);
}

TEST_CASE("flats: trench aprons support feet outside the named site all the way to the sand") {
    Whole& b = flats();
    const auto apron = [&](const char* key, float x, float edge) {
        const SiteFile* s = b.flats->site(key);
        REQUIRE(s);
        for (float d : {0.2f, 0.8f, 1.5f}) {
            const vec3 p = s->at + vec3(x, 0.0f, edge + (edge < 0.0f ? -d : d));
            CAPTURE(key);
            CAPTURE(p.x);
            CAPTURE(p.z);
            CHECK_FALSE(s->bounds.contains(p));
            CHECK(b.flats->height(p.x, p.z) == doctest::Approx(p.y));
            const RayHit hit = b.physics.raycast(Ray{p + vec3(0, .3f, 0), {0, -1, 0}}, .6f, kLayerWorld);
            REQUIRE(hit);
            CHECK(std::abs(hit.point.y - p.y) < .02f);
        }
        CHECK_FALSE(s->ground(s->at.x + x, s->at.z + edge + (edge < 0.0f ? -2.0f : 2.0f)));
        CHECK_FALSE(s->ground(s->at.x + x + 8.0f, s->at.z + edge + (edge < 0.0f ? -0.5f : 0.5f)));
    };
    apron("pumphouse", 6.5f, 40);
    apron("ponds", -3.3f, -50);
    apron("ponds", -3.3f, 50);
    apron("cable-halls", -10, 48);
    apron("cable-halls", 21, 48);
    apron("keelyard", -25.5f, -50);
}

TEST_CASE("flats: ground follows trench ramps in both directions and leaves raised structures out") {
    const auto floor = [&](const char* key, float x, float z, float height) {
        const SiteFile* s = flats().flats->site(key);
        REQUIRE(s);
        const auto y = s->ground(x + s->at.x, z + s->at.z);
        REQUIRE(y);
        CHECK(*y == doctest::Approx(s->at.y + height).epsilon(.0001));
    };
    floor("pumphouse", 6.5f, 36, -.9f);
    floor("ponds", -3.3f, -48.15f, -.4f);
    floor("causeway", -54.75f, -8.5f, -1.2f);
    floor("causeway", 54.75f, -8.5f, -1.2f);
    floor("cable-halls", 23, 15, 0); // the leaning slab above the hall floor
}

TEST_CASE("flats: heights as asked for are heights as built, away from what stands there") {
    Whole& b = flats();
    int asked = 0, off = 0;
    for (float x = -440.0f; x < 441.0f; x += 7.3f)
        for (float z = -440.0f; z < 441.0f; z += 7.3f) {
            const RayHit hit = b.down(x, z);
            const float h = b.land->height(x, z);
            if (!hit || hit.point.y < h - 0.1f) FAIL_CHECK("a hole at ", x, " ", z, ": ", hit ? hit.point.y : -99.0f, " instead of ", h);
            ++asked;
            off += hit.point.y > h + 0.1f;
        }
    CHECK(off < asked / 5); // roofs, walls and wrecks
}

TEST_CASE("flats: machines stand on their ways, and you can walk to every site, exit and thing") {
    Whole& b = flats();
    // As narrow as a Picker is close to as narrow as you are.
    const auto start = b.on(b.small, b.field.start.position, 2.0f);
    REQUIRE(start);
    for (const Post& p : b.field.posts) {
        CAPTURE(p.id);
        for (const vec3& r : p.route) {
            CAPTURE(r.x - p.home.centre().x);
            const auto at = b.on(b.meshFor(p.kind), r, 0.8f);
            CHECK(at);
            const auto first = b.on(b.meshFor(p.kind), p.route[0], 0.8f);
            if (at && first) CHECK(b.meshFor(p.kind).isReachable(*first, *at));
        }
    }
    for (const ExitPlace& e : b.map.exits) {
        CAPTURE(e.name);
        for (const vec3& p : {e.at, e.board}) {
            if (&p == &e.at && e.kind != ExitKind::Gate) continue; // the post and the buoy are in the way of themselves
            const auto at = b.on(b.small, p, 1.5f);
            CHECK(at);
            if (at) CHECK(b.small.isReachable(*start, *at));
        }
    }
}

TEST_CASE("flats: on foot from the start to the nearest site") {
    Whole& b = flats();
    // The nearest one that is not where you start, to the round of one of its machines.
    const SiteFile* to = nullptr;
    for (const SiteFile& s : b.flats->files())
        if (!s.land() && !s.bounds.contains(b.field.start.position) && !s.machines.empty() && (!to || flat(s.at, b.field.start.position) < flat(to->at, b.field.start.position))) to = &s;
    REQUIRE(to);
    CAPTURE(to->name);
    const auto post = std::find_if(to->machines.begin(), to->machines.end(), [](const SiteFile::Machine& m) { return !m.route.empty(); });
    REQUIRE(post != to->machines.end());
    const std::vector<vec3> path = b.nav.findPath(b.field.start.position, post->route[0]);
    REQUIRE(path.size() > 2);
    const Entity body = b.world.create("Walker");
    PlayerMotor motor(b.physics, b.field.start.position, body, b.tuning.move);
    PlayerInput in;
    in.move = {0, 1};
    float seconds = 0.0f;
    for (const vec3& p : path) {
        const float limit = seconds + flat(motor.feet(), p) / 2.0f + 5.0f;
        while (flat(motor.feet(), p) > 0.5f && seconds < limit) {
            const vec3 off = p - motor.feet();
            in.yaw = std::atan2(-off.x, -off.z);
            motor.step(in, Footing{}, 0.0f, false, kDt);
            seconds += kDt;
        }
        if (seconds >= limit) {
            FAIL_CHECK("stuck at ", motor.feet().x, " ", motor.feet().y, " ", motor.feet().z, " on the way to ", p.x, " ", p.z);
            break;
        }
    }
    CHECK(b.land->siteAt(motor.feet()) == to->name);
    std::printf("flats: from the start to %s in %.0f s at a run\n", to->name.c_str(), static_cast<double>(seconds));
    b.world.destroyImmediate(body);
}

TEST_CASE("flats: concrete, steel and roads are hard, silt and sand are not") {
    useAssets();
    const auto land = FlatsLand::load();
    const SiteFile &gate = *land->site("causeway"), &halls = *land->site("cable-halls"), &wreck = *land->site("marigold");
    CHECK(land->hard(land->start().position.x, land->start().position.z)); // the road through the gate
    CHECK(land->hard(gate.at.x, gate.at.z - 14.0f));
    CHECK_FALSE(land->hard(gate.at.x - 40.0f, gate.at.z + 15.0f)); // beside it
    int floor = 0, silt = 0;
    for (float x = -30.0f; x < 30.0f; x += 1.0f) {
        floor += land->hard(halls.at.x + x, halls.at.z) ? 1 : 0;
        silt += land->hard(wreck.at.x + x, wreck.at.z + 25.0f) ? 0 : 1;
    }
    CHECK(floor > 45); // but for what has drifted in
    CHECK(silt > 50);
    CHECK_FALSE(land->hard(300.0f, 0.0f)); // open flats
    CHECK_FALSE(land->hard(1.0e4f, -1.0e4f)); // nothing there
}

TEST_CASE("flats: on foot from site to site and to every way out, along the ways") {
    Whole& b = flats();
    std::vector<std::pair<std::string, vec3>> stops;
    for (const SiteFile& s : b.flats->files())
        for (const SiteFile::Machine& m : s.machines)
            if (!s.land() && !m.route.empty() && m.kind != RobotKind::Lark) {
                stops.push_back({s.name, m.route[0]});
                break;
            }
    for (const ExitPlace& e : b.map.exits) stops.push_back({e.name, e.board}), stops.push_back({"the causeway", b.field.start.position});
    const Entity body = b.world.create("Walker");
    PlayerMotor motor(b.physics, b.field.start.position, body, b.tuning.move);
    float seconds = 0.0f, far = 0.0f;
    // Along one way; false where it goes no further.
    const auto follow = [&](const std::vector<vec3>& path, bool low) {
        for (const vec3& p : path) {
            const float near = &p == &path.back() ? 3.6f : 0.5f; // a machine stands at the end of some
            const float limit = seconds + flat(motor.feet(), p) / (low ? 1.0f : 2.0f) + 5.0f;
            far += flat(motor.feet(), p);
            while (flat(motor.feet(), p) > near && seconds < limit) {
                PlayerInput in;
                in.move = {0, 1};
                in.holdToCrouch = true, in.crouchHeld = low;
                in.yaw = std::atan2(motor.feet().x - p.x, motor.feet().z - p.z);
                motor.step(in, Footing{}, 0.0f, false, kDt);
                seconds += kDt;
            }
            if (seconds >= limit) return false;
        }
        return true;
    };
    for (const auto& [name, to] : stops) {
        CAPTURE(name);
        bool there = false, any = false;
        // A machine may stand in the way: then a few steps aside, as anybody would, and on from there.
        for (int turn = 0; turn < 5 && !there; ++turn) {
            for (int i = 0; turn > 0 && i < 40 * turn; ++i) {
                PlayerInput in;
                in.move = {turn % 2 ? 1.0f : -1.0f, 0.0f};
                in.yaw = std::atan2(motor.feet().x - to.x, motor.feet().z - to.z);
                motor.step(in, Footing{}, 0.0f, false, kDt);
            }
            // Where no machine but the Picker fits through, you may have to crouch.
            bool low = false;
            std::vector<vec3> path;
            for (const Navigation* n : std::initializer_list<const Navigation*>{&b.nav, &b.small}) {
                const auto from = b.on(*n, motor.feet(), 2.0f), end = b.on(*n, to, 2.0f);
                if (path.empty() && from && end) path = n->findPath(*from, *end), low = n == &b.small;
            }
            any |= !path.empty();
            if (low && !path.empty() && turn == 0) std::printf("flats: to %s only by a narrow way\n", name.c_str());
            there = !path.empty() && follow(path, low);
        }
        CHECK_MESSAGE(any, "no way from ", motor.feet().x, " ", motor.feet().y, " ", motor.feet().z);
        if (any && !there) FAIL_CHECK("stuck at ", motor.feet().x, " ", motor.feet().y, " ", motor.feet().z, " (", b.land->siteAt(motor.feet()), ")");
        if (!there) motor.teleport(to + vec3(3.0f, 0.1f, 0.0f));
    }
    std::printf("flats: %.0f m on foot past every site and way out in %.0f s\n", static_cast<double>(far), static_cast<double>(seconds));
    b.world.destroyImmediate(body);
}

// Somebody is put down on every floor there is at the corners of a grid, tries to leave in eight directions with a
// jump, and goes on for a while: nobody is held, and nobody falls through.
TEST_CASE("flats: put down anywhere, you get away and stay above the ground") {
    Whole& b = flats();
    constexpr float kGrid = 2.5f, kLand = 9.0f; // m: in the sites, and between them
    const Entity body = b.world.create("Walker");
    PlayerMotor motor(b.physics, b.field.start.position, body, b.tuning.move);
    std::map<std::string, std::vector<vec3>> held, fallen;
    int put = 0;
    const auto leave = [&](const vec3& from, const std::string& where) {
        ++put;
        float best = 0.0f;
        for (int k = 0; k < 8 && best < 1.2f; ++k) {
            motor.teleport(from + vec3(0.0f, 0.05f, 0.0f));
            PlayerInput in;
            in.move = {0, 1};
            in.yaw = static_cast<float>(k) * math::kTau / 8.0f;
            for (int i = 0; i < 90; ++i) {
                in.jumpPressed = i == 20 || i == 60;
                in.jumpHeld = i >= 20;
                motor.step(in, Footing{}, 0.0f, false, kDt);
                best = std::max(best, flat(motor.feet(), from));
                if (k == 0 && i > 60 && best < 0.3f) break;
            }
            if (!b.physics.raycast(Ray{motor.feet() + vec3(0.0f, 0.3f, 0.0f), {0.0f, -1.0f, 0.0f}}, 60.0f, kLayerWorld)) { // no floor left under you
                fallen[where].push_back(from);
                break;
            }
        }
        if (best < 1.2f) held[where].push_back(from);
    };
    const auto drop = [&](float x, float z, const std::string& where) {
        float from = 40.0f;
        for (int level = 0; level < 6; ++level) {
            const RayHit hit = b.physics.raycast(Ray{{x, from, z}, {0, -1, 0}}, from + 16.0f, kLayerWorld);
            if (!hit) break;
            from = hit.point.y - 0.3f; // out of the bottom of what is thinner; the inside of the rest is no room
            const RayHit over = b.physics.raycast(Ray{hit.point + vec3(0, 0.1f, 0), {0, 1, 0}}, 2.0f, kLayerWorld);
            bool room = hit.normal.y > 0.7f && !over && hit.point.y < 14.0f;
            for (int k = 0; k < 4 && room; ++k) { // as wide as you are
                const float a = static_cast<float>(k) * 0.25f * math::kTau;
                for (const float up : {0.4f, 1.0f, 1.7f}) room &= !b.physics.raycast(Ray{hit.point + vec3(0, up, 0), {std::sin(a), 0, std::cos(a)}}, 0.45f, kLayerWorld);
            }
            if (room) leave(hit.point, where);
        }
    };
    for (const SiteFile& s : b.flats->files())
        if (!s.land())
            for (float x = s.bounds.min.x + 0.7f; x < s.bounds.max.x; x += kGrid)
                for (float z = s.bounds.min.y + 0.7f; z < s.bounds.max.y; z += kGrid) drop(x, z, s.name);
    for (float x = -440.0f; x < 440.0f; x += kLand)
        for (float z = -440.0f; z < 440.0f; z += kLand)
            if (const std::string at = b.land->siteAt({x, 0.0f, z}); at.empty()) drop(x, z, "between the sites");
    const auto say = [](const char* what, const auto& all) {
        for (const auto& [where, list] : all) {
            std::printf("flats: %s in %zu places, %s:", what, list.size(), where.c_str());
            for (size_t i = 0; i < std::min<size_t>(list.size(), 12); ++i) std::printf(" (%.1f %.1f %.1f)", static_cast<double>(list[i].x), static_cast<double>(list[i].y), static_cast<double>(list[i].z));
            std::printf("\n");
        }
    };
    std::printf("flats: put down in %d places\n", put);
    say("you fall through", fallen);
    say("you are held", held);
    CHECK(put > 5000);
    CHECK(fallen.empty());
    size_t stuck = 0;
    for (const auto& [where, list] : held) stuck += list.size();
    CHECK(stuck <= 5); // right next to a machine or a case, which are in the way here too
    b.world.destroyImmediate(body);
}

TEST_CASE("flats: a line holds where the dot says so, and takes you along it") {
    Whole& b = flats();
    LineGun gun(b.world, b.physics, b.tuning.lineGun);
    constexpr float kGrid = 9.0f;
    int stood = 0, able = 0, looks = 0, walls = 0, rides = 0, slides = 0, ledges = 0, lost = 0, unreached = 0, inside = 0, stuck = 0, nowhere = 0;
    std::map<std::string, std::pair<int, int>> bySite;
    float best = 0.0f;
    std::string shown;
    const auto ride = [&](const LineHands& from, const LineAim& aim, const std::string& where) {
        gun.reset();
        LineHands hands = from;
        gun.step({.held = true}, hands, nullptr, kDt);
        gun.step({}, hands, nullptr, kDt);
        for (int i = 0; i < 120 && gun.lines().empty(); ++i) gun.step({}, hands, nullptr, kDt);
        if (gun.lines().empty()) return void(++lost);
        if (!gun.take(hands)) return void(++unreached);
        ++rides;
        const FixedLine line = gun.lines().front();
        ledges += line.ledge ? 1 : 0;
        bool slid = false;
        for (float t = 0.0f; t < 40.0f; t += kDt) {
            const LineGun::Hanging h = gun.stepRide(kDt);
            slid |= gun.riding()->slides;
            const vec3 middle = h.feet + vec3(0.0f, 0.5f, 0.0f);
            if (t > 0.4f && !h.arrived && !b.physics.overlapBox(middle, {0.15f, 0.3f, 0.15f}, quat(1, 0, 0, 0), kLayerWorld, false).empty()) {
                if (inside++ < 8) std::printf("flats: a line goes through something at (%.1f %.1f %.1f), %s\n", static_cast<double>(middle.x), static_cast<double>(middle.y), static_cast<double>(middle.z), where.c_str());
                break;
            }
            if (h.arrived) {
                const vec3 off = h.climbs ? h.to : h.feet;
                if (!b.physics.raycast(Ray{off + vec3(0.0f, 0.5f, 0.0f), -math::kUp}, 4.0f, kLayerWorld)) ++nowhere;
                break;
            }
            if (gun.riding()->waits) break; // you let go there
            if (t > 39.9f) ++stuck;
        }
        slides += slid ? 1 : 0;
        if (slid && line.ledge && line.length() > best && hands.feet.y > 4.0f) {
            best = line.length();
            char text[160];
            std::snprintf(text, sizeof(text), "from (%.2f %.2f %.2f) to (%.2f %.2f %.2f), %s", static_cast<double>(hands.feet.x), static_cast<double>(hands.feet.y), static_cast<double>(hands.feet.z), static_cast<double>(aim.at.x), static_cast<double>(aim.at.y), static_cast<double>(aim.at.z), where.c_str());
            shown = text;
        }
    };
    const auto look = [&](const vec3& feet, const std::string& where) {
        ++stood;
        auto& [here, some] = bySite[where];
        ++here;
        bool any = false;
        for (int k = 0; k < 12; ++k)
            for (const float pitch : {-0.25f, -0.05f, 0.12f, 0.30f, 0.50f}) {
                const float yaw = static_cast<float>(k) * math::kTau / 12.0f;
                LineHands h;
                h.free = h.stands = true;
                h.feet = feet;
                h.forward = vec3(-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
                h.eye = feet + vec3(0.0f, 1.6f, 0.0f);
                h.chest = feet + vec3(0.0f, 1.3f, 0.0f);
                h.grip = h.chest + h.forward * 0.4f;
                ++looks;
                const LineAim a = gun.aim(h, nullptr);
                if (a.on != LineOn::Wall) continue;
                any = true;
                if (++walls % 7 == 0) ride(h, a, where);
            }
        able += any ? 1 : 0, some += any ? 1 : 0;
    };
    for (const SiteFile& s : b.flats->files()) {
        if (s.land()) continue;
        for (float x = s.bounds.min.x + 1.3f; x < s.bounds.max.x; x += kGrid)
            for (float z = s.bounds.min.y + 1.3f; z < s.bounds.max.y; z += kGrid) {
                float from = 40.0f;
                for (int level = 0; level < 4; ++level) {
                    const RayHit hit = b.physics.raycast(Ray{{x, from, z}, {0, -1, 0}}, from + 16.0f, kLayerWorld);
                    if (!hit) break;
                    from = hit.point.y - 0.3f;
                    if (hit.normal.y > 0.7f && hit.point.y < 14.0f && b.physics.overlapBox(hit.point + vec3(0.0f, 1.0f, 0.0f), {0.35f, 0.85f, 0.35f}, quat(1, 0, 0, 0), kLayerWorld, false).empty()) look(hit.point, s.name);
                }
            }
    }
    std::printf("flats: %d places, %d of them with a way along a line; %d of %d looks a line; %d rides, %d of them slides, %d up onto something; %d lost, %d out of reach, %d through something, %d stuck, %d to nowhere\n", stood, able, walls, looks, rides, slides, ledges, lost, unreached, inside, stuck, nowhere);
    for (const auto& [where, n] : bySite) std::printf("flats: %s: a line from %d of %d places\n", where.c_str(), n.second, n.first);
    std::printf("flats: the longest slide to a ledge, %.1f m: %s\n", static_cast<double>(best), shown.c_str());
    CHECK(rides > 200);
    CHECK(able > stood / 4);
    CHECK(lost == 0); // what the dot says is what happens
    CHECK(unreached == 0);
    CHECK(inside == 0);
    CHECK(stuck == 0);
    CHECK(nowhere == 0);
}

TEST_CASE("flats: loot of a real site: some at the supply places, all of the rest, and the same after a save") {
    const LootData data = shippedLoot();
    World world;
    PhysicsWorld physics{world};
    Art art;
    Loot loot(world, physics, art, data);
    Loot::Site site{"cable_halls", vec3(0.0f), {}};
    for (int i = 0; i < 9; ++i) site.places.push_back({{{3.0f * static_cast<float>(i), 0.0f, 0.0f}, 0.0f}, i % 2 ? "sealed_case" : "wood_crate", "optics", 1 + i % 3, true});
    site.places.push_back({{{0, 0, 9}, 0.0f}, "crew_locker", "copper, tools", 1});
    site.places.push_back({{{6, 0, 9}, 0.0f}, "cargo_box", "power cells", 3});
    site.places.push_back({{{9, 0, 9}, 0.0f}, "sealed_case", "something new", 1});
    std::map<int, int> tiers;
    for (u64 seed = 1; seed <= 200; ++seed) {
        loot.start(seed, {site});
        int sealed = 0;
        for (const Loot::Case& c : loot.cases()) {
            const bool supplies = c.supply; // whatever it looks like
            sealed += supplies;
            CHECK(c.sealed);
            CHECK(std::any_of(c.holds.slots.begin(), c.holds.slots.end(), [](const Stack& s) { return !s.empty(); }));
            if (supplies) ++tiers[1 + static_cast<int>(std::lround(c.spot.position.x / 3.0f)) % 3];
        }
        CHECK(sealed >= data.rules.casesMin);
        CHECK(sealed <= data.rules.casesMax);
        CHECK(static_cast<int>(loot.cases().size()) == sealed + 3);
    }
    CHECK(tiers[3] > tiers[1]); // the good ones more often
    const Json saved = loot.save();
    Loot again(world, physics, art, data);
    std::string error;
    REQUIRE_MESSAGE(again.load(saved, &error), error);
    CHECK(again.save() == saved);
    const auto cabinet = std::find_if(again.cases().begin(), again.cases().end(), [](const Loot::Case& c) { return c.piece == "crew_locker"; });
    REQUIRE(cabinet != again.cases().end());
    CHECK(cabinet->name == "Crew locker");
    CHECK_FALSE(cabinet->supply);
}

TEST_CASE("flats: a save knows its ground, and one from before there was another is on the grey one") {
    RaidProfile p;
    CHECK_FALSE(p.toJson().contains("ground")); // an older game can still read it
    RaidProfile q;
    q.ground = "?";
    REQUIRE(RaidProfile::fromJson(p.toJson(), q));
    CHECK(q.ground == kGreyLand);
    p.ground = kFlatsLand;
    REQUIRE(RaidProfile::fromJson(p.toJson(), q));
    CHECK(q.ground == kFlatsLand);
    Json odd = p.toJson();
    odd["ground"] = 3;
    CHECK_FALSE(RaidProfile::fromJson(odd, q));
}

TEST_CASE("flats: a raid begins, is saved, goes on, and does not go on elsewhere") {
    const auto land = std::make_shared<FlatsLand>(std::vector<SiteFile>{small()}, std::vector<u8>{}, std::vector<u8>{});
    RaidProfile p;
    p.home = RaidGame::firstHome(shippedLoot());
    p.pack = LostPack{{3.0f, 5.0f, -9.0f}, Json::array(), 0}; // lost on the grey ground
    Play a(land);
    CHECK(a.game.sim().robots().size() == 2);
    a.game.begin(p, RaidGame::Kit::Free, 7);
    CHECK(p.ground == kFlatsLand);
    REQUIRE(a.game.raid()->lostPack());
    CHECK(a.game.raid()->lostPack()->at.z < -350.0f); // and brought to the shore of this one
    a.run(2.0f);
    CHECK(a.game.running());
    p.raid = a.game.checkpoint();
    Play b(land);
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(p, &error), error);
    CHECK(b.game.checkpoint() == p.raid);

    Play grey(greyLand());
    CHECK_FALSE(grey.game.resume(p, &error));
    CHECK(error.find("other ground") != std::string::npos);
}

TEST_CASE("flats: the grey ground is what it was") {
    const LandRef grey = greyLand();
    const RaidGround g;
    CHECK(std::string(grey->key()) == "grey");
    CHECK(grey->start().position == g.start().position);
    CHECK(grey->map().exits.size() == g.map().exits.size());
    CHECK(grey->field().posts.size() == g.field().posts.size());
    CHECK_FALSE(grey->field().navigate);
    CHECK(grey->sea().size == vec2(2.0f * RaidGround::kHalfWidth, RaidGround::kShore - RaidGround::kBarrage));
    CHECK_FALSE(grey->ownObstacles());
    for (float z = -400.0f; z < 20.0f; z += 13.0f) {
        CHECK(grey->height(11.0f, z) == RaidGround::height(11.0f, z));
        CHECK(grey->siteAt({0.0f, 0.0f, z}) == RaidGround::siteAt(z));
    }
}

TEST_CASE("flats: a raid on the whole map, and what a step of it costs") {
    Whole& b = flats();
    RaidProfile p;
    b.game.begin(p, RaidGame::Kit::Free, 3);
    const auto ms = [&](float seconds) {
        const auto from = std::chrono::steady_clock::now();
        b.run(seconds);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / (seconds * 60.0);
    };
    const double calm = ms(5.0f);
    b.run(85.0f); // nobody shoots at someone who has not left the gate yet
    CHECK(b.game.sim().health() == 100.0f);
    size_t alive = 0;
    for (const auto& r : b.game.sim().robots()) alive += !r->dead();
    std::printf("flats: %zu cases and pieces, %.2f ms a step with %zu machines\n", b.game.loot().cases().size(), calm, alive);
    CHECK(b.game.running());
    CHECK(alive == b.field.posts.size());
    // Low water, the flood, and nobody has fallen off the world.
    b.game.skipAhead(480.0f);
    b.run(1.0f);
    for (const auto& r : b.game.sim().robots()) {
        const vec3 at = r->position();
        CHECK_MESSAGE(at.y > b.land->height(at.x, at.z) - 3.0f, b.land->siteAt(at));
    }
    const Json saved = b.game.checkpoint();
    p.raid = saved;
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(p, &error), error);
    CHECK(b.game.checkpoint() == saved);
}

TEST_CASE("flats: the second set of machines goes its rounds out there, and comes for you") {
    for (const char* names : {"skua,rookery,lurcher,mantlet", "heron,gannet,urchin,bailiff", "conger"}) {
        const std::vector<RobotKind> guests = guestsIn(names);
        Play b(withGuests(flats().flats, guests));
        RaidProfile p;
        b.game.begin(p, RaidGame::Kit::Free, 3);
        Sim& sim = b.game.sim();
        b.game.skipAhead(150.0f); // while the water is up, what drives waits for the ebb
        const auto guest = [&](const Robot& r) { return std::ranges::count(guests, r.kind()) > 0; };
        const auto sound = [&](const std::string& when) {
            for (const auto& r : sim.robots()) {
                if (!guest(*r)) continue;
                const vec3 at = r->position();
                INFO(when, ": ", std::string(robotName(r->kind())), " at ", b.land->siteAt(at), " ", at.x, " ", at.y, " ", at.z);
                CHECK((std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z)));
                CHECK(at.y > b.land->height(at.x, at.z) - 1.5f);
            }
        };
        std::map<int, float> went;
        std::map<int, vec3> was;
        for (const auto& r : sim.robots()) was[r->id()] = r->position();
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < 60; ++i) {
            b.run(1.0f);
            for (const auto& r : sim.robots()) went[r->id()] += glm::length(r->position() - was[r->id()]), was[r->id()] = r->position();
        }
        std::printf("flats: %s: %.2f ms a step\n", names, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 3600.0);
        sound("at work");
        CHECK(sim.health() == 100.0f);
        for (const auto& r : sim.robots())
            if (guest(*r)) {
                INFO(std::string(robotName(r->kind())), " ", r->id(), " at ", b.land->siteAt(r->position()));
                CHECK(r->mood() == Mood::Working);
                CHECK(went[r->id()] > 8.0f);
            }
        // You stand before one of each, where it can see you.
        for (const RobotKind k : guests) {
            const std::string name = robotName(k);
            CAPTURE(name);
            const Robot* one = nullptr;
            std::optional<vec3> place;
            for (const auto& r : sim.robots())
                for (int i = 0; i < 8 && !place; ++i) {
                    if (r->kind() != k || r->dead()) break;
                    const vec3 off = r->position() - vec3(std::sin(r->yaw() + 0.7f * static_cast<float>(i)), 0, std::cos(r->yaw() + 0.7f * static_cast<float>(i))) * 12.0f;
                    const std::optional<vec3> at = b.nav.nearestPoint({off.x, b.land->height(off.x, off.z), off.z}, vec3(4.0f, 6.0f, 4.0f));
                    if (!at) continue;
                    const vec3 eye = *at + vec3(0, 1.3f, 0), to = r->position() + vec3(0, 0.8f, 0) - eye;
                    if (!b.physics.raycast(Ray{eye, glm::normalize(to)}, glm::length(to), kLayerWorld)) place = at, one = r.get();
                }
            REQUIRE(one);
            sim.motor().teleport(*place);
            float hostile = 0.0f;
            for (float t = 0.0f; t < 20.0f; t += kDt) {
                sim.setHealth(100.0f);
                b.step();
                hostile += one->mood() == Mood::Hostile ? kDt : 0.0f;
            }
            CHECK(hostile > 5.0f);
            sound(name);
        }
    }
}

TEST_CASE("flats: the Gantry walks its whole round over the Keelyard, clear of everything") {
    Whole& w = flats();
    RaidProfile p;
    w.game.begin(p, RaidGame::Kit::Free, 3);
    w.game.skipAhead(5.0f * 60.0f);
    const auto& robots = w.game.sim().robots();
    const auto it = std::find_if(robots.begin(), robots.end(), [](const auto& r) { return r->kind() == RobotKind::Gantry; });
    REQUIRE(it != robots.end());
    const Robot& gantry = **it;
    const Gantry& g = *gantry.gantry();
    const auto post = std::find_if(w.field.posts.begin(), w.field.posts.end(), [](const Post& q) { return q.kind == RobotKind::Gantry; });
    REQUIRE(post != w.field.posts.end());
    std::vector<bool> been(post->route.size(), false);
    float worst = 0.0f;
    int bumps = 0;
    vec3 bump(0.0f);
    for (float t = 0.0f; t < 240.0f && std::find(been.begin(), been.end(), false) != been.end(); t += kDt) {
        w.step();
        const vec3 at = gantry.position();
        for (size_t i = 0; i < been.size(); ++i) been[i] = been[i] || glm::length(vec2(at.x - post->route[i].x, at.z - post->route[i].z)) < 0.6f;
        for (int leg = 0; leg < Gantry::kLegs; ++leg) {
            if (!g.stands(leg)) continue;
            const vec3 foot = g.foot(leg);
            if (const RayHit under = w.physics.raycast(Ray{foot + vec3(0, 1.0f, 0), vec3(0, -1, 0)}, 3.0f, kLayerWorld); under && under.distance > 0.01f) worst = std::max(worst, std::abs(under.point.y - foot.y));
            const vec3 hip = foot + vec3(0, 6.0f, 0), way = at + vec3(0, 6.0f, 0) - hip;
            if (w.physics.raycast(Ray{hip, glm::normalize(way)}, 4.0f, kLayerWorld)) ++bumps, bump = hip;
        }
    }
    MESSAGE("feet at most " << worst << " m off the ground");
    for (size_t i = 0; i < been.size(); ++i) CHECK_MESSAGE(been[i], i);
    CHECK(worst < 0.4f);
    CHECK_MESSAGE(bumps == 0, bump.x << ", " << bump.y << ", " << bump.z);
}

TEST_CASE("flats: the machines' ways are kept from one start to the next, as long as nothing has moved") {
    Whole& b = flats();
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics}, wide{world, physics}, small{world, physics};
    // Out of an empty world: so they can only come from the files.
    REQUIRE(b.field.navigate(world, physics, nav, wide, small));
    CHECK(nav.polygonCount() == b.nav.polygonCount());
    CHECK(wide.polygonCount() == b.wide.polygonCount());
    CHECK(small.polygonCount() == b.small.polygonCount());
    CHECK(nav.findPath(b.field.start.position, b.field.posts[0].route[0]).size() == b.nav.findPath(b.field.start.position, b.field.posts[0].route[0]).size());
    std::filesystem::remove_all(kept());
    WARN_MESSAGE(b.flats->waysShipped(), "the ways in assets/sites/ways are of other files: wrackline --bake-ways games/wrackline/assets/sites/ways");
}
