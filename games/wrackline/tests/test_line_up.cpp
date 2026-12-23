// The twelve guns of the proposal of 23 December 2026: each against the plan's own file, their levels, and
// rounds that several guns share.
#include "Compare.h"
#include "GunKinds.h"
#include "GunMods.h"
#include "Guns.h"
#include "Reload.h"
#include "Sounds.h"
#include "TownFiles.h"
#include <random>
#include <set>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
const Stance kStill;

const Json& plan() {
    static const Json j = Json::parse(dataText("../../tests/plan/weapons-tiers.json"));
    return j;
}
GunLevels shippedLevels() {
    GunLevels l;
    std::string error;
    REQUIRE_MESSAGE(parseGunLevels(l, dataText("gun_levels.json"), &error), error);
    return l;
}
GunModCatalog shippedMods() {
    GunModCatalog c;
    std::string error;
    REQUIRE_MESSAGE(parseGunMods(c, dataText("gun_mods.json"), &error), error);
    return c;
}
// The numbers a level changes, by the plan's names for them.
std::map<std::string, float> numbersOf(const WeaponTuning& w) {
    return {{"Damage", w.damage}, {"Magazine", static_cast<float>(w.magazine)}, {"Reload", w.reload}, {"Reload From Empty", w.reloadEmpty}, {"Time To Aim", w.aimTime},
            {"Swap Time", w.swapTime}, {"Recoil Up", w.recoilUp}, {"Recoil Sideways", w.recoilSide}, {"Spread Per Shot", w.spreadPerShot}, {"Full Damage To", w.falloffStart},
            {"Least Damage From", w.falloffEnd}, {"Hip Spread", w.hipSpread}, {"Damage To Plates", w.plateDamage}};
}
// Only this gun, or these two, with so many rounds between them.
GunRack::Carried carrying(std::initializer_list<int> guns, int rounds) {
    GunRack::Carried c;
    const int first = *std::min_element(guns.begin(), guns.end());
    size_t key = 0;
    for (const int g : guns) {
        c.guns[static_cast<size_t>(g)] = true;
        c.shares[static_cast<size_t>(g)] = first;
        c.keys[key++] = g;
    }
    c.rounds[static_cast<size_t>(first)] = rounds;
    return c;
}
} // namespace

TEST_CASE("line-up: the shipped numbers of all twelve guns are the plan's") {
    const Json shipped = Json::parse(dataText("weapons.json"), nullptr, true, true);
    const Tuning defaults;
    REQUIRE(plan()["guns"].size() == kWeaponCount);
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(weaponName(g));
        const Json& want = plan()["guns"][weaponName(g)]["Stats"];
        REQUIRE(shipped.contains(weaponName(g)));
        for (const auto& [stat, v] : want.items()) {
            CAPTURE(stat);
            REQUIRE(shipped[weaponName(g)].contains(stat));
            CHECK(shipped[weaponName(g)][stat] == v);
        }
        for (const auto& [stat, v] : numbersOf(defaults.weapons[static_cast<size_t>(g)])) {
            CAPTURE(stat);
            CHECK(v == doctest::Approx(want[stat].get<float>()));
        }
    }
}

TEST_CASE("line-up: every gun fires, runs dry and reloads as the plan says") {
    const Tuning t;
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(weaponName(g));
        const Json& want = plan()["guns"][weaponName(g)]["Stats"];
        GunRack rack(t);
        rack.carry(carrying({g}, 1000));
        rack.take(g);
        rack.refill();
        PlayerInput in;
        // A trigger that stays down: one shot, unless it goes on by itself.
        in.fireHeld = in.firePressed = true;
        std::vector<int> at;
        for (int i = 0; i < 2000 && static_cast<int>(at.size()) < want["Magazine"].get<int>(); ++i) {
            if (rack.step(in, kStill, kDt).fired) at.push_back(i);
            in.firePressed = false;
            if (i == 300 && !want["Automatic"].get<bool>()) CHECK(at.size() == 1);
            if (i >= 300) in.firePressed = !want["Automatic"].get<bool>(); // now as fast as a finger can
        }
        REQUIRE(at.size() == want["Magazine"].get<size_t>());
        CHECK(rack.ammo() == 0);
        CHECK(rack.reserve(g) == 1000 - want["Magazine"].get<int>());
        for (size_t i = 3; i < at.size(); ++i) CHECK(at[i] - at[i - 1] == want["Steps Between Shots"].get<int>());

        for (const char* time : {"Reload From Empty", "Reload"}) {
            CAPTURE(time);
            in = {};
            for (int i = 0; i < 200; ++i) rack.step(in, kStill, kDt);
            if (std::string(time) == "Reload") { // one shot, so it is not empty
                in.firePressed = in.fireHeld = true;
                rack.step(in, kStill, kDt);
                in = {};
                for (int i = 0; i < 200; ++i) rack.step(in, kStill, kDt);
            } else {
                rack.setAmmo(g, 0);
            }
            in.reloadPressed = true;
            int steps = 0;
            for (bool done = false; !done && steps < 1000; ++steps) {
                done = rack.step(in, kStill, kDt).reloadDone;
                in = {};
            }
            if (std::string(time) == "Reload") CHECK(std::abs(static_cast<float>(steps) * kDt - want[time].get<float>()) < 0.04f);
            else CHECK(static_cast<float>(steps) * kDt <= want[time].get<float>() + 0.04f);
            CHECK(rack.ammo() == want["Magazine"].get<int>());
        }

        const WeaponTuning& w = rack.weapon(g);
        CHECK(damageAt(w, want["Full Damage To"].get<float>()) == doctest::Approx(want["Damage"].get<float>()));
        CHECK(damageAt(w, want["Least Damage From"].get<float>() + 1.0f) == doctest::Approx(want["Damage"].get<float>() * want["Least Damage"].get<float>()));
    }
}

