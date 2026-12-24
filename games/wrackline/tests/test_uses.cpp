// What things are for: worked out from the town, in lines for the screens.
#include "TownFiles.h"
#include "Uses.h"
#include <doctest/doctest.h>
#include <algorithm>

using namespace wl;

namespace {
bool has(const ItemUses& u, Use::Kind kind, const std::string& name) {
    return std::any_of(u.open.begin(), u.open.end(), [&](const Use& x) { return x.kind == kind && x.name == name; });
}
std::string line(Place& p, const std::string& item, int with = 0, const Goals* goals = nullptr) { return useLine(item, usesOf(item, p.town, with, goals), p.town).text; }
} // namespace

TEST_CASE("uses: contracts, levels and building, with what is kept and what is spare") {
    Place p(smallTown());
    p.home.add("nail", 12);
    const ItemUses u = usesOf("nail", p.town, 2);
    CHECK(has(u, Use::Kind::Contract, "A roof"));
    CHECK(has(u, Use::Kind::Level, "Bench level 2"));
    CHECK_FALSE(has(u, Use::Kind::Level, "Shed level 2")); // that is not the next one
    CHECK(has(u, Use::Kind::Build, "Lamp"));
    CHECK(has(u, Use::Kind::Learn, "Sketch")); // a coil from nails, which nobody has learned: only the drawing is named
    CHECK_FALSE(has(u, Use::Kind::Build, "Coil"));
    CHECK(u.keep == 9);
    CHECK(u.promised == 4);
    CHECK(u.have() == 14);
    CHECK(u.missing() == 0);
    CHECK(u.spare() == 5);
    CHECK(wantedText(u) == "Contract \"A roof\" needs 4\nBench level 2 needs 5\nTo build: Lamp 3\nAnd for what a Sketch teaches\nYou can spare 5");
    p.home.add("sketch", 1);
    REQUIRE(p.town.study("sketch", "coil"));
    CHECK(has(usesOf("nail", p.town), Use::Kind::Build, "Coil"));
}

TEST_CASE("uses: one line says the most pressing thing") {
    Place p(smallTown());
    CHECK(line(p, "nail") == "Needed: 4 more for A roof");
    CHECK(line(p, "nail", 3) == "Needed: 1 more for A roof");
    CHECK(line(p, "nail", 4) == "Needed: 5 more for Bench level 2");
    CHECK(line(p, "nail", 9) == "Enough for all that is open");
    CHECK(line(p, "nail", 11) == "Enough for all that is open. 2 to spare");
    CHECK(line(p, "sketch") == "Study it at home: it teaches one of 3 things");
    CHECK(line(p, "heart") == "Nothing asks for it now"); // nobody trades it either
    CHECK(line(p, "lamp") == "Nothing asks for it now. It brings about 50 beads");
    CHECK(line(p, "radio").empty()); // a tool says itself what it does

    Goals g;
    g.toggle({Goal::Kind::Level, "bench", 2});
    CHECK(line(p, "nail", 3, &g) == "Goal: Bench level 2, 3 of 5");
    CHECK(line(p, "nail", 5, &g) == "Needed: 4 more for A roof");
    CHECK(line(p, "nail", 9, &g) == "Enough for your goal and all else that is open");
    CHECK(usesOf("nail", p.town, 0, &g).keep == 9); // the goal is that level, and it is not counted twice
    CHECK(usesOf("nail", p.town, 0, &g).promised == 9);

    g.toggle({Goal::Kind::Recipe, "radio", 0});
    CHECK(line(p, "coil", 0, &g) == "Goal: Radio, 0 of 2");
    CHECK(line(p, "sketch", 0, &g) == "Goal: Radio, 0 of 1");
}

TEST_CASE("uses: a sale asks only about what is promised") {
    Place p(smallTown());
    p.home.add("nail", 10);
    const auto ask = [&](int count, const Goals* g = nullptr) { return saleQuestion("nail", usesOf("nail", p.town, 0, g), count, p.town); };
    CHECK(ask(6).empty()); // 4 are left for the roof; the bench's next level is no reason to ask
    CHECK(ask(7) == "A roof needs 4 Nail. You would have 3 left.\nSell anyway?");
    CHECK(ask(10) == "A roof needs 4 Nail. You would have none left.\nSell anyway?");
    CHECK(ask(0).empty());
    Goals g;
    g.toggle({Goal::Kind::Level, "bench", 2});
    CHECK(ask(1, &g).empty());
    CHECK(ask(2, &g) == "A roof needs 4 Nail. You would have 8 left.\nSell anyway?"); // the goal comes first
    CHECK(ask(6, &g) == "Bench level 2, your goal, needs 5 Nail. You would have 4 left.\nSell anyway?");
    p.home.add("plank", 3);
    CHECK(saleQuestion("soup", usesOf("soup", p.town), 1, p.town).find("Supper") != std::string::npos);
}

TEST_CASE("uses: only your own things count, not the free kit's") {
    Pack pack;
    for (Store* store : {&pack.bag, &pack.pouch, &pack.kit}) store->slots.resize(2);
    pack.bag.slots[0] = {"nail", 5, 2, 1};
    pack.pouch.slots[0] = {"nail", 3};
    Stack gun{"halyard", 1};
    gun.mods = {"halyard_barrel_long"};
    pack.kit.slots[0] = gun;
    CHECK(mine(pack, "nail") == 7);
    CHECK(mine(pack, "halyard") == 0); // nobody takes one with parts on it
}

