#include "HudHazard.h"
#include <cmath>

namespace wl {

using namespace hud;

void HudHazard::run(HudInk& ink, const Window& w, vec4 line, vec4 body) const {
    const auto point = [&](float share) { return vec2(w.at(share), w.base - w.high * level(share)); };
    // Column by column of the screen, so nothing shimmers.
    const int from = static_cast<int>(std::lround(w.from * ink.k)), to = static_cast<int>(std::lround(w.at(w.grown) * ink.k));
    for (int i = from; i < to; i += 2) {
        const float share = (static_cast<float>(i) + 1.0f - w.from * ink.k) / (w.wide * ink.k), h = w.high * level(share);
        if (h < 0.7f) continue;
        const float top = std::round((w.base - h) * ink.k);
        ink.l->rect({static_cast<float>(i), top}, {static_cast<float>(std::min(2, to - i)), std::round(w.base * ink.k) - top}, {vec3(body), ink.alpha * body.a * (share < w.now ? 0.35f : 1.0f)});
    }
    constexpr int kPieces = 90;
    for (int i = 0; i < kPieces; ++i) {
        const float a = static_cast<float>(i) / kPieces, b = static_cast<float>(i + 1) / kPieces;
        if (b > w.grown) break;
        const vec2 p = point(a), q = point(b), more = glm::normalize(q - p) * 0.4f;
        ink.stroke(p - more, q + more, b <= w.now ? kPast : line, 2.0f);
    }
}

} // namespace wl
