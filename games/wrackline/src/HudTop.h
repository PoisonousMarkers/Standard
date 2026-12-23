#pragma once
// Along the top of a raid: the compass, the tide with the time that is left, the place you stand in, the ways out, the
// lost pack, what is said, and the marks that stand over things in the world.
#include "HudInk.h"
#include "RaidHud.h"

namespace wl {

class HudTop {
public:
    void start(const RaidHudState& s);
    void update(const RaidHudState& s, const std::vector<size_t>& near, float dt); // near: the ways out that show
    void draw(HudInk& ink, const RaidSays& says) const;

private:
    RaidHudState m;
    std::vector<size_t> m_near;
};

} // namespace wl
