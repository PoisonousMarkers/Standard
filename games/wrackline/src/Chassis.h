#pragma once
// A body on driven wheels, each on a jointed arm. It steers by driving its two sides at
// different speeds, so it can turn on the spot but never slides sideways. The arms put every
// wheel on the ground under it, and the hull sways on them. On a slope the whole of it stands
// square to the ground.
#include "Crew.h"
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
    // The others on the ground, for the next step(): it goes round them, and gives way where there is no room.
    // `staysPut`: it is in the middle of an attack and makes room for nobody. `straight`: nor goes round anybody, for a ram.
    void among(std::span<const Mate> crew, int id, float radius, float weight, bool staysPut, bool straight = false) { m_crew = crew, m_id = id, m_radius = radius, m_weight = weight, m_staysPut = staysPut, m_straight = straight; }
    const vec3& wants() const { return m_wants; } // m/s, before it minded the others
    float held() const { return m_held; }         // s one of them has kept it from getting on
    void turn(float radiansPerSecond) { m_turnOnly = radiansPerSecond; } // on the spot, for one step
    void stop();
    void slow(float speed) { m_topSpeed = std::min(m_topSpeed, speed); } // for the way it is on
    void brush() { m_speed *= 0.86f; } // along something: as at a wall
    bool going() const { return !m_path.empty(); }
    const vec3& target() const { return m_target; }
    bool caught(const vec3& at) const { return glm::length(vec2(at.x - m_stuckAt.x, at.z - m_stuckAt.z)) < 1.0f; } // something stopped it there, not the end of its way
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

    vec3 clearOf(const Navigation& nav, const vec3& position, float yaw, const vec3& want, float dt); // the others
    void backsOff(const Navigation& nav, const vec3& position, float yaw);
    vec3 m_stuckAt{1.0e6f};
    void makesRoom(const Navigation& nav, const vec3& position, const Mate& other);
    Mate asMate(const vec3& position) const {
        Mate m;
        m.id = m_id, m.at = position, m.radius = m_radius, m.weight = m_weight;
        return m;
    }
    std::span<const Mate> m_crew; // only for the step it is in
    bool m_staysPut = false, m_blocked = false;
    bool m_straight = false;
    vec3 m_wants{0.0f};
    float m_shoves = 0.0f;        // s it pushes past wrecks
    int m_id = 0;
    float m_radius = 1.0f, m_weight = 1.0f;
    float m_held = 0.0f;          // s that another one has kept it from getting on
    float m_yields = 0.0f;        // s it still makes room for that one, at:
    vec3 m_aside{0.0f};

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
