#pragma once
// What the drawn figure does at a supply case, a wreck or a bag: the gun goes on the back, it steps up to it,
// bends down, both hands lift the lid and then look through what is in it. Only for the drawn figure in the
// fluid way to move; when a case opens and what turns up is Loot's business and nobody else's.
#include "Arms.h"
#include "PlayerMotor.h"
#include "Trunk.h"

namespace wl {

class Loot;
struct PlayerPose;

// The thing the hands are at, as it is drawn this frame.
struct SearchView {
    enum class Kind { Case, Wreck, Bag } kind = Kind::Case;
    int id = -1;              // -1: nothing
    vec3 at{0.0f};            // its middle on the floor
    float yaw = 0.0f;
    vec3 half{0.5f};          // of its size; its front looks to its own -Z
    bool opening = false;     // else it is open
    float open = 0.0f, openTime = 1.0f; // 0..1, seconds
    bool searching = false;   // things turn up in it
    float find = 0.0f;        // 0..1 of the next one
    int found = 0;            // goes up with each
    bool hasLid = false;
    mat4 lid{1.0f};           // from the lid's space, its hinge along X, to the world
};
// `looking`: the case whose page is open, or -1.
SearchView searchView(const World& world, const Loot& loot, int looking, float alpha);

class Searching {
public:
    // Before anything else: the pose as the rest of the figure should take it. Without a thing at hand it is `p` itself.
    PlayerPose begin(const PlayerPose& p, float dt);
    // On top of what the trunk does by itself.
    void trunk(TrunkPose& body) const;
    float swingsOut() const { return 1.0f - math::saturate(1.6f * m_bend.at); } // guns on the back: with the back bent they are clear of the ground as they are
    // How much a hand is at it, 0..1. Then where it lies: `shoulder` is where that arm starts, `length` how long it is.
    float hand(int s) const { return s < 2 ? m_hands[static_cast<size_t>(s)].on.at : 0.0f; }
    Grasp grasp(int s, const vec3& shoulder, float length);
    const HandShape& shape(int s) const { return m_hands[static_cast<size_t>(s)].shape; }

    bool onLid(int s) const { return m_hands[static_cast<size_t>(s)].onLid; } // for tests: it holds the edge
    vec3 lidPoint(int s) const { return m_hands[static_cast<size_t>(s)].edge; } // there, in the world

private:
    struct Hand {
        Weight on;
        std::array<Weight, 3> off;   // what is left of the way to where it goes
        vec3 last{0.0f}, speed{0.0f};
        vec3 fingers{0.0f, -1.0f, 0.0f}, palm{0.0f, 0.0f, -1.0f};
        HandShape shape;
        int task = -1;               // what it is busy with; another one: another way to go
        bool onLid = false, fresh = true;
        float along = 0.0f, free = 0.0f; // where on the lid's edge; as in Grasp
        vec3 from{0.0f};             // the shoulder
        vec3 edge{0.0f};
    };
    struct Aim {                     // of one hand
        Grasp at;
        HandShape shape;
        int task = 0;
        float quick = 16.0f;
    };
    void approach(const PlayerPose& p); // where it stands and which way it faces
    vec3 edgePoint(float along, vec3* inward) const; // of the shut lid, in the lid's space; along: metres from the middle of the front, round the corners
    float nearestEdge(const vec3& world) const;
    float lidUp() const;             // radians
    Aim lidAim(int s) const;
    Aim insideAim(int s) const;
    Aim plateAim(int s) const;
    vec3 spot(float right, float up, float ahead) const; // from the place on the rim before the figure

    SearchView m_v;
    PhysicsWorld* m_world = nullptr;
    bool m_active = false;
    vec3 m_feet{0.0f};               // of the body
    vec3 m_stand{0.0f}, m_rim{0.0f}; // where the figure stands; the edge of it, before the figure
    float m_facing = 0.0f, m_side = 1.0f;
    float m_work = 0.6f;             // metres over the floor, where the hands are
    float m_brace = 0.6f;            // the same, where one holds on to a wreck
    bool m_behind = false;           // at the back of a case
    float m_short = 0.0f;            // metres it couldn't get closer
    float m_clock = 0.0f, m_since = 0.0f, m_still = 1.0f; // seconds: all along; of this thing; standing still
    float m_done = 0.0f;             // seconds since the last thing turned up with nothing more to come
    int m_n = 0, m_foundWas = 0;     // things that turned up
    float m_sinceFound = 9.0f;
    bool m_letGo = false, m_loose = false; // of the lid; the seal has broken
    float m_yawWas = 0.0f, m_stride = 0.0f;
    bool m_fresh = true;
    float m_dt = 0.0f, m_reach = 0.0f; // of this frame; metres a hand lacked in the last one
    std::array<Weight, 2> m_stepTo, m_step; // metres the figure stands from the body: x and z
    Weight m_on, m_turn, m_lowTo, m_bendTo, m_low, m_bend, m_ahead, m_across, m_twist, m_roll, m_nod, m_glance, m_heave;
    std::array<Hand, 2> m_hands;
};

} // namespace wl
