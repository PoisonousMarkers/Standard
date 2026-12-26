// What you wear and hold: whose a thing is, the places of the kit, parts on guns, sorting, and what comes home.
#include "Compare.h"
#include "ItemUi.h"
#include "Loot.h"
#include "LootFiles.h"
#include <map>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
using Kit = LootRules::KitWeight;

Stack stack(const std::string& item, int count, int own = 0, int free = 0) {
    Stack s;
    s.item = item;
    s.count = count;
    s.own = own;
    s.free = free;
    return s;
}
Stack gun(const std::string& item, std::vector<std::string> mods = {}, int rounds = 0, int own = 0) {
    Stack s = stack(item, 1, own);
    s.mods = std::move(mods);
    s.rounds = rounds;
    return s;
}
Store box(int slots, const std::vector<Stack>& with = {}) {
    Store s;
    s.slots = with;
    s.slots.resize(static_cast<size_t>(slots));
    return s;
}
Pack worn(const LootData& d, const std::string& pack = "pack") {
    Pack p;
    p.worn = true;
    if (!pack.empty()) p.kit.slots[Pack::kPack] = stack(pack, 1, 1);
    p.fit(d);
    return p;
}
int total(const Things& t, const std::string& item) {
    int n = 0;
    for (const Thing& k : t)
        if (k.stack.item == item) n += k.stack.count;
    return n;
}
// Yours, found and free, in every place there is.
Pack full(const LootData& d) {
    Pack p = worn(d);
    p.kit.slots[0] = gun("halyard", {"halyard_sight_open"}, 20, 1);
    p.kit.slots[1] = gun("scupper"); // found
    p.kit.slots[3] = stack("bandage", 4, 2, 1);
    p.bag.slots[2] = stack("halyard_round", 50, 30);
    p.bag.slots[5] = stack("bodkin_round", 24, 0, 24);
    p.bag.slots[6] = stack("bolts", 5);
    p.pouch.slots[0] = stack("medicine", 3, 1);
    p.pouch.slots[1] = stack("hatch_key", 2, 0, 1);
    return p;
}
} // namespace

// --- Whose it is ------------------------------------------------------------------------------

TEST_CASE("stack: the free ones leave first, then what was found, then your own") {
    for (int own = 0; own <= 4; ++own)
        for (int found = 0; found <= 4; ++found)
            for (int free = 0; free <= 4; ++free)
                for (int n = -1; n <= own + found + free + 1; ++n) {
                    const int all = own + found + free;
                    if (all == 0) continue;
                    Stack s = stack("bolts", all, own, free);
                    const Stack out = s.split(n);
                    const int want = std::clamp(n, 0, all);
                    REQUIRE(out.count == want);
                    REQUIRE(s.count == all - want);
                    REQUIRE(out.free == std::min(free, want));
                    REQUIRE(out.found() == std::clamp(want - free, 0, found));
                    REQUIRE(out.own == std::clamp(want - free - found, 0, own));
                    REQUIRE(s.own + out.own == own);
                    REQUIRE(s.free + out.free == free);
                    REQUIRE((s.empty() ? s == Stack{} : s.item == "bolts"));
                    Stack back = s;
                    back.join(out);
                    REQUIRE(back == stack("bolts", all, own, free));
                }
    Stack none;
    CHECK(none.split(3).empty());
    none.join(gun("halyard", {"halyard_sight_open"}, 4, 1));
    CHECK(none == gun("halyard", {"halyard_sight_open"}, 4, 1));
}

TEST_CASE("stack: written and read back, and nonsense is refused") {
    const LootData d = shippedLoot();
    int lost = 0;
    for (const Stack& s : {stack("bolts", 7), stack("bolts", 7, 3, 2), gun("halyard", {"halyard_barrel_long", "halyard_sight_open"}, 13, 1), stack("bandage", 5, 0, 5)})
        CHECK(stackFrom(toJson(s), d, lost) == s);
    CHECK(lost == 0);

    const Json good = toJson(gun("halyard", {"halyard_barrel_long"}, 13, 1));
    const std::pair<const char*, Json> spoiled[] = {
        {"item", 4},      {"item", nullptr}, {"count", 0},         {"count", -1},   {"count", 10000},          {"count", "1"},
        {"count", 2},     {"own", 2},        {"own", -1},          {"free", 1},     {"rounds", -1},            {"rounds", 10000},
        {"mods", "long"}, {"mods", {1, 2}},  {"rounds", "many"},   {"own", "mine"}, {"mods", {"halyard_barrel_long", "halyard_barrel_muffled"}}};
    for (const auto& [key, value] : spoiled) {
        Json j = good;
        j[key] = value;
        INFO(key, " ", value.dump());
        CHECK_THROWS_AS(stackFrom(j, d, lost), std::exception);
    }
    CHECK_THROWS_AS(stackFrom(Json{{"item", "bolts"}, {"count", 1}, {"rounds", 3}}, d, lost), std::exception);
    CHECK_THROWS_AS(stackFrom(Json::array(), d, lost), std::exception);
    CHECK(lost == 0);
    // What the game no longer has is left out, the rest stays.
    CHECK(stackFrom(Json{{"item", "old_thing"}, {"count", 1}}, d, lost).empty());
    CHECK(lost == 1);
    Json j = good;
    j["mods"] = {"halyard_barrel_long", "old_part", "scupper_barrel_choke"};
    CHECK(stackFrom(j, d, lost) == gun("halyard", {"halyard_barrel_long"}, 13, 1));
    CHECK(lost == 3);
}

