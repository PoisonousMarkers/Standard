// The game from raid to raid: town, storage and raid in one file, whatever happens to it and however a raid ends.
#include "Campaign.h"
#include "GunMods.h"
#include "OwnTemp.h"
#include "TownFiles.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>

using namespace wl;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

const Campaign::Data& shipped() {
    static const Campaign::Data d = [] {
        TownFiles f = shippedTown();
        Campaign::Data all{std::move(f.items), std::move(f.data), RaidRules{}, LookData{}, SkillData{}, StoryData{}};
        std::string error;
        REQUIRE_MESSAGE(parseRaidRules(all.rules, dataText("raid.json"), &error), error);
        REQUIRE_MESSAGE(parseSkills(all.skills, dataText("skills.json"), &error), error);
        REQUIRE_MESSAGE(all.story.parse(dataText("story.json"), dataText("townspeople.json"), all.market, &error), error);
        return all;
    }();
    return d;
}

struct Folder {
    fs::path dir;
    explicit Folder(const char* name) : dir(ownTemp() / (std::string("wrackline-campaign-") + name)) { fs::remove_all(dir); }
    ~Folder() { fs::remove_all(dir); }
    std::string file() const { return SaveSystem(dir.string()).pathOf(Campaign::kSlot); }
    std::string text(const std::string& path) const {
        std::ifstream in(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
};

// One start of the game: what it reads is what is on the disk.
struct Start {
    SaveSystem saves;
    Campaign game;
    std::string note;
    Campaign::File file;
    explicit Start(const Folder& d) : saves(d.dir.string()), game(saves, shipped()) {
        game.seed = 7;
        file = game.open(&note);
    }
};

// The ground of a raid, with machines that see nobody.
struct Ground {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning = blind();
    RaidRules rules;
    RaidGame raid;
    explicit Ground(const Campaign& g) : rules(g.rules()), raid(world, physics, nav, tuning, rules, g.data.items, art) {
        GunModCatalog mods = raid.sim().loadout().catalog();
        std::string error;
        REQUIRE_MESSAGE(parseGunMods(mods, dataText("gun_mods.json"), &error), error);
        raid.sim().setGunMods(std::move(mods));
    }
    static Tuning blind() {
        Tuning t;
        RobotTuning& r = t.robots;
        r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
        return t;
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds && raid.running(); t += kDt) {
            raid.step({}, {}, kDt);
            physics.step(kDt);
        }
    }
    void find(const char* item, int n) { REQUIRE(raid.loot().pack.bag.add(raid.loot().data(), item, n) == n); }
    void leave() { // through the gate
        raid.sim().motor().teleport(raid.map().exits.front().at);
        run(1.0f);
        REQUIRE(raid.raid()->ended());
        REQUIRE(raid.raid()->result().how == RaidEnd::Left);
    }
    void fall() {
        raid.hurt(1000.0f, {0.0f, 3.0f, -60.0f});
        run(1.0f);
        REQUIRE(raid.raid()->ended());
        REQUIRE(raid.raid()->result().how == RaidEnd::Down);
    }
};

using Counts = std::map<std::string, int>;
void count(Counts& n, const Things& things) {
    for (const Thing& t : things) {
        if (t.stack.count > t.stack.free) n[t.stack.item] += t.stack.count - t.stack.free;
        for (const std::string& m : t.stack.mods) ++n[m];
    }
}
// Everything that is yours, wherever the file says it is. Once each.
Counts owned(const Campaign& g) {
    Counts n;
    int lost = 0;
    Things home;
    for (const Stack& s : g.home.storage.slots)
        if (!s.empty()) home.push_back({{Where::Storage, 0}, s});
    count(n, home);
    count(n, g.home.pack.all());
    if (g.profile.inRaid()) {
        for (const char* part : {"kit", "pack", "pouch"}) count(n, thingsFrom(g.profile.raid["carried"][part], g.data.items, lost));
        if (const Json& p = g.profile.raid["raid"]["pack"]; !p.is_null()) count(n, thingsFrom(p["things"], g.data.items, lost));
    }
    if (g.profile.pack) count(n, thingsFrom(g.profile.pack->things, g.data.items, lost));
    CHECK(lost == 0);
    CHECK(g.home.out() == g.profile.inRaid());
    CHECK(g.profile.home.empty());
    return n;
}

// Some things of your own, half of them packed.
void outfit(Campaign& g) {
    REQUIRE(g.startNew());
    g.home.add("halyard", 1);
    g.home.add("halyard_round", 84);
    g.home.add("bandage", 5);
    g.home.add("pack", 1);
    g.home.add("bolts", 30);
    for (const char* item : {"halyard", "pack", "bandage"})
        for (int i = 0; i < static_cast<int>(g.home.storage.slots.size()); ++i)
            if (g.home.storage.slots[static_cast<size_t>(i)].item == item) {
                g.home.send({Where::Storage, i}, 1);
                break;
            }
    REQUIRE(g.home.pack.count("halyard") == 1);
    REQUIRE(g.save());
}
} // namespace

