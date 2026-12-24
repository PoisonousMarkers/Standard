#pragma once
// How a container opens, and where hands take hold of it: one of these for every kind, read from containers.json.
// Loot turns the moving parts by it and the drawn figure puts its hands on them by the same numbers, so the two
// can't come apart. In the model's own space: metres, the middle of its foot on the floor (one that hangs on a wall:
// on the floor below it), front to -Z, up +Y. Someone who stands before it has +X on their left.
#include <Standard.h>
#include <string>
#include <vector>

namespace wl {

using namespace sd;

struct Opening {
    // A part that moves: a lid, a door, a drawer, a lever.
    struct Part {
        std::string node;            // its name in the model
        int on = -1;                 // the part that carries it, further up in the list; -1: the body
        vec3 hinge{0.0f};            // a point on the axis it turns about, with everything shut
        vec3 axis{1.0f, 0.0f, 0.0f}; // right-handed: turning by +angle about it opens the part
        float angle = 0.0f;          // radians when it is quite open; 0: it doesn't turn
        vec3 slide{0.0f};            // m it has moved when it is quite open
        float from = 0.0f, to = 1.0f; // of the opening: a latch first, then the lid
        vec3 also{0.0f};             // m it is moved too, in a time of its own: off its rim before it tips, or down behind the box after
        float alsoFrom = 0.0f, alsoTo = 1.0f;
        // What is let go falls the rest of the way by itself: a drum's lid, over the rim and down beside it.
        vec3 fall{0.0f};             // m, on top of `slide`
        float tips = 0.0f;           // radians, on top of `angle`
        float falls = 1.0f;          // the share of its time after which it does; 1: it doesn't
        bool fastening() const { return to < 1.0f; } // a latch or a lever: something else waits for it
    };
    // A place for a hand.
    struct Grip {
        vec3 at{0.0f};                // middle of the palm, with everything shut
        vec3 along{1.0f, 0.0f, 0.0f}; // the way of the bar or edge that the fingers close round
        vec3 off{0.0f, 0.0f, -1.0f};  // out of the surface, towards the hand
        int on = 0;                   // the part that carries it along, -1: the body
        int hand = -1;                // 0 left, 1 right, -1: whichever is nearer
        float from = 0.0f, to = 1.0f; // of the opening: it is held from .. let go
    };
    static constexpr float kBounce = 2.5f; // degrees; a drawer: the same share of its way
    std::vector<Part> parts;
    std::vector<Grip> grips;
    struct Room {
        vec3 middle{0.0f}, half{0.2f};
    };
    vec3 inside{0.0f}, insideHalf{0.2f}; // the box that is searched, with everything open
    std::vector<Room> more;              // other shelves in it, for what has no room there
    vec3 rim{0.0f};       // where a free hand rests meanwhile
    float stand = 0.75f;  // m in front of its front face where a person would stand
    int low = -1;         // 1: knees on the ground, 0: standing, -1: by the height of `inside`

    // How far a part has come when the whole has come `t` of its way, 0..1. A latch or a lever clicks over early in its
    // time. A lid or a door swings against its stop, comes back a little (kBounce at most) and settles.
    float amount(int part, float t) const;
    // Where that part is then: takes a point of the shut model to where it has gone. -1: the body, which stays.
    mat4 pose(int part, float t) const;
    vec3 grip(int index, float t) const { return vec3(pose(grips[static_cast<size_t>(index)].on, t) * vec4(grips[static_cast<size_t>(index)].at, 1.0f)); }
};

} // namespace wl
