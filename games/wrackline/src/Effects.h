#pragma once
// Tracers, flashes, sparks, dust, bullet marks and falling-debris clean-up. Everything here is
// for the eye only: removing it changes nothing in the simulation.
#include "Marks.h"

namespace wl {

// A flat ring one metre in radius, seen from both sides; `inside` 0 to 1 is the hole.
MeshData ringMesh(int sides, float inside);

class Effects {
public:
    void build(World& world, const Art& art);
    void on(const Sim& sim); // the ground they are on, for what is played before the first follow()
    void play(const FxEvent& e, const vec3& muzzle); // muzzle: of the drawn gun, for the flash
    void drawBullets(const std::vector<Bullet>& bullets, float alpha, const vec3& muzzle);
    // The red line of a charging rail gun, and shells with the circles they will land in.
    void drawThreats(const std::vector<RailLine>& lines, const std::vector<Shell>& shells);
    // What goes on as long as something does: smoke from damaged machines, wheels in silt, wakes. `water`: height of the sea.
    void follow(const Sim& sim, float water, float dt);
    void setDetail(float share); // GraphicsSettings::effects
    Marks& marks() { return m_marks; }
    void update(float dt);
    void clear();

private:
    Marks m_marks;
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
