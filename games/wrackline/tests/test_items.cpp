// What can be carried, and the slots it is carried in: the files, chance, the pack and the dry pouch.
#include "LootFiles.h"
#include "Pack.h"
#include <algorithm>
#include <map>
#include <nlohmann/json.hpp>
#include <set>

namespace wl {

namespace {
constexpr float kHair = 0.0011f; // kg

int countOf(const Store& s, const std::string& item) {
    int n = 0;
    for (const Stack& k : s.slots)
        if (k.item == item) n += k.count;
    return n;
}
Pack emptyPack(const LootData& d) {
    Pack p;
    p.fit(d.rules);
    return p;
}
Store box(int slots) { // like a case: no limits
    Store s;
    s.slots.resize(static_cast<size_t>(slots));
    return s;
}
std::string swapped(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    REQUIRE_MESSAGE(at != std::string::npos, from);
    return text.replace(at, from.size(), to);
}
} // namespace

// --- The files ---------------------------------------------------------------------------------

TEST_CASE("items: every weight lies in the range for its kind") {
    const LootData d = shippedLoot();
    struct Range { ItemKind kind; float least, most; };
    const Range ranges[] = {{ItemKind::Scrap, 1.0f, 4.0f}, {ItemKind::Part, 0.5f, 3.0f}, {ItemKind::Core, 0.5f, 6.0f}, {ItemKind::Mod, 0.2f, 1.8f}, {ItemKind::Power, 1.0f, 6.0f},
                            {ItemKind::Goods, 0.2f, 2.0f}, {ItemKind::Plan, 0.1f, 0.1f}, {ItemKind::Page, 0.1f, 0.1f},
                            // Board 06 for the guns. The rest are placeholders, so only that they are light enough to take along.
                            {ItemKind::Gun, 1.0f, 14.0f}, {ItemKind::Ammo, 0.005f, 0.5f}, {ItemKind::Aid, 0.05f, 0.5f}, {ItemKind::Gadget, 0.3f, 2.0f},
                            {ItemKind::Tool, 0.5f, 3.0f}, {ItemKind::Key, 0.05f, 0.5f}, {ItemKind::Pack, 0.3f, 3.0f}, {ItemKind::Wear, 0.3f, 8.0f}};
    REQUIRE(std::size(ranges) == static_cast<size_t>(ItemKind::Count));
    for (const Range& r : ranges) {
        int n = 0;
        for (const ItemDef& i : d.items) {
            if (i.kind != r.kind) continue;
            ++n;
            INFO(i.id);
            CHECK(i.kg >= r.least - 1.0e-4f);
            CHECK(i.kg <= r.most + 1.0e-4f);
            CHECK_FALSE(i.name.empty());
            CHECK(i.foundMax <= i.stack);
            CHECK(i.kg * static_cast<float>(i.stack) <= d.rules.packKg); // a full stack can be carried
        }
        INFO(kindName(r.kind));
        if (r.kind == ItemKind::Tool) CHECK(n == 0);
        else CHECK(n > 0);
    }
}

TEST_CASE("items: the ones board 07 and board 03 name are there") {
    const LootData d = shippedLoot();
    for (const char* id : {"shell_plate", "copper_cable", "bolts", "wheel_motor", "camera_glass", "gun_coil", "pump_valve", "power_cell", "capacitor_bank",
                           "medicine", "books", "tools", "tinned_food", "weapon_drawing", "workshop_drawing", "ledger_page"}) {
        INFO(id);
        CHECK(d.find(id) != nullptr);
    }
    CHECK_FALSE(d.find("ledger_page")->inCases);
    CHECK(d.find("line_gun") == nullptr);
    CHECK(d.find("no_such_thing") == nullptr);
    CHECK(d.kg("no_such_thing") == 0.0f);
}

TEST_CASE("items: the mods carry the ids of gun_mods.json, in three tiers and one of a kind for each gun") {
    const LootData d = shippedLoot();
    const std::set<std::string> special = {"halyard_magazine_heavy", "scupper_magazine_slug", "bodkin_magazine_breaker", "gaff_magazine_light", "sprat_barrel_scatter", "fid_magazine_ram",
        "longshore_barrel_rail", "windlass_magazine_dart", "donkey_stock_brace", "keelson_sight_deep", "bollard_magazine_crowd", "kedge_barrel_far"};
    const std::set<std::string> parts = {
        "halyard_barrel_long", "halyard_barrel_muffled", "halyard_barrel_brake", "halyard_magazine_long", "halyard_sight_magnified", "halyard_sight_open",
        "scupper_barrel_choke", "scupper_barrel_short", "scupper_magazine_large", "scupper_stock_heavy", "scupper_stock_folding",
        "bodkin_barrel_long", "bodkin_barrel_muffled", "bodkin_magazine_long",
        "donkey_magazine_large", "windlass_magazine_large", "sprat_magazine_long", "kedge_barrel_short"};
    std::set<std::string> want = special, have;
    for (const std::string& id : parts) want.insert({id, id + "_1", id + "_3"});
    for (const ItemDef& i : d.items) {
        if (i.kind != ItemKind::Mod) continue;
        have.insert(i.id);
        CHECK(i.stack == 1);
        CHECK(i.inCases);
        // Board 13: a loose sight or magazine can ride in the pouch.
        INFO(i.id);
        CHECK(i.tier == (special.count(i.id) ? 4 : i.id.ends_with("_1") ? 1 : i.id.ends_with("_3") ? 3 : 2));
        CHECK(i.family == (i.tier == 4 ? "" : i.tier == 2 ? i.id : i.id.substr(0, i.id.size() - 2)));
        CHECK(i.cost.empty() == (i.tier == 1));
        CHECK(i.bulky == (i.id.find("_barrel_") != std::string::npos || i.id.find("_stock_") != std::string::npos));
    }
    CHECK(have == want);
}

TEST_CASE("loot.json: the limits of the design, and sites that make sense") {
    const LootData d = shippedLoot();
    const LootRules& r = d.rules;
    CHECK(r.packSlots == 20);
    CHECK(r.packKg == 45.0f);
    CHECK(r.pouchSlots == 2);
    CHECK(r.pouchSlotKg == 1.0f);
    CHECK(r.openTime == 1.0f); // Mark-Ryan, 23 December; the design said 3
    CHECK(r.itemTime == 0.5f);
    CHECK(r.openNoise == 15.0f);
    CHECK(r.casesMin == 3);
    CHECK(r.casesMax == 5);
    CHECK(r.modChance == doctest::Approx(0.33f));
    for (const auto& [id, site] : d.sites) {
        INFO(id);
        CHECK_FALSE(site.name.empty());
        // Either not laid out yet, or with room for the most cases.
        CHECK((site.places.empty() || static_cast<int>(site.places.size()) >= r.casesMax));
        for (const auto& [kind, share] : site.kinds) {
            CHECK(kind != ItemKind::Mod); // drawn on their own
            CHECK(kind != ItemKind::Page);
            CHECK(std::any_of(d.items.begin(), d.items.end(), [&, k = kind](const ItemDef& i) { return i.kind == k && i.inCases; }));
        }
        for (size_t a = 0; a < site.places.size(); ++a)
            for (size_t b = 0; b < a; ++b) CHECK(glm::distance(site.places[a].spot.position, site.places[b].spot.position) > 2.0f);
    }
    CHECK(d.sites.at("cable_halls").places.size() == 10);
    CHECK(d.sites.at("keelyard").places.size() == 9);
    for (const char* m : {"lark", "picker", "drover", "locker", "bulwark", "gantry"}) CHECK(d.machines.count(m) == 1);
    for (const auto& [machine, m] : d.machines)
        for (const Salvage& s : m.parts) {
            INFO(machine, " ", s.item);
            CHECK(s.chance > 0.0f);
            CHECK(s.chance <= 1.0f);
        }
}

TEST_CASE("loot.json: every core belongs to exactly one machine, and to no case") {
    const LootData d = shippedLoot();
    int cores = 0;
    for (const ItemDef& i : d.items) {
        if (i.kind != ItemKind::Core) continue;
        ++cores;
        INFO(i.id);
        CHECK(std::count_if(d.machines.begin(), d.machines.end(), [&](const auto& m) { return m.second.core == i.id; }) == 1);
        CHECK_FALSE(i.inCases);
    }
    CHECK(cores == static_cast<int>(d.machines.size()));
    for (const auto& [id, site] : d.sites) {
        INFO(id);
        CHECK(site.kinds.count(ItemKind::Core) == 0);
    }
}

TEST_CASE("items: a mistake in a file is refused, explained, and changes nothing") {
    LootData d = shippedLoot();
    const size_t items = d.items.size(), sites = d.sites.size();
    const std::string goodItems = dataText("items.json"), goodLoot = dataText("loot.json");
    const auto unchanged = [&] {
        return d.items.size() == items && d.sites.size() == sites && d.rules.packSlots == 20 && d.rules.packKg == 45.0f && d.kg("bolts") == 1.0f && d.machines.size() == 6;
    };
    const std::string badItems[] = {
        "", "{", "[]", R"({"items": []})", R"({"items": [{"id": "a"}]})",
        swapped(goodItems, R"("kind": "scrap", "kg": 4.0)", R"("kind": "junk", "kg": 4.0)"),
        swapped(goodItems, R"("kg": 4.0)", R"("kg": 0)"),
        swapped(goodItems, R"("kg": 4.0)", R"("kg": "four")"),
        swapped(goodItems, R"("stack": 3,  "found": [1, 2])", R"("stack": 0,  "found": [1, 2])"),
        swapped(goodItems, R"("found": [1, 2])", R"("found": [2, 1])"),
        swapped(goodItems, R"("found": [1, 2])", R"("found": [1, 99])"),
        swapped(goodItems, R"("found": [1, 2])", R"("found": [1])"),
        swapped(goodItems, R"("id": "copper_cable")", R"("id": "shell_plate")"), // twice
        swapped(goodItems, R"("id": "copper_cable")", R"("id": "")"),
        swapped(goodItems, R"("points": 50, )", ""), // a vest that takes nothing
        swapped(goodItems, R"("points": 50)", R"("points": -50)"),
        swapped(goodItems, R"("part": "boots", )", R"("part": "boots", "points": 5, )"),
        swapped(goodItems, R"("id": "wheel_motor")", R"("id": "wheel_engine")"), // a machine still drops the old one
        swapped(goodItems, R"("id": "lark_core")", R"("id": "lark_heart")"),     // and this one still holds the old one
        swapped(goodItems, R"("name": "Lark core",       "kind": "core")", R"("name": "Lark core",       "kind": "part")"),
        swapped(goodItems, R"("name": "Lark core",)", R"("name": "Lark core", "cases": true,)"),
    };
    for (const std::string& text : badItems) {
        std::string error;
        INFO(text.substr(0, 400));
        CHECK_FALSE(d.parseItems(text, &error));
        CHECK(error.find("items.json") != std::string::npos);
        CHECK(unchanged());
    }
    const std::string badLoot[] = {
        "", "{}", R"({"rules": {}})",
        swapped(goodLoot, R"("Pack Slots": 20)", R"("Pack Slots": 0)"),
        swapped(goodLoot, R"("Pack Slots": 20)", R"("Pack Slots": "many")"),
        swapped(goodLoot, R"("Pack Weight": 45)", R"("Pack Weight": -1)"),
        swapped(goodLoot, R"("Most Cases": 5)", R"("Most Cases": 2)"),
        swapped(goodLoot, R"("Most In A Case": 4)", R"("Most In A Case": 1)"),
        swapped(goodLoot, R"("Weight Is A Limit": true)", R"("Weight Is A Limit": 3)"),
        swapped(goodLoot, R"("scrap": 3)", R"("scrap": -3)"),
        swapped(goodLoot, R"("scrap": 3)", R"("scraps": 3)"),
        swapped(goodLoot, "[-50, 0, 11.5, 180]", "[-50, 0, 11.5]"),
        swapped(goodLoot, R"("wood_crate"])", R"("wooden_crate"])"), // no such container
        swapped(goodLoot, R"("item": "fan_motor")", R"("item": "fan_engine")"),
        swapped(goodLoot, R"("core": "lark_core")", R"("core": "no_such_core")"),
        swapped(goodLoot, R"("core": "lark_core")", R"("core": "bolts")"),
        swapped(goodLoot, R"("core": "lark_core")", R"("core": "drover_core")"), // two machines, one core
        swapped(goodLoot, R"("item": "fan_motor")", R"("item": "lark_core")"),
        swapped(goodLoot, R"("core chance": 0.6)", R"("core chance": 1.2)"),
        swapped(goodLoot, R"("core chance": 0.6)", R"("core chance": -0.1)"),
        swapped(goodLoot, R"("item": "fan_motor", "chance": 0.6)", R"("item": "fan_motor", "chance": 1.6)"),
        swapped(goodLoot, R"("item": "fan_motor", "chance": 0.6)", R"("item": "fan_motor", "chance": -0.6)"),
        swapped(goodLoot, R"([{"item": "beam_emitter", "chance": 1.0}])", "[]"),
        swapped(goodLoot, "[0.6, 0.4, 0.8]", "[0.6, 0, 0.8]"),
        swapped(goodLoot, "[0.6, 0.4, 0.8]", "[0.6, 0.4]"),
        swapped(goodLoot, R"("name": "Lark",)", R"("name": "",)"),
        swapped(goodLoot, R"("open": 2.0)", R"("open": -2.0)"),
    };
    for (const std::string& text : badLoot) {
        std::string error;
        INFO(text.substr(0, 700));
        CHECK_FALSE(d.parseLoot(text, &error));
        CHECK(error.find("loot.json") != std::string::npos);
        CHECK(unchanged());
    }
    CHECK_FALSE(d.parseLoot("{")); // without anyone asking why
}

// --- Chance ------------------------------------------------------------------------------------

TEST_CASE("dice: the same numbers on every machine and compiler") {
    // Worked out apart from this code. If these change, every seed gives another raid.
    Dice zero(0);
    CHECK(zero.next() == 0xe220a8397b1dcdafull);
    CHECK(zero.next() == 0x6e789e6aa1b965f4ull);
    CHECK(zero.next() == 0x06c45d188009454full);
    Dice yard(42, "yard");
    CHECK(yard.next() == 0x375e20d520059f45ull);
    CHECK(yard.next() == 0x2f897b276c93c0bbull);
    CHECK(yard.next() == 0x34de30f74dceab94ull);
    Dice third(42, "yard/3");
    CHECK(third.share() == 0.4366214871406555f);
    CHECK(third.share() == 0.7078971862792969f);
    CHECK(third.share() == 0.084114670753479f);
    for (const int want : {4, 5, 4, 4, 3, 3, 3, 3}) CHECK(third.between(3, 5) == want);
    CHECK(third.between(-2, 2) == -2);
    CHECK(third.between(7, 7) == 7);
    CHECK(third.between(7, 3) == 7);
}

TEST_CASE("dice: even, inside its limits, and a stream of its own for each name") {
    Dice d(9, "even");
    int counts[5] = {};
    float sum = 0.0f;
    for (int i = 0; i < 10000; ++i) {
        const int v = d.between(-2, 2);
        REQUIRE(v >= -2);
        REQUIRE(v <= 2);
        ++counts[v + 2];
        const float s = d.share();
        REQUIRE(s >= 0.0f);
        REQUIRE(s < 1.0f);
        sum += s;
    }
    for (const int n : counts) CHECK(std::abs(n - 2000) < 200);
    CHECK(sum / 10000.0f == doctest::Approx(0.5f).epsilon(0.03));
    CHECK(Dice(1, "a").next() != Dice(1, "b").next());
    CHECK(Dice(1, "a").next() != Dice(2, "a").next());
}

// --- The pack ----------------------------------------------------------------------------------

TEST_CASE("pack: ammunition tops up an old half stack before using another slot") {
    const LootData d = shippedLoot();
    struct Ammo { const char* id; int limit, low, high; };
    for (const auto& [id, limit, low, high] : {Ammo{"halyard_round", 120, 36, 60}, Ammo{"bodkin_round", 120, 30, 45},
                                               Ammo{"scupper_round", 48, 12, 18}, Ammo{"longshore_round", 60, 15, 20}}) {
        CAPTURE(id);
        const ItemDef* ammo = d.find(id);
        REQUIRE(ammo);
        CHECK(ammo->foundMin == low);
        CHECK(ammo->foundMax == high);
        Pack p = emptyPack(d);
        p.bag.slots[0] = Stack{id, limit / 2};
        REQUIRE(p.bag.add(d, id, limit / 2 + 1) == limit / 2 + 1);
        CHECK(p.bag.slots[0] == Stack{id, limit});
        CHECK(p.bag.slots[1] == Stack{id, 1});
    }
}

TEST_CASE("pack: fills stacks before slots, and stops at the slot, the stack and the weight") {
    const LootData d = shippedLoot();
    Pack p = emptyPack(d);
    REQUIRE(p.bag.slots.size() == 20);
    REQUIRE(p.pouch.slots.size() == 2);
    CHECK(p.bag.empty());

    CHECK(p.bag.add(d, "bolts", 7) == 7);
    CHECK(p.bag.add(d, "bolts", 5) == 5); // 10 a stack
    CHECK(p.bag.slots[0] == Stack{"bolts", 10});
    CHECK(p.bag.slots[1] == Stack{"bolts", 2});
    CHECK(p.weight(d) == doctest::Approx(12.0f));

    SUBCASE("exactly 45 kg goes in and not a gram more") {
        CHECK(p.bag.room(d, "bolts", 99) == 33);
        CHECK(p.bag.add(d, "bolts", 99) == 33);
        CHECK(p.weight(d) == doctest::Approx(45.0f));
        CHECK(p.bag.add(d, "ledger_page", 1) == 0);
        CHECK(countOf(p.bag, "bolts") == 45);
    }
    SUBCASE("0.2 kg at a time gets just as far") {
        int n = 0;
        while (p.bag.slots.back().empty() && p.bag.add(d, "medicine", 1) == 1) ++n;
        CHECK(n == 18 * 5 - 4); // slots run out first: the last one has just been begun
        LootData roomy = d;
        roomy.rules.packSlots = 100;
        Pack q = emptyPack(roomy);
        n = 0;
        while (q.bag.add(d, "medicine", 1) == 1) ++n;
        CHECK(n == 225); // 45 / 0.2
    }
    SUBCASE("twenty slots") {
        for (int i = 2; i < 20; ++i) CHECK(p.bag.add(d, "weapon_drawing", 1) == 1);
        CHECK(p.bag.add(d, "weapon_drawing", 1) == 0);
        CHECK(p.bag.add(d, "bolts", 20) == 8); // still room on a stack
    }
    SUBCASE("nothing comes of nonsense") {
        CHECK(p.bag.add(d, "no_such_thing", 3) == 0);
        CHECK(p.bag.add(d, "bolts", 0) == 0);
        CHECK(p.bag.add(d, "bolts", -4) == 0);
        CHECK(p.bag.take(-1, 1).empty());
        CHECK(p.bag.take(20, 1).empty());
        CHECK(p.bag.take(5, 1).empty());
        CHECK(p.bag.take(0, -3).empty());
        CHECK(countOf(p.bag, "bolts") == 12);
    }
    SUBCASE("taking") {
        CHECK(p.bag.take(0, 4) == Stack{"bolts", 4});
        CHECK(p.bag.take(0, 99) == Stack{"bolts", 6});
        CHECK(p.bag.slots[0] == Stack{});
    }
}

TEST_CASE("pack: when weight is not a limit it only runs out of slots") {
    LootData d = shippedLoot();
    d.rules.weightIsLimit = false;
    Pack p = emptyPack(d);
    CHECK(p.bag.add(d, "capacitor_bank", 25) == 20);
    CHECK(p.weight(d) == doctest::Approx(120.0f));
}

TEST_CASE("pouch: two slots, a kilogram each, nothing bulky") {
    const LootData d = shippedLoot();
    Pack p = emptyPack(d);
    CHECK(p.pouch.room(d, "ledger_page", 99) == 20); // ten times 0.1 is a kilogram
    CHECK(p.pouch.add(d, "ledger_page", 10) == 10);
    CHECK(p.pouch.slots[0] == Stack{"ledger_page", 10});
    CHECK(p.pouch.slots[1].empty());
    CHECK(p.pouch.room(d, "medicine", 99) == 5);
    CHECK(p.pouch.room(d, "camera_glass", 99) == 2);
    CHECK(p.pouch.room(d, "bolts", 99) == 1);
    CHECK(p.pouch.room(d, "gun_coil", 1) == 0);            // 1.5 kg
    CHECK(p.pouch.room(d, "halyard_sight_open", 1) == 1);
    CHECK(p.pouch.room(d, "bodkin_barrel_long", 1) == 0);  // light, but long
    // Every item: never more than a kilogram in a slot, and what is left out would be too much.
    for (const ItemDef& i : d.items) {
        Pack q = emptyPack(d);
        q.pouch.slots.resize(1);
        const int n = q.pouch.add(d, i.id, i.stack);
        INFO(i.id);
        CHECK(q.pouch.weight(d) <= 1.0f + kHair);
        if (!i.bulky && n < i.stack) CHECK(i.kg * static_cast<float>(n + 1) > 1.0f + 0.5f * kHair);
        if (i.bulky) CHECK(n == 0);
    }
}

TEST_CASE("sorting: splitting, merging and changing places") {
    const LootData d = shippedLoot();
    Pack p = emptyPack(d);
    p.bag.add(d, "bolts", 8);
    p.bag.slots[4] = {"tinned_food", 6};

    SUBCASE("split, and put back together") {
        CHECK(move(d, p.bag, 0, p.bag, 1, 3) == 3);
        CHECK(p.bag.slots[0] == Stack{"bolts", 5});
        CHECK(p.bag.slots[1] == Stack{"bolts", 3});
        CHECK(move(d, p.bag, 1, p.bag, 0, 3) == 3);
        CHECK(p.bag.slots[0] == Stack{"bolts", 8});
        CHECK(p.bag.slots[1] == Stack{});
    }
    SUBCASE("a full stack takes what it can") {
        p.bag.slots[1] = {"bolts", 6};
        CHECK(move(d, p.bag, 1, p.bag, 0, 6) == 2);
        CHECK(p.bag.slots[0].count == 10);
        CHECK(p.bag.slots[1].count == 4);
        CHECK(move(d, p.bag, 1, p.bag, 0, 4) == 0);
    }
    SUBCASE("two whole stacks change places, half of one doesn't") {
        CHECK(move(d, p.bag, 0, p.bag, 4, 4) == 0);
        CHECK(p.bag.slots[0] == Stack{"bolts", 8});
        CHECK(move(d, p.bag, 0, p.bag, 4, 8) == 8);
        CHECK(p.bag.slots[0] == Stack{"tinned_food", 6});
        CHECK(p.bag.slots[4] == Stack{"bolts", 8});
    }
    SUBCASE("a full pack can still be sorted") {
        p.bag.slots[4] = {"bolts", 7};
        CHECK(p.bag.add(d, "capacitor_bank", 5) == 5); // 8 + 7 + 30
        CHECK(p.weight(d) == doctest::Approx(45.0f));
        CHECK(move(d, p.bag, 0, p.bag, 19, 8) == 8); // into a free slot
        CHECK(move(d, p.bag, 1, p.bag, 4, 1) == 1);  // in exchange
        CHECK(p.bag.slots[4] == Stack{"capacitor_bank", 1});
    }
    SUBCASE("onto itself, out of an empty slot, or out of range: nothing") {
        CHECK(move(d, p.bag, 0, p.bag, 0, 8) == 0);
        CHECK(move(d, p.bag, 2, p.bag, 3, 1) == 0);
        CHECK(move(d, p.bag, 0, p.bag, 20, 8) == 0);
        CHECK(move(d, p.bag, -1, p.bag, 3, 8) == 0);
        CHECK(move(d, p.bag, 0, p.bag, 3, 0) == 0);
        CHECK(move(d, p.bag, 0, p.bag, 3, -2) == 0);
        CHECK(moveAny(d, p.bag, 0, p.bag, 8) == 0);
        CHECK(moveAny(d, p.bag, 0, p.pouch, -2) == 0);
        CHECK(p.bag.slots[0] == Stack{"bolts", 8});
    }
}

TEST_CASE("sorting: between the pack, the pouch and a case") {
    const LootData d = shippedLoot();
    Pack p = emptyPack(d);
    Store box = wl::box(8);

    SUBCASE("as many as the pouch takes") {
        p.bag.add(d, "medicine", 5);
        p.bag.add(d, "bolts", 4);
        CHECK(move(d, p.bag, 1, p.pouch, 0, 4) == 1);
        CHECK(p.bag.slots[1].count == 3);
        CHECK(moveAny(d, p.bag, 0, p.pouch, 5) == 5);
        CHECK(p.pouch.slots[1] == Stack{"medicine", 5});
        CHECK(moveAny(d, p.bag, 1, p.pouch, 3) == 0);
    }
    SUBCASE("an exchange has to fit both ways") {
        p.pouch.add(d, "medicine", 5);
        p.bag.slots[0] = {"gun_coil", 1};           // too heavy
        p.bag.slots[1] = {"bodkin_barrel_long", 1}; // too long
        p.bag.slots[2] = {"camera_glass", 3};       // too many
        p.bag.slots[3] = {"camera_glass", 2};
        for (const int slot : {0, 1, 2}) {
            const int n = p.bag.slots[static_cast<size_t>(slot)].count;
            CHECK(move(d, p.bag, slot, p.pouch, 0, n) == 0);
            CHECK(p.pouch.slots[0] == Stack{"medicine", 5});
        }
        CHECK(move(d, p.bag, 3, p.pouch, 0, 2) == 2);
        CHECK(p.bag.slots[3] == Stack{"medicine", 5});
        CHECK(p.pouch.slots[0] == Stack{"camera_glass", 2});
        CHECK(move(d, p.pouch, 0, p.bag, 0, 2) == 0); // the coil can't come the other way
    }
    SUBCASE("an exchange may not push the pack over its weight") {
        p.bag.add(d, "capacitor_bank", 7); // 42 kg
        p.bag.add(d, "bolts", 3);
        box.slots[0] = {"shell_plate", 1};
        box.slots[1] = {"wheel_motor", 1};
        CHECK(move(d, box, 0, p.bag, 7, 1) == 0); // 4 kg for 3
        CHECK(move(d, p.bag, 7, box, 0, 3) == 0);
        CHECK(move(d, box, 1, p.bag, 7, 1) == 1); // 3 for 3
        CHECK(p.weight(d) == doctest::Approx(45.0f));
        CHECK(box.slots[1] == Stack{"bolts", 3});
        CHECK(move(d, box, 1, p.bag, 12, 3) == 0);
    }
    SUBCASE("part of a stack, up to the weight") {
        p.bag.add(d, "capacitor_bank", 7);
        box.slots[0] = {"bolts", 10};
        CHECK(moveAny(d, box, 0, p.bag, 10) == 3);
        CHECK(box.slots[0].count == 7);
        CHECK(move(d, box, 0, p.bag, 15, 7) == 0);
    }
}

TEST_CASE("sorting: thousands of moves lose nothing, make nothing and break no limit") {
    const LootData d = shippedLoot();
    for (const u64 seed : {1, 2, 3}) {
        Dice dice(seed, "sorting");
        Pack p = emptyPack(d);
        Store boxes[2] = {box(8), box(8)};
        std::map<std::string, int> want;
        for (Store& b : boxes)
            for (int i = 0; i < 6; ++i) {
                const ItemDef& item = d.items[static_cast<size_t>(dice.between(0, static_cast<int>(d.items.size()) - 1))];
                want[item.id] += b.add(d, item.id, dice.between(1, item.stack));
            }
        Store* all[] = {&p.bag, &p.pouch, &boxes[0], &boxes[1]};
        int moved = 0;
        for (int i = 0; i < 6000; ++i) {
            Store &a = *all[dice.between(0, 3)], &b = *all[dice.between(0, 3)];
            const int from = dice.between(-1, static_cast<int>(a.slots.size())), to = dice.between(-1, static_cast<int>(b.slots.size())), n = dice.between(-1, 10);
            const int got = dice.between(0, 3) ? move(d, a, from, b, to, n) : moveAny(d, a, from, b, n);
            REQUIRE(got >= 0);
            REQUIRE(got <= std::max(n, 0));
            moved += got > 0;
            REQUIRE(p.bag.weight(d) <= 45.0f + kHair);
            for (const Stack& s : p.pouch.slots) {
                if (s.empty()) continue;
                REQUIRE(d.kg(s.item) * static_cast<float>(s.count) <= 1.0f + kHair);
                REQUIRE_FALSE(d.find(s.item)->bulky);
            }
            for (const Store* s : all)
                for (const Stack& k : s->slots) {
                    REQUIRE(k.count >= 0);
                    REQUIRE(k.item.empty() == (k.count == 0));
                    if (k.count > 0) REQUIRE(k.count <= d.find(k.item)->stack);
                }
        }
        CHECK(moved > 500);
        for (const auto& [item, n] : want) {
            int have = 0;
            for (const Store* s : all) have += countOf(*s, item);
            INFO(item);
            CHECK(have == n);
        }
    }
}

TEST_CASE("pack: a smaller one never throws anything out") {
    LootData d = shippedLoot();
    Pack p = emptyPack(d);
    p.bag.slots[13] = {"bolts", 10};
    d.rules.packSlots = 5;
    d.rules.packKg = 4.0f;
    p.fit(d.rules);
    CHECK(p.bag.slots.size() == 5); // what lay further down has moved up
    CHECK(countOf(p.bag, "bolts") == 10);
    CHECK(p.bag.add(d, "ledger_page", 1) == 0); // already too heavy
    CHECK(p.bag.slots[4].item == "bolts");
    CHECK(moveAny(d, p.bag, 4, p.pouch, 1) == 1); // out is always allowed
}

TEST_CASE("pack: going down empties it, the pouch stays yours") {
    const LootData d = shippedLoot();
    Pack p = emptyPack(d);
    p.bag.add(d, "bolts", 12);
    p.bag.add(d, "wheel_motor", 1);
    p.pouch.add(d, "medicine", 3);
    const std::vector<Stack> gone = p.lose();
    CHECK(gone == std::vector<Stack>{{"bolts", 10}, {"bolts", 2}, {"wheel_motor", 1}});
    CHECK(p.bag.empty());
    CHECK(p.bag.slots.size() == 20);
    CHECK(countOf(p.pouch, "medicine") == 3);
    CHECK(p.lose().empty());
}

} // namespace wl
