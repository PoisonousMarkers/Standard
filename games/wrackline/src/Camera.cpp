#include "Camera.h"
#include "GunKinds.h"
#include <algorithm>

namespace wl {

namespace {
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
float toward(float from, float to, float amount) { return from < to ? std::min(from + amount, to) : std::max(from - amount, to); }
constexpr float kDipSharpness = 20.0f; // peak at 100 ms, before the last of the vertical follow settles
} // namespace

void Ease::step(float goal, float sharpness, float dt) {
    // Three equal poles, solved: (e + b t + c t^2) exp(-sharpness t) from the goal.
    const float w = sharpness, e = at - goal, b = speed + w * e, c = 0.5f * (push + 2.0f * w * speed + w * w * e);
    const float k = std::exp(-w * dt), p = e + (b + c * dt) * dt, d = b + 2.0f * c * dt;
    at = goal + k * p;
    speed = k * (d - w * p);
    push = k * (2.0f * c - 2.0f * w * d + w * w * p);
}

void CameraRig::landed(float speed, const CameraTuning& t) {
    if (m_fluid) {
        // A push, not a jump in speed. The deepest point is t.landDip at 5 m/s.
        m_dip.push -= t.landDip * 3.695f * kDipSharpness * kDipSharpness * math::clamp(speed / 5.0f, 0.0f, 2.5f);
        return;
    }
    // A spring pushed down: the deepest point is about t.landDip at 5 m/s.
    m_dipSpeed -= t.landDip * 33.0f * math::clamp(speed / 5.0f, 0.0f, 2.5f);
}

void CameraRig::step(PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch, const Tuning& tuning, float dt) {
    if (m_fresh) {
        m_now = State{};
        m_now.side = m_left ? -1.0f : 1.0f;
        m_now.low = smooth(motor.crouchBlend());
        m_dipSpeed = m_lowSpeed = 0.0f;
        m_speed = vec3(0.0f);
        m_lastFeet = motor.feet();
        m_fresh = false;
        m_before = m_now;
        m_fluid = tuning.motion.fluid;
        m_fast = false;
        m_dip = m_rush = m_bank = m_out = Ease{};
        m_out.at = m_seen = 1.0f;
        m_rise = 0.0f;
        m_sideGoal = m_now.side;
        m_sideDone = 1.0f;
        return;
    }
    if (m_fluid != tuning.motion.fluid) changeOver(tuning.motion.fluid, tuning.camera);
    m_before = m_now;
    if (m_fluid) stepFluid(physics, motor, aimBlend, yaw, pitch, tuning, dt);
    else stepAsBefore(motor, aimBlend, tuning.camera, dt);
}

// F4 in the middle of a move: the other way takes over from where the view is.
void CameraRig::changeOver(bool fluid, const CameraTuning& t) {
    m_fluid = fluid;
    if (fluid) {
        m_dip = {m_now.dip, m_dipSpeed, 0.0f};
        m_rush = {t.sprintFov > 0.0f ? m_now.fovKick / t.sprintFov : 0.0f, 0.0f, 0.0f};
        m_bank = Ease{};
        m_out = {m_now.reach, 0.0f, 0.0f};
        m_seen = 1.0f;
        m_rise = 0.0f;
        m_sideGoal = m_now.side; // the next step sets off from here
        m_sideDone = 1.0f;
        m_now.wide = m_now.fovKick;
        m_now.fovKick = 0.0f;
    } else {
        m_dipSpeed = m_dip.speed;
        m_now.fovKick = m_now.wide;
        m_now.wide = m_now.back = m_now.roll = 0.0f;
    }
}

void CameraRig::stepAsBefore(const PlayerMotor& motor, float aimBlend, const CameraTuning& t, float dt) {
    const vec3 feet = motor.feet();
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

// Over to the other shoulder: off quickly, softly in, and exactly there after 1.4 times shoulderTime. A press on the
// way turns round without a jolt.
void CameraRig::stepShoulder(float time, float dt) {
    const float goal = m_left ? -1.0f : 1.0f;
    if (goal != m_sideGoal || (m_sideDone >= 1.0f && m_now.side != goal)) {
        const float s = m_sideDone, s2 = s * s, way = m_sideGoal - m_sideFrom;
        m_sideCarry = s < 1.0f ? m_sideCarry * (1.0f + s2 * (-18.0f + s * (32.0f - 15.0f * s))) + way * s * (6.0f + s * (3.0f + s * (-24.0f + 15.0f * s))) : 0.0f;
        m_sideFrom = m_now.side;
        m_sideGoal = goal;
        m_sideDone = 0.0f;
    }
    if (m_sideDone >= 1.0f) return;
    m_sideDone = std::min(m_sideDone + dt / std::max(1.4f * time, 0.01f), 1.0f);
    const float s = m_sideDone, s2 = s * s;
    const float carried = s * (1.0f + s2 * (-6.0f + s * (8.0f - 3.0f * s))), gone = s2 * (3.0f + s * (1.0f + s * (-6.0f + 3.0f * s)));
    m_now.side = s >= 1.0f ? goal : math::clamp(m_sideFrom + m_sideCarry * carried + (goal - m_sideFrom) * gone, -1.0f, 1.0f);
}

void CameraRig::stepFluid(PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch, const Tuning& tuning, float dt) {
    const CameraTuning& t = tuning.camera;
    const vec3 feet = motor.feet(), moved = feet - m_lastFeet;
    m_lastFeet = feet;
    const MoveState state = motor.state();
    stepShoulder(t.shoulderTime, dt);

    // The view has some weight. Along the ground it falls a little behind when you set off and catches up, up and down
    // it follows a stair, a jump, a landing or a climb within a few frames. Hardly at all while aiming.
    const float grip = t.follow * (1.0f + 3.0f * aimBlend);
    const vec3 going(moved.x / dt, 0.0f, moved.z / dt);
    if (glm::length(moved) > 1.0f) { // put somewhere else
        m_now.behind = m_speed = vec3(0.0f);
        m_now.stairs = m_rise = 0.0f;
    } else {
        m_speed = math::damp(m_speed, going - m_now.behind * (0.25f * grip), grip, dt);
        m_now.behind += (m_speed - going) * dt;
        const bool onFeet = state == MoveState::Ground || state == MoveState::Slide || state == MoveState::Roll;
        // Soften the faster takeoff without slowing the response to a step or a climb.
        const float airborne = state == MoveState::Air && moved.y > 0.0f ? 45.0f : 50.0f;
        // Let the view finish its descent in time for the dip, then ease back to stair following.
        const float landing = t.landDip > 0.0f ? math::saturate(-m_dip.at / t.landDip) : 0.0f;
        const float quick = (onFeet ? (2.0f + 0.5f * landing) * t.stepSmoothing : airborne) * (1.0f + aimBlend);
        const float from = m_now.stairs - moved.y, c = m_rise + quick * from, k = std::exp(-quick * dt);
        m_now.stairs = k * (from + c * dt);
        m_rise = k * (c - quick * (from + c * dt));
        if (std::abs(m_now.stairs) > 0.25f) {
            m_now.stairs = math::clamp(m_now.stairs, -0.25f, 0.25f);
            m_rise = moved.y / dt;
        }
    }
    // Down into a crouch, a slide or a roll and up again: critically damped.
    const float quick = 24.0f;
    m_lowSpeed += (quick * quick * (smooth(motor.crouchBlend()) - m_now.low) - 2.0f * quick * m_lowSpeed) * dt;
    m_now.low += m_lowSpeed * dt;
    m_dip.step(0.0f, kDipSharpness, dt);
    m_now.dip = m_dip.at;

    // Fast: wider and further back. A slide or a roll out of a sprint is part of it, so the view doesn't pump.
    m_fast = motor.sprinting() || state == MoveState::Slide || (m_fast && state == MoveState::Roll);
    m_rush.step(m_fast ? 1.0f : 0.0f, 15.0f, dt);
    m_now.wide = t.sprintFov * m_rush.at;
    m_now.back = tuning.motion.cameraBack * m_rush.at;

    // The view tips into a turn of the body: by how hard the way it goes swings round. The look only says which side is right.
    float tip = 0.0f;
    const vec3 a(motor.velocity(0.0f) * vec3(1, 0, 1)), b(motor.velocity(1.0f) * vec3(1, 0, 1));
    const float slow = glm::length(a), speed = glm::length(b), full = std::max(tuning.move.sprintSpeed, 0.1f);
    if (slow > 0.5f && speed > 0.5f && (state == MoveState::Ground || state == MoveState::Slide || state == MoveState::Air)) {
        const vec3 way = a / slow;
        const float push = glm::dot(b - a, vec3(-way.z, 0.0f, way.x)) / dt / (2.5f * full); // to the right; 1: 143 degrees a second in a sprint
        tip = push / std::sqrt(1.0f + push * push) * std::min(speed / full, 1.0f) * glm::dot(way, yawForward(yaw));
        if (state == MoveState::Slide) tip *= 0.5f;
    }
    m_bank.step(tip, 14.0f, dt);
    m_now.roll = math::radians(tuning.motion.cameraRoll) * m_bank.at;

    // In at once when there is a wall, and eased out again. While a wall holds the view it moves as the wall lets it,
    // and sets off from there. Swept here and not in the drawn frames, so it is the same at any frame rate.
    const float out = 4.5f / std::max(t.returnTime, 0.01f), was = m_now.reach;
    float free = room(physics, motor, m_now, smooth(math::saturate(aimBlend)), yaw, pitch, t, 1.0f).free;
    if (m_seen < free - 0.1f) free = m_seen; // something thin that only a frame between two steps ran into
    m_seen = 1.0f;
    m_out.step(1.0f, out, dt);
    if (m_out.at > free) m_out = {free, math::clamp((free - was) / dt, 0.0f, 0.5f * out * (1.0f - free)), 0.0f};
    m_now.reach = m_out.at;
}

vec3 CameraRig::pivot(const PlayerMotor& motor, const State& s, const CameraTuning& t, float alpha) const {
    const float height = math::lerp(t.pivotHeight, t.crouchPivot, s.low);
    return motor.feet(alpha) + vec3(0.0f, std::max(height + s.stairs + s.dip, 0.45f), 0.0f);
}

CameraRig::Room CameraRig::room(PhysicsWorld& physics, const PlayerMotor& motor, const State& s, float aim, float yaw, float pitch,
                                const CameraTuning& t, float alpha) const {
    Room r;
    r.pivot = pivot(motor, s, t, alpha);
    const float radius = std::max(t.sweepRadius, 0.02f);
    if (const float far = glm::length(s.behind); far > 1.0e-3f) {
        const vec3 d = s.behind / far;
        const RayHit hit = physics.sphereCast(r.pivot, radius, d, far, kLayerWorld);
        r.pivot += d * (hit ? std::max(hit.distance - 0.01f, 0.0f) : far);
    }

    // First out to the shoulder, then back: two sweeps, so a wall beside you doesn't pull the
    // camera all the way in, only toward the middle.
    const float sideways = math::lerp(t.shoulder, t.aimShoulder, aim) * s.side;
    r.shoulder = r.pivot;
    if (std::abs(sideways) > 1.0e-3f) {
        const vec3 d = yawRight(yaw) * (sideways > 0.0f ? 1.0f : -1.0f);
        const RayHit side = physics.sphereCast(r.pivot, radius, d, std::abs(sideways), kLayerWorld);
        r.shoulder += d * (side ? std::max(side.distance - 0.01f, 0.0f) : std::abs(sideways));
    }
    r.full = std::max(math::lerp(t.distance, t.aimDistance, aim) + s.back * (1.0f - aim), 0.05f);
    const RayHit wall = physics.sphereCast(r.shoulder, radius, -lookDirection(yaw, pitch), r.full, kLayerWorld);
    r.free = wall ? math::saturate((wall.distance - 0.01f) / r.full) : 1.0f;
    return r;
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
    s.wide = math::lerp(m_before.wide, m_now.wide, alpha);
    s.back = math::lerp(m_before.back, m_now.back, alpha);
    s.roll = math::lerp(m_before.roll, m_now.roll, alpha);
    const float aim = smooth(math::saturate(aimBlend));

    CameraPose p;
    p.yaw = yaw;
    p.pitch = pitch;
    p.fov = math::lerp(t.fov, t.aimFov, aim) + s.fovKick + s.wide * (1.0f - aim);
    p.roll = s.roll * (1.0f - aim);

    const Room r = room(physics, motor, s, aim, yaw, pitch, t, alpha);
    if (r.free < s.reach) {
        s.reach = r.free;
        if (m_fluid) {
            m_seen = std::min(m_seen, r.free);
        } else {
            m_now.reach = std::min(m_now.reach, r.free);
            m_before.reach = std::min(m_before.reach, r.free);
        }
    }
    p.pivot = r.pivot;
    p.distance = r.full * s.reach;
    p.eye = r.shoulder - p.forward() * p.distance;
    return p;
}

float gunLength(int weapon) {
    static constexpr float kLengths[] = {0.85f, 0.75f, 0.45f}; // of what it is like
    return kLengths[gunLike(weapon)] * kGunKinds[static_cast<size_t>(weapon)].length;
}

GunLine gunLine(const vec3& feet, float crouch, float yaw, float pitch, float side, int weapon) {
    GunLine g;
    g.direction = lookDirection(yaw, pitch);
    g.grip = feet + vec3(0.0f, math::lerp(1.42f, 0.88f, smooth(crouch)), 0.0f) + yawRight(yaw) * (0.2f * side);
    g.muzzle = g.grip + g.direction * gunLength(weapon);
    return g;
}

} // namespace wl
