#include "WorkMotion.h"
#include "PlayerModel.h"
#include <algorithm>
#include <cmath>

namespace wl {
namespace {
// PLACEHOLDER seconds. Let the shooting hand put the gun away before either hand loads the mechanism.
struct Timing {
    float start, stop, total;
};
constexpr Timing timing(Device d) {
    switch (d) {
    case Device::Archive: return {0.64f, 1.78f, 2.18f};
    case Device::Relay: return {0.60f, 1.42f, 1.86f};
    case Device::Single: return {0.46f, 0.89f, 1.29f};
    case Device::Double: return {0.45f, 1.04f, 1.46f};
    case Device::Optics: return {0.58f, 1.31f, 1.78f};
    case Device::Intake: return {0.62f, 1.66f, 2.13f};
    case Device::Return: return {0.63f, 1.53f, 2.00f};
    case Device::Press: return {0.65f, 1.91f, 2.40f};
    case Device::Count: break;
    }
    return {0.0f, 1.0f, 1.0f};
}
float travel(Device d, float u) {
    const auto ease = [u](float a, float b) { return glm::smoothstep(a, b, u); };
    switch (d) {
    case Device::Relay: // Break free, go over centre and rebound against the stop.
        return 0.12f * ease(0, 0.36f) + 0.91f * ease(0.28f, 0.85f) - 0.03f * ease(0.85f, 1);
    case Device::Single: return 0.84f * ease(0, 0.84f) + 0.16f * ease(0.76f, 1);
    case Device::Double: return 0.09f * ease(0, 0.26f) + 0.91f * ease(0.31f, 1);
    case Device::Optics: return 0.17f * ease(0, 0.34f) + 0.83f * ease(0.30f, 1);
    case Device::Intake: return 0.32f * ease(0, 0.48f) + 0.68f * ease(0.42f, 1);
    case Device::Return: return 0.76f * ease(0.22f, 0.61f) + 0.24f * ease(0.63f, 0.82f);
    case Device::Press: return 0.60f * ease(0, 0.43f) + 0.24f * ease(0.39f, 0.82f) + 0.16f * ease(0.8f, 1);
    default: return ease(0, 1);
    }
}
const vec3 kZ{0, 0, 1};
} // namespace

float WorkMotion::duration() const { return timing(device).total; }

Transform WorkMotion::control() const {
    const Timing clock = timing(device);
    const float u = math::saturate((t - clock.start) / (clock.stop - clock.start));
    const auto state = [&](float amount) { return math::lerp(static_cast<float>(before), static_cast<float>(after), amount); };
    const float at = state(travel(device, u));
    Transform out{anchor};
    switch (device) {
    case Device::Archive: {
        // Withdraw the cartridge clear of the slot before lifting it to the chest.
        const float slide = state(glm::smoothstep(0.0f, 0.58f, u)), lift = state(glm::smoothstep(0.56f, 1.0f, u));
        out.position += vec3(0, 0.36f * lift, 0.32f * slide);
        break;
    }
    case Device::Relay: out.rotation = glm::angleAxis(math::radians(15.0f + 135.0f * at), math::kRight); break;
    case Device::Single: out.rotation = glm::angleAxis(math::radians(60.0f * (2.0f - at)), kZ); break;
    case Device::Double: out.position.x += 0.16f * (at - 2.0f); break;
    case Device::Optics: out.position.z += 0.24f * at; break;
    case Device::Intake:
        out.rotation = glm::angleAxis(-0.5f * math::kPi * at, kZ);
        break;
    case Device::Return:
        // Pull the spring-loaded hub off its dogs before turning. Seat it again at either stop.
        if (before != after) out.position.z += 0.126f * (glm::smoothstep(0.0f, 0.22f, u) - glm::smoothstep(0.82f, 1.0f, u));
        out.rotation = glm::angleAxis(0.5f * math::kPi * at, kZ);
        break;
    case Device::Press: out.rotation = glm::angleAxis(math::radians(20.0f + 105.0f * at), math::kRight); break;
    case Device::Count: break;
    }
    return out;
}

void WorkMotion::pose(PlayerPose& p) const {
    const Timing clock = timing(device);
    if (device == Device::Count || !p.alive || t <= 0.0f || t >= clock.total) return;
    const float left = clock.total - t;
    const float weight = glm::smoothstep(0.0f, 0.34f, t) * glm::smoothstep(0.0f, 0.28f, left);
    const float height = device == Device::Archive ? 0.65f : device == Device::Relay ? 1.34f : 1.22f;
    const vec3 stand = anchor + vec3(0, -height, 0.75f);
    p.feet = glm::mix(p.feet, stand, weight);
    p.yaw -= std::remainder(p.yaw, math::kTau) * weight;
    p.pitch *= 1.0f - weight;
    p.velocity = vec3(0.0f);
    p.state = MoveState::Ground;
    p.aim = p.kick = p.rising = p.roll = 0.0f;
    p.melee = p.reload = p.change = p.swap = 1.0f;
    p.load.active = p.tool = p.toolOut = p.sprinting = p.stepsUp = false;
    p.gunLowered = true;
    p.crouch *= 1.0f - weight;
    p.search = {};
    if (left < 0.32f) return; // the hands release before the feet move back

    const Transform part = control();
    SearchView& v = p.search;
    v.kind = SearchView::Kind::Control;
    v.id = static_cast<int>(device);
    v.opening = true;
    v.openTime = clock.total;
    v.progress = t / clock.total;
    auto& grip = v.handles.emplace();
    vec3 middle(0.0f);
    switch (device) {
    case Device::Archive: middle.z = 0.105f, grip.span.x = 0.13f; break;
    case Device::Relay: middle.y = 0.24f, grip.span.x = 0.17f; break;
    case Device::Single:
        middle = {0, 0.085f, 0.06f};
        grip.palm = part.rotation * -math::kUp;
        break;
    case Device::Double: middle.z = 0.07f; break;
    case Device::Optics: middle.z = 0.085f, grip.span.x = 0.135f; break;
    case Device::Intake:
    case Device::Return: {
        // Start astride a diagonal, ending on the opposite one without crossing the wrists.
        middle.z = 0.055f;
        const float lead = device == Device::Intake ? 0.25f : -0.25f;
        const vec3 radial = part.rotation * glm::angleAxis(lead * math::kPi, kZ) * math::kRight;
        grip.span = 0.235f * radial;
        grip.palm = -radial;
        grip.opposed = true;
        break;
    }
    case Device::Press: middle.y = 0.36f, grip.span.x = 0.14f; break;
    case Device::Count: return;
    }
    v.at = part.position + part.rotation * middle;
    const float brace = glm::smoothstep(clock.start - 0.18f, clock.start, t);
    const float release = glm::smoothstep(clock.stop - 0.08f, clock.stop + 0.10f, t);
    grip.effort = brace * (1.0f - release);
}
} // namespace wl
