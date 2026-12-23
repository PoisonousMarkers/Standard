#pragma once
// How the line gun, its hook, the lines and the trolley you hang from look. Stand-ins from the art kit until
// there are models: line_gun, line_hook, line_anchor and line_trolley in Props take their place.
#include "Sim.h"

namespace wl {

// Where the line gun is held; its front is -Z, and its origin where the right hand is.
struct LineGunHold {
    vec3 at{0.0f};
    quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 point(const vec3& p) const { return at + turn * p; }
};
LineGunHold lineGunHeld(const GunLine& gun, float side); // side: of the shoulder, -1..1
inline constexpr vec3 kLineGunFront{0.0f, -0.06f, -0.36f}, kLineGunTip{0.0f, 0.02f, -0.62f}; // the other hand; where the hook sits

class LineGunView {
public:
    void build(World& world, const Art& art);
    void update(const Sim& sim, float alpha); // every drawn frame

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
