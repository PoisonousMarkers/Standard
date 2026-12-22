#pragma once
// A body on driven wheels, each on a jointed arm. It steers by driving its two sides at
// different speeds, so it can turn on the spot but never slides sideways. The arms put every
// wheel on the ground under it, and the hull sways on them.
#include "PlayerMotor.h"

namespace wl {

struct ChassisSpec {
    struct Wheel {
        const char* name; // FL, FR, ...: nodes are arm_FL, shin_FL, wheel_FL
        vec3 hip, knee, hub;
    };
    vec3 hull{0.0f};
    std::vector<Wheel> wheels;
    float wheelRadius = 0.25f;
    float travelUp = 0.10f, travelDown = 0.06f;
    float foldTo = 0.42f; // how far the hull sinks when it shuts down
};

class Chassis {
public:
    struct Leg {
        Entity arm = kNullEntity, shin = kNullEntity, hub = kNullEntity, wheel = kNullEntity;
        bool lost = false;
        float spin = 0.0f, ground = 0.0f;
    };

    void build(World& world, Entity root, const ChassisSpec& spec);

    // Drives there along the navmesh. `reverse`: may go backwards when that is the shorter turn.
    void go(const Navigation& nav, const vec3& from, const vec3& to, float speed, bool reverse);
    void turn(float radiansPerSecond) { m_turnOnly = radiansPerSecond; } // on the spot, for one step
    void stop();
    bool going() const { return !m_path.empty(); }
    const vec3& target() const { return m_target; }

    // turnRate in radians a second, acceleration in m/s².
    void step(World& world, PhysicsWorld& physics, const Navigation& nav, vec3& position, float& yaw, float turnRate, float acceleration, float dt);

    float speed() const { return m_speed; } // m/s along its own forward, negative when reversing
    void lose(size_t wheel) { m_legs[wheel].lost = true; }
    int lost() const;
    // Lowers the hull: a warning (metres), or 0..1 of the way to lying on its belly.
    float settle = 0.0f, fold = 0.0f;
    void kick(float pitch) { m_pitch.speed += pitch; } // recoil

    Entity hull() const { return m_hull; }
    const std::vector<Leg>& legs() const { return m_legs; }

private:
    struct Sway {
        float at = 0.0f, speed = 0.0f;
        void to(float target, float rate, float damping, float dt) {
            speed += (rate * rate * (target - at) - 2.0f * damping * rate * speed) * dt;
            at += speed * dt;
        }
    };
    void drive(const Navigation& nav, vec3& position, float& yaw, float turnRate, float acceleration, float dt);
    void pose(World& world, PhysicsWorld& physics, vec3& position, float yaw, float dt);

    ChassisSpec m_spec;
    Entity m_hull = kNullEntity;
    std::vector<Leg> m_legs;

    std::vector<vec3> m_path;
    size_t m_corner = 0;
    vec3 m_target{0.0f};
    float m_topSpeed = 0.0f, m_sincePath = 0.0f, m_stuck = 0.0f;
    bool m_reverse = false, m_backwards = false;
    float m_speed = 0.0f, m_turning = 0.0f, m_turnOnly = 0.0f, m_gain = 0.0f;
    float m_scrape = 0.0f; // how far its heading is off the wall it is sliding along
    float m_rolled = 0.0f; // how fast the ground really passes under it

    Sway m_height, m_pitch, m_roll;
};

} // namespace wl
