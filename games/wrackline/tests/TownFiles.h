#pragma once
// High Staithe for tests: the shipped files, and a small made-up town with round numbers.
#include "LootFiles.h"
#include "Town.h"
#include <nlohmann/json.hpp>

namespace wl {

struct TownFiles {
    LootData items;
    TownData data;
};

inline TownFiles shippedTown() {
    TownFiles f;
    std::string error;
    const bool containers = f.items.parseContainers(dataText("containers.json"), &error);
    REQUIRE_MESSAGE(containers, error);
    const bool items = f.items.parseItems(dataText("items.json"), &error);
    REQUIRE_MESSAGE(items, error);
    const bool loot = f.items.parseLoot(dataText("loot.json"), &error);
    REQUIRE_MESSAGE(loot, error);
    const bool town = f.data.parse(dataText("market.json"), dataText("workshop.json"), f.items, &error);
    REQUIRE_MESSAGE(town, error);
    const bool levels = f.data.parseLevels(dataText("gun_levels.json"), f.items, &error);
    REQUIRE_MESSAGE(levels, error);
    return f;
}

inline const std::string kSmallItems = R"({"items": [
    {"id": "nail", "name": "Nail", "kind": "scrap", "kg": 1, "stack": 10},
    {"id": "plank", "name": "Plank", "kind": "scrap", "kg": 1, "stack": 5},
    {"id": "coil", "name": "Coil", "kind": "part", "kg": 1, "stack": 2},
    {"id": "soup", "name": "Soup", "kind": "goods", "kg": 1, "stack": 4},
    {"id": "lamp", "name": "Lamp", "kind": "goods", "kg": 1, "stack": 1},
    {"id": "radio", "name": "Radio", "kind": "tool", "kg": 1, "stack": 1},
    {"id": "sketch", "name": "Sketch", "kind": "plan", "kg": 1, "stack": 1},
    {"id": "relic", "name": "Relic", "kind": "page", "kg": 1, "stack": 1},
    {"id": "heart", "name": "Heart", "kind": "core", "kg": 1, "stack": 1}
]})";

inline const std::string kSmallMarket = R"({
    "rules": {"One Coin": "bead", "Coins": "beads", "Start Money": 100, "Traders Pay": 0.5, "Traders Ask": 1.5, "Prices Fall": true, "Fall Per Stack": 0.2,
              "Lowest Pay": 0.4, "Stacks Forgotten Each Raid": 1, "Open Contracts": 9, "Choose From A Drawing": true},
    "worth": {"nail": 10, "plank": 4, "coil": 30, "soup": 5, "lamp": 100, "radio": 81, "sketch": 50},
    "traders": [
        {"id": "smith", "name": "Smith", "buys": ["scrap", "radio"], "sells": [
            {"item": "nail", "stock": [10, 10]},
            {"item": "plank", "stock": [3, 3], "price": 9},
            {"item": "coil", "stock": [2, 2], "needs": {"workshops": {"bench": 2}}},
            {"item": "sketch", "stock": [1, 1], "needs": {"morale": 10}},
            {"item": "lamp", "stock": [1, 1], "needs": {"raids": 2}}]},
        {"id": "cook", "name": "Cook", "buys": ["goods", "nail"], "sells": [
            {"item": "soup", "stock": [2, 6], "chance": 0.5}]}
    ],
    "contracts": [
        {"id": "roof", "name": "A roof", "wants": {"nail": 4, "plank": 2}, "money": 30, "morale": 6},
        {"id": "supper", "name": "Supper", "wants": {"soup": 3}, "money": 10, "morale": 4, "gives": {"lamp": 1}, "once": true},
        {"id": "beacon", "name": "A beacon", "wants": {"lamp": 1}, "morale": 20, "needs": {"raids": 1}},
        {"id": "choir", "name": "The choir", "wants": {"soup": 1}, "money": 1, "needs": {"morale": 10}}
    ],
    "morale": [{"at": 0, "name": "Low"}, {"at": 10, "name": "Fine"}, {"at": 25, "name": "High"}]
})";

inline const std::string kSmallWorkshop = R"({
    "workshops": [
        {"id": "bench", "name": "Bench", "start": 1, "levels": [
            {"gives": "Lamps", "numbers": {"Speed": 1}},
            {"gives": "Radios", "cost": {"nail": 5, "coil": 1}, "money": 40, "numbers": {"Speed": 2, "Light": 5}},
            {"gives": "Pride", "cost": {"lamp": 1}, "needs": {"morale": 10}, "numbers": {"Light": 8}}]},
        {"id": "shed", "name": "Shed", "levels": [
            {"gives": "Soup", "cost": {"plank": 2}, "numbers": {"Room": 7}},
            {"gives": "More", "cost": {"nail": 1}, "money": 5, "needs": {"workshops": {"bench": 2}}}]}
    ],
    "recipes": [
        {"makes": "lamp", "workshop": "bench", "cost": {"nail": 3, "coil": 1}, "money": 5, "something new": true},
        {"makes": "soup", "count": 4, "workshop": "shed", "cost": {"plank": 1}},
        {"makes": "radio", "workshop": "bench", "level": 2, "drawing": "sketch", "cost": {"coil": 2}, "something new": true},
        {"makes": "coil", "workshop": "bench", "drawing": "sketch", "cost": {"nail": 2}},
        {"id": "nails", "makes": "nail", "count": 10, "workshop": "bench", "drawing": "sketch", "cost": {"plank": 1}}
    ]
})";

inline TownFiles smallTown() {
    TownFiles f;
    std::string error;
    const bool items = f.items.parseItems(kSmallItems, &error);
    REQUIRE_MESSAGE(items, error);
    const bool town = f.data.parse(kSmallMarket, kSmallWorkshop, f.items, &error);
    REQUIRE_MESSAGE(town, error);
    return f;
}

// A town with its storage, at the start of a new game. `slots` is the storage's limit; 0: none.
struct Place {
    LootData items;
    TownData data;
    Home home;
    Store& store;
    HomeHoldings holdings;
    Town town;

    explicit Place(TownFiles f = smallTown(), int slots = 40, u64 seed = 1)
        : items(limited(std::move(f.items), slots)), data(std::move(f.data)), home(items), store(home.storage), holdings(home), town(data, items, holdings) {
        town.start(seed);
    }
    Place(const Place&) = delete;

    void give(const Bill& bill) {
        for (const Amount& a : bill) REQUIRE(home.add(a.item, a.count) == a.count);
    }
    int has(const std::string& item) const { return home.count(item); }
    std::map<std::string, int> all() const {
        std::map<std::string, int> n;
        for (const Stack& s : store.slots)
            if (!s.empty()) n[s.item] += s.count;
        return n;
    }

private:
    static LootData limited(LootData d, int slots) {
        d.rules.storageSlots = slots;
        return d;
    }
};

} // namespace wl
