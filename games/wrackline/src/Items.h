#pragma once
// What can be carried and where it comes from: assets/data/items.json and loot.json.
#include "Yard.h"
#include <map>
#include <string>
#include <vector>

namespace wl {

enum class ItemKind { Scrap, Part, Mod, Power, Goods, Plan, Page, Count };
const char* kindName(ItemKind k); // for the screen

struct ItemDef {
    std::string id, name;
    ItemKind kind = ItemKind::Scrap;
    float kg = 1.0f;
    int stack = 1;                 // most in one slot
    int foundMin = 1, foundMax = 1; // how many turn up together
    bool inCases = false;
    bool bulky = false;            // never fits the dry pouch
};

struct LootRules {
    int packSlots = 20, pouchSlots = 2;
    float packKg = 45.0f, pouchSlotKg = 1.0f;
    bool weightIsLimit = true;     // false: the pack takes more than packKg
    float openTime = 3.0f, openNoise = 15.0f; // s, m
    bool keepProgress = false;     // letting go of a case does not start it over
    int casesMin = 3, casesMax = 5; // at each site
    int stacksMin = 2, stacksMax = 4; // in a case, without the mod
    float modChance = 0.33f;
    float reach = 1.9f;            // m
};

struct LootSite {
    std::string name;
    std::map<ItemKind, float> kinds; // shares of what lies in its cases
    std::vector<Spot> places;        // where a case can stand
};

struct Salvage {
    std::string item;
    float chance = 1.0f;
};

struct LootData {
    std::vector<ItemDef> items;
    LootRules rules;
    std::map<std::string, LootSite> sites;
    std::map<std::string, std::vector<Salvage>> machines;

    const ItemDef* find(const std::string& id) const;
    float kg(const std::string& id) const; // 0 for something unknown

    // Both leave everything as it was and say why when the text has a mistake.
    // Items first: loot.json names them.
    bool parseItems(const std::string& text, std::string* error = nullptr);
    bool parseLoot(const std::string& text, std::string* error = nullptr);
    bool load(std::string* error = nullptr); // from the assets
};

// Chance that comes out the same from the same seed on every machine and compiler,
// which the standard library's distributions don't promise.
class Dice {
public:
    explicit Dice(u64 seed) : m_state(seed) {}
    Dice(u64 seed, const std::string& what); // a stream of its own for each `what`
    u64 next();
    float share();               // 0 up to, not including, 1
    int between(int lo, int hi); // both included
private:
    u64 m_state;
};

} // namespace wl
