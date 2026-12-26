// A second ground shares the pack, motor and save system with the Flats.
#include "Campaign.h"
#include "FlatsLand.h"
#include "LootFiles.h"
#include "OwnTemp.h"
#include "assets/Assets.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <filesystem>

using namespace wl;

namespace {
void useAssets() { assets::setRoot(std::string(WL_DATA_DIR) + "/../"); }

std::shared_ptr<const FlatsLand> hills() {
    useAssets();
    static const auto land = FlatsLand::load("", true);
    return land;
}

size_t gate(const Raid& raid, const std::string& name) {
    for (size_t i = 0; i < raid.exits(); ++i)
        if (raid.place(i).name == name) return i;
    FAIL("missing gate ", name);
    return 0;
}

// A flood anywhere would shut all three gates. Even a query for its timing is a mistake.
struct NoSea : RaidTide {
    float height(double) const override {
        FAIL_CHECK("a dry raid sampled the tide");
        return 100.0f;
    }
    double reaches(float, double) const override {
        FAIL_CHECK("a dry raid scheduled a flood");
        return 0;
    }
};

struct Run {
    RaidRules rules;
    NoSea sea;
    StandInPack pack;
    RaidMap map = hills()->map();
    Raid raid{rules, Difficulty::Fair, sea, map, pack, 1};
    size_t south = gate(raid, "South Trail"), east = gate(raid, "East Service"), west = gate(raid, "West Service");
    void use(const vec3& terminal) { raid.step({terminal + vec3(0, 0, 1), true, true}, 1); }
};
} // namespace

TEST_CASE("uplands: a dry field with a separate chart, sites, loot and ways") {
    const auto land = hills();
    REQUIRE(std::string(land->key()) == kUplands);
    CHECK(land->chart() == kUplands);
    CHECK_FALSE(land->hazard());
    CHECK(land->field().dry);
    CHECK(land->map().lockdown);
    CHECK(land->waysShipped());
    CHECK(land->siteAt(Raid::archive) == "Field Lab");
    CHECK(land->siteAt(Raid::relay) == "Rolling Mill");
    CHECK(land->height(0, 0) > land->start().position.y);
    for (const auto& plan : sitePlans(true)) {
        CAPTURE(plan.key);
        const auto* site = land->site(plan.key);
        REQUIRE(site);
        REQUIRE_FALSE(site->models.empty());
        for (const auto& model : site->models) CHECK_MESSAGE(std::filesystem::exists(assets::path(model)), model);
        CHECK_FALSE(site->solids.empty());
    }
    CHECK_FALSE(land->lootSites().empty());
    CHECK_FALSE(land->field().posts.empty());
    const auto flats = FlatsLand::load();
    CHECK(flats->chart() == kFlatsLand);
    CHECK(flats->hazard());
    CHECK_FALSE(flats->field().dry);
    CHECK_FALSE(flats->map().lockdown);
    CHECK_FALSE(flats->site("rolling-mill"));
}

