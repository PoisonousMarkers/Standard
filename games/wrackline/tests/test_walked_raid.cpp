// The raid nobody plays, on the real map: the market simulation rests on it.
#include "RaidGame.h"
#include "TownFiles.h"
#include "WalkedRaid.h"
#include "assets/Assets.h"
#include <set>

using namespace wl;

namespace {
struct Flats {
    TownFiles files = shippedTown();
    RaidRules rules;
    MovementTuning move;
    std::shared_ptr<const FlatsLand> land;
    std::unique_ptr<WalkedMap> map;
    FightTable fights;
    Flats() {
        assets::setRoot(std::string(WL_DATA_DIR) + "/../");
        std::string error;
        REQUIRE_MESSAGE(parseRaidRules(rules, dataText("raid.json"), &error), error);
        land = FlatsLand::load();
        map = std::make_unique<WalkedMap>(files.items, rules, move, land, [this](const std::string& item) { return static_cast<double>(files.data.worthOf(item)); }, 40);
    }
    WalkedInput input(u64 seed, const Walker& who, Pack pack) const {
        WalkedInput in;
        in.pack = std::move(pack);
        in.seed = seed;
        in.who = who;
        in.worth = [this](const std::string& item) { return static_cast<double>(files.data.worthOf(item)); };
        return in;
    }
};
Flats& flats() {
    static Flats f;
    return f;
}
Walker someone(u64 seed) {
    Walker w = seed % 3 == 0 ? Walker::slow() : seed % 3 == 1 ? Walker::usual() : Walker::good();
    w.greed = std::array{0.1f, 0.5f, 0.95f}[seed / 3 % 3];
    w.raids = static_cast<int>(seed % 15);
    return w;
}
} // namespace

TEST_CASE("walked raid: the map is the game's own") {
    const WalkedMap& m = *flats().map;
    CHECK(m.sites.size() == 8);
    CHECK(m.map.exits.size() == m.times.exits.size());
    CHECK(m.robots.size() == flats().land->field().posts.size());
    size_t boxes = 0;
    for (const Loot::Site& s : m.lootSites) boxes += s.places.size();
    CHECK(static_cast<size_t>(std::count_if(m.places.begin(), m.places.end(), [](const WalkedMap::Place& p) { return !p.piece.empty(); })) == boxes);
    for (const WalkedMap::Place& p : m.places) CHECK((p.worth > 0.0 || p.there == 0.0 || p.label == "ledger_page")); // the pages are not sold
    // The lower a site, the later it falls dry and the sooner it floods.
    for (const WalkedMap::Site& a : m.sites)
        for (const WalkedMap::Site& b : m.sites)
            if (!a.land && !b.land && a.at.y < b.at.y) CHECK((a.dryFrom >= b.dryFrom && a.floods <= b.floods));
}

TEST_CASE("walked raid: the same seed gives the same raid, whatever was played before") {
    Flats& f = flats();
    WalkedRaid one(*f.map, f.fights), two(*f.map, f.fights);
    for (u64 seed = 1; seed <= 20; ++seed) {
        const auto in = [&](u64 s) { return f.input(s, someone(s), RaidGame::freeKit(f.files.items)); };
        const WalkedHaul a = one.play(in(seed));
        two.play(in(seed + 1000));
        const WalkedHaul b = two.play(in(seed));
        CHECK(a.things == b.things);
        CHECK(a.exit == b.exit);
        CHECK(a.seconds == b.seconds);
        CHECK(a.finds.size() == b.finds.size());
    }
}

TEST_CASE("walked raid: what comes home was there, fits the pack and is out before the last boat") {
    Flats& f = flats();
    const LootData& items = f.files.items;
    WalkedRaid walk(*f.map, f.fights);
    const Pack own = RaidGame::ownKit(items, RaidGame::firstHome(items)), free = RaidGame::freeKit(items);
    int home = 0;
    for (u64 seed = 1; seed <= 150; ++seed) {
        CAPTURE(seed);
        const Pack& pack = seed % 2 ? own : free;
        const WalkedHaul h = walk.play(f.input(seed, someone(seed), pack));
        CHECK(h.home == (h.how == RaidEnd::Left));
        CHECK(h.home == !h.exit.empty());
        CHECK(h.seconds <= static_cast<double>(f.rules.times.length));
        if (h.home) {
            ++home;
            const auto e = std::find_if(f.map->times.exits.begin(), f.map->times.exits.end(), [&](const Forecast::Exit& x) { return x.name == h.exit; });
            REQUIRE(e != f.map->times.exits.end());
            CHECK(h.seconds >= e->from);
            if (e->kind == ExitKind::Boat) CHECK(h.seconds <= static_cast<double>(f.rules.times.boatTo) + 3.0);
            if (e->kind == ExitKind::Gate) CHECK(h.seconds <= e->to + 3.0);
        }

        // Only what is known, and no more of it than turned up or was brought.
        std::map<std::string, int> turned, came;
        for (const WalkedFind& x : h.finds) {
            REQUIRE(items.find(x.what.item));
            CHECK(x.carried <= x.what.count);
            CHECK(x.home <= x.carried);
            turned[x.what.item] += x.what.count;
        }
        float kg = 0.0f;
        int slots = 0;
        for (const Thing& t : h.things) {
            came[t.stack.item] += t.stack.found();
            CHECK(t.stack.free == 0);
            if (!h.home) CHECK(t.slot.where == Where::Pouch);
            if (t.slot.where == Where::Pack) kg += kgOf(items, t.stack), ++slots;
        }
        for (const auto& [item, n] : came) CHECK(n <= turned[item]);
        CHECK(kg <= pack.carries + 0.01f);
        CHECK(slots <= static_cast<int>(pack.bag.slots.size()));

        // Every box stands where the map has one, and every wreck is a machine of the map.
        for (const WalkedFind& x : h.finds) {
            if (x.from == WalkedFind::From::Wreck) CHECK(items.machines.count(x.robot) == 1);
            if (x.from == WalkedFind::From::Lying) CHECK(std::any_of(f.map->places.begin(), f.map->places.end(), [&](const WalkedMap::Place& p) { return p.piece.empty() && p.label == x.what.item; }));
        }
        CHECK(h.machines <= static_cast<int>(f.map->robots.size()));
        if (h.home) CHECK_FALSE(h.lost);
    }
    CHECK(home > 60);
    CHECK(home < 140);
}

