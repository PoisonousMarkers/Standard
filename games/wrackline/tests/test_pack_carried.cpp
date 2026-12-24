// The real pack in a real raid: getting out, going down on each setting, fetching a lost pack, hatch keys and
// going on where you stopped. The raid's own rules, clock, exits and saving; only the sea is its stand-in.
#include "Home.h"
#include "LootFiles.h"
#include "PackCarried.h"
#include "RaidGround.h"
#include "RaidSave.h"
#include <map>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
Stack gun(const std::string& item, std::vector<std::string> mods, int rounds) {
    Stack s{item, 1};
    s.mods = std::move(mods);
    s.rounds = rounds;
    return s;
}

// Someone at home with a gun, and one raid after another.
struct Life {
    LootData data = shippedLoot();
    Home home{data};
    Pack pack; // on you
    PackCarried carried{pack, data};
    RaidRules rules;
    RaidMap map = RaidGround().map();
    std::unique_ptr<StandInTide> tide;
    std::unique_ptr<Raid> raid;
    std::optional<LostPack> lying;
    vec3 stand{0.0f, 5.0f, -10.0f};
    bool alive = true;

    Life() {
        home.giveBack(gun("halyard", {"halyard_barrel_long", "halyard_sight_open"}, 28));
        home.add("halyard_round", 90);
        home.add("bandage", 3);
        home.add("pack", 1);
        home.add("hatch_key", 1);
        while (!home.storage.empty()) {
            bool moved = false;
            for (int i = 0; i < static_cast<int>(home.storage.slots.size()) && !moved; ++i) moved = home.send({Where::Storage, i}, 999) > 0;
            REQUIRE(moved);
        }
    }
    void begin(Difficulty d = Difficulty::Fair) {
        pack = home.setOut();
        tide = std::make_unique<StandInTide>(rules.timesFor(d), rules.tide);
        raid = std::make_unique<Raid>(rules, d, *tide, map, carried, home.raid(), std::exchange(lying, std::nullopt));
        alive = true;
        stand = {0.0f, 5.0f, -10.0f};
    }
    void find(const std::string& item, int n) { REQUIRE(pack.bag.add(data, item, n) == n); }
    void step(bool use = false, float dt = 0.25f) { raid->step({{stand.x, std::max(stand.y, raid->water() - 1.2f), stand.z}, alive, use}, dt); }
    size_t exit(ExitKind k) const {
        for (size_t i = 0; i < map.exits.size(); ++i)
            if (map.exits[i].kind == k) return i;
        FAIL("no such exit");
        return 0;
    }
    // The end of it, as the raid scene would do it.
    void back() {
        REQUIRE(raid->ended());
        const RaidResult& r = raid->result();
        const std::optional<Things> things = carried.read(r.home);
        REQUIRE(things);
        REQUIRE(home.comeBack(raid->number(), *things));
        CHECK_FALSE(home.comeBack(raid->number(), *things));
        CHECK(pack.empty());
        lying = r.pack;
    }
    void walkOut() {
        stand = map.exits[exit(ExitKind::Gate)].at;
        step();
        REQUIRE(raid->ended());
        CHECK(raid->result().how == RaidEnd::Left);
    }
    void goDown() {
        alive = false;
        step();
        REQUIRE(raid->ended());
        CHECK(raid->result().how == RaidEnd::Down);
    }
    int owned(const std::string& item) const {
        int n = home.count(item);
        for (const Thing& t : home.pack.all()) n += t.stack.item == item ? t.stack.count - t.stack.free : 0;
        for (const Stack& s : home.storage.slots) n += s.item == item && !s.mods.empty();
        return n;
    }
};
const Stack kGun = gun("halyard", {"halyard_barrel_long", "halyard_sight_open"}, 28);
} // namespace

TEST_CASE("carried: out through the gate, everything comes home") {
    Life l;
    l.begin();
    l.find("gun_coil", 2);
    CHECK(l.carried.useUp("halyard_round"));
    CHECK_FALSE(l.carried.useUp("no_such_thing"));
    l.walkOut();
    CHECK(l.raid->result().lost.empty());
    CHECK_FALSE(l.raid->result().pack);
    l.back();
    CHECK(l.owned("gun_coil") == 2);
    CHECK(l.owned("halyard_round") == 89);
    CHECK(l.owned("hatch_key") == 1);
    CHECK(l.home.pack.kit.slots[0] == kGun); // ready for the next one, parts, rounds and all
    CHECK(l.home.pack.kit.count("pack") == 1);
}

