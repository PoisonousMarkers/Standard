#pragma once
// The Gantry's beam as you see it, from when it burns. For the eye only, like RocketView: removing it changes
// nothing in the simulation. Its missiles are RocketView's.
#include "Sim.h"

namespace wl {

class GantryView {
public:
    void build(World& world, const Art& art);
    void draw(Sim& sim, float dt); // every drawn frame
    void draw(const Gantry* g, RobotContext& c, float dt); // of this one; none: only the ground cools
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
