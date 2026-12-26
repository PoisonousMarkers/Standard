#include "Campaign.h"
#include "DemoAccount.h"
#include "OwnTemp.h"
#include "TownFiles.h"
#include "save/SaveSystem.h"
#include <algorithm>
#include <doctest/doctest.h>

using namespace wl;

TEST_CASE("demo: a stocked account can craft every recipe and keeps the kit and upgrades on disk") {
    TownFiles f = shippedTown();
    Campaign::Data data{std::move(f.items), std::move(f.data), RaidRules{}};
    std::string error;
    REQUIRE_MESSAGE(parseRaidRules(data.rules, dataText("raid.json"), &error), error);
    REQUIRE_MESSAGE(parseSkills(data.skills, dataText("skills.json"), &error), error);
    REQUIRE_MESSAGE(data.looks.parse(dataText("looks.json"), &error), error);
    REQUIRE_MESSAGE(data.story.parse(dataText("story.json"), dataText("townspeople.json"), data.market, &error), error);

    const auto dir = ownTemp() / "stocked-campaign";
    SaveSystem saves(dir.string());
    constexpr const char* slot = "stock-test";
    {
        Campaign game(saves, data, slot);
        REQUIRE_MESSAGE(game.startEmpty(&error), error);
        REQUIRE_FALSE(game.town.hasTable());
        stockDemoAccount(game);
        REQUIRE_MESSAGE(game.save(&error), error);
    }

    Campaign game(saves, data, slot);
    REQUIRE_MESSAGE(game.open(&error) == Campaign::File::Read, error);
    CHECK_FALSE(saves.exists(Campaign::kSlot));
    CHECK(game.town.hasTable());
    CHECK(game.town.money() == 999'999);
    CHECK(game.town.moraleName() == data.market.morale.back().name);
    for (size_t i = 0; i < kSkills; ++i) CHECK(game.skills.step(static_cast<Skill>(i)) == kSkillSteps);
    for (const Workshop& w : data.market.workshops) CHECK(game.town.next(w.id) == nullptr);
    for (const LookChoice& c : data.looks.all) CHECK(game.wardrobe.owns(c));
    CHECK(game.wardrobe.dress() == Dress{});
    for (const Recipe& recipe : data.market.recipes) {
        CAPTURE(recipe.id);
        const Can can = game.town.canBuild(recipe.id);
        CHECK_MESSAGE(static_cast<bool>(can), can.why);
    }

    const Store& storage = game.home.storage;
    for (const wl::ItemDef& item : data.items.items) {
        CAPTURE(item.id);
        if (item.kind == ItemKind::Gun)
            CHECK(std::any_of(storage.slots.begin(), storage.slots.end(), [&](const Stack& s) { return s.item == item.id && s.level == kMostLevel; }));
        if (item.kind == ItemKind::Mod) CHECK(storage.count(item.id) >= 1);
        if (item.kind == ItemKind::Ammo) CHECK(storage.count(item.id) >= 2 * item.stack);
    }
    CHECK(storage.count("ledger_page") == 0);
    CHECK(storage.count("line_gun") == 0);
    const Pack pack = game.ready();
    CHECK_FALSE(game.home.hasFreeKit());
    CHECK(pack.kit.slots[Pack::kPack].item == "big_pack");
    CHECK(pack.kit.slots[Pack::kVest].item == "vest_75");
    CHECK(pack.kit.slots[Pack::kTool].empty());
    CHECK(pack.count("line_gun") == 0);
    CHECK(pack.kit.slots[0].mods.size() == 3);
    CHECK(pack.kit.slots[1].mods.size() == 2);
    for (int i = 0; i < Pack::kTool; ++i) {
        const Stack& gun = pack.kit.slots[static_cast<size_t>(i)];
        CHECK(gun.level == kMostLevel);
        const wl::ItemDef* ammo = data.items.ammoFor(gun.item);
        REQUIRE(ammo);
        CHECK(pack.count(ammo->id) >= ammo->stack);
    }
    CHECK(game.town.stock("gunsmith", "halyard_round") >= 180);
    CHECK(game.town.stock("gunsmith", "bodkin_round") >= 120);
    CHECK(game.town.stock("gunsmith", "scupper_round") >= 36);
    CHECK(std::count_if(pack.bag.slots.begin(), pack.bag.slots.end(), [](const Stack& s) {
        return s.item == "halyard_round" || s.item == "bodkin_round";
    }) == 4);
    CHECK(pack.count("halyard_round") == 300);
    CHECK(pack.count("bodkin_round") == 120);
    CHECK(storage.count("halyard_round") >= 1200);
    CHECK(storage.count("bodkin_round") >= 1200);
    CHECK(pack.count("bandage") > 0);
    CHECK(pack.count("stim") > 0);
    CHECK(pack.bag.room(data.items, "shell_plate", 3) == 3);

    const int bolts = game.home.count("bolts");
    REQUIRE(game.town.build("halyard_round"));
    CHECK(game.home.count("bolts") < bolts);
}
