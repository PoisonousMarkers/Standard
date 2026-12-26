#include "ExitMotion.h"
#include "PlayerModel.h"
#include <algorithm>
#include <cmath>

namespace wl {
namespace {
float ease(float a, float b, float t) { return glm::smoothstep(a, b, t); }

// PLACEHOLDER timing. Keep the upward acceleration and the braking below gravity.
// The two constant-acceleration stretches flank a short run at full speed.
float travel(float t) {
    constexpr float run = 0.42f;
    constexpr float speed = 1.0f / (1.0f - run);
    const float edge = std::min(t, 1.0f - t);
    const float distance = edge < run ? 0.5f * speed * edge * edge / run : speed * (edge - 0.5f * run);
    return t < 0.5f ? distance : 1.0f - distance;
}
} // namespace

float ExitMotion::hoistHeight() const {
    constexpr float takeoff = 0.94f;
    const float fraction = leaving() ? (left - takeoff) / (duration - takeoff) : until / approach;
    return 9.0f * travel(std::clamp(fraction, 0.0f, 1.0f));
}

float ExitMotion::hoistPress() const {
    return ease(0.34f, 0.47f, call) * (1.0f - ease(0.56f, 0.72f, call));
}

void ExitMotion::hoistPose(const ExitPlace& e, PlayerPose& p) const {
    const auto reach = [&](vec3 target, SearchView::Contact contact) {
        p.search.id = index;
        p.search.kind = SearchView::Kind::Control;
        p.search.opening = true;
        p.search.contact = contact;
        p.search.at = target;
    };
    if (!leaving()) {
        vec3 side = start - e.at;
        side.y = 0.0f;
        side = glm::length(side) > 0.01f ? glm::normalize(side) : vec3(0, 0, 1);
        p.yaw = std::atan2(side.x, side.z);
        if (reaching()) {
            const float lean = ease(0.0f, 0.32f, call) * (1.0f - ease(0.63f, 0.85f, call));
            p.feet = glm::mix(start, e.at + 0.57f * side, lean);
            p.crouch = 0.12f * hoistPress();
            reach(e.at + vec3(0, 1.31f - 0.05f * hoistPress(), 0), SearchView::Contact::PushDown);
        } else if (film && call > 1.0f) {
            // Watch the cab descend, then turn down the open lane to meet the sill.
            const float t = std::clamp((call - 2.65f) / 1.70f, 0.0f, 1.0f);
            const vec3 step = e.board + vec3(0, 0, 1.58f) - (e.at + vec3(-0.28f, 0, 0.59f));
            p.velocity = step * (6.0f * t * (1.0f - t) / 1.70f);
            p.stride = 2.0f * math::kPi * ease(0.0f, 1.0f, t);
            p.yaw = math::lerp(-0.44f, 0.55f, ease(1.0f, 1.63f, call))
                  + 0.72f * ease(2.34f, 3.0f, call) - 1.27f * ease(3.84f, 4.47f, call);
            p.pitch = -0.88f * ease(1.1f, 1.84f, call) * (1.0f - ease(2.15f, 4.0f, call));
        }
        return;
    }

    // The two masts close off the sides. Keep the cut in the open boarding lane.
    const vec3 floor = e.board + math::kUp * (hoistHeight() + 0.16f);
    const float lane = std::clamp(start.x - e.board.x, -0.40f, 0.40f);
    const float from = std::clamp(start.z - e.board.z, 1.28f, 1.60f);
    const float lead = ease(0.02f, 0.34f, left);
    const float pass = ease(0.34f, 0.69f, left);
    const float brace = ease(0.69f, 0.93f, left);
    const float walk = ease(0.0f, 0.91f, left);
    const float plant = ease(0.0f, 0.09f, left);
    const float x = math::lerp(lane, -0.17f, walk);
    const float z = math::lerp(from, -0.11f, walk);
    p.feet = floor + vec3(x, -0.16f * (1.0f - ease(0.24f, 0.52f, left)), z);
    const float phase = std::clamp(left / 0.91f, 0.0f, 1.0f);
    p.velocity = vec3(-0.17f - lane, 0, -0.11f - from) * (6.0f * phase * (1.0f - phase) / 0.91f);
    p.yaw = 0.15f * brace;
    p.stride = 2.0f * math::kPi * walk;
    // Lift the toe clear before crossing the lip. Advance the trailing boot past
    // the first, then set the leading boot wide to take the initial cable load.
    const float sill = math::lerp(lane, -0.17f, 0.39f);
    const vec3 first = glm::mix(vec3(lane, -0.16f, from), vec3(sill, 0, 0.72f), lead);
    const vec3 last = glm::mix(first, vec3(-0.17f, 0, -0.24f), brace);
    const float rise = -0.16f * (1.0f - ease(0.34f, 0.41f, left));
    const vec3 other = glm::mix(vec3(lane, rise, from), vec3(-0.17f, 0, 0.02f), pass);
    const float up = 0.19f * std::sin(math::kPi * lead) + 0.12f * std::sin(math::kPi * brace);
    p.boots[0] = {floor + last + vec3(-0.17f, up, 0), plant};
    p.boots[1] = {floor + other + vec3(0.17f, 0.23f * std::sin(math::kPi * pass), 0), plant};
    p.crouch = 0.26f * ease(0.08f, 0.28f, left) * (1.0f - ease(0.31f, 0.54f, left))
             + 0.32f * ease(0.63f, 1.04f, left) - 0.22f * ease(1.45f, 2.18f, left)
             + 0.14f * ease(2.86f, 3.0f, left);
    if (left >= 0.62f) {
        reach(floor + vec3(-0.48f, 1.36f, -0.60f), SearchView::Contact::Handle);
        // Fingers wrap a vertical grip from the side.
        p.search.handles = SearchView::Handles{vec3(0.0f), p.side >= 0 ? math::kRight : -math::kRight, false, brace};
    }
}

void ExitMotion::hoistView(const ExitPlace& e, vec3& eye, vec3& look) const {
    const float wide = film ? ease(0.86f, 2.52f, call) : 1.0f;
    const float lift = leaving() ? hoistHeight() : 0.0f;
    const float pan = film ? ease(1.30f, 2.18f, call) * (1.0f - ease(2.2f, 4.22f, call)) : 0.0f;
    eye = glm::mix(e.at + vec3(-1.95f, 1.58f, 0.88f),
                   e.board + vec3(-1.51f, 1.82f + 0.84f * lift, 4.67f + 1.8f * pan), wide);
    look = glm::mix(e.at + vec3(-0.14f, 1.20f, 0.26f),
                    e.board + vec3(0.0f, 1.14f + lift + 1.67f * pan, 0.56f * (1.0f - ease(0.0f, 0.9f, left))), wide);
}
} // namespace wl