TEST_CASE("a vest: its points are a number of its own, the text agrees, and its wear is saved with it") {
    const LootData d = shippedLoot();
    for (const auto& [id, points] : {std::pair<const char*, float>{"vest_50", 50.0f}, {"vest_75", 75.0f}}) {
        const auto* v = d.find(id);
        REQUIRE(v);
        CHECK(v->points == points);
        CHECK(v->gain.find(std::to_string(static_cast<int>(points))) != std::string::npos);
    }
    int lost = 0;
    Stack worn{"vest_50", 1, 1};
    CHECK(stackFrom(toJson(worn), d, lost) == worn);
    CHECK(whatItDoes(d, worn) == "Takes 50 damage.");
    worn.worn = 12.3f;
    CHECK(stackFrom(toJson(worn), d, lost) == worn);
    CHECK(whatItDoes(d, worn) == "Takes 50 damage, 38 left.");
    Json j = toJson(worn);
    j["worn"] = 80.0; // it had more points once
    CHECK(stackFrom(j, d, lost).worn == 50.0f);
    for (const Json& bad : {Json(-1), Json("much"), Json(), Json(1.0e30)}) {
        j["worn"] = bad;
        CHECK_THROWS_AS(stackFrom(j, d, lost), std::exception);
    }
    CHECK(lost == 0);

    // It keeps the wear wherever it goes, and is whole once the raid is over, home or lost.
    Pack p;
    p.fit(d.rules);
    p.kit.slots[Pack::kVest] = worn;
    REQUIRE(move(d, p.kit, Pack::kVest, p.bag, 3, 1) == 1);
    CHECK(p.bag.slots[3].worn == 12.3f);
    REQUIRE(move(d, p.bag, 3, p.kit, Pack::kVest, 1) == 1);
    CHECK(p.kit.slots[Pack::kVest] == worn);
    Pack q = p;
    CHECK(p.takeHome(Keep::All).at(0).stack == Stack{"vest_50", 1, 1});
    CHECK(q.rest().at(0).stack == Stack{"vest_50", 1, 1});
}

TEST_CASE("things: a list that can be joined with another, and nonsense is refused") {
    const LootData d = shippedLoot();
    const Things a = full(d).all();
    Json j = toJson(a);
    int lost = 0;
    CHECK(thingsFrom(j, d, lost) == a);
    const Json once = j;
    j.insert(j.end(), once.begin(), once.end());
    CHECK(thingsFrom(j, d, lost).size() == 2 * a.size());
    CHECK(lost == 0);
    CHECK(thingsFrom(Json::array(), d, lost).empty());
    for (const Json& bad : {Json(), Json::object(), Json(3), Json{1}, Json{{{"item", "bolts"}, {"count", 1}, {"where", "moon"}}}, Json{{{"item", "bolts"}, {"count", 1}, {"slot", "x"}}}})
        CHECK_THROWS_AS(thingsFrom(bad, d, lost), std::exception);
}

// --- The kit ----------------------------------------------------------------------------------

TEST_CASE("kit: every place takes its own kind and nothing else") {
    const LootData d = shippedLoot();
    const Pack empty = worn(d, "");
    const std::map<std::string, std::vector<int>> want = {{"halyard", {0, 1}}, {"bodkin", {0, 1}}, {"line_gun", {2}}, {"bandage", {3, 4, 5}}, {"stim", {3, 4, 5}},
                                                          {"fog_pot", {3, 4, 5}}, {"small_pack", {6}}, {"big_pack", {6}}, {"vest_50", {7}}, {"quiet_boots", {8}},
                                                          {"bolts", {}}, {"halyard_round", {}}, {"halyard_sight_open", {}}, {"hatch_key", {}}, {"medicine", {}}};
    for (const auto& [item, places] : want)
        for (int i = 0; i < Pack::kKitSlots; ++i) {
            INFO(item, " in place ", i);
            Store from = box(1, {stack(item, 1)});
            Pack p = empty;
            const bool fits = std::find(places.begin(), places.end(), i) != places.end();
            CHECK(suits(p.kit.use(i), *d.find(item)) == fits);
            CHECK(move(d, from, 0, p.kit, i, 1) == (fits ? 1 : 0));
            if (!fits) CHECK(whyNot(d, from, 0, p.kit, i, 1).rfind("That place is for ", 0) == 0);
        }
    Store from = box(1, {stack("bandage", 5)});
    CHECK(whyNot(d, from, 0, empty.kit, 0, 1) == "That place is for a gun, not Bandage");
    CHECK(whyNot(d, from, 0, empty.kit, Pack::kBoots, 1) == "That place is for boots, not Bandage");
    CHECK(empty.kit.room(d, "bandage", 99) == 15);
    CHECK(empty.kit.room(d, "bolts", 1) == 0);
}

