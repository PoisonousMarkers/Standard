#pragma once
// Tracers, flashes, sparks, dust, bullet marks and falling-debris clean-up. Everything here is
// for the eye only: removing it changes nothing in the simulation.
#include "Sim.h"

namespace wl {

// A flat ring one metre in radius, seen from both sides; `inside` 0 to 1 is the hole.
MeshData ringMesh(int sides, float inside);

class Effects {
public:
    void build(World& world, const Art& art);
    void play(const FxEvent& e, const vec3& muzzle); // muzzle: of the drawn gun, for the flash
    void drawBullets(const std::vector<Bullet>& bullets, float alpha, const vec3& muzzle);
    // The red line of a charging rail gun, and shells with the circles they will land in.
    void drawThreats(const std::vector<RailLine>& lines, const std::vector<Shell>& shells);
    void update(float dt, const vec3* muzzle = nullptr); // muzzle: where it is now; the flash of the last shot stays on it
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
