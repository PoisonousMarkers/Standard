#pragma once
// The decoy bell, the fog pot and the limpet charge, and three things you find that are thrown as they are: a
// rocket motor, a pulse emitter and a tin. What you carry, throwing and placing, and how long each one works. It reports what happens; the simulation makes the noise, smoke and damage.
#include "Robots.h"

namespace wl {

enum class Gadget { DecoyBell, FogPot, LimpetCharge, RocketMotor, PulseEmitter, Tin }; // a saved raid knows them by their number
inline constexpr int kGadgetCount = 6;
inline constexpr int kMadeGadgets = 3; // the first ones; the rest are found, and come up only when you carry one
const char* gadgetName(Gadget g);

// What the player asks for in one step.
struct GadgetInput {
    int select = -1;       // take this one in the hand from now on (it stays chosen)
    bool cycle = false;    // the next one, for a gamepad; it leaves out the found ones that you have none of
    bool held = false;     // held: aiming it. Let go: thrown, or placed.
    bool cancel = false;   // put it away
    bool usePressed = false; // cut the cable or tip the crate in front of you
};

// Where the hands are this step.
struct Hands {
    vec3 grip{0.0f};       // it leaves from here
    vec3 eye{0.0f}, forward{0.0f, 0.0f, -1.0f}; // the dot: from the camera, past your own shoulder
    vec3 chest{0.0f}, velocity{0.0f};
    bool free = true;      // no: climbing, rolling, swimming, bandaging, down
};

// One that is out there.
struct GadgetThing {
    int id = 0;
    Gadget kind = Gadget::DecoyBell;
    vec3 position{0.0f}, previous{0.0f}, velocity{0.0f}, normal{0.0f, 1.0f, 0.0f};
    bool flying = true;    // no: lies there, or sticks
    float time = 0.0f;     // s since it started working
    bool working = false;  // rings, smokes or ticks
    int bounces = 0;
    float air = 0.0f, touched = -1.0f; // s since it was thrown, and when it first touched something (below 0: not yet)
    bool landed = false;   // has come to rest once
    float way = 0.0f;      // radians, of a motor that skids
    static constexpr float kRadius = 0.06f; // of what flies: `position` is its middle, this far above what it lies on
    // A limpet: what it sticks to. A motor: the machine it has run into
    Entity on = kNullEntity;
    int robot = -1, part = -1;
    vec3 localAt{0.0f}, localNormal{0.0f, 1.0f, 0.0f};
};

struct GadgetEvent {
    enum What {
        Thrown, Bounced, Landed,
        BellStarts, BellStroke, BellEnds, // a stroke every half second
        Fog,
        Placed, Tick, Blast,              // the limpet; `thing` says where and on what
        Lit, Skids, Bursts,               // the motor; Skids ten times a second
        Pulse, Clatter,                   // the emitter; the tin
        None, OutOfReach                  // for a line on the screen: you have none; nothing to stick it to
    };
    What what;
    GadgetThing thing;
};

class Gadgets {
public:
    Gadgets(World& world, PhysicsWorld& physics, const GadgetTuning& tuning) : m_world(&world), m_physics(&physics), m_t(&tuning) { reset(); }
    void reset(); // the counts you start with, nothing out there
    // `water(p)`: height of the water's surface there, far below everything where there is none. Things float on it.
    std::vector<GadgetEvent> step(const GadgetInput& in, const Hands& hands, const std::function<float(const vec3&)>& water, float dt);

    int count(Gadget g) const { return m_counts[static_cast<size_t>(g)]; }
    void setCount(Gadget g, int n) { m_counts[static_cast<size_t>(g)] = std::max(n, 0); } // when the pack keeps count
    void choose(Gadget g) { m_chosen = g; }
    bool give(Gadget g, int n = 1); // false: you can't carry more
    Gadget chosen() const { return m_chosen; }
    bool aiming() const { return m_aiming; }                     // in the hand, about to go
    bool busy() const { return m_aiming || m_handsLeft > 0.0f; } // the gun is down
    const std::vector<GadgetThing>& things() const { return m_things; }

    // While aiming. The way a throw would take, a point each step up to where it first lands:
    std::vector<vec3> path(const Hands& hands, const std::function<float(const vec3&)>& water) const;
    // and where a limpet would stick. robot below 0: not on a machine.
    struct Spot { bool found = false; vec3 at{0.0f}, normal{0.0f}; Entity on = kNullEntity; int robot = -1, part = -1; };
    Spot spot(const Hands& hands) const;

private:
    vec3 throwVelocity(const Hands& hands) const;
    GadgetThing thrown(const Hands& hands) const; // as it leaves the hand
    void letGo(const Hands& hands, std::vector<GadgetEvent>& events);
    void stepThrown(GadgetThing& t, const std::function<float(const vec3&)>& water, float dt, std::vector<GadgetEvent>& events) const;
    float stays(Gadget g) const; // s it is there once it works
    void stepMotor(GadgetThing& t, const std::function<float(const vec3&)>& water, float dt, std::vector<GadgetEvent>& events) const;
    void stepLimpet(GadgetThing& t, float dt, std::vector<GadgetEvent>& events) const;
    void settle(GadgetThing& t, const std::function<float(const vec3&)>& water) const; // enough: straight down to the ground
    // One step of flight. True when it touched something.
    bool fly(GadgetThing& t, const std::function<float(const vec3&)>& water, float dt) const;

    World* m_world;
    PhysicsWorld* m_physics;
    const GadgetTuning* m_t;
    std::array<int, kGadgetCount> m_counts{};
    Gadget m_chosen = Gadget::DecoyBell;
    bool m_aiming = false, m_cancelled = false; // cancelled, or nothing to take: until the key is let go
    float m_handsLeft = 0.0f;
    std::vector<GadgetThing> m_things;
    int m_nextId = 1;
};

} // namespace wl
