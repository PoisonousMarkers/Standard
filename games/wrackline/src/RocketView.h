#pragma once
// The Locker's and the Gantry's rockets as you see them: the rockets and their smoke. Nothing shows where they will land.
// For the eye only, like Effects: removing it changes nothing in the simulation.
#include "Rockets.h"
#include "Yard.h"

namespace wl {

class RocketView {
public:
    void build(World& world, const Art& art);
    void draw(const Rockets& rockets, float alpha); // every drawn frame
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
