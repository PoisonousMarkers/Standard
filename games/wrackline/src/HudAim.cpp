#include "HudAim.h"
#include <algorithm>

namespace wl {

vec2 onRing(float angle, float high) {
    const float up = std::min(245.0f * high / 1080.0f, 0.5f * high - 260.0f); // on a low screen it stays under the clock and what is said there
    return {std::sin(angle) * 470.0f * high / 1080.0f, -std::cos(angle) * up};
}

float besideFigure(float angle, vec2 boxFrom, vec2 boxTo, float high) {
    const vec2 room(58.0f, 34.0f); // half of a mark, with its point
    const auto clear = [&](float a) {
        const vec2 p = onRing(a, high);
        return p.x + room.x < boxFrom.x || p.x - room.x > boxTo.x || p.y + room.y < boxFrom.y || p.y - room.y > boxTo.y;
    };
    constexpr float kStep = math::kTau / 240.0f;
    for (int i = 0; i <= 120; ++i)
        for (const float to : {1.0f, -1.0f})
            if (const float a = angle + to * kStep * static_cast<float>(i); clear(a)) return a;
    return angle;
}

void HudAim::start(const HudState& s) { m = s; }
void HudAim::update(const HudState& s, float) { m = s; }
void HudAim::mark(Mark) {}
void HudAim::hurt(float, float, VestTook) {}
void HudAim::draw(HudInk&) const {}

} // namespace wl
