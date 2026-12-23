#pragma once
// Where the eyes are: the aim of each gun, what a shot did, who has noticed you and from where you were hurt, and what
// your hands are busy with.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudAim {
public:
    void start(const HudState& s);
    void update(const HudState& s, float dt);
    void mark(Mark k);
    void hurt(float angle, float damage, VestTook vest);
    void draw(HudInk& ink) const;

private:
    HudState m;
};

} // namespace wl
