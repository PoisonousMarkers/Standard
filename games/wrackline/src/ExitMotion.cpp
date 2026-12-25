#include "ExitMotion.h"
#include "PlayerModel.h"
#include "RaidGround.h"
#include <algorithm>
#include <cmath>

namespace wl {
namespace {
float ramp(float a, float b, float t) { return glm::smoothstep(a, b, t); }
vec3 afloat(vec3 at, float water) { at.y = std::max(at.y, water); return at; }
float facing(vec3 d) { return std::atan2(-d.x, -d.z); }
vec3 sideOf(vec3 d, vec3 fallback) {
    d.y = 0.0f;
    return glm::dot(d, d) < 0.001f ? fallback : glm::normalize(d);
}
vec3 outside(const ExitPlace& e) { return sideOf(e.board - e.at, math::kRight); }
bool vehicle(const ExitPlace& e) { return e.kind == ExitKind::Boat || e.kind == ExitKind::Skip; }
} // namespace

float ExitMotion::lid() const { return ramp(0.55f, 1.15f, left) * (1.0f - ramp(2.32f, 2.90f, left)); }
float ExitMotion::gate() const { return ramp(0.74f, 1.37f, left) * (1.0f - ramp(2.31f, 2.98f, left)); }

vec3 ExitMotion::gateButton(const ExitPlace& e) const {
    // On the yard the plate is in front of the arch. On the Flats its centre is under it.
    const vec3 centre = e.board == e.at ? vec3(-RaidGround::kHalfWidth + 0.5f, e.at.y, e.at.z) : e.at;
    const float pressed = ramp(0.45f, 0.55f, left) * (1.0f - ramp(0.62f, 0.75f, left));
    return centre + math::kUp * math::lerp(1.23f, 4.19f, gate()) - outside(e) * (0.21f + 0.035f * pressed);
}

vec3 ExitMotion::bellGrip(const ExitPlace& e, float water) const {
    const float pull = ramp(0.35f, 0.58f, call) * (1.0f - ramp(0.66f, 0.85f, call));
    const vec3 side = reaching() ? sideOf(start - e.at, -yawRight(e.yaw)) : -yawRight(e.yaw);
    return afloat(e.at, water) + side * 0.73f + math::kUp * (0.61f - 0.22f * pull);
}

vec3 ridePosition(const ExitPlace& e, float water, float until, float leaving) {
    const float in = ramp(0.0f, ExitMotion::approach, until);
    const float out = std::clamp(leaving - 0.98f, 0.0f, 3.4f);
    const vec3 at = afloat(e.board, water);
    if (e.kind == ExitKind::Skip) return at + math::kUp * (9.0f * in + 8.3f * ramp(0.0f, 2.3f, out));
    return at + yawForward(e.yaw) * (2.5f * out * out - 24.0f * in) + math::kUp * (0.07f * std::sin(out * 4.0f));
}

ExitMotion exitFilm(const ExitPlace& e, int index, float water, float seconds) {
    ExitMotion m;
    m.index = index;
    m.film = true;
    m.until = 4.6f - seconds;
    m.left = seconds - (vehicle(e) ? 5.0f : 0.4f);
    m.call = seconds - 0.25f;
    const vec3 side = yawRight(e.yaw);
    if (vehicle(e)) {
        const vec3 post = afloat(e.at, water) - side * (e.kind == ExitKind::Boat ? 1.15f : 0.77f);
        const vec3 boarding = afloat(e.board, water) - side * 1.65f;
        const float walk = ramp(2.4f, 4.95f, seconds);
        m.start = glm::mix(post, boarding, walk) + yawForward(e.yaw) * (0.95f * std::sin(math::kPi * walk));
        if (e.kind == ExitKind::Boat) m.start.y -= 1.05f;
    } else m.start = e.at + (e.kind == ExitKind::Gate ? outside(e) * 1.25f : yawForward(e.yaw) * 0.88f);
    return m;
}

void ExitMotion::pose(const ExitPlace& e, float water, PlayerPose& p) const {
    const bool boat = e.kind == ExitKind::Boat;
    const vec3 up = math::kUp;
    if (!film && !leaving() && (!reaching() || p.aim > 0.1f || p.sinceShot < 0.2f || glm::length(p.velocity) > 1.5f)) return;
    if (!film && !leaving() && !vehicle(e)) return;
    p.cameraDistance = 5.0f;
    p.gunLowered = true;
    p.aim = p.kick = 0.0f;
    p.reload = p.swap = p.change = 1.0f;
    p.load.active = p.sprinting = p.tool = p.toolOut = false;
    p.state = MoveState::Ground;
    p.world = nullptr;
    p.velocity = vec3(0.0f);
    p.feet = start;
    p.pitch = 0.0f;
    const auto reach = [&](vec3 grip) {
        p.search = {};
        p.search.kind = SearchView::Kind::Control;
        p.search.id = index;
        p.search.at = grip;
        p.search.opening = true;
        p.yaw = facing(grip - p.feet);
    };
    if (e.kind == ExitKind::Gate) {
        const vec3 front = outside(e);
        p.yaw = facing(-front);
        const float approachGate = ramp(0.0f, 0.40f, left), walk = ramp(1.02f, 2.54f, left);
        const vec3 pad = ExitMotion{}.gateButton(e) - 1.23f * up;
        const vec3 stop = pad + 0.58f * front;
        p.feet = glm::mix(glm::mix(start, stop, approachGate), pad - 3.30f * front, walk);
        p.velocity = (stop - start) * (3.2f * std::sin(math::kPi * approachGate)) - front * (3.6f * std::sin(math::kPi * walk));
        p.stride = 4.0f * approachGate + 15.0f * walk;
        if (left > 0.08f && left < 0.69f) reach(gateButton(e));
    } else if (e.kind == ExitKind::Hatch) {
        const float step = ramp(0.82f, 1.57f, left), down = ramp(1.30f, 2.36f, left);
        const vec3 side = sideOf(start - e.at, yawForward(e.yaw));
        const vec3 edge = glm::mix(start, e.at + 0.82f * side, ramp(0.0f, 0.37f, left));
        p.feet = glm::mix(edge, e.at, step) + up * (0.21f * step - 2.3f * down);
        p.yaw = facing(-side);
        p.stride = 5.0f * step;
        p.velocity = -side * std::sin(math::kPi * step);
        p.crouch = ramp(0.05f, 0.48f, left) * (1.0f - ramp(1.58f, 2.12f, left));
        if (left >= 0.0f && left < 0.84f) {
            const vec3 hinge = e.at + 0.124f * up - 0.75f * yawForward(e.yaw);
            reach(hinge + glm::angleAxis(lid() * 1.72f, yawRight(e.yaw)) * (e.at + 0.30f * up - hinge));
        }
    } else if (!leaving()) {
        const vec3 post = afloat(e.at, water);
        const vec3 side = sideOf(start - post, -yawRight(e.yaw));
        p.yaw = facing(-side);
        if (film && call > 1.0f) {
            p.yaw = facing(yawRight(e.yaw));
            const float walk = ramp(2.15f, 4.7f, call);
            p.velocity = yawRight(e.yaw) * (1.85f * std::sin(math::kPi * walk));
            p.stride = 12.0f * walk;
            if (boat) p.state = MoveState::Swim;
        }
        if (reaching()) {
            const float weight = ramp(0.0f, 0.34f, call) * (1.0f - ramp(0.54f, 0.85f, call));
            p.feet = glm::mix(start, post + (boat ? 1.15f : 0.76f) * side - (boat ? 1.06f : 0.0f) * up, weight);
            reach(boat ? bellGrip(e, water) : post + side * 0.13f + up * 1.40f);
        }
    } else {
        const float step = ramp(0.06f, 0.97f, left), jump = std::sin(math::kPi * step);
        const vec3 ride = ridePosition(e, water, 0.0f, left);
        const vec3 ahead = sideOf(e.board - start, yawForward(e.yaw));
        p.feet = glm::mix(start, ride + up * (boat ? 0.21f : 0.12f), step) + up * ((boat ? 1.12f : 0.22f) * jump);
        p.yaw = facing(ahead);
        p.velocity = ahead * (2.2f * jump);
        p.stride = 7.2f * step;
        p.crouch = 0.45f * ramp(0.62f, 0.93f, left) * (1.0f - ramp(0.93f, 1.42f, left));
        if (boat) p.crouch += 0.45f * ramp(1.52f, 2.5f, left);
    }
}

void ExitMotion::view(const ExitPlace& e, float water, vec3& eye, vec3& look) const {
    const vec3 up = math::kUp, side = yawRight(e.yaw), front = yawForward(e.yaw);
    if (vehicle(e)) {
        const float wide = film ? ramp(0.86f, 2.38f, call) : 1.0f;
        const vec3 post = afloat(e.at, water), deck = afloat(e.board, water);
        const vec3 ride = ridePosition(e, water, 0.0f, left);
        look = glm::mix(post + up * (e.kind == ExitKind::Boat ? 0.33f : 1.14f) - side * 0.34f,
                        deck + 1.25f * up + (ride - deck) * 0.76f, wide);
        const vec3 close = e.kind == ExitKind::Boat ? 3.4f * front - 1.70f * side + up * 1.39f : 2.4f * front - 1.65f * side + up * 1.62f;
        if (e.kind == ExitKind::Boat) look += up * (0.61f * (1.0f - wide));
        eye = glm::mix(post + close, deck + 5.9f * front - 2.9f * side + 2.45f * up + (ride - deck) * 0.42f, wide);
    } else if (e.kind == ExitKind::Hatch) {
        eye = e.at + 2.6f * side + 2.3f * front + 2.35f * up;
        look = e.at + 0.55f * up;
    } else {
        const float wide = ramp(0.53f, 1.51f, left);
        const vec3 pad = ExitMotion{}.gateButton(e);
        eye = pad + outside(e) * math::lerp(2.5f, 5.7f, wide) - glm::cross(up, outside(e)) * 1.83f + up * math::lerp(0.48f, 1.02f, wide);
        look = pad + up * (0.29f * wide);
    }
}
} // namespace wl