TEST_CASE("line-up: weight, rounds, tier and recipe of each gun are the plan's") {
    const TownFiles f = shippedTown();
    const std::map<std::string, std::string> shown{{"pistol rounds", "Pistol rounds"}, {"rifle rounds", "Rifle rounds"}, {"shells", "Shells"}, {"long rounds", "Long rounds"}};
    const GunModCatalog mods = shippedMods();
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(weaponName(g));
        const Json& want = plan()["guns"][weaponName(g)];
        const wl::ItemDef* gun = f.items.find(weaponItem(g));
        REQUIRE(gun);
        CHECK(gun->kind == ItemKind::Gun);
        CHECK(gun->kg == doctest::Approx(want["Weight"].get<float>()));
        CHECK(mods.weight[static_cast<size_t>(g)] == doctest::Approx(gun->kg));
        CHECK(weaponOf(gun->id) == g);
        const wl::ItemDef* rounds = f.items.ammoFor(gun->id);
        REQUIRE(rounds);
        CHECK(rounds->name == shown.at(want["Ammunition"].get<std::string>()));
        const int tier = want["Tier"].get<int>();
        CHECK(f.data.gunLevels.tier[static_cast<size_t>(g)] == tier);
        const Recipe* r = f.data.recipe(gun->id);
        REQUIRE(r);
        CHECK(r->workshop == kGunBench);
        CHECK(r->level == (g == kBodkin ? 1 : std::min(tier, 3)));
        // Whoever can build a gun can make its rounds.
        const Recipe* made = f.data.recipe(rounds->id);
        REQUIRE(made);
        CHECK(made->level <= r->level);
        CHECK(isPistol(g) == (want["Kind"] == "pistol"));
        CHECK((gunLike(g) == kScupper) == (want["Kind"] == "shotgun"));
    }
    CHECK(weaponOf("bolts") == -1);
    CHECK(weaponOf("") == -1);
}

TEST_CASE("line-up: a gun without sounds of its own takes those of the nearest") {
    Sounds sounds;
    sounds.build();
    for (int g = kYardGuns; g < kWeaponCount; ++g)
        for (const Fx fx : {Fx::MuzzleFlash, Fx::MagazineOut}) CHECK(sounds.sounds(fx, g).variants == sounds.sounds(fx, gunLike(g)).variants);
}

// --- Levels ------------------------------------------------------------------------------------

