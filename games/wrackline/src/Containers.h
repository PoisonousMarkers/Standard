#pragma once
// STAND-IN: reads containers.json, and has the same for the four pieces that were there before. It goes when Loot
// knows the containers itself; only howItOpens() in SearchView.cpp, Loot.cpp, the film and its tests ask it.
#include "Tuning.h" // before it: Opening.h knows vec3 from there
#include "Opening.h"

namespace wl {

struct ContainerKind {
    std::string piece, name;
    vec3 size{1.0f};
    float mount = 0.0f; // m from the floor to its foot
    Opening how;
};
const ContainerKind* containerKind(const std::string& piece); // null: there is none
bool loadContainers(const std::string& text, std::string* error = nullptr); // done by itself where there are assets

} // namespace wl
