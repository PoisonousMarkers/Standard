// High Staithe: the files, prices and stock, contracts, workshops, drawings, building and saving.
#include "TownFiles.h"
#include <algorithm>
#include <climits>
#include <functional>
#include <limits>

namespace wl {

namespace {
constexpr double kNever = std::numeric_limits<double>::infinity();

std::string swapped(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    REQUIRE_MESSAGE(at != std::string::npos, from);
    return text.replace(at, from.size(), to);
}

bool isUp(const Town& t, const std::string& contract) { return std::count(t.contracts().begin(), t.contracts().end(), contract) > 0; }

// Everything a town remembers. Sold out is the same as not there.
Json stateOf(const Town& t) {
    Json j = t.save();
    for (auto& [trader, of] : j["stock"].items()) {
        Json left = Json::object();
        for (const auto& [item, n] : of.items())
            if (n != 0) left[item] = n;
        of = left;
    }
    return j;
}

// Runs something that has to be refused, and looks at everything it could have changed.
template <typename Fn> void refused(Place& h, const std::string& why, Fn&& act) {
    INFO(why);
    const Json before = h.town.save();
    const std::vector<Stack> slots = h.store.slots;
    const size_t news = h.town.news.size();
    CHECK(act() == why);
    CHECK(h.town.save() == before);
    CHECK(h.store.slots == slots);
    CHECK(h.town.news.size() == news);
}

// What one of each item costs when all of it comes from traders, straight or built from bought parts.
std::map<std::string, double> costs(const Place& h) {
    std::map<std::string, double> cost;
    for (const ItemDef& i : h.items.items) cost[i.id] = kNever;
    for (const Trader& t : h.data.traders)
        for (const Offer& o : t.sells) cost[o.item] = std::min(cost[o.item], static_cast<double>(h.town.askPrice(t.id, o.item)));
    for (bool cheaper = true; cheaper;) {
        cheaper = false;
        for (const Recipe& r : h.data.recipes) {
            double all = r.money;
            for (const Amount& a : r.cost) all += a.count * cost[a.item];
            if (all / r.makes.count >= cost[r.makes.item] - 1.0e-9) continue;
            cost[r.makes.item] = all / r.makes.count;
            cheaper = true;
        }
    }
    return cost;
}

void nothingBuiltPays(Place& h) {
    h.town.earn(1'000'000);
    const std::map<std::string, double> cost = costs(h);
    int looked = 0;
    for (const Recipe& r : h.data.recipes) {
        double parts = r.money;
        for (const Amount& a : r.cost) parts += a.count * cost.at(a.item);
        if (parts == kNever) continue; // some of it has to be found
        ++looked;
        h.store.slots.assign(200, {});
        h.give({r.makes});
        for (const Trader& t : h.data.traders) {
            INFO(r.id, " from bought parts, sold to ", t.id);
            CHECK(static_cast<double>(h.town.quoteSell(t.id, r.makes.item, r.makes.count).money) <= parts + 1.0e-6);
        }
    }
    CHECK(looked > 5);
}
} // namespace

// --- The shipped files --------------------------------------------------------------------------

TEST_CASE("town files: they load, and have the workshops of board 08") {
    const TownFiles f = shippedTown();
    for (const char* id : {"gun_bench", "net_loft", "winch_room", "radio_room", "boathouse"}) {
        INFO(id);
        REQUIRE(f.data.workshop(id) != nullptr);
        CHECK(f.data.workshop(id)->levels.size() == 3);
    }
    CHECK(f.data.workshops.size() == 5);
    CHECK(f.data.trader("nobody") == nullptr);
    CHECK(f.data.worthOf("ledger_page") == 0); // the story's, not for sale
}

TEST_CASE("town files: traders know every kind of item by the word items.json uses") {
    const LootData items = shippedTown().items;
    const Json file = Json::parse(dataText("items.json"), nullptr, true, true);
    std::set<ItemKind> seen;
    const auto check = [&](const std::string& word, ItemKind expected) {
        TownData d;
        std::string error;
        INFO(word);
        const bool ok = d.parse(R"({"rules": {}, "worth": {}, "contracts": [], "morale": [{"at": 0, "name": "Low"}], "traders": [{"id": "a", "name": "A", "sells": [], "buys": [")" + word + "\"]}]}",
                                R"({"workshops": [], "recipes": []})", items, &error);
        REQUIRE_MESSAGE(ok, error);
        CHECK(d.traders[0].kinds == std::vector<ItemKind>{expected});
        seen.insert(expected);
    };
    for (const Json& i : file.at("items")) check(i.at("kind").get<std::string>(), items.find(i.at("id").get<std::string>())->kind);
    // The tool slot still accepts tools in custom data.
    check("tool", ItemKind::Tool);
    CHECK(seen.size() == static_cast<size_t>(ItemKind::Count));
}

TEST_CASE("town files: the Winch room makes decoy bells and has no line upgrades") {
    const TownFiles f = shippedTown();
    CHECK_FALSE(f.items.find("line_gun"));
    CHECK_FALSE(f.data.recipe("line_gun"));
    CHECK(f.data.worthOf("line_gun") == 0);
    const Workshop* room = f.data.workshop("winch_room");
    REQUIRE(room);
    REQUIRE(room->levels.size() == 3);
    int level = 0;
    for (const char* id : {"decoy_bell", "decoy_bell_pair", "decoy_bell_trio"}) {
        const Recipe* r = f.data.recipe(id);
        REQUIRE(r);
        CHECK(r->workshop == room->id);
        CHECK(r->makes.item == "decoy_bell");
        CHECK(room->levels.at(static_cast<size_t>(level)).numbers.empty());
        ++level;
        CHECK(r->level == level);
        CHECK(r->makes.count == level);
    }
}

TEST_CASE("town files: somebody buys everything that has a worth, except rounds") {
    const Place h(shippedTown());
    for (const auto& [item, worth] : h.data.worth) {
        INFO(item);
        CHECK(std::any_of(h.data.traders.begin(), h.data.traders.end(), [&, &id = item](const Trader& t) { return h.town.payPrice(t.id, id) > 0; }) == (h.items.find(item)->kind != ItemKind::Ammo));
    }
    for (const ItemDef& i : h.items.items) {
        INFO(i.id);
        // The small pack comes only with the free kit, which is handed back, and the radio valve only in the first raid, for the town.
        CHECK((h.data.worthOf(i.id) > 0) == (i.kind != ItemKind::Page && i.id != "small_pack" && i.id != "radio_valve"));
    }
}

TEST_CASE("town files: every level, recipe, offer and contract can be reached") {
    const TownFiles f = shippedTown();
    const TownData& d = f.data;
    std::set<std::string> have, built, done; // items with a source, recipes, contracts
    std::map<std::string, int> level;
    int morale = 0;

    for (const auto& [id, machine] : f.items.machines) {
        have.insert(machine.core);
        for (const Salvage& s : machine.parts) have.insert(s.item);
    }
    for (const ItemDef& i : f.items.items)
        for (const auto& [id, site] : f.items.sites) {
            const auto share = site.kinds.find(i.kind);
            if (i.inCases && !site.places.empty() && (i.kind == ItemKind::Mod || (share != site.kinds.end() && share->second > 0.0f))) have.insert(i.id);
        }
    have.insert("ledger_page"); // lies in places of the map, and in safes and drawers that say "ledger"
    for (const Workshop& w : d.workshops) level[w.id] = w.start;

    const auto met = [&](const Needs& n) { return morale >= n.morale && std::all_of(n.workshops.begin(), n.workshops.end(), [&](const auto& w) { return level[w.first] >= w.second; }); };
    const auto paid = [&](const Bill& b) { return std::all_of(b.begin(), b.end(), [&](const Amount& a) { return have.count(a.item) > 0; }); };
    for (size_t before = 1, now = 0; before != now;) {
        before = now;
        for (const Trader& t : d.traders)
            for (const Offer& o : t.sells)
                if (o.chance > 0.0f && met(o.needs)) have.insert(o.item);
        for (const Contract& c : d.contracts) {
            if (!met(c.needs) || !paid(c.wants)) continue;
            if (!c.once && c.morale > 0) morale = INT_MAX; // again and again
            else if (done.count(c.id) == 0 && morale < INT_MAX) morale += c.morale;
            done.insert(c.id);
            for (const Amount& a : c.gives) have.insert(a.item);
        }
        for (const Workshop& w : d.workshops)
            while (level[w.id] < static_cast<int>(w.levels.size()) && met(w.levels[static_cast<size_t>(level[w.id])].needs) && paid(w.levels[static_cast<size_t>(level[w.id])].cost)) ++level[w.id];
        for (const Recipe& r : d.recipes)
            if (level[r.workshop] >= r.level && paid(r.cost) && (r.drawing.empty() || have.count(r.drawing) > 0)) built.insert(r.id), have.insert(r.makes.item);
        now = have.size() + done.size() + built.size() + (morale > 0 ? 1 : 0);
        for (const auto& [id, n] : level) now += static_cast<size_t>(n);
    }

    for (const Workshop& w : d.workshops) {
        INFO(w.id);
        CHECK(level[w.id] == static_cast<int>(w.levels.size()));
    }
    for (const Recipe& r : d.recipes) {
        INFO(r.id);
        CHECK(built.count(r.id) == 1);
    }
    for (const Contract& c : d.contracts) {
        INFO(c.id);
        CHECK(done.count(c.id) == 1);
    }
    for (const Trader& t : d.traders)
        for (const Offer& o : t.sells) {
            INFO(t.id, " ", o.item);
            CHECK(met(o.needs));
            CHECK(o.chance > 0.0f);
        }
    CHECK(morale >= d.morale.back().at);
    for (const auto& [item, worth] : d.worth) {
        INFO(item);
        CHECK(have.count(item) == 1);
    }
}

