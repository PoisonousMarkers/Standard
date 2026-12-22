#pragma once
// Shows the gadgets: the bell, the pot and the charge in simple shapes, the way a throw will take, where
// a limpet will stick, and the fog. For the eye only: removing it changes nothing in the simulation.
#include "Sim.h"

namespace wl {

class GadgetView {
public:
    void build(World& world, PhysicsWorld& physics, const Art& art);
    void update(const Sim& sim, float alpha, float dt);
    void drawFog(Renderer& renderer); // after the world
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
