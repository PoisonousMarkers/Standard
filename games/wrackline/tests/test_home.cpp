// What you own at home: storage, kit, and going out and coming back.
#include "Home.h"
#include "LootFiles.h"
#include <map>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
struct Staithe {
    LootData data = shippedLoot();
    Home home{data};
    int slotOf(const std::string& item) {
        for (size_t i = 0; i < home.storage.slots.size(); ++i)
            if (home.storage.slots[i].item == item && !home.storage.slots[i].empty()) return static_cast<int>(i);
        return -1;
    }
    Slot in(const std::string& item) { return {Where::Storage, slotOf(item)}; }
    Stack kit(int i) { return home.pack.kit.slots[static_cast<size_t>(i)]; }
    // Of an item, wherever it is, on guns too.
    int owned(const std::string& item) {
        int n = 0;
        Things all = home.pack.all();
        for (const Stack& s : home.storage.slots) all.push_back({{}, s});
        for (const Thing& t : all) {
            if (t.stack.item == item) n += t.stack.count - t.stack.free;
            for (const std::string& m : t.stack.mods) n += m == item;
            if (const auto* a = data.ammoFor(t.stack.item); a && a->id == item) n += t.stack.rounds;
        }
        return n;
    }
};
} // namespace

TEST_CASE("home: traders and workshops see plain things in the storage") {
    Staithe s;
    CHECK(s.home.room("bolts", 5000) == 5000); // no limit
    CHECK(s.home.add("bolts", 57) == 57);
    CHECK(s.home.count("bolts") == 57);
    CHECK_FALSE(s.home.take("bolts", 58));
    CHECK(s.home.count("bolts") == 57);
    CHECK(s.home.take("bolts", 50));
    CHECK(s.home.count("bolts") == 7);
    CHECK(s.home.add("no_such_thing", 3) == 0);
    CHECK_FALSE(s.home.take("no_such_thing", 1));
    CHECK(s.home.room("no_such_thing", 1) == 0);
    CHECK(s.home.add("bolts", -4) == 0);
    CHECK_FALSE(s.home.take("bolts", -4));
}

TEST_CASE("home: a gun with parts on it is not sold by accident, and its rounds stay") {
    Staithe s;
    s.home.add("halyard", 1);
    s.home.add("halyard_sight_open", 1);
    REQUIRE(s.home.move(s.in("halyard_sight_open"), s.in("halyard"), 1) == 1);
    CHECK(s.home.count("halyard") == 0);
    CHECK_FALSE(s.home.take("halyard", 1));
    const Stack gun = s.home.takeSlot(s.slotOf("halyard"), 1);
    CHECK(gun.mods == std::vector<std::string>{"halyard_sight_open"});
    s.home.giveBack(gun);
    s.home.strip(s.in("halyard"));
    CHECK(s.home.count("halyard") == 1);
    CHECK(s.home.count("halyard_sight_open") == 1);

    s.home.storage.slots[static_cast<size_t>(s.slotOf("halyard"))].rounds = 20;
    CHECK(s.home.take("halyard", 1));
    CHECK(s.home.count("halyard_round") == 20);
}

TEST_CASE("home: out and back") {
    Staithe s;
    s.home.add("halyard", 1);
    s.home.add("halyard_round", 90);
    s.home.add("small_pack", 1);
    CHECK(s.home.send(s.in("halyard"), 1) == 1);
    CHECK(s.home.send(s.in("small_pack"), 1) == 1);
    CHECK(s.kit(Pack::kGuns).item == "halyard");
    CHECK(s.kit(Pack::kPack).item == "small_pack");
    s.home.moveAny(s.in("halyard_round"), Where::Pack, 40);

    Pack out = s.home.setOut();
    CHECK(s.home.out());
    CHECK(s.home.pack.empty());
    CHECK(out.count("halyard") == 1);
    CHECK(out.kit.slots[0].own == 1);
    CHECK(s.home.setOut().empty()); // once
    out.bag.add(s.data, "bolts", 5);
    out.useUp("halyard_round", 10);

    const int raid = s.home.raid();
    const Things things = out.takeHome(Keep::All);
    CHECK_FALSE(s.home.comeBack(raid + 1, things));
    CHECK(s.home.comeBack(raid, things));
    CHECK_FALSE(s.home.comeBack(raid, things)); // not twice
    CHECK(s.home.count("bolts") == 5);
    CHECK(s.owned("halyard_round") == 80);
    CHECK(s.kit(Pack::kGuns).item == "halyard"); // stays ready
    CHECK(s.kit(Pack::kGuns).own == 0);
    CHECK_FALSE(s.home.callOff());
}