TEST_CASE("town files: a drawing always has something to teach, and names what it makes") {
    const TownFiles f = shippedTown();
    for (const Recipe& r : f.data.recipes) {
        INFO(r.id);
        if (!r.drawing.empty() && f.items.find(r.drawing)->kind != ItemKind::Plan) { // then it is what one kind of machine leaves
            CHECK(std::count_if(f.items.machines.begin(), f.items.machines.end(), [&](const auto& m) { return std::any_of(m.second.parts.begin(), m.second.parts.end(), [&](const Salvage& s) { return s.item == r.drawing; }); }) == 1);
            CHECK_FALSE(f.items.find(r.drawing)->inCases);
        }
        CHECK(std::none_of(r.cost.begin(), r.cost.end(), [&](const Amount& a) { return a.item == r.makes.item; }));
    }
}

// --- No money from nothing ----------------------------------------------------------------------

TEST_CASE("town files: buying and selling again never gains") {
    for (const bool fall : {true, false}) {
        Place h(shippedTown(), 400);
        h.data.rules.pricesFall = fall;
        for (const Trader& t : h.data.traders)
            for (const Offer& o : t.sells)
                for (const Trader& to : h.data.traders)
                    for (int n = 1; n <= o.most; ++n) {
                        h.store.slots.assign(400, {});
                        h.give({{o.item, n}});
                        INFO(n, " ", o.item, " from ", t.id, " to ", to.id);
                        CHECK(h.town.quoteSell(to.id, o.item, n).money <= static_cast<i64>(n) * h.town.askPrice(t.id, o.item));
                    }
    }
}

TEST_CASE("town files: building from bought parts and selling it never gains") {
    Place h(shippedTown());
    nothingBuiltPays(h);
}

TEST_CASE("town files: nor does it with \"Prices Fall\" off") {
    Place h(shippedTown());
    h.data.rules.pricesFall = false;
    nothingBuiltPays(h);
}

TEST_CASE("town files: raids of nothing but trading never leave you richer") {
    for (u64 seed = 1; seed <= 5; ++seed) {
        Place h(shippedTown(), 200, seed);
        h.town.earn(5000);
        const i64 before = h.town.money();
        Dice dice(seed, "trader");
        const auto pick = [&](const auto& all) -> const auto& { return all[static_cast<size_t>(dice.between(0, static_cast<int>(all.size()) - 1))]; };
        for (int i = 0; i < 1500; ++i) {
            const Trader& t = pick(h.data.traders);
            if (dice.between(0, 30) == 0) h.town.raidOver();
            else if (dice.between(0, 1) == 0) h.town.buy(t.id, pick(t.sells).item, dice.between(1, 8));
            else if (const std::map<std::string, int> all = h.all(); !all.empty()) h.town.sell(t.id, std::next(all.begin(), dice.between(0, static_cast<int>(all.size()) - 1))->first, dice.between(1, 8));
            REQUIRE(h.town.money() <= before);
        }
        for (const auto& [item, n] : h.all())
            for (const Trader& t : h.data.traders) h.town.sell(t.id, item, n);
        CHECK(h.town.money() < before);
    }
}

// --- Mistakes in the files ----------------------------------------------------------------------

TEST_CASE("town files: a mistake is refused, names the place, and changes nothing") {
    TownFiles f = smallTown();
    struct Mistake { bool market; std::string from, to, place, what; };
    const Mistake mistakes[] = {
        // Unknown items
        {true, R"("nail": 10, "plank": 4)", R"("nial": 10, "plank": 4)", "worth", "nial"},
        {true, R"("buys": ["scrap", "radio"])", R"("buys": ["scarp"])", "smith", "scarp"},
        {true, R"({"item": "coil", "stock")", R"({"item": "coyl", "stock")", "smith", "coyl"},
        {true, R"("wants": {"soup": 3})", R"("wants": {"soap": 3})", "supper", "soap"},
        {true, R"("gives": {"lamp": 1})", R"("gives": {"lump": 1})", "supper", "lump"},
        {false, R"("cost": {"nail": 5, "coil": 1})", R"("cost": {"nial": 5})", "bench level 2", "nial"},
        {false, R"("makes": "radio")", R"("makes": "radar")", "recipe", "radar"},
        {false, R"("drawing": "sketch")", R"("drawing": "skech")", "radio", "skech"},
        {false, R"("cost": {"nail": 2})", R"("cost": {"nial": 2})", "coil", "nial"},
        // Unknown workshops and levels that are not there
        {true, R"("workshops": {"bench": 2})", R"("workshops": {"bank": 2})", "smith, coil", "bank"},
        {true, R"("workshops": {"bench": 2})", R"("workshops": {"bench": 4})", "smith, coil", "level 4"},
        {true, R"("needs": {"raids": 1})", R"("needs": {"workshops": {"shed": 3}})", "beacon", "level 3"},
        {false, R"("workshops": {"bench": 2})", R"("workshops": {"bank": 1})", "shed", "bank"},
        {false, R"("makes": "lamp", "workshop": "bench")", R"("makes": "lamp", "workshop": "bank")", "lamp", "bank"},
        {false, R"("level": 2, "drawing")", R"("level": 4, "drawing")", "radio", "level 4"},
        {false, R"("level": 2, "drawing")", R"("level": 0, "drawing")", "radio", "level"},
        {false, R"("name": "Bench", "start": 1)", R"("name": "Bench", "start": 4)", "bench", "level"},
        // Entries nobody reads
        {true, R"("Prices Fall")", R"("Price Falls")", "rules", "Price Falls"},
        {true, R"("rules")", R"("extra": 1, "rules")", "file", "extra"},
        {true, R"("name": "Smith")", R"("name": "Smith", "nmae": 1)", "smith", "nmae"},
        {true, R"("chance")", R"("chanse")", "cook, soup", "chanse"},
        {true, R"("needs": {"raids": 2})", R"("needs": {"raid": 2})", "smith, lamp", "raid"},
        {true, R"("morale": 6)", R"("moral": 6)", "roof", "moral"},
        {true, R"({"at": 10, )", R"({"at": 10, "of": 1, )", "morale", "of"},
        {false, R"("name": "Shed")", R"("name": "Shed", "size": 2)", "shed", "size"},
        {false, R"("gives": "Radios")", R"("gives": "Radios", "coin": 2)", "bench level 2", "coin"},
        {false, R"("money": 5, "something new")", R"("money": 5, "something")", "lamp", "something"},
        // Numbers
        {true, R"("Start Money": 100)", R"("Start Money": -1)", "rules", "Start Money"},
        {true, R"("Start Money": 100)", R"("Start Money": 1.5)", "rules", "Start Money"},
        {true, R"("Open Contracts": 9)", R"("Open Contracts": -9)", "rules", "Open Contracts"},
        {true, R"("Fall Per Stack": 0.2)", R"("Fall Per Stack": -0.2)", "rules", "Fall Per Stack"},
        {true, R"("Lowest Pay": 0.4)", R"("Lowest Pay": 1.4)", "rules", "Lowest Pay"},
        {true, R"("Stacks Forgotten Each Raid": 1)", R"("Stacks Forgotten Each Raid": -1)", "rules", "Stacks Forgotten Each Raid"},
        {true, R"("nail": 10, "plank": 4)", R"("nail": -10, "plank": 4)", "worth", "nail"},
        {true, R"("nail": 10, "plank": 4)", R"("nail": 0, "plank": 4)", "worth", "nail"},
        {true, R"("nail": 10, "plank": 4)", R"("nail": 5000000000, "plank": 4)", "worth", "nail"},
        {true, R"("stock": [10, 10])", R"("stock": [-1, 10])", "smith, nail", "between"},
        {true, R"("stock": [10, 10])", R"("stock": [10, 9])", "smith, nail", "between"},
        {true, R"("stock": [10, 10])", R"("stock": [0, 0])", "smith, nail", "between"},
        {true, R"("chance": 0.5)", R"("chance": -0.5)", "cook, soup", "chance"},
        {true, R"("chance": 0.5)", R"("chance": 1.5)", "cook, soup", "chance"},
        {true, R"("price": 9)", R"("price": -9)", "smith, plank", "price"},
        {true, R"("needs": {"raids": 2})", R"("needs": {"raids": -2})", "smith, lamp", "raids"},
        {true, R"("morale": 6)", R"("morale": -6)", "roof", "morale"},
        {true, R"("money": 30)", R"("money": -30)", "roof", "money"},
        {true, R"("wants": {"soup": 3})", R"("wants": {"soup": -3})", "supper", "soup"},
        {true, R"("wants": {"soup": 3})", R"("wants": {})", "supper", "nothing"},
        {false, R"("money": 40)", R"("money": -40)", "bench level 2", "money"},
        {false, R"("cost": {"nail": 5, "coil": 1})", R"("cost": {"nail": 0})", "bench level 2", "nail"},
        {false, R"("cost": {"nail": 2})", R"("cost": {})", "coil", "nothing"},
        {false, R"("count": 4)", R"("count": 0)", "recipe", "count"},
        // Money from nothing
        {true, R"("Traders Pay": 0.5, "Traders Ask": 1.5)", R"("Traders Pay": 0.9, "Traders Ask": 0.8)", "traders", "pay more than they ask"},
        {true, R"("price": 9)", R"("price": 1)", "smith", "plank"},
        {true, R"("stock": [3, 3], "price": 9)", R"("stock": [3, 3]}, {"item": "relic", "stock": [1, 1])", "smith, relic", "worth"},
        // A core only comes from a wreck
        {true, R"({"item": "plank", "stock": [3, 3], "price": 9})", R"({"item": "heart", "stock": [1, 1], "price": 9})", "smith, heart", "no trader sells"},
        // Twice, or without a name
        {true, R"("id": "cook")", R"("id": "smith")", "smith", "twice"},
        {true, R"("id": "cook")", R"("id": "")", "trader", "no id"},
        {true, R"("id": "supper")", R"("id": "roof")", "roof", "twice"},
        {true, R"({"item": "plank", "stock": [3, 3], "price": 9})", R"({"item": "nail", "stock": [3, 3]})", "smith, nail", "twice"},
        {false, R"("id": "shed")", R"("id": "bench")", "bench", "twice"},
        {false, R"("id": "nails", )", R"("id": "coil", )", "coil", "twice"},
        // Morale
        {true, R"({"at": 25, )", R"({"at": 10, )", "morale", "rise"},
        {true, R"({"at": 0, )", R"({"at": 1, )", "morale", "start at 0"},
        {true, R"([{"at": 0, "name": "Low"}, {"at": 10, "name": "Fine"}, {"at": 25, "name": "High"}])", "[]", "morale", "no steps"},
    };
    const TownData old = f.data;
    for (const Mistake& m : mistakes) {
        INFO(m.to);
        // Other numbers in front, which must not get through either.
        std::string market = swapped(kSmallMarket, R"("bead")", R"("pearl")"), workshop = kSmallWorkshop;
        (m.market ? market : workshop) = swapped(m.market ? market : workshop, m.from, m.to);
        std::string error;
        CHECK_FALSE(f.data.parse(market, workshop, f.items, &error));
        INFO(error);
        CHECK(error.find(m.market ? "market.json" : "workshop.json") != std::string::npos);
        CHECK(error.find(m.place) != std::string::npos);
        CHECK(error.find(m.what) != std::string::npos);
        CHECK(f.data.rules.coin == "bead");
        CHECK(f.data.worth == old.worth);
        CHECK(f.data.traders.size() == old.traders.size());
        CHECK(f.data.contracts.size() == old.contracts.size());
        CHECK(f.data.morale.size() == old.morale.size());
        CHECK(f.data.workshops.size() == old.workshops.size());
        CHECK(f.data.recipes.size() == old.recipes.size());
    }
    for (const char* broken : {"", "{", "[]", "{}", "3"}) {
        CHECK_FALSE(f.data.parse(broken, kSmallWorkshop, f.items));
        CHECK_FALSE(f.data.parse(kSmallMarket, broken, f.items));
    }
    CHECK(f.data.rules.coin == "bead");
}

