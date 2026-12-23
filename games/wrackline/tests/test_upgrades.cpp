// The levels of guns at home: what the storage does with a raised gun, the upgrade table's rules, and its page.
#include "TownFiles.h"
#include "UpgradeScreen.h"

using namespace wl;

namespace {
Stack raised(const char* gun, int level, std::vector<std::string> mods = {}) { return {.item = gun, .count = 1, .mods = std::move(mods), .level = level}; }
void put(Home& h, Stack s) { h.giveBack(std::move(s)); }
Stack* gunIn(Home& h, const std::string& item, int level) {
    for (Stack& s : h.storage.slots)
        if (s.item == item && s.level == level) return &s;
    return nullptr;
}
// Everything the table and all levels of one gun cost.
void giveAll(Place& p, int gun) {
    const GunLevels& l = p.data.gunLevels;
    const auto give = [&](const GunLevels::Cost& c) {
        for (const Amount& a : c.parts) p.home.add(a.item, a.count);
        p.town.earn(c.money);
    };
    give(l.table);
    for (int level = 2; level <= kMostLevel; ++level) give(l.cost(gun, level));
}
int bench(Place& p) { return p.town.level(kGunBench); }
void raiseBench(Place& p) {
    const WorkshopLevel& l = *p.town.next(kGunBench);
    for (const Amount& a : l.cost) p.home.add(a.item, a.count);
    p.town.earn(l.money);
    REQUIRE(p.town.upgrade(kGunBench));
}
} // namespace

TEST_CASE("a raised gun: saved with its level, and one that makes no sense is refused") {
    const LootData d = shippedLoot();
    int lost = 0;
    const Stack s = raised("gaff", 3);
    CHECK(stackFrom(toJson(s), d, lost) == s);
    CHECK_FALSE(toJson(Stack{.item = "gaff", .count = 1}).contains("level")); // as in older saves
    CHECK(stackFrom(Json{{"item", "gaff"}, {"count", 1}}, d, lost).level == 1);
    CHECK(lost == 0);
    for (const Json& bad : {Json{{"item", "gaff"}, {"count", 1}, {"level", 0}}, Json{{"item", "gaff"}, {"count", 1}, {"level", 5}}, Json{{"item", "gaff"}, {"count", 1}, {"level", 1.5}},
                            Json{{"item", "gaff"}, {"count", 2}, {"level", 2}}, Json{{"item", "bolts"}, {"count", 1}, {"level", 2}}})
        CHECK_THROWS(stackFrom(bad, d, lost));
}

TEST_CASE("a raised gun: never sold, used up or counted as if it were any gun") {
    Place p(shippedTown());
    put(p.home, raised("scupper", 2));
    CHECK(p.has("scupper") == 0);
    CHECK_FALSE(p.town.quoteSell("gunsmith", "scupper", 1));
    CHECK_FALSE(p.town.sell("gunsmith", "scupper", 1));
    CHECK_FALSE(p.home.take("scupper", 1));
    p.home.add("scupper", 1);
    CHECK(p.has("scupper") == 1);
    CHECK(p.town.sell("gunsmith", "scupper", 5).count == 1); // the plain one
    REQUIRE(gunIn(p.home, "scupper", 2));

    // With parts off it is still raised.
    Stack* gun = gunIn(p.home, "scupper", 2);
    gun->mods = {"scupper_barrel_choke"};
    p.home.strip({Where::Storage, static_cast<int>(gun - p.store.slots.data())});
    CHECK(p.has("scupper_barrel_choke") == 1);
    REQUIRE(gunIn(p.home, "scupper", 2));
    CHECK(gunIn(p.home, "scupper", 2)->mods.empty());
}

TEST_CASE("a raised gun: the same one goes along again") {
    Place p(shippedTown());
    p.home.add("gaff", 1);
    put(p.home, raised("gaff", 3));
    const int at = static_cast<int>(gunIn(p.home, "gaff", 3) - p.store.slots.data());
    REQUIRE(p.home.send({Where::Storage, at}, 1) == 1);
    const Pack out = p.home.setOut();
    REQUIRE(p.home.comeBack(p.home.raid(), out.all()));
    p.home.putAway();
    CHECK(p.home.sameAgain() == 0);
    CHECK(p.home.pack.kit.slots[Pack::kGuns].level == 3);
    CHECK(gunIn(p.home, "gaff", 1));
}