TEST_CASE("kit: guns with parts change places whole, and never onto something for another place") {
    const LootData d = shippedLoot();
    Pack p = worn(d);
    const Stack mine = gun("halyard", {"halyard_barrel_long"}, 11, 1), plain = stack("halyard", 1);
    p.kit.slots[0] = mine;
    p.kit.slots[1] = plain;
    CHECK(move(d, p.kit, 0, p.kit, 1, 1) == 1); // the same item, but not the same gun
    CHECK(p.kit.slots[0] == plain);
    CHECK(p.kit.slots[1] == mine);
    p.bag.slots[0] = stack("bolts", 3);
    CHECK(move(d, p.kit, 1, p.bag, 0, 1) == 0);
    CHECK(whyNot(d, p.kit, 1, p.bag, 0, 1) == "That place is for a gun, not Bolts");
    CHECK(move(d, p.kit, 1, p.bag, 4, 1) == 1);
    CHECK(p.bag.slots[4] == mine);
    CHECK(move(d, p.bag, 4, p.kit, 0, 1) == 1);
    CHECK(p.kit.slots[0] == mine);
    CHECK(p.bag.slots[4] == plain);
    CHECK(moveAny(d, p.kit, 0, p.pouch, 1) == 0); // too big, and still there
    CHECK(p.kit.slots[0] == mine);
    CHECK(whyNot(d, p.kit, 0, p.pouch, 0, 1) == "Too big for the dry pouch: Halyard rifle");
}

TEST_CASE("kit: the reason for a refusal is the real one") {
    const LootData d = shippedLoot();
    Pack p = worn(d);
    Store from = box(3, {stack("bandage", 5), stack("bandage", 5), stack("wheel_motor", 1)});
    p.kit.slots[3] = stack("bandage", 5);
    p.kit.slots[4] = stack("fog_pot", 1);
    CHECK(move(d, from, 0, p.kit, 3, 1) == 0);
    CHECK(whyNot(d, from, 0, p.kit, 3, 1) == "That stack is full");
    CHECK(move(d, from, 0, p.kit, 4, 2) == 0);
    CHECK(whyNot(d, from, 0, p.kit, 4, 2) == "That slot is taken");
    p.bag.add(d, "shell_plate", 11); // 44 of 45 kg
    CHECK(move(d, from, 2, p.bag, 15, 1) == 0);
    CHECK(whyNot(d, from, 2, p.bag, 15, 1) == "Too heavy for the pack: Wheel motor");
    CHECK(whyNot(d, from, 9, p.bag, 0, 1).empty());
    CHECK(whyNot(d, from, 0, p.bag, -1, 1).empty());
}

TEST_CASE("kit: how much goes in depends on the pack you wear") {
    const LootData d = shippedLoot();
    const auto check = [&](const std::string& pack, size_t slots, float kg) {
        INFO(pack);
        const Pack p = worn(d, pack);
        CHECK(p.bag.slots.size() == slots);
        CHECK(p.bag.mostKg == doctest::Approx(kg));
        CHECK(p.carries == doctest::Approx(kg));
    };
    check("", 4, 10.0f);
    check("small_pack", 12, 25.0f);
    check("pack", 20, 45.0f);
    check("big_pack", 25, 55.0f);
    Pack p = worn(d);
    p.moreSlots = 3;
    p.moreKg = 5.0f;
    p.fit(d);
    CHECK(p.bag.slots.size() == 23);
    CHECK(p.bag.mostKg == doctest::Approx(50.0f));
    // Taking the pack off throws nothing out, but nothing more goes in.
    p.moreSlots = 0;
    p.bag.slots[17] = stack("bolts", 10);
    p.bag.add(d, "shell_plate", 9);
    p.kit.slots[Pack::kPack] = {};
    p.fit(d);
    CHECK(p.bag.slots.size() == 4);
    CHECK(p.count("shell_plate") == 9);
    CHECK(p.count("bolts") == 10);
    CHECK(p.bag.room(d, "ledger_page", 1) == 0);
    // Not worn: the usual pack, whatever is in the kit.
    p = worn(d, "small_pack");
    p.worn = false;
    p.fit(d);
    CHECK(p.bag.slots.size() == 20);
    CHECK(p.bag.mostKg == doctest::Approx(45.0f));
}

TEST_CASE("kit: its weight counts on top, inside or not at all") {
    LootData d = shippedLoot();
    Pack p = worn(d);
    p.kit.slots[0] = gun("halyard", {"halyard_barrel_long"}, 28, 1); // 4 + 0.6 + 0.56
    p.bag.add(d, "wheel_motor", 1);
    p.pouch.add(d, "ledger_page", 2);
    const float bag = d.kg("wheel_motor") + 0.2f, kit = 1.0f + 5.16f;
    CHECK(p.kit.weight(d) == doctest::Approx(kit));
    d.rules.kitWeight = Kit::OnTop;
    p.fit(d);
    CHECK(p.weight(d) == doctest::Approx(bag));
    CHECK(p.load(d) == doctest::Approx(bag + kit));
    CHECK(p.bag.mostKg == doctest::Approx(45.0f));
    d.rules.kitWeight = Kit::Inside;
    p.fit(d);
    CHECK(p.load(d) == doctest::Approx(bag + kit));
    CHECK(p.bag.mostKg == doctest::Approx(45.0f - kit));
    d.rules.kitWeight = Kit::None;
    p.fit(d);
    CHECK(p.load(d) == doctest::Approx(bag));
    CHECK(p.bag.mostKg == doctest::Approx(45.0f));
    // More worn than the pack takes: nothing more goes in, and it is not "no limit".
    d.rules.kitWeight = Kit::Inside;
    p.kit.slots[0] = stack("donkey", 1);
    p.kit.slots[1] = stack("donkey", 1);
    p.kit.slots[Pack::kPack] = stack("small_pack", 1);
    p.fit(d);
    CHECK(p.bag.mostKg > 0.0f);
    CHECK(p.bag.room(d, "ledger_page", 1) == 0);
}