TEST_CASE("town files: something missing or of the wrong sort names its place too") {
    TownFiles f = smallTown();
    struct Mistake { bool market; std::string from, to, place; };
    const Mistake mistakes[] = {
        {true, R"("name": "Smith", )", "", "smith"},
        {true, R"("chance": 0.5)", R"("chance": "often")", "soup"},
        {true, R"("Prices Fall": true)", R"("Prices Fall": 1)", "rules"},
        {true, R"("stock": [10, 10])", R"("stock": [10])", "nail"},
        {true, R"("name": "Supper", )", "", "supper"},
        {false, R"("gives": "Radios", )", "", "bench"},
        {false, R"("workshop": "shed", )", "", "soup"},
    };
    for (const Mistake& m : mistakes) {
        std::string error;
        CHECK_FALSE(f.data.parse(m.market ? swapped(kSmallMarket, m.from, m.to) : kSmallMarket, m.market ? kSmallWorkshop : swapped(kSmallWorkshop, m.from, m.to), f.items, &error));
        INFO(m.from, " -> ", m.to, ": ", error);
        CHECK(error.find(m.place) != std::string::npos);
    }
}

// --- Prices -------------------------------------------------------------------------------------

TEST_CASE("prices: asked is rounded up, paid is rounded down") {
    Place h;
    CHECK(h.town.askPrice("smith", "nail") == 15);
    CHECK(h.town.askPrice("smith", "plank") == 9); // a price of its own
    CHECK(h.town.askPrice("cook", "soup") == 8);   // 7.5
    CHECK(h.town.askPrice("cook", "nail") == 0);
    CHECK(h.town.askPrice("nobody", "nail") == 0);
    CHECK(h.town.payPrice("smith", "nail") == 5);
    CHECK(h.town.payPrice("smith", "radio") == 40); // 40.5
    CHECK(h.town.payPrice("cook", "soup") == 2);    // 2.5
    CHECK(h.town.payPrice("smith", "soup") == 0);
    CHECK(h.town.payPrice("smith", "relic") == 0);
    CHECK(h.town.payPrice("nobody", "nail") == 0);
    CHECK(h.town.coins(1) == "1 bead");
    CHECK(h.town.coins(0) == "0 beads");
}

TEST_CASE("prices: fall with every one sold, down to the lowest, and come back a stack a raid") {
    Place h;
    h.give({{"nail", 60}});
    const auto now = [&] { return h.town.payPrice("smith", "nail"); };
    CHECK(h.town.sell("smith", "nail", 12).money == 5 + 10 * 4 + 3); // 5, then 4.9 to 4.0, then 3.9
    CHECK(now() == 3);
    CHECK(h.town.payPrice("cook", "nail") == 5); // another trader has had none
    h.town.raidOver();
    CHECK(now() == 4); // 2 of the 12 are left
    h.town.raidOver();
    CHECK(now() == 5);
    CHECK(h.town.sell("smith", "nail", 48).money == 5 + 10 * 4 + 10 * 3 + 27 * 2);
    CHECK(now() == 2); // never below 0.4 of 5
    for (int raid = 1; raid <= 4; ++raid) h.town.raidOver(); // 8 left
    CHECK(now() == 4);
    h.town.raidOver();
    CHECK(now() == 5);
}

TEST_CASE("prices: stay the same with \"Prices Fall\" off") {
    Place h;
    h.data.rules.pricesFall = false;
    h.give({{"nail", 60}});
    CHECK(h.town.sell("smith", "nail", 60).money == 300);
    CHECK(h.town.payPrice("smith", "nail") == 5);
}

TEST_CASE("prices: what the shipped files pay is right to the coin") {
    Place h(shippedTown(), 200);
    REQUIRE(h.data.rules.pay == doctest::Approx(0.5));
    REQUIRE(h.data.rules.fallPerStack == doctest::Approx(0.2));
    REQUIRE(h.data.rules.payLeast == doctest::Approx(0.4));
    for (const auto& [item, worth] : h.data.worth) {
        if (h.items.find(item)->kind == ItemKind::Ammo) continue; // nobody buys it
        const auto t = std::find_if(h.data.traders.begin(), h.data.traders.end(), [&, &id = item](const Trader& x) { return h.data.buys(x, *h.items.find(id)); });
        REQUIRE(t != h.data.traders.end());
        const i64 stack = h.items.find(item)->stack;
        for (int sold = 0; sold < 40; ++sold) {
            // What is worth a coin at first never falls to nothing.
            const i64 want = std::max<i64>(worth * std::max(10 * stack - 2 * sold, 4 * stack) / (20 * stack), worth >= 2 ? 1 : 0);
            INFO(item, " after ", sold);
            CHECK(h.town.payPrice(t->id, item) == want);
            if (want == 0) break;
            h.give({{item, 1}});
            h.town.sell(t->id, item, 1);
        }
    }
}

TEST_CASE("prices: shares that floats can't hold don't cost a coin") {
    Place h;
    h.data.rules.pricesFall = false;
    for (const int worth : {10, 100, 1000, 1000000}) {
        INFO("worth ", worth);
        h.data.worth["nail"] = worth;
        for (const int tenths : {1, 3, 6, 7, 9}) {
            INFO("pay 0.", tenths);
            h.data.rules.pay = static_cast<decltype(h.data.rules.pay)>(tenths) / 10;
            CHECK(h.town.payPrice("smith", "nail") == worth / 10 * tenths);
        }
        for (const int tenths : {11, 12, 13, 14, 17}) {
            INFO("ask ", tenths, " tenths");
            h.data.rules.ask = static_cast<decltype(h.data.rules.ask)>(tenths) / 10;
            CHECK(h.town.askPrice("smith", "nail") == worth / 10 * tenths);
        }
    }
}

