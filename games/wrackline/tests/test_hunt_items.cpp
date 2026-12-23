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

// --- A seeded player ----------------------------------------------------------------------------
namespace {
// Everything there is, counted: "#bolts" how many, "own bolts" and "free bolts" those with a mark, "level halyard" the
// sum of the levels of all of them, "worn vest_50" how much of all of them is used up. Fitted parts and rounds in a gun count too.
struct Tally {
    std::map<std::string, double> n;
    void add(const std::string& key, double by) {
        double& at = n[key];
        at += by;
        if (std::abs(at) < 1.0e-6) n.erase(key);
    }
    void add(const Stack& s) {
        if (s.empty()) return;
        const LootData& data = shipped().items;
        const wl::ItemDef* d = data.find(s.item);
        REQUIRE(d);
        REQUIRE(s.own >= 0);
        REQUIRE(s.free >= 0);
        REQUIRE(s.found() >= 0);
        REQUIRE_MESSAGE(s.count <= d->stack, s.item << " x " << s.count);
        add("#" + s.item, s.count);
        add("free " + s.item, s.free);
        if (d->kind != ItemKind::Mod) add("own " + s.item, s.own); // one that goes on a gun takes its mark
        if (d->kind == ItemKind::Gun) add("level " + s.item, s.level * s.count);
        if (s.worn > 0.0f) add("worn " + s.item, std::round(static_cast<double>(s.worn) * 100.0) / 100.0);
        for (const std::string& m : s.mods) add("#" + m, 1);
        if (s.rounds > 0) add("#" + data.ammoFor(s.item)->id, s.rounds);
    }
    void add(const Things& things) {
        for (const Thing& t : things) add(t.stack);
    }
    void add(const Json& things) {
        int lost = 0;
        add(thingsFrom(things, shipped().items, lost));
        REQUIRE(lost == 0);
    }
    void add(const Tally& t, double by = 1.0) {
        for (const auto& [key, v] : t.n) add(key, by * v);
    }
    Tally only(const std::string& what) const { // the keys that begin with it
        Tally t;
        for (const auto& [key, v] : n)
            if (key.starts_with(what)) t.n[key] = v;
        return t;
    }
    std::string text() const {
        std::string s;
        for (const auto& [key, v] : n) s += key + ": " + std::to_string(v) + "; ";
        return s;
    }
};
void same(const Tally& now, const Tally& before) {
    Tally off = now;
    off.add(before, -1.0);
    if (!off.n.empty()) FAIL("it changed by " << off.text());
}

Tally atHome(const Home& h) {
    Tally t;
    for (const Stack& s : h.storage.slots) t.add(s);
    t.add(h.pack.all());
    return t;
}

Tally inRaid(RaidGame& g) {
    Tally t;
    t.add(g.loot().pack.all());
    for (const Loot::Item& i : g.loot().ground()) t.add(i.stack);
    for (const Loot::Case& c : g.loot().cases())
        for (const Stack& s : c.holds.slots) t.add(s);
    if (g.raid()->lostPack()) t.add(g.raid()->lostPack()->things);
    return t;
}

struct Folder {
    fs::path dir;
    explicit Folder(const std::string& name) : dir(fs::temp_directory_path() / ("wrackline-hunt-" + name)) { fs::remove_all(dir); }
    ~Folder() {
        std::error_code ec;
        fs::permissions(dir, fs::perms::owner_all, ec);
        fs::remove_all(dir, ec);
    }
    std::string file() const { return SaveSystem(dir.string()).pathOf(Campaign::kSlot); }
};
std::string bytesOf(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void write(const std::string& path, const std::string& bytes) { std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes; }

struct Player {
    Dice dice;
    Campaign::Data data;
    Folder folder;
    std::unique_ptr<SaveSystem> saves;
    std::unique_ptr<Campaign> game;
    std::array<std::unique_ptr<Ground>, 2> fields; // to stop in one and go on in the other
    size_t at = 0;
    int open = -1; // the case whose page is open
    long done = 0;

    Player(u64 seed, std::array<std::unique_ptr<Ground>, 2> ground) : dice(seed, "player"), data(shipped()), folder(std::to_string(seed)), fields(std::move(ground)) {
        if (seed % 3 == 0) data.items.rules.storageSlots = 30;
        start();
        game->seed = seed;
        REQUIRE(game->startNew());
        game->town.earn(200000);
        for (int i = 0; i < 40; ++i) anything(6);
    }
    void start() { // the game, from what is on the disk
        game.reset();
        saves = std::make_unique<SaveSystem>(folder.dir.string());
        game = std::make_unique<Campaign>(*saves, data);
        std::string note;
        REQUIRE_MESSAGE(game->open(&note) != Campaign::File::Refused, note);
    }
    int between(int lo, int hi) { return dice.between(lo, hi); }
    const std::string& kind() { // few of them, so that they meet
        static const std::vector<std::string> all{"halyard", "halyard", "halyard", "gaff", "bodkin", "scupper", "halyard_round", "bodkin_round", "scupper_round", "halyard_magazine_long", "halyard_magazine_long_1",
                                                  "halyard_sight_magnified", "halyard_barrel_long", "bodkin_magazine_long", "bandage", "stim", "decoy_bell", "fog_pot", "limpet_charge", "line_gun", "small_pack", "pack", "big_pack",
                                                  "vest_50", "vest_75", "quiet_boots", "bolts", "medicine", "shell_plate", "lark_core", "copper_cable"};
        return all[static_cast<size_t>(between(0, static_cast<int>(all.size()) - 1))];
    }
    void anything(int most) { game->home.add(kind(), between(1, most)); }

    // --- At home ---
    Slot spot() {
        static constexpr Where kPlaces[]{Where::Storage, Where::Storage, Where::Kit, Where::Pack, Where::Pouch};
        const Where w = kPlaces[between(0, 4)];
        return {w, between(-1, static_cast<int>(game->home.store(w)->slots.size()))};
    }
    void homeStep() {
        ++done;
        Home& h = game->home;
        Town& t = game->town;
        const Tally before = atHome(h);
        const i64 money = t.money();
        Tally want = before;
        i64 paid = 0;
        const int what = between(0, 23);
        INFO("at home, step ", done, ", doing ", what);
        const auto bill = [&](const Bill& b, int times, double by) {
            for (const Amount& a : b) want.add("#" + a.item, by * a.count * times);
        };
        const auto worth = [&](const Bill& b, double by) { // guns come and go at level I
            for (const Amount& a : b)
                if (data.items.find(a.item)->kind == ItemKind::Gun) want.add("level " + a.item, by * a.count);
        };
        bool handedBack = false; // the free kit's things may go
        switch (what) {
        case 0: case 1: case 2: case 3: case 4: case 5: h.move(spot(), spot(), between(-1, 70)); handedBack = true; break;
        case 6: case 7: { const Where to[]{Where::Storage, Where::Kit, Where::Pack, Where::Pouch}; h.moveAny(spot(), to[between(0, 3)], between(0, 70)); handedBack = true; break; }
        case 8: case 9: h.send(spot(), between(0, 70)); handedBack = true; break;
        case 10: h.strip(spot()); break;
        case 11: h.tidyStorage(static_cast<Order>(between(0, 3))); break;
        case 12: if (between(0, 3) == 0) h.putAway(); handedBack = true; break;
        case 13: if (between(0, 2) == 0) { // the only thing that comes from nothing
            const Tally free = [&] { Tally f; Home other(data.items); other.freeKit(); return atHome(other); }();
            h.freeKit();
            Tally now = atHome(h);
            for (const auto& [key, v] : now.only("free ").n) CHECK(free.n.at(key) == v);
            handedBack = true;
        } break;
        case 14: if (between(0, 2) == 0) h.sameAgain(); handedBack = true; break;
        case 15: case 16: {
            const Trader& who = data.market.traders[static_cast<size_t>(between(0, static_cast<int>(data.market.traders.size()) - 1))];
            const std::string item = who.sells[static_cast<size_t>(between(0, static_cast<int>(who.sells.size()) - 1))].item;
            const Deal d = t.buy(who.id, item, between(-1, 9));
            bill({{item, d.count}}, 1, 1.0), worth({{item, d.count}}, 1.0);
            paid = d.money;
            break;
        }
        case 17: case 18: {
            const Trader& who = data.market.traders[static_cast<size_t>(between(0, static_cast<int>(data.market.traders.size()) - 1))];
            const std::string item = kind();
            const Deal d = t.sell(who.id, item, between(-1, 70));
            bill({{item, d.count}}, 1, -1.0), worth({{item, d.count}}, -1.0);
            paid = -d.money;
            break;
        }
        case 19: {
            if (t.contracts().empty()) break;
            const Contract c = *data.market.contract(t.contracts()[static_cast<size_t>(between(0, static_cast<int>(t.contracts().size()) - 1))]);
            if (between(0, 2) == 0)
                for (const Amount& a : c.wants) bill({{a.item, h.add(a.item, a.count)}}, 1, 1.0);
            if (!t.deliver(c.id)) break;
            bill(c.wants, 1, -1.0), bill(c.gives, 1, 1.0), worth(c.gives, 1.0);
            paid = -c.money;
            break;
        }
        case 20: {
            const Recipe& r = data.market.recipes[static_cast<size_t>(between(0, static_cast<int>(data.market.recipes.size()) - 1))];
            const int times = between(1, 3);
            for (const Amount& a : r.cost) bill({{a.item, h.add(a.item, a.count * between(0, times))}}, 1, 1.0);
            if (!t.build(r.id, times)) break;
            bill(r.cost, times, -1.0), bill({r.makes}, times, 1.0), worth({r.makes}, times);
            paid = r.money * times;
            break;
        }
        case 21: { // raise a gun, wherever it lies
            if (!t.hasTable()) {
                bill({}, 1, 1.0);
                for (const Amount& a : data.market.gunLevels.table.parts) bill({{a.item, h.add(a.item, a.count)}}, 1, 1.0);
                if (t.buyTable()) bill(data.market.gunLevels.table.parts, 1, -1.0), paid = data.market.gunLevels.table.money;
                break;
            }
            const Slot s = spot();
            const Stack gun = h.at(s);
            if (gun.empty() || weaponOf(gun.item) < 0 || gun.level >= kMostLevel) break;
            const GunLevels::Cost& c = data.market.gunLevels.cost(weaponOf(gun.item), gun.level + 1);
            for (const Amount& a : c.parts) bill({{a.item, h.add(a.item, a.count)}}, 1, 1.0);
            if (!t.raise(h.store(s.where)->slots[static_cast<size_t>(s.index)])) break;
            bill(c.parts, 1, -1.0);
            want.add("level " + gun.item, 1);
            paid = c.money;
            break;
        }
        case 22: {
            const std::string& item = kind();
            const int n = between(1, 5), got = h.add(item, n);
            bill({{item, got}}, 1, 1.0), worth({{item, got}}, 1.0);
            if (data.items.rules.storageSlots == 0) CHECK(got == n);
            break;
        }
        case 23: // stopped and started again
            REQUIRE(game->save());
            start();
            break;
        }
        Tally now = atHome(game->home);
        REQUIRE(game->town.money() == money - paid);
        if (handedBack) { // only those may go or come, and nothing else with them
            for (Tally* t2 : {&now, &want}) {
                const Tally free = t2->only("free ");
                for (const auto& [key, v] : free.n) {
                    const std::string item = key.substr(5);
                    t2->add(key, -v), t2->add("#" + item, -v);
                    if (data.items.find(item)->kind == ItemKind::Gun) t2->add("level " + item, -v);
                }
            }
        }
        for (Tally* t2 : {&now, &want}) std::erase_if(t2->n, [](const auto& e) { return e.first.starts_with("own "); }); // at home it means nothing
        same(now, want);
    }

    // --- In a raid ---
    Ground& f() { return *fields[at]; }
    RaidGame& raid() { return f().raid; }
    Slot place() {
        static constexpr Where kPlaces[]{Where::Kit, Where::Kit, Where::Pack, Where::Pack, Where::Pouch, Where::Case};
        const Where w = kPlaces[between(0, open >= 0 ? 5 : 4)];
        if (w == Where::Kit && between(0, 1)) return {w, between(0, 1)};
        const Store* s = raid().loot().store(w, open);
        return {w, between(-1, s ? static_cast<int>(s->slots.size()) : 1)};
    }
    void stand(const vec3& feet) {
        raid().sim().motor().teleport(feet + vec3(0, 0.05f, 0));
        open = -1;
    }
    void raidStep() {
        ++done;
        Loot& loot = raid().loot();
        Sim& sim = raid().sim();
        const size_t cases = loot.cases().size();
        Tally want = inRaid(raid());
        PlayerInput in;
        RaidUse use;
        use.looking = open;
        int steps = 1;
        const int what = between(0, 27);
        INFO("in a raid, step ", done, ", doing ", what);
        switch (what) {
        case 0: case 1: case 2: case 3: case 4: case 5: loot.move(place(), place(), between(-1, 70), open); break;
        case 6: { // the two guns change places
            loot.move({Where::Kit, 0}, {Where::Kit, 1}, 1, open);
            break;
        }
        case 7: case 8: { const Where to[]{Where::Kit, Where::Pack, Where::Pouch, Where::Case}; loot.moveAny(place(), to[between(0, open >= 0 ? 3 : 2)], between(0, 70), open); break; }
        case 9: case 10: loot.drop(place(), between(0, 70), open); break;
        case 11: case 12: case 13: // pick something up
            if (loot.ground().empty()) break;
            {
                const vec3 item = loot.position(loot.ground()[static_cast<size_t>(between(0, static_cast<int>(loot.ground().size()) - 1))]);
                stand(item + vec3(0, 0, 0.8f));
                sim.setLook(0.0f, -1.0f);
                raid().step({}, {}, kDt), f().physics.step(kDt);
                sim.fx.clear();
                use.pressed = true, use.looking = -1;
            }
            break;
        case 14: case 15: in.fireHeld = in.firePressed = true, steps = between(1, 40); break;
        case 16: in.selectWeapon = sim.guns().onKey(between(0, 2)), steps = between(1, 60); break;
        case 17: in.cycleWeapon = between(0, 1) ? 1 : -1, steps = between(1, 60); break;
        case 18: in.reloadPressed = true, steps = between(1, 200); break;
        case 19: raid().hurt(static_cast<float>(between(1, 9)), {0, 3, -60}); break;
        case 20: in.healPressed = true, steps = between(1, 60); break;
        case 21: sim.motor().setStamina(10.0f), in.stimPressed = true, steps = between(1, 120); break;
        case 22: sim.gadgetInput.select = between(0, 2), sim.gadgetInput.held = true, steps = between(1, 30); break;
        case 23: { // to a case, and into it
            open = -1;
            if (cases == 0) break;
            const int i = between(0, static_cast<int>(cases) - 1);
            const Loot::Case& c = loot.cases()[static_cast<size_t>(i)];
            stand(c.spot.position + glm::angleAxis(c.spot.yaw, math::kUp) * vec3(0, 0, -1.4f));
            sim.setLook(c.spot.yaw + math::kPi, -0.5f);
            raid().step({}, {}, kDt), f().physics.step(kDt);
            want = inRaid(raid());
            use.pressed = true, use.looking = -1;
            steps = between(1, 90);
            open = i;
            break;
        }
        case 24: { // a part in the field
            static const char* kParts[]{"halyard_magazine_long", "halyard_magazine_long_1", "halyard_sight_magnified", "", "bodkin_magazine_long"};
            sim.fitPart(between(0, 2) ? between(0, 2) : kOtherGun, between(0, 1) ? GunSlot::Magazine : GunSlot::Sight, kParts[between(0, 4)]);
            steps = between(1, 400);
            break;
        }
        case 25: { // stopped, and gone on with after a new start
            open = -1;
            game->keep(raid());
            REQUIRE(game->save());
            Json was = game->profile.raid;
            start();
            REQUIRE(game->out());
            at = 1 - at;
            std::string error;
            REQUIRE_MESSAGE(game->resume(raid(), &error), error);
            Json is = raid().checkpoint();
            REQUIRE(is["carried"] == was["carried"]);
            REQUIRE(is["raid"] == was["raid"]);
            for (Json* j : {&is, &was})
                for (Json& lies : (*j)["parts"]["loot"]["ground"]) lies.erase("at"), lies.erase("turn"); // to the last digit it is not
            REQUIRE(is["parts"]["loot"] == was["parts"]["loot"]);
            for (int g = 0; g < kWeaponCount; ++g) // a gun put away is empty when it is taken up again
                if (!raid().sim().guns().has(g)) was["parts"]["game"]["ammo"][static_cast<size_t>(g)] = is["parts"]["game"]["ammo"][static_cast<size_t>(g)] = 0;
            for (const char* key : {"ammo", "gun", "pair", "health"}) REQUIRE(is["parts"]["game"][key] == was["parts"]["game"][key]);
            use = {};
            break;
        }
        case 26: { // somebody left something
            const std::string& item = kind();
            const wl::ItemDef& d = *data.items.find(item);
            Stack s{.item = item, .count = between(1, d.stack)};
            if (d.kind == ItemKind::Gun) s.level = between(1, 4);
            want.add(s);
            loot.place(s, sim.motor().feet() + vec3(0.5f, 0.5f, 0.5f));
            break;
        }
        case 27: { // a machine comes apart
            const auto& all = sim.robots();
            Robot& r = *all[static_cast<size_t>(between(0, static_cast<int>(all.size()) - 1))];
            if (between(0, 3) == 0)
                for (int i = 0; i < 400 && !r.dead(); ++i) r.hit(sim.context(), kNullEntity, 0, 1000.0f, 1.0f, r.position() + vec3(0, 0.6f, 0), {1, 0, 0});
            break;
        }
        default: break;
        }
        if (use.looking >= 0 && !raid().loot().nearCase(use.looking)) open = use.looking = -1;
        for (int i = 0; i < steps && raid().running(); ++i) {
            raid().step(in, use, kDt);
            f().physics.step(kDt);
            use.pressed = in.firePressed = in.reloadPressed = in.healPressed = in.stimPressed = false;
            in.selectWeapon = -1, in.cycleWeapon = 0;
            if (i == steps / 2) raid().sim().gadgetInput.held = false;
            for (const FxEvent& e : raid().sim().fx) {
                if (e.type == Fx::MuzzleFlash) want.add("#" + data.items.ammoFor(weaponItem(e.value))->id, -1);
                if (e.type == Fx::BandageStart) want.add(e.value ? "#stim" : "#bandage", -1);
                static const char* kGadgets[]{"#decoy_bell", "#fog_pot", "#limpet_charge"};
                if (e.type == Fx::GadgetThrow) want.add(kGadgets[e.value], -1);
                if (e.type == Fx::LimpetPlace) want.add(kGadgets[2], -1);
                if (e.type == Fx::PlayerHit && e.value != kVestNone) {} // seen in the wear below
            }
            raid().sim().fx.clear();
            raid().sim().marks.clear();
            raid().loot().events.clear();
        }
        raid().events.clear();
        for (size_t i = cases; i < raid().loot().cases().size(); ++i)
            for (const Stack& s : raid().loot().cases()[i].holds.slots) want.add(s);
        const Tally now = inRaid(raid());
        same(now.only("#"), want.only("#"));
        same(now.only("level "), want.only("level "));
        // What is used up is somebody's; nothing else changes hands, and a vest is never mended on the way.
        for (const char* mark : {"own ", "free "})
            for (const auto& [key, v] : now.only(mark).n) REQUIRE_MESSAGE(v <= want.n[key] + 1.0e-6, key);
        if (what < 14) same(now.only("own "), want.only("own ")), same(now.only("free "), want.only("free "));
        for (const auto& [key, v] : want.only("worn ").n) REQUIRE_MESSAGE(now.only("worn ").n[key] >= v - 0.02, key);
        guns();
    }
    // What you shoot with is what is in the two places.
    void guns() {
        raid().step({}, {}, kDt);
        f().physics.step(kDt);
        const GunRack& rack = raid().sim().guns();
        const Pack& pack = raid().loot().pack;
        std::map<std::string, int> in;
        for (int k = 0; k < 2; ++k) {
            const Stack& s = pack.kit.slots[static_cast<size_t>(Pack::kGuns + k)];
            const int g = rack.onKey(k);
            REQUIRE((g >= 0) == !s.empty());
            if (g < 0) continue;
            REQUIRE(rack.kind(g) == weaponOf(s.item));
            REQUIRE(raid().sim().loadout().level(g) == s.level);
            size_t on = 0;
            for (const GunSlot slot : {GunSlot::Barrel, GunSlot::Magazine, GunSlot::Sight, GunSlot::Stock})
                if (const GunMod* m = raid().sim().loadout().fitted(g, slot)) {
                    ++on;
                    REQUIRE(std::find(s.mods.begin(), s.mods.end(), m->id) != s.mods.end());
                }
            REQUIRE(on == s.mods.size());
            REQUIRE(rack.ammo(g) >= 0);
            in[data.items.ammoFor(s.item)->id] += rack.ammo(g);
        }
        for (const auto& [rounds, n] : in) REQUIRE(n <= pack.count(rounds));
        if (!rack.bare() && !rack.swapping()) {
            REQUIRE(rack.has(rack.current()));
            REQUIRE(rack.ammo() <= rack.weapon().magazine);
            REQUIRE(rack.reserve(rack.current()) + rack.ammo() <= pack.count(data.items.ammoFor(weaponItem(rack.current()))->id));
        }
        raid().sim().fx.clear();
    }

    void aRaid(int steps) {
        game->profile.difficulty = static_cast<Difficulty>(between(0, 2));
        INFO("difficulty ", static_cast<int>(game->profile.difficulty));
        const Tally stays = [&] { Tally t; for (const Stack& s : game->home.storage.slots) t.add(s); return t; }();
        Tally had = atHome(game->home), lay;
        if (game->profile.pack) lay.add(game->profile.pack->things);
        const Pack ready = game->ready();
        game->goOut(raid());
        REQUIRE(game->save());
        open = -1;
        // Never both here and there.
        Tally took;
        took.add(ready.all());
        Tally now;
        now.add(raid().loot().pack.all());
        same(now.only("#"), took.only("#"));
        if (between(0, 5) == 0) { // it can't be gone on with: all of it back, and the lost pack where it was
            game->callOff();
            Tally back = atHome(game->home), then;
            for (const auto& [key, v] : took.only("free ").n) took.add("#" + key.substr(5), -v), took.add(key, -v);
            if (game->profile.pack) then.add(game->profile.pack->things);
            same(then, lay);
            for (const char* key : {"#", "worn "}) {
                Tally want = stays.only(key);
                want.add(took.only(key));
                same(back.only(key), want);
            }
            return;
        }
        for (int i = 0; i < steps && raid().running(); ++i) {
            raidStep();
            if (raid().raid()->lostPack() && between(0, 30) == 0) {
                const Tally all = inRaid(raid());
                const size_t cases = raid().loot().cases().size();
                stand(raid().raid()->lostPack()->at);
                raid().step({}, {.pressed = true}, kDt), f().physics.step(kDt);
                if (raid().loot().cases().size() == cases) same(inRaid(raid()), all);
                raid().sim().fx.clear();
            }
        }
        // Out, down, or the sea.
        while (raid().running()) {
            Tally carried;
            carried.add(raid().loot().pack.all());
            const int how = between(0, 2);
            const Difficulty hard = game->profile.difficulty;
            const Things kept = raid().loot().pack.all();
            if (how == 0) raid().sim().motor().teleport(raid().map().exits.front().at), raid().step({}, {}, kDt);
            if (how == 1) raid().hurt(1000.0f, {0, 3, -60}), raid().step({}, {}, kDt);
            if (how == 2) raid().skipAhead(3000.0f);
            if (raid().running()) continue; // the gate is under water
            const RaidResult& r = raid().raid()->result();
            INFO("the end: ", static_cast<int>(r.how), " on ", static_cast<int>(hard));
            // Every single thing is at home, lost, or the free kit's.
            Tally home, lost;
            home.add(r.home), lost.add(r.lost);
            Tally sum = home;
            sum.add(lost);
            for (const auto& [key, v] : carried.only("free ").n) carried.add("#" + key.substr(5), -v), carried.add(key, -v);
            same(sum.only("#"), carried.only("#"));
            CHECK(sum.only("free ").n.empty());
            CHECK(sum.only("worn ").n.empty());
            if (r.how == RaidEnd::Left) CHECK(lost.n.empty());
            else if (hard == Difficulty::Calm) same(home.only("own "), carried.only("own "));
            Tally before = atHome(game->home);
            game->finish(raid());
            Tally after = atHome(game->home);
            before.add(home);
            for (const char* key : {"#", "level "}) same(after.only(key), before.only(key));
            CHECK(game->profile.pack.has_value() == (r.how != RaidEnd::Left && hard == Difficulty::Fair && !lost.n.empty()));
            if (game->profile.pack) {
                Tally lies;
                lies.add(game->profile.pack->things);
                same(lies, lost);
            }
            game->finish(raid()); // told twice
            same(atHome(game->home), after);
            REQUIRE(game->save());
            start();
            same(atHome(game->home), after);
        }
    }
};
} // namespace

TEST_CASE("hunt: a seeded player who does whatever the pages allow loses nothing and makes nothing") {
    const char* more = std::getenv("WL_HUNT"); // "200" or "17:1" (from 17, one): a longer hunt
    int from = 1, count = 3;
    if (more) {
        const std::string text = more;
        const size_t colon = text.find(':');
        from = colon == std::string::npos ? 1 : std::atoi(text.c_str());
        count = std::atoi(text.c_str() + (colon == std::string::npos ? 0 : colon + 1));
    }
    std::array<std::unique_ptr<Ground>, 2> ground{std::make_unique<Ground>(), std::make_unique<Ground>()};
    for (int seed = from; seed < from + count; ++seed) {
        INFO("seed ", seed);
        Player p(static_cast<u64>(seed), std::move(ground));
        for (int raid = 0; raid < 4; ++raid) {
            for (int i = 0; i < 150; ++i) p.homeStep();
            p.aRaid(150);
        }
        ground = std::move(p.fields);
    }
}

// --- Saves ------------------------------------------------------------------------------------

namespace {
// Two of a kind at hand, parts, a raised gun, a worn vest: one of everything a file can hold.
void outfit(Home& h) {
    for (int i = 0; i < 2; ++i) h.add("halyard", 1);
    h.add("halyard_magazine_long", 1), h.add("halyard_round", 200), h.add("bandage", 5), h.add("stim", 2), h.add("pack", 1), h.add("vest_50", 1), h.add("bolts", 30), h.add("limpet_charge", 2);
    for (Stack& s : h.storage.slots)
        if (s.item == "halyard") {
            s.level = 3;
            break;
        }
    for (const char* item : {"halyard", "halyard", "halyard_magazine_long", "pack", "vest_50", "halyard_round", "halyard_round", "bandage", "stim", "limpet_charge"})
        for (int i = 0; i < static_cast<int>(h.storage.slots.size()); ++i)
            if (h.storage.slots[static_cast<size_t>(i)].item == item) {
                h.send({Where::Storage, i}, 60);
                break;
            }
}

// One start of the game from what is on the disk.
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

// Everything the file says is yours, once each.
Tally owned(const Campaign& g) {
    Tally t = atHome(g.home);
    if (g.profile.inRaid())
        for (const char* part : {"kit", "pack", "pouch"}) t.add(g.profile.raid["carried"][part]);
    const Json* pack = g.profile.pack ? &g.profile.pack->things : g.profile.inRaid() && !g.profile.raid["raid"]["pack"].is_null() ? &g.profile.raid["raid"]["pack"]["things"] : nullptr;
    if (pack) t.add(*pack);
    return t;
}
double howMany(const Tally& t, const std::string& item) {
    const auto at = t.n.find("#" + item);
    return at == t.n.end() ? 0.0 : at->second;
}

void put(const Folder& d, const std::string& ending, const std::optional<std::string>& bytes) {
    fs::create_directories(d.dir);
    fs::remove(d.file() + ending);
    if (bytes) write(d.file() + ending, *bytes);
}
} // namespace

TEST_CASE("hunt: the game is killed at any moment of a save, and goes on from that one or the one before") {
    Folder d("killed");
    std::array<std::string, 3> save; // three in a row, each with one bolt more
    {
        Start a(d);
        REQUIRE(a.game.startNew());
        outfit(a.game.home);
        for (std::string& s : save) {
            a.game.home.add("bolts", 1);
            REQUIRE(a.game.save());
            s = bytesOf(d.file());
        }
    }
    const std::string half = save[2].substr(0, save[2].size() / 2), none;
    using Bytes = std::optional<std::string>;
    struct Moment {
        const char* what;
        Bytes file, backup, temp;
        int bolts;
    };
    // The order of a write: the file is copied to the backup, the new one is written beside it, and moved over it.
    const std::vector<Moment> all{
        {"the backup is empty", save[1], none, {}, 32},
        {"half a backup", save[1], save[1].substr(0, 100), {}, 32},
        {"before the new one", save[1], save[1], {}, 32},
        {"an empty new one", save[1], save[1], none, 32},
        {"half a new one", save[1], save[1], half, 32},
        {"before it is moved", save[1], save[1], save[2], 32},
        {"after", save[2], save[1], {}, 33},
        {"the first save of all, half written", {}, {}, half, -1},
        // The power goes: what was moved into place may be there by name only.
        {"an empty file", none, save[1], {}, 32},
        {"half a file", half, save[1], {}, 32},
        {"nothing but zeroes", std::string(save[2].size(), '\0'), save[1], {}, 32},
        {"only the backup", {}, save[1], {}, 32},
        // It was being put back from the backup.
        {"half a file put back", save[1].substr(0, 999), save[1], none, 32},
    };
    for (const Moment& m : all) {
        INFO(m.what);
        for (const char* ending : {".corrupt", ".kept"}) put(d, ending, {});
        put(d, "", m.file), put(d, ".bak", m.backup), put(d, ".tmp", m.temp);
        {
            Start b(d);
            if (m.bolts < 0) {
                CHECK(b.file == Campaign::File::None);
                CHECK(b.game.startNew());
                continue;
            }
            REQUIRE_MESSAGE(b.file == Campaign::File::Read, b.note);
            CHECK(howMany(owned(b.game), "bolts") == m.bolts);
            CHECK(howMany(owned(b.game), "halyard") == 2.0);
            b.game.home.add("bolts", 10);
            CHECK(b.game.save());
        }
        Start c(d);
        REQUIRE(c.file == Campaign::File::Read);
        CHECK(c.note.empty());
        CHECK(howMany(owned(c.game), "bolts") == m.bolts + 10);
    }
}

TEST_CASE("hunt: a value in the file is damaged, and the save before it is still good") {
    Folder d("value");
    {
        Start a(d);
        REQUIRE(a.game.startNew());
        outfit(a.game.home);
        REQUIRE(a.game.save());
        REQUIRE(a.game.save());
    }
    const std::string good = bytesOf(d.file());
    std::string bad = good;
    const size_t at = bad.find("\"count\"");
    REQUIRE(at != std::string::npos);
    bad[bad.find_first_of("123456789", at)] = '-'; // one byte, and it is still JSON or not even that
    Json j = Json::parse(good);
    SUBCASE("one byte") {}
    SUBCASE("home") { j["game"]["sections"]["home"]["raid"] = -5, bad = j.dump(); }
    SUBCASE("market") { j["game"]["sections"]["market"]["money"] = -5, bad = j.dump(); }
    SUBCASE("raid") { j["game"]["sections"]["raid"]["raids"] = "x", bad = j.dump(); }
    write(d.file(), bad);
    Start b(d);
    INFO(b.note);
    REQUIRE(b.file == Campaign::File::Read);
    CHECK_FALSE(b.note.empty()); // and it says so
    CHECK(howMany(owned(b.game), "halyard") == 2.0);
    for (int i = 0; i < 3; ++i) REQUIRE(b.game.save());
    CHECK(Start(d).file == Campaign::File::Read);
    // What was damaged is still there for whoever can mend it.
    bool kept = false;
    for (const fs::directory_entry& e : fs::directory_iterator(d.dir)) kept |= bytesOf(e.path().string()) == bad;
    CHECK(kept);
}

TEST_CASE("hunt: a new game over one that can't be read keeps all there was of the old one") {
    Folder d("over");
    {
        Start a(d);
        REQUIRE(a.game.startNew());
        outfit(a.game.home);
        REQUIRE(a.game.save());
        REQUIRE(a.game.save());
    }
    const std::string good = bytesOf(d.file());
    std::string bad;
    SUBCASE("damaged, and so is the backup") {
        bad = good.substr(0, 500);
        write(d.file() + ".bak", good.substr(0, 700));
    }
    SUBCASE("only a damaged backup") {
        fs::remove(d.file());
        bad = good.substr(0, 700);
        write(d.file() + ".bak", bad);
    }
    SUBCASE("a newer one, with a backup from this version") {
        Json j = Json::parse(good);
        for (Json* v : {&j}) (*v)["gameVersion"] = Campaign::kVersion + 1;
        if (j.contains("meta")) j["meta"]["gameVersion"] = Campaign::kVersion + 1;
        bad = j.dump();
        write(d.file(), bad);
    }
    std::vector<std::string> were;
    for (const fs::directory_entry& e : fs::directory_iterator(d.dir)) were.push_back(bytesOf(e.path().string()));
    Start b(d);
    INFO(b.note);
    REQUIRE(b.file == Campaign::File::Refused);
    CHECK_FALSE(b.game.save());
    REQUIRE(b.game.startNew());
    for (int i = 0; i < 3; ++i) REQUIRE(b.game.save());
    for (const std::string& was : were) {
        bool kept = false;
        for (const fs::directory_entry& e : fs::directory_iterator(d.dir)) kept |= bytesOf(e.path().string()) == was;
        CHECK(kept);
    }
    CHECK(Start(d).file == Campaign::File::Read);
}

namespace {
// The numbers and other things that end up in a file that was damaged, or that somebody has edited.
const std::vector<Json>& oddities() {
    static const std::vector<Json> all{nullptr, true, -1, 0, 3, 1e30, -1e30, 1e300, -1e300, 4294967297LL, -4294967295LL, i64(-9223372036854775807LL), u64(18446744073709551615ULL), "", "halyard", Json::array(), Json::object(), Json::array({1e30, 1e30, 1e30})};
    return all;
}
bool longHunt() { return std::getenv("WL_HUNT") != nullptr; }
} // namespace

TEST_CASE("hunt: a damaged checkpoint is refused or can be played, and either way everything is there") {
    Folder d("checkpoint");
    Ground f, g;
    Start a(d);
    REQUIRE(a.game.startNew());
    outfit(a.game.home);
    a.game.home.add("bolts", 5);
    a.game.profile.pack = LostPack{{2, 7, 9.3f}, toJson(Things{{{Where::Pack, 0}, {"medicine", 2}}}), 0};
    const Tally mine = owned(a.game);
    a.game.goOut(f.raid);
    f.run(1.0f);
    f.shoot(0.4f);
    f.raid.loot().drop({Where::Pack, 0}, 1, -1);
    // Something of every state: a boat that comes, a noise in the air, a machine that lies there.
    Json odd = f.raid.checkpoint();
    for (Json& e : odd["raid"]["exits"])
        if (e["name"] != odd["raid"]["exits"][0]["name"]) e["state"] = 1, e["comes"] = f.raid.raid()->seconds() + 20.0, e["goes"] = f.raid.raid()->seconds() + 60.0, e["winch"] = f.raid.raid()->seconds() + 4.0;
    const RaidProfile good = a.game.profile;
    Campaign& game = a.game;
    game.profile.raid = odd;
    {
        std::string error;
        REQUIRE_MESSAGE(g.raid.resume(game.profile, &error), error);
    }
    const Json flat = odd.flatten();
    size_t n = 0, played = 0;
    const size_t stride = longHunt() ? 1 : 211;
    for (const auto& [path, was] : flat.items())
        for (const Json& value : oddities()) {
            if (n++ % stride) continue;
            INFO(path, " = ", value.dump());
            if (longHunt()) std::ofstream(fs::temp_directory_path() / "wrackline-hunt-last") << path << " = " << value.dump() << "\n"; // for one that hangs
            RaidProfile p = good;
            p.raid = odd;
            p.raid[Json::json_pointer(path)] = value;
            std::string error;
            bool on = false;
            REQUIRE_NOTHROW(on = g.raid.resume(p, &error));
            CHECK(on == error.empty());
            CHECK(on == g.raid.running());
            if (!on) continue;
            ++played;
            for (int i = 0; i < 20 && g.raid.running(); ++i) g.step();
            if (!g.raid.running()) continue;
            const Json again = g.raid.checkpoint();
            RaidProfile q = p;
            q.raid = Json::parse(again.dump()); // a NaN is a null in a file
            REQUIRE_MESSAGE(g.raid.resume(q, &error), error);
        }
    MESSAGE((n / stride) << " tried, " << played << " could be played");
    game.profile = good;
    game.profile.raid = Json(7);
    CHECK_FALSE(game.resume(g.raid));
    same(owned(game), mine);
}

TEST_CASE("hunt: whatever value of the game's file is damaged, it is read, given up for the one before, or refused") {
    Folder d("values");
    std::string text;
    Tally mine;
    {
        Start a(d);
        REQUIRE(a.game.startNew());
        a.game.town.earn(5000);
        outfit(a.game.home);
        a.game.profile.pack = LostPack{{2, 7, 9.3f}, toJson(Things{{{Where::Pack, 0}, {"medicine", 2}}}), 0};
        REQUIRE(a.game.save());
        REQUIRE(a.game.save());
        text = bytesOf(d.file());
        mine = owned(a.game);
    }
    const Json good = Json::parse(text), flat = good.flatten();
    size_t n = 0;
    const size_t stride = longHunt() ? 1 : 97;
    const auto open = [&] {
        put(d, ".bak", text);
        std::unique_ptr<Start> b;
        REQUIRE_NOTHROW(b = std::make_unique<Start>(d));
        CHECK(b->file != Campaign::File::None);
        if (b->file != Campaign::File::Read) return;
        // What the town and the pages do with it.
        REQUIRE_NOTHROW(b->game.where());
        const Tally all = owned(b->game);
        b->game.home.send({Where::Storage, 0}, 1);
        b->game.home.sameAgain();
        b->game.town.sell(shipped().market.traders.front().id, "bolts", 1);
        REQUIRE(b->game.save());
        CHECK(Start(d).file == Campaign::File::Read);
    };
    for (const auto& [path, was] : flat.items())
        for (const Json& value : oddities()) {
            if (n++ % stride) continue;
            INFO(path, " = ", value.dump());
            Json j = good;
            j[Json::json_pointer(path)] = value;
            write(d.file(), j.dump());
            open();
        }
    Dice dice(5, "bytes");
    for (int i = 0; i < (longHunt() ? 4000 : 60); ++i) {
        std::string bad = text;
        const int at = dice.between(0, static_cast<int>(text.size()) - 1), how = dice.between(0, 2);
        INFO("byte ", at, ", ", how);
        if (how == 0) bad[static_cast<size_t>(at)] = static_cast<char>(bad[static_cast<size_t>(at)] ^ (1 << dice.between(0, 7)));
        if (how == 1) bad.resize(static_cast<size_t>(at));
        if (how == 2) bad.erase(static_cast<size_t>(at), static_cast<size_t>(dice.between(1, 40)));
        write(d.file(), bad);
        open();
    }
}

TEST_CASE("hunt: stopped while the skip is called, comes, waits and goes") {
    Folder d("boat");
    auto ground = std::array{std::make_unique<Ground>(), std::make_unique<Ground>()};
    size_t at = 0;
    std::unique_ptr<Start> a = std::make_unique<Start>(d);
    REQUIRE(a->game.startNew());
    outfit(a->game.home);
    a->game.goOut(ground[at]->raid);
    const auto again = [&] { // quit, and "Go on"
        a->game.keep(ground[at]->raid);
        REQUIRE(a->game.save());
        a = std::make_unique<Start>(d);
        at = 1 - at;
        std::string error;
        REQUIRE_MESSAGE(a->game.resume(ground[at]->raid, &error), error);
    };
    const auto raid = [&]() -> RaidGame& { return ground[at]->raid; };
    size_t exit = 0;
    for (size_t i = 0; i < raid().map().exits.size(); ++i)
        if (raid().map().exits[i].kind == ExitKind::Skip) exit = i;
    REQUIRE(exit > 0);
    const ExitPlace place = raid().map().exits[exit];
    raid().skipAhead(static_cast<float>(raid().raid()->window(exit).from) + 1.0f);
    ground[at]->step();
    again();
    raid().sim().motor().teleport(raid().raid()->afloat(place.at) + vec3(0, 0.05f, 0));
    raid().step({}, {.pressed = true}, kDt);
    REQUIRE(raid().raid()->exit(exit).state == Raid::ExitState::Coming);
    raid().sim().motor().teleport(raid().map().exits.front().at + vec3(0, 0.5f, -12));
    std::array<double, 4> seen{}; // seconds in each state
    for (int i = 0; i < 400 && raid().raid()->exit(exit).state != Raid::ExitState::Used; ++i) {
        const auto state = raid().raid()->exit(exit).state;
        seen[static_cast<size_t>(state)] += 0.5;
        ground[at]->run(0.5f);
        raid().sim().setHealth(100.0f);
        REQUIRE(raid().running());
        again();
    }
    const RaidTimes& t = raid().raid()->times();
    CHECK(seen[1] == doctest::Approx(t.skipWait).epsilon(0.05));
    CHECK(seen[2] == doctest::Approx(t.skipStays).epsilon(0.05));
    CHECK(raid().raid()->exit(exit).state == Raid::ExitState::Used);
}
