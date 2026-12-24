#pragma once
// What the drawn figure does at a container, a wreck or a bag: one hand carries the gun to the back while the
// other one reaches ahead, the hands take hold where Opening says and go with the parts, the body does the work,
// and then one hand after the other goes in and brings something up. Only for the drawn figure in the fluid way to
// move; when a thing opens and what turns up is Loot's business, and where the body stands is StepUp's.
#include "Arms.h"
#include "SearchView.h"
#include "Trunk.h"

namespace wl {

struct Art;
struct PlayerPose;

class Searching {
public:
    void build(World& world, const Art& art);
    // Before anything else: the pose as the rest of the figure should take it. Without a thing at hand it is `p` itself.
    PlayerPose begin(const PlayerPose& p, float dt);
    // On top of what the trunk does by itself.
    void trunk(TrunkPose& body) const;
    // The hand that shoots brings the gun away and gets it again. `out`: how far the gun is on that way, 0..1.
    bool brings(float out) { return m_gunOut = out, m_active || m_leaving > 0.0f; }
    // `hand` and `shape` are what the rest of the figure wants of this hand; it makes of them what it does here.
    void work(int s, Grasp& hand, HandShape& shape, const vec3& shoulder, float length);
    // Where that hand got to, for what is in it.
    void drawn(int s, const vec3& palm, const quat& turn, float opacity);

    bool holding(int s) const { return m_hands[static_cast<size_t>(s)].on && m_hands[static_cast<size_t>(s)].u >= 1.0f && m_hands[static_cast<size_t>(s)].lack < 0.02f; } // for tests: it is there
    vec3 grip(int s) const { return m_hands[static_cast<size_t>(s)].aim; } // where it should be, in the world

private:
    // How a hand takes something.
    enum class Way { Hook, Lift, Edge, Flat };
    // One hand on one place for a part of the opening. All of it in the thing's own space, with everything shut.
    struct Hold {
        int hand = 0, part = -1;
        vec3 at{0.0f}, along{1, 0, 0}, off{0, 0, -1}, way{0, 0, -1}; // way: where it goes first
        float from = 0.0f, to = 1.0f;
        Way how = Way::Hook;
    };
    struct Aim { // of one hand
        Grasp at;
        HandShape shape;
        int task = 0;            // another one: the hand goes over to it
        float time = 0.2f;       // seconds that takes
        vec3 round{0.0f};        // metres its way bows out
        bool grabs = false;      // open until it is there
    };
    struct Hand {
        int task = 0;
        float u = 1.0f, time = 0.2f; // of the way to what it is busy with
        vec3 off{0.0f}, push{0.0f}, round{0.0f};
        quat turnOff{1, 0, 0, 0};
        float freeFrom = 0.0f;
        vec3 last{0.0f}, speed{0.0f}, aim{0.0f};
        quat turn{1, 0, 0, 0};
        HandShape shape;
        float free = 0.0f, lack = 0.0f; // lack: metres it was too far for the arm
        bool on = false, known = false; // on a grip that moves; `last` is true
        std::string item;
        float item0 = 0.0f;          // 0..1 how much of it is there
        Entity shown = kNullEntity;
        std::string shows;
    };
    void plan(const PlayerPose& p);  // which hand takes what, and when
    float when(int part, float amount) const; // the part has come so far
    Grasp graspOf(const Hold& h) const;
    Aim openAim(int s);
    Aim insideAim(int s);
    Aim plateAim(int s) const;
    Aim bagAim(int s);
    Aim rimAim(int s) const;
    vec3 place(int n, int s) const;  // in it, for the nth thing
    vec3 spot(float right, float up, float ahead) const; // from the place on the rim before the figure
    void bodyFor(const PlayerPose& p, float dt);

    World* m_scene = nullptr;
    const Art* m_art = nullptr;
    SearchView m_v;
    Stand m_stand;
    std::vector<Hold> m_holds;
    int m_main = -1;                 // the part that shuts it
    enum class Door { None, Lid, Swings, Drawer, Shoved } m_door = Door::None;
    bool m_active = false, m_fromTop = true, m_arrives = false;
    int m_first = 1;                 // the hand that goes in first
    vec3 m_feet{0.0f}, m_velocity{0.0f}; // of the body
    float m_facing = 0.0f, m_side = 1.0f, m_near = 1.0f; // near: 0 on the way to it .. 1 there
    float m_clock = 0.0f, m_since = 0.0f, m_still = 1.0f, m_there = 0.0f; // seconds: all along; of this thing; standing still; standing before it
    float m_done = 0.0f;             // seconds since the last thing turned up with nothing more to come
    int m_n = 0, m_foundWas = 0;     // things that turned up
    float m_stepped = 9.0f, m_sinceFound = 9.0f, m_leaving = 0.0f, m_gunOut = 1.0f, m_openWas = 0.0f;
    float m_yawWas = 0.0f, m_dt = 0.0f;
    bool m_fresh = true;
    std::array<vec3, 2> m_shoulder{};
    std::array<Hand, 2> m_hands;
    // What the body is asked for, and how it gets there.
    float m_lowNow = 0.0f, m_bendNow = 0.0f, m_aheadNow = 0.0f, m_acrossNow = 0.0f, m_twistNow = 0.0f, m_rollNow = 0.0f, m_quick = 11.0f;
    float m_reaches = 0.0f, m_reachSide = 1.0f; // how far it goes after what is out of reach
    vec3 m_look{0.0f};
    Weight m_on, m_turn, m_lowTo, m_bendTo, m_low, m_bend, m_ahead, m_across, m_twist, m_roll, m_nod, m_glance, m_heave, m_shake;
};

} // namespace wl
