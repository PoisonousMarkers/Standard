#pragma once
// The few quick steps to a container, a wreck or a bag when the player opens it from a little way off: the body
// itself walks them, on its own feet and through everything that is in the way of a body. Any key to move ends them.
#include "PlayerMotor.h"

namespace wl {

class Loot;

class StepUp {
public:
    // After each step of the loot. `looking`: the one whose page is open, or -1.
    void at(const Loot& loot, int looking, const vec3& feet, PhysicsWorld& world, float dt);
    // Before each step of the body.
    void step(PlayerInput& in, const PlayerMotor& body, PhysicsWorld& world, float dt);
    bool active() const { return m_active; }

private:
    bool m_active = false, m_opening = false, m_told = false;
    int m_id = -1;
    float m_lost = 0.0f, m_time = 0.0f, m_stuck = 0.0f; // seconds
    vec3 m_to{0.0f}, m_was{0.0f};
    vec3 m_middle{0.0f}, m_half{0.0f}; // of the thing, to walk round it
    float m_yaw = 0.0f, m_quick = 3.0f;
};

} // namespace wl