TEST_CASE("home: the free kit never becomes yours") {
    Staithe s;
    s.home.freeKit();
    CHECK(s.home.hasFreeKit());
    CHECK(s.home.pack.count("bodkin") == 1);
    CHECK(s.home.pack.count("gaff") == 1); // the simplest rifle
    CHECK(s.home.pack.count("bodkin_round") == s.data.rules.inFreeKit("bodkin_round"));
    CHECK(s.home.pack.count("bandage") == s.data.rules.inFreeKit("bandage"));
    CHECK(s.home.pack.count("small_pack") == 1);
    s.home.freeKit(); // again: still one
    CHECK(s.home.pack.count("bodkin") == 1);
    CHECK(s.owned("bodkin") == 0);
    s.home.putAway();
    CHECK(s.home.pack.empty());
    CHECK(s.home.storage.empty());
    s.home.freeKit();
    Pack out = s.home.setOut();
    CHECK(s.home.comeBack(s.home.raid(), out.takeHome(Keep::All)));
    CHECK(s.home.storage.empty());
    CHECK(s.home.pack.empty());
}

TEST_CASE("home: a limited storage, and room from upgrades") {
    Staithe s;
    s.data.rules.storageSlots = 3;
    s.home.fit();
    CHECK(s.home.storage.slots.size() == 3);
    const int room = s.home.room("shell_plate", 99);
    CHECK(s.home.add("shell_plate", 99) == room);
    CHECK(s.home.count("shell_plate") == 3 * s.data.find("shell_plate")->stack);
    CHECK(s.home.add("bolts", 1) == 0);
    s.home.moreRoom = 2;
    s.home.fit();
    CHECK(s.home.add("bolts", 99) == 20);
    // Refused from the pack: it stays there, and says why.
    s.home.pack.bag.add(s.data, "books", 2);
    CHECK(s.home.moveAny({Where::Pack, 0}, Where::Storage, 2) == 0);
    CHECK(s.home.notice == "The storage is full");
    CHECK(s.home.pack.count("books") == 2);
    CHECK(s.home.storage.slots.size() == 5);
}

TEST_CASE("home: what comes home always goes in, and over the limit nothing more does") {
    Staithe s;
    s.data.rules.storageSlots = 3;
    s.home.fit();
    s.home.add("bolts", 30);
    s.home.setOut();
    Things found;
    for (const char* id : {"books", "tools", "medicine", "gun_coil"}) found.push_back({{Where::Pack, 0}, {id, 1}});
    CHECK(s.home.comeBack(s.home.raid(), found));
    CHECK(s.home.storage.slots.size() == 7);
    CHECK(s.home.room("wheel_motor", 1) == 0);
    CHECK(s.home.take("books", 1)); // one less, but still too many: not a free slot
    CHECK(s.home.room("wheel_motor", 1) == 0);
    CHECK(s.home.add("wheel_motor", 1) == 0);
    CHECK(s.home.storage.slots.size() == 6);
    CHECK(s.home.room("medicine", 1) == 1); // onto its own kind
    for (const char* id : {"tools", "medicine", "gun_coil"}) CHECK(s.home.take(id, 1));
    CHECK(s.home.take("bolts", 10));
    CHECK(s.home.storage.slots.size() == 3);
    CHECK(s.home.room("wheel_motor", 1) == 1);
}

