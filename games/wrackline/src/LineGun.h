#pragma once
// The line gun, from the design: a hook on a line and a drum that winds it in. Shot at a plate it pulls the
// plate off, at a wheel it trips the machine, and at a wall it stays there as a way across. This is the hand,
// the hook, the lines that hang and the way along them; what a machine makes of it is in RobotLine.cpp, and
// the simulation joins the two.
#include "Gadgets.h"
#include <optional>

namespace wl {

struct LineInput {
    bool held = false;   // held: aiming it. Let go: shot.
    bool cancel = false; // put it away; a hook that holds lets go
};

struct LineHands : Hands {
    vec3 feet{0.0f};
    bool stands = true; // on the ground: only there you can fix a line
};

// What the hook would find, or found.
enum class LineOn { Nothing, TooFar, Slips, Plate, Wheel, HeavyWheel, Resting, Wall, NoWay };

struct LineAim {
    LineOn on = LineOn::Nothing;
    vec3 at{0.0f}, normal{0.0f, 1.0f, 0.0f};
    float metres = 0.0f; // from your hand
    Entity entity = kNullEntity;
    int robot = -1, part = -1;
    bool works() const { return on == LineOn::Plate || on == LineOn::Wheel || on == LineOn::Wall; }
};
std::string lineSays(const LineAim& aim, float length); // beside the dot

// One that hangs. Along it from `from`, in metres; it sags a little.
struct FixedLine {
    vec3 from{0.0f}, to{0.0f};    // the top of its anchor, and the hook
    vec3 normal{0.0f, 1.0f, 0.0f}; // of what the hook is in
    vec3 stood{0.0f};             // where you stood when you shot it: there you get off
    Entity on = kNullEntity;
    float first = 0.0f, last = 0.0f; // someone can hang from it between these
    bool ledge = false, crouched = false; // at the hook there is something to climb onto; only crouched
    vec3 top{0.0f};               // where on that
    bool floor = false;           // or ground close under your feet
    float length() const { return glm::length(to - from); }
    vec3 at(float metres) const;
};

struct LineEvent {
    enum What {
        Fired, Holds, Stripped, // the hook is in a plate; the plate has to come off now
        Tripped, Fixed,
        Loose,                  // it let go; `why` says so
        Missed,                 // it found nothing that holds
        Down                    // an old line comes down
    };
    What what;
    vec3 at{0.0f}, normal{0.0f, 1.0f, 0.0f};
    Entity entity = kNullEntity;
    int robot = -1, part = -1;
    const char* why = "";
};

class LineGun {
public:
    // What a shape of a machine is to the hook: Plate, Wheel, HeavyWheel, Resting or Slips.
    using Machine = std::function<LineOn(const HitShape&)>;

    LineGun(World& world, PhysicsWorld& physics, const LineGunTuning& tuning) : m_world(&world), m_physics(&physics), m_t(&tuning) {}
    void reset(); // nothing hangs, nothing flies
    void setHas(bool has) { m_has = has; } // it is in your Tool slot; the lines stay without it
    bool has() const { return m_has; }

    std::vector<LineEvent> step(const LineInput& in, const LineHands& hands, const Machine& machine, float dt);
    // A hit: a hard one makes you let go of what you pull at.
    void jolt(float damage) { m_jolted = m_jolted || damage >= m_t->hardHit; }

    enum class State { Away, Aiming, Flying, Pulling, Reeling };
    State state() const { return m_state; }
    bool aiming() const { return m_state == State::Aiming; }
    bool pulling() const { return m_state == State::Pulling; }
    bool busy() const { return aiming() || pulling() || m_state == State::Flying || (m_state == State::Reeling && m_time < m_t->handTime); } // the gun is down
    float pulled() const { return pulling() ? math::saturate(m_time / std::max(m_t->winchTime, 0.01f)) : 0.0f; }
    float ready() const { return m_state == State::Reeling ? math::saturate(m_time / std::max(m_t->reelIn, 0.01f)) : 1.0f; }
    int robot() const { return pulling() ? m_target.robot : -1; }
    bool out() const { return m_state == State::Flying || pulling() || m_state == State::Reeling; } // there is a hook to draw
    vec3 hook() const { return m_hook; }
    vec3 hookBefore() const { return m_hookBefore; } // a step ago
    LineAim aim(const LineHands& hands, const Machine& machine) const;

    // --- Lines that hang ---
    const std::vector<FixedLine>& lines() const { return m_lines; }
    struct End { int line = -1; bool hook = false; }; // hook: the far one
    std::optional<End> endInReach(const LineHands& hands) const;
    bool take(const LineHands& hands); // the end in reach; false: there is none
    struct Ride {
        int line = 0;
        bool out = true;    // towards the hook
        float at = 0.0f, speed = 0.0f, hang = 0.0f; // m along it, m/s, m from the line to your feet
        float time = 0.0f;  // s since you took hold
        vec3 from{0.0f};    // where your feet were then
        bool slides = false, waits = false; // waits: at an end where there is nothing to step onto
    };
    const Ride* riding() const { return m_ride ? &*m_ride : nullptr; }
    void turnRound();
    void letGo() { m_ride.reset(); }
    struct Hanging {
        vec3 feet{0.0f};
        bool tucked = false;
        bool arrived = false;  // step off, onto `to` if `climbs`, else down to the ground
        bool climbs = false, crouched = false;
        vec3 to{0.0f};
    };
    Hanging stepRide(float dt); // only while riding
    vec3 grip() const { return m_ride ? m_lines[static_cast<size_t>(m_ride->line)].at(m_ride->at) : vec3(0.0f); }

    // The lines and whoever hangs from one. A hook in the air, a pull and the winding in are not kept.
    Json save() const;
    bool load(const Json& j); // false: damaged. A line that no longer fits what stands there is gone.

private:
    static float slope(const FixedLine& line, const Ride& ride);
    std::optional<FixedLine> survey(const vec3& from, const vec3& to, const vec3& normal, const vec3& stood, Entity on) const;
    std::optional<FixedLine> survey(const LineHands& hands, const LineAim& aim) const;
    LineAim meets(const LineHands& hands, const RayHit& hit, const Machine& machine) const;
    bool stays(Entity e) const; // solid, and does not move
    bool room(const FixedLine& line, float at, float hang) const;
    bool outside(const vec3& p) const; // on top of an outer wall
    vec3 leaves(const LineHands& hands) const;
    void fire(const LineHands& hands, const Machine& machine, std::vector<LineEvent>& events);
    void fly(const LineHands& hands, const Machine& machine, float dt, std::vector<LineEvent>& events);
    void pull(const LineInput& in, const LineHands& hands, const Machine& machine, float dt, std::vector<LineEvent>& events);
    void reel() { m_state = State::Reeling, m_time = 0.0f; }
    std::optional<vec3> followed() const; // where the place it was shot at is now

    World* m_world;
    PhysicsWorld* m_physics;
    const LineGunTuning* m_t;
    bool m_has = true, m_cancelled = false, m_jolted = false;
    State m_state = State::Away;
    float m_time = 0.0f;     // s in that state
    LineAim m_target;        // what it was shot at or holds
    vec3 m_local{0.0f};      // the place on that, in its own space
    vec3 m_hook{0.0f}, m_hookBefore{0.0f}, m_way{0.0f, 0.0f, -1.0f};
    float m_flown = 0.0f, m_unseen = 0.0f;
    std::vector<FixedLine> m_lines; // the oldest first
    std::optional<Ride> m_ride;
};

} // namespace wl