TEST_CASE("carried: going down on each setting") {
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring}) {
        INFO("setting ", static_cast<int>(d));
        Life l;
        l.begin(d);
        l.find("gun_coil", 2);
        l.find("medicine", 2);
        REQUIRE(moveAny(l.data, l.pack.bag, [&] { // into the dry pouch
            for (int i = 0;; ++i)
                if (l.pack.bag.slots[static_cast<size_t>(i)].item == "medicine") return i;
        }(), l.pack.pouch, 2) == 2);
        l.goDown();
        const RaidResult r = l.raid->result();
        l.back();
        CHECK(l.owned("medicine") == 2); // the pouch, always
        CHECK(l.owned("gun_coil") == 0);
        const bool calm = d == Difficulty::Calm;
        CHECK(l.owned("halyard") == (calm ? 1 : 0));
        CHECK(l.owned("halyard_round") == (calm ? 90 : 0));
        CHECK(l.owned("pack") == (calm ? 1 : 0));
        CHECK(r.pack.has_value() == (d == Difficulty::Fair));
        const std::vector<std::string> lost = l.carried.describe(r.lost);
        CHECK(std::find(lost.begin(), lost.end(), "Gun coil x 2") != lost.end());
        CHECK((std::find(lost.begin(), lost.end(), "Halyard rifle, 2 parts") != lost.end()) == !calm);
    }
}

TEST_CASE("carried: the free kit is handed back, whatever happens") {
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Fair, Difficulty::Spring})
        for (const bool down : {false, true}) {
            Life l;
            l.home.putAway();
            const Json before = l.home.storage.save();
            l.home.freeKit();
            l.begin(d);
            CHECK(l.carried.count("bodkin_round") == l.data.rules.inFreeKit("bodkin_round"));
            if (down) l.goDown();
            else l.walkOut();
            CHECK(l.raid->result().home.empty());
            CHECK(l.raid->result().lost.empty());
            CHECK_FALSE(l.raid->result().pack); // nothing of yours to fetch
            l.back();
            CHECK(l.home.pack.empty());
            CHECK(l.home.storage.save() == before);
        }
}

TEST_CASE("carried: a lost pack is fetched with the free kit on you") {
    Life l;
    l.begin();
    l.find("gun_coil", 2);
    l.find("wheel_motor", 1);
    l.goDown();
    l.back();
    REQUIRE(l.lying);
    CHECK(l.carried.readable(l.lying->things));
    CHECK(l.owned("halyard") == 0);

    l.home.freeKit();
    l.begin();
    REQUIRE(l.raid->lostPack());
    l.stand = l.raid->lostPack()->at;
    CHECK(l.raid->prompt({l.stand, true, false}) == "Take your lost pack");
    l.step(true);
    CHECK_FALSE(l.raid->lostPack()); // all of it fits in the small pack
    CHECK(l.pack.count("halyard") == 1);
    CHECK(l.pack.kit.slots[0].item == "bodkin"); // its place was taken
    CHECK(l.pack.kit.slots[0].free == 1);
    CHECK(l.pack.count("gun_coil") == 2);
    l.walkOut();
    l.back();
    CHECK(l.owned("halyard") == 1);
    CHECK(l.owned("halyard_round") == 90);
    CHECK(l.owned("pack") == 1);
    CHECK(l.owned("small_pack") == 0);
    CHECK(l.owned("bodkin") == 0);
    bool same = false;
    for (const Stack& s : l.home.storage.slots) same |= s == kGun;
    for (const Thing& t : l.home.pack.all()) same |= t.stack == kGun;
    CHECK(same); // its parts and rounds with it
}

TEST_CASE("carried: a lost pack that is too heavy comes in parts, and what is left stays there") {
    Life l;
    l.begin();
    l.find("shell_plate", 9); // 36 kg
    l.goDown();
    l.back();
    l.home.freeKit();
    l.begin();
    l.find("copper_cable", 8); // 16 kg, and the lost pack itself takes 45
    l.stand = l.raid->lostPack()->at;
    l.step(true);
    REQUIRE(l.raid->lostPack());
    const auto lying = [&] {
        int n = 0;
        if (!l.raid->lostPack()) return n;
        const Things there = l.carried.read(l.raid->lostPack()->things).value();
        for (const Thing& t : there) n += t.stack.item == "shell_plate" ? t.stack.count : 0;
        return n;
    };
    CHECK(l.pack.bag.weight(l.data) <= 45.001f);
    CHECK(l.pack.count("shell_plate") > 0);
    CHECK(l.pack.count("shell_plate") + lying() == 9);
    const int had = l.pack.count("shell_plate");
    l.step(true); // no more fits
    CHECK(l.pack.count("shell_plate") == had);
    for (Stack& s : l.pack.bag.slots)
        if (s.item == "shell_plate") s = {}; // put down somewhere
    l.step(true);
    CHECK(l.pack.count("shell_plate") + lying() == 9 - had);
    CHECK_FALSE(l.raid->lostPack()); // now the rest did
    l.walkOut();
    l.back();
    CHECK(l.owned("shell_plate") == 9 - had);
    CHECK(l.owned("halyard") == 1);
}