TEST_CASE("uplands: a working route to both consoles and every gate on the shipped ground") {
    const auto land = hills();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics);
    Tuning tuning;
    RaidRules rules;
    const auto items = shippedLoot();
    Art art;
    RaidGame game(world, physics, nav, tuning, rules, items, art, land);
    RaidProfile profile;
    game.begin(profile, RaidGame::Kit::Free, 48);
    REQUIRE(profile.ground == kUplands);
    REQUIRE(game.raid()->lockdown());
    const auto walk = [&](const vec3& at) {
        const auto on = nav.nearestPoint(at, vec3(1.4f, 1, 1.4f));
        REQUIRE_MESSAGE(on, at.x, ", ", at.z);
        return *on;
    };
    const auto start = walk(land->start().position);
    const auto lab = walk(Raid::archive + vec3(0, 0, 1.5f));
    const auto mill = walk(Raid::relay + vec3(0, 0, 1.5f));
    CHECK(nav.isReachable(start, lab));
    CHECK(nav.isReachable(start, mill));
    CHECK(nav.isReachable(lab, mill));
    REQUIRE(game.map().exits.size() == 3);
    for (const auto& e : game.map().exits) {
        CAPTURE(e.name);
        CHECK(e.kind == ExitKind::Gate);
        CHECK(nav.isReachable(e.name == "South Trail" ? lab : mill, walk(e.board)));
    }
    const auto use = [&](const vec3& at) {
        game.sim().motor().teleport(at);
        REQUIRE_FALSE(game.prompt().empty());
        game.step({}, {.pressed = true}, 1.0f / 60);
        physics.step(1.0f / 60);
    };
    use(lab);
    REQUIRE(game.raid()->archived());
    profile.raid = game.checkpoint();
    SaveSystem saves((ownTemp() / "uplands-live").string());
    RaidStore store(saves);
    REQUIRE(store.write(profile));
    RaidProfile resumed;
    REQUIRE(store.read(resumed));
    REQUIRE(resumed.ground == kUplands);
    std::string why;
    REQUIRE_MESSAGE(game.resume(resumed, &why), why);
    CHECK(game.raid()->archived());
    CHECK_FALSE(game.raid()->linked());
    CHECK_FALSE(game.sim().context().tide);
    use(mill);
    REQUIRE(game.raid()->linked());
    const auto& west = game.raid()->place(gate(*game.raid(), "West Service"));
    game.sim().motor().teleport(glm::mix(west.at, west.board, .45f));
    game.step({}, {}, 1.0f / 60);
    REQUIRE(game.raid()->ended());
    CHECK(game.raid()->result().how == RaidEnd::Left);
    CHECK(game.raid()->result().exit == west.name);
}

TEST_CASE("uplands: the early trail needs only the archive, service exits also need the relay") {
    Run r;
    auto& raid = r.raid;
    CHECK(raid.untilFlooded(-100) == kNever);
    CHECK(raid.water() < -100);
    raid.step({raid.place(r.south).at}, 1);
    REQUIRE_FALSE(raid.ended());
    raid.step({Raid::archive}, 1);
    raid.step({Raid::archive + vec3(0, 0, 10), true, true}, 1);
    CHECK_FALSE(raid.archived());
    r.use(Raid::archive);
    CHECK_FALSE(raid.terminal(Raid::archive));
    REQUIRE_FALSE(raid.events.empty());
    CHECK(raid.events.back().noise > 0.0f);
    CHECK(raid.open(r.south));
    CHECK_FALSE(raid.open(r.east));
    CHECK_FALSE(raid.open(r.west));
    raid.step({raid.place(r.east).at}, 1);
    REQUIRE_FALSE(raid.ended());
    r.pack.put({"bolts", 2});
    raid.step({raid.place(r.south).at}, 1);
    REQUIRE(raid.ended());
    CHECK(raid.result().how == RaidEnd::Left);
    CHECK(raid.result().exit == "South Trail");
    CHECK_FALSE(raid.result().home.empty());
}

