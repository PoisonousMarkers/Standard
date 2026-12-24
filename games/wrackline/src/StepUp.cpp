#include "StepUp.h"
#include "SearchView.h"

namespace wl {

namespace {

constexpr float kLongest = 0.75f; // s
constexpr float kBody = 0.33f;    // m it keeps from the thing
constexpr float kDrop = 0.35f;    // m: no step down further than that
constexpr float kRise = 0.28f;    // and none up higher than a stair

// Does the way from a to b cross a box about 0?
bool crosses(const vec2& a, const vec2& b, const vec2& half) {
    float in = 0.0f, out = 1.0f;
    for (int i = 0; i < 2; ++i) {
        const float d = b[i] - a[i];
        if (std::abs(d) < 1e-5f) {
            if (std::abs(a[i]) >= half[i]) return false;
            continue;
        }
        const float p = (-half[i] - a[i]) / d, q = (half[i] - a[i]) / d;
        in = std::max(in, std::min(p, q)), out = std::min(out, std::max(p, q));
    }
    return in < out;
}

} // namespace

void StepUp::at(const Loot& loot, int looking, const vec3& feet, PhysicsWorld& world, float dt) {
    const SearchView v = searchView(loot, looking, 1.0f);
    if (v.id < 0) { // between the opening and the page there is a moment without either
        if ((m_lost += dt) > 0.25f) m_id = -1, m_active = false;
        return;
    }
    m_lost = 0.0f;
    if (v.id == m_id && (v.phase() == m_phase || m_told)) return;
    const bool same = v.id == m_id, next = same && !m_active; // it is on its way, or open: a small step
    if (!same) m_told = false;
    m_id = v.id, m_phase = v.phase();
    m_to = standBefore(v, feet, &world, same ? &m_to : nullptr).at;
    m_middle = v.at, m_yaw = v.yaw;
    m_half = v.kind == SearchView::Kind::Case && v.mount < 0.5f ? v.half : vec3(0.0f); // the rest is walked up to on its own side
    const float far = glm::length(vec2(m_to.x - feet.x, m_to.z - feet.z));
    m_active = (same && m_active) || (far > 0.06f && far < (next ? 0.6f : 4.0f) && std::abs(feet.y - v.at.y) < 0.6f);
    m_stuck = 0.0f, m_was = feet;
    if (!same || next) m_time = 0.0f, m_quick = next ? 1.5f : 0.0f;
}

void StepUp::step(PlayerInput& in, const PlayerMotor& body, PhysicsWorld& world, float dt) {
    if (!m_active) return;
    m_time += dt;
    const vec3 feet = body.feet();
    if (glm::length(in.move) > 0.05f || in.jumpPressed || in.rollPressed || in.crouchPressed || body.state() != MoveState::Ground || body.waterDepth() > 0.9f || m_time > kLongest) {
        m_active = false, m_told = m_time <= kLongest; // told otherwise: then it stays where it is put
        return;
    }
    // Round its corners, if they are in the way.
    const quat back = glm::inverse(glm::angleAxis(m_yaw, math::kUp));
    const auto local = [&](const vec3& p) { const vec3 q = back * (p - m_middle); return vec2(q.x, q.z); };
    const vec2 half = vec2(m_half.x, m_half.z) + kBody, from = local(feet), goal = local(m_to);
    vec2 next = goal;
    float whole = glm::length(goal - from);
    if (m_half.x > 0.0f && crosses(from, goal, half - 0.04f)) {
        const float side = from.x + 0.3f * goal.x < 0.0f ? -1.0f : 1.0f;
        const vec2 front(side * (half.x + 0.02f), -half.y - 0.02f), behind(side * (half.x + 0.02f), half.y + 0.02f);
        next = crosses(from, front, half - 0.04f) ? behind : front;
        whole = glm::length(next - from) + (next == front ? 0.0f : glm::length(front - next)) + glm::length(goal - front);
    }
    if (m_quick <= 0.0f) m_quick = math::clamp(whole / 0.34f, 2.4f, 4.3f); // a quick walk; from behind it a few steps at a jog
    if (whole < 0.035f && body.horizontalSpeed() < 0.5f) {
        m_active = false;
        return;
    }
    const vec3 way3 = glm::angleAxis(m_yaw, math::kUp) * vec3(next.x - from.x, 0.0f, next.y - from.y);
    const float far = glm::length(way3);
    if (far < 1e-4f) return;
    const vec3 way = way3 / far;
    // Not off an edge, not up on anything, and not on against a wall.
    const vec3 ahead = feet + way * std::min(0.35f, whole) + vec3(0, 0.9f, 0);
    const RayHit floor = world.raycast(Ray{ahead, vec3(0, -1, 0)}, 0.9f + kDrop, kLayerWorld);
    m_stuck = m_time > 0.15f && glm::length(vec2(feet.x - m_was.x, feet.z - m_was.z)) < 0.25f * dt ? m_stuck + dt : 0.0f;
    m_was = feet;
    // Something low is looked for as far out as the body needs to stop before it.
    const RayHit low = world.raycast(Ray{feet + way * std::min(0.68f, far) + vec3(0, 0.9f, 0), vec3(0, -1, 0)}, 0.9f - kRise, kLayerWorld);
    if (!floor || floor.point.y > feet.y + kRise || low || m_stuck > 0.10f) {
        m_active = false, m_told = true; // nor another try once it is open
        return;
    }
    const vec3 goes = body.velocity();
    const float rolls = 0.055f * std::max(goes.x * way.x + goes.z * way.z, 0.0f); // what it still goes when it lets go
    const float speed = math::clamp(9.0f * (whole - rolls), 0.0f, m_quick);
    // As the keys would ask for it, seen from the look: the body makes of it what it always does.
    const vec2 to(glm::dot(way, yawRight(in.yaw)), glm::dot(way, yawForward(in.yaw)));
    const float free = math::lerp(4.4f, 3.6f, math::saturate(-to.y)) * std::max(body.loadFactor(), 0.5f);
    in.move = to * std::min(speed / free, 1.0f);
    in.sprint = false, in.walkOnly = false, in.softly = true;
}

} // namespace wl
