#pragma once
// The key and what it does, at the thing itself when it is in the picture, else under the aim.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudPromptCard {
public:
    void update(const HudPrompt& p, float dt); // empty: it goes
    void draw(HudInk& ink, bool tapReload = false) const;

private:
    HudPrompt m;
    float m_shown = 0.0f, m_fresh = 10.0f; // opacity; seconds since it names something else
    float m_held = 0.0f, m_done = 10.0f;   // the rim; seconds since it was full
    vec2 m_at{0.0f};                       // pixels: follows the thing calmly

    mutable bool m_left = false, m_placed = false; // which side of it the card is on: it stays there as long as it can
    mutable float m_x = 0.0f, m_sided = 10.0f;     // where it stood last, units; seconds since it jumped to another place
};

} // namespace wl
