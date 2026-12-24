#include "Opening.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
// From rest, faster and faster, and at the stop with some speed left: 0..1.
float swing(float s) { return s * s * (1.8f - 0.8f * s); }
// From rest to rest.
float glide(float s) { return s * s * (3.0f - 2.0f * s); }
// 0 at both ends, 1 at the most, and it dies away.
float bounce(float s) { return 1.73f * std::sin(math::kPi * s) * (1.0f - s); }
} // namespace

float Opening::amount(int part, float t) const {
    if (part < 0) return 0.0f;
    const Part& p = parts[static_cast<size_t>(part)];
    const float s = p.to > p.from ? math::saturate((t - p.from) / (p.to - p.from)) : t >= p.to ? 1.0f : 0.0f;
    if (s <= 0.0f || s >= 1.0f) return s;
    if (p.falls < 1.0f) return swing(std::min(s / p.falls, 1.0f));
    const float hit = p.fastening() ? 0.65f : 0.82f; // when it is at its stop
    if (s < hit) return swing(s / hit);
    const float back = p.angle != 0.0f ? std::min(math::radians(kBounce) / std::abs(p.angle), 0.05f) : 0.03f;
    return 1.0f - back * bounce((s - hit) / (1.0f - hit));
}

mat4 Opening::pose(int part, float t) const {
    if (part < 0) return mat4(1.0f);
    const Part& p = parts[static_cast<size_t>(part)];
    const float s = amount(part, t);
    vec3 moved = s * p.slide;
    float turned = s * p.angle;
    if (p.falls < 1.0f && p.to > p.from) {
        // It tips first and then drops, which keeps it on this side of the rim. It knocks once against what it leans on.
        const float after = math::saturate(((t - p.from) / (p.to - p.from) - p.falls) / (1.0f - p.falls)), down = std::min(after / 0.75f, 1.0f);
        moved += down * down * p.fall;
        turned += std::pow(down, 0.7f) * p.tips - (after > 0.75f ? std::copysign(math::radians(kBounce), p.tips) * bounce((after - 0.75f) / 0.25f) : 0.0f);
    }
    const mat4 own = glm::translate(mat4(1.0f), p.hinge + moved) * glm::mat4_cast(glm::angleAxis(turned, glm::normalize(p.axis))) * glm::translate(mat4(1.0f), -p.hinge);
    const float along = p.also == vec3(0.0f) ? 0.0f : glide(math::saturate((t - p.alsoFrom) / std::max(p.alsoTo - p.alsoFrom, 0.001f)));
    const mat4 all = glm::translate(mat4(1.0f), along * p.also) * own;
    return p.on >= 0 ? pose(p.on, t) * all : all;
}

} // namespace wl