TEST_CASE("campaign: a new game is the town's first day, in a file of its own") {
    Folder d("new");
    Start a(d);
    CHECK(a.file == Campaign::File::None);
    CHECK_FALSE(fs::exists(a.saves.pathOf(Campaign::kSlot)));
    REQUIRE(a.game.startNew());
    CHECK(a.game.home.storage.empty());
    CHECK(a.game.home.pack.empty());
    CHECK(a.game.town.money() == shipped().market.rules.startMoney);
    CHECK_FALSE(a.game.out());
    CHECK(owned(a.game).empty()); // no Halyard for free
    CHECK(a.game.ready().count("bodkin") == 1); // but the free kit is there
    CHECK(a.game.where().starts_with("High Staithe, before the first raid"));

    Start b(d);
    CHECK(b.file == Campaign::File::Read);
    CHECK(b.game.town.save() == a.game.town.save());
    for (const char* other : {RaidStore::kSlot, "home-test", "storage-test"}) CHECK_FALSE(b.saves.exists(other));
}

TEST_CASE("campaign: a max demo has its own save and restocks only on a new game") {
    Folder d("demo");
    Start regular(d);
    outfit(regular.game);
    const auto original = d.text(d.file());
    const auto backup = d.text(d.file() + ".bak");
    auto all = shipped();
    std::string error;
    REQUIRE_MESSAGE(all.firsts.parse(dataText("first_raids.json"), all.items, &error), error);
    REQUIRE_MESSAGE(all.looks.parse(dataText("looks.json"), &error), error);
    int stock = 0;
    {
        Campaign demo(regular.saves, all, Campaign::kDemoSlot);
        REQUIRE(demo.open() == Campaign::File::None);
        REQUIRE_MESSAGE(demo.startNew(&error), error);
        CHECK_FALSE(demo.first.due());
        CHECK(demo.town.money() > regular.game.town.money());
        stock = demo.home.count("bolts");
        REQUIRE(stock > 0);
        REQUIRE(demo.home.take("bolts", 1));
        REQUIRE_MESSAGE(demo.save(&error), error);
    }
    Campaign again(regular.saves, all, Campaign::kDemoSlot);
    REQUIRE_MESSAGE(again.open(&error) == Campaign::File::Read, error);
    CHECK_FALSE(again.first.due());
    CHECK(again.where() == "High Staithe, " + again.town.coins(again.town.money()));
    CHECK(again.home.count("bolts") == stock - 1);
    REQUIRE_MESSAGE(again.startNew(&error), error);
    CHECK(again.home.count("bolts") == stock);
    CHECK(d.text(d.file()) == original);
    CHECK(d.text(d.file() + ".bak") == backup);
}

TEST_CASE("campaign: stopped at any moment, everything is there once") {
    Folder d("crash");
    Start a(d);
    outfit(a.game);
    const Counts mine = owned(a.game);
    const auto disk = [&] { return owned(Start(d).game); }; // as if it had crashed now and was started again
    CHECK(disk() == mine);

    Ground g(a.game);
    a.game.goOut(g.raid);
    CHECK(a.game.out());
    CHECK(owned(a.game) == mine);
    CHECK_FALSE(Start(d).game.out()); // not saved yet: that raid never was
    CHECK(disk() == mine);

    REQUIRE(a.game.save());
    CHECK(disk() == mine);
    CHECK(Start(d).game.where().starts_with("In raid 1, Fair Tide, 25:00 left"));

    g.run(2.0f);
    g.find("copper_cable", 3);
    CHECK(disk() == mine); // back to the last save
    a.game.keep(g.raid);
    REQUIRE(a.game.save());
    Counts more = mine;
    more["copper_cable"] += 3;
    CHECK(disk() == more);

    g.leave();
    a.game.finish(g.raid);
    CHECK_FALSE(a.game.out());
    CHECK(owned(a.game) == more);
    CHECK(disk() == more); // the raid can still be gone on with
    CHECK(Start(d).game.out());
    REQUIRE(a.game.save());
    CHECK(disk() == more);
    CHECK_FALSE(Start(d).game.out());

    // Told of the same end again, nothing comes twice.
    a.game.finish(g.raid);
    CHECK(owned(a.game) == more);
    CHECK(a.game.town.raids() == 1);
}

TEST_CASE("campaign: a raid is gone on with after a new start") {
    Folder d("resume");
    Json was;
    Counts mine;
    {
        Start a(d);
        outfit(a.game);
        Ground g(a.game);
        a.game.goOut(g.raid);
        g.run(3.0f);
        a.game.keep(g.raid);
        REQUIRE(a.game.save());
        was = a.game.profile.raid;
        mine = owned(a.game);
    }
    Start b(d);
    REQUIRE(b.game.out());
    Ground g(b.game);
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(g.raid, &error), error);
    CHECK(g.raid.checkpoint() == was);
    g.leave();
    b.game.finish(g.raid);
    CHECK(owned(b.game) == mine);
    CHECK(b.game.home.pack.count("halyard") == 1); // what you wore and held stays ready
    CHECK(b.game.town.raids() == 1);
}

