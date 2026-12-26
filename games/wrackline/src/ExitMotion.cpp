#include "ExitMotion.h"
#include "PlayerModel.h"
#include "RaidGround.h"
#include <algorithm>
#include <cmath>

namespace wl {
namespace {
float ramp(float a, float b, float t) { return glm::smoothstep(a, b, t); }
float rate(float a, float b, float t) {
    const float u = std::clamp((t - a) / (b - a), 0.0f, 1.0f);
    return 6.0f * u * (1.0f - u) / (b - a);
}
vec3 afloat(vec3 at, float water) { at.y = std::max(at.y, water); return at; }
float facing(vec3 d) { return std::atan2(-d.x, -d.z); }
vec3 sideOf(vec3 d, vec3 fallback) {
    d.y = 0.0f;
    return glm::dot(d, d) < 0.001f ? fallback : glm::normalize(d);
}
vec3 outside(const ExitPlace& e) { return sideOf(e.board - e.at, math::kRight); }
bool vehicle(const ExitPlace& e) { return e.kind == ExitKind::Boat || e.kind == ExitKind::Skip || e.kind == ExitKind::Hoist; }
} // namespace

float ExitMotion::lid() const { return ramp(0.55f, 1.15f, left) * (1.0f - ramp(2.32f, 2.90f, left)); }
quat ExitMotion::lidTurn() const { return glm::angleAxis(1.72f * lid(), math::kRight); }
quat ExitMotion::lockTurn() const {
    const float turn = ramp(0.34f, 0.55f, left) * (1.0f - ramp(2.78f, 3.0f, left));
    return lidTurn() * glm::angleAxis(0.5f * math::kPi * turn, math::kUp);
}
vec3 ExitMotion::lockCentre() const { return hinge + lidTurn() * (vec3(0.0f, 0.28f, 0.0f) - hinge); }
float ExitMotion::skipButton() const {
    return 1.40f - 0.06f * ramp(0.35f, 0.47f, call) * (1.0f - ramp(0.56f, 0.72f, call));
}
float ExitMotion::press() const { return ramp(0.45f, 0.55f, left) * (1.0f - ramp(0.62f, 0.75f, left)); }
float ExitMotion::gate() const { return ramp(0.74f, 1.37f, left) * (1.0f - ramp(2.31f, 2.98f, left)); }

vec3 ExitMotion::gateButton(const ExitPlace& e) const {
    // On the yard the plate is in front of the arch. On the Flats its centre is under it.
    const vec3 centre = e.board == e.at ? vec3(-RaidGround::kHalfWidth + 0.5f, e.at.y, e.at.z) : e.at;
    return centre + math::kUp * std::min(1.23f + shutterLift * gate(), 4.19f) - outside(e) * (0.21f + stroke());
}

vec3 ExitMotion::bellGrip(const ExitPlace& e, float water) const {
    const float pull = ramp(0.35f, 0.58f, call) * (1.0f - ramp(0.66f, 0.85f, call));
    const vec3 rest = -yawRight(e.yaw), front = yawForward(e.yaw);
    const vec3 direction = sideOf(start - e.at, rest);
    const float angle = std::atan2(glm::dot(direction, front), glm::dot(direction, rest));
    const float turn = angle * ramp(0.0f, 0.31f, call) * (1.0f - ramp(0.66f, 0.85f, call));
    const vec3 side = rest * std::cos(turn) + front * std::sin(turn);
    return afloat(e.at, water) + side * 0.73f + math::kUp * (0.61f - 0.22f * pull);
}

vec3 ridePosition(const ExitPlace& e, float water, float until, float leaving) {
    const float in = ramp(0.0f, ExitMotion::approach, until);
    const float out = std::clamp(leaving - ExitMotion::departureDelay(e.kind), 0.0f, 3.4f);
    const vec3 at = afloat(e.board, water);
    if (e.kind == ExitKind::Skip) return at + math::kUp * (9.0f * in + 8.3f * ramp(0.0f, 2.3f, out));
    return at + yawForward(e.yaw) * (2.5f * out * out - 24.0f * in) + math::kUp * (0.07f * ramp(0.0f, 0.35f, out) * std::sin(out * 4.0f));
}

// Pass around the shore post and the buoy on the clear side of each.
static vec3 approachRide(const ExitPlace& e, float water, float call) {
    const bool boat = e.kind == ExitKind::Boat;
    const vec3 side = yawRight(e.yaw);
    const vec3 post = afloat(e.at, water) - side * (boat ? 1.15f : 0.77f);
    const vec3 boarding = afloat(e.board, water) - side * 1.65f;
    const float walk = ramp(2.15f, 4.70f, call);
    const float arc = (boat ? 1.58f : -0.85f) * std::sin(math::kPi * walk);
    return glm::mix(post, boarding, walk) + yawForward(e.yaw) * arc - math::kUp * (boat ? 1.05f : 0.0f);
}

ExitMotion exitFilm(const ExitPlace& e, int index, float water, float seconds) {
    ExitMotion m;
    m.index = index;
    m.film = true;
    m.until = 4.6f - seconds;
    m.left = seconds - (vehicle(e) ? 5.0f : 0.4f);
    m.call = seconds - 0.25f;
    if (e.kind == ExitKind::Hoist)
        m.start = glm::mix(e.at + vec3(-0.28f, 0, 0.59f), e.board + vec3(0, 0, 1.58f), ramp(2.65f, 4.35f, m.call));
    else if (e.kind == ExitKind::Breach) m.start = e.board;
    else if (vehicle(e)) m.start = approachRide(e, water, m.call);
    else m.start = e.at + (e.kind == ExitKind::Gate ? outside(e) * 1.25f : yawForward(e.yaw) * 0.88f);
    return m;
}

void ExitMotion::pose(const ExitPlace& e, float water, PlayerPose& p) const {
    const bool boat = e.kind == ExitKind::Boat;
    const vec3 up = math::kUp;
    if (!film && !leaving() && (!reaching() || p.aim > 0.1f || p.sinceShot < 0.2f || glm::length(p.velocity) > 1.5f)) return;
    if (!film && !leaving() && !vehicle(e)) return;
    p.search = {};
    p.boots = {};
    p.stepsUp = false;
    p.crouch = p.roll = p.rising = p.stride = 0.0f;
    p.melee = p.bandage = p.stim = 1.0f;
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
    if (e.kind == ExitKind::Breach) return breachPose(e, p);
    if (e.kind == ExitKind::Hoist) return hoistPose(e, p);
    using Contact = SearchView::Contact;
    const auto reach = [&](vec3 grip, Contact contact = Contact::Press) {
        p.search = {};
        p.search.kind = SearchView::Kind::Control;
        p.search.id = index;
        p.search.at = grip;
        p.search.contact = contact;
        p.search.opening = true;
        p.yaw = facing(grip - p.feet);
    };
    if (e.kind == ExitKind::Gate) {
        const vec3 front = outside(e);
        p.yaw = facing(-front);
        const float approachGate = ramp(0.0f, 0.40f, left), walk = ramp(1.12f, 2.64f, left);
        const vec3 pad = ExitMotion{}.gateButton(e) - 1.23f * up;
        const vec3 stop = pad + 0.58f * front;
        // At the camera cut, begin within one step of the plate even from the far edge of the trigger.
        const vec3 offset = start - stop, across = glm::cross(front, up);
        const vec3 approach = front * std::clamp(glm::dot(offset, front), 0.0f, 0.88f)
                            + across * std::clamp(glm::dot(offset, across), -0.32f, 0.32f);
        p.feet = glm::mix(stop + approach * (1.0f - approachGate), pad - 3.30f * front, walk);
        p.velocity = -approach * rate(0.0f, 0.40f, left) - front * (3.88f * rate(1.12f, 2.64f, left));
        const float distance = glm::length(approach) * approachGate + 3.88f * walk;
        p.stride = math::kPi * distance / stepLength(2.5f, 1.0f);
        p.crouch = 0.23f * ramp(0.86f, 1.19f, left) * (1.0f - ramp(1.33f, 1.79f, left));
        if (left > 0.02f && left < 0.69f) reach(gateButton(e));
    } else if (e.kind == ExitKind::Hatch) {
        const vec3 front = yawForward(e.yaw), right = yawRight(e.yaw);
        // Work from the free edge, clear of the hinge even when called from behind.
        const float align = ramp(0.0f, 0.49f, left);
        const vec3 side = front;
        const vec3 edge = e.at + side * 0.91f + up * 0.117f;
        const vec3 approach = edge + front * std::clamp(glm::dot(start - edge, front), 0.0f, 0.27f)
                                   + right * std::clamp(glm::dot(start - edge, right), -0.20f, 0.20f);
        const float step = ramp(0.98f, 1.68f, left);
        const float down = 0.38f * ramp(1.35f, 1.75f, left) + 2.04f * ramp(1.68f, 2.48f, left);
        p.feet = glm::mix(glm::mix(approach, edge, align), e.at + up * 0.117f, step) - up * down;
        p.yaw = facing(-side);
        const float speed = rate(0.0f, 0.49f, left);
        p.velocity = (edge - approach) * speed;
        p.stride = glm::distance(edge, approach) * align * math::kPi / stepLength(1.0f, 1.0f);
        p.crouch = 0.90f * ramp(0.02f, 0.42f, left) * (1.0f - ramp(0.74f, 1.14f, left))
                 + 0.68f * ramp(1.14f, 1.58f, left) * (1.0f - ramp(1.65f, 2.12f, left));
        if (left >= 0.0f && left < 0.83f) {
            const vec3 grip = lockCentre() + lockTurn() * vec3(0.26f, 0.04f, 0.0f);
            reach(e.at + glm::angleAxis(e.yaw, up) * grip, Contact::Rail);
            p.yaw = facing(-side);
        }
        // The trailing boot stays on the collar until the leading leg is inside.
        for (size_t i = 0; i < 2; ++i) {
            const float swing = i == 0 ? ramp(0.94f, 1.47f, left) : ramp(1.31f, 1.79f, left);
            const float depth = i == 0 ? 0.31f * ramp(1.22f, 1.55f, left) * (1.0f - ramp(1.55f, 1.92f, left)) : 0.0f;
            const vec3 sole = glm::mix(edge, e.at + up * (0.117f - down - depth), swing);
            p.boots[i] = {sole + right * (i == 0 ? 0.14f : -0.14f) + up * (0.19f * std::sin(math::kPi * swing)), align};
        }
    } else if (!leaving()) {
        const vec3 post = afloat(e.at, water);
        const vec3 side = sideOf(start - post, -yawRight(e.yaw));
        p.yaw = facing(-side);
        if (film && call > 1.0f) {
            p.yaw = facing(yawRight(e.yaw));
            const float walk = ramp(2.15f, 4.7f, call);
            p.velocity = (approachRide(e, water, call + 0.01f) - approachRide(e, water, call - 0.01f)) * 50.0f;
            const float follow = ramp(2.15f, 2.48f, call) * (1.0f - ramp(4.37f, 4.70f, call));
            p.yaw = facing(glm::mix(yawRight(e.yaw), sideOf(p.velocity, yawRight(e.yaw)), follow));
            p.stride = (boat ? 22.0f : 13.0f) * walk;
            if (boat) p.state = MoveState::Swim;
        }
        if (reaching()) {
            const float weight = ramp(0.0f, 0.34f, call) * (1.0f - ramp(0.54f, 0.85f, call));
            p.feet = glm::mix(start, post + (boat ? 1.15f : 0.76f) * side - (boat ? 1.06f : 0.0f) * up, weight);
            if (boat) reach(bellGrip(e, water), Contact::Handle);
            else reach(e.at + side * 0.11f + up * (skipButton() + 0.10f), Contact::PushDown);
        }
    } else {
        const vec3 ride = ridePosition(e, water, 0.0f, left);
        const vec3 deck = afloat(e.board, water), right = yawRight(e.yaw), front = yawForward(e.yaw);
        vec3 delta = start - deck;
        const float x = glm::dot(delta, right), z = glm::dot(delta, front);
        // Approach the nearest open side, never diagonally through a corner post.
        const vec3 side = !boat && std::abs(z) > std::abs(x) ? (z < 0.0f ? -front : front) : (x > 0.0f ? right : -right);
        const vec3 across = glm::cross(-side, up);
        p.yaw = facing(-side);
        // The trigger also accepts a swimmer under the hull or a runner beside a corner post.
        // Stage the first frame of the cut on the nearest clear boarding lane.
        const float along = boat ? std::clamp(glm::dot(delta, across), -0.90f, 0.90f) : 0.0f;
        if (boat) {
            delta = side * std::clamp(std::abs(x), 1.55f, 1.80f) + across * along + up * std::clamp(delta.y, -1.05f, -0.82f);
        } else {
            delta = side * glm::dot(delta, side) + across * std::clamp(glm::dot(delta, across), -0.40f, 0.40f)
                  + up * std::clamp(delta.y, -0.08f, 0.12f);
        }
        const float approachDistance = boat ? 1.55f : std::min(1.47f, glm::dot(delta, side));
        const vec3 entry = side * approachDistance + across * along;
        const float height = boat ? 0.20f : 0.12f;
        const float align = ramp(0.0f, 0.25f, left);
        const float step = boat ? ramp(0.38f, 1.14f, left) : ramp(0.16f, 0.96f, left);
        const vec3 at = glm::mix(delta, entry, align);
        const float lift = boat ? ramp(0.17f, 0.64f, left) : ramp(0.19f, 0.52f, left);
        const float settle = boat ? ramp(0.68f, 1.06f, left) : 1.0f;
        p.feet = ride + at * (1.0f - step);
        p.feet.y = ride.y + math::lerp(delta.y, height, lift) + (boat ? 0.51f * lift * (1.0f - settle) : 0.0f);
        p.velocity = -entry * (boat ? rate(0.38f, 1.14f, left) : rate(0.16f, 0.96f, left));
        p.stride = math::kPi * 2.0f * step;
        if (boat && left < 0.46f) {
            reach(ride + side * 1.10f + across * along + up * 0.62f, Contact::Rail);
        }
        if (!boat && left >= 0.64f) {
            reach(ride - side * railHalf + up * railHeight, Contact::Handle);
            p.yaw = facing(-side);
        }
        const float land = boat ? 1.03f : 0.88f;
        p.crouch = (boat ? 0.86f : 0.39f) * ramp(land - 0.35f, land, left) * (1.0f - ramp(land, land + 0.49f, left));
        if (boat) p.crouch += 0.94f * ramp(0.22f, 0.49f, left) * (1.0f - ramp(0.49f, 0.87f, left));
        p.crouch += (boat ? 0.49f : 0.18f) * ramp(1.12f, 1.62f, left);
        for (size_t i = 0; i < 2; ++i) {
            if (!boat) {
                // Step onto the sill, pass the planted boot, then bring it under the hip.
                const float first = ramp(0.07f, 0.38f, left), pass = ramp(0.32f, 0.72f, left), last = ramp(0.64f, 0.99f, left);
                const float swing = i == 0 ? first + last : pass;
                const float sill = std::min(0.83f, approachDistance);
                const float offset = i == 0 ? math::lerp(math::lerp(approachDistance, sill, first), 0.14f, last)
                                            : math::lerp(approachDistance, -0.14f, pass);
                const float y = math::lerp(delta.y, height, i == 0 ? first : pass) + 0.16f * std::abs(std::sin(math::kPi * swing));
                p.boots[i] = {ride + side * offset + across * (i == 0 ? -0.16f : 0.16f) + up * y, align};
                continue;
            }
            const float delay = i == 0 ? 0.0f : 0.19f;
            const float swing = ramp(0.28f + delay, 0.89f + delay, left);
            const float over = ramp(0.12f + delay, 0.43f + delay, left) - ramp(0.68f + delay, 0.91f + delay, left);
            const float floor = math::lerp(delta.y, height, ramp(0.12f + delay, 0.43f + delay, left));
            vec3 foot = glm::mix(at, side * (i == 0 ? -0.14f : 0.14f), swing) + across * (i == 0 ? -0.16f : 0.16f);
            foot.y = floor + 0.54f * over;
            p.boots[i] = {ride + foot, ramp(0.0f, 0.15f, left)};
        }
    }
}

void ExitMotion::view(const ExitPlace& e, float water, vec3& eye, vec3& look) const {
    const vec3 up = math::kUp, side = yawRight(e.yaw), front = yawForward(e.yaw);
    if (e.kind == ExitKind::Breach) return breachView(e, eye, look);
    if (e.kind == ExitKind::Hoist) return hoistView(e, eye, look);
    if (vehicle(e)) {
        const float wide = film ? ramp(0.86f, 2.38f, call) : 1.0f;
        const vec3 post = afloat(e.at, water), deck = afloat(e.board, water);
        const vec3 ride = ridePosition(e, water, 0.0f, left);
        look = glm::mix(post + up * (e.kind == ExitKind::Boat ? 0.33f : 1.14f) - side * 0.34f,
                        deck + up * (e.kind == ExitKind::Boat ? 0.64f : 1.16f) + (ride - deck) * 0.90f, wide);
        const vec3 close = e.kind == ExitKind::Boat ? 3.4f * front - 1.70f * side + up * 1.39f : 2.4f * front - 1.65f * side + up * 1.62f;
        if (e.kind == ExitKind::Boat) look += up * (0.61f * (1.0f - wide));
        const bool boat = e.kind == ExitKind::Boat;
        if (film) {
            const float approaching = wide * (1.0f - ramp(3.38f, 4.83f, call));
            look = glm::mix(look, start + up * (boat ? 1.35f : 1.10f), 0.53f * approaching);
        }
        const float follow = boat ? 0.72f : 0.79f;
        const vec3 offset = boat ? 4.1f * front - 3.75f * side + 1.95f * up : 4.5f * front - 2.05f * side + 1.91f * up;
        eye = glm::mix(post + close, deck + offset + (ride - deck) * follow, wide);
    } else if (e.kind == ExitKind::Hatch) {
        const float descent = ramp(0.82f, 2.06f, left);
        eye = e.at + 2.38f * side + 1.56f * front + up * (1.92f + 0.98f * descent);
        look = e.at + up * (0.63f - 0.34f * descent);
    } else {
        const float wide = ramp(0.53f, 1.51f, left);
        const vec3 pad = ExitMotion{}.gateButton(e);
        eye = pad + outside(e) * math::lerp(2.5f, 5.7f, wide) - glm::cross(up, outside(e)) * 1.83f + up * math::lerp(0.48f, 1.02f, wide);
        look = pad + up * (0.29f * wide);
    }
}
} // namespace wl
