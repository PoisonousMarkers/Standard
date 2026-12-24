#pragma once
// What several machines of the second set are put together from (Machine.h): a gun on a ring, legs that walk,
// and the driving about on the ground. None of these knows which machine it belongs to.
#include "Chassis.h"
#include "Machine.h"

namespace wl {

// A gun on a turret: turns to you, winds up, fires a burst, rests. Its two angles are the robot's own, m_turretYaw
// and m_gunPitch, and so is the warning; so the signs, the sounds and the saves know it as any other gun.
struct MachineGun {
    struct Numbers {
        float turns = 90.0f, up = 25.0f, down = 60.0f, round = 180.0f; // degrees (a second); round: to each side of straight ahead
        float warning = 0.8f, burstTime = 1.0f, every = 2.5f;          // s
        int shots = 10;
        float damage = 4.0f, spread = 1.0f;                            // degrees
        float far = 42.0f;                                             // m: from further away it does not fire
        float follows = 0.45f;                                         // share of its turning while it fires
        float holds = 0.5f;                                            // s out of sight and it saves its rounds
        float walks = 0.0f;                                            // m: the burst begins this far short of you
        float before = 14.0f;                                          // degrees off you at most when the warning starts
    };
    Entity turret = kNullEntity, gun = kNullEntity;
    std::vector<Entity> mouths; // take turns
    float rest = 0.0f, kick = 0.0f;
    int fired = 0;

    void aims(Robot& r, RobotContext& c, const vec3& at, const Numbers& n, float share, float dt);
    void idles(Robot& r, float dt); // back to straight ahead
    // One step of a fight. `may`: it could start a burst now, for all else that it does.
    void step(Robot& r, RobotContext& c, const Numbers& n, bool sees, bool may, float dt);
    void stops(Robot& r); // in the middle of what it does
    bool busy(const Robot& r) const;
    void pose(Robot& r, World& w, const vec3& gunRest, float back, float dt); // back: m a shot pushes it
    void keep(Keeper& k);
};

// Legs that stand on the ground while the body goes on over them.
class Legs {
public:
    struct Part { std::string hip, knee, ankle, toe, foot; float turn = 0.0f; }; // toe may be ""; turn: when in the cycle it steps, 0..1
    struct Numbers {
        float stride = 1.0f, longest = 2.0f; // m of a whole cycle, at a walk and at full speed
        float full = 6.0f;                   // m/s at which it has the longest
        float air = 0.36f, fastAir = 0.55f;  // share of the cycle a foot is up, at a walk and at full speed
        float lift = 0.12f;                  // m
        float still = 0.07f;                 // m a foot may be off its place when the body stands
        float quick = 0.20f;                 // s for one step on the spot
        float curl = 0.7f;                   // radians the paw folds back as it goes forward
        float spread = 1.0f;                 // of its stance to the sides
    };
    struct Foot {
        vec3 at{0.0f}, from{0.0f}, to{0.0f};
        float t = 1.0f, time = 0.2f; // 1: it stands; s its step takes
        bool lost = false;
    };
    void build(const Automaton& m, std::vector<Part> parts);
    void stand(RobotContext& c, const vec3& at, float yaw, float spread = 1.0f); // every foot in its place, at once
    // `speed` over the ground and `turning` in radians a second, of the body. Returns how many feet came down.
    int step(RobotContext& c, const vec3& at, float yaw, const vec3& speed, float turning, const Numbers& n, float dt);
    void bend(const Automaton& m, World& w, float yaw, float curl = 0.7f, float trails = 0.0f) const; // once the body is where it belongs; trails: rad its paws point back, in the air
    std::vector<Foot>& feet() { return m_feet; }
    const std::vector<Foot>& feet() const { return m_feet; }
    float cycle() const { return m_cycle; } // 0..1
    void keep(Keeper& k);

private:
    struct Rest { std::array<int, 5> joints{-1, -1, -1, -1, -1}; vec3 a{0.0f}, b{0.0f}, c{0.0f}, d{0.0f}, foot{0.0f}; float turn = 0.0f; };
    vec3 place(RobotContext& c, size_t i, const vec3& at, float yaw, float spread) const;
    std::vector<Rest> m_rests;
    std::vector<Foot> m_feet;
    float m_cycle = 0.0f;
};

// Goes about on the ground: along the ways between the walls, on its round, to what it heard, and out of the tide.
class Driver {
public:
    Chassis drive;
    // Four wheels nobody sees, half a base wide and long, carry it.
    void build(Robot& r, World& w, float halfWidth, float halfLength, float hull);
    void go(Robot& r, RobotContext& c, const vec3& to, float speed, bool reverse = false);
    // What it does when it does not fight you. True: the tide is after it, and it does nothing else.
    bool leaves(Robot& r, RobotContext& c, float run, float hull, float dt);
    void rounds(Robot& r, RobotContext& c, float patrol, float look, float dt);
    void step(Robot& r, RobotContext& c, float turns, float gains, float dt); // degrees a second; m/s²; puts the root there
    void poseRoot(Robot& r, World& w) const;
    // A place `away` from you to go to, that it can see you from; `aside`: how far round you it may go, radians.
    static vec3 spot(Robot& r, RobotContext& c, const vec3& you, float away, float aside);
    const vec3& moved() const { return m_moved; } // m/s it really went
    float turned() const { return m_turned; }     // radians/s
    void keep(Keeper& k);

private:
    vec3 m_moved{0.0f};
    float m_turned = 0.0f, m_wait = 0.0f, m_lost = 0.0f;
};

// A pose out of a model's notes: how far some joints are turned and moved from the way the file has them.
struct Sheet {
    struct One { int joint = -1; std::vector<std::pair<int, float>> turns; vec3 move{0.0f}; }; // about x, y or z (0..2); radians
    std::vector<One> all;
    static Sheet read(const Blueprint& b, const Json& pose, bool mirrored = false); // mirrored: left for right
    const One* of(const Blueprint& b, std::string_view joint) const;
    // Turns about y or z that only stand round one about x are kept whole, so that `share` opens it as a hinge.
    static quat turn(const One& o, float share = 1.0f);
};

} // namespace wl