TEST_CASE("campaign: the same raid cannot be tried again for other loot by loading") {
    Folder d("seed");
    Start a(d);
    outfit(a.game);
    Start b(d);
    CHECK(a.game.raidSeed() == b.game.raidSeed());
    const u32 first = a.game.raidSeed();
    Ground g(a.game);
    a.game.goOut(g.raid);
    CHECK(g.raid.loot().seed() == first);
    CHECK(a.game.raidSeed() == first);
    g.leave();
    a.game.finish(g.raid);
    CHECK(a.game.raidSeed() != first);
}

TEST_CASE("campaign: going down costs what the difficulty says") {
    for (const Difficulty hard : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring}) {
        CAPTURE(static_cast<int>(hard));
        Folder d("down");
        Start a(d);
        outfit(a.game);
        a.game.profile.difficulty = hard;
        Counts mine = owned(a.game);
        Ground g(a.game);
        a.game.goOut(g.raid);
        g.find("copper_cable", 3);
        REQUIRE(g.raid.loot().pack.pouch.add(shipped().items, "books", 1) == 1);
        g.fall();
        const RaidReport r = a.game.finish(g.raid);
        CHECK(r.result.how == RaidEnd::Down);
        CHECK(a.game.home.count("books") == 1); // the dry pouch always comes home
        const bool calm = hard == Difficulty::Calm;
        CHECK(a.game.home.pack.count("halyard") == (calm ? 1 : 0)); // Calm Water: what is yours stays yours, and ready
        CHECK(a.game.home.count("copper_cable") == 0);
        CHECK(a.game.profile.pack.has_value() == (hard == Difficulty::Fair));
        mine["books"] += 1;
        if (hard == Difficulty::Fair) mine["copper_cable"] += 3;
        if (hard == Difficulty::Spring)
            for (const char* gone : {"halyard", "pack", "bandage"})
                if (--mine[gone] == 0) mine.erase(gone);
        CHECK(owned(a.game) == mine);
        REQUIRE(a.game.save());
        CHECK(owned(Start(d).game) == mine);
    }
}

TEST_CASE("campaign: the free kit brings no money, however the raid ends") {
    for (const Difficulty hard : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring})
        for (const bool down : {false, true}) {
            CAPTURE(static_cast<int>(hard));
            CAPTURE(down);
            Folder d("free");
            Start a(d);
            REQUIRE(a.game.startNew());
            a.game.profile.difficulty = hard;
            a.game.home.add("halyard_barrel_long", 1); // yours: their rifle takes none of your parts
            for (int raid = 0; raid < 3; ++raid) {
                a.game.home.freeKit();
                if (raid == 0) CHECK(a.game.home.move({Where::Storage, 0}, {Where::Kit, Pack::kGuns}, 1) == 0);
                const Counts mine = owned(a.game);
                const i64 money = a.game.town.money();
                Ground g(a.game);
                a.game.goOut(g.raid);
                CHECK(g.raid.loot().pack.count("gaff") == 1);
                if (const auto& lost = g.raid.raid()->lostPack()) { // the one from before, picked up again
                    g.raid.sim().motor().teleport(lost->at + vec3(0, 0.1f, 0));
                    g.raid.step({}, {true}, kDt);
                }
                down ? g.fall() : g.leave();
                const RaidReport r = a.game.finish(g.raid);
                CHECK(r.freeKit);
                CHECK(r.worth == 0);
                for (const LootRules::KitItem& k : shipped().items.rules.freeKit) {
                    CAPTURE(k.item);
                    CHECK(owned(a.game).count(k.item) == 0);
                    for (const Trader& t : shipped().market.traders) CHECK(a.game.town.sell(t.id, k.item, 1).count == 0);
                }
                if (!down) CHECK(owned(a.game) == mine);
                CHECK(a.game.town.money() == money);
            }
        }
}