TEST_CASE("levels: each brings what the plan says, on top of those before it") {
    Tuning t;
    GunLoadout guns(t);
    guns.setCatalog(shippedMods());
    guns.setLevels(shippedLevels());
    const std::array<const char*, 3> names{"II", "III", "IV"};
    for (int g = 0; g < kWeaponCount; ++g) {
        CAPTURE(weaponName(g));
        std::map<std::string, float> want = numbersOf(t.weapons[static_cast<size_t>(g)]);
        for (int level = 1; level <= kMostLevel; ++level) {
            CAPTURE(level);
            if (level > 1) {
                const Json& step = plan()["levels"][names[static_cast<size_t>(level - 2)]];
                if (step.contains("mul"))
                    for (const auto& [stat, v] : step["mul"].items()) want.at(stat) *= v.get<float>();
                if (step.contains("set, by gun"))
                    for (const auto& [stat, v] : step["set, by gun"][weaponName(g)].items()) want.at(stat) = v.get<float>();
            }
            guns.setLevel(g, level);
            CHECK(guns.level(g) == level);
            for (const auto& [stat, v] : numbersOf(guns.weapon(g))) {
                CAPTURE(stat);
                float limited = want.at(stat);
                for (const auto& l : guns.catalog().limits) // of what a level changed
                    if (l.stat == stat && limited != numbersOf(t.weapons[static_cast<size_t>(g)]).at(stat)) limited = std::clamp(limited, l.min, l.max);
                CHECK(v == doctest::Approx(limited));
            }
        }
        guns.setLevel(g, 1);
        CHECK(guns.weapon(g) == t.weapons[static_cast<size_t>(g)]);
    }
    // They follow weapons.json while the game runs, as parts do.
    guns.setLevel(kGaff, 2);
    const float before = guns.weapon(kGaff).reload;
    t.weapons[kGaff].reload *= 2.0f;
    CHECK(guns.weapon(kGaff).reload == doctest::Approx(2.0f * before));
}

TEST_CASE("levels: they cost what the plan says, by the gun's tier") {
    const TownFiles f = shippedTown();
    const GunLevels& l = f.data.gunLevels;
    const auto same = [&f](const GunLevels::Cost& c, const Json& want) {
        CHECK(c.money == want["chits"].get<int>());
        size_t others = 0; // the plan is older than the cores: III and IV take one on top of it
        for (const Amount& a : c.parts)
            if (f.items.find(a.item)->kind != ItemKind::Core) {
                CHECK(want["parts"].value(a.item, 0) == a.count);
                ++others;
            }
        CHECK(others == want["parts"].size());
        return c.parts.size() - others;
    };
    CHECK(same(l.table, plan()["levels"]["upgrade table cost"]) == 0);
    for (int g = 0; g < kWeaponCount; ++g)
        for (int level = 2; level <= kMostLevel; ++level) {
            CAPTURE(weaponName(g));
            CAPTURE(level);
            CHECK(same(l.cost(g, level), plan()["levels"]["cost by the gun's tier"][std::to_string(plan()["guns"][weaponName(g)]["Tier"].get<int>())][levelName(level)]) == (level >= 3 ? 1u : 0u));
        }
    CHECK(l.step(2).bench == 0);
    CHECK(l.step(3).bench == 2);
    CHECK(l.step(4).bench == 2);
}

TEST_CASE("levels: the level comes first, then the parts, then the limits") {
    Tuning t;
    GunLoadout guns(t);
    guns.setCatalog(shippedMods());
    GunLevels l = shippedLevels();
    guns.setLevels(l);
    guns.setLevel(kHalyard, 4);
    REQUIRE(guns.fit(kHalyard, GunSlot::Barrel, "halyard_barrel_long"));
    const GunMod* barrel = guns.catalog().find("halyard_barrel_long");
    int checked = 0;
    for (const auto& c : barrel->changes) {
        if (c.stat != "Full Damage To") continue;
        const float raised = 48.0f, own = t.weapons[kHalyard].falloffStart;
        REQUIRE(raised != own);
        const float want = c.op == GunMod::Op::Add ? raised + c.value : c.op == GunMod::Op::Multiply ? raised * c.value : c.value;
        CHECK(guns.weapon(kHalyard).falloffStart == doctest::Approx(want));
        ++checked;
    }
    CHECK(checked == 1);
    // A level can't get past a limit either, with or without parts.
    l.steps[0].all = {{"Time To Aim", false, 0.01f}};
    guns.setLevels(l);
    float least = 0.0f;
    for (const auto& limit : guns.catalog().limits)
        if (limit.stat == "Time To Aim") least = limit.min;
    REQUIRE(least > 0.0f);
    CHECK(guns.weapon(kHalyard).aimTime == doctest::Approx(least));
    REQUIRE(guns.fit(kHalyard, GunSlot::Barrel, ""));
    CHECK(guns.weapon(kHalyard).aimTime == doctest::Approx(least));
}

