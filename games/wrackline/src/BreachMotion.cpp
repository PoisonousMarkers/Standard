#include "ExitMotion.h"
#include "PlayerModel.h"
#include <algorithm>
#include <cmath>

namespace wl {
namespace {
// Metres from the lifting screen. The apron is just proud of the trail.
constexpr float stop = 0.70f, step = 0.35f, apron = 0.009f;
constexpr float first = 1.26f, period = 0.22f; // PLACEHOLDER seconds per crouched step
constexpr int stepCount = 7;
} // namespace

float ExitMotion::grille() const {
    return glm::smoothstep(0.54f, 1.36f, left) * (1.0f - glm::smoothstep(2.36f, 2.98f, left));
}

void ExitMotion::breachPose(const ExitPlace& e, PlayerPose& p) const {
    const vec3 front = yawForward(e.yaw), right = -yawRight(e.yaw), up = math::kUp;
    p.yaw = std::atan2(front.x, front.z);
    const auto ramp = [&](float a, float b) { return glm::smoothstep(a, b, left); };
    const vec3 brace = e.at + front * stop + up * apron;
    const vec3 offset = front * std::clamp(glm::dot(start - brace, front), 0.08f, 0.60f)
                      + right * std::clamp(glm::dot(start - brace, right), -0.19f, 0.19f);

    // Rise through the knees to lift the bar. Let go under the lintel as the weights take over.
    p.crouch = 0.98f * (film ? ramp(0.02f, 0.48f) : 1.0f) - 0.79f * ramp(0.53f, 1.00f) + 0.81f * ramp(1.00f, first);
    if (left >= 0.0f && left < 1.02f) {
        p.search.kind = SearchView::Kind::Control;
        p.search.id = index;
        p.search.opening = true;
        p.search.contact = SearchView::Contact::Rail;
        p.search.at = e.at + front * 0.18f + up * (0.48f + 1.54f * grille());
        auto& grip = p.search.handles.emplace();
        grip.span = right * 0.235f;
        grip.palm = up;
        grip.effort = ramp(0.30f, 0.50f) * (1.0f - ramp(0.93f, 1.02f));
    }

    // The hips pass the supporting boot at mid-step. Ease into and out of the traverse
    // over the first and last half-steps without stopping at each footfall.
    const float phase = std::clamp((left - first) / period, 0.0f, float(stepCount));
    const float edge = std::min({phase, float(stepCount) - phase, 0.5f});
    const float ease = edge * (1.0f - 2.0f * edge) * (1.0f - 2.0f * edge);
    const float travel = phase + (phase < 0.5f ? -ease : ease);
    p.feet = brace + offset * (1.0f - ramp(0.0f, 0.48f)) - front * (step * travel)
           - right * (0.038f * std::sin(math::kPi * phase));
    p.stride = math::kPi * travel;
    const float align = std::clamp(left / 0.48f, 0.0f, 1.0f);
    p.velocity = -offset * (6.0f * align * (1.0f - align) / 0.48f)
               - front * (step / period * edge * (8.0f - 12.0f * edge));

    for (int i = 0; i < 2; ++i) {
        const float plant = i ? ramp(0.23f, 0.48f) : ramp(0.0f, 0.23f);
        const float side = i ? 1.0f : -1.0f;
        float distance = side * math::lerp(0.05f, 0.5f * step, plant);
        float lift = 0.095f * std::sin(math::kPi * plant);
        for (int n = 1 - i; n < stepCount; n += 2) {
            const float swing = glm::smoothstep(float(n), float(n + 1), phase);
            distance -= 2.0f * step * swing;
            lift += 0.083f * std::sin(math::kPi * swing);
        }
        const vec3 sole = brace + offset * (1.0f - plant) + right * (side * 0.155f) + front * distance;
        p.boots[static_cast<size_t>(i)] = {sole + up * lift, 1.0f};
    }
}

void ExitMotion::breachView(const ExitPlace& e, vec3& eye, vec3& look) const {
    const vec3 front = yawForward(e.yaw), right = -yawRight(e.yaw), up = math::kUp;
    // See the bar from beside the shoulder, then sight down the drain as the pack clears.
    const float follow = glm::smoothstep(0.88f, 2.65f, left);
    eye = e.at + front * (2.60f + 0.35f * follow) + right * (2.19f - 1.80f * follow)
        + up * (1.19f - 0.56f * follow);
    look = e.at + front * (0.47f - 1.31f * follow) + up * (0.92f - 0.23f * follow);
}
} // namespace wl
