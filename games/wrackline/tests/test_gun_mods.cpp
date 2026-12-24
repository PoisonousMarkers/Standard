// Gun mods: the file, the numbers that come out, and fitting them in the yard.
#include "Sim.h"
#include <algorithm>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

namespace wl {

namespace {
constexpr float kDt = 1.0f / 60.0f;

std::string shippedText() {
    std::ifstream in(std::string(WL_DATA_DIR) + "/gun_mods.json");
    REQUIRE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

GunModCatalog shipped() {
    GunModCatalog c;
    std::string error;
    REQUIRE_MESSAGE(parseGunMods(c, shippedText(), &error), error);
    return c;
}

// The shipped file with one piece of text replaced.
std::string refusal(const std::string& from, const std::string& to) {
    std::string text = shippedText();
    const size_t at = text.find(from);
    REQUIRE_MESSAGE(at != std::string::npos, from);
    text.replace(at, from.size(), to);
    GunModCatalog c = shipped();
    std::string error;
    CHECK_FALSE(parseGunMods(c, text, &error));
    CHECK(c.mods.size() == 66); // what was loaded stays
    CHECK(error.find("data/gun_mods.json was not applied") == 0);
    return error;
}

bool contains(const std::string& text, const std::string& what) {
    INFO(text);
    CHECK(text.find(what) != std::string::npos);
    return text.find(what) != std::string::npos;
}

struct Game {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    std::vector<std::string> notices;
    std::vector<Mark> marks;

    explicit Game(bool mods = true) {
        if (mods) sim.setGunMods(shipped());
        sim.start(Area::Range);
        step(20);
    }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            sim.look(vec2(0.0f), in.fireHeld, kDt);
            sim.step(in, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
            if (!sim.notice.empty()) notices.push_back(std::exchange(sim.notice, std::string()));
            marks.insert(marks.end(), sim.marks.begin(), sim.marks.end());
            sim.marks.clear();
            sim.fx.clear();
            in.firePressed = in.jumpPressed = in.reloadPressed = in.rollPressed = in.healPressed = false;
            in.selectWeapon = -1;
        }
    }
    void fit(int gun, GunSlot slot, const char* id) { // and stands still until it is on
        std::string why;
        CHECK_MESSAGE(sim.fitPart(gun, slot, id, &why) == FitAnswer::Started, why);
        for (int i = 0; i < 600 && sim.partChange().active(); ++i) step();
        const GunMod* on = sim.loadout().fitted(gun, slot);
        CHECK((on ? on->id : std::string()) == id);
        step(30); // and has the gun up again
    }
    void take(int gun) {
        in.selectWeapon = gun;
        step(60);
        REQUIRE(sim.guns().current() == gun);
    }
};
} // namespace

// --- The file ------------------------------------------------------------------------------

TEST_CASE("gun mods: eighteen parts in three tiers and three of a kind, in the slots of twelve guns") {
    const GunModCatalog c = shipped();
    CHECK(c.mods.size() == 66);
    CHECK(c.slots[kHalyard] == std::vector{GunSlot::Barrel, GunSlot::Magazine, GunSlot::Sight});
    CHECK(c.slots[kScupper] == std::vector{GunSlot::Barrel, GunSlot::Magazine, GunSlot::Stock});
    CHECK(c.slots[kBodkin] == std::vector{GunSlot::Barrel, GunSlot::Magazine});
    for (const auto& slots : c.slots) CHECK(slots.size() >= 2);
    CHECK(c.secondsFor(GunSlot::Barrel) == 6.0f);
    CHECK(c.secondsFor(GunSlot::Magazine) == 4.0f);
    CHECK(c.secondsFor(GunSlot::Sight) == 4.0f);
    CHECK(c.secondsFor(GunSlot::Stock) == 6.0f);
    for (const GunMod& m : c.mods) { // what the page says about them: a few words
        CAPTURE(m.id);
        CHECK_FALSE(m.gain.empty());
        CHECK(m.cost.empty() == (m.tier == 1));
        CHECK(m.gain.size() <= 24);
        CHECK(m.cost.size() <= 24);
    }
    for (int g = 0; g < kWeaponCount; ++g)
        for (const GunSlot s : c.slots[static_cast<size_t>(g)])
            for (int tier = 1; tier <= 3; ++tier) {
                const auto n = std::count_if(c.mods.begin(), c.mods.end(), [&](const GunMod& m) { return m.isFor(g) && m.slot == s && m.tier == tier; });
                CHECK(n >= 1);
                CHECK(n <= 3); // cards on the page
            }
    for (int g = 0; g < kWeaponCount; ++g) CHECK(std::count_if(c.mods.begin(), c.mods.end(), [&](const GunMod& m) { return m.gun == g && m.tier == kSpecialTier; }) == 1);
}

TEST_CASE("gun mods: tier 1 costs nothing, tier 2 does all of it, tier 3 for less, and no tier hits harder") {
    Tuning t;
    GunLoadout guns(t);
    guns.setCatalog(shipped());
    int gun = 0;
    const auto changes = [&](const GunMod& m) {
        std::map<std::string, SheetChange> out;
        for (const SheetChange& c : compare(guns.standard(gun), guns.with(gun, m.slot, &m))) out[c.from.name] = c;
        return out;
    };
    for (const GunMod& full : guns.catalog().mods) {
        if (full.tier != 2) continue;
        CAPTURE(full.id);
        for (const int on : full.guns) {
        gun = on;
        CAPTURE(std::string(weaponName(gun)));
        CHECK(full.id == full.family);
        const GunMod *less = guns.catalog().find(full.id + "_1"), *best = guns.catalog().find(full.id + "_3");
        REQUIRE(less);
        REQUIRE(best);
        CHECK((less->tier == 1 && less->family == full.family && less->name == full.name));
        CHECK((best->tier == 3 && best->family == full.family && best->name == full.name));
        const auto one = changes(*less), two = changes(full), three = changes(*best);
        int gains = 0, costs = 0;
        for (const auto& [name, c] : two) {
            CAPTURE(name);
            CHECK(name != "Damage a shot");
            if (name == "Reload from empty" && t.weapons[static_cast<size_t>(gun)].shellByShell) continue; // as long as there are rounds to put in
            const float by = c.to - c.from.value;
            const auto a = one.find(name), z = three.find(name);
            if (a != one.end()) { // the same way, not as far
                CHECK(a->second.verdict >= 0);
                CHECK((a->second.to - a->second.from.value) / by > 0.0f);
                CHECK((a->second.to - a->second.from.value) / by < 0.75f);
            }
            if (c.verdict < 0) {
                ++costs;
                if (z == three.end()) continue;
                CHECK((z->second.to - z->second.from.value) / by > 0.0f);
                CHECK((z->second.to - z->second.from.value) / by < 0.75f);
            } else {
                gains += c.verdict;
                REQUIRE(z != three.end());
                CHECK(z->second.to == doctest::Approx(c.to));
            }
        }
        CHECK(gains + (full.slot == GunSlot::Sight) > 0); // what a sight shows is a matter of taste
        CHECK(costs > 0);
        CHECK_FALSE(one.empty());
        CHECK(std::any_of(three.begin(), three.end(), [](const auto& c) { return c.second.verdict < 0; }));
        for (const auto* some : {&one, &three})
            for (const auto& [name, c] : *some) {
                CAPTURE(name);
                CHECK(two.count(name) == 1); // nothing that the part doesn't do
            }
        }
    }
}

TEST_CASE("gun mods: a file with a mistake is refused and says where") {
    contains(refusal("\"note\"", "note"), "not valid JSON");
    contains(refusal("\"seconds\"", "\"secs\""), "\"secs\"");
    contains(refusal("\"BODKIN\": [\"barrel\", \"magazine\"]", "\"BODKIN\": [\"barrel\", \"scope\"]"), "\"scope\"");
    contains(refusal("\"id\": \"halyard_barrel_long\", \"guns\": [\"HALYARD\"", "\"id\": \"halyard_barrel_long\", \"guns\": [\"HALBERD\""), "mod \"halyard_barrel_long\" names a gun \"HALBERD\"");
    contains(refusal("\"id\": \"halyard_barrel_muffled\"", "\"id\": \"halyard_barrel_long\""), "\"halyard_barrel_long\" is there twice");
    contains(refusal("\"scupper_stock_heavy\", \"guns\": [\"SCUPPER\"", "\"scupper_stock_heavy\", \"guns\": [\"BODKIN\""), "BODKIN has no slot");
    contains(refusal("\"stat\": \"Full Damage To\"", "\"stat\": \"Full Damge To\""), "\"Full Damge To\" is not a number a mod can change");
    contains(refusal("\"stat\": \"Heard From\"", "\"stat\": \"Automatic\""), "\"Automatic\" is not a number");
    contains(refusal("\"stat\": \"Heard From\", \"mul\": 0.6", "\"stat\": \"Heard From\", \"times\": 0.6"), "\"times\"");
    contains(refusal("\"stat\": \"Heard From\", \"mul\": 0.6", "\"stat\": \"Heard From\""), "exactly one of set, mul and add");
    contains(refusal("\"stat\": \"Heard From\", \"mul\": 0.6", "\"stat\": \"Heard From\", \"mul\": \"0.6\""), "must be a number");
    contains(refusal("\"stat\": \"Heard From\", \"mul\": 0.6", "\"stat\": \"Heard From\", \"mul\": 0"), "above 0");
    contains(refusal("\"stat\": \"Damage To Plates\", \"mul\": 0.75", "\"stat\": \"Heard From\", \"add\": 1"), "changes \"Heard From\" twice");
    contains(refusal("\"set\": 25", "\"set\": 250"), "outside its limits, 15 to 55");
    contains(refusal("\"muzzle\": {\"HALYARD\": 0.18, \"GAFF\": 0.204, \"LONGSHORE\": 0.09, \"KEELSON\": 0.106, \"DONKEY\": 0.156},", ""), "needs \"muzzle\"");
    contains(refusal("\"GAFF\": 0.204, ", ""), "\"GAFF\"");
    contains(refusal("\"GAFF\": 0.204, ", "\"GAFF\": 0.204, \"FID\": 0.1, "), "FID, which is not one of its guns");
    contains(refusal("\"guns\": [\"HALYARD\", \"GAFF\"", "\"guns\": [\"HALYARD\", \"HALYARD\""), "HALYARD twice");
    contains(refusal("\"seconds\": {\"barrel\": 6, ", "\"seconds\": {"), "\"barrel\"");
    contains(refusal("\"eye\": [0, 0.128, -0.272],", ""), "needs \"eye\"");
    contains(refusal("\"Swap Time\": [0.2, 1]", "\"Swap Time\": [1, 0.2]"), "low to high");
    contains(refusal("\"only\": \"whole reload\"", "\"only\": \"sometimes\""), "\"only\"");
    contains(refusal("\"mul\": 0.6", "\"mul\": 0.6, \"mul\": 6"), "\"mul\" is written twice");
    contains(refusal("\"note\"", "\"mods\": [], \"note\""), "\"mods\" is written twice");
    contains(refusal("\"gain\": \"Reaches much further\"", "\"gains\": \"Reaches much further\""), "\"gains\"");
    contains(refusal("\"cost\": \"Slower to aim\"", "\"cost\": 3"), "\"cost\"");
    contains(refusal("\"eye\": [0, 0.128", "\"eye\": [0, 128"), "more than 1 m away");
    contains(refusal("{\"stat\": \"Weight\", \"add\": 0.6}", "{\"stat\": \"Weight\", \"set\": -5}"), "outside its limits, 0 to 100");
    contains(refusal("\"tier\": 2", "\"tier\": 5"), "\"tier\" is 1, 2, 3 or 4");
    contains(refusal("\"tier\": 2", "\"tier\": 1"), "tier 1, which has no \"cost\"");
    contains(refusal("\"tier\": 2", "\"tier\": 3"), "the same tier of one family");
    contains(refusal("\"tier\": 4", "\"tier\": 4, \"family\": \"halyard_magazine_long\""), "has no \"family\"");
    contains(refusal("\"family\": \"halyard_barrel_muffled\"", "\"family\": \"bodkin_barrel_muffled\""), "are one family, so they go in the same place");
    // Two parts that go on together and both set the same number.
    contains(refusal("\"stat\": \"Aimed Spread\", \"mul\": 0.65", "\"stat\": \"Aimed Spread\", \"set\": 1.5"), "both set \"Aimed Spread\"");
}

// --- The numbers ---------------------------------------------------------------------------

TEST_CASE("gun mods: every number of the design's table comes out") {
    Tuning t;
    // The design's Scupper: 6 rounds in one 2.4 s reload. The game's loads 5 one by one.
    WeaponTuning& s = t.weapons[kScupper];
    s.magazine = 6;
    s.reload = s.reloadEmpty = 2.4f;
    s.shellByShell = false;
    GunLoadout guns(t);
    guns.setCatalog(shipped());
    struct Row { const char *id, *name; float from, to; };
    const Row rows[] = {
        {"halyard_barrel_long", "Full damage within", 40, 60}, {"halyard_barrel_long", "Least damage beyond", 80, 110}, {"halyard_barrel_long", "Aimed spread", 0.15f, 0.09f},
        {"halyard_barrel_long", "Time to aim", 0.22f, 0.3f}, {"halyard_barrel_long", "Swap time", 0.45f, 0.55f}, {"halyard_barrel_long", "Weight", 4, 4.6f},
        {"halyard_barrel_muffled", "Heard from", 180, 108}, {"halyard_barrel_muffled", "Damage to plates", 60, 45}, {"halyard_barrel_muffled", "Full damage within", 40, 25},
        {"halyard_barrel_muffled", "Least damage beyond", 80, 60}, {"halyard_barrel_muffled", "Weight", 4, 4.4f},
        {"halyard_barrel_brake", "Recoil up", 0.55f, 0.33f}, {"halyard_barrel_brake", "Recoil sideways", 0.25f, 0.15f}, {"halyard_barrel_brake", "Heard from", 180, 225}, {"halyard_barrel_brake", "Weight", 4, 4.2f},
        {"halyard_magazine_long", "Magazine", 28, 40}, {"halyard_magazine_long", "Reload", 2.2f, 2.9f}, {"halyard_magazine_long", "Reload from empty", 2.7f, 3.4f}, {"halyard_magazine_long", "Weight", 4, 4.7f},
        {"halyard_magazine_heavy", "Damage a shot", 18, 26}, {"halyard_magazine_heavy", "Shots a minute", 3600.0f / 7, 300}, {"halyard_magazine_heavy", "Magazine", 28, 20},
        {"halyard_magazine_heavy", "Recoil up", 0.55f, 0.88f}, {"halyard_magazine_heavy", "Recoil sideways", 0.25f, 0.4f}, {"halyard_magazine_heavy", "Weight", 4, 4.3f},
        {"halyard_sight_magnified", "Aimed view", 40, 25}, {"halyard_sight_magnified", "Time to aim", 0.22f, 0.3f}, {"halyard_sight_magnified", "Weight", 4, 4.4f},
        {"halyard_sight_open", "Time to aim", 0.22f, 0.15f}, {"halyard_sight_open", "Aimed view", 40, 46}, {"halyard_sight_open", "Aimed spread", 0.15f, 0.35f}, {"halyard_sight_open", "Weight", 4, 3.9f},
        {"scupper_barrel_choke", "Aimed spread", 2.4f, 1.56f}, {"scupper_barrel_choke", "Hip spread", 3, 2.4f}, {"scupper_barrel_choke", "Full damage within", 10, 14},
        {"scupper_barrel_choke", "Least damage beyond", 22, 28}, {"scupper_barrel_choke", "Damage to plates", 140, 105}, {"scupper_barrel_choke", "Weight", 4, 4.3f},
        {"scupper_barrel_short", "Time to aim", 0.24f, 0.17f}, {"scupper_barrel_short", "Aimed spread", 2.4f, 3.36f}, {"scupper_barrel_short", "Hip spread", 3, 3.9f},
        {"scupper_barrel_short", "Full damage within", 10, 6}, {"scupper_barrel_short", "Least damage beyond", 22, 15}, {"scupper_barrel_short", "Weight", 4, 3.5f},
        {"scupper_magazine_slug", "Pellets", 9, 1}, {"scupper_magazine_slug", "Damage a shot", 81, 70}, {"scupper_magazine_slug", "Aimed spread", 2.4f, 0.4f}, {"scupper_magazine_slug", "Hip spread", 3, 4},
        {"scupper_magazine_slug", "Most aimed spread", 2.4f, 0.4f}, {"scupper_magazine_slug", "Full damage within", 10, 30}, {"scupper_magazine_slug", "Least damage beyond", 22, 60},
        {"scupper_magazine_slug", "Damage far away", 30, 50}, {"scupper_magazine_slug", "Damage to plates", 140, 100}, {"scupper_magazine_slug", "Magazine", 6, 4}, {"scupper_magazine_slug", "Recoil up", 3.2f, 4.16f},
        {"scupper_magazine_large", "Magazine", 6, 9}, {"scupper_magazine_large", "Reload", 2.4f, 3.4f}, {"scupper_magazine_large", "Reload from empty", 2.4f, 3.4f}, {"scupper_magazine_large", "Weight", 4, 4.8f},
        {"scupper_stock_heavy", "Recoil up", 3.2f, 1.92f}, {"scupper_stock_heavy", "Recoil sideways", 0.6f, 0.36f}, {"scupper_stock_heavy", "Swap time", 0.45f, 0.6f}, {"scupper_stock_heavy", "Weight", 4, 4.8f},
        {"scupper_stock_folding", "Swap time", 0.45f, 0.28f}, {"scupper_stock_folding", "Recoil up", 3.2f, 4.48f}, {"scupper_stock_folding", "Recoil sideways", 0.6f, 0.84f}, {"scupper_stock_folding", "Weight", 4, 3.6f},
        {"bodkin_barrel_long", "Full damage within", 25, 40}, {"bodkin_barrel_long", "Least damage beyond", 50, 70}, {"bodkin_barrel_long", "Aimed spread", 0.25f, 0.15f},
        {"bodkin_barrel_long", "Time to aim", 0.16f, 0.22f}, {"bodkin_barrel_long", "Swap time", 0.3f, 0.38f}, {"bodkin_barrel_long", "Weight", 1, 1.2f},
        {"bodkin_barrel_muffled", "Heard from", 110, 44}, {"bodkin_barrel_muffled", "Full damage within", 25, 15}, {"bodkin_barrel_muffled", "Least damage beyond", 50, 35},
        {"bodkin_barrel_muffled", "Bullet speed", 340, 255}, {"bodkin_barrel_muffled", "Weight", 1, 1.2f},
        {"bodkin_magazine_long", "Magazine", 12, 18}, {"bodkin_magazine_long", "Reload", 1.5f, 2.1f}, {"bodkin_magazine_long", "Reload from empty", 1.5f, 2.1f}, {"bodkin_magazine_long", "Weight", 1, 1.3f},
        {"bodkin_magazine_breaker", "Damage to plates", 50, 110}, {"bodkin_magazine_breaker", "Damage a shot", 20, 17}, {"bodkin_magazine_breaker", "Magazine", 12, 8},
        // Not in the design: the four that only one of the other nine guns takes.
        {"windlass_magazine_large", "Magazine", 12, 18}, {"windlass_magazine_large", "Reload", 3.2f, 4.2f}, {"windlass_magazine_large", "Reload from empty", 3.6f, 4.6f}, {"windlass_magazine_large", "Weight", 5.5f, 6.5f},
        {"donkey_magazine_large", "Magazine", 80, 120}, {"donkey_magazine_large", "Reload", 5, 5.8f}, {"donkey_magazine_large", "Reload from empty", 5, 5.8f}, {"donkey_magazine_large", "Weight", 14, 16},
        {"sprat_magazine_long", "Magazine", 32, 48}, {"sprat_magazine_long", "Reload", 1.7f, 2.3f}, {"sprat_magazine_long", "Reload from empty", 2, 2.6f}, {"sprat_magazine_long", "Weight", 2.5f, 2.9f},
        {"kedge_barrel_short", "Time to aim", 0.18f, 0.13f}, {"kedge_barrel_short", "Swap time", 0.32f, 0.26f}, {"kedge_barrel_short", "Heard from", 40, 64}, {"kedge_barrel_short", "Weight", 1.8f, 1.6f},
        // The specials of those nine.
        {"gaff_magazine_light", "Damage a shot", 32, 18}, {"gaff_magazine_light", "Shots a minute", 3600.0f / 22, 3600.0f / 11}, {"gaff_magazine_light", "Magazine", 8, 14}, {"gaff_magazine_light", "Damage to plates", 60, 40}, {"gaff_magazine_light", "Recoil up", 1.5f, 0.75f}, {"gaff_magazine_light", "Recoil sideways", 0.3f, 0.15f},
        {"sprat_barrel_scatter", "Damage a shot", 12, 18}, {"sprat_barrel_scatter", "Pellets", 1, 3}, {"sprat_barrel_scatter", "Aimed spread", 0.5f, 2.6f}, {"sprat_barrel_scatter", "Hip spread", 2.6f, 4}, {"sprat_barrel_scatter", "Most aimed spread", 2.4f, 3.4f}, {"sprat_barrel_scatter", "Full damage within", 15, 8}, {"sprat_barrel_scatter", "Least damage beyond", 35, 20}, {"sprat_barrel_scatter", "Weight", 2.5f, 2.8f},
        {"fid_magazine_ram", "Damage a shot", 44, 100}, {"fid_magazine_ram", "Shots a minute", 150, 75}, {"fid_magazine_ram", "Magazine", 6, 4}, {"fid_magazine_ram", "Recoil up", 2.6f, 4.42f}, {"fid_magazine_ram", "Recoil sideways", 0.5f, 0.85f}, {"fid_magazine_ram", "Weight", 1.6f, 1.8f},
        {"longshore_barrel_rail", "Damage to plates", 90, 160}, {"longshore_barrel_rail", "Bullet speed", 800, 1000}, {"longshore_barrel_rail", "Shots a minute", 80, 48}, {"longshore_barrel_rail", "Heard from", 240, 300}, {"longshore_barrel_rail", "Weight", 5.5f, 6.3f},
        {"windlass_magazine_dart", "Damage a shot", 48, 39}, {"windlass_magazine_dart", "Pellets", 6, 3}, {"windlass_magazine_dart", "Aimed spread", 2.4f, 0.6f}, {"windlass_magazine_dart", "Hip spread", 3.2f, 2.4f}, {"windlass_magazine_dart", "Most aimed spread", 2.4f, 0.6f}, {"windlass_magazine_dart", "Bullet speed", 300, 420}, {"windlass_magazine_dart", "Full damage within", 8, 25}, {"windlass_magazine_dart", "Least damage beyond", 20, 50}, {"windlass_magazine_dart", "Damage far away", 30, 60},
        {"donkey_stock_brace", "Hip spread", 2.4f, 0.72f}, {"donkey_stock_brace", "Recoil up", 0.5f, 0.35f}, {"donkey_stock_brace", "Recoil sideways", 0.4f, 0.28f}, {"donkey_stock_brace", "Time to aim", 0.45f, 0.6f}, {"donkey_stock_brace", "Weight", 14, 15},
        {"keelson_sight_deep", "Aimed view", 40, 17}, {"keelson_sight_deep", "Aimed spread", 0.12f, 0.06f}, {"keelson_sight_deep", "Time to aim", 0.32f, 0.52f}, {"keelson_sight_deep", "Weight", 6.5f, 7.1f},
        {"bollard_magazine_crowd", "Damage a shot", 90, 140}, {"bollard_magazine_crowd", "Pellets", 10, 20}, {"bollard_magazine_crowd", "Aimed spread", 0.9f, 3}, {"bollard_magazine_crowd", "Hip spread", 2.6f, 4.5f}, {"bollard_magazine_crowd", "Most aimed spread", 0.9f, 3}, {"bollard_magazine_crowd", "Full damage within", 18, 9}, {"bollard_magazine_crowd", "Least damage beyond", 35, 18}, {"bollard_magazine_crowd", "Damage to plates", 140, 70},
        {"kedge_barrel_far", "Full damage within", 25, 50}, {"kedge_barrel_far", "Least damage beyond", 50, 90}, {"kedge_barrel_far", "Aimed spread", 0.2f, 0.08f}, {"kedge_barrel_far", "Bullet speed", 300, 380}, {"kedge_barrel_far", "Time to aim", 0.18f, 0.28f}, {"kedge_barrel_far", "Swap time", 0.32f, 0.42f}, {"kedge_barrel_far", "Weight", 1.8f, 2.2f},
    };
    size_t changes = 0;
    for (const GunMod& m : guns.catalog().mods) {
        if (m.tier == 1 || m.tier == 3) continue; // the next test has those
        CAPTURE(m.id);
        const auto got = compare(guns.standard(m.gun), guns.with(m.gun, m.slot, &m));
        changes += got.size();
        for (const Row& row : rows) {
            if (m.id != row.id) continue;
            CAPTURE(row.name);
            const auto it = std::find_if(got.begin(), got.end(), [&](const SheetChange& c) { return c.from.name == row.name; });
            REQUIRE(it != got.end());
            CHECK(it->from.value == doctest::Approx(row.from));
            CHECK(it->to == doctest::Approx(row.to));
        }
    }
    CHECK(changes == std::size(rows)); // and nothing else changes
}

TEST_CASE("gun mods: set, then multiply, then add, then the limits; the order of fitting never matters") {
    Tuning t;
    GunLoadout a(t), b(t);
    a.setCatalog(shipped());
    b.setCatalog(shipped());
    CHECK(a.fit(kScupper, GunSlot::Barrel, "scupper_barrel_choke"));
    CHECK(a.fit(kScupper, GunSlot::Magazine, "scupper_magazine_slug"));
    CHECK(b.fit(kScupper, GunSlot::Magazine, "scupper_magazine_slug"));
    CHECK(b.fit(kScupper, GunSlot::Barrel, "scupper_barrel_choke"));
    CHECK(a.numbers(kScupper) == b.numbers(kScupper));
    CHECK(a.weapon(kScupper).aimSpread == doctest::Approx(0.4f * 0.65f)); // the slug sets it, the choke multiplies
    CHECK(a.weapon(kScupper).falloffStart == doctest::Approx(10.0f + 4.0f + 20.0f));

    CHECK(a.fit(kHalyard, GunSlot::Barrel, "halyard_barrel_long"));
    CHECK(a.fit(kHalyard, GunSlot::Sight, "halyard_sight_open"));
    CHECK(a.weapon(kHalyard).aimSpread == doctest::Approx(0.15f * 0.6f + 0.2f));

    // The limits catch what goes too far, but only on numbers a mod touches.
    t.weapons[kHalyard].aimTime = 0.59f;
    CHECK(a.fit(kHalyard, GunSlot::Sight, "halyard_sight_magnified"));
    CHECK(a.weapon(kHalyard).aimTime == doctest::Approx(0.6f));
    CHECK(a.fit(kHalyard, GunSlot::Barrel, ""));
    CHECK(a.fit(kHalyard, GunSlot::Sight, ""));
    CHECK(a.weapon(kHalyard).aimTime == 0.59f);
}

TEST_CASE("gun mods: one a slot, and only on the guns it is for") {
    Tuning t;
    GunLoadout g(t);
    g.setCatalog(shipped());
    CHECK_FALSE(g.fit(kBodkin, GunSlot::Barrel, "halyard_barrel_long"));
    CHECK_FALSE(g.fit(kHalyard, GunSlot::Sight, "halyard_barrel_long"));
    CHECK(g.fit(kGaff, GunSlot::Barrel, "halyard_barrel_long")); // the same part on another gun: what it does there is that gun's
    CHECK(g.weapon(kGaff).falloffStart == doctest::Approx(t.weapons[kGaff].falloffStart + 20.0f));
    CHECK(g.muzzleAhead(kGaff) == doctest::Approx(0.204f));
    CHECK(g.muzzleAhead(kHalyard) == 0.0f);
    CHECK(g.fit(kGaff, GunSlot::Barrel, ""));
    CHECK_FALSE(g.fit(kHalyard, GunSlot::Stock, ""));
    CHECK_FALSE(g.fit(kHalyard, GunSlot::Barrel, "no_such_mod"));
    CHECK(g.fit(kHalyard, GunSlot::Barrel, "halyard_barrel_long"));
    CHECK(g.fit(kHalyard, GunSlot::Barrel, "halyard_barrel_muffled"));
    CHECK(g.ids() == std::vector<std::string>{"halyard_barrel_muffled"});
    CHECK(g.weapon(kHalyard).falloffStart == doctest::Approx(25.0f)); // the long one is off again
    // A mod that is gone from the file comes off.
    GunModCatalog c = shipped();
    std::erase_if(c.mods, [](const GunMod& m) { return m.id == "halyard_barrel_muffled"; });
    g.setCatalog(c);
    CHECK(g.ids().empty());
    CHECK(g.weapon(kHalyard) == t.weapons[kHalyard]);
}

TEST_CASE("gun mods: the numbers follow weapons.json while the game runs") {
    Tuning t;
    GunLoadout g(t);
    g.setCatalog(shipped());
    REQUIRE(g.fit(kBodkin, GunSlot::Magazine, "bodkin_magazine_long"));
    CHECK(g.weapon(kBodkin).magazine == 18);
    t.weapons[kBodkin].magazine = 20;
    CHECK(g.weapon(kBodkin).magazine == 30);
}

TEST_CASE("gun mods: the game's Scupper swaps its whole cassette, with its own numbers") {
    const Tuning t;
    GunLoadout g(t);
    g.setCatalog(shipped());
    REQUIRE(g.fit(kScupper, GunSlot::Magazine, "scupper_magazine_large"));
    CHECK(g.weapon(kScupper).magazine == 9);
    CHECK(g.weapon(kScupper).reload == doctest::Approx(3.4f)); // 2.4 s and one more for the large one
    REQUIRE(g.fit(kScupper, GunSlot::Magazine, "scupper_magazine_slug"));
    CHECK(g.weapon(kScupper).magazine == 4);
}

// --- In the yard ---------------------------------------------------------------------------

TEST_CASE("gun mods: standard guns play exactly as without the file") {
    Game with(true), without(false);
    std::mt19937 rng(3);
    int differ = 0;
    for (int i = 0; i < 2400; ++i) {
        for (Game* g : {&with, &without}) {
            std::mt19937 same = rng;
            const auto chance = [&](unsigned n) { return same() % n == 0; };
            if (chance(40)) g->in.fireHeld = !g->in.fireHeld;
            if (chance(60)) g->in.aim = !g->in.aim;
            g->in.firePressed = chance(15);
            g->in.reloadPressed = chance(150);
            if (chance(200)) g->in.selectWeapon = static_cast<int>(same() % 3);
            if (chance(50)) g->in.move = {static_cast<float>(same() % 3) - 1.0f, static_cast<float>(same() % 3) - 1.0f};
            g->step();
        }
        rng.discard(64);
        const Sim &a = with.sim, &b = without.sim;
        differ += a.guns().ammo() != b.guns().ammo() || a.guns().aimBlend() != b.guns().aimBlend() || a.spread() != b.spread() || a.yaw() != b.yaw() || a.pitch() != b.pitch() ||
                  a.camera(0.5f).fov != b.camera(0.5f).fov || a.gun(1.0f).muzzle != b.gun(1.0f).muzzle || a.lastNoise() != b.lastNoise() || a.board().damage != b.board().damage ||
                  a.bullets().size() != b.bullets().size() || a.guns().reloadProgress() != b.guns().reloadProgress() || a.aimedTurn() != 1.0f;
    }
    CHECK(differ == 0);
    CHECK(with.sim.board().shots > 0);
}

TEST_CASE("gun mods: any part goes on anywhere, and a magazine empties the gun") {
    Game g;
    const float standard = glm::length(g.sim.gun(1.0f).muzzle - g.sim.gun(1.0f).grip);
    const vec3 eye = g.sim.eyeAt(1.0f);
    g.fit(kHalyard, GunSlot::Barrel, "halyard_barrel_long");
    g.fit(kHalyard, GunSlot::Sight, "halyard_sight_magnified");
    CHECK(g.sim.guns().ammo() == 28); // these leave the rounds in
    CHECK(glm::length(g.sim.gun(1.0f).muzzle - g.sim.gun(1.0f).grip) == doctest::Approx(standard + 0.18f));
    CHECK(glm::length(g.sim.eyeAt(1.0f) - eye) == doctest::Approx(glm::length(vec3(0, 0.042f, 0.128f))).epsilon(0.01));
    g.fit(kHalyard, GunSlot::Magazine, "halyard_magazine_long");
    CHECK(g.sim.guns().ammo() == 0);
    CHECK(g.sim.returnedRounds(kHalyard) == 28);
    CHECK(g.sim.guns().ammo(kBodkin) == 12); // the others are left alone
    g.step(static_cast<int>(3.4f * 60.0f) + 3);
    CHECK(g.sim.guns().ammo() == 40);
    g.in.aim = true;
    g.step(60);
    CHECK(g.sim.camera(1.0f).fov == doctest::Approx(25.0f).epsilon(0.01));
    CHECK(g.sim.aimedTurn() == doctest::Approx(0.609f).epsilon(0.01));
    // The eye turns with the view: behind the muzzle's line, above it, wherever you look.
    g.sim.setLook(1.0f, 0.4f);
    const GunLine line = g.sim.gun(1.0f);
    const vec3 to = g.sim.eyeAt(1.0f) - line.grip, across = yawRight(1.0f), up = glm::cross(across, line.direction);
    CHECK(glm::dot(to, line.direction) == doctest::Approx(0.272f));
    CHECK(glm::dot(to, up) == doctest::Approx(0.128f));
    CHECK(std::abs(glm::dot(to, across)) < 1.0e-4f);
    // Taken out of the file while it is on the gun: the rounds come back too.
    GunModCatalog less = shipped();
    std::erase_if(less.mods, [](const GunMod& m) { return m.id == "halyard_magazine_long"; });
    g.sim.setGunMods(less);
    CHECK(g.sim.guns().ammo() == 0);
    CHECK(g.sim.returnedRounds(kHalyard) == 68);
    g.sim.setGunMods(shipped());
    g.fit(kHalyard, GunSlot::Magazine, "halyard_magazine_long");
    std::string why;
    CHECK(g.sim.fitPart(kHalyard, GunSlot::Barrel, "halyard_barrel_long", &why) == FitAnswer::Refused);
    CHECK(why == "That part is on the gun already");
    // The parts stay on when the area starts over.
    g.sim.restart();
    CHECK(g.sim.guns().ammo() == 40);
    CHECK(g.sim.returnedRounds(kHalyard) == 0);
}

TEST_CASE("gun mods: some seconds of standing still, more for a barrel or a stock") {
    Game g;
    std::string why;
    CHECK(g.sim.fitPart(kHalyard, GunSlot::Barrel, "halyard_barrel_long", &why) == FitAnswer::Started);
    g.step(358);
    CHECK(g.sim.partChange().active());
    g.step(2);
    CHECK_FALSE(g.sim.partChange().active());
    CHECK(g.sim.loadout().ids() == std::vector<std::string>{"halyard_barrel_long"});
    g.fit(kHalyard, GunSlot::Barrel, "");

    CHECK(g.sim.fitPart(kHalyard, GunSlot::Magazine, "halyard_magazine_heavy") == FitAnswer::Started);
    g.in.aim = g.in.fireHeld = true; // busy hands
    g.step(238);
    CHECK(g.sim.partChange().active());
    CHECK(g.sim.guns().ammo() == 28);
    CHECK(g.sim.guns().aimBlend() == 0.0f);
    CHECK(g.sim.loadout().ids().empty());
    g.step(2);
    CHECK_FALSE(g.sim.partChange().active());
    CHECK(g.sim.loadout().ids() == std::vector<std::string>{"halyard_magazine_heavy"});
    CHECK(g.sim.guns().ammo() == 0);
    CHECK(g.sim.returnedRounds(kHalyard) == 28);
    g.in = {};
    g.step(180);
    CHECK(g.sim.guns().ammo() == 20);

    // The gun is ready 0.2 s after the hands are free.
    g.step(60);
    CHECK(g.sim.fitPart(kHalyard, GunSlot::Sight, "halyard_sight_magnified") == FitAnswer::Started);
    g.step(240);
    CHECK(g.sim.loadout().fitted(kHalyard, GunSlot::Sight) != nullptr);
    g.in.fireHeld = true;
    int wait = 0;
    for (; g.sim.guns().ammo() == 20 && wait < 60; ++wait) g.step();
    CHECK(wait >= 11);
    CHECK(wait <= 13);
    g.in = {};
    g.step(60);
    CHECK(g.sim.fitPart(kHalyard, GunSlot::Sight, "") == FitAnswer::Started); // and off again
    g.step(240);
    CHECK(g.sim.loadout().fitted(kHalyard, GunSlot::Sight) == nullptr);

    // Anything else stops it, and the old part is still on.
    const auto stopped = [&](const char* what, const std::function<void()>& by) {
        CAPTURE(what);
        g.in = {};
        g.step(90);
        CHECK(g.sim.fitPart(kHalyard, GunSlot::Sight, "halyard_sight_open", &why) == FitAnswer::Started);
        g.step(120);
        CHECK(g.sim.partChange().active());
        by();
        g.step(2);
        CHECK_FALSE(g.sim.partChange().active());
        CHECK(g.sim.loadout().ids().size() == 1);
    };
    stopped("walking", [&] { g.in.move = {0, 1}; });
    stopped("firing", [&] { g.in.firePressed = true; });
    stopped("jumping", [&] { g.in.jumpPressed = true; });
    stopped("reloading", [&] { g.in.reloadPressed = true; });
    stopped("a bandage", [&] {
        g.sim.setHealth(50.0f);
        g.in.healPressed = true;
    });
    CHECK(g.sim.bandaging());
    CHECK(g.sim.fitPart(kHalyard, GunSlot::Sight, "halyard_sight_open", &why) == FitAnswer::Refused);
    CHECK(why == "Finish the bandage first");
    g.step(200);
    stopped("starting over", [&] { g.sim.restart(); });
    stopped("rolling", [&] { g.in.rollPressed = true; });
    stopped("changing guns", [&] { g.in.selectWeapon = g.sim.guns().current() == kHalyard ? kBodkin : kHalyard; });
    stopped("going down", [&] { g.sim.setHealth(0.0f); });
    g.in = {};
    g.sim.restart();
    g.step(20);
    g.in.move = {0, 1};
    g.step(30);
    CHECK(g.sim.fitPart(kHalyard, GunSlot::Sight, "halyard_sight_open", &why) == FitAnswer::Refused);
    CHECK(why == "Stand still to change a part");
}

TEST_CASE("gun mods: the gun comes into the hands first") {
    Game g;
    REQUIRE(g.sim.guns().current() == kHalyard);
    CHECK(g.sim.fitPart(kBodkin, GunSlot::Magazine, "bodkin_magazine_long") == FitAnswer::Started);
    int swap = 0;
    for (; g.sim.partProgress() <= 0.0f && swap < 120; ++swap) g.step();
    CHECK(g.sim.partChange().active());
    CHECK(g.sim.guns().current() == kBodkin);
    CHECK_FALSE(g.sim.guns().swapping());
    CHECK(swap > 10); // not in no time
    g.step(236);
    CHECK(g.sim.partChange().active()); // then the whole four seconds
    g.step(4);
    CHECK_FALSE(g.sim.partChange().active());
    CHECK(g.sim.loadout().ids() == std::vector<std::string>{"bodkin_magazine_long"});
}

TEST_CASE("gun mods: the fitted numbers are the ones in play") {
    Game g;
    SUBCASE("noise") {
        g.fit(kHalyard, GunSlot::Barrel, "halyard_barrel_muffled");
        g.in.firePressed = true;
        g.step();
        CHECK(g.sim.lastNoise() == doctest::Approx(108.0f));
    }
    SUBCASE("recoil") {
        const auto climb = [&] {
            g.sim.setLook(0.0f, 0.0f);
            g.in.firePressed = true;
            float top = 0.0f;
            for (int i = 0; i < 6; ++i) {
                g.step();
                top = std::max(top, g.sim.pitch());
            }
            g.step(90);
            return top;
        };
        g.take(kScupper);
        const float before = climb();
        g.fit(kScupper, GunSlot::Stock, "scupper_stock_heavy");
        CHECK(climb() == doctest::Approx(0.6f * before).epsilon(0.02));
    }
    SUBCASE("rhythm, spread and one bullet for nine pellets") {
        g.take(kScupper);
        g.fit(kScupper, GunSlot::Magazine, "scupper_magazine_slug");
        g.step(200);
        CHECK(g.sim.guns().ammo() == 4);
        g.in.aim = true;
        g.step(40);
        CHECK(g.sim.spread() == doctest::Approx(0.4f));
        g.in.firePressed = true;
        g.step();
        CHECK(g.sim.bullets().size() == 1);
    }
    SUBCASE("swap time") {
        g.fit(kScupper, GunSlot::Stock, "scupper_stock_folding"); // which takes it in the hands
        g.take(kHalyard);
        g.in.selectWeapon = kScupper;
        int steps = 0;
        do g.step(), ++steps;
        while (g.sim.guns().swapping());
        CHECK(static_cast<float>(steps) * kDt == doctest::Approx(0.28f).epsilon(0.05));
    }
    SUBCASE("a bullet in the air keeps the numbers it was fired with") {
        g.fit(kScupper, GunSlot::Magazine, "scupper_magazine_slug");
        g.take(kScupper);
        g.step(200);
        const vec3 at = g.sim.yard().targetSpots[0] + vec3(0.0f, 1.25f, 0.0f);
        g.in.aim = true;
        g.step(40);
        for (int i = 0; i < 6; ++i) {
            const vec3 d = glm::normalize(at - g.sim.camera(1.0f).eye);
            g.sim.setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
        g.marks.clear();
        g.in.firePressed = true;
        g.step();
        REQUIRE(g.sim.bullets().size() == 1);
        REQUIRE(g.marks.empty());
        g.fit(kScupper, GunSlot::Magazine, "");
        g.step(8);
        REQUIRE(g.marks.size() == 1);
        CHECK(g.sim.board().damage >= 70.0f); // one pellet of the standard cassette does 9
    }
    SUBCASE("damage and reach") {
        g.fit(kHalyard, GunSlot::Magazine, "halyard_magazine_heavy");
        g.step(180);
        g.sim.motor().teleport({-56.5f, 0, -35});
        g.step(20);
        const vec3 at = g.sim.yard().targetSpots[0] + vec3(-0.1f, 1.25f, 0.0f);
        g.in.aim = true;
        g.step(30);
        for (int i = 0; i < 6; ++i) {
            const vec3 d = glm::normalize(at - g.sim.camera(1.0f).eye);
            g.sim.setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
        g.marks.clear();
        g.in.firePressed = true;
        g.step(12);
        REQUIRE(g.marks.size() == 1);
        CHECK(g.sim.board().damage == doctest::Approx(26.0f * (g.marks[0] == Mark::Weak ? 2.5f : 1.0f)));
    }
}

TEST_CASE("gun mods: no jump in the view when guns are swapped while aiming through a close sight") {
    Game g;
    g.fit(kHalyard, GunSlot::Sight, "halyard_sight_magnified");
    g.in.aim = true;
    g.step(60);
    g.in.selectWeapon = kBodkin;
    float before = g.sim.camera(1.0f).fov, most = 0.0f;
    for (int i = 0; i < 60; ++i) {
        g.step();
        const float now = g.sim.camera(1.0f).fov;
        most = std::max(most, std::abs(now - before));
        before = now;
    }
    CHECK(g.sim.guns().current() == kBodkin);
    CHECK(g.sim.camera(1.0f).fov == doctest::Approx(40.0f).epsilon(0.01));
    CHECK(most < 6.0f); // degrees in a sixtieth of a second: a quick zoom out; a jump would add 8
}

} // namespace wl
