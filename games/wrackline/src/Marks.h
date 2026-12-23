#pragma once
// What stays on a surface for a while: bullet marks, scorches, footprints and tyre tracks. For the eye only.
#include "Sim.h"

namespace wl {

enum class Ground { Concrete, Steel, Shell, Silt };

class Marks {
public:
    void build(World& world, Renderer& renderer);
    void setDetail(float share);                 // GraphicsSettings::effects: how many are kept
    void bullet(const vec3& at, const vec3& normal, Ground ground, float size);
    void scorch(const vec3& at, const vec3& normal, float size);
    // The player's soles and the machines' wheels; `water`: height of the sea, which washes tracks away.
    void follow(const Sim& sim, float water, float dt);
    void update(float dt);
    void draw(Renderer& renderer);               // after the world
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