TEST_CASE("home: your own things take the free kit's places, and those never get into the storage") {
    Staithe s;
    for (const char* id : {"bodkin", "bodkin_barrel_long", "small_pack", "fog_pot"}) s.home.add(id, 1);
    s.home.freeKit();
    REQUIRE(s.kit(0).item == "gaff");
    REQUIRE(s.kit(1).item == "bodkin");
    // A plain one like it.
    CHECK(s.home.move(s.in("bodkin"), {Where::Kit, 1}, 1) == 1);
    CHECK(s.kit(1).free == 0);
    CHECK(s.home.count("bodkin") == 0);
    // One with a part on it.
    s.home.freeKit();
    REQUIRE(s.home.move(s.in("bodkin_barrel_long"), s.in("bodkin"), 1) == 1);
    CHECK(s.home.move(s.in("bodkin"), {Where::Kit, 1}, 1) == 1);
    CHECK(s.kit(1).mods.size() == 1);
    CHECK(s.kit(1).free == 0);
    CHECK(s.slotOf("bodkin") == -1); // the free one is not in the storage
    CHECK(s.home.send(s.in("small_pack"), 1) == 1);
    CHECK(s.kit(Pack::kPack).free == 0);
    CHECK(s.slotOf("small_pack") == -1);
    // Something else in the place of the free bandage.
    REQUIRE(s.kit(Pack::kQuick).item == "bandage");
    CHECK(s.home.move(s.in("fog_pot"), {Where::Kit, Pack::kQuick}, 1) == 1);
    CHECK(s.owned("bandage") == 0);
    // A refusal leaves the free thing where it is.
    s.home.freeKit();
    s.home.add("bolts", 1);
    CHECK(s.home.move(s.in("bolts"), {Where::Kit, 1}, 1) == 0);
    CHECK(s.kit(1) == Stack{"bodkin", 1, 0, 1});
    CHECK(s.home.notice == "That place is for a gun, not Bolts");
    // And handing one back says so.
    CHECK(s.home.send({Where::Kit, 1}, 1) == 1);
    CHECK(s.home.notice == "Handed back: it is the free kit's");
    CHECK(s.kit(1).empty());
    CHECK(s.slotOf("bodkin") >= 0); // your own, put away by the free kit before
    CHECK(s.owned("bodkin") == 1);
}

TEST_CASE("home: places that don't exist, and nothing at all") {
    Staithe s;
    s.home.add("bolts", 5);
    for (const Slot a : {Slot{Where::Case, 0}, Slot{Where::Storage, -1}, Slot{Where::Storage, 99}, Slot{Where::Kit, 9}, Slot{Where::Pack, 50}, Slot{Where::Pouch, 0}}) {
        CHECK(s.home.at(a).empty());
        CHECK(s.home.send(a, 1) == 0);
        s.home.strip(a);
        for (const Where w : {Where::Pack, Where::Pouch, Where::Case, Where::Kit, Where::Storage}) {
            CHECK(s.home.moveAny(a, w, 1) == 0);
            CHECK(s.home.move(a, {w, 0}, 1) == 0);
        }
    }
    CHECK(s.home.move({Where::Storage, 0}, {Where::Pack, 0}, 0) == 0);
    CHECK(s.home.move({Where::Storage, 0}, {Where::Pack, 0}, -3) == 0);
    CHECK(s.home.move({Where::Storage, 0}, {Where::Pack, 99}, 1) == 0);
    CHECK(s.home.takeSlot(99, 1).empty());
    s.home.giveBack({});
    CHECK(s.home.count("bolts") == 5);
    CHECK_FALSE(s.home.comeBack(0, {}));
    CHECK(s.home.sameAgain() == 0);
}