TEST_CASE("campaign: a lost pack is there in the next raid, and given back if that raid is called off") {
    Folder d("lost");
    Start a(d);
    outfit(a.game);
    const Counts mine = owned(a.game);
    {
        Ground g(a.game);
        a.game.goOut(g.raid);
        g.fall();
        a.game.finish(g.raid);
    }
    REQUIRE(a.game.profile.pack.has_value());
    REQUIRE(a.game.save());
    Ground g(a.game);
    a.game.goOut(g.raid); // with the free kit
    CHECK(g.raid.loot().pack.count("bodkin") == 1);
    REQUIRE(g.raid.raid()->lostPack().has_value());
    CHECK_FALSE(a.game.profile.pack.has_value());
    CHECK(owned(a.game) == mine);

    SUBCASE("called off") {
        a.game.callOff();
        CHECK(a.game.profile.pack.has_value());
        CHECK_FALSE(a.game.out());
        CHECK(owned(a.game) == mine);
    }
    SUBCASE("fetched") {
        g.raid.sim().motor().teleport(g.raid.raid()->lostPack()->at + vec3(0, 0.1f, 0));
        g.raid.step({}, {true}, kDt);
        CHECK_FALSE(g.raid.raid()->lostPack().has_value());
        g.leave();
        const RaidReport r = a.game.finish(g.raid);
        CHECK(r.freeKit);
        CHECK(owned(a.game) == mine);
        CHECK(a.game.home.count("bodkin") == 0); // the free kit goes back
    }
    SUBCASE("left lying") {
        g.leave();
        a.game.finish(g.raid);
        CHECK_FALSE(a.game.profile.pack.has_value());
        CHECK(owned(a.game).count("halyard") == 0);
    }
}

TEST_CASE("campaign: a raised gun that is lost for good leaves its level behind") {
    Folder d("levels");
    Start a(d);
    outfit(a.game);
    Stack& gun = a.game.home.pack.kit.slots[Pack::kGuns];
    REQUIRE(gun.item == "halyard");
    gun.level = 3;
    const auto lost = [&] { return a.game.town.lostLevel("halyard"); };
    const auto raid = [&](const std::function<void(Ground&)>& end) {
        Ground g(a.game);
        a.game.goOut(g.raid);
        end(g);
        const int before = lost();
        const RaidReport r = a.game.finish(g.raid); // it tells of those, and of no other
        CHECK(r.lostGuns.size() == (lost() > before ? 1u : 0u));
        for (const Stack& s : r.lostGuns) CHECK((s.item == "halyard" && s.count == 1 && s.level == 3));
    };
    const auto fall = [](Ground& g) { g.fall(); };
    const auto leave = [](Ground& g) { g.leave(); };
    const auto fetch = [](Ground& g) {
        g.raid.sim().motor().teleport(g.raid.raid()->lostPack()->at + vec3(0, 0.1f, 0));
        g.raid.step({}, {true}, kDt);
        REQUIRE_FALSE(g.raid.raid()->lostPack().has_value());
    };

    SUBCASE("brought home") {
        raid(leave);
        CHECK(lost() == 1);
        CHECK(a.game.home.pack.kit.slots[Pack::kGuns].level == 3);
    }
    SUBCASE("dropped out there") {
        raid([](Ground& g) {
            g.raid.loot().pack.kit.slots[Pack::kGuns] = {};
            g.leave();
        });
        CHECK(lost() == 3);
    }
    SUBCASE("Spring Tide: at once") {
        a.game.profile.difficulty = Difficulty::Spring;
        raid(fall);
        CHECK_FALSE(a.game.profile.pack.has_value());
        CHECK(lost() == 3);
    }
    SUBCASE("Calm Water: it comes home") {
        a.game.profile.difficulty = Difficulty::Calm;
        raid(fall);
        CHECK(lost() == 1);
    }
    SUBCASE("Fair Tide: the pack waits") {
        raid(fall);
        REQUIRE(a.game.profile.pack.has_value());
        CHECK(lost() == 1);
        SUBCASE("fetched") {
            raid([&](Ground& g) { fetch(g), g.leave(); });
            CHECK(lost() == 1);
        }
        SUBCASE("fetched and lost again: it waits once more") {
            raid([&](Ground& g) { fetch(g), g.fall(); });
            REQUIRE(a.game.profile.pack.has_value());
            CHECK(lost() == 1);
            raid(leave);
            CHECK(lost() == 3);
        }
        SUBCASE("called off") {
            Ground g(a.game);
            a.game.goOut(g.raid);
            a.game.callOff();
            CHECK(lost() == 1);
            CHECK(a.game.profile.pack.has_value());
        }
        SUBCASE("left lying, then built again") {
            {
                Ground g(a.game);
                a.game.goOut(g.raid);
                g.leave();
                a.game.finish(g.raid);
                CHECK(a.game.finish(g.raid).lostGuns.empty()); // told twice
            }
            CHECK(a.game.town.save()["lost guns"] == Json{{"halyard", {3}}});
            REQUIRE(a.game.save());
            Start b(d);
            CHECK(b.game.town.lostLevel("halyard") == 3);
            Json j = b.game.town.save();
            j["levels"]["gun_bench"] = 2;
            REQUIRE(b.game.town.load(j));
            const Recipe& r = *shipped().market.recipe("halyard");
            for (const Amount& c : r.cost) b.game.home.add(c.item, c.count);
            b.game.town.earn(r.money);
            REQUIRE(b.game.town.build("halyard"));
            const std::vector<Stack>& slots = b.game.home.storage.slots;
            CHECK(std::count_if(slots.begin(), slots.end(), [](const Stack& s) { return s.item == "halyard" && s.level == 3; }) == 1);
            CHECK(b.game.town.lostLevel("halyard") == 1);
        }
    }
}

