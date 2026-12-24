#pragma once
// What can be carried and where it comes from: assets/data/items.json, containers.json and loot.json.
#include "Containers.h"
#include "Yard.h"
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <vector>

namespace wl {

// Core: only out of the wreck of a robot. Neither a case nor a trader ever has one.
enum class ItemKind { Scrap, Part, Core, Mod, Power, Goods, Plan, Page, Gun, Ammo, Aid, Gadget, Tool, Key, Pack, Wear, Count };
inline constexpr u32 kCoreGlow = 0xa582ff; // violet, which nothing else in the game is: a core, in a wreck and on every page
const char* kindName(ItemKind k); // for the screen
const char* kindKey(ItemKind k);  // as in items.json: "scrap"
bool kindFrom(const std::string& key, ItemKind& out); // false: there is no such kind

struct ItemDef {
    std::string id, name;
    ItemKind kind = ItemKind::Scrap;
    float kg = 1.0f;
    int stack = 1;                 // most in one slot
    int foundMin = 1, foundMax = 1; // how many turn up together
    bool inCases = false;
    bool bulky = false;            // never fits the dry pouch

    std::string gun;               // Mod, Ammo: the first of `guns`
    std::vector<std::string> guns; // Mod: every gun it goes on. Ammo: every gun that fires it
    bool isFor(const std::string& which) const { return std::find(guns.begin(), guns.end(), which) != guns.end(); }
    std::vector<std::string> was;  // ids it has in older saves
    int tier = 0;                  // Mod: as in gun_mods.json
    std::string family;            // Mod: the same for all tiers of one part
    std::string part;              // Mod: its place on the gun, "barrel"; Wear: on the body, "vest"
    float fittedKg = 0.0f;         // Mod: what the gun gains by having it instead of its own part
    int slots = 0;                 // Pack: how much it takes
    float most = 0.0f;             // Pack: kg
    float points = 0.0f;           // a vest: how much damage it takes
    bool quick = false;            // goes into a quick slot though it is no gadget: thrown as it is (Gadgets.h)
    std::string gain, cost;        // for the screen, when no number says it
};

struct LootRules {
    int packSlots = 20, pouchSlots = 2;
    float packKg = 45.0f, pouchSlotKg = 1.0f;
    bool weightIsLimit = true;     // false: the pack takes more than packKg
    float openTime = 1.0f, openNoise = 15.0f; // s, m
    float itemTime = 0.5f;         // s until the next thing in it turns up
    bool keepProgress = false;     // leaving a case half open does not start it over
    float searchNoise = 20.0f;     // m: a wreck being searched
    int casesMin = 3, casesMax = 5; // at each site
    int stacksMin = 2, stacksMax = 4; // in a case, without the mod
    float modChance = 0.33f;
    std::array<float, 4> modTiers{1.0f, 1.0f, 1.0f, 1.0f}; // shares of tier 1 to 4 among those
    float reach = 1.9f;            // m
    int storageSlots = 0;          // at home; 0: as many as it takes
    int pocketSlots = 4;           // when you wear no pack
    float pocketKg = 10.0f;
    enum class KitWeight { OnTop, Inside, None } kitWeight = KitWeight::OnTop; // how what you wear counts
    struct KitItem { std::string item; int count = 1; };
    std::vector<KitItem> freeKit;
};

// Where a supply place is, and what stands there.
struct LootPlace {
    Spot spot;
    std::string piece = kSealedCase; // a kind in containers.json
};

struct LootSite {
    std::string name;
    std::map<ItemKind, float> kinds; // shares of what lies in its cases
    std::vector<LootPlace> places;   // some of them are there in a raid
    int casesMin = -1, casesMax = -1; // cases here; -1: as LootRules says
};

struct Salvage {
    std::string item;
    float chance = 1.0f;
};

// A robot, as something to search once it is a wreck.
struct Machine {
    std::string name;              // "Drover"
    std::string core;              // the item only this one has
    float coreChance = 1.0f;       // of finding it whole
    float openTime = 1.0f;         // s, until you are in it
    vec3 half{0.5f};               // m: how far the wreck reaches from its middle, and up
    std::vector<Salvage> parts;    // the ordinary ones
};

// What can be made out of the pack during a raid (field.json, FieldMaking.h).
struct FieldRecipe {
    std::string item;
    int count = 1;
    struct Need { std::string item; int count = 1; };
    std::vector<Need> from;
};
struct FieldRules {
    float seconds = 4.0f, strays = 0.5f; // PLACEHOLDERS: s it takes; m from where you began that stop it
    std::vector<FieldRecipe> recipes;
};

struct LootData {
    std::vector<Container> containers; // in the order of the file
    std::vector<ItemDef> items;
    LootRules rules;
    std::map<std::string, LootSite> sites;
    std::map<std::string, Machine> machines;
    // What the words on a real site's loot stand for: items, "mods" for any gun part, "mods sight" for any sight.
    std::map<std::string, std::vector<std::string>> labels;
    FieldRules field;

    const ItemDef* find(const std::string& id) const;
    const Container* container(const std::string& id) const { return findContainer(containers, id); }
    const ItemDef* saved(const std::string& id) const; // as `find`, and by an id from an older save
    float kg(const std::string& id) const; // 0 for something unknown
    const ItemDef* ammoFor(const std::string& gun) const; // the first there is

    // All leave everything as it was and say why when the text has a mistake.
    // Containers and items first: loot.json names them.
    bool parseContainers(const std::string& text, std::string* error = nullptr) { return wl::parseContainers(text, containers, error); }
    bool parseItems(const std::string& text, std::string* error = nullptr);
    bool parseLoot(const std::string& text, std::string* error = nullptr);
    void parseField(const std::string& text); // after the items; what can't be read there is left out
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
