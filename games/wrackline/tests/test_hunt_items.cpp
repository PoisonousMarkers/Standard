// Things that were lost, doubled or mixed up, each as a player would do it: two guns of one kind, a seeded player who
// does whatever the pages allow, and saves that are cut off, damaged or old.
#include "Campaign.h"
#include "GunMods.h"
#include "TownFiles.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>

using namespace wl;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

const Campaign::Data& shipped() {
    static const Campaign::Data d = [] {
        TownFiles f = shippedTown();
        Campaign::Data all{std::move(f.items), std::move(f.data), RaidRules{}};
        std::string error;
        REQUIRE_MESSAGE(parseRaidRules(all.rules, dataText("raid.json"), &error), error);
        return all;
    }();
    return d;
}

// A raid with machines that see nobody, and somebody at the keys.
struct Ground {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning = blind();
    RaidRules rules = shipped().rules;
    RaidGame raid{world, physics, nav, tuning, rules, shipped().items, art};
    PlayerInput in;

    Ground() {
        GunModCatalog mods = raid.sim().loadout().catalog();
        std::string error;
        REQUIRE_MESSAGE(parseGunMods(mods, dataText("gun_mods.json"), &error), error);
        raid.sim().setGunMods(std::move(mods));
        raid.sim().setGunLevels(shipped().market.gunLevels);
    }
    static Tuning blind() {
        Tuning t;
        RobotTuning& r = t.robots;
        r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
        return t;
    }
    void step() {
        raid.step(in, {}, kDt);
        physics.step(kDt);
        in = {.fireHeld = in.fireHeld};
        raid.sim().fx.clear();
        raid.sim().marks.clear();
        raid.events.clear();
        raid.loot().events.clear();
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt && raid.running(); t += kDt) step();
    }
    void key(int k, float wait = 1.5f) {
        in.selectWeapon = raid.sim().guns().onKey(k);
        run(wait);
    }
    void shoot(float seconds) {
        in.fireHeld = in.firePressed = true;
        run(seconds);
        in.fireHeld = false;
        step();
    }
    const GunRack& guns() const { return raid.sim().guns(); }
    Pack& pack() { return raid.loot().pack; }
    Stack& place(int i) { return pack().kit.slots[static_cast<size_t>(Pack::kGuns + i)]; }
    int move(const Slot& from, const Slot& to) { return raid.loot().move(from, to, 1, -1); }
};

// Two Halyards: a plain one on key 1; on key 2 one of level III with a long magazine and a sight.
RaidProfile twoHalyards(int rounds = 150) {
    RaidProfile p;
    Things t{{{Where::Kit, 0}, {.item = "halyard", .count = 1}},
             {{Where::Kit, 1}, {.item = "halyard", .count = 1, .mods = {"halyard_magazine_long", "halyard_sight_magnified"}, .level = 3}},
             {{Where::Kit, Pack::kPack}, {.item = "pack", .count = 1}},
             {{Where::Pack, 0}, {.item = "halyard_magazine_long_1", .count = 1}}};
    for (; rounds > 0; rounds -= 60) t.push_back({{Where::Storage, 0}, {.item = "halyard_round", .count = std::min(rounds, 60)}});
    p.home = toJson(t);
    return p;
}
constexpr Slot kFirst{Where::Kit, 0}, kSecond{Where::Kit, 1};
} // namespace

