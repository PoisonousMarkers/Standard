#pragma once
// What raids bring and cost, added up in chits, for the tools that look at the prices.
// "pay" is what traders give for something before the price falls, "ask" what it would cost there.
#include "TownData.h"
#include "WalkedRaid.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace wl {

inline constexpr int kStory = 65; // raids in the 20 hours of the story

// The parts of the story. Raids after the last one count for none of them.
struct Stage {
    int from, to;
};
inline constexpr std::array<Stage, 4> kPhases{{{1, 5}, {6, 15}, {16, 35}, {36, kStory}}};

inline constexpr const char* kBetween = "flats"; // the land between the sites, as WalkedMap has it

// Added up over raids.
struct Book {
    double raids = 0, home = 0, down = 0, sea = 0, ownGun = 0;
    double minutes = 0, sites = 0, cases = 0, furniture = 0, machines = 0, damage = 0;
    double seen = 0, left = 0, home1 = 0; // pay: everything that turned up, what was left there, and what came home
    double kit = 0, used = 0, lostKit = 0, lostFinds = 0, fetchedKit = 0; // ask, but for lostFinds
    double packsLost = 0, packsFetched = 0;
    double slots = 0, kg = 0, full = 0; // of the pack, of those that came home
    std::map<std::string, double> from, kinds;       // pay, came home: by where it was, and by kind of item
    struct Site {
        double raids = 0, minutes = 0, pay = 0;      // pay: carried to the end of the raid, whether it came home or not
    };
    std::map<std::string, Site> at;
    std::map<std::string, double> why;               // they turned back: raids
    struct Machine {
        double fights = 0, broken = 0, ran = 0, downed = 0, minutes = 0, damage = 0, pay = 0;
    };
    std::map<std::string, Machine> met;

    double net() const { return home1 - used - lostKit + fetchedKit; }
    void add(const Book& b) {
        const std::pair<double*, const double*> all[] = {{&raids, &b.raids}, {&home, &b.home}, {&down, &b.down}, {&sea, &b.sea}, {&ownGun, &b.ownGun}, {&minutes, &b.minutes}, {&sites, &b.sites}, {&cases, &b.cases},
                                                         {&furniture, &b.furniture}, {&machines, &b.machines}, {&damage, &b.damage}, {&seen, &b.seen}, {&left, &b.left}, {&home1, &b.home1}, {&kit, &b.kit}, {&used, &b.used}, {&lostKit, &b.lostKit},
                                                         {&lostFinds, &b.lostFinds}, {&fetchedKit, &b.fetchedKit}, {&packsLost, &b.packsLost}, {&packsFetched, &b.packsFetched}, {&slots, &b.slots}, {&kg, &b.kg}, {&full, &b.full}};
        for (const auto& [to, x] : all) *to += *x;
        for (const auto& [k, v] : b.from) from[k] += v;
        for (const auto& [k, v] : b.kinds) kinds[k] += v;
        for (const auto& [k, v] : b.why) why[k] += v;
        for (const auto& [k, v] : b.at) at[k].raids += v.raids, at[k].minutes += v.minutes, at[k].pay += v.pay;
        for (const auto& [k, v] : b.met) {
            Machine& m = met[k];
            m.fights += v.fights, m.broken += v.broken, m.ran += v.ran, m.downed += v.downed, m.minutes += v.minutes, m.damage += v.damage, m.pay += v.pay;
        }
    }
};

// What something is worth in chits: the parts of a gun and its level with it.
inline double askOf(const TownData& data, const Stack& s, int n) {
    double v = static_cast<double>(n) * data.worthOf(s.item) * data.rules.ask;
    for (const std::string& part : s.mods) v += data.worthOf(part) * data.rules.ask;
    if (const int gun = weaponOf(s.item); gun >= 0 && data.gunLevels.ready())
        for (int l = 2; l <= s.level; ++l) {
            const GunLevels::Cost& c = data.gunLevels.cost(gun, l);
            v += c.money;
            for (const Amount& a : c.parts) v += a.count * data.worthOf(a.item) * data.rules.ask;
        }
    return v;
}
inline double kitOf(const TownData& data, const Things& things) { // of what is one's own
    double v = 0.0;
    for (const Thing& t : things)
        if (t.stack.own > 0) v += askOf(data, t.stack, t.stack.own);
    return v;
}

