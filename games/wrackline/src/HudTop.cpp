#include "HudTop.h"

namespace wl {

void HudTop::start(const RaidHudState& s) { m = s; }
void HudTop::update(const RaidHudState& s, const std::vector<size_t>& near, float) { m = s, m_near = near; }
void HudTop::draw(HudInk&, const RaidSays&) const {}

} // namespace wl
