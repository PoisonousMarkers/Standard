#pragma once
// The key and what it does, at the thing itself when it is in the picture, else under the aim.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudPromptCard {
public:
    void update(const HudPrompt& p, float dt); // empty: it goes
    void draw(HudInk& ink) const;

private:
    HudPrompt m;
    float m_shown = 0.0f;
};

} // namespace wl