TEST_CASE("hunt: two guns of one kind are two guns, on both keys and on the wheel") {
    Ground a, b;
    RaidProfile p = twoHalyards();
    a.raid.begin(p, RaidGame::Kit::Own, 1);
    REQUIRE(a.raid.running());
    const GunRack& guns = a.guns();
    CHECK(guns.weapon().magazine == 28);
    CHECK(guns.ammo() == 28);
    CHECK(a.raid.sim().loadout().level(guns.current()) == 1);
    CHECK(guns.reserve(guns.current()) == 150 - 28 - 40);
    a.shoot(0.5f);
    const int first = guns.ammo();
    REQUIRE(first < 28);

    a.key(1);
    CHECK(guns.current() == kHalyard); // to whoever draws it
    CHECK(guns.weapon().magazine == 40);
    CHECK(guns.ammo() == 40);
    CHECK(a.raid.sim().loadout().level(guns.current()) == 3);
    CHECK(a.raid.sim().loadout().fitted(guns.current(), GunSlot::Sight));
    a.shoot(0.8f);
    const int second = guns.ammo();
    REQUIRE(second < 40);
    CHECK(a.pack().count("halyard_round") == 150 - (28 - first) - (40 - second));
    CHECK(guns.reserve(guns.current()) == 150 - 28 - 40);

    for (const int way : {1, -1}) { // the wheel, both ways, goes to the other one
        a.in.cycleWeapon = way;
        a.run(1.5f);
        CHECK(guns.weapon().magazine == (way > 0 ? 28 : 40));
        CHECK(guns.ammo() == (way > 0 ? first : second));
    }

    // Stopped and gone on with, also on the way from one to the other.
    for (const float wait : {0.0f, 0.05f, 1.5f}) {
        INFO("saved ", wait, " s after key 1");
        if (wait > 0.0f) a.in.selectWeapon = guns.onKey(0), a.run(wait);
        p.raid = a.raid.checkpoint();
        std::string error;
        REQUIRE_MESSAGE(b.raid.resume(p, &error), error);
        CHECK(b.raid.checkpoint()["parts"]["game"]["pair"] == p.raid["parts"]["game"]["pair"]);
        b.run(1.0f);
        CHECK(b.guns().weapon().magazine == (wait > 0.0f ? 28 : 40));
        CHECK(b.guns().ammo() == (wait > 0.0f ? first : second));
        b.key(wait > 0.0f ? 1 : 0);
        CHECK(b.guns().weapon().magazine == (wait > 0.0f ? 40 : 28));
        CHECK(b.guns().ammo() == (wait > 0.0f ? second : first));
    }
}

TEST_CASE("hunt: changing guns in the middle of a reload leaves the other one as it was") {
    Ground a;
    RaidProfile p = twoHalyards();
    a.raid.begin(p, RaidGame::Kit::Own, 1);
    const GunRack& guns = a.guns();
    a.shoot(0.5f);
    a.in.reloadPressed = true;
    a.run(1.4f); // its magazine is out
    REQUIRE(guns.reloading());
    REQUIRE(guns.ammo() == 0);
    a.key(1);
    CHECK_FALSE(guns.reloading());
    CHECK(guns.ammo() == 40);
    CHECK(guns.reserve(guns.current()) == a.pack().count("halyard_round") - 40);
    a.key(0, 0.6f);
    CHECK(guns.weapon().magazine == 28);
    CHECK(guns.reloading()); // goes on by itself
    a.run(3.0f);
    CHECK(guns.ammo() == 28);
    a.key(1);
    CHECK(guns.ammo() == 40);
}