TEST_CASE("kit: when weight is no limit, only the slots are") {
    LootData d = shippedLoot();
    d.rules.weightIsLimit = false;
    for (const Kit k : {Kit::OnTop, Kit::Inside, Kit::None}) {
        d.rules.kitWeight = k;
        Pack p = worn(d, "small_pack");
        CHECK(p.bag.mostKg == 0.0f);
        CHECK(p.carries > 0.0f); // the screen still says what it is made for
        CHECK(p.bag.add(d, "power_cell", 999) == 24);
    }
}

TEST_CASE("kit: using up starts with the quick slots, and is all or nothing") {
    const LootData d = shippedLoot();
    Pack p = worn(d);
    p.kit.slots[4] = stack("bandage", 2, 1, 1);
    p.bag.slots[0] = stack("bandage", 2);
    p.pouch.slots[0] = stack("bandage", 2);
    CHECK(p.count("bandage") == 6);
    CHECK_FALSE(p.useUp("bandage", 7));
    CHECK_FALSE(p.useUp("bandage", 0));
    CHECK_FALSE(p.useUp("bandage", -1));
    CHECK_FALSE(p.useUp("stim"));
    CHECK(p.count("bandage") == 6);
    CHECK(p.useUp("bandage"));
    CHECK(p.kit.slots[4] == stack("bandage", 1, 1)); // the free one first
    CHECK(p.useUp("bandage", 2));
    CHECK(p.kit.slots[4].empty());
    CHECK(p.bag.slots[0].count == 1);
    CHECK(p.pouch.slots[0].count == 2);
    CHECK(p.useUp("bandage", 3));
    CHECK(p.count("bandage") == 0);
}

// --- Taking it all out and back ---------------------------------------------------------------

TEST_CASE("kit: everything on you goes back to where it was") {
    const LootData d = shippedLoot();
    const Pack p = full(d);
    Pack q;
    q.worn = true;
    q.fit(d); // pockets, until the pack is on
    Things mixed = p.all();
    std::reverse(mixed.begin(), mixed.end());
    CHECK(q.put(d, mixed).empty());
    CHECK(q.all() == p.all());
    q.clear();
    CHECK(q.empty());
    CHECK(q.all().empty());
}

TEST_CASE("kit: what finds its place taken goes elsewhere, and what has no room comes back") {
    const LootData d = shippedLoot();
    Pack p = worn(d, "small_pack");
    p.kit.slots[0] = stack("bodkin", 1, 0, 1);
    p.kit.slots[1] = stack("sprat", 1);
    p.pouch.slots[0] = stack("ledger_page", 1);
    const Things lostPack = {{{Where::Kit, 0}, gun("halyard", {"halyard_barrel_long"}, 9, 1)}, {{Where::Kit, Pack::kPack}, stack("pack", 1, 1)},
                             {{Where::Pouch, 0}, stack("ledger_page", 2)},                      {{Where::Pack, 19}, stack("shell_plate", 1)},
                             {{Where::Pack, 0}, stack("copper_cable", 4)},                      {{Where::Case, 3}, stack("bolts", 2)},
                             {{Where::Pack, -4}, stack("books", 1)}};
    int before = 0;
    for (const Thing& t : lostPack) before += t.stack.count;
    const Things left = p.put(d, lostPack);
    CHECK(left.empty());
    CHECK(p.count("halyard") == 1);
    CHECK(p.bag.count("halyard") == 1);
    CHECK(p.bag.count("pack") == 1);
    CHECK(p.pouch.count("ledger_page") == 3);
    CHECK(p.bag.count("bolts") == 2);

    // Too much for it: every single one is either in or handed back.
    Pack small = worn(d, "small_pack");
    Things heavy;
    for (int i = 0; i < 9; ++i) heavy.push_back({{Where::Pack, i}, stack("shell_plate", 1, i % 2)});
    const Things over = small.put(d, heavy);
    CHECK(small.count("shell_plate") == 6);
    CHECK(total(over, "shell_plate") == 3);
    CHECK(small.bag.weight(d) <= 25.001f);
}