TEST_CASE("uses: what a raid brought closer, the goal first") {
    Place p(smallTown());
    Goals g;
    g.toggle({Goal::Kind::Level, "bench", 2});
    p.home.add("nail", 3);
    CHECK(progress(p.town, g, {}, {"nail"}) == std::vector<std::string>{"Your goal, Bench level 2: Nail 3 of 5", "A roof: Nail 3 of 4"});
    CHECK(progress(p.town, g, {{"nail", 3}}, {"nail"}).empty()); // no more than before
    CHECK(progress(p.town, g, {}, {"soup"}).empty());            // you brought them, you did not find them
    CHECK(progress(p.town, g, {}, {"nail"}, 1).size() == 1);
    p.home.add("nail", 3);
    p.home.add("coil", 1);
    CHECK(progress(p.town, g, {{"nail", 3}}, {"nail", "coil"}).front() == "Your goal, Bench level 2: you have all the things for it");
    p.home.add("plank", 2);
    for (const std::string& l : progress(p.town, g, {}, {"nail", "coil", "plank"})) CHECK(l.find("A roof") == std::string::npos); // it can be delivered: said elsewhere
}

TEST_CASE("uses: a core asks for every level to come, on the shipped data") {
    Place p(shippedTown());
    const ItemUses u = usesOf("drover_core", p.town);
    CHECK(has(u, Use::Kind::Level, "Winch room level 3"));
    CHECK(u.keep == 0); // later, so nothing is missing now
    CHECK(u.promised == 1);
    CHECK(line(p, "drover_core") == "For later: Winch room level 3");
    p.home.add("drover_core", 2);
    CHECK(saleQuestion("drover_core", usesOf("drover_core", p.town), 1, p.town).empty());
    CHECK(saleQuestion("drover_core", usesOf("drover_core", p.town), 2, p.town).find("Winch room level 3 needs 1") == 0);
}

TEST_CASE("uses: raising guns, the upgrade table and drawings count, on the shipped data") {
    Place p(shippedTown());
    CHECK(has(usesOf("shell_plate", p.town), Use::Kind::Table, "upgrade table"));
    CHECK(has(usesOf("shell_plate", p.town), Use::Kind::GunLevel, "II, III"));
    CHECK(wantedText(usesOf("master_cell", p.town)).find("Keelson") != std::string::npos);
    CHECK(line(p, "beam_emitter").starts_with("Study it at home: it teaches one of "));
    CHECK(line(p, "ledger_page") == "A page of Morrow's register, for the ledger at home");
    CHECK(line(p, "halyard").empty());
}

TEST_CASE("uses: every line fits its place, whatever the goal, on the shipped data") {
    Place p(shippedTown());
    for (const wl::ItemDef& d : p.items.items)
        if (d.kind == ItemKind::Plan) p.home.add(d.id, 1);
    std::vector<Goal> all{Goal{}};
    for (const Workshop& w : p.data.workshops) all.push_back({Goal::Kind::Level, w.id, p.town.level(w.id) + 1});
    for (const Recipe& r : p.data.recipes) all.push_back({Goal::Kind::Recipe, r.id, 0});
    for (const Goal& goal : all) {
        Goals g;
        if (goal) g.toggle(goal);
        for (const wl::ItemDef& d : p.items.items)
            for (const size_t most : {kPromptLine, kPlateLine})
                for (const int with : {0, 1, 99}) {
                    const std::string text = useLine(d.id, usesOf(d.id, p.town, with, &g), p.town, most).text;
                    if (text.size() <= most) continue;
                    CAPTURE(text);
                    CHECK(text.size() <= most);
                }
    }
}

TEST_CASE("uses: a long name gives way to the numbers") {
    Place p(smallTown());
    CHECK(useLine("nail", usesOf("nail", p.town, 4), p.town, 30).text == "Needed: 5 more for Bench le...");
    CHECK(useLine("nail", usesOf("nail", p.town, 11), p.town, 30).text == "Enough for now. 2 to spare");
    Goals g;
    g.toggle({Goal::Kind::Level, "bench", 2});
    CHECK(useLine("nail", usesOf("nail", p.town, 3, &g), p.town, 22).text == "Goal: Bench..., 3 of 5");
}

// Fails when somebody adds loot that is good for nothing, or for one thing only.
TEST_CASE("uses: all that can be found has at least two uses, on the shipped data") {
    const TownFiles f = shippedTown();
    // Known to have one use, and why.
    const std::map<std::string, std::string> known{{"rocket_motor", "only limpet charges are made of it; it can be thrown, and lined plates be made of it, once those two are in"}};
    for (const auto& [id, why] : known) CHECK_MESSAGE(f.items.find(id), id);
    std::map<std::string, int> uses;
    for (const Contract& c : f.data.contracts)
        for (const Amount& a : c.wants) ++uses[a.item];
    for (const Workshop& w : f.data.workshops)
        for (const WorkshopLevel& l : w.levels)
            for (const Amount& a : l.cost) ++uses[a.item];
    for (const Recipe& r : f.data.recipes) {
        for (const Amount& a : r.cost) ++uses[a.item];
        if (!r.drawing.empty() && r.with.empty()) ++uses[r.drawing];
    }
    REQUIRE(f.data.gunLevels.ready());
    for (const Amount& a : f.data.gunLevels.table.parts) ++uses[a.item];
    for (const auto& tier : f.data.gunLevels.costs)
        for (const GunLevels::Cost& c : tier)
            for (const Amount& a : c.parts) ++uses[a.item];
    for (const wl::ItemDef& d : f.items.items) {
        if (d.kind != ItemKind::Scrap && d.kind != ItemKind::Part && d.kind != ItemKind::Core && d.kind != ItemKind::Power && d.kind != ItemKind::Goods) continue;
        CAPTURE(d.id);
        CHECK(uses[d.id] >= (known.count(d.id) ? 1 : 2));
    }
}
