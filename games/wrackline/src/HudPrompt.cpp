#include "HudPrompt.h"

namespace wl {

void HudPromptCard::update(const HudPrompt& p, float dt) {
    if (!p.empty()) m = p;
    m_shown = math::saturate(m_shown + (p.empty() ? -dt / 0.12f : dt / 0.15f));
}
void HudPromptCard::draw(HudInk&) const {}

} // namespace wl