TEST_CASE("levels: a mistake in the file is refused, names the place, and changes nothing") {
    const std::string good = dataText("gun_levels.json");
    const auto refusal = [&](const std::string& what, const std::string& with) {
        std::string text = good;
        const size_t at = text.find(what);
        REQUIRE(at != std::string::npos);
        text.replace(at, what.size(), with);
        GunLevels l = shippedLevels();
        std::string error;
        CHECK_FALSE(parseGunLevels(l, text, &error));
        CHECK(l.tier[kGaff] == 1);
        CHECK(l.cost(kGaff, 2).money == 10);
        return error;
    };
    const auto contains = [](const std::string& text, const char* part) { CHECK_MESSAGE(text.find(part) != std::string::npos, text); };
    contains(refusal("\"GAFF\": 1", "\"GAF\": 1"), "GAF");
    contains(refusal("\"GAFF\": 1, ", ""), "GAFF");
    contains(refusal("\"GAFF\": 1", "\"GAFF\": 5"), "tier of GAFF");
    contains(refusal("\"Recoil Up\"", "\"Recoil Upp\""), "Recoil Upp");
    contains(refusal("\"mul\": {\"Reload\": 0.9", "\"mul\": {\"Reload\": 0"), "above 0");
    contains(refusal("\"Hip Spread\": 2.0", "\"Hip Spread\": \"2\""), "Hip Spread");
    contains(refusal("\"SPRAT\": {\"Hip Spread\": 2.0},", ""), "SPRAT nothing");
    contains(refusal("\"gun bench\": 2", "\"gun bnech\": 2"), "gun bnech");
    contains(refusal("\"chits\": 40", "\"chits\": 4.5"), "whole number");
    contains(refusal("\"bolts\": 4", "\"bolts\": 0"), "bolts");
    contains(refusal("\"table\"", "\"tabel\""), "tabel");
    contains(refusal("{\n", "[\n"), "gun_levels.json");

    // And one that names something else in the wrong way is refused by the town.
    TownFiles f = shippedTown();
    std::string error;
    for (const auto& [what, with, says] : {std::array<const char*, 3>{"\"bolts\": 4", "\"boltz\": 4", "boltz"}, {"\"bolts\": 4", "\"gaff\": 1", "asks for a gun"}, {"\"gun bench\": 2", "\"gun bench\": 9", "Gun bench"}}) {
        std::string text = good;
        text.replace(text.find(what), std::string(what).size(), with);
        CHECK_FALSE(f.data.parseLevels(text, f.items, &error));
        contains(error, says);
        CHECK(f.data.gunLevels.table.money == 40);
    }
}

TEST_CASE("levels: what a raised gun can do is shown beside another one") {
    const TownFiles f = shippedTown();
    const Tuning t;
    Stack plain{.item = "gaff", .count = 1}, raised{.item = "gaff", .count = 1, .level = 4};
    const auto c = compare(facts(f.items, t, raised, &f.data.gunLevels), facts(f.items, t, plain, &f.data.gunLevels));
    std::set<std::string> better;
    for (const Compared& k : c) {
        CHECK(k.verdict >= 0);
        if (k.verdict > 0) better.insert(k.name);
    }
    CHECK(better == std::set<std::string>{"Full damage to", "Reload"});
}

// --- Shared rounds -------------------------------------------------------------------------------

TEST_CASE("rounds: two guns with one supply, and no round appears or vanishes whatever you do") {
    const Tuning t;
    for (const auto& [a, b] : {std::pair<int, int>{kHalyard, kGaff}, {kGaff, kDonkey}, {kBodkin, kKedge}, {kScupper, kBollard}})
        for (const int start : {0, 1, 7, 30, 400}) {
            CAPTURE(weaponName(a));
            CAPTURE(weaponName(b));
            CAPTURE(start);
            GunRack rack(t);
            GunRack::Carried c = carrying({a, b}, start);
            rack.carry(c);
            rack.take(a);
            rack.refill();
            const int share = std::min(a, b);
            CHECK(rack.ammo(a) == std::min(start, t.weapons[static_cast<size_t>(a)].magazine)); // the first gun first
            std::mt19937 rng(static_cast<u32>(start + 100 * b));
            int left = start;
            for (int i = 0; i < 6000; ++i) {
                PlayerInput in;
                in.fireHeld = rng() % 3 != 0;
                in.firePressed = rng() % 5 == 0;
                in.reloadPressed = rng() % 90 == 0;
                if (rng() % 150 == 0) in.cycleWeapon = 1;
                if (rng() % 170 == 0) in.selectWeapon = rng() % 2 ? a : b;
                if (rack.step(in, kStill, kDt).fired) --left;
                REQUIRE(rack.carried()->rounds[static_cast<size_t>(share)] == left);
                REQUIRE(rack.ammo(a) + rack.ammo(b) + rack.reserve(a) == left);
                REQUIRE(rack.reserve(a) == rack.reserve(b));
                if (i % 700 == 699) { // some are lost, or found
                    c = *rack.carried();
                    left = std::max(left + (i % 1400 == 699 ? -5 : 3), 0);
                    c.rounds[static_cast<size_t>(share)] = left;
                    rack.carry(c);
                    REQUIRE(rack.ammo(a) + rack.ammo(b) + rack.reserve(a) == left);
                }
            }
            CHECK(left < std::max(start, 1) + 13);
        }
}

