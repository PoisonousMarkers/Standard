#pragma once
// The Gantry's ring and beam as you see them. For the eye only, like RocketView: removing it changes
// nothing in the simulation. Its missiles are RocketView's.
#include "Sim.h"

namespace wl {

class GantryView {
public:
    void build(World& world, const Art& art);
    void draw(Sim& sim, float dt); // every drawn frame
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
