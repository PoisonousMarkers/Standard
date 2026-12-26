#pragma once
// Arms with a real elbow and wrist: the palm lies on what it holds, the wrist bends no further than a
// wrist does, and the elbow goes where that is easiest.
#include "Contact.h"
#include "Rig.h"

namespace wl {

// A hand's own axes, seen along the arm as the figure's limbs are: the fingers run down -Y, the thumb
// is on -Z, and the palm looks to the middle of the body, -X of the right hand and +X of the left.
// Out of the wrist the middle of the palm's skin is here:
inline vec3 palmOf(float out) { return {-0.026f * out, -0.070f, 0.0f}; }

// How a hand lies on something: the place its palm touches, the way its straight fingers would point,
// and the way the palm looks.
struct Grasp {
    vec3 at{0.0f}, fingers{0.0f, 0.0f, -1.0f}, palm{0.0f, 1.0f, 0.0f};
    float free = 0.0f;  // 0: the fingers point just so .. 1: on in the forearm's line, only the palm counts
    static Grasp mix(const Grasp& a, const Grasp& b, float t);
};

// What the hands hold each gun by, in the space of its file, for the right shoulder.
struct GunGrasps {
    Grasp grip, front;
    bool closed = false; // the front hand is shut round it, not open under it
};
const GunGrasps& gunGrasps(int weapon);
Grasp lineGunFront();   // the front hand on the line gun, whose grip is that of the long guns
float longReach(int weapon); // m its front hand is further out than an arm likes, 0 for most
Grasp mirrored(const Grasp& g, float side); // for the other shoulder
Grasp placed(const Grasp& g, const vec3& at, const quat& turn);

struct ArmAsk {
    vec3 shoulder{0.0f};
    quat chest{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 middle{0.0f};   // between the shoulders
    Grasp hand;
    vec3 elbow{0.0f, -1.0f, 0.0f}; // where it points by itself, seen from the chest
    float hang = 2.6f;   // how much it wants to
    float out = 1.0f;    // 1 the right arm, -1 the left
    float upper = 0.3f, lower = 0.3f;
    vec3 clear[2]{};     // the forearm keeps away from what lies between these two
    float room = 0.0f;   // by so much
    const std::vector<Obstacle>* solid = nullptr; // what is really there, for the arm to go round; `clear` is for when nothing is known
    std::array<float, 3> upperThick{0.05f, 0.05f, 0.05f}; // radius of the upper arm at 0.45, 0.70 and 0.95 of it
    std::array<float, 4> foreThick{0.05f, 0.05f, 0.04f, 0.035f}; // of the forearm at 0.15, 0.40, 0.65 and 0.88
};

// What an arm remembers from one picture to the next.
struct ArmKept {
    vec3 elbow{0.0f, -1.0f, 0.0f};             // seen from the chest
    vec3 side{0.0f, -1.0f, 0.0f};              // where it was drawn, off the line from the shoulder to the hand
    quat wrist{1.0f, 0.0f, 0.0f, 0.0f};        // of the hand against the forearm
    vec3 elbowTo{0.0f, -1.0f, 0.0f};           // both follow in two stages: they set off as softly as they arrive
    quat wristTo{1.0f, 0.0f, 0.0f, 0.0f};
    bool fresh = true;
};

struct ArmPose {
    vec3 elbow{0.0f}, wrist{0.0f};
    quat upper{1.0f, 0.0f, 0.0f, 0.0f}, fore{1.0f, 0.0f, 0.0f, 0.0f}, hand{1.0f, 0.0f, 0.0f, 0.0f};
};
ArmPose solveArm(const ArmAsk& ask, ArmKept& kept, float dt);
float armIsIn(const ArmAsk& ask); // m it is in what is solid however it bends, for a hand that is there

// Contact is measured from the last drawn shoulder in chest space.
vec3 shoulderOffset(vec3 previous, vec3 correction, float out, float dt);

// Where a shoulder is, seen from the middle of the two: the collarbone lifts it and brings it forward.
vec3 shoulderAt(const vec3& rest, float up, float forward, float out);

} // namespace wl