TEST_CASE("home: the same again, as far as there is any") {
    Staithe s;
    s.home.add("halyard", 2);
    s.home.add("halyard_sight_open", 1);
    s.home.add("halyard_round", 100);
    s.home.add("small_pack", 1);
    REQUIRE(s.home.move(s.in("halyard_sight_open"), {Where::Storage, 1}, 1) == 1);
    REQUIRE(s.home.move({Where::Storage, 1}, {Where::Kit, 0}, 1) == 1);
    s.home.send(s.in("small_pack"), 1);
    s.home.moveAny(s.in("halyard_round"), Where::Pack, 60);
    const Things ready = s.home.pack.all();
    CHECK_FALSE(s.home.canSameAgain());
    s.home.setOut();
    REQUIRE(s.home.comeBack(s.home.raid(), ready)); // the kit stays, the rounds go into the storage
    CHECK(s.home.sameAgain() == 0);
    CHECK(s.home.pack.all() == ready); // the gun with the sight, not the other one
    CHECK(s.home.sameAgain() == 0); // over what is ready already
    CHECK(s.home.pack.all() == ready);
    CHECK(s.owned("halyard_round") == 100);

    s.home.putAway();
    REQUIRE(s.home.take("halyard_round", 70));
    CHECK(s.home.sameAgain() == 1);
    CHECK(s.home.notice == "1 thing is missing or short");
    CHECK(s.home.pack.count("halyard_round") == 30);
    s.home.putAway();
    REQUIRE(s.home.takeSlot(s.slotOf("small_pack"), 1).count == 1);
    REQUIRE(s.home.take("halyard_round", 30));
    CHECK(s.home.sameAgain() == 2);
    CHECK(s.home.pack.count("halyard") == 1);
}

TEST_CASE("home: the free kit again is free again") {
    Staithe s;
    s.home.freeKit();
    s.home.add("bandage", 2);
    s.home.moveAny(s.in("bandage"), Where::Kit, 2);
    Pack out = s.home.setOut();
    out.takeHome(Keep::Pouch);
    CHECK(s.home.comeBack(s.home.raid(), {})); // all lost
    CHECK(s.home.pack.empty());
    CHECK(s.home.sameAgain() == 1); // your own bandages
    CHECK(s.home.pack.count("bandage") == s.data.rules.inFreeKit("bandage"));
    CHECK(s.home.pack.count("bodkin_round") == s.data.rules.inFreeKit("bodkin_round"));
    s.home.putAway();
    CHECK(s.home.storage.empty());
}

TEST_CASE("home: a raid ends once, however often it is asked") {
    Staithe s;
    s.home.add("halyard", 1);
    s.home.send(s.in("halyard"), 1);
    const Things ready = s.home.pack.all();
    s.home.setOut();
    const int raid = s.home.raid();
    CHECK(s.home.setOut().empty());
    CHECK(s.home.raid() == raid);
    CHECK(s.home.callOff());
    CHECK_FALSE(s.home.callOff());
    CHECK_FALSE(s.home.comeBack(raid, ready));
    CHECK(s.home.pack.all() == ready);
    Pack out = s.home.setOut();
    CHECK(s.home.raid() == raid + 1);
    CHECK_FALSE(s.home.comeBack(raid, out.all())); // the one before
    CHECK(s.home.out());
    // Something put in its place meanwhile is not lost either.
    s.home.add("scupper", 1);
    s.home.move(s.in("scupper"), {Where::Kit, 0}, 1);
    CHECK(s.home.comeBack(raid + 1, out.takeHome(Keep::All)));
    CHECK(s.owned("halyard") == 1);
    CHECK(s.owned("scupper") == 1);
}

