#pragma once
// The second set of machines: Skua, Rookery, Lurcher, Mantlet and those after them. Robots.h holds what every
// robot has; each of these keeps the rest of itself in a class of its own, one file each.
//
// A machine is built from its model's notes, models/stage-03/<name>.json: every joint of the model becomes a node
// and every shape there something a bullet hits. So what you see and what you hit are the same with or without
// the model, and a joint that no code moves stays where the file has it.
#include "Robots.h"
#include <map>
#include <memory>
#include <string>

namespace wl {

// models/stage-03/<name>.json, read once. Metres, +Y up, front -Z.
struct Blueprint {
    enum class Shape { Box, Ball, Wheel, Disc };
    struct Node { std::string name; int parent = -1; vec3 at{0.0f}; };        // at: in the model
    struct Hit { std::string part; int joint = 0; Shape shape = Shape::Box; vec3 at{0.0f}, size{1.0f}; quat turn{1, 0, 0, 0}; }; // at: on its joint
    struct Mesh { std::string name; int joint = 0; vec3 lo{0.0f}, hi{0.0f}; };
    struct Ram { int a = 0, b = 0; };                                         // two halves that look at each other
    struct Run { int joint = 0; vec3 slides{0.0f}; float radius = 0.0f, pitch = 0.0f; }; // of a belt, or a wheel under it
    std::vector<Node> nodes; // parents first
    std::vector<Hit> hits;
    std::vector<Mesh> meshes;
    std::vector<Ram> rams;
    std::array<std::vector<Run>, 2> belts; // left and right
    Json notes; // all of it: folds, slides, poses

    int find(std::string_view joint) const; // -1: there is none
    static std::shared_ptr<const Blueprint> of(const std::string& name); // null, with a line in the log, when it can't be read
};

// Names every member that lasts longer than a step once; the same list saves, checks and loads (SaveFields.h).
class Keeper {
public:
    virtual ~Keeper() = default;
    virtual void operator()(const char* key, float& v, double most = 1.0e7) = 0;
    virtual void operator()(const char* key, bool& v) = 0;
    virtual void operator()(const char* key, int& v, int least = -1000000, int most = 1000000) = 0;
    virtual void operator()(const char* key, vec3& v) = 0;
    template <typename E> void pick(const char* key, E& v, int count) {
        int n = static_cast<int>(v);
        (*this)(key, n, 0, count - 1);
        v = static_cast<E>(n);
    }
};

class Chassis;
class Automaton {
public:
    virtual ~Automaton() = default;
    static const char* fileOf(RobotKind k); // "skua"; null for a robot of the first set
    static bool is(RobotKind k) { return fileOf(k) != nullptr; }
    static bool airborne(RobotKind k);
    static bool heavy(RobotKind k) { return k == RobotKind::Mantlet || k == RobotKind::Bailiff; } // they need the room a Bulwark needs
    static void build(Robot& r, RobotContext& c);

    // --- What a robot asks of it ---
    virtual void step(Robot& r, RobotContext& c, float dt) = 0;       // while it lives
    virtual void loses(Robot& r, RobotContext& c, int part) = 0;      // that plate or part just broke
    virtual void dies(Robot& r, RobotContext& c) = 0;
    virtual void shutsDown(Robot& r, RobotContext& c, float dt) = 0;  // from then on
    virtual void poseNow(Robot& r, RobotContext& c) = 0;              // puts every node where it belongs, without any time passing
    // Before a bullet counts: may send it to another part or make it worse. False: it bounces off.
    virtual bool struck(const Robot& r, const RobotContext& c, int& part, float& damage) const { return (void)r, (void)c, (void)part, (void)damage, true; }
    virtual bool weak(int part) const { return (void)part, false; }   // it shows as a weak point though it has health of its own
    virtual vec3 eye(const Robot& r) const;
    virtual vec3 facing(const Robot& r) const;
    virtual bool threatens(const Robot& r) const { return (void)r, false; } // more than a gun's warning
    virtual bool busy(const Robot& r) const { return (void)r, false; }      // in the middle of an attack
    virtual void breaksOff(Robot& r, RobotContext& c) { (void)r, (void)c; } // stops what it does to you
    virtual bool aloft(const Robot& r) const;                         // in the air now: the others on the ground go under it
    virtual bool plunges(const Robot& r) const { return airborne(r.kind()) && r.crippled(); } // out of the sky, for good
    virtual bool rooted(const Robot& r) const { return busy(r) || threatens(r); } // stays where it is, whoever wants to get by
    virtual Chassis* chassis() { return nullptr; }                    // what it drives on, to be saved with it; null: it flies
    virtual bool hears(const Robot& r) const { return (void)r, true; }
    virtual float hull() const { return 0.0f; }                       // m, for one that leaves when the tide comes; 0: it does not mind
    virtual PartKind kindOf(const std::string& part, PartKind usual) const { return (void)part, usual; } // when its name does not say it
    virtual const char* doing() const { return ""; }                  // for the panel and the tests