TEST_CASE("upgrade table: bought once, then each level for its price, in order, up to IV") {
    Place p(shippedTown());
    put(p.home, raised("halyard", 1, {"halyard_barrel_long"}));
    const auto gun = [&](int level) -> Stack& {
        Stack* s = gunIn(p.home, "halyard", level);
        REQUIRE(s);
        return *s;
    };
    CHECK_FALSE(p.town.hasTable());
    CHECK(p.town.canRaise(gun(1)).why == "Needs the upgrade table");
    CHECK_FALSE(p.town.buyTable()); // no parts
    CHECK_FALSE(p.town.hasTable());
    const i64 before = p.town.money();
    giveAll(p, kHalyard);
    REQUIRE(p.town.buyTable());
    CHECK(p.town.hasTable());
    CHECK_FALSE(p.town.buyTable()); // one is enough
    REQUIRE(p.town.raise(gun(1)));
    CHECK(p.town.news.back().text == "Halyard rifle is now level II");
    CHECK(gun(2).mods == std::vector<std::string>{"halyard_barrel_long"});
    CHECK(p.town.canRaise(gun(2)).why.find("Gun bench") != std::string::npos); // III asks for bench 2
    REQUIRE(bench(p) == 1);
    CHECK_FALSE(p.town.raise(gun(2)));
    raiseBench(p);
    REQUIRE(p.town.raise(gun(2)));
    REQUIRE(p.town.raise(gun(3)));
    CHECK(p.town.canRaise(gun(4)).why == "This is the highest level");
    CHECK_FALSE(p.town.raise(gun(4)));
    CHECK(p.town.money() == before); // to the coin
    for (const wl::ItemDef& d : p.items.items)
        if (d.id != "halyard") CHECK_MESSAGE(p.has(d.id) == 0, d.id); // and to the bolt
}

TEST_CASE("upgrade table: what it can't raise, and a refusal changes nothing") {
    Place p(shippedTown());
    giveAll(p, kBodkin);
    REQUIRE(p.town.buyTable());
    const Json before = p.home.save();
    const i64 money = p.town.money();
    Stack freeGun{.item = "bodkin", .count = 1, .free = 1};
    CHECK(p.town.raise(freeGun).why == "The free kit's gun can't be raised");
    CHECK(freeGun.level == 1);
    Stack bolts{.item = "bolts", .count = 1}, nothing;
    CHECK_FALSE(p.town.raise(bolts));
    CHECK_FALSE(p.town.raise(nothing));
    Stack gaff{.item = "keelson", .count = 1}; // tier 4: not enough for that
    CHECK(p.town.raise(gaff).why.find("Needs") == 0);
    CHECK(gaff.level == 1);
    CHECK(p.home.save() == before);
    CHECK(p.town.money() == money);
}

TEST_CASE("upgrade table: a full storage loses nothing when a slot goes with the parts") {
    Place p(shippedTown(), 6);
    REQUIRE(p.town.data().gunLevels.ready());
    p.home.storage.slots.clear();
    p.home.storage.slots.resize(6);
    p.home.add("bolts", 4);
    p.home.add("shell_plate", 2);
    p.home.add("medicine", 1);
    put(p.home, raised("gaff", 1));
    put(p.home, raised("gaff", 2));
    Json town = p.town.save();
    town["upgrade table"] = true;
    REQUIRE(p.town.load(town));
    Stack* s = gunIn(p.home, "gaff", 1);
    REQUIRE(s);
    REQUIRE(p.town.raise(*s));
    int two = 0;
    for (const Stack& x : p.store.slots) two += x.item == "gaff" && x.level == 2;
    CHECK(two == 2);
    CHECK(p.has("medicine") == 1);
    CHECK(p.has("bolts") == 0);
}