TEST_CASE("trade: a quote says what the trade then does") {
    for (u64 seed = 1; seed <= 6; ++seed) {
        Place h(shippedTown(), 60, seed);
        Dice dice(seed, "quotes");
        int bought = 0, sold = 0;
        for (int i = 0; i < 1000; ++i) {
            if (dice.between(0, 20) == 0) h.town.raidOver(), h.town.earn(200);
            const Trader& t = h.data.traders[static_cast<size_t>(dice.between(0, 2))];
            const std::string item = dice.between(0, 1) == 0 ? t.sells[static_cast<size_t>(dice.between(0, static_cast<int>(t.sells.size()) - 1))].item
                                                             : h.items.items[static_cast<size_t>(dice.between(0, static_cast<int>(h.items.items.size()) - 1))].id;
            const int many[] = {-1, 0, 1, 2, 5, 12, INT_MAX}, count = many[dice.between(0, 6)];
            const bool buy = dice.between(0, 1) == 0;
            if (!buy && dice.between(0, 1) == 0) h.store.add(h.items, item, dice.between(1, 20));
            const Deal quote = buy ? h.town.quoteBuy(t.id, item, count) : h.town.quoteSell(t.id, item, count);
            const i64 money = h.town.money();
            const int had = h.has(item), stock = h.town.stock(t.id, item);
            const Deal deal = buy ? h.town.buy(t.id, item, count) : h.town.sell(t.id, item, count);
            INFO(std::string(buy ? "buy " : "sell "), count, " ", item, " at ", t.id);
            REQUIRE(deal.count == quote.count);
            REQUIRE(deal.money == quote.money);
            REQUIRE(deal.why == quote.why);
            REQUIRE(deal.count >= 0);
            REQUIRE(deal.count <= std::max(count, 0));
            if (count > 0) REQUIRE((deal.count == count) == deal.why.empty());
            REQUIRE(h.town.money() == money + (buy ? -deal.money : deal.money));
            REQUIRE(h.has(item) == had + (buy ? deal.count : -deal.count));
            REQUIRE(h.town.stock(t.id, item) == stock - (buy ? deal.count : 0));
            bought += buy ? deal.count : 0;
            sold += buy ? 0 : deal.count;
        }
        CHECK(bought > 10);
        CHECK(sold > 20);
    }
}

TEST_CASE("trade: an exchange over the table costs what its parts do, and is made whole or not at all") {
    for (u64 seed = 1; seed <= 4; ++seed) {
        Place h(shippedTown(), 12, seed);
        Dice dice(seed, "table");
        int made = 0, no = 0;
        for (int i = 0; i < 600; ++i) {
            if (dice.between(0, 20) == 0) h.town.raidOver(), h.town.earn(150);
            if (dice.between(0, 3) == 0)
                for (Stack& s : h.store.slots) s = {}; // or it is full of what nobody wants
            const Trader& t = h.data.traders[static_cast<size_t>(dice.between(0, 2))];
            Counter on;
            for (int k = dice.between(0, 2); k > 0; --k) on.take[t.sells[static_cast<size_t>(dice.between(0, static_cast<int>(t.sells.size()) - 1))].item] = dice.between(1, 4);
            for (int k = dice.between(0, 2); k > 0; --k) {
                const std::string item = h.items.items[static_cast<size_t>(dice.between(0, static_cast<int>(h.items.items.size()) - 1))].id;
                if (on.take.count(item) || (dice.between(0, 5) > 0 && h.town.payPrice(t.id, item) <= 0)) continue;
                on.give[item] = dice.between(1, 6);
                if (dice.between(0, 3) > 0) h.home.add(item, on.give[item]);
            }
            i64 worth = 0, price = 0;
            for (const auto& [item, n] : on.give) worth += h.town.quoteSell(t.id, item, n).money;
            for (const auto& [item, n] : on.take) price += static_cast<i64>(h.town.askPrice(t.id, item)) * n;
            const Json before = stateOf(h.town);
            const i64 money = h.town.money();
            std::map<std::string, int> had, stock;
            for (const ItemDef& d : h.items.items) had[d.id] = h.has(d.id), stock[d.id] = h.town.stock(t.id, d.id);
            const Exchange said = h.town.quote(t.id, on), e = h.town.exchange(t.id, on);
            if (!said) REQUIRE(e.why == said.why);
            if (!e) {
                REQUIRE_FALSE(e.why.empty());
                REQUIRE(stateOf(h.town) == before);
                for (const auto& [item, n] : had) REQUIRE(h.has(item) == n);
                ++no;
                continue;
            }
            REQUIRE(e.worth == worth);
            REQUIRE(e.price == price);
            REQUIRE(h.town.money() == money + worth - price);
            REQUIRE(h.town.money() >= 0);
            for (const auto& [item, n] : had) {
                const int in = on.take.count(item) ? on.take.at(item) : 0, out = on.give.count(item) ? on.give.at(item) : 0;
                REQUIRE(h.has(item) == n + in - out);
                REQUIRE(h.town.stock(t.id, item) == stock[item] - in);
            }
            ++made;
        }
        CHECK(made > 40);
        CHECK(no > 40);
    }
}

TEST_CASE("trade: as many as there are, as you can pay and as fit") {
    Place h(smallTown(), 1);
    CHECK(h.town.quoteBuy("smith", "nail", INT_MAX).count == 6); // 100 beads
    CHECK(h.town.quoteBuy("smith", "nail", INT_MAX).why == "You don't have the money");
    h.town.earn(1000);
    CHECK(h.town.quoteBuy("smith", "nail", 10).why.empty());
    CHECK(h.town.quoteBuy("smith", "nail", 11).count == 10);
    CHECK(h.town.quoteBuy("smith", "nail", 11).why == "There are no more of them");
    h.give({{"nail", 7}});
    CHECK(h.town.quoteBuy("smith", "nail", 10).count == 3);
    CHECK(h.town.buy("smith", "nail", 10).why == "There is no room for it in your storage");
    CHECK(h.has("nail") == 10);
    CHECK(h.town.stock("smith", "nail") == 7);
    CHECK(h.town.sell("smith", "nail", INT_MAX).count == 10);
    CHECK_FALSE(h.town.buy("smith", "nail", 0));
    CHECK_FALSE(h.town.sell("smith", "nail", INT_MIN));
}

TEST_CASE("trade: money stays between nothing and the most a purse holds") {
    Place h;
    h.town.earn(LLONG_MAX);
    const i64 most = h.town.money();
    CHECK(most > 0);
    h.town.earn(1);
    CHECK(h.town.money() == most);
    h.give({{"nail", 1}});
    refused(h, "Your purse is full", [&] { return h.town.sell("smith", "nail", 1).why; });
    h.town.earn(LLONG_MIN);
    CHECK(h.town.money() == 0);
}

// --- Stock --------------------------------------------------------------------------------------

TEST_CASE("stock: the same seed and raid give the same, whatever was bought before") {
    Place a(shippedTown(), 40, 7), b(shippedTown(), 40, 7), c(shippedTown(), 40, 8);
    int other = 0;
    for (int raid = 0; raid < 30; ++raid) {
        for (const Trader& t : a.data.traders)
            for (const Offer& o : t.sells) {
                INFO("raid ", raid, ", ", o.item);
                CHECK(a.town.stock(t.id, o.item) == b.town.stock(t.id, o.item));
                other += a.town.stock(t.id, o.item) != c.town.stock(t.id, o.item) ? 1 : 0;
            }
        a.town.earn(500);
        a.town.buy("breaker", "bolts", 99);
        a.town.buy("gunsmith", "bodkin", 1);
        for (Place* h : {&a, &b, &c}) h->town.raidOver();
    }
    CHECK(other > 100);
}

TEST_CASE("stock: inside its limits, as often as its chance, and never more bought than there is") {
    Place h(smallTown(), 40);
    int there = 0;
    std::set<int> seen;
    for (int raid = 0; raid < 1000; ++raid) {
        const int n = h.town.stock("cook", "soup");
        CHECK((n == 0 || (n >= 2 && n <= 6)));
        there += n > 0 ? 1 : 0;
        seen.insert(n);
        h.town.earn(1000);
        CHECK(h.town.buy("cook", "soup", 4).count == std::min(n, 4));
        CHECK(h.town.buy("cook", "soup", 99).count == std::max(n - 4, 0));
        CHECK(h.town.stock("cook", "soup") == 0);
        CHECK(h.town.quoteBuy("cook", "soup", 1).why == "Sold out until after the next raid");
        h.store.slots.assign(40, {});
        h.town.raidOver();
    }
    CHECK(there > 440);
    CHECK(there < 560);
    CHECK(seen == std::set<int>{0, 2, 3, 4, 5, 6});
}

