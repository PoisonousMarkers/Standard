#pragma once
// Where the feet go: each one stands still on the floor until it has to step, then swings to where
// the body will need it. Works in the world, so a foot that bears weight never glides. Only for the
// drawn figure: nothing here moves the body or changes how fast it goes.
#include "PlayerMotor.h"

namespace wl {

inline constexpr float kAnkle = 0.09f;                 // height of the ankle over the sole
inline constexpr float kBallAhead = 0.12f, kHeelBehind = 0.06f; // the sole touches here, metres from the ankle
inline constexpr float kToeBend = 0.61f, kTipAhead = 0.19f; // radians the front of a boot bends; past that it stands on its tip

struct Foothold {
    vec3 at{0.0f};           // on the floor under the ankle, or where a foot in the air is
    float heading = 0.0f;    // radians
    float heel = 0.0f;       // radians the heel is up; below 0 the toes are
    bool standing = true;    // bears weight
    vec3 up{0.0f, 1.0f, 0.0f}; // of the floor there
};

struct Gait {
    vec3 feet{0.0f}, velocity{0.0f}; // of the body
    float look = 0.0f, travel = 0.0f; // where you look, and where the hips point when you go somewhere, radians
    float stride = 0.0f;     // PlayerMotor's, radians: two steps in a turn
    float shorter = 1.0f;    // times the usual length of a step; `stride` goes on that much faster
    float crouch = 0.0f, aim = 0.0f, sprint = 0.0f;
    float lead = 1.0f;       // which foot stands back: 1 the right one, -1 the left one
    vec3 way{0.0f};          // in a slide or a roll: where it goes
    vec2 spread{0.0f};       // and how far along it the left and the right foot are, metres from under the body
    float rise = 0.0f;       // m/s the body goes up
    int first = 1;           // the leg that is ahead in a slide or a jump: 0 left, 1 right
    bool fell = false;       // the last thing before it was on its feet was a jump or a fall
    bool onFeet = true;      // neither in the air nor sliding, climbing, rolling or swimming
    bool before = false;     // it walked up to something and works on it: no foot out ahead
    PhysicsWorld* world = nullptr; // for the floor; without one it is flat
};

class Footwork {
public:
    void step(const Gait& g, const MotionTuning& t, float dt);
    void restart() { m_fresh = true; }

    const Foothold& foot(int side) const { return m_feet[static_cast<size_t>(side)].now; } // 0 left, 1 right
    float hips() const { return m_hips; }       // where they point
    float drop() const { return m_drop + m_give + m_sink; } // metres the hips sink: so that the lower foot reaches the floor, into a start, a stop and a landing
    float sunk() const { return -m_sink; }      // metres of that a landing took
    float slope() const { return m_slope; }     // radians the floor rises toward where you go
    float phase() const { return m_sway; }      // 0..1, two steps, for the rest of the body; the left foot comes down at 0
    float share() const { return m_share; }     // of those two steps that one foot stands: under a half both leave the floor
    float moving() const { return m_moving; }   // 0 standing .. 1 on the way
    int foremost() const { return glm::dot(m_feet[0].now.at - m_feet[1].now.at, m_go.way) > 0.0f ? 0 : 1; } // the foot that is ahead
    int front() const { return m_front; }       // the foot that stands ahead when nobody goes anywhere
    int back() const { return m_back; }         // the foot that pushed off when the body last left the floor

private:
    struct Foot {
        Foothold now;
        vec3 speed{0.0f};               // m/s of a swing
        vec3 rest{0.0f}, restSpeed{0.0f}; // what is left of a step it was taken out of
        float turn = 0.0f, u = 1.0f, at = 0.0f; // turn: rad/s of a swing; u: how far through it; at: its place in the two steps
        float ground = 0.0f;     // height of the floor under a standing one
        float left = 0.0f, high = 0.1f; // seconds until it comes down; how high it goes
        float stay = 0.0f;       // how high it is kept while it still has a good way to go
        float floor = 0.0f, rise = 0.0f; // the height it swings over, and how fast that changes
        float longer = 0.0f, wider = 0.0f, higher = 0.0f; // -1..1: no step is quite like the last one
        vec3 goal{0.0f};         // where it comes down, once that is settled
        bool swinging = false, aimed = false;
    };
    // How a step goes at this speed and this way.
    struct Stride {
        float step = 0.6f;       // metres
        float reach = 0.6f;      // how far the body goes while a foot stands
        float front = 0.36f;     // share of it that is ahead of the hips
        float back = 0.0f;       // 0 the hips point where it goes .. 1 it goes backwards
        float aside = 0.0f;      // 0 .. 1 across the hips
        float heading = 0.0f;    // of the feet, radians: they turn a little further into the way than the hips
        vec3 way{0.0f}, off{0.0f}; // off: of the right foot from the line the body goes along; the left one's is the other way
    };
    Stride strideOf(const Gait& g) const;

    struct Floor {
        float y = 0.0f;
        vec3 up{0.0f, 1.0f, 0.0f};
    };
    Floor floorAt(const Gait& g, const vec3& p) const;
    Floor floorUnder(const Gait& g, const vec3& p, float heading) const; // for a whole boot: up on the edge of a step, not in it
    vec3 restAt(const Gait& g, int side, float yaw) const;
    void lift(Foot& f, float left);
    void settle(const Gait& g, float dt); // both feet where the two steps have them right now

    std::array<Foot, 2> m_feet{};
    vec3 m_body{0.0f};       // where it was
    bool m_spread = false;   // comes out of a slide or a roll
    bool m_fresh = true, m_going = false, m_wasOnFeet = true;
    float m_hips = 0.0f, m_drop = 0.0f, m_dropSpeed = 0.0f, m_slope = 0.0f, m_phase = 0.0f, m_sway = 0.0f, m_offset = 0.0f, m_late = 0.0f, m_share = 0.6f, m_moving = 0.0f;
    Stride m_go;
    int m_back = 0, m_steps = 0, m_front = 0;
    int m_brakeFoot = 0;     // stands out ahead at the end of a run
    float m_brake = 0.0f, m_brakeAt = 0.0f, m_sinceStop = 9.0f, m_sinceGo = 9.0f, m_was = 0.0f; // how hard that was; seconds; the speed of the last moments
    vec3 m_brakeWay{0.0f};
    float m_sink = 0.0f, m_sinkSpeed = 0.0f, m_sinkQuick = 15.0f, m_riseQuick = 9.0f; // the knees taking a landing
    float m_give = 0.0f, m_giveSpeed = 0.0f;
    vec3 m_velocity{0.0f}, m_pushed{0.0f}; // of the body; m/s^2 it is pushed to the side, eased
    float m_speed = 0.0f;    // m/s of the body in the last picture; m_velocity comes down more slowly in a sudden stop
    float m_fall = 0.0f;     // m/s down, the last moment in the air
    float m_stand = 0.0f, m_still = 0.0f, m_look = 0.0f; // the way the feet are meant to stand; seconds without going anywhere
};

} // namespace wl
