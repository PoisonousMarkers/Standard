#pragma once
// The over-the-shoulder camera. Knows the physics world only, so the simulation can aim
// through the same camera the player looks through.
#include "PlayerMotor.h"

namespace wl {

struct CameraPose {
    vec3 eye{0.0f}, pivot{0.0f};
    float yaw = 0.0f, pitch = 0.0f, fov = 55.0f; // radians, radians, degrees (vertical)
    float distance = 2.6f;                       // from pivot to eye
    vec3 forward() const { return lookDirection(yaw, pitch); }
    quat rotation() const { return glm::angleAxis(yaw, math::kUp) * glm::angleAxis(pitch, math::kRight); }
};

class CameraRig {
public:
    // Fixed step: follows the body, eases shoulder, stairs, landings and the way back out.
    void step(const PlayerMotor& motor, float aimBlend, const CameraTuning& t, float dt);
    void landed(float speed, const CameraTuning& t);
    void swapShoulder() { m_left = !m_left; }
    bool leftShoulder() const { return m_left; }
    void snap() { m_fresh = true; }
    // Between steps, for the frame being drawn, and at alpha 1 for a shot.
    CameraPose pose(const PhysicsWorld& physics, const PlayerMotor& motor, float aimBlend, float yaw, float pitch,
                    const CameraTuning& t, float alpha) const;

private:
    struct State {
        float side = 1.0f, stairs = 0.0f, dip = 0.0f, reach = 1.0f, fovKick = 0.0f;
    };
    vec3 pivot(const PlayerMotor& motor, const State& s, const CameraTuning& t, float alpha) const;
    State m_now, m_before;
    bool m_left = false, m_fresh = true;
    float m_lastFeetY = 0.0f, m_dipSpeed = 0.0f;
    mutable float m_open = 1.0f; // share of the full distance that was free at the last query
};

// Where the gun sits and where its muzzle is, from the body and the look alone. The drawn gun
// is placed on the same line, so bullets leave from what you see.
struct GunLine {
    vec3 grip{0.0f}, direction{0.0f, 0.0f, -1.0f}, muzzle{0.0f};
};
float gunLength(int weapon); // grip to muzzle, metres
GunLine gunLine(const vec3& feet, float crouch, float yaw, float pitch, float side, int weapon);

} // namespace wl