TEST_CASE("stock: an offer that needs something comes with the raid after it") {
    Place h;
    h.town.earn(1000);
    CHECK(h.town.stock("smith", "lamp") == 0);
    h.town.raidOver();
    CHECK(h.town.stock("smith", "lamp") == 0);
    h.town.raidOver();
    CHECK(h.town.stock("smith", "lamp") == 1);

    CHECK(h.town.stock("smith", "coil") == 0);
    h.give({{"nail", 5}, {"coil", 1}});
    REQUIRE(h.town.upgrade("bench"));
    CHECK(h.town.stock("smith", "coil") == 0);
    h.town.raidOver();
    CHECK(h.town.stock("smith", "coil") == 2);

    CHECK(h.town.stock("smith", "sketch") == 0);
    h.give({{"lamp", 1}});
    REQUIRE(h.town.deliver("beacon"));
    h.town.raidOver();
    CHECK(h.town.stock("smith", "sketch") == 1);
}

// --- Contracts ----------------------------------------------------------------------------------

TEST_CASE("contracts: as many as the rules say, none twice, and only those whose needs are met") {
    for (u64 seed = 1; seed <= 20; ++seed) {
        Place h(shippedTown(), 200, seed);
        Dice dice(seed, "contracts");
        for (int raid = 0; raid < 60; ++raid) {
            const std::vector<std::string> up = h.town.contracts();
            REQUIRE(up.size() == 3);
            CHECK(std::set<std::string>(up.begin(), up.end()).size() == 3);
            for (const std::string& id : up) {
                CHECK(h.town.met(h.data.contract(id)->needs));
                if (dice.between(0, 2) != 0) continue;
                h.give(h.data.contract(id)->wants);
                CHECK(h.town.deliver(id));
                CHECK_FALSE(isUp(h.town, id));
            }
            h.store.slots.assign(200, {});
            h.town.raidOver();
        }
    }
}

TEST_CASE("contracts: one that comes only once never returns, others do") {
    Place h;
    REQUIRE(isUp(h.town, "supper"));
    CHECK_FALSE(isUp(h.town, "beacon")); // after the first raid
    CHECK_FALSE(isUp(h.town, "choir"));
    h.give({{"soup", 3}, {"nail", 4}, {"plank", 2}});
    REQUIRE(h.town.deliver("supper"));
    REQUIRE(h.town.deliver("roof"));
    CHECK(h.town.contracts().empty()); // nothing new before the next raid
    h.town.raidOver();
    CHECK(isUp(h.town, "roof"));
    CHECK(isUp(h.town, "beacon"));
    CHECK(isUp(h.town, "choir"));
    for (int raid = 0; raid < 20; ++raid) {
        CHECK_FALSE(isUp(h.town, "supper"));
        h.town.raidOver();
    }
}

TEST_CASE("contracts: take exactly their goods, and give even when the storage is full") {
    Place h(smallTown(), 3);
    h.give({{"soup", 7}, {"nail", 10}});
    CHECK(h.town.deliver("supper"));
    CHECK(h.has("soup") == 4);
    CHECK(h.has("nail") == 10);
    CHECK(h.has("lamp") == 1);
    CHECK(h.town.money() == 110);
    CHECK(h.town.contractsDone() == 1);

    Place full(smallTown(), 2);
    full.give({{"soup", 4}, {"nail", 10}});
    CHECK(full.town.deliver("supper"));
    CHECK(full.all() == std::map<std::string, int>{{"soup", 1}, {"nail", 10}, {"lamp", 1}});
}

TEST_CASE("morale: rises step by step, with news only at a new step") {
    Place h;
    CHECK(h.town.moraleName() == "Low");
    h.give({{"soup", 3}, {"nail", 4}, {"plank", 2}, {"lamp", 1}});
    REQUIRE(h.town.deliver("roof"));
    CHECK(h.town.morale() == 6);
    CHECK(h.town.moraleName() == "Low");
    REQUIRE(h.town.news.size() == 1);
    CHECK(h.town.news[0].type == TownNews::Type::Contract);
    CHECK(h.town.news[0].text == "Done: A roof");
    CHECK_FALSE(h.town.news[0].something());
    REQUIRE(h.town.deliver("supper"));
    CHECK(h.town.morale() == 10);
    CHECK(h.town.moraleName() == "Fine");
    REQUIRE(h.town.news.size() == 3);
    CHECK(h.town.news[2].type == TownNews::Type::Morale);
    CHECK(h.town.news[2].text == "Town morale is now \"Fine\"");
    h.town.raidOver();
    REQUIRE(h.town.deliver("beacon"));
    CHECK(h.town.morale() == 30);
    CHECK(h.town.moraleName() == "High");
}

// --- Workshops ----------------------------------------------------------------------------------

TEST_CASE("workshops: a level costs its goods and money, and stops at the highest") {
    Place h;
    CHECK(h.town.level("bench") == 1);
    CHECK(h.town.level("shed") == 0);
    CHECK(h.town.level("nowhere") == 0);
    CHECK(h.town.next("nowhere") == nullptr);
    h.give({{"nail", 8}, {"coil", 2}, {"plank", 3}, {"lamp", 1}});
    REQUIRE(h.town.upgrade("bench"));
    CHECK(h.all() == std::map<std::string, int>{{"nail", 3}, {"coil", 1}, {"plank", 3}, {"lamp", 1}});
    CHECK(h.town.money() == 60);
    REQUIRE(h.town.news.size() == 1);
    CHECK(h.town.news[0].type == TownNews::Type::Level);
    CHECK(h.town.news[0].text == "Bench is now level 2");
    CHECK(h.town.news[0].something());

    CHECK(h.town.canUpgrade("bench").why == "Needs town morale \"Fine\"");
    h.give({{"soup", 3}, {"nail", 4}, {"plank", 2}});
    REQUIRE(h.town.deliver("roof"));
    REQUIRE(h.town.deliver("supper"));
    REQUIRE(h.town.upgrade("bench"));
    CHECK(h.town.next("bench") == nullptr);
    CHECK(h.town.canUpgrade("bench").why == "This is the highest level");
}

TEST_CASE("workshops: the highest level that names a number counts") {
    Place h;
    h.town.earn(1000);
    h.give({{"nail", 9}, {"coil", 1}, {"plank", 4}, {"soup", 3}, {"lamp", 1}});
    CHECK(h.town.number("Speed", 9) == 1.0f);
    CHECK(h.town.number("Light", 3) == 3.0f);
    CHECK(h.town.number("Room", 4) == 4.0f);
    REQUIRE(h.town.upgrade("shed"));
    REQUIRE(h.town.deliver("roof"));
    REQUIRE(h.town.deliver("supper"));
    REQUIRE(h.town.upgrade("bench"));
    CHECK(h.town.number("Speed", 9) == 2.0f);
    CHECK(h.town.number("Light", 3) == 5.0f);
    CHECK(h.town.number("Room", 4) == 7.0f);
    REQUIRE(h.town.upgrade("bench"));
    CHECK(h.town.number("Speed", 9) == 2.0f); // level 3 says nothing about it
    CHECK(h.town.number("Light", 3) == 8.0f);
}

// --- Drawings -----------------------------------------------------------------------------------

TEST_CASE("drawings: you choose, it is used up, and stays learned") {
    Place h;
    h.give({{"sketch", 1}});
    h.give({{"sketch", 1}});
    CHECK(h.town.teaches("sketch").size() == 3);
    CHECK(h.town.teaches("").empty());
    CHECK_FALSE(h.town.knows(*h.data.recipe("radio")));
    CHECK(h.town.knows(*h.data.recipe("lamp")));
    REQUIRE(h.town.study("sketch", "radio") == h.data.recipe("radio"));
    CHECK(h.has("sketch") == 1);
    CHECK(h.town.knows(*h.data.recipe("radio")));
    REQUIRE(h.town.news.size() == 1);
    CHECK(h.town.news[0].type == TownNews::Type::Learned);
    CHECK(h.town.news[0].text == "Learned to build: Radio");
    CHECK(h.town.news[0].something());
    refused(h, "This drawing does not teach that", [&] { std::string why; h.town.study("sketch", "radio", &why); return why; });
    for (int raid = 0; raid < 5; ++raid) h.town.raidOver();
    CHECK(h.town.knows(*h.data.recipe("radio")));
}

TEST_CASE("drawings: one drawing teaches a gun part, and its third tier with it") {
    Place h(shippedTown(), 40);
    const Recipe &two = *h.data.recipe("halyard_barrel_long"), &three = *h.data.recipe("halyard_barrel_long_3"), &one = *h.data.recipe("halyard_barrel_long_1");
    CHECK(h.town.knows(one));
    CHECK_FALSE(h.town.knows(two));
    CHECK_FALSE(h.town.knows(three));
    CHECK((one.level == 1 && two.level == 2 && three.level == 3));
    CHECK(three.drawing == "weapon_drawing");
    for (const Recipe* r : h.town.teaches("weapon_drawing")) CHECK(r->with.empty()); // never a drawing for the third alone
    h.give({{"weapon_drawing", 1}});
    REQUIRE(h.town.study("weapon_drawing", "halyard_barrel_long") == &two);
    CHECK(h.town.knows(two));
    CHECK(h.town.knows(three));
    CHECK_FALSE(h.town.knows(*h.data.recipe("halyard_barrel_muffled_3")));
    // The specials come from what only the Gantry leaves.
    CHECK(h.town.teaches("beam_emitter").size() == kWeaponCount);
}