TEST_CASE("coming home: what each setting keeps") {
    const LootData d = shippedLoot();
    const auto account = [&](Keep keep, Things& home, Things& lost) {
        Pack p = full(d);
        home = p.takeHome(keep);
        lost = p.rest();
        CHECK(p.empty());
        CHECK(p.takeHome(Keep::All).empty());
        CHECK(p.rest().empty());
        for (const Things* t : {&home, &lost})
            for (const Thing& k : *t) {
                CHECK(k.stack.free == 0);
                CHECK_FALSE(k.stack.empty());
            }
        // The free kit is in neither; everything else is in exactly one.
        for (const auto& [item, n] : std::map<std::string, int>{{"halyard", 1}, {"scupper", 1}, {"bandage", 3}, {"halyard_round", 50}, {"bodkin_round", 0}, {"bolts", 5},
                                                                {"medicine", 3}, {"hatch_key", 1}, {"pack", 1}}) {
            INFO(item);
            CHECK(total(home, item) + total(lost, item) == n);
        }
    };
    Things home, lost;
    account(Keep::All, home, lost);
    CHECK(lost.empty());
    account(Keep::PouchAndOwn, home, lost);
    CHECK(total(home, "halyard") == 1);
    CHECK(total(home, "pack") == 1);
    CHECK(total(home, "bandage") == 2);
    CHECK(total(home, "halyard_round") == 30);
    CHECK(total(home, "medicine") == 3); // the pouch, found or not
    CHECK(total(home, "scupper") == 0);
    CHECK(total(lost, "bandage") == 1);
    CHECK(total(lost, "bolts") == 5);
    for (const Thing& t : home)
        if (t.stack.item == "halyard") CHECK(t.stack == gun("halyard", {"halyard_sight_open"}, 20, 1));
    account(Keep::Pouch, home, lost);
    CHECK(home.size() == 2);
    CHECK(total(home, "medicine") == 3);
    CHECK(total(home, "hatch_key") == 1);
}

TEST_CASE("coming home: marked as yours, everything but the free kit counts as brought") {
    const LootData d = shippedLoot();
    Pack p = full(d);
    p.mark();
    for (const Thing& t : p.all()) {
        CHECK(t.stack.found() == 0);
        CHECK(t.stack.own + t.stack.free == t.stack.count);
    }
    CHECK(p.bag.slots[5].free == 24);
    const std::vector<Stack> gone = p.lose();
    CHECK(gone.size() == 6); // the three of the kit with the pack, the two of the bag that are yours, the bandages
    for (const Stack& s : gone) {
        CHECK(s.free == 0);
        CHECK(s.item != "bodkin_round");
        CHECK(s.item != "medicine");
    }
    CHECK(p.pouch.count("medicine") == 3);
    CHECK(p.kit.empty());
    CHECK(p.bag.empty());
}

// --- Parts on guns ----------------------------------------------------------------------------

TEST_CASE("parts: on, exchanged and off again, with nothing lost") {
    const LootData d = shippedLoot();
    Store b = box(4, {stack("halyard", 1, 1), stack("halyard_sight_open", 1), stack("halyard_sight_magnified", 1), stack("halyard_barrel_long", 1)});
    std::string why;
    CHECK(fitPart(d, b, 1, b, 0));
    CHECK(b.slots[1].empty());
    CHECK(fitPart(d, b, 3, b, 0));
    CHECK(b.slots[0].mods == std::vector<std::string>{"halyard_barrel_long", "halyard_sight_open"});
    CHECK(fitPart(d, b, 2, b, 0, &why)); // the open sight takes its slot
    CHECK(b.slots[0].mods == std::vector<std::string>{"halyard_barrel_long", "halyard_sight_magnified"});
    CHECK(b.slots[2] == stack("halyard_sight_open", 1, 1));
    b.slots[1] = stack("halyard_barrel_long", 1);
    CHECK_FALSE(fitPart(d, b, 1, b, 0, &why));
    CHECK(why == "It is on the gun already");
    CHECK(b.slots[1].count == 1);
    b.slots[0].rounds = 130;
    CHECK(kgOf(d, b.slots[0]) == doctest::Approx(4.0f + 0.6f + 0.4f + 130 * 0.02f));
    const std::vector<Stack> off = stripGun(d, b.slots[0]);
    CHECK(b.slots[0] == stack("halyard", 1, 1));
    CHECK(off == std::vector<Stack>{stack("halyard_barrel_long", 1, 1), stack("halyard_sight_magnified", 1, 1), stack("halyard_round", 120, 120), stack("halyard_round", 10, 10)});
    CHECK(stripGun(d, b.slots[0]).empty());
    CHECK(stripGun(d, b.slots[1]).empty());
}

TEST_CASE("parts: what does not belong together stays apart") {
    const LootData d = shippedLoot();
    Store b = box(6, {stack("halyard", 1), stack("scupper_barrel_choke", 1), stack("bolts", 2), stack("bodkin", 1, 0, 1), stack("bodkin_barrel_long", 1)});
    const Store before = b;
    std::string why;
    CHECK_FALSE(fitPart(d, b, 1, b, 0, &why));
    CHECK(why == "That part does not fit the Halyard rifle");
    CHECK_FALSE(fitPart(d, b, 4, b, 3, &why));
    CHECK(why == "The free kit's gun keeps its own parts");
    for (const auto& [from, to] : {std::pair{2, 0}, {1, 2}, {5, 0}, {1, 5}, {0, 0}, {-1, 0}, {1, 17}}) CHECK_FALSE(fitPart(d, b, from, b, to, &why));
    CHECK(b.slots == before.slots);
}

