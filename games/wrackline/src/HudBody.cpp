#include "HudBody.h"

namespace wl {

void HudBody::start(const HudState& s) { m = s, m_health = s.health; }
void HudBody::update(const HudState& s, float dt) { m = s, m_health = math::damp(m_health, s.health, 9.0f, dt); }
void HudBody::hurt(float, VestTook) {}
void HudBody::draw(HudInk&) const {}

} // namespace wl