TEST_CASE("drawings: by chance, each one once, until nothing is left") {
    std::set<std::string> first;
    for (u64 seed = 1; seed <= 20; ++seed) {
        Place h(smallTown(), 40, seed), again(smallTown(), 40, seed);
        std::set<const Recipe*> learned;
        for (Place* x : {&h, &again}) {
            x->data.rules.chooseFromDrawing = false;
            for (int i = 0; i < 4; ++i) x->give({{"sketch", 1}});
        }
        for (int i = 0; i < 3; ++i) {
            const Recipe* r = h.town.study("sketch", "");
            REQUIRE(r != nullptr);
            CHECK(again.town.study("sketch", "")->id == r->id);
            if (i == 0) first.insert(r->id);
            learned.insert(r);
        }
        CHECK(learned.size() == 3);
        CHECK(h.town.teaches("sketch").empty());
        refused(h, "There is nothing more to learn from it", [&] { std::string why; h.town.study("sketch", "", &why); return why; });
        CHECK(h.has("sketch") == 1);
    }
    CHECK(first.size() == 3);
}

// --- Building -----------------------------------------------------------------------------------

TEST_CASE("building: costs its parts as often as you build, and makes its count") {
    Place h;
    h.give({{"nail", 10}, {"coil", 4}, {"plank", 6}});
    REQUIRE(h.town.build("lamp", 3));
    CHECK(h.all() == std::map<std::string, int>{{"nail", 1}, {"coil", 1}, {"plank", 6}, {"lamp", 3}});
    CHECK(h.town.money() == 85);
    REQUIRE(h.town.upgrade("shed"));
    REQUIRE(h.town.build("soup", 4));
    CHECK(h.has("soup") == 16);
    CHECK(h.has("plank") == 0);
}

TEST_CASE("building: news only for the first, and only where it counts as something new") {
    Place h;
    h.give({{"nail", 9}, {"coil", 3}, {"plank", 4}});
    REQUIRE(h.town.upgrade("shed"));
    h.town.news.clear();
    REQUIRE(h.town.build("lamp"));
    REQUIRE(h.town.news.size() == 1);
    CHECK(h.town.news[0].type == TownNews::Type::FirstBuilt);
    CHECK(h.town.news[0].text == "Built your first Lamp");
    CHECK(h.town.news[0].something());
    REQUIRE(h.town.build("lamp"));
    REQUIRE(h.town.build("soup"));
    CHECK(h.town.news.size() == 1);
}

TEST_CASE("building: in a full storage, into the room the parts leave") {
    Place h(smallTown(), 2);
    h.give({{"nail", 10}, {"coil", 1}});
    CHECK(h.town.build("lamp"));
    CHECK(h.all() == std::map<std::string, int>{{"nail", 7}, {"lamp", 1}});
}

TEST_CASE("building: a refusal for want of room leaves every slot as it was") {
    Place h(smallTown(), 3);
    h.store.slots = {{"nail", 5}, {"nail", 10}, {"coil", 2}};
    refused(h, "There is no room for it in your storage", [&] { return h.town.build("lamp").why; });
    // Over its weight, as after a gift.
    h.store.mostKg = 10.0f;
    refused(h, "There is no room for it in your storage", [&] { return h.town.build("lamp").why; });
}

// --- Guns that were lost ------------------------------------------------------------------------

namespace {
// The levels of all guns of a kind in the storage, the lowest first.
std::vector<int> levelsOf(const Place& h, const std::string& gun) {
    std::vector<int> out;
    for (const Stack& s : h.store.slots)
        if (s.item == gun) out.push_back(s.level);
    std::sort(out.begin(), out.end());
    return out;
}
void giveFor(Place& h, const char* recipe, int times) {
    const Recipe& r = *h.data.recipe(recipe);
    for (const Amount& a : r.cost) h.give({{a.item, a.count * times}});
    h.town.earn(static_cast<i64>(r.money) * times);
}
} // namespace

TEST_CASE("lost guns: building one gives its level back, once") {
    Place h(shippedTown());
    h.town.gunLost("scupper", 3);
    CHECK(h.town.lostLevel("scupper") == 3);
    CHECK(h.town.lostLevel("bodkin") == 1);
    giveFor(h, "bodkin", 1);
    REQUIRE(h.town.build("bodkin")); // another gun
    CHECK(levelsOf(h, "bodkin") == std::vector<int>{1});

    // One with parts and rounds lies there already: it stays as it is.
    Stack old{.item = "scupper", .count = 1, .mods = {"scupper_barrel_choke"}, .rounds = 2};
    h.home.giveBack(old);
    giveFor(h, "scupper", 2);
    h.town.news.clear();
    REQUIRE(h.town.build("scupper"));
    CHECK(levelsOf(h, "scupper") == std::vector<int>{1, 3});
    CHECK(std::count(h.store.slots.begin(), h.store.slots.end(), old) == 1);
    REQUIRE(h.town.news.size() == 2); // and the first one built
    CHECK(h.town.news[1].type == TownNews::Type::Upgrade);
    CHECK(h.town.news[1].text == "Scupper shotgun III is rebuilt, at the level it had");
    CHECK(h.town.lostLevel("scupper") == 1);
    REQUIRE(h.town.build("scupper"));
    CHECK(levelsOf(h, "scupper") == std::vector<int>{1, 1, 3});
    CHECK(h.town.news.size() == 2);
}

TEST_CASE("lost guns: several of a kind, the highest level first") {
    Place h(shippedTown());
    for (const int level : {2, 4, 1, 3, 5}) h.town.gunLost("scupper", level); // 1 is nothing to remember, 5 is none
    h.town.gunLost("bolts", 3);
    CHECK(h.town.save()["lost guns"] == Json{{"scupper", {4, 3, 2}}});
    giveFor(h, "scupper", 4);
    REQUIRE(h.town.build("scupper"));
    CHECK(levelsOf(h, "scupper") == std::vector<int>{4});
    REQUIRE(h.town.build("scupper", 3));
    CHECK(levelsOf(h, "scupper") == std::vector<int>{1, 2, 3, 4});
    CHECK_FALSE(h.town.save().contains("lost guns"));
}

TEST_CASE("lost guns: a bought one is level I, and asking or a refusal changes nothing") {
    Place h(shippedTown());
    h.town.gunLost("scupper", 2);
    refused(h, "Needs 8 more Bolts", [&] { return h.town.build("scupper").why; });
    giveFor(h, "scupper", 1);
    const Json before = h.town.save();
    h.town.canBuild("scupper");
    CHECK(h.town.save() == before);
    CHECK(levelsOf(h, "scupper").empty());

    Place q(shippedTown());
    q.town.gunLost("bodkin", 2);
    q.town.earn(100000);
    Json j = q.town.save();
    j["stock"] = {{"gunsmith", {{"bodkin", 1}}}};
    REQUIRE(q.town.load(j));
    REQUIRE(q.town.buy("gunsmith", "bodkin", 1));
    CHECK(levelsOf(q, "bodkin") == std::vector<int>{1});
    CHECK(q.town.lostLevel("bodkin") == 2);
}

TEST_CASE("lost guns: they are in the town's save, and an older save has none") {
    Place h(shippedTown());
    CHECK_FALSE(h.town.save().contains("lost guns"));
    h.town.gunLost("gaff", 2);
    h.town.gunLost("gaff", 4);
    const Json good = Json::parse(h.town.save().dump());
    Place q(shippedTown());
    REQUIRE(q.town.load(good));
    CHECK(q.town.lostLevel("gaff") == 4);
    CHECK(q.town.save()["lost guns"] == Json{{"gaff", {4, 2}}});

    for (const Json& wrong : {Json(), Json("x"), Json(3), Json::array({1, 2}), Json{{"gaff", 3}}, Json{{"gaff", {1}}}, Json{{"gaff", {5}}}, Json{{"gaff", {2.5}}}, Json{{"gaff", {true}}}, Json{{"gaff", {"II"}}}}) {
        CAPTURE(wrong.dump());
        Json j = good;
        j["lost guns"] = wrong;
        std::string error;
        const Json before = q.town.save();
        CHECK_FALSE(q.town.load(j, &error));
        CHECK_FALSE(error.empty());
        CHECK(q.town.save() == before);
    }
    Json j = good;
    j["lost guns"] = {{"gaff", {2, 4}}, {"gone", {3}}, {"bolts", {3}}, {"fid", Json::array()}};
    REQUIRE(q.town.load(j));
    CHECK(q.town.save()["lost guns"] == Json{{"gaff", {4, 2}}});
    j.erase("lost guns");
    REQUIRE(q.town.load(j));
    CHECK(q.town.lostLevel("gaff") == 1);
    q.town.gunLost("gaff", 2);
    q.town.start(3);
    CHECK(q.town.lostLevel("gaff") == 1);
}

// --- Refusals -----------------------------------------------------------------------------------