TEST_CASE("parts: one that comes off never ends up where it can't be") {
    LootData d = shippedLoot();
    for (auto& i : d.items)
        if (i.id == "halyard_barrel_muffled") i.bulky = false; // as a data file could have it
    Pack p = worn(d);
    p.kit.slots[0] = gun("halyard", {"halyard_barrel_long"}, 0, 1);
    p.pouch.slots[0] = stack("halyard_barrel_muffled", 1);
    std::string why;
    CHECK_FALSE(fitPart(d, p.pouch, 0, p.kit, 0, &why)); // the long one is bulky
    CHECK(why == "No room for the part that comes off");
    CHECK(p.pouch.slots[0] == stack("halyard_barrel_muffled", 1));
    CHECK(p.kit.slots[0].mods == std::vector<std::string>{"halyard_barrel_long"});
    // Nor over the weight of the pack.
    p.bag.slots[0] = stack("halyard_barrel_muffled", 1);
    p.bag.mostKg = 0.8f;
    CHECK_FALSE(fitPart(d, p.bag, 0, p.kit, 0));
    p.bag.mostKg = 0.9f;
    CHECK(fitPart(d, p.bag, 0, p.kit, 0));
    CHECK(p.bag.slots[0].item == "halyard_barrel_long");
}

// --- Sorting ----------------------------------------------------------------------------------

TEST_CASE("lists: every kind is on one shelf, and a list moves nothing") {
    const LootData d = shippedLoot();
    for (int k = 0; k < static_cast<int>(ItemKind::Count); ++k) {
        int on = 0;
        for (int s = 1; s < static_cast<int>(Shelf::End); ++s) on += onShelf(static_cast<Shelf>(s), static_cast<ItemKind>(k));
        CHECK(on == 1);
        CHECK(onShelf(Shelf::All, static_cast<ItemKind>(k)));
    }
    const Store b = box(9, {stack("bolts", 3), {}, stack("medicine", 2), stack("halyard", 1), stack("bolts", 8), stack("wheel_motor", 1), stack("bandage", 5), stack("weapon_drawing", 1)});
    CHECK(listed(d, b, Shelf::All, Order::Kind) == std::vector<int>{3, 6, 5, 4, 0, 2, 7});
    CHECK(listed(d, b, Shelf::Salvage, Order::Kind) == std::vector<int>{5, 4, 0});
    CHECK(listed(d, b, Shelf::Guns, Order::Name) == std::vector<int>{3});
    CHECK(listed(d, b, Shelf::All, Order::Count).front() == 4);
    const std::vector<int> heavy = listed(d, b, Shelf::All, Order::Weight);
    for (size_t i = 1; i < heavy.size(); ++i) CHECK(kgOf(d, b.slots[static_cast<size_t>(heavy[i - 1])]) >= kgOf(d, b.slots[static_cast<size_t>(heavy[i])]));
    const std::vector<int> names = listed(d, b, Shelf::All, Order::Name);
    for (size_t i = 1; i < names.size(); ++i)
        CHECK(d.find(b.slots[static_cast<size_t>(names[i - 1])].item)->name <= d.find(b.slots[static_cast<size_t>(names[i])].item)->name);
}

TEST_CASE("tidy: joins and sorts, loses nothing, and does the same when asked twice") {
    const LootData d = shippedLoot();
    for (u64 seed = 1; seed <= 60; ++seed) {
        Dice dice(seed, "tidy");
        Store s = box(24);
        std::map<std::string, int> count, own, free;
        std::vector<Stack> guns;
        for (Stack& at : s.slots) {
            if (dice.share() < 0.3f) continue;
            const auto& i = d.items[static_cast<size_t>(dice.between(0, static_cast<int>(d.items.size()) - 1))];
            const int n = dice.between(1, i.stack), mine = dice.between(0, n);
            at = stack(i.id, n, mine, dice.between(0, n - mine));
            if (i.id == "halyard" && dice.share() < 0.5f) at.mods = {"halyard_sight_open"};
            count[at.item] += at.count, own[at.item] += at.own, free[at.item] += at.free;
            if (!at.plain()) guns.push_back(at);
        }
        const Order order = static_cast<Order>(dice.between(0, static_cast<int>(Order::End) - 1));
        tidy(d, s, order);
        CHECK(s.slots.size() == 24);
        bool gap = false;
        std::map<std::string, int> part; // stacks that are not full
        for (const Stack& at : s.slots) {
            if (at.empty()) gap = true;
            else {
                CHECK_FALSE(gap);
                CHECK(at.count <= d.find(at.item)->stack);
                part[at.item] += at.count < d.find(at.item)->stack;
                count[at.item] -= at.count, own[at.item] -= at.own, free[at.item] -= at.free;
                if (!at.plain()) {
                    const auto g = std::find(guns.begin(), guns.end(), at);
                    REQUIRE(g != guns.end());
                    guns.erase(g);
                }
            }
        }
        for (const auto& m : {count, own, free})
            for (const auto& [item, n] : m) CHECK(n == 0);
        for (const auto& [item, n] : part) CHECK(n <= 1);
        CHECK(guns.empty());
        const std::vector<Stack> once = s.slots;
        tidy(d, s, order);
        CHECK(s.slots == once);
    }
    Pack p = worn(d);
    p.kit.slots[1] = stack("halyard", 1);
    tidy(d, p.kit);
    CHECK(p.kit.slots[1].item == "halyard"); // places with a use are left alone
    Store odd = box(3, {{}, stack("old_thing", 2), stack("bolts", 1)});
    tidy(d, odd);
    CHECK(odd.slots[0].item == "bolts");
    CHECK(odd.slots[1].item == "old_thing");
}

// --- Comparing --------------------------------------------------------------------------------

