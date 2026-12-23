#pragma once
// What hips, chest and head do while the legs run, stop, stand, jump and shoot. The hips lead, the
// chest follows, the head last, each with its own weight; no two steps are the same. Only for the
// drawn figure in the fluid way to move: nothing here moves the body or the gun's line.
#include "Tuning.h"
#include <array>

namespace wl {

// Follows a value the way something with weight does; a push is given to `speed`.
struct Weight {
    float at = 0.0f, speed = 0.0f;
    float to(float target, float quick, float damping, float dt);
    void put(float v) { at = v, speed = 0.0f; }
};

struct TrunkInput {
    bool fresh = false;       // begins anew: nothing carries over
    float phase = 0.0f, share = 0.5f; // Footwork's: 0..1 two steps, the left foot comes down at 0; how much of them a foot stands
    float effort = 0.0f, walk = 0.0f; // how much the steps go through the body; 1 on the way, 0 standing
    float forwards = 1.0f;    // -1 walking back
    float ahead = 0.0f, across = 0.0f;         // m/s, seen from the look
    vec2 gain{0.0f};          // m/s^2 speeding up, ahead and to the right
    float yaw = 0.0f, turning = 0.0f;          // the look, and how fast it turns
    float sprint = 0.0f, aim = 0.0f, loose = 1.0f, crouch = 0.0f, air = 0.0f; // 0..1; loose: not about to shoot
    float ground = 1.0f, still = 1.0f;         // 0..1: on the feet; going nowhere
    float rise = 0.0f, dip = 0.0f, slope = 0.0f; // m/s; metres a landing pushes the view down; radians
    float side = 1.0f;        // shoulder, -1..1
    vec2 feet{0.0f};          // metres the middle between the feet is right of and ahead of the body
    float sinceShot = 10.0f;
    int weapon = 0;
    float leap = 0.0f;        // 0 leaves the ground .. 1 about to land
    float knee = 0.0f;        // the leg that goes first in a jump: 1 right, -1 left, 0 both
};

// Added to where the body would be without it. Turns are radians: x bends forward, y turns left, z tips to the left.
struct TrunkPose {
    float height = 0.0f, across = 0.0f, ahead = 0.0f; // metres the hips go
    vec3 pelvis{0.0f}, chest{0.0f}, head{0.0f};
    vec3 give{0.0f};          // metres the chest goes on its own: right, up, back
    float rest = 0.0f;        // 0..1: stands at ease, on nearly straight legs
};

class Trunk {
public:
    const TrunkPose& step(const TrunkInput& in, const MotionTuning& t, float dt);
    float tired() const { return m_tired; }

private:
    float random(int what); // -1..1, another one each time
    float vary(int what) const; // -1..1, one value for each step, gliding over to the next
    float wander(int what, float often) const; // -1..1, slow

    TrunkPose m_out;
    float m_phase = 0.0f, m_steps = 0.0f, m_clock = 0.0f, m_lastShot = 10.0f, m_draw = 0.0f, m_walks = 0.0f;
    float m_breath = 0.0f, m_tired = 0.0f, m_yaw = 0.0f;
    float m_leg = 1.0f, m_shiftIn = 8.0f, m_lookIn = 3.0f, m_settleIn = 5.0f, m_lookYaw = 0.0f, m_lookPitch = 0.0f, m_settleYaw = 0.0f, m_settlePitch = 0.0f;
    bool m_looking = false, m_walking = false;
    Weight m_hipLean, m_chestLean, m_hipPush, m_chestPush, m_carry, m_headCarry; // forward
    Weight m_overAcross, m_overAhead; // the hips over the feet
    Weight m_brace;           // over the foot that brakes
    Weight m_hipSide, m_chestSide, m_headSide, m_sit;
    Weight m_rest, m_over, m_chestOver, m_glance, m_nod, m_chestGlance, m_settle, m_settleNod;
    Weight m_land, m_headLand, m_chestLand, m_leapHips, m_leapChest, m_shot, m_headShot, m_headYaw, m_fold, m_headFold;
};

// Something heavy that hangs on a part of the body: lags behind its pushes and turns, and swings back.
class Dangling {
public:
    struct Nature {
        float quick, damping;
        vec3 push;  // radians/s for each m/s the carrier gains: up, sideways, ahead
        float turn; // share of a turn it stays behind
        float most; // radians
    };
    // Where the carrier is, in the world; the answer turns it against the carrier.
    quat step(const vec3& at, const quat& turn, const Nature& n, bool fresh, float dt);
    vec3 pushed() const { return m_pushed; } // m/s the carrier gained in this step, in the world
private:
    vec3 m_at{0.0f}, m_speed{0.0f}, m_spin{0.0f}, m_pushed{0.0f};
    quat m_turn{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<Weight, 3> m_swing{};
    int m_seen = 0;
};

// A roll forward over the right shoulder, across the back to the left hip, and up on the right foot.
// `q` is its progress. A roll backwards goes the same way round the other way.
struct ShoulderRoll {
    float tuck = 0.0f;      // 0..1: how far the body is drawn in
    float over = 0.0f;      // radians the whole of it has turned
    float tilt = 0.0f;      // radians it lies over to the left, so that the shoulder takes the ground and not the head
    float lead = 0.0f;      // radians the right shoulder goes ahead
    float curl = 0.0f;      // radians the chest bends over the knees
    float hips = 0.0f, bow = 0.0f; // metres they are over the ground before the turn; radians they tip back
    float up = 0.0f;        // 0..1: getting up on the right foot
    float touch = 0.0f;     // 0..1: how firmly it is held to the ground
    std::array<vec3, 2> foot{}; // left, right: right, up and ahead of the hips, in the hips' frame
};
ShoulderRoll shoulderRoll(float q, bool backwards);

// A slide on the outside of one thigh: that leg is folded under, its shin on the ground, the other one
// goes long ahead on its heel; the back leans away over the folded side. Seen from the middle of the
// body along the way it goes; `out` and `over` are to the folded side.
struct ThighSlide {
    float hips = 0.0f, behind = 0.0f, out = 0.0f;  // metres
    float seat = 0.0f, seatOver = 0.0f, open = 0.0f; // radians the hips tip back, over, and turn to that side
    float back = 0.0f, over = 0.0f;                // radians the chest does
    vec3 lead{0.0f}, folded{0.0f};                 // the ankles: to the side of its own leg, up, ahead
    vec3 leadKnee{0.0f}, foldedKnee{0.0f};         // which way the knees point, the same way
    float leadHeel = 0.0f, foldedHeel = 0.0f;      // radians the heels are up
    float lies = 0.0f;                             // 0..1: the folded foot lies on its side
};
// `since` it began, seconds; `quick` 1 fast .. 0 about to end; `up` 0..1: getting up; `give`: sinks in after the drop.
ThighSlide thighSlide(float since, float quick, float up, float give);

} // namespace wl