TEST_CASE("town: whatever is refused changes nothing") {
    Place h(smallTown(), 4);
    const auto buy = [&](const char* trader, const char* item, int n) { return [&h, trader, item, n] { return h.town.buy(trader, item, n).why; }; };
    const auto sell = [&](const char* trader, const char* item, int n) { return [&h, trader, item, n] { return h.town.sell(trader, item, n).why; }; };
    const auto deliver = [&](const char* id) { return [&h, id] { return h.town.deliver(id).why; }; };
    const auto upgrade = [&](const char* id) { return [&h, id] { return h.town.upgrade(id).why; }; };
    const auto build = [&](const char* id, int n) { return [&h, id, n] { return h.town.build(id, n).why; }; };
    const auto study = [&](const char* drawing, const char* id) {
        return [&h, drawing, id] {
            std::string why;
            CHECK(h.town.study(drawing, id, &why) == nullptr);
            return why;
        };
    };
    refused(h, "Not sold here", buy("nobody", "nail", 1));
    refused(h, "Not sold here", buy("cook", "nail", 1));
    refused(h, "Not sold here", buy("smith", "junk", 1));
    refused(h, "", buy("smith", "nail", 0));
    refused(h, "", buy("smith", "nail", -5));
    refused(h, "Sold out until after the next raid", buy("smith", "coil", 1));
    refused(h, "Not bought here", sell("nobody", "nail", 1));
    refused(h, "Not bought here", sell("smith", "soup", 1));
    refused(h, "Not bought here", sell("smith", "relic", 1));
    refused(h, "You have none", sell("smith", "nail", 1));
    refused(h, "This contract is not open", deliver("beacon"));
    refused(h, "This contract is not open", deliver("nothing"));
    refused(h, "Needs 4 more Nail", deliver("roof"));
    refused(h, "There is no such workshop", upgrade("nowhere"));
    refused(h, "Needs 5 more Nail", upgrade("bench"));
    refused(h, "You have no such drawing", study("sketch", "radio"));
    refused(h, "There is nothing more to learn from it", study("nail", "radio"));
    refused(h, "There is nothing more to learn from it", study("", ""));
    refused(h, "This can't be built", build("nothing", 1));
    refused(h, "This can't be built", build("lamp", 0));
    refused(h, "This can't be built", build("lamp", -1));
    refused(h, "This can't be built", build("lamp", INT_MAX));
    refused(h, "Not learned yet. It takes a Sketch", build("radio", 1));
    refused(h, "Needs Shed level 1", build("soup", 1));

    h.give({{"nail", 10}, {"coil", 1}, {"sketch", 1}});
    refused(h, "", sell("smith", "nail", 0));
    refused(h, "", sell("smith", "nail", -5));
    refused(h, "Needs 2 more Plank", deliver("roof"));
    refused(h, "Needs 1 more Coil", build("lamp", 2));
    refused(h, "This drawing does not teach that", study("sketch", "lamp"));
    refused(h, "This drawing does not teach that", study("sketch", ""));
    h.town.earn(-98);
    refused(h, "You don't have the money", buy("smith", "nail", 1));
    refused(h, "Needs 38 beads more", upgrade("bench"));
    refused(h, "Needs 3 beads more", build("lamp", 1));

    h.town.earn(1000);
    h.give({{"lamp", 1}});
    refused(h, "There is no room for it in your storage", buy("smith", "nail", 1));
    h.store.slots[1].count = 2; // coils, so that building one lamp leaves some
    refused(h, "There is no room for it in your storage", build("lamp", 1));
    h.store.slots[3] = {"plank", 5};
    REQUIRE(h.town.upgrade("shed"));
    refused(h, "Needs Bench level 2", upgrade("shed"));
}

TEST_CASE("contracts: delivered straight from the town's own list, the right one is done") {
    Place h(shippedTown());
    Json j = h.town.save();
    j["contracts"] = {"feast", "school", "carpenter"};
    REQUIRE(h.town.load(j));
    h.give(h.data.contract("feast")->wants);
    CHECK(h.town.deliver(h.town.contracts().front()));
    CHECK(h.town.contracts() == std::vector<std::string>{"school", "carpenter"});
    CHECK(h.town.save()["done"] == Json({"feast"}));
}

TEST_CASE("contracts: one that leaves the file makes way for one other, and those that are done for none") {
    Place h(shippedTown());
    Json j = h.town.save();
    j["contracts"] = {"infirmary", "school", "carpenter"};
    REQUIRE(h.town.load(j));
    for (const char* id : {"school", "carpenter"}) {
        h.give(h.data.contract(id)->wants);
        REQUIRE(h.town.deliver(id));
    }
    std::erase_if(h.data.contracts, [](const Contract& c) { return c.id == "infirmary"; });
    h.town.fit();
    CHECK(h.town.contracts().size() == 1);
    h.town.raidOver();
    CHECK(h.town.contracts().size() == 3);
}

TEST_CASE("saving: the town's section begins a new game on nothing, and changes nothing on a mistake") {
    Place h(shippedTown());
    const HomeFile::Section s = townSection(h.town, [] { return u64(77); });
    h.town.earn(500);
    const Json was = s.save();
    Json bad = was;
    bad["morale"] = -1;
    std::string why;
    CHECK_FALSE(s.load(bad, &why));
    CHECK(why.find("morale") != std::string::npos);
    CHECK(s.save() == was);
    CHECK(s.load(Json(), nullptr));
    CHECK(s.save()["seed"] == Json(77));
    CHECK(h.town.money() == h.data.rules.startMoney);
}

// --- Saving -------------------------------------------------------------------------------------

namespace {
// Some raids of a busy player.
void play(Place& h, u64 seed, int steps, const std::function<void()>& between = {}) {
    Dice dice(seed, "player");
    const auto pick = [&](const auto& all) -> const auto& { return all[static_cast<size_t>(dice.between(0, static_cast<int>(all.size()) - 1))]; };
    for (int i = 0; i < steps; ++i) {
        const Trader& t = pick(h.data.traders);
        const std::string item = pick(h.items.items).id, sold = pick(t.sells).item, workshop = pick(h.data.workshops).id, recipe = pick(h.data.recipes).id, drawing = pick(h.data.recipes).drawing;
        const int n = dice.between(1, 6), what = dice.between(0, 9), which = dice.between(0, 99);
        const auto find = [&](const Bill& bill) {
            for (const Amount& a : bill) h.store.add(h.items, a.item, a.count);
        };
        if (what == 0) h.store.slots.assign(h.store.slots.size(), {}), h.town.raidOver(), h.town.earn(400);
        else if (what == 1) find({{item, n}, {drawing, 1}});
        else if (what == 2) find(h.data.recipe(recipe)->cost), h.town.build(recipe);
        else if (what == 3) h.town.buy(t.id, sold, n);
        else if (what == 4) h.town.sell(t.id, item, n);
        else if (what == 5) {
            if (h.town.next(workshop) && n > 2) find(h.town.next(workshop)->cost);
            h.town.upgrade(workshop);
        }
        else if (what == 6) h.town.study(drawing, recipe);
        else if (what == 7) h.town.build(recipe, n);
        else if (!h.town.contracts().empty()) {
            const std::string id = h.town.contracts()[static_cast<size_t>(which) % h.town.contracts().size()];
            if (what == 8) find(h.data.contract(id)->wants);
            h.town.deliver(id);
        }
        if (between) between();
    }
}
} // namespace

TEST_CASE("saving: comes back exactly, through text") {
    Place h(shippedTown(), 120, ~u64{0} - 5); // a seed that needs all its bits
    play(h, 3, 6000);
    h.town.raidOver();
    const Json saved = h.town.save();
    CHECK(h.town.raids() > 100);
    CHECK(saved.at("learned").size() > 5);
    CHECK(saved.at("built").size() > 5);
    CHECK(saved.at("done").size() > 0);
    CHECK(saved.at("sold").size() > 0);
    Place other(shippedTown(), 120, 2);
    play(other, 4, 50);
    std::string error;
    REQUIRE_MESSAGE(other.town.load(Json::parse(saved.dump()), &error), error);
    CHECK(stateOf(other.town) == stateOf(h.town));
    CHECK(other.town.news.empty());
    for (const Trader& t : h.data.traders)
        for (const ItemDef& i : h.items.items) CHECK(other.town.payPrice(t.id, i.id) == h.town.payPrice(t.id, i.id));
}

