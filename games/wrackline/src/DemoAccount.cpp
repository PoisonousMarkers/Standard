#include "DemoAccount.h"
#include "Campaign.h"
#include <nlohmann/json.hpp>

namespace wl {

namespace {
// PLACEHOLDER: a choice of every attachment and spares of things consumed in raids and at the benches.
int stacksOf(ItemKind kind) {
    switch (kind) {
    case ItemKind::Ammo: return 10; // preserve the reserve when doubling rounds per slot
    case ItemKind::Scrap:
    case ItemKind::Part:
    case ItemKind::Core:
    case ItemKind::Power:
    case ItemKind::Goods:
    case ItemKind::Aid:
    case ItemKind::Gadget: return 5;
    default: return 1;
    }
}
} // namespace

void stockDemoAccount(Campaign& game) {
    Town& town = game.town;
    Home& home = game.home;

    // Use the town's validated starting state. Leave raids, contracts and the story untouched.
    Json state = town.save();
    for (const Workshop& w : town.data().workshops) state["levels"][w.id] = w.levels.size();
    for (const Recipe& r : town.data().recipes)
        if (!r.drawing.empty() && r.with.empty()) state["learned"].push_back(r.id);
    state["upgrade table"] = town.data().gunLevels.ready();
    if (!town.data().morale.empty()) state["morale"] = town.data().morale.back().at;
    std::string error;
    if (!town.load(state, &error)) {
        SD_WARN("Could not prepare demo workshops: {}", error);
        return;
    }

    for (size_t i = 0; i < kSkills; ++i) game.skills.set(static_cast<Skill>(i), kSkillSteps);
    // Buy in reverse order to finish wearing the original suit in every slot.
    const auto& looks = game.data.looks.all;
    for (auto it = looks.rbegin(); it != looks.rend(); ++it) {
        town.earn(it->price);
        game.wardrobe.put(*it, town);
    }
    // PLACEHOLDER: enough for many raids, with room to sell things.
    town.earn(999'999 - town.money());

    // PLACEHOLDER: pack the first raid separately so every gun and part also has a spare in storage.
    for (const char* id : {"halyard", "kedge"}) home.giveBack({.item = id, .count = 1, .level = kMostLevel});
    for (const auto& [id, n] : Bill{{"big_pack", 1}, {"vest_75", 1}, {"quiet_boots", 1}, {"line_gun", 1},
                                    {"decoy_bell", 3}, {"fog_pot", 3}, {"limpet_charge", 3}, {"bandage", 5}, {"stim", 5},
                                    {"hatch_key", 2}, {"halyard_round", 300}, {"bodkin_round", 120}}) {
        home.add(id, n);
        home.packUp(id, n);
    }
    for (const char* id : {"halyard", "kedge"}) home.packUp(id, 1);
    for (const char* id : {"halyard_barrel_brake_3", "halyard_magazine_long_3", "halyard_sight_magnified_3", "kedge_barrel_far", "bodkin_magazine_long_3"}) {
        home.add(id, 1);
        home.packUp(id, 1);
    }

    for (const ItemDef& item : game.data.items.items) {
        if (item.kind == ItemKind::Page || item.id == "radio_valve") continue; // story and tutorial pickups
        if (item.kind == ItemKind::Gun) home.giveBack({.item = item.id, .count = 1, .level = kMostLevel});
        else home.add(item.id, item.stack * stacksOf(item.kind));
    }
    home.fit();
}

} // namespace wl