TEST_CASE("campaign: the sea at the end of a raid") {
    Folder d("sea");
    Start a(d);
    outfit(a.game);
    const Counts mine = owned(a.game);
    Ground g(a.game);
    a.game.goOut(g.raid);
    g.raid.skipAhead(1600.0f);
    REQUIRE(g.raid.raid()->ended());
    const RaidReport r = a.game.finish(g.raid);
    CHECK(r.result.how == RaidEnd::Sea);
    CHECK_FALSE(a.game.out());
    CHECK(a.game.home.pack.empty());
    CHECK(owned(a.game) == mine); // on Fair Tide the pack lies on the wrack line
}

TEST_CASE("campaign: a raid that can't be read is called off, with everything back") {
    Folder d("broken");
    Start a(d);
    outfit(a.game);
    const Counts mine = owned(a.game);
    const Things ready = a.game.home.pack.all();
    Ground g(a.game);
    a.game.goOut(g.raid);
    a.game.profile.raid["carried"] = "broken";
    REQUIRE(a.game.save());

    Start b(d);
    REQUIRE(b.file == Campaign::File::Read);
    Ground again(b.game);
    std::string error;
    CHECK_FALSE(b.game.resume(again.raid, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(b.game.out());
    CHECK(owned(b.game) == mine);
    CHECK(b.game.home.pack.all().size() == ready.size());
    CHECK(b.game.profile.raids == 0);
    CHECK(b.game.town.raids() == 0);
    b.game.goOut(again.raid); // and the next one begins
    CHECK(again.raid.running());
}

TEST_CASE("campaign: a file where home and raid disagree gives everything once") {
    Folder d("odd");
    Start a(d);
    outfit(a.game);
    const Counts mine = owned(a.game);
    Ground g(a.game);
    a.game.goOut(g.raid);
    const Json raid = a.game.profile.raid;
    SUBCASE("out, without a raid") {
        a.game.profile.raid = Json();
        REQUIRE(a.game.save());
        Start b(d);
        CHECK_FALSE(b.game.out());
        CHECK(owned(b.game) == mine);
    }
    SUBCASE("at home, with a raid") {
        a.game.callOff();
        a.game.profile.raid = raid;
        REQUIRE(a.game.save());
        Start b(d);
        CHECK_FALSE(b.game.profile.inRaid());
        CHECK(owned(b.game) == mine);
    }
}

TEST_CASE("campaign: a file from a newer version is refused, kept, and not replaced by its backup") {
    Folder d("newer");
    {
        Start a(d);
        outfit(a.game);
        REQUIRE(a.game.save()); // there is a backup now
        SaveData s;
        s.meta.gameVersion = Campaign::kVersion + 1;
        s.meta.dataOnly = true;
        s.game["sections"] = Json::object();
        REQUIRE(a.saves.write(Campaign::kSlot, s).ok());
    }
    const std::string text = d.text(d.file());
    Start b(d);
    CHECK(b.file == Campaign::File::Refused);
    CHECK(b.note.find("newer version") != std::string::npos);
    std::string error;
    CHECK_FALSE(b.game.save(&error));
    CHECK_FALSE(error.empty());
    CHECK(d.text(d.file()) == text);

    // Only a new game goes in its place, and it is kept beside that one for good.
    REQUIRE(b.game.startNew());
    REQUIRE(b.game.save());
    REQUIRE(b.game.save());
    CHECK(d.text(d.file() + ".kept") == text);
    CHECK(Start(d).file == Campaign::File::Read);
}

TEST_CASE("campaign: a damaged file gives way to the one before it, or is refused") {
    Folder d("damaged");
    Counts mine;
    {
        Start a(d);
        outfit(a.game);
        REQUIRE(a.game.save());
        mine = owned(a.game);
    }
    std::ofstream(d.file(), std::ios::trunc) << "{ half a fi";
    SUBCASE("with a backup") {
        Start b(d);
        CHECK(b.file == Campaign::File::Read);
        CHECK(b.note.find("damaged") != std::string::npos);
        CHECK(owned(b.game) == mine);
    }
    SUBCASE("without") {
        fs::remove(d.file() + ".bak");
        Start b(d);
        CHECK(b.file == Campaign::File::Refused);
        CHECK_FALSE(b.game.save());
        CHECK(d.text(d.file()) == "{ half a fi");
        REQUIRE(b.game.startNew());
        CHECK(d.text(d.file() + ".kept") == "{ half a fi");
    }
}

TEST_CASE("campaign: the files of the test pages and this one don't touch each other's version") {
    Folder d("versions");
    SaveSystem saves(d.dir.string());
    const LootData& items = shipped().items;
    const HomeFile::Versions test{.write = 0, .oldest = 0, .newest = 2};
    const auto homeTest = [&](int bolts) {
        Home h(items);
        HomeFile f(saves, "home-test", test);
        f.add(h);
        std::string error;
        REQUIRE_MESSAGE(f.load(&error), error);
        CHECK(h.count("bolts") == bolts);
    };
    {
        Home h(items);
        h.add("bolts", 9);
        HomeFile f(saves, "home-test", test);
        f.add(h);
        REQUIRE(f.save());
    }
    RaidStore raids(saves);
    RaidProfile p;
    p.raids = 4;
    REQUIRE(raids.write(p));
    homeTest(9); // it was refused once a raid had been opened
    Campaign g(saves, shipped());
    REQUIRE(g.startNew());
    homeTest(9);
    RaidProfile q;
    REQUIRE(raids.read(q));
    CHECK(q.raids == 4);
    CHECK(g.open() == Campaign::File::Read);

    // And one that an older build wrote after a raid had been opened.
    saves.setGameVersion(2, 2);
    {
        Home h(items);
        h.add("bolts", 5);
        HomeFile f(saves, "home-test");
        f.add(h);
        REQUIRE(f.save());
    }
    saves.setGameVersion(0, 0);
    homeTest(5);
}

TEST_CASE("campaign: a save that fails leaves the one before, and the next one works") {
    Folder d("full");
    Start a(d);
    outfit(a.game);
    const Counts mine = owned(a.game);
    Ground g(a.game);
    a.game.goOut(g.raid);
    fs::create_directory(d.file() + ".tmp"); // nothing can be written there now
    std::string error;
    CHECK_FALSE(a.game.save(&error));
    CHECK(error.starts_with("Not saved"));
    CHECK_FALSE(Start(d).game.out());
    CHECK(owned(Start(d).game) == mine);
    fs::remove(d.file() + ".tmp");
    CHECK(a.game.save());
    CHECK(Start(d).game.out());
}

TEST_CASE("campaign: the report says what the raid was worth, and to whom") {
    Folder d("report");
    Start a(d);
    REQUIRE(a.game.startNew());
    Ground g(a.game);
    a.game.goOut(g.raid);
    const Contract* wanted = shipped().market.contract(a.game.town.contracts().front());
    REQUIRE(wanted);
    double worth = 0.0;
    for (const Amount& w : wanted->wants) {
        g.find(w.item.c_str(), w.count);
        worth += w.count * shipped().market.worthOf(w.item) * shipped().market.rules.pay;
    }
    const std::string id = wanted->id;
    g.leave();
    const RaidReport r = a.game.finish(g.raid);
    CHECK(r.freeKit);
    CHECK(r.machines == 0);
    CHECK(r.cases == 0);
    CHECK(r.worth == std::llround(worth));
    CHECK(std::find(r.contracts.begin(), r.contracts.end(), wanted->name) != r.contracts.end());
    CHECK(a.game.town.deliver(id));
}

TEST_CASE("campaign: a broken machine and an open case are counted") {
    Folder d("counted");
    Start a(d);
    REQUIRE(a.game.startNew());
    Ground g(a.game);
    a.game.goOut(g.raid);
    const Spot& s = g.raid.loot().cases().front().spot;
    const vec3 front = glm::angleAxis(s.yaw, math::kUp) * vec3(0, 0, -1);
    g.raid.sim().motor().teleport(s.position + front * 1.2f + vec3(0, 0.05f, 0));
    g.raid.sim().setLook(std::atan2(front.x, front.z), -0.4f);
    g.run(0.3f);
    for (float t = 0.0f; t < shipped().items.rules.openTime + 1.0f; t += kDt) {
        g.raid.step({}, {t == 0.0f}, kDt);
        g.physics.step(kDt);
    }
    CHECK(g.raid.casesOpened() == 1);
    CHECK(g.raid.machinesBroken() == 0);
    Robot& r = *g.raid.sim().robots()[2];
    for (int i = 0; i < 400 && !r.dead(); ++i) r.hit(g.raid.sim().context(), kNullEntity, 0, 1000.0f, 1.0f, r.position() + vec3(0, 0.6f, 0), {1, 0, 0});
    CHECK(g.raid.machinesBroken() == 1);
    g.run(6.0f); // it has come apart
    CHECK(g.raid.machinesBroken() == 1);

    // Its wreck can be searched too, and is no supply case.
    const auto& all = g.raid.loot().cases();
    const auto wreck = std::find_if(all.begin(), all.end(), [](const Loot::Case& c) { return !c.machine.empty(); });
    REQUIRE(wreck != all.end());
    Json j = g.raid.loot().save();
    j["cases"][static_cast<size_t>(wreck - all.begin())]["sealed"] = false;
    REQUIRE(g.raid.loot().load(j));
    CHECK(g.raid.casesOpened() == 1);
}

// --- What the workshops change ------------------------------------------------------------------

namespace {
void build(Campaign& g, const char* workshop, int level) {
    g.town.earn(100000);
    while (g.town.level(workshop) < level) {
        const WorkshopLevel* next = g.town.next(workshop);
        REQUIRE(next);
        for (const Amount& a : next->cost) g.home.add(a.item, a.count);
        const Can can = g.town.upgrade(workshop);
        REQUIRE_MESSAGE(can, can.why);
    }
}
} // namespace

TEST_CASE("campaign: the Boathouse makes boats faster, and then sends one ahead") {
    Folder d("boats");
    Start a(d);
    REQUIRE(a.game.startNew());
    CHECK(a.game.rules().times.boatWait == 45.0f);
    build(a.game, "boathouse", 2);
    CHECK(a.game.rules().times.boatWait == 30.0f);
    a.game.boat = "Boat, Cable Halls";
    CHECK(a.game.help().boat.empty()); // not yet
    build(a.game, "boathouse", 3);
    CHECK(a.game.rules().times.boatWait == 30.0f);
    CHECK(a.game.help().boat == "Boat, Cable Halls");

    Ground g(a.game);
    a.game.goOut(g.raid);
    size_t at = 0;
    while (g.raid.map().exits[at].name != a.game.boat) ++at;
    const auto state = [&] { return g.raid.raid()->exit(at).state; };
    const double from = g.raid.raid()->window(at).from;
    CHECK(g.raid.raid()->status(at).starts_with("Your boat is here at"));
    g.raid.skipAhead(static_cast<float>(from) - 5.0f);
    CHECK(state() == Raid::ExitState::Idle);
    a.game.keep(g.raid); // it is still sent after a new start
    REQUIRE(a.game.save());
    Start b(d);
    Ground h(b.game);
    REQUIRE(b.game.resume(h.raid));
    h.raid.skipAhead(10.0f);
    CHECK(h.raid.raid()->exit(at).state == Raid::ExitState::Here);
    h.raid.skipAhead(60.0f); // it does not go after 20 s like one that was rung for
    CHECK(h.raid.raid()->exit(at).state == Raid::ExitState::Here);
    h.raid.sim().motor().teleport(h.raid.raid()->afloat(h.raid.raid()->place(at).board) + vec3(0, -1.0f, 0));
    h.raid.step({}, {}, kDt);
    REQUIRE(h.raid.raid()->ended());
    CHECK(h.raid.raid()->result().exit == "Boat, Cable Halls");
}

TEST_CASE("campaign: the Radio room's forecast is what the raid then does") {
    Folder d("radio");
    Start a(d);
    REQUIRE(a.game.startNew());
    CHECK_FALSE(a.game.help().heavyPatrols);
    build(a.game, "radio_room", 3);
    CHECK(a.game.help().heavyPatrols);
    CHECK(a.game.help().hearGantry);
    for (const Difficulty hard : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring}) {
        CAPTURE(static_cast<int>(hard));
        const Forecast f = forecast(*greyLand(), a.game.rules(), hard);
        a.game.profile.difficulty = hard;
        Ground g(a.game);
        a.game.goOut(g.raid);
        const Raid& raid = *g.raid.raid();
        CHECK(f.length == static_cast<double>(raid.times().length));
        CHECK(raid.phaseAt(f.lowFrom + 1.0) == Phase::Slack);
        CHECK(raid.phaseAt(f.lowTo + 1.0) == Phase::Flood);
        REQUIRE(f.exits.size() == raid.exits());
        for (size_t i = 0; i < raid.exits(); ++i) {
            CHECK(f.exits[i].name == raid.place(i).name);
            CHECK(f.exits[i].from == raid.window(i).from);
            CHECK(f.exits[i].to == raid.window(i).to);
        }
        g.raid.skipAhead(static_cast<float>(f.lowTo) - 1.0f);
        REQUIRE(f.sites.size() == RaidGround::sites().size());
        for (size_t i = 0; i < f.sites.size(); ++i)
            if (f.sites[i].floods < f.length) CHECK(raid.seconds() + raid.untilFlooded(RaidGround::sites()[i].height) == doctest::Approx(f.sites[i].floods).epsilon(0.001));
        a.game.callOff();
    }
    const std::vector<HeavyPatrol> heavy = heavyPatrols(*greyLand());
    REQUIRE(heavy.size() == 3);
    const auto at = [&](const char* machine) { return std::find_if(heavy.begin(), heavy.end(), [&](const HeavyPatrol& p) { return p.machine == machine; })->site; };
    CHECK(at("Locker") == "Keelyard");
    CHECK(at("Bulwark") == "Outfall");
    CHECK(at("Gantry") == "Outfall");
}

TEST_CASE("campaign: Winch room upgrades survive retirement of the line gun") {
    Folder d("winch");
    Start a(d);
    outfit(a.game);
    REQUIRE_FALSE(a.game.data.items.find("line_gun"));
    REQUIRE_FALSE(a.game.data.market.recipe("line_gun"));
    for (int level = 1; level <= 3; ++level) {
        build(a.game, "winch_room", level);
        for (const char* key : {"Line Length", "Winch Time", "Lines"}) CHECK(a.game.town.number(key, -1) == -1);
        CHECK_FALSE(a.game.town.canBuild("line_gun"));
    }

    const Json home = a.game.home.save();
    Json legacy = home;
    legacy["storage"].push_back({{"item", "line_gun"}, {"count", 1}, {"slot", 99}});
    for (const char* key : {"ready", "last", "with"})
        legacy[key].push_back({{"item", "line_gun"}, {"count", 1}, {"where", "kit"}, {"slot", Pack::kTool}});
    REQUIRE(a.game.home.load(legacy));
    CHECK(a.game.home.save() == home);

    const Json town = a.game.town.save();
    legacy = town;
    for (const char* key : {"stock", "sold"}) legacy[key]["breaker"]["line_gun"] = 1;
    for (const char* key : {"learned", "built"}) legacy[key].push_back("line_gun");
    REQUIRE(a.game.town.load(legacy));
    CHECK(a.game.town.save().dump().find("line_gun") == std::string::npos);
    CHECK(a.game.town.money() == town["money"].get<i64>());
    CHECK(a.game.town.save()["contracts"] == town["contracts"]);

    Ground g(a.game);
    a.game.goOut(g.raid);
    a.game.keep(g.raid);
    REQUIRE(a.game.save());
    Start b(d);
    Ground h(b.game);
    REQUIRE(b.game.resume(h.raid));
    CHECK(b.game.town.level("winch_room") == 3);
    CHECK_FALSE(h.raid.sim().line().has());
    CHECK(h.raid.loot().pack.count("halyard") == 1);
}

TEST_CASE("campaign: skills grow by what you did, also when you go down, and are in the same file") {
    Folder d("skills");
    Start a(d);
    outfit(a.game);
    a.game.skills.set(Skill::Mobility, 3);
    Ground g(a.game);
    a.game.goOut(g.raid);
    CHECK(g.tuning.move.sprintCost == doctest::Approx(8.5f));
    for (const auto& r : g.raid.sim().robots())
        if (r->kind() == RobotKind::Drover) {
            g.raid.sim().motor().teleport(r->position() + vec3(12.0f, 0.5f, 0.0f));
            break;
        }
    g.run(0.5f);
    REQUIRE(g.raid.work().deeds()[static_cast<size_t>(Deed::Heard)] > 0);
    g.fall();
    const RaidReport report = a.game.finish(g.raid);
    CHECK(report.skills.any);
    CHECK_FALSE(report.skills.out);
    CHECK(report.skills.line(Skill::Tech).points > 0.0f);
    CHECK(a.game.skills.points(Skill::Tech) > 0.0f);
    CHECK(a.game.skills.step(Skill::Mobility) == 3); // going down takes nothing
    const Json now = a.game.skills.save();
    a.game.finish(g.raid); // told twice, counted once
    CHECK(a.game.skills.save() == now);
    REQUIRE(a.game.save());
    CHECK(Start(d).game.skills.save() == now);
}

TEST_CASE("campaign: a page of the register brought home is on the table, once, and in the file") {
    Folder d("pages");
    Start a(d);
    REQUIRE(a.game.startNew());
    const int before = a.game.story.pages();
    Ground g(a.game);
    a.game.goOut(g.raid);
    g.find("ledger_page", 2);
    g.leave();
    const RaidReport report = a.game.finish(g.raid);
    CHECK(report.pages == 2);
    CHECK(a.game.story.pages() == before + 2);
    CHECK(owned(a.game).count("ledger_page") == 0); // read, not kept
    REQUIRE(a.game.save());
    CHECK(Start(d).game.story.pages() == before + 2);
}

TEST_CASE("campaign: a file from before the story, the skills and the looks opens, and its pages come to the table") {
    Folder d("before-story");
    {
        Start a(d);
        outfit(a.game);
        a.game.home.add("ledger_page", 3);
        REQUIRE(a.game.save());
        a.saves.setGameVersion(Campaign::kVersion, Campaign::kVersion);
        SaveData s;
        REQUIRE(a.saves.read(Campaign::kSlot, s).ok());
        for (const char* later : {"story", "skills", "looks"}) CHECK_MESSAGE(s.game["sections"].erase(later) == 1, later);
        REQUIRE(a.saves.write(Campaign::kSlot, s).ok());
    }
    Start b(d);
    CHECK_MESSAGE(b.file == Campaign::File::Read, b.note);
    CHECK(b.game.story.pages() == 3);
    CHECK(b.game.story.unread() >= 3);
    CHECK(owned(b.game)["bolts"] == 30);
}
