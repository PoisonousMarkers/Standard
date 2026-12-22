#pragma once
// The over-the-shoulder camera. Knows the physics world only, so the simulation can aim
// through the same camera the player looks through.
#include "PlayerMotor.h"

namespace wl {

struct CameraPose {
    vec3 eye{0.0f}, pivot{0.0f};
    float yaw = 0.0f, pitch = 0.0f, fov = 55.0f; // radians, radians, degrees (vertical)
    float distance = 2.6f;                       // from pivot to eye
    float roll = 0.0f;                           // radians the view tips to the right, about the way it looks
    vec3 forward() const { return lookDirection(yaw, pitch); }
    quat rotation() const { return glm::angleAxis(yaw, math::kUp) * glm::angleAxis(pitch, math::kRight) * glm::angleAxis(roll, math::kForward); }
};

// A value that eases out of one place and into another: place, speed and push all run on without a step, and
// from rest it never goes past the goal. Exact for any dt; 95 % of the way after 6.3 / sharpness seconds.
struct Ease {
    float at = 0.0f, speed = 0.0f, push = 0.0f;
    void step(float goal, float sharpness, float dt);
};

class CameraRig {
public:
    // Fixed step: follows the body, eases shoulder, stairs, landings and the way back out.
    void step(PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch, const Tuning& tuning, float dt);
    void landed(float speed, const CameraTuning& t);
    void swapShoulder() { m_left = !m_left; }
    float dip(float alpha) const { return math::lerp(m_before.dip, m_now.dip, alpha); } // a landing, metres
    bool leftShoulder() const { return m_left; }
    void snap() { m_fresh = true; }
    float side(float alpha) const { return math::lerp(m_before.side, m_now.side, alpha); } // -1 left .. 1 right
    // Between steps, for the frame being drawn, and at alpha 1 for a shot.
    CameraPose pose(PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch,
                    const CameraTuning& t, float alpha) const;

private:
    struct State {
        float side = 1.0f, stairs = 0.0f, dip = 0.0f, fovKick = 0.0f, low = 0.0f;
        vec3 behind{0.0f}; // how far the view trails the body
        float reach = 1.0f; // share of the full distance the camera may be at: in at once, out slowly
        // Only with MotionTuning::fluid; aiming takes all three away.
        float wide = 0.0f, back = 0.0f, roll = 0.0f; // of a sprint: degrees wider, metres further; radians into a turn
    };
    void stepAsBefore(const PlayerMotor& motor, float aimBlend, const CameraTuning& t, float dt); // version 3
    void stepFluid(PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch, const Tuning& tuning, float dt);
    void stepShoulder(float time, float dt);
    void changeOver(bool fluid, const CameraTuning& t);
    vec3 pivot(const PlayerMotor& motor, const State& s, const CameraTuning& t, float alpha) const;
    // The two sweeps from the body to where the eye wants to be.
    struct Room {
        vec3 pivot{0.0f}, shoulder{0.0f}; // the eye goes straight back from `shoulder`
        float full = 0.0f, free = 1.0f;   // metres wanted; share of them that is clear
    };
    Room room(PhysicsWorld& physics, const PlayerMotor& motor, const State& s, float aim, float yaw, float pitch, const CameraTuning& t, float alpha) const;
    mutable State m_now, m_before; // pose() pulls `reach` in when it finds a wall
    bool m_left = false, m_fresh = true;
    vec3 m_lastFeet{0.0f}, m_speed{0.0f}; // m_speed: of the view
    float m_dipSpeed = 0.0f, m_lowSpeed = 0.0f;
    // Fluid.
    bool m_fluid = false, m_fast = false;  // m_fast: in a sprint, or in the slide or roll out of one
    Ease m_dip, m_rush, m_bank, m_out;     // landing; sprint 0..1; tip into a turn -1..1; way back out from a wall
    mutable float m_seen = 1.0f;           // the least room a drawn frame had since the last step
    float m_rise = 0.0f;                   // m/s the view itself goes up
    float m_sideFrom = 1.0f, m_sideGoal = 1.0f, m_sideCarry = 0.0f, m_sideDone = 1.0f; // the swap under way; m_sideDone 0..1
};

// Where the gun sits and where its muzzle is, from the body and the look alone. The drawn gun
// is placed on the same line, so bullets leave from what you see (a little below it in a slide).
struct GunLine {
    vec3 grip{0.0f}, direction{0.0f, 0.0f, -1.0f}, muzzle{0.0f};
};
float gunLength(int weapon); // grip to muzzle, metres
GunLine gunLine(const vec3& feet, float crouch, float yaw, float pitch, float side, int weapon);

} // namespace wl