TEST_CASE("comparing: the numbers are the ones the game shoots with, and each has its good side") {
    const LootData d = shippedLoot();
    Tuning t;
    t.weapons[kHalyard].damage = 33.0f;
    const auto fact = [&](const Stack& s, const std::string& name) {
        for (const Fact& f : facts(d, t, s))
            if (f.name == name) return f;
        return Fact{};
    };
    CHECK(fact(stack("halyard", 1), "Damage").text == "33");
    CHECK(fact(stack("scupper", 1), "Damage").value == t.weapons[kScupper].damage * static_cast<float>(t.weapons[kScupper].pellets));
    CHECK(fact(gun("halyard", {"halyard_barrel_long"}), "Weight").value == doctest::Approx(4.6f));
    CHECK(fact(gun("halyard", {"halyard_barrel_long"}), "Parts fitted").text == "1");
    CHECK(fact(stack("big_pack", 1), "Slots").value == 25.0f);
    CHECK(fact(stack("bolts", 9), "Weight").value == doctest::Approx(d.kg("bolts"))); // of one
    CHECK(facts(d, t, stack("old_thing", 1)).empty());
    CHECK(facts(d, t, Stack{}).empty());
    for (const auto& i : d.items) CHECK_FALSE(facts(d, t, stack(i.id, 1)).empty());

    const std::vector<Compared> c = compare(facts(d, t, stack("halyard", 1)), facts(d, t, stack("bodkin", 1)));
    for (const Compared& k : c) {
        INFO(k.name);
        if (k.name == "Damage") CHECK(k.verdict == 1);
        if (k.name == "Weight") CHECK(k.verdict == -1);     // heavier
        if (k.name == "Heard from") CHECK(k.verdict == -1); // louder
        if (k.name == "Parts fitted") CHECK(k.verdict == 0);
        CHECK_FALSE(k.other.empty());
    }
    for (const Compared& k : compare(facts(d, t, stack("halyard", 1)), facts(d, t, stack("halyard", 1)))) CHECK(k.verdict == 0);
    const std::vector<Compared> odd = compare(facts(d, t, stack("bolts", 1)), facts(d, t, stack("halyard", 1))); // it has none of these numbers
    CHECK(odd.back().text.empty());
    CHECK_FALSE(odd.back().other.empty());
    CHECK(compare(std::vector<Fact>{}, std::vector<Fact>{}).empty());
}

TEST_CASE("comparing: against what you take along, the same kind first") {
    const LootData d = shippedLoot();
    Pack p = worn(d, "small_pack");
    p.kit.slots[0] = stack("bodkin", 1);
    p.kit.slots[1] = gun("halyard", {"halyard_barrel_long"});
    p.kit.slots[Pack::kVest] = stack("vest_50", 1);
    CHECK(rivals(d, p, stack("halyard", 1)) == std::vector<Stack>{p.kit.slots[1], p.kit.slots[0]});
    CHECK(rivals(d, p, stack("big_pack", 1)) == std::vector<Stack>{p.kit.slots[Pack::kPack]});
    CHECK(rivals(d, p, stack("halyard_barrel_muffled", 1)) == std::vector<Stack>{stack("halyard_barrel_long", 1)});
    CHECK(rivals(d, p, stack("halyard_sight_open", 1)).empty());
    CHECK(rivals(d, p, stack("vest_75", 1)).size() == 1);
    CHECK(rivals(d, p, stack("quiet_boots", 1)).empty());
    CHECK(rivals(d, p, stack("bolts", 1)).empty());
}

// --- In a raid --------------------------------------------------------------------------------

