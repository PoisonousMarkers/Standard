#include <doctest/doctest.h>
#include "gameplay/Loadout.h"

#include <algorithm>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

using namespace sd;

static const std::string kSandbox = std::string(SD_TEST_DATA_DIR) + "/../../sandbox/assets";

namespace {

struct Rifle {
    float damage = 18.0f, spread = 2.0f, reload = 2.2f, reach = 0.1f + 0.2f;
    int magazine = 28;
    bool automatic = true;
};
const ComponentInfo& rifleInfo() {
    static const ComponentInfo& info = reflect<Rifle>("Test Rifle")
                                           .field("Damage", &Rifle::damage, {.min = 1.0f, .max = 100.0f})
                                           .field("Spread", &Rifle::spread)
                                           .field("Reload", &Rifle::reload)
                                           .field("Reach", &Rifle::reach)
                                           .field("Magazine", &Rifle::magazine, {.min = 1.0f, .max = 99.0f})
                                           .field("Automatic", &Rifle::automatic)
                                           .info();
    return info;
}

const char* kParts = R"({
  "slots": {"rifle": ["barrel", "magazine", "sight", "stock"], "pistol": ["barrel"]},
  "limits": {"Spread": [0.5, 8], "Reload": [0.8, 3]},
  "mods": [
    {"id": "long", "gun": "rifle", "slot": "barrel", "name": "Long barrel", "slots": ["muzzle"], "gives": ["threaded"],
     "changes": [{"stat": "Spread", "op": "mul", "value": 0.5}, {"stat": "Damage", "op": "add", "value": 2}]},
    {"id": "short", "gun": "rifle", "slot": "barrel", "name": "Short barrel", "changes": [{"stat": "Spread", "op": "mul", "value": 1.5}]},
    {"id": "muffler", "slot": "muzzle", "name": "Muffler", "changes": [{"stat": "Damage", "op": "mul", "value": 0.9}]},
    {"id": "drum", "gun": "rifle", "slot": "magazine", "name": "Drum", "excludes": ["folding"],
     "changes": [{"stat": "Magazine", "op": "mul", "value": 1.55}, {"stat": "Reload", "op": "add", "value": 2}]},
    {"id": "heavy", "gun": "rifle", "slot": "magazine", "name": "Heavy rounds",
     "changes": [{"stat": "Damage", "op": "set", "value": 26}, {"stat": "Magazine", "op": "add", "value": -40}]},
    {"id": "marksman", "gun": "rifle", "slot": "sight", "name": "Marksman sight", "needs": ["threaded"],
     "changes": [{"stat": "Spread", "op": "add", "value": -0.2}]},
    {"id": "burst", "gun": "rifle", "slot": "sight", "name": "Burst sight", "changes": [{"stat": "Damage", "op": "set", "value": 10}]},
    {"id": "folding", "gun": "rifle", "slot": "stock", "name": "Folding stock"},
    {"id": "pistol_long", "gun": "pistol", "slot": "barrel", "name": "Long pistol barrel"}
  ]})";

LoadoutCatalogue catalogue() {
    LoadoutCatalogue c;
    const auto problems = c.load(Json::parse(kParts));
    for (const std::string& p : problems) MESSAGE(p);
    REQUIRE(problems.empty());
    return c;
}

using Ids = std::vector<std::string>;

} // namespace

