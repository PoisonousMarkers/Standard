#pragma once
// A body on driven wheels, each on a jointed arm. It steers by driving its two sides at
// different speeds, so it can turn on the spot but never slides sideways. The arms put every
// wheel on the ground under it, and the hull sways on them. On a slope the whole of it stands
// square to the ground.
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
    float steering = 6.0f; // how quickly it starts and stops turning, rad/s²
    float foldTo = 0.66f; // how far the hull sinks when its legs give way
};

class Chassis {
public:
    struct Leg {
        Entity arm = kNullEntity, shin = kNullEntity, hub = kNullEntity, wheel = kNullEntity;
        bool right = false, lost = false;
        float buckle = 0.0f; // 0 carries its share, 1 has given way
        float spin = 0.0f, ground = 0.0f;
    };

    void build(World& world, Entity root, const ChassisSpec& spec);

    // Drives there along the navmesh. `reverse`: may go backwards when that is the shorter turn.
    void go(const Navigation& nav, const vec3& from, const vec3& to, float speed, bool reverse);
    void turn(float radiansPerSecond) { m_turnOnly = radiansPerSecond; } // on the spot, for one step
    void stop();
    void slow(float speed) { m_topSpeed = std::min(m_topSpeed, speed); } // for the way it is on
    void brush() { m_speed *= 0.86f; } // along something: as at a wall
    bool going() const { return !m_path.empty(); }
    const vec3& target() const { return m_target; }
    // The lowest ground it drives down onto: the edge of the water. Always out of it, never further in.
    void wade(float lowest) { m_lowest = lowest; }
    bool atWater() const { return m_atWater; } // that is what stopped it in the last step

    // turnRate in radians a second, acceleration in m/s².
    void step(World& world, PhysicsWorld& physics, const Navigation& nav, vec3& position, float& yaw, float turnRate, float acceleration, float dt);
    // Puts every node where it belongs as things are, without any time passing: after load().
    void settleIn(World& world, PhysicsWorld& physics, vec3 position, float yaw) { pose(world, physics, position, yaw, 0.0f); }

    // The slope it stands on, in its own frame: how its hull leans on top of its sway. Nothing on level ground.
    bool leans() const { return m_lean != vec2(0.0f); }
    quat lean() const { return leans() ? glm::angleAxis(m_lean.x, math::kRight) * glm::angleAxis(m_lean.y, vec3(0, 0, 1)) : quat(1, 0, 0, 0); }

    // For a save in the middle of a raid. load() leaves it alone and says false when the data is not
    // that of a chassis with as many wheels.
    Json save() const;
    bool load(const Json& j);

    float speed() const { return m_speed; } // m/s along its own forward, negative when reversing
    void lose(size_t wheel) { m_legs[wheel].lost = true; }
    int lost() const;
    float radius() const { return m_spec.wheelRadius; }
    float settle = 0.0f; // metres it crouches, as a warning
    void buckle(size_t leg, float amount) { m_legs[leg].buckle = amount; }
    float sunk() const; // 0 up, 1 on its belly
    void kick(float pitch, float roll = 0.0f, float up = 0.0f) { m_pitch.speed += pitch, m_roll.speed += roll, m_height.speed += up; }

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
    float rises(const vec3& at) const { return at.x * std::tan(m_lean.y) - at.z * std::tan(m_lean.x); } // the slope under a place on it
    template <class Self, class Visitor> static void visit(Self& s, Visitor& v); // RobotSave.cpp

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
    float m_lowest = -1.0e9f;
    bool m_atWater = false;
    vec2 m_lean{0.0f}; // up at the front, up at its right; radians
    bool m_stands = false; // it has stood on its ground before

    Sway m_height, m_pitch, m_roll;
};

} // namespace wl
