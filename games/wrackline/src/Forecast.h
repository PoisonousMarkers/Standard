#pragma once
// What the Radio room in High Staithe knows of the next raid before you go: how long it is, when the water is
// lowest, when each way out opens and closes, and when the sea is back at each site. The same rules and the same
// tide as the raid itself, so it is never wrong.
#include "RaidLand.h"

namespace wl {

struct Forecast {
    double length = 0.0;               // of the raid; every time here is a second on its clock
    double lowFrom = 0.0, lowTo = 0.0; // slack water
    float lowest = 0.0f;               // m, the height of the water then
    struct Exit {
        std::string name;
        ExitKind kind = ExitKind::Gate;
        double from = 0.0, to = 0.0; // kNever if it never opens
    };
    std::vector<Exit> exits;
    struct Site {
        std::string name;
        double floods = 0.0; // kNever: it stays dry
    };
    std::vector<Site> sites;
};
Forecast forecast(const RaidLand& land, const RaidRules& rules, Difficulty d);

// Where heavy machines go, for the Radio room's level 2: "Outfall: Bulwark".
struct HeavyPatrol {
    std::string machine, site;
    vec3 at{0.0f}; // where its way begins
};
std::vector<HeavyPatrol> heavyPatrols(const RaidLand& land);

} // namespace wl
