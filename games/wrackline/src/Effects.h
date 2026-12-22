#pragma once
// Tracers, flashes, sparks, dust, bullet marks and falling-debris clean-up. Everything here is
// for the eye only: removing it changes nothing in the simulation.
#include "Sim.h"

namespace wl {

class Effects {
public:
    void build(World& world, const Art& art);
    void play(const FxEvent& e, const vec3& muzzle); // muzzle: of the drawn gun, for the flash
    void drawBullets(const std::vector<Bullet>& bullets, float alpha, const vec3& muzzle);
    void update(float dt);
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