TEST_CASE("uplands: relay first, resume in the mill and leave before the last gate seals") {
    Run first;
    first.use(Raid::relay);
    REQUIRE(first.raid.linked());
    CHECK_FALSE(first.raid.archived());
    CHECK_FALSE(first.raid.open(first.west));
    const auto checkpoint = first.raid.save();
    Run r;
    auto& raid = r.raid;
    REQUIRE(raid.load(checkpoint));
    CHECK(raid.linked());
    CHECK_FALSE(raid.archived());
    r.use(Raid::archive);
    REQUIRE(raid.open(r.south));
    REQUIRE(raid.open(r.east));
    REQUIRE(raid.open(r.west));
    const auto valid = raid.save();
    auto broken = valid;
    broken["security"].erase("archive");
    CHECK_FALSE(raid.load(broken));
    CHECK(raid.save() == valid);
    raid.events.clear();
    const auto until = [&](double time) { raid.step({}, static_cast<float>(time - raid.seconds())); };
    const double south = raid.window(r.south).to, east = raid.window(r.east).to, west = raid.window(r.west).to;
    REQUIRE(south < east);
    REQUIRE(east < west);
    CHECK(west == raid.times().length);
    until(south);
    CHECK_FALSE(raid.open(r.south));
    CHECK(raid.status(r.south) == "Sealed");
    CHECK(raid.open(r.east));
    until(east);
    CHECK_FALSE(raid.open(r.east));
    CHECK(raid.open(r.west));
    REQUIRE(raid.events.size() >= 2);
    for (const auto& event : raid.events) CHECK(event.type == RaidFx::News);
    SUBCASE("leave") {
        raid.step({raid.place(r.west).at}, 1);
        REQUIRE(raid.ended());
        CHECK(raid.result().how == RaidEnd::Left);
    }
    SUBCASE("miss the deadline") {
        r.pack.put({"bolts", 2});
        raid.step({Raid::relay}, static_cast<float>(raid.left()));
        REQUIRE(raid.ended());
        CHECK(raid.result().how == RaidEnd::Locked);
        REQUIRE(raid.result().pack);
        CHECK(raid.result().pack->at == Raid::relay);
        for (const auto& event : raid.events) CHECK(event.type != RaidFx::SeaTook);
    }
}

TEST_CASE("uplands: standalone version 2 still resumes a Flats checkpoint without security fields") {
    useAssets();
    SaveSystem saves((ownTemp() / "uplands-raid").string());
    RaidRules rules;
    StandInTide tide(rules.times, rules.tide);
    StandInPack pack;
    const auto map = FlatsLand::load()->map();
    Raid old(rules, Difficulty::Fair, tide, map, pack, 4);
    old.step({}, 77);
    RaidProfile profile;
    profile.ground = kFlatsLand;
    profile.raids = 4;
    profile.raid = saveCheckpoint(old, pack, {});
    REQUIRE_FALSE(profile.raid["raid"].contains("security"));
    SaveData file;
    file.meta.gameVersion = 2;
    file.meta.dataOnly = true;
    file.game = profile.toJson();
    REQUIRE(saves.write(RaidStore::kSlot, file).ok());
    RaidProfile read;
    REQUIRE(RaidStore(saves).read(read));
    CHECK(read.ground == kFlatsLand);
    Raid resumed(rules, Difficulty::Fair, tide, map, pack, 4);
    REQUIRE(loadCheckpoint(read.raid, resumed, pack, {}));
    CHECK(resumed.seconds() == 77);
    CHECK(resumed.water() == tide.height(77));
    CHECK_FALSE(resumed.terminal(Raid::archive));
}

TEST_CASE("uplands: a version 1 campaign still opens with its storage and Flats history") {
    useAssets();
    SaveSystem saves((ownTemp() / "uplands-campaign").string());
    Campaign::Data data;
    std::string why;
    REQUIRE_MESSAGE(data.load(&why), why);
    Home home(data.items);
    home.add("bolts", 9);
    SaveData file;
    file.meta.gameVersion = 1;
    file.meta.dataOnly = true;
    RaidProfile profile;
    profile.ground = kFlatsLand;
    profile.raids = 5;
    auto raid = profile.toJson();
    raid["boat"] = "";
    file.game["sections"] = {{"home", home.save()}, {"raid", raid}};
    REQUIRE(saves.write(Campaign::kSlot, file).ok());
    Campaign campaign(saves, std::move(data));
    REQUIRE_MESSAGE(campaign.open(&why) == Campaign::File::Read, why);
    CHECK(campaign.home.count("bolts") == 9);
    CHECK(campaign.profile.ground == kFlatsLand);
    CHECK(campaign.profile.raids == 5);
    CHECK_FALSE(campaign.deal(*hills()));
    REQUIRE(campaign.save());
    CHECK(saves.gameVersion() == 0);
}
