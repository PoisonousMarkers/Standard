#include "HudGear.h"

namespace wl {

void HudGear::start(const HudState& s) { m = s; }
void HudGear::update(const HudState& s, float) { m = s; }
void HudGear::took(const HudFind&) {}
void HudGear::draw(HudInk&) const {}

} // namespace wl
