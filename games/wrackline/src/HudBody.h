#pragma once
// Lower left: the air gauge with your health and your breath, the plates of your vest, what mends you, and how far
// away you can be heard.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudBody {
public:
    void start(const HudState& s);
    void update(const HudState& s, float dt);
    void hurt(float damage, VestTook vest);
    void draw(HudInk& ink) const;

private:
    HudState m;
    float m_health = 100.0f; // as it is shown
};

} // namespace wl