TEST_CASE("home: a broken save says why and changes nothing") {
    Staithe s;
    s.home.add("halyard", 1);
    s.home.add("bolts", 25);
    s.home.freeKit();
    s.home.setOut();
    s.home.send(s.in("halyard"), 1);
    const Json good = s.home.save();
    Staithe t;
    t.home.add("books", 1);
    const Json before = t.home.save();
    using Break = std::function<void(Json&)>;
    const std::pair<const char*, Break> breaks[] = {
        {"a list", [](Json& j) { j = Json::array(); }},
        {"a number", [](Json& j) { j = 4; }},
        {"nothing in it", [](Json& j) { j = Json::object(); }},
        {"version", [](Json& j) { j["version"] = 99; }},
        {"no storage", [](Json& j) { j.erase("storage"); }},
        {"storage", [](Json& j) { j["storage"] = "full"; }},
        {"count", [](Json& j) { j["storage"][0]["count"] = 0; }},
        {"same slot", [](Json& j) { j["storage"].push_back(j["storage"][0]); }},
        {"far slot", [](Json& j) { j["storage"][0]["slot"] = 100000000; }},
        {"ready", [](Json& j) { j["ready"][0]["where"] = "moon"; }},
        {"no last", [](Json& j) { j.erase("last"); }},
        {"with", [](Json& j) { j["with"] = Json::object(); }},
        {"raid", [](Json& j) { j["raid"] = -1; }},
        {"raid text", [](Json& j) { j["raid"] = "one"; }},
        {"out", [](Json& j) { j["out"] = 1; }},
    };
    for (const auto& [what, spoil] : breaks) {
        Json j = good;
        spoil(j);
        std::string error;
        INFO(what);
        CHECK_FALSE(t.home.load(j, &error));
        CHECK_FALSE(error.empty());
        CHECK_FALSE(t.home.load(j));
        CHECK(t.home.save() == before);
    }
    REQUIRE(t.home.load(good));
    CHECK(t.home.save() == good);
    CHECK(t.home.callOff());
    CHECK(t.owned("halyard") == 1);
    // Things the game no longer has are left out.
    Json j = good;
    j["storage"][0]["item"] = "old_thing";
    CHECK(t.home.load(j));
    CHECK(t.owned("bolts") == 25 - good["storage"][0]["count"].get<int>());
    REQUIRE(t.home.load(Json())); // a new game
    CHECK(t.home.storage.empty());
    CHECK_FALSE(t.home.out());
    CHECK(t.home.raid() == 0);
}

