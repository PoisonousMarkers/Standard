#pragma once
// X on the gamepad: a tap reloads and holding it uses what is ahead, except at a case that still has to be
// opened or searched, where a tap is enough.

namespace wl {

struct PadUse {
    static constexpr float kHold = 0.25f; // s: longer than a tap for reloading

    // Once a frame. Is this press the use key? `tap`: there is such a case ahead; `hold`: there is something to use.
    bool step(bool down, bool tap, bool hold, float dt) {
        if (!down) {
            held = 0.0f;
            return false;
        }
        if (held <= 0.0f) tapped = tap; // it has to be ahead when X goes down, so running past one opens nothing
        held += dt;
        return (tapped && tap) || (held >= kHold && hold);
    }

    float held = 0.0f; // s
    bool tapped = false;
};

} // namespace wl
