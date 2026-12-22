#include "Camera.h"
#include <algorithm>

namespace wl {

namespace {
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
float toward(float from, float to, float amount) { return from < to ? std::min(from + amount, to) : std::max(from - amount, to); }
} // namespace

void CameraRig::landed(float speed, const CameraTuning& t) {
    // A spring pushed down: the deepest point is about t.landDip at 5 m/s.
    m_dipSpeed -= t.landDip * 33.0f * math::clamp(speed / 5.0f, 0.0f, 2.5f);
}

void CameraRig::step(const PlayerMotor& motor, float aimBlend, const CameraTuning& t, float dt) {
    const vec3 feet = motor.feet();
    if (m_fresh) {
        m_now = State{};
        m_now.side = m_left ? -1.0f : 1.0f;
        m_now.low = smooth(motor.crouchBlend());
        m_dipSpeed = m_lowSpeed = 0.0f;
        m_speed = vec3(0.0f);
        m_lastFeet = feet;
        m_fresh = false;
        m_before = m_now;
        return;
    }
    m_before = m_now;
    m_now.side = toward(m_now.side, m_left ? -1.0f : 1.0f, 2.0f * dt / std::max(t.shoulderTime, 0.01f));
    // A step up or down is taken out of the view at once and given back over a few frames.
    const vec3 moved = feet - m_lastFeet;
    const float rise = moved.y;
    m_lastFeet = feet;
    if (motor.state() == MoveState::Ground || motor.state() == MoveState::Slide)
        if (std::abs(rise) < 0.6f) m_now.stairs -= rise;
    m_now.stairs = math::damp(m_now.stairs, 0.0f, t.stepSmoothing, dt);
    // The view has some weight: it falls a little behind when you set off and catches up. Hardly at all while aiming.
    const float grip = t.follow * (1.0f + 3.0f * aimBlend);
    const vec3 going(moved.x / dt, 0.0f, moved.z / dt);
    if (glm::length(moved) > 1.0f) {
        m_now.behind = m_speed = vec3(0.0f); // put somewhere else
    } else {
        m_speed = math::damp(m_speed, going - m_now.behind * (0.25f * grip), grip, dt);
        m_now.behind += (m_speed - going) * dt;
        if (const float far = glm::length(m_now.behind); far > 0.4f) m_now.behind *= 0.4f / far;
    }
    // Down into a crouch, a slide or a roll and up again: critically damped.
    const float quick = 24.0f;
    m_lowSpeed += (quick * quick * (smooth(motor.crouchBlend()) - m_now.low) - 2.0f * quick * m_lowSpeed) * dt;
    m_now.low += m_lowSpeed * dt;
    // Landing: a damped spring.
    m_dipSpeed += (-140.0f * m_now.dip - 20.0f * m_dipSpeed) * dt;
    m_now.dip += m_dipSpeed * dt;
    m_now.fovKick = math::damp(m_now.fovKick, motor.sprinting() ? t.sprintFov * (1.0f - aimBlend) : 0.0f, 8.0f, dt);
    m_now.reach = std::min(m_now.reach + dt / std::max(t.returnTime, 0.01f), 1.0f);
}

vec3 CameraRig::pivot(const PlayerMotor& motor, const State& s, const CameraTuning& t, float alpha) const {
    const float height = math::lerp(t.pivotHeight, t.crouchPivot, s.low);
    return motor.feet(alpha) + vec3(0.0f, std::max(height + s.stairs + s.dip, 0.45f), 0.0f);
}

CameraPose CameraRig::pose(PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch,
                           const CameraTuning& t, float alpha) const {
    State s;
    s.side = math::lerp(m_before.side, m_now.side, alpha);
    s.stairs = math::lerp(m_before.stairs, m_now.stairs, alpha);
    s.dip = math::lerp(m_before.dip, m_now.dip, alpha);
    s.fovKick = math::lerp(m_before.fovKick, m_now.fovKick, alpha);
    s.low = math::lerp(m_before.low, m_now.low, alpha);
    s.behind = math::lerp(m_before.behind, m_now.behind, alpha);
    s.reach = math::lerp(m_before.reach, m_now.reach, alpha);
    const float aim = smooth(math::saturate(aimBlend));

    CameraPose p;
    p.yaw = yaw;
    p.pitch = pitch;
    p.fov = math::lerp(t.fov, t.aimFov, aim) + s.fovKick;
    p.pivot = pivot(motor, s, t, alpha);

    const float radius = std::max(t.sweepRadius, 0.02f);
    if (const float far = glm::length(s.behind); far > 1.0e-3f) {
        const vec3 d = s.behind / far;
        const RayHit hit = physics.sphereCast(p.pivot, radius, d, far, kLayerWorld);
        p.pivot += d * (hit ? std::max(hit.distance - 0.01f, 0.0f) : far);
    }

    // First out to the shoulder, then back: two sweeps, so a wall beside you doesn't pull the
    // camera all the way in, only toward the middle.
    const float sideways = math::lerp(t.shoulder, t.aimShoulder, aim) * s.side;
    vec3 shoulder = p.pivot;
    if (std::abs(sideways) > 1.0e-3f) {
        const vec3 d = yawRight(yaw) * (sideways > 0.0f ? 1.0f : -1.0f);
        const RayHit side = physics.sphereCast(p.pivot, radius, d, std::abs(sideways), kLayerWorld);
        shoulder += d * (side ? std::max(side.distance - 0.01f, 0.0f) : std::abs(sideways));
    }
    const float full = std::max(math::lerp(t.distance, t.aimDistance, aim), 0.05f);
    const vec3 back = -p.forward();
    const RayHit wall = physics.sphereCast(shoulder, radius, back, full, kLayerWorld);
    const float free = wall ? math::saturate((wall.distance - 0.01f) / full) : 1.0f;
    if (free < s.reach) {
        s.reach = free;
        m_now.reach = std::min(m_now.reach, free);
        m_before.reach = std::min(m_before.reach, free);
    }
    p.distance = full * s.reach;
    p.eye = shoulder + back * p.distance;
    return p;
}

float gunLength(int weapon) {
    switch (weapon) {
    case kHalyard: return 0.85f;
    case kScupper: return 0.75f;
    default: return 0.45f;
    }
}

GunLine gunLine(const vec3& feet, float crouch, float yaw, float pitch, float side, int weapon) {
    GunLine g;
    g.direction = lookDirection(yaw, pitch);
    g.grip = feet + vec3(0.0f, math::lerp(1.42f, 0.88f, smooth(crouch)), 0.0f) + yawRight(yaw) * (0.2f * side);
    g.muzzle = g.grip + g.direction * gunLength(weapon);
    return g;
}

} // namespace wl