namespace {
struct Lane {
    World world;
    PhysicsWorld physics{world};
    Art art;
    LootData data = shippedLoot();
    Loot loot{world, physics, art, data};
    Lane() {
        const Entity floor = world.create(Transform{vec3(0, -0.5f, 0)});
        world.add<RigidBody>(floor, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(floor, CollisionShape::box(vec3(40.0f, 0.5f, 40.0f)));
        physics.sync();
    }
    void step(int n = 1) {
        LootInput in;
        in.eye = vec3(0, 1.6f, 0);
        for (int i = 0; i < n; ++i) loot.step(in, 1.0f / 60.0f), physics.step(1.0f / 60.0f), world.flushDestroyed();
    }
};
} // namespace

TEST_CASE("raid: a kit is saved with the loot, and saves from before there was one still load") {
    Lane a, b;
    a.loot.pack = full(a.data);
    a.loot.start(4, {{"yard", vec3(0.0f)}});
    a.step();
    a.loot.place(gun("scupper", {"scupper_barrel_choke"}, 3), vec3(1, 0.5f, 0));
    const Json saved = a.loot.save();
    std::string error;
    REQUIRE_MESSAGE(b.loot.load(saved, &error), error);
    CHECK(b.loot.save() == saved);
    CHECK(b.loot.pack.worn);
    CHECK(b.loot.pack.all() == full(a.data).all());
    CHECK(b.loot.ground().front().stack == gun("scupper", {"scupper_barrel_choke"}, 3));

    Json old = saved;
    old["version"] = 1;
    old.erase("kit");
    old.erase("worn");
    REQUIRE_MESSAGE(b.loot.load(old, &error), error);
    CHECK_FALSE(b.loot.pack.worn);
    CHECK(b.loot.pack.kit.empty());
    CHECK(b.loot.pack.kit.slots.size() == Pack::kKitSlots);
    CHECK(b.loot.pack.bag.count("bolts") == 5);
    b.step();
    CHECK(b.loot.pack.bag.slots.size() == 20);

    const std::string before = b.loot.save().dump();
    Json bad = saved;
    bad["kit"][0]["slot"] = Pack::kTool; // a gun where the tool goes
    CHECK_FALSE(b.loot.load(bad, &error));
    bad = saved;
    bad["kit"][0]["slot"] = 40;
    CHECK_FALSE(b.loot.load(bad, &error));
    CHECK(b.loot.save().dump() == before);
}

TEST_CASE("raid: going down with a kit leaves a bag with all of it but the free things") {
    Lane f;
    f.loot.pack = full(f.data);
    f.loot.start(4, {{"yard", vec3(0.0f)}});
    f.step();
    const std::vector<Stack> gone = f.loot.pack.lose();
    const int bag = f.loot.leaveBag("Your pack", {vec3(0.5f, 0, 0), 0.0f}, gone);
    f.step();
    CHECK(f.loot.pack.kit.empty());
    CHECK(f.loot.pack.bag.slots.size() == 4); // pockets now
    CHECK(f.loot.pack.pouch.count("medicine") == 3);
    const Store* s = f.loot.store(Where::Case, bag);
    REQUIRE(s);
    CHECK(s->count("bodkin_round") == 0);
    int in = 0;
    for (const Stack& k : s->slots) in += !k.empty();
    CHECK(in == static_cast<int>(gone.size()));
    // The pack goes back on first, then there is room for the rest.
    for (const bool wear : {true, false})
        for (int i = 0; i < static_cast<int>(s->slots.size()); ++i) {
            f.loot.moveAny({Where::Case, i}, wear ? Where::Kit : Where::Pack, 99, bag);
            f.step();
        }
    CHECK(s->empty());
    CHECK(f.loot.pack.bag.slots.size() == 20);
    CHECK(f.loot.pack.count("halyard_round") == 50);
    CHECK(f.loot.pack.kit.count("halyard") == 1);
}

// --- Found in review ---------------------------------------------------------------------------

TEST_CASE("parts: changing one of several leaves the others") {
    LootData d = shippedLoot();
    for (auto& i : d.items)
        if (i.id == "halyard_sight_magnified") i.stack = 3;
    Store from = box(4, {stack("halyard_sight_magnified", 3, 3)}), guns = box(1, {gun("halyard", {"halyard_sight_open"}, 0, 1)});
    REQUIRE(fitPart(d, from, 0, guns, 0));
    CHECK(from.count("halyard_sight_magnified") == 2);
    CHECK(from.count("halyard_sight_open") == 1);
    CHECK(guns.slots[0].mods == std::vector<std::string>{"halyard_sight_magnified"});
    // No room for the one that comes off: nothing changes.
    from = box(1, {stack("halyard_sight_magnified", 3, 3)});
    guns.slots[0].mods = {"halyard_sight_open"};
    CHECK_FALSE(fitPart(d, from, 0, guns, 0));
    CHECK(from.count("halyard_sight_magnified") == 3);
    CHECK(guns.slots[0].mods == std::vector<std::string>{"halyard_sight_open"});
}

TEST_CASE("parts: the free kit's do not go on your own gun") {
    const LootData d = shippedLoot();
    Store from = box(1, {stack("bodkin_magazine_long", 1, 0, 1)}), guns = box(1, {gun("bodkin")});
    REQUIRE(d.find("bodkin_magazine_long"));
    std::string why;
    CHECK_FALSE(fitPart(d, from, 0, guns, 0, &why));
    CHECK_FALSE(why.empty());
    CHECK(from.slots[0].free == 1);
    CHECK(guns.slots[0].mods.empty());
}

TEST_CASE("pack: a thing far down does not keep the free slots of a pack you took off") {
    const LootData d = shippedLoot();
    Pack p = worn(d);
    p.bag.slots[19] = stack("ledger_page", 1);
    p.kit.slots[Pack::kPack] = {};
    p.fit(d);
    CHECK(static_cast<int>(p.bag.slots.size()) == d.rules.pocketSlots);
    CHECK(p.bag.count("ledger_page") == 1);
    // More things than pockets: all stay, and there is no room beside them.
    p = worn(d);
    for (int i = 0; i < 12; i += 2) p.bag.slots[static_cast<size_t>(i)] = stack("ledger_page", 10);
    p.kit.slots[Pack::kPack] = {};
    p.fit(d);
    CHECK(p.bag.slots.size() == 6);
    CHECK(p.bag.count("ledger_page") == 60);
    CHECK(p.bag.room(d, "bolts", 1) == 0);
}

TEST_CASE("saving: numbers that are not whole or not in range are refused") {
    const LootData d = shippedLoot();
    int lost = 0;
    CHECK(stackFrom(Json{{"item", "bolts"}, {"count", 3}}, d, lost).count == 3);
    for (const Json& n : {Json(4294967297ll), Json(18446744073709551615ull), Json(1.9), Json(true), Json(1e300), Json("3"), Json(), Json(0), Json(-1)}) {
        INFO(n.dump());
        CHECK_THROWS(stackFrom(Json{{"item", "bolts"}, {"count", n}}, d, lost));
        if (n != Json(0)) CHECK_THROWS(stackFrom(Json{{"item", "bolts"}, {"count", 3}, {"own", n}}, d, lost));
    }
}
