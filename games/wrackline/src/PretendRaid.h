#pragma once
// A raid that nobody plays, for trying out the town and for the market simulation: real cases with what they
// hold, what broken machines leave behind, and the limits of the pack. How much a raider gets done is a guess.
#include "Skills.h"
#include <functional>

namespace wl {

struct Raider {                // PLACEHOLDERS throughout: nobody has measured a raid yet
    double comesHome = 2.0 / 3.0; // from the design: two raids in three succeed
    int sites = 2;             // visited in one raid
    int cases = 4;             // opened, if there are that many
    int rounds = 40;           // fired from what you carry
    std::map<std::string, float> machines = {{"lark", 1.0f}, {"picker", 1.2f}, {"drover", 1.0f}, {"locker", 0.4f}, {"bulwark", 0.35f}, {"gantry", 0.03f}}; // broken in one raid, on average
};

struct PretendHaul {
    bool home = false;             // false: you went down
    std::vector<std::string> sites;
    int cases = 0, machines = 0;   // opened, broken
    Things things;                 // for Home::comeBack
    std::vector<Stack> found;      // of those, what you didn't bring
};

// `pack` is what you go out with, from Home::setOut. What is worth most for its weight goes in first; `worth`
// is asked for one of an item, and what gives 0 is left lying. The same seed gives the same raid.
PretendHaul pretendRaid(const LootData& data, Pack pack, u64 seed, const Raider& raider, const std::function<double(const std::string&)>& worth,
                        std::map<std::string, int>* coreless = nullptr); // Loot::coreless, from one raid to the next

Deeds pretendDeeds(const PretendHaul& haul); // what it would have counted for your skills

} // namespace wl