TEST_CASE("walked raid: a pack that was lost lies there for the next raid") {
    Flats& f = flats();
    WalkedRaid walk(*f.map, f.fights);
    const Pack own = RaidGame::ownKit(f.files.items, RaidGame::firstHome(f.files.items));
    int lost = 0, back = 0;
    for (u64 seed = 1; seed <= 60 && lost < 8; ++seed) {
        const WalkedHaul h = walk.play(f.input(seed, Walker::slow(), own));
        if (h.home) continue;
        REQUIRE(h.lost);
        ++lost;
        CHECK(h.lost->at.z <= 0.0f); // toward the bank
        WalkedInput next = f.input(seed + 500, Walker::good(), RaidGame::freeKit(f.files.items));
        next.lost = h.lost;
        const WalkedHaul n = walk.play(std::move(next));
        if (n.fetched && n.home) back += std::any_of(n.things.begin(), n.things.end(), [](const Thing& t) { return t.stack.item == "halyard"; }) ? 1 : 0;
    }
    CHECK(lost == 8);
    CHECK(back > 2);
}

TEST_CASE("walked raid: better hands and a higher level make a fight shorter and cheaper") {
    FightTable t;
    for (const char* robot : {"lark", "picker", "drover", "locker", "bulwark", "gantry"}) {
        const FightOdds usual = t.of(robot, "halyard", FightTable::kUsual), slow = t.of(robot, "halyard", FightTable::kSlow), good = t.of(robot, "halyard", FightTable::kGood), high = t.of(robot, "halyard", FightTable::kUsual, 4);
        CHECK(usual.rounds > 0.0f);
        CHECK(slow.damage >= usual.damage);
        CHECK(slow.wins <= usual.wins);
        CHECK(good.damage <= usual.damage);
        CHECK(good.wins >= usual.wins);
        CHECK(high.seconds < usual.seconds);
        CHECK(high.wins >= usual.wins);
    }
}

TEST_CASE("walked raid: fights can be measured elsewhere") {
    FightTable t;
    std::string error;
    REQUIRE_MESSAGE(t.parse(R"({"fights": [{"robot": "drover", "gun": "halyard", "seconds": 10, "damage": 5, "rounds": 20, "wins": 0.5},
                                           {"robot": "lark", "tier": 1, "skill": "good", "seconds": 1, "damage": 2, "rounds": 3, "wins": 1}]})", &error), error);
    CHECK(t.of("drover", "halyard", FightTable::kUsual).wins == doctest::Approx(0.5f));
    CHECK(t.of("drover", "halyard", FightTable::kGood).wins > 0.7f); // worked out from the usual one's
    CHECK(t.of("drover", "halyard", FightTable::kSlow).wins < 0.4f);
    CHECK(t.of("drover", "sprat", FightTable::kUsual).wins > 0.8f); // still the table's
    CHECK(t.of("lark", "gaff", FightTable::kGood).rounds == doctest::Approx(3.0f));
    CHECK_FALSE(t.parse(R"({"fights": [{"robot": "drover", "gun": "halyard", "seconds": 10, "damage": 5, "rounds": 20, "wins": 5}]})", &error));
    CHECK(t.measured() == 2);
    // What wrackline_fight_sim --csv writes, whatever the order of its columns.
    REQUIRE_MESSAGE(t.parse("way,skill,gun,level,robots,died,seconds_any_end,rounds,damage_taken\n"
                            "fights,usual,HALYARD,1,drover,0.250,11.00,31.0,12.0\n"
                            "fights,usual,HALYARD,1,drover+lark,0.500,20.00,60.0,40.0\n"
                            "still,usual,-,1,drover,1.000,9.00,0.0,100.0\n", &error), error);
    CHECK(t.measured() == 1);
    CHECK(t.of("drover", "halyard", FightTable::kUsual).wins == doctest::Approx(0.75f));
    CHECK(t.of("drover", "halyard", FightTable::kUsual).rounds == doctest::Approx(31.0f));
    CHECK_FALSE(t.parse("a table,without\nthe,columns\n", &error));
}