TEST_CASE("upgrade table: it is in the town's save, and an older save has none") {
    Place p(shippedTown());
    giveAll(p, kGaff);
    REQUIRE(p.town.buyTable());
    Json j = Json::parse(p.town.save().dump());
    Place q(shippedTown());
    REQUIRE(q.town.load(j));
    CHECK(q.town.hasTable());
    j.erase("upgrade table");
    REQUIRE(q.town.load(j));
    CHECK_FALSE(q.town.hasTable());
    q.town.start(3);
    CHECK_FALSE(q.town.hasTable());
    j["upgrade table"] = 3;
    CHECK_FALSE(q.town.load(j));
}

// --- The page ----------------------------------------------------------------------------------

namespace {
struct Bench {
    Scene scene;
    Place p{shippedTown()};
    Tuning tuning;
    UpgradeScreen screen;
    Input in;
    int changed = 0;
    std::string said;

    Bench() {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        UiNode& page = scene.ui().root().add<UiNode>();
        page.setSize(percent(100), percent(100));
        screen.build(scene, p.home, p.town, tuning, page);
        screen.changed = [this] { ++changed; };
        screen.say = [this](const std::string& s) { said = s; };
    }
    UiContext& ui() { return scene.ui(); }
    void frame() {
        ui().update(in, {1920.0f, 1080.0f}, 1.0f / 60.0f);
        screen.update();
        in.beginFrame();
    }
    void open() {
        screen.show(true);
        for (int i = 0; i < 3; ++i) frame();
        ui().setFocusVisible(true);
    }
    void key(Key k) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frame();
    }
    bool reads(const std::string& t) {
        bool found = false;
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            found = found || n.text().find(t) != std::string::npos;
            for (const auto& c : n.children()) walk(*c);
        };
        walk(ui().root());
        return found;
    }
};
} // namespace

TEST_CASE("upgrade page: without a gun it says so, and offers the table") {
    Bench b;
    b.open();
    CHECK(b.reads("You have no gun at home"));
    CHECK(b.reads("Buy the upgrade table"));
    b.key(SDL_SCANCODE_RETURN);
    CHECK_FALSE(b.p.town.hasTable());
    CHECK(b.said.find("Needs") == 0);
    CHECK(b.changed == 0);
}

TEST_CASE("upgrade page: keys alone buy the table, pick a gun and raise it") {
    Bench b;
    b.p.home.add("bodkin", 1);
    b.p.home.add("halyard", 1);
    giveAll(b.p, kHalyard);
    raiseBench(b.p);
    b.open();
    CHECK(b.reads("Bodkin pistol"));
    b.key(SDL_SCANCODE_RETURN); // to the button
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.p.town.hasTable());
    CHECK(b.changed == 1);
    b.key(SDL_SCANCODE_ESCAPE); // back to the gun
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(b.reads("Level II brings"));
    CHECK(b.reads("Raise to level II"));
    CHECK(b.reads("Time to aim"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    REQUIRE(gunIn(b.p.home, "halyard", 2));
    CHECK(gunIn(b.p.home, "bodkin", 1)); // not that one
    CHECK(b.reads("Halyard rifle II"));
    CHECK(b.reads("Level III brings"));
    b.key(SDL_SCANCODE_RETURN); // it stays with the same gun
    b.key(SDL_SCANCODE_RETURN);
    REQUIRE(gunIn(b.p.home, "halyard", 4));
    CHECK(b.reads("What its levels brought"));
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.said == "This is the highest level");
    CHECK(b.changed == 4);
}

TEST_CASE("upgrade page: the free kit's gun is shown, and why it can't be raised") {
    Bench b;
    b.p.home.freeKit();
    giveAll(b.p, kBodkin);
    REQUIRE(b.p.town.buyTable());
    b.open();
    CHECK(b.reads("You take along"));
    CHECK(b.reads("The free kit's gun can't be raised"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.p.home.pack.kit.slots[Pack::kGuns].level == 1);
    CHECK(b.changed == 0);
}