TEST_CASE("hunt: two guns of one kind change places, one is dropped, one gets another part") {
    Ground a;
    RaidProfile p = twoHalyards();
    a.raid.begin(p, RaidGame::Kit::Own, 1);
    const GunRack& guns = a.guns();
    a.shoot(0.5f);
    const int first = guns.ammo();
    a.key(1);
    a.shoot(0.5f);
    const int second = guns.ammo();

    // On the pack page: the one in your hands stays there, on the other key.
    REQUIRE(a.move(kSecond, kFirst) == 1);
    a.run(0.5f);
    CHECK(guns.weapon().magazine == 40);
    CHECK(guns.ammo() == second);
    a.key(1);
    CHECK(guns.weapon().magazine == 28);
    CHECK(guns.ammo() == first);

    // A part for the one in the hands, out of the pack. The rounds in it go back.
    std::string why;
    REQUIRE_MESSAGE(a.raid.sim().fitPart(guns.current(), GunSlot::Magazine, "halyard_magazine_long_1", &why) == Sim::FitAnswer::Started, why);
    const int all = a.pack().count("halyard_round");
    a.run(8.0f);
    CHECK(a.place(1).mods == std::vector<std::string>{"halyard_magazine_long_1"});
    CHECK(a.place(0).mods == std::vector<std::string>{"halyard_magazine_long", "halyard_sight_magnified"});
    CHECK(guns.weapon().magazine == 34);
    CHECK(guns.ammo() == 34);
    CHECK(a.pack().count("halyard_round") == all);

    // And one for the gun on the back: it comes into the hands for that.
    REQUIRE(guns.has(kOtherGun));
    REQUIRE_MESSAGE(a.raid.sim().fitPart(kOtherGun, GunSlot::Sight, "", &why) == Sim::FitAnswer::Started, why);
    a.run(8.0f);
    CHECK(a.place(0).mods == std::vector<std::string>{"halyard_magazine_long"});
    CHECK(a.place(1).mods == std::vector<std::string>{"halyard_magazine_long_1"});
    CHECK(guns.weapon().magazine == 40);
    CHECK(guns.ammo() == second);

    // Dropped out of the hands: the other one comes up, with its own rounds.
    REQUIRE(a.raid.loot().drop(kFirst, 1, -1) == 1);
    a.run(1.5f);
    CHECK_FALSE(guns.has(kOtherGun));
    CHECK(guns.current() == kHalyard);
    CHECK(guns.weapon().magazine == 34);
    CHECK(guns.ammo() == 34);
    CHECK(guns.onKey(0) == -1);
    CHECK(guns.onKey(1) == kHalyard);
    CHECK(a.pack().count("halyard_round") == all);
    a.shoot(0.3f);
    CHECK(guns.ammo() < 34);
}

TEST_CASE("hunt: a gun picked up beside one of its kind is empty, and leaves the first one alone") {
    Ground a;
    RaidProfile p;
    p.home = toJson(Things{{{Where::Kit, 0}, {.item = "scupper", .count = 1}}, {{Where::Kit, 1}, {.item = "halyard", .count = 1}}, {{Where::Kit, Pack::kPack}, {.item = "pack", .count = 1}},
                           {{Where::Storage, 0}, {.item = "halyard_round", .count = 45}}});
    a.raid.begin(p, RaidGame::Kit::Own, 1);
    a.key(1);
    a.shoot(0.4f);
    const int mine = a.guns().ammo(), all = a.pack().count("halyard_round");
    REQUIRE(a.raid.loot().drop(kFirst, 1, -1) == 1);
    a.step();
    Stack found{.item = "halyard", .count = 1, .level = 2};
    REQUIRE(a.pack().kit.add(shipped().items, found) == 1);
    a.run(0.5f);
    CHECK(a.guns().ammo() == mine);
    CHECK(a.raid.sim().loadout().level(kHalyard) == 1);
    a.key(0, 0.6f);
    CHECK(a.raid.sim().loadout().level(kHalyard) == 2);
    CHECK(a.guns().ammo() == 0);
    a.run(4.0f);
    CHECK(a.guns().ammo() == all - mine); // what was in no gun
    CHECK(a.guns().reserve(kHalyard) == 0);
    CHECK(a.pack().count("halyard_round") == all);
}

TEST_CASE("hunt: a save from when only one of two of a kind could be used") {
    Ground a, b;
    RaidProfile p = twoHalyards();
    a.raid.begin(p, RaidGame::Kit::Own, 1);
    a.shoot(0.5f);
    p.raid = a.raid.checkpoint();
    p.raid["parts"]["game"].erase("pair");
    std::string error;
    REQUIRE_MESSAGE(b.raid.resume(p, &error), error);
    b.step();
    CHECK(b.guns().ammo() == a.guns().ammo());
    b.key(1, 0.6f);
    CHECK(b.guns().weapon().magazine == 40);
    b.run(5.0f);
    CHECK(b.guns().ammo() == 40);
    CHECK(b.pack().count("halyard_round") == a.pack().count("halyard_round"));
    for (const char* bad : {R"([])", R"({"rounds":[1],"held":0})", R"({"rounds":[1,-1],"held":0})", R"({"rounds":[1,1],"held":2})", R"({"held":0})", R"("x")"}) {
        p.raid["parts"]["game"]["pair"] = Json::parse(bad);
        CHECK_FALSE_MESSAGE(b.raid.resume(p, &error), bad);
    }
}