TEST_CASE("carried: a hatch takes a key out of the pack") {
    Life l;
    l.begin();
    const size_t hatch = l.exit(ExitKind::Hatch);
    l.stand = l.map.exits[hatch].at;
    CHECK(l.raid->status(hatch) == "Open with your key");
    l.step(true);
    REQUIRE(l.raid->ended());
    CHECK(l.raid->result().how == RaidEnd::Left);
    l.back();
    CHECK(l.owned("hatch_key") == 0);
    CHECK(l.owned("halyard") == 1);
    l.begin();
    l.stand = l.map.exits[hatch].at;
    CHECK(l.raid->status(hatch) == "Needs a hatch key");
    l.step(true);
    CHECK_FALSE(l.raid->ended());
}

TEST_CASE("carried: going on where you stopped, and a checkpoint that can't be read") {
    Life l;
    l.begin(Difficulty::Fair);
    l.goDown();
    l.back();
    l.home.freeKit();
    l.begin(Difficulty::Fair);
    for (int i = 0; i < 400; ++i) l.step();
    l.find("gun_coil", 1);
    const Json file = Json::parse(saveCheckpoint(*l.raid, l.carried, {}).dump()); // as it comes from the disk
    const Json home = l.home.save();

    Life m; // the game was started again
    REQUIRE(m.home.load(home));
    CHECK(m.home.out());
    m.tide = std::make_unique<StandInTide>(m.rules.timesFor(Difficulty::Fair), m.rules.tide);
    m.raid = std::make_unique<Raid>(m.rules, Difficulty::Fair, *m.tide, m.map, m.carried, 0);
    std::string error;
    REQUIRE_MESSAGE(loadCheckpoint(file, *m.raid, m.carried, {}, &error), error);
    CHECK(m.pack.all() == l.pack.all());
    CHECK(m.pack.bag.slots.size() == l.pack.bag.slots.size());
    CHECK(m.raid->seconds() == l.raid->seconds());
    CHECK(m.raid->number() == m.home.raid());
    CHECK(saveCheckpoint(*m.raid, m.carried, {}) == file);
    m.stand = m.raid->lostPack()->at; // still lying there
    m.step(true);
    CHECK(m.pack.count("halyard") == 1);
    m.walkOut();
    m.back();
    CHECK(m.owned("gun_coil") == 1);
    CHECK(m.owned("halyard") == 1);

    // Damaged: nothing changes in the pack, and home gives back what you set out with.
    const Json before = m.carried.save();
    for (const Json& bad : {Json(), Json(1), Json::array(), Json::object(), Json{{"worn", 1}, {"kit", Json::array()}, {"pack", Json::array()}, {"pouch", Json::array()}}}) {
        CHECK_FALSE(m.carried.load(bad));
        CHECK(m.carried.save() == before);
    }
    Json spoiled = file;
    spoiled["carried"]["kit"][0]["slot"] = 77;
    Life n;
    REQUIRE(n.home.load(home));
    n.tide = std::make_unique<StandInTide>(n.rules.timesFor(Difficulty::Fair), n.rules.tide);
    n.raid = std::make_unique<Raid>(n.rules, Difficulty::Fair, *n.tide, n.map, n.carried, 0);
    CHECK_FALSE(loadCheckpoint(spoiled, *n.raid, n.carried, {}, &error));
    CHECK(error == "The saved raid can't be resumed: the pack can't be read");
    CHECK(n.home.callOff());
    CHECK(n.home.hasFreeKit());
}

TEST_CASE("carried: a pack over its limit is saved and loaded as it is") {
    Life l;
    l.begin();
    l.find("shell_plate", 9);
    l.pack.kit.slots[Pack::kPack] = {}; // taken off with all of it in there
    l.pack.fit(l.data);
    const Things all = l.pack.all();
    const Json file = l.carried.save();
    l.carried.clear();
    CHECK(l.pack.empty());
    CHECK(l.pack.bag.slots.size() == 4);
    REQUIRE(l.carried.load(file));
    CHECK(l.pack.all() == all);
}

TEST_CASE("carried: lists can be joined, and one that can't be read is left alone") {
    Life l;
    l.begin();
    Json a = l.carried.save().at("pack");
    const Json again = a;
    a.insert(a.end(), again.begin(), again.end());
    CHECK(l.carried.readable(a));
    CHECK(l.carried.describe(a).front().find(" x ") != std::string::npos);
    CHECK(l.carried.describe(Json::array()).empty());
    const Json before = l.carried.save();
    for (const Json& bad : {Json(), Json(3), Json{{"item", "bolts"}}, Json{{{"item", "bolts"}, {"count", 0}}}}) {
        CHECK_FALSE(l.carried.readable(bad));
        CHECK(l.carried.add(bad) == bad);
        CHECK(l.carried.describe(bad).empty());
    }
    CHECK(l.carried.save() == before);
    // An item from an older game is no reason to lose the rest.
    CHECK(l.carried.add(Json{{{"item", "old_thing"}, {"count", 1}}, {{"item", "bolts"}, {"count", 2}}}).empty());
    CHECK(l.pack.count("bolts") == 2);
}