TEST_CASE("saving: a damaged or missing field is refused and changes nothing") {
    Place h(shippedTown(), 120);
    play(h, 5, 300);
    const Json good = h.town.save();
    const auto bad = [&](const Json& j, const std::string& what) {
        INFO(what);
        std::string error;
        const Json before = h.town.save();
        CHECK_FALSE(h.town.load(j, &error));
        CHECK_FALSE(error.empty());
        CHECK(h.town.save() == before);
    };
    CHECK(good.size() == 14);
    for (const auto& [key, value] : good.items()) {
        Json j = good;
        j.erase(key);
        if (key != "upgrade table") bad(j, key + " is missing"); // older saves have none, see test_upgrades.cpp
        for (const Json& wrong : {Json(), Json("x"), Json::object({{"a", "b"}}), Json::array({1, 2})}) {
            j = good;
            j[key] = wrong;
            bad(j, key + " is " + wrong.dump());
        }
    }
    for (const char* key : {"raids", "money", "morale", "contracts done"})
        for (const Json& wrong : {Json(-1), Json(1.5), Json(true), Json(1e18), Json(~u64{0}), Json(i64{1} << 40)}) {
            Json j = good;
            j[key] = wrong;
            bad(j, std::string(key) + " is " + wrong.dump());
        }
    for (const char* key : {"stock", "sold"}) {
        Json j = good;
        j[key] = {{"breaker", {{"bolts", -1}}}};
        bad(j, std::string("negative ") + key);
        j[key] = {{"breaker", {{"bolts", "many"}}}};
        bad(j, std::string("words for ") + key);
        j[key] = {{"breaker", 3}};
        bad(j, std::string("no items in ") + key);
    }
    Json j = good;
    j["version"] = 2;
    bad(j, "another version");
    j = good;
    j["contracts"] = {"school", "school"};
    bad(j, "a contract twice");
    for (const Json& nothing : {Json(), Json::array(), Json("x"), Json(1), Json::object()}) bad(nothing, nothing.dump());
    CHECK(h.town.load(good));
}

TEST_CASE("saving: numbers that would be cut off or rounded are refused") {
    Place h(shippedTown());
    const Json good = h.town.save();
    const auto refuses = [&](const std::string& key, const Json& value) {
        INFO(key, " = ", value.dump());
        Json j = good;
        j[key] = value;
        CHECK_FALSE(h.town.load(j));
    };
    refuses("version", 1.5);
    refuses("version", true);
    refuses("seed", 1.5);
    refuses("seed", -1);
    for (const char* key : {"stock", "sold"}) {
        refuses(key, {{"breaker", {{"bolts", 2.5}}}});
        refuses(key, {{"breaker", {{"bolts", (i64{1} << 32) + 5}}}});
    }
    refuses("levels", {{"gun_bench", 2.5}});
    refuses("levels", {{"gun_bench", (i64{1} << 32) + 3}});
}

TEST_CASE("saving: what the data no longer knows is left out") {
    Place h;
    h.give({{"nail", 20}, {"sketch", 1}});
    h.town.sell("smith", "nail", 3);
    REQUIRE(h.town.study("sketch", "radio"));
    const Json good = h.town.save();
    Json j = good;
    j["stock"]["gone"] = {{"nail", 3}};
    j["stock"]["smith"]["gone"] = 3;
    j["stock"]["smith"]["soup"] = 3; // an item, but not one that trader has
    j["sold"]["gone"] = {{"nail", 3}};
    j["sold"]["smith"]["gone"] = 3;
    j["contracts"].push_back("gone");
    j["done"].push_back("gone");
    j["levels"]["gone"] = 2;
    j["learned"].push_back("gone");
    j["built"].push_back("gone");
    REQUIRE(h.town.load(j));
    CHECK(h.town.save() == good);
    j["levels"].erase("shed"); // a workshop that is new in the files
    j["levels"]["bench"] = 7;  // one that lost levels
    REQUIRE(h.town.load(j));
    CHECK(h.town.level("shed") == 0);
    CHECK(h.town.level("bench") == 3);
}

TEST_CASE("saving: loading brings no contract that was not there") {
    Place h(shippedTown());
    const std::string id = h.town.contracts()[0];
    h.give(h.data.contract(id)->wants);
    REQUIRE(h.town.deliver(id));
    const std::vector<std::string> up = h.town.contracts();
    CHECK(up.size() == 2);
    REQUIRE(h.town.load(h.town.save()));
    CHECK(h.town.contracts() == up);
}

TEST_CASE("saving: loading and going on is the same as never having saved") {
    for (u64 seed = 1; seed <= 3; ++seed) {
        Place a(shippedTown(), 80, seed), b(shippedTown(), 80, seed);
        std::vector<Json> want;
        play(a, seed, 600, [&] { want.push_back(stateOf(a.town)); });
        size_t step = 0;
        int wrong = 0;
        play(b, seed, 600, [&] {
            if (step % 7 == 0) REQUIRE(b.town.load(Json::parse(b.town.save().dump())));
            if (stateOf(b.town) != want[step] && ++wrong == 1) FAIL_CHECK("seed ", seed, ", step ", step, ": ", want[step].dump(), "\n", stateOf(b.town).dump());
            ++step;
        });
        CHECK(a.store.slots == b.store.slots);
    }
}

// --- Everything at once -------------------------------------------------------------------------

TEST_CASE("town: 20000 random actions, and every coin and item is accounted for") {
    std::map<std::string, int> did;
    for (u64 seed = 1; seed <= 4; ++seed) {
        Place h(shippedTown(), 60, seed);
        h.data.rules.chooseFromDrawing = seed % 2 == 0;
        Dice dice(seed, "walk");
        const auto pick = [&](const auto& all) -> const auto& { return all[static_cast<size_t>(dice.between(0, static_cast<int>(all.size()) - 1))]; };
        for (int i = 0; i < 5000; ++i) {
            const Trader& t = pick(h.data.traders);
            const Contract& c = pick(h.data.contracts);
            const Workshop& w = pick(h.data.workshops);
            const Recipe& r = pick(h.data.recipes);
            const int n = dice.between(-1, 12);
            // Half the time there is what one of them takes, as far as it fits.
            Bill found = {{pick(h.items.items).id, 3}};
            if (dice.between(0, 1) == 0) found = i % 3 == 0 ? c.wants : i % 3 == 1 ? r.cost : h.town.next(w.id) ? h.town.next(w.id)->cost : found;
            for (const Amount& a : found) h.store.add(h.items, a.item, a.count);
            if (dice.between(0, 60) == 0) h.store.slots.assign(60, {});

            std::map<std::string, int> want = h.all();
            i64 money = h.town.money();
            const Json before = h.town.save();
            const int morale = h.town.morale();
            const auto add = [&](const Bill& bill, int times) {
                for (const Amount& a : bill)
                    if ((want[a.item] += a.count * times) == 0) want.erase(a.item);
            };
            bool done = false;
            std::string what;
            switch (dice.between(0, 8)) {
            case 0:
                what = "raid";
                h.town.raidOver();
                done = true;
                break;
            case 1: {
                what = "buy";
                const std::string item = pick(t.sells).item;
                const int price = h.town.askPrice(t.id, item);
                const Deal d = h.town.buy(t.id, item, n);
                REQUIRE(d.money == static_cast<i64>(price) * d.count);
                if ((done = d.count > 0)) add({{item, d.count}}, 1), money -= d.money;
                break;
            }
            case 2:
            case 3: {
                what = "sell";
                if (want.empty()) break;
                const std::string item = std::next(want.begin(), dice.between(0, static_cast<int>(want.size()) - 1))->first;
                const int price = h.town.payPrice(t.id, item);
                const Deal d = h.town.sell(t.id, item, n);
                REQUIRE(d.money <= static_cast<i64>(price) * d.count);
                if ((done = d.count > 0)) add({{item, d.count}}, -1), money += d.money;
                break;
            }
            case 4: {
                what = "deliver";
                if ((done = static_cast<bool>(h.town.deliver(c.id)))) {
                    add(c.wants, -1), add(c.gives, 1), money += c.money;
                    REQUIRE(h.town.morale() == morale + c.morale);
                }
                break;
            }
            case 5: {
                what = "upgrade";
                const WorkshopLevel* l = h.town.next(w.id);
                const int level = h.town.level(w.id);
                if ((done = static_cast<bool>(h.town.upgrade(w.id)))) {
                    REQUIRE(l != nullptr);
                    add(l->cost, -1), money -= l->money;
                    REQUIRE(h.town.level(w.id) == level + 1);
                }
                break;
            }
            case 6: {
                what = "study";
                const Recipe* learned = h.town.study(r.drawing, r.id);
                if ((done = learned != nullptr)) {
                    add({{r.drawing, 1}}, -1);
                    REQUIRE(h.town.knows(*learned));
                    REQUIRE(learned->drawing == r.drawing);
                }
                break;
            }
            default: {
                what = "build";
                const int times = dice.between(1, 3);
                if ((done = static_cast<bool>(h.town.build(r.id, times)))) add(r.cost, -times), add({r.makes}, times), money -= static_cast<i64>(r.money) * times;
                break;
            }
            }
            INFO("seed ", seed, ", action ", i, ": ", what);
            REQUIRE(h.all() == want);
            REQUIRE(h.town.money() == money);
            REQUIRE(money >= 0);
            if (!done) REQUIRE(h.town.save() == before);
            else ++did[what];
            REQUIRE(h.town.morale() >= morale);
            REQUIRE(h.town.contracts().size() <= 3);
            for (const Offer& o : t.sells) {
                REQUIRE(h.town.stock(t.id, o.item) >= 0);
                REQUIRE(h.town.stock(t.id, o.item) <= o.most);
            }
            h.town.news.clear();
        }
    }
    for (const std::string what : {"raid", "buy", "sell", "deliver", "upgrade", "study", "build"}) {
        INFO(what);
        CHECK(did[what] > 20);
    }
}

} // namespace wl