TEST_CASE("home: thousands of moves lose nothing and make nothing") {
    int fitted = 0;
    for (u64 seed = 1; seed <= 12; ++seed) {
        INFO("seed ", seed);
        Staithe s;
        Dice dice(seed, "home");
        s.data.rules.storageSlots = seed % 3 == 0 ? 14 : 0;
        s.data.rules.weightIsLimit = seed % 4 != 0;
        s.data.rules.kitWeight = static_cast<LootRules::KitWeight>(seed % 3);
        s.home.moreRoom = 2;
        s.home.fit();
        std::map<std::string, int> want;
        // Few kinds, so that they meet: guns with parts and rounds, and what the free kit has too.
        const std::vector<std::string> kinds = {"halyard", "halyard_sight_open", "halyard_sight_magnified", "halyard_barrel_long", "halyard_barrel_muffled", "halyard_round", "bodkin",
                                                "bodkin_magazine_long", "bodkin_round", "bandage", "fog_pot", "line_gun", "small_pack", "pack", "big_pack", "vest_50", "vest_75",
                                                "quiet_boots", "bolts", "medicine", "shell_plate", "hatch_key"};
        const Where places[] = {Where::Storage, Where::Kit, Where::Pack, Where::Pouch};
        const auto slot = [&] {
            const Where w = places[dice.between(0, 3)];
            return Slot{w, dice.between(-1, static_cast<int>(s.home.store(w)->slots.size()))};
        };
        int raids = 0;
        for (int step = 0; step < 2000; ++step) {
            const std::string& id = kinds[static_cast<size_t>(dice.between(0, static_cast<int>(kinds.size()) - 1))];
            const int n = dice.between(-1, 12), what = dice.between(0, 24);
            INFO("step ", step, " what ", what, " ", id, " ", n);
            switch (what) {
            case 0: {
                const int room = s.home.room(id, n), got = s.home.add(id, n);
                REQUIRE(got == room);
                want[id] += got;
                break;
            }
            case 1:
                if (dice.share() < 0.6f && s.home.take(id, n)) want[id] -= n;
                break;
            case 2: s.home.strip(slot()); break;
            case 3: s.home.tidyStorage(static_cast<Order>(dice.between(0, 3))); break;
            case 4:
                if (dice.share() < 0.2f) s.home.putAway();
                break;
            case 5:
                if (dice.share() < 0.4f) s.home.freeKit();
                break;
            case 6:
                if (dice.share() < 0.3f) s.home.sameAgain();
                break;
            case 7: { // out, find something, use something up, and come home or call it off
                if (dice.share() < 0.7f) break;
                Pack out = s.home.setOut();
                for (const auto& [item, have] : want) REQUIRE(s.owned(item) + [&] {
                    Staithe other;
                    other.home.pack = out;
                    return other.owned(item);
                }() == have);
                if (dice.share() < 0.3f) {
                    REQUIRE(s.home.callOff());
                    break;
                }
                want[id] += out.bag.add(s.data, id, n);
                const Things lost = dice.share() < 0.3f ? out.takeHome(Keep::Pouch) : out.takeHome(Keep::All);
                Staithe rest;
                rest.home.pack = out; // what is left there
                for (auto& [item, have] : want) have -= rest.owned(item);
                REQUIRE(s.home.comeBack(s.home.raid(), lost));
                ++raids;
                break;
            }
            case 8: { // the whole thing through a file
                Staithe t;
                t.data = s.data;
                t.home.moreRoom = s.home.moreRoom;
                REQUIRE(t.home.load(s.home.save()));
                for (const auto& [item, have] : want) REQUIRE(t.owned(item) == have);
                REQUIRE(t.home.hasFreeKit() == s.home.hasFreeKit());
                const Json again = t.home.save();
                REQUIRE(s.home.load(again));
                REQUIRE(s.home.save() == again);
                break;
            }
            case 9: { // rounds into a gun
                const Slot at = slot();
                const Stack g = s.home.at(at);
                if (g.item != "halyard" || g.rounds > 0 || g.free > 0 || !s.home.take("halyard_round", 5)) break;
                Store* in = s.home.store(at.where);
                if (in->valid(at.index) && in->slots[static_cast<size_t>(at.index)] == g) in->slots[static_cast<size_t>(at.index)].rounds = 5;
                else s.home.giveBack({"halyard_round", 5});
                break;
            }
            case 10: { // a part onto a gun, wherever both are
                const Slot from = s.in(id);
                const Slot to = dice.share() < 0.5f ? Slot{Where::Kit, dice.between(0, 1)} : s.in(dice.share() < 0.5f ? "halyard" : "bodkin");
                s.home.move(from, to, 1);
                break;
            }
            case 11:
            case 12:
            case 13: s.home.send(slot(), n); break;
            case 14:
            case 15: s.home.moveAny(slot(), places[dice.between(0, 3)], n); break;
            default: {
                const Slot from = slot(), to = slot();
                const Stack was = s.home.at(from);
                const int got = s.home.move(from, to, n);
                REQUIRE(got >= 0);
                REQUIRE(got <= std::max(n, 0));
                if (got == 0) REQUIRE(s.home.at(from) == was);
                break;
            }
            }
            const char* wrong = nullptr;
            for (const Stack& k : s.home.storage.slots) {
                if (k.free != 0) wrong = "the free kit's in the storage";
                if (k.item.empty() != k.empty()) wrong = "half a stack";
                fitted += static_cast<int>(k.mods.size());
            }
            for (int i = 0; i < Pack::kKitSlots; ++i)
                if (const Stack k = s.kit(i); !k.empty()) {
                    if (!suits(s.home.pack.kit.use(i), *s.data.find(k.item))) wrong = "in a place not for it";
                    if (k.free > 0 && !k.mods.empty()) wrong = "a part on the free gun";
                    fitted += static_cast<int>(k.mods.size());
                }
            for (const Stack& k : s.home.pack.pouch.slots)
                if (!k.empty() && (s.data.find(k.item)->bulky || kgOf(s.data, k) > 1.001f)) wrong = "too big for the pouch";
            for (const auto& [item, have] : want)
                if (s.owned(item) != have) wrong = item.c_str();
            REQUIRE_MESSAGE(!wrong, wrong);
        }
        CHECK(raids > 5);
    }
    CHECK(fitted > 1000);
}
