#pragma once
// What the display says about the game, without a screen: the words for the use key, how rare a find is, and the
// curve of a raid's tide. The scenes add where on the screen it is.
#include "Hud.h"
#include "Loot.h"
#include "Raid.h"

namespace wl {

struct Ahead {
    HudPrompt prompt; // empty: nothing there; its `at` is for the scene
    vec3 at{0.0f};    // the thing, a little over it
};
// `key`: what is to be pressed, "E" or "Hold X". It is left out where it would do nothing. A weight is only said when it
// is more than you can carry without getting slower, or can carry at all: what you took is listed with it anyway.
Ahead lootAhead(const Loot& loot, const std::string& key);
Ahead raidAhead(const Raid& raid, const RaidPlayer& player, const std::string& key, bool hatchKey);

// How special a find is, 0 to 3: by what it is worth in town, since that is what you carry it home for. A core is never
// ordinary, and what no trader has a price for, a page of the ledger, is the rarest there is.
int rareOf(const ItemDef& item, int worth);

float markOver(ExitKind kind); // m: how high over its place a mark clears a way out
const char* exitSign(ExitKind kind);
std::vector<float> tideCurve(const Raid& raid, int steps = 120); // from 0, its lowest, to 1

} // namespace wl
