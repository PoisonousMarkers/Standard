#pragma once
// What a thing can do, in numbers, and how two of a kind differ. The guns' numbers are the ones the game shoots
// with. No screen.
#include "GunLevels.h"
#include "GunMods.h"
#include "Pack.h"

namespace wl {

struct Fact {
    std::string name;   // "Damage"
    std::string text;   // "18", "0.75 s"
    float value = 0.0f;
    int better = 0;     // 1: more is better, -1: less is, 0: neither, or no number
};
// `levels` for the numbers of a raised gun; without it they are those of level I. `parts` for what is on it; without them as if it had its
// standard ones.
std::vector<Fact> facts(const LootData& data, const Tuning& tuning, const Stack& s, const GunLevels* levels = nullptr, const GunModCatalog* parts = nullptr);

struct Compared {
    std::string name, text;  // of the first
    std::string other;       // of the second; empty: it has no such fact
    int verdict = 0;         // 1: the first is better, -1: worse, 0: the same or can't be said
};
// Side by side. Facts only the second one has come last, with an empty `text`.
std::vector<Compared> compare(const std::vector<Fact>& a, const std::vector<Fact>& b);

// What it makes sense to hold `s` against out of what you will take along: a gun against your guns, a pack
// against your pack, a part against the one it would replace (as a stack of its own). Those of the same item come first.
std::vector<Stack> rivals(const LootData& data, const Pack& pack, const Stack& s);

} // namespace wl
