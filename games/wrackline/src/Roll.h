#pragma once
// A roll as a row of poses with a smooth curve through them: the last stride dips into it, over the
// right shoulder and across the back to the left hip, on to the right foot and off into the next stride.
// It starts and ends inside the steps: they carry the legs until they leave the ground, and again from
// the moment the right boot is down. Only for the drawn figure in the fluid way to move.
#include "Tuning.h"
#include <array>

namespace wl {

inline constexpr float kRollOver = 1.50f;    // the way out of it runs on into the steps, up to here; 1 is where the game's roll ends

struct RollPose {
    float weight = 0.0f;     // 0..1: how much of the figure it has
    float over = 0.0f;       // radians the hips have turned forward
    float curl = 0.0f;       // radians the chest is further round than the hips
    float tilt = 0.0f, lead = 0.0f; // radians it lies over to the left, and the right shoulder goes ahead
    float nod = 0.0f;        // radians the chin is in
    float sees = 1.0f;       // 0..1: the head keeps its look
    float hips = 1.0f;       // metres over the ground, where nothing lies on it
    float ahead = 0.0f;      // metres they are ahead of the body
    float legs = 0.0f;       // 0..1: how much of the legs it has, against the steps
    float through = 0.0f;    // the same for the one that makes the first step out of it: it stays folded until it is past the other
    std::array<vec3, 2> leg{}; // left, right: radians the thigh is up in front of the hips, the knee is bent, the toes are pointed
    bool steps = true;       // a boot is on the ground
    float shorter = 1.0f;    // times the length of the steps: the first ones out of it are quick
    float gun = 0.0f;        // 0..1: how close the guns are held
    float reach = 0.0f;      // 0..1: the free hand goes to the ground
};
// `q` is its progress, on past 1 for the way out.
RollPose rollPose(float q, bool backwards);

} // namespace wl
