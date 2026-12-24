#pragma once
// High Staithe's side of the loot: what things are worth, who trades in them, what the town asks for,
// what the workshops cost and what can be built. All of it is in assets/data/market.json,
// workshop.json and gun_levels.json.
#include "GunLevels.h"
#include "Items.h"

namespace wl {

// What has to be true before something is offered.
struct Needs {
    std::map<std::string, int> workshops; // at least this level
    int morale = 0;
    int raids = 0; // that many behind you
    int act = 0, pages = 0; // of the story (Story.h): this far, and so many pages of the register found
};

struct MarketRules {
    std::string coin = "chit", coins = "chits";
    int startMoney = 0;
    double pay = 0.5, ask = 1.0;  // shares of an item's worth: what traders give, what they want
    bool pricesFall = true;        // a trader pays less for the next one of the same
    double fallPerStack = 0.2;     // by this share for every full stack you have sold
    double payLeast = 0.4;         // but never below this share of the usual price
    double forgetPerRaid = 1.0;    // stacks a trader has got rid of when you come home again
    int contractsOpen = 3;
    bool chooseFromDrawing = true; // false: a drawing teaches one of its things by chance
};

struct Offer { // what a trader sells
    std::string item;
    int least = 1, most = 1; // how many there are after a raid
    float chance = 1.0f;     // that there are any
    int price = 0;           // 0: from the item's worth
    Needs needs;
};

struct Trader {
    std::string id, name, about;
    std::vector<ItemKind> kinds;    // buys all of these
    std::vector<std::string> items; // and these
    std::vector<Offer> sells;
};

struct Contract {
    std::string id, name, about;
    std::string from; // who asks: someone in townspeople.json, or empty
    Bill wants;
    int money = 0, morale = 0;
    Bill gives;
    bool once = false;
    // One that carries the story: it comes as soon as its needs are met, beside the others, and only once.
    bool story = false;
    int opens = 0; // the act that begins with it
    Needs needs;
};

struct MoraleStep {
    int at = 0;
    std::string name;
};

struct WorkshopLevel {
    std::string gives; // for the screen
    Bill cost;
    int money = 0;
    Needs needs;
    std::map<std::string, float> numbers; // what it changes elsewhere, by name; see Town::number
};

struct Workshop {
    std::string id, name, about;
    int start = 0; // its level in a new game
    std::vector<WorkshopLevel> levels; // [0] is level 1
};

struct Recipe {
    std::string id; // the item it makes, unless said otherwise
    Amount makes;
    Bill cost;
    int money = 0;
    std::string workshop;
    int level = 1;
    std::string drawing;   // the item that teaches it; empty: known from the start
    std::string with;      // known as soon as this other recipe is, whose drawing is the same
    bool something = false; // building the first one counts as something new, as a gun does
};

inline constexpr const char* kGunBench = "gun_bench"; // the workshop the levels of guns ask for

struct TownData {
    MarketRules rules;
    std::map<std::string, int> worth; // of one; what is not in here is not traded
    std::vector<Trader> traders;
    std::vector<Contract> contracts;
    std::vector<MoraleStep> morale; // rising, the first at 0
    std::vector<Workshop> workshops;
    std::vector<Recipe> recipes;
    GunLevels gunLevels; // what the upgrade table does; not ready(): there is none

    int worthOf(const std::string& item) const;
    const Trader* trader(const std::string& id) const;
    const Contract* contract(const std::string& id) const;
    const Workshop* workshop(const std::string& id) const;
    const Recipe* recipe(const std::string& id) const;
    bool buys(const Trader& t, const ItemDef& item) const;

    // Both files at once, because they name each other's things, and `items` has to know every item in
    // them. On a mistake everything stays as it was and `error` says what is wrong.
    bool parse(const std::string& market, const std::string& workshop, const LootData& items, std::string* error = nullptr);
    // gun_levels.json, after the other two: it names items and levels of the Gun bench.
    bool parseLevels(const std::string& text, const LootData& items, std::string* error = nullptr);
    bool load(const LootData& items, std::string* error = nullptr); // from the assets
};

} // namespace wl