    Json save() const;
    bool load(const Json& j);                 // false when that is not one of these: then it is of no more use
    void loaded(Robot& r, RobotContext& c);   // what was off comes off again
    virtual std::shared_ptr<Automaton> copy() const = 0;

    Entity joint(std::string_view name) const; // kNullEntity: it has none of that name
    vec3 place(const World& w, std::string_view name) const;
    const Blueprint& print() const { return *m_print; }

protected:
    virtual void keep(Keeper& k) = 0;
    virtual float health(const std::string& part, const Tuning& t) const = 0; // "core" and every plate_ and part_
    virtual void built(Robot& r, RobotContext& c) { (void)r, (void)c; }       // all nodes and shapes are there

    // --- What they share ---
    struct Sight { float range = 40.0f, cone = 120.0f, close = 8.0f; }; // m, degrees, m all round
    float senses(Robot& r, RobotContext& c, const Sight& s, float dt) const; // as Robot::exposure(); sets its mood
    void minds(Robot& r, RobotContext& c) const;                             // when it gives up
    void lampFor(Robot& r, RobotContext& c) const;
    void glows(Robot& r, RobotContext& c, std::string_view piece, const vec3& colour, float power) const;
    vec3 restOf(std::string_view joint) const; // where it stands on its parent
    void aimRams(World& w) const;
    void runBelt(World& w, int side, float metres) const;

    // Takes these pieces of the model off `on` as one object, and with them the shapes of `parts`.
    struct Off {
        Entity on = kNullEntity;
        std::vector<std::string> meshes;  // the first `sizedBy` give its size
        std::vector<std::string> parts;
        Tear how = Tear::Plate;
        vec3 push{0.0f}, spin{0.0f};
        float wait = 0.0f;
        bool now = false;                 // it does not hang first
        size_t sizedBy = 1;
    };
    void takeOff(Robot& r, RobotContext& c, const Off& off);
    // Their shapes go without a trace, and nothing hits them any more. "@seg_3": every shape on that joint.
    void forget(Robot& r, RobotContext& c, const std::vector<std::string>& parts);
    bool isOff(std::string_view mesh) const;
    int part(const Robot& r, std::string_view name) const; // in its body; -1: none
    bool broken(const Robot& r, std::string_view name) const;

    // Something to bump into, on the root.
    Entity block(Robot& r, RobotContext& c, const vec3& half, const vec3& at) const;
    static vec3 onGround(RobotContext& c, const vec3& p, const vec3& from); // the floor there, seen from the height of `from`

    std::shared_ptr<const Blueprint> m_print;
    std::vector<Entity> m_nodes;    // one per joint
    std::vector<vec3> m_rest;       // where each stands on its parent
    std::vector<std::string> m_off; // meshes that have come off
    std::vector<std::string> m_gone; // and parts whose shapes went with them

private:
    static std::shared_ptr<Automaton> make(RobotKind k);
    bool among(const Robot& r, const World& w, const Robot::Piece& p, const std::vector<std::string>& parts) const;
};

template <class T> class MachineOf : public Automaton {
public:
    std::shared_ptr<Automaton> copy() const override { return std::make_shared<T>(static_cast<const T&>(*this)); }
};

// One that flies. It leans the way it wants to go, as a multicopter has to, and stays clear of what is built there.
class Flyer {
protected:
    struct Flight {
        float push = 7.0f;               // m/s²: how hard it can lean into a turn
        float clear = 2.4f, radius = 1.4f; // m it keeps over anything, and to the sides
        vec2 hangs{0.0f};                // radians nose up and right side up, from a motor it lost
        float quick = 6.0f;              // how fast it comes to a lean
    };
    static void flies(Robot& r, RobotContext& c, vec3 want, const Flight& f, float dt);
    // Out of the sky. True once it has met the ground or the water; then it lies `belly` over it.
    static bool falls(Robot& r, RobotContext& c, const vec3& tumble, float belly, float dt);
    static vec3 perch(Robot& r, RobotContext& c, const vec3& you, float away, float low, float high); // a place to shoot at you from
    static float over(RobotContext& c, const vec3& p); // m of the ground or the water under it
    // Looking for you from the air: the place to go round now, `near` m from it, until it has seen that one too.
    // It gives up when it has seen them all.
    static vec3 looksForYou(Robot& r, RobotContext& c, float near, float dt);
};

// Each in its own file.
std::shared_ptr<Automaton> makeSkua();
std::shared_ptr<Automaton> makeRookery();
std::shared_ptr<Automaton> makeLurcher();
std::shared_ptr<Automaton> makeMantlet();
std::shared_ptr<Automaton> makeBailiff();
std::shared_ptr<Automaton> makeHeron();
std::shared_ptr<Automaton> makeGannet();
std::shared_ptr<Automaton> makeUrchin();
std::shared_ptr<Automaton> makeConger();

} // namespace wl