inline const char* fromName(const WalkedFind& f) {
    switch (f.from) {
    case WalkedFind::From::Case: return f.tier <= 1 ? "cases tier 1" : f.tier == 2 ? "cases tier 2" : "cases tier 3";
    case WalkedFind::From::Furniture: return "cabinets, crates, drawers";
    case WalkedFind::From::Wreck: return "wrecks";
    case WalkedFind::From::Lying: return "lying about";
    case WalkedFind::From::Fetched: return "found before, fetched";
    }
    return "";
}

// One raid as a book of its own. `out`: what was set out with.
inline Book entry(const LootData& items, const TownData& data, const WalkedHaul& h, const Things& out) {
    const auto pay = [&](const WalkedFind& f, int n) { return static_cast<double>(n) * data.worthOf(f.what.item) * data.rules.pay; };
    Book b;
    b.raids = 1;
    (h.how == RaidEnd::Left ? b.home : h.how == RaidEnd::Down ? b.down : b.sea) = 1;
    b.why[h.why.empty() ? "went down before" : h.why] = 1;
    b.minutes = h.seconds / 60.0;
    b.sites = h.sites, b.cases = h.cases, b.furniture = h.furniture, b.machines = h.machines;
    double fetched = 0.0;
    for (const WalkedFind& f : h.finds) {
        if (f.from == WalkedFind::From::Fetched) fetched += f.what.own > 0 ? askOf(data, f.what, f.what.own) : 0.0;
        else b.seen += pay(f, f.what.count), b.left += pay(f, f.what.count - f.carried);
        b.home1 += pay(f, f.home);
        if (f.home > 0) b.from[fromName(f)] += pay(f, f.home), b.kinds[kindKey(items.find(f.what.item)->kind)] += pay(f, f.home);
        if (!f.site.empty()) b.at[f.site].pay += pay(f, f.carried);
        if (!f.robot.empty()) b.met[f.robot].pay += pay(f, f.carried);
    }
    b.kit = kitOf(data, out);
    const double lost = h.lost ? kitOf(data, h.lost->things) : 0.0;
    b.used = std::max(b.kit + fetched - kitOf(data, h.things) - lost, 0.0);
    b.lostKit = lost;
    if (h.lost)
        for (const Thing& t : h.lost->things) b.lostFinds += static_cast<double>(std::max(t.stack.found(), 0)) * data.worthOf(t.stack.item) * data.rules.pay;
    b.fetchedKit = fetched;
    b.packsLost = h.lost ? 1 : 0;
    b.packsFetched = h.fetched ? 1 : 0;
    if (h.home) b.slots = h.slots, b.kg = h.kg, b.full = std::max(h.slots, h.kg) > 0.9f ? 1 : 0;
    for (const auto& [site, s] : h.at) {
        Book::Site& at = b.at[site.empty() ? kBetween : site];
        at.raids += 1, at.minutes += s / 60.0;
    }
    for (const auto& [robot, m] : h.met) {
        Book::Machine& to = b.met[robot];
        to.fights = m.fights, to.broken = m.broken, to.ran = m.ran, to.downed = m.downed, to.minutes = m.seconds / 60.0, to.damage = m.damage;
        b.damage += m.damage;
    }
    return b;
}

inline std::string number(const char* format, double v) {
    char text[32];
    std::snprintf(text, sizeof text, format, v);
    return text;
}

// --- The other questions the tool answers (market_looks.cpp) ------------------------------------
// Each site: its places by tier, what they are worth, the machines, the way there and the sea.
void printMap(const LootData& items, const TownData& data, const RaidRules& rules, const MovementTuning& move, std::shared_ptr<const FlatsLand> land);
// How much longer the ways are than straight lines, measured on the baked ways of the smallest machine.
void printWays(const std::shared_ptr<const FlatsLand>& land);
// What can be bought or built and then sold or delivered at a profit: every recipe, trader and contract.
void printLoops(const LootData& items, const TownData& data);
// A first raid, many times: with the free kit, and with what the test raid gives a new player.
void printFirst(const LootData& items, const TownData& data, const WalkedMap& map, const FightTable& fights, const std::vector<Walker>& who, int raids);
// One raid, line by line. `kit`: "free", "first", or items: "halyard,vest_50,pack".
void printRaid(const LootData& items, const TownData& data, const WalkedMap& map, const FightTable& fights, Walker who, const std::string& kit, u64 seed);

} // namespace wl
