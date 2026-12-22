#pragma once
// The Locker's rockets as you see them: their marks on the ground, the rockets and their smoke.
// For the eye only, like Effects: removing it changes nothing in the simulation.
#include "Rockets.h"
#include "Yard.h"

namespace wl {

class RocketView {
public:
    void build(World& world, const Art& art);
    void draw(const Rockets& rockets, float alpha, float radius); // radius: LockerTuning::radius, m; every drawn frame
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