TEST_SUITE("loadout") {

TEST_CASE("what fits where") {
    const LoadoutCatalogue c = catalogue();
    Loadout gun{"rifle", {}};
    CHECK(c.partsFor("rifle", "barrel").size() == 2);
    CHECK(c.partsFor("pistol", "barrel").size() == 1);
    CHECK(c.partsFor("pistol", "muzzle").size() == 1); // made for any gun

    CHECK(fitPart(c, gun, "nothing").why == "There is no part 'nothing'.");
    CHECK(fitPart(c, gun, "pistol_long").why == "Long pistol barrel is not made for this gun.");
    CHECK(fitPart(c, gun, "muffler").why == "There is no slot muzzle for Muffler.");
    CHECK(fitPart(c, gun, "marksman").why == "Marksman sight needs threaded.");
    CHECK(gun.parts.empty()); // a refusal changes nothing

    CHECK(fitPart(c, gun, "long"));
    CHECK(slotsOf(c, gun) == Ids{"barrel", "magazine", "sight", "stock", "muzzle"});
    CHECK(whyNot(c, gun, "muffler").empty());
    CHECK(fitPart(c, gun, "muffler"));
    CHECK(fitPart(c, gun, "marksman"));
    CHECK(fitPart(c, gun, "drum"));
    CHECK(whyNot(c, gun, "folding") == "Folding stock doesn't go with Drum.");

    // Another barrel: what was on the old one, or needed it, comes off with it.
    FitResult r = fitPart(c, gun, "short");
    REQUIRE(r);
    std::sort(r.removed.begin(), r.removed.end());
    CHECK(r.removed == Ids{"long", "marksman", "muffler"});
    CHECK(gun.parts == std::map<std::string, std::string>{{"barrel", "short"}, {"magazine", "drum"}});
    CHECK(fitPart(c, gun, "short").removed.empty()); // there already

    CHECK(removePart(c, gun, "magazine") == Ids{"drum"});
    CHECK(removePart(c, gun, "magazine").empty());
    CHECK(whyNot(c, gun, "folding").empty());
}

TEST_CASE("two parts can't both set the same stat") {
    const LoadoutCatalogue c = catalogue();
    Loadout gun{"rifle", {}};
    REQUIRE(fitPart(c, gun, "heavy"));
    CHECK(whyNot(c, gun, "burst") == "Burst sight and Heavy rounds both set Damage.");
    REQUIRE(fitPart(c, gun, "drum"));
    CHECK(whyNot(c, gun, "burst").empty());
}

TEST_CASE("how changes add up") {
    const LoadoutCatalogue c = catalogue();
    const ComponentInfo& info = rifleInfo();
    const auto with = [&](std::initializer_list<const char*> ids) {
        Loadout gun{"rifle", {}};
        for (const char* id : ids) REQUIRE(fitPart(c, gun, id));
        Rifle r;
        applyLoadout(c, gun, info, &r);
        return r;
    };
    const Rifle standard = with({});
    CHECK(standard.damage == 18.0f);
    CHECK(standard.reach == Rifle{}.reach); // untouched to the last bit

    CHECK(with({"long"}).spread == doctest::Approx(1.0f));
    CHECK(with({"long", "marksman"}).spread == doctest::Approx(0.8f)); // times first, then plus
    CHECK(with({"heavy", "long", "muffler"}).damage == doctest::Approx(26.0f * 0.9f + 2.0f));
    CHECK(with({"drum"}).magazine == 43);                // 43.4, rounded
    CHECK(with({"drum"}).reload == doctest::Approx(3.0f)); // the catalogue's limit
    CHECK(with({"heavy"}).magazine == 1);                // the field's own range
    CHECK(with({"drum"}).automatic);

    // Whatever the order.
    const Rifle a = with({"long", "muffler", "marksman", "heavy", "folding"}), b = with({"heavy", "folding", "long", "marksman", "muffler"});
    CHECK(a.damage == b.damage);
    CHECK(a.spread == b.spread);
    CHECK(a.magazine == b.magazine);
}

TEST_CASE("mistakes in the file are named and left out") {
    LoadoutCatalogue c;
    CHECK(c.load(Json::parse("[]")).size() == 1);
    CHECK_FALSE(c.loadFile("no/such/file.json").empty());
    const Ids problems = c.load(Json::parse(R"({
      "slots": {"rifle": ["barrel"]}, "limits": {"Spread": [3, 1]},
      "mods": [
        {"id": "ok", "gun": "rifle", "slot": "barrel"},
        {"id": "ok", "gun": "rifle", "slot": "barrel"},
        {"slot": "barrel"},
        {"id": "gun", "gun": "riffle", "slot": "barrel"},
        {"id": "slot", "gun": "rifle", "slot": "barel"},
        {"id": "op", "gun": "rifle", "slot": "barrel", "changes": [{"stat": "Damage", "op": "times", "value": 2}]},
        {"id": "value", "gun": "rifle", "slot": "barrel", "changes": [{"stat": "Damage", "op": "mul", "value": "2"}]},
        {"id": "need", "gun": "rifle", "slot": "barrel", "needs": ["moon"], "changes": [{"stat": "Dammage", "op": "mul", "value": 2}]},
        7
      ]})"));
    CHECK(problems.size() == 9);
    CHECK(c.parts.size() == 2);
    CHECK(c.find("ok"));
    CHECK(c.find("need")); // only a warning: it can never be fitted
    CHECK(std::find(problems.begin(), problems.end(), "part 'slot': nothing has a slot 'barel'") != problems.end());
    CHECK(c.unknownStats(rifleInfo()) == Ids{"Dammage"});
    CHECK(catalogue().unknownStats(rifleInfo()).empty());
}

TEST_CASE("a saved loadout is checked against what there is now") {
    const LoadoutCatalogue c = catalogue();
    Loadout gun{"rifle", {}};
    REQUIRE(fitPart(c, gun, "long"));
    REQUIRE(fitPart(c, gun, "muffler"));
    Loadout back = loadoutFromJson(Json::parse(toJson(gun).dump()));
    CHECK(back.gun == gun.gun);
    CHECK(back.parts == gun.parts);
    CHECK(repairLoadout(c, back).empty());
    CHECK(loadoutFromJson(Json::parse(R"({"parts": [1]})")).parts.empty());

    Loadout odd{"rifle", {{"barrel", "gone"}, {"muzzle", "muffler"}, {"magazine", "drum"}, {"stock", "folding"}, {"sight", "heavy"}}};
    Ids off = repairLoadout(c, odd);
    std::sort(off.begin(), off.end());
    CHECK(off == Ids{"folding", "gone", "heavy", "muffler"});
    CHECK(odd.parts == std::map<std::string, std::string>{{"magazine", "drum"}});
}

TEST_CASE("the sandbox gun shows what is fitted") {
    LoadoutCatalogue c;
    const auto problems = c.loadFile(kSandbox + "/data/gun_parts.json");
    for (const std::string& p : problems) MESSAGE(p);
    REQUIRE(problems.empty());
    const auto load = [](const std::string& path) -> ModelRef {
        auto data = gltf::parseFile(kSandbox + "/" + path);
        return data ? std::make_shared<Model>(gltf::withoutGpu(*data)) : nullptr;
    };
    ModelParts shown(load("models/gun.glb"));
    REQUIRE(shown.model);
    // Every slot and every model of the file is really there.
    for (const std::string& slot : c.slots.at("carbine")) CHECK(shown.model->findNode("slot_" + slot) >= 0);
    Loadout gun{"carbine", {}};
    for (const LoadoutPart& p : c.parts) {
        CAPTURE(p.id);
        if (!whyNot(c, gun, p.id).empty()) continue;
        REQUIRE(fitPart(c, gun, p.id));
        CHECK(showLoadout(c, gun, shown, load).empty());
        CHECK(shown.fitted(p.slot));
    }
    removePart(c, gun, "barrel");
    CHECK(showLoadout(c, gun, shown, load).empty());
    CHECK(shown.fitted("barrel") == nullptr);
}

} // TEST_SUITE