TEST_CASE("rounds: keys 1 and 2 are the guns you carry, and turning the wheel goes between them") {
    const Tuning t;
    GunRack yard(t); // without a pack: the yard's three
    for (int k = 0; k < kYardGuns; ++k) CHECK(yard.onKey(k) == k);
    for (int g = 0; g < kWeaponCount; ++g) CHECK(yard.has(g) == (g < kYardGuns));
    CHECK(yard.onKey(3) == -1);

    GunRack rack(t);
    rack.carry(carrying({kKedge, kGaff}, 50)); // the Kedge in the first place
    CHECK(rack.onKey(0) == kKedge);
    CHECK(rack.onKey(1) == kGaff);
    CHECK(rack.onKey(2) == -1);
    rack.take(rack.onKey(0));
    PlayerInput in;
    for (const int want : {kGaff, kKedge, kGaff}) {
        in.cycleWeapon = 1;
        rack.step(in, kStill, kDt);
        in.cycleWeapon = 0;
        for (int i = 0; i < 120; ++i) rack.step(in, kStill, kDt);
        CHECK(rack.current() == want);
    }
    in.selectWeapon = kHalyard; // not there
    rack.step(in, kStill, kDt);
    in.selectWeapon = -1;
    for (int i = 0; i < 120; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.current() == kGaff);
}

TEST_CASE("rounds: a kind for several guns, and mistakes with them") {
    const std::string guns = R"({"id": "a", "name": "A", "kind": "gun", "kg": 1, "stack": 1}, {"id": "b", "name": "B", "kind": "gun", "kg": 1, "stack": 1},)";
    const auto parse = [&](const std::string& rounds) {
        LootData d;
        std::string error;
        return d.parseItems("{\"items\": [" + guns + rounds + "]}", &error) ? std::string() : error;
    };
    CHECK(parse(R"({"id": "r", "name": "R", "kind": "ammo", "guns": ["a", "b"], "kg": 1, "stack": 9, "was": ["old"]})").empty());
    CHECK(parse(R"({"id": "r", "name": "R", "kind": "ammo", "gun": "a", "kg": 1, "stack": 9})").empty());
    CHECK(parse(R"({"id": "r", "name": "R", "kind": "ammo", "guns": ["a", "c"], "kg": 1, "stack": 9})").find("\"c\"") != std::string::npos);
    CHECK_FALSE(parse(R"({"id": "r", "name": "R", "kind": "ammo", "guns": [], "kg": 1, "stack": 9})").empty());
    CHECK(parse(R"({"id": "r", "name": "R", "kind": "ammo", "guns": ["a", "b"], "kg": 1, "stack": 9}, {"id": "q", "name": "Q", "kind": "ammo", "gun": "b", "kg": 1, "stack": 9})").find("two kinds") != std::string::npos);
    CHECK_FALSE(parse(R"({"id": "r", "name": "R", "kind": "ammo", "guns": ["a"], "kg": 1, "stack": 9, "was": ["b"]})").empty());
}

TEST_CASE("rounds: those that are gone come back out of an older save as the shared kind") {
    const LootData d = shippedLoot();
    CHECK(d.find("sprat_round") == nullptr);
    CHECK(d.find("donkey_round") == nullptr);
    Home h(d);
    h.add("bodkin_round", 96);
    h.add("halyard_round", 160);
    h.add("bolts", 4);
    std::string old = h.save().dump();
    // As the storage was written when each gun had rounds of its own: 96 and 160 in one stack.
    Json j = Json::parse(old);
    j["storage"] = Json::array({{{"item", "sprat_round"}, {"count", 96}, {"slot", 0}}, {{"item", "donkey_round"}, {"count", 160}, {"slot", 1}}, {{"item", "bolts"}, {"count", 4}, {"slot", 2}}});
    Home read(d);
    std::string error;
    REQUIRE_MESSAGE(read.load(j, &error), error);
    CHECK(read.count("bodkin_round") == 96);
    CHECK(read.count("halyard_round") == 160);
    CHECK(read.count("bolts") == 4);
    // The tall stack can be used like any other.
    CHECK(read.take("halyard_round", 100));
    CHECK(read.count("halyard_round") == 60);
    CHECK(read.send({Where::Storage, 0}, 96) > 0);
    CHECK(read.count("bodkin_round") + read.pack.count("bodkin_round") == 96);
}
