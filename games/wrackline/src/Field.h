#pragma once
// Ground to play on that is not the yard: what the simulation has to know about it. The yard's own
// rules (areas, targets that come back, the tank) are off there, and the sea is on.
#include "Distractions.h"
#include "Robots.h"
#include <string>
#include <vector>

namespace wl {

// One machine and where it works.
struct Post {
    std::string id; // its own for the whole raid, and the same in the next one: "keelyard drover"
    RobotKind kind = RobotKind::Drover;
    Spot at;
    Zone home;               // it fights in here
    std::vector<vec3> route; // on the ground; none for a Lark
};

struct Field {
    std::function<void(World&, const Art&)> build;
    // For the Drover, Picker and Locker, and the wide one for the Bulwark: both with bandHeight, for the tide.
    NavMeshSettings nav, wideNav;
    Spot start;
    std::vector<Post> posts;
    std::vector<Distractions::Spot> distractions; // crates to tip and cables to cut
    std::function<float(const vec3&)> ground;      // height of the bare ground there
    std::function<const char*(const vec3&)> place; // the name of where that is; "" between two
};

} // namespace wl
