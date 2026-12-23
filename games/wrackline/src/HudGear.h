#pragma once
// Lower right: the gun in your hands with its magazine, the guns you carry besides, the gadgets, the weight of the
// pack, and over them what you just picked up.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudGear {
public:
    void start(const HudState& s);
    void update(const HudState& s, float dt);
    void took(const HudFind& find);
    void draw(HudInk& ink) const;

private:
    HudState m;
};

} // namespace wl
