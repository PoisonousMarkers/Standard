#pragma once
// The rules of the player's steps: when a boot comes out of the mud, how loud that is, and what it stands on.
// Only sums, so that they can be tested without a sound.
#include "Sounds.h"

namespace wl {

class Sim;

// What a step, a landing or a bullet meets there: silt, steel or concrete. (Whether there is water, the simulation says.)
Sounds::Surface surfaceAt(const Sim& sim, const vec3& at);

namespace steps {
// When a boot comes free, as a share of the stride after the last step. At a walk the other boot is down first;
// at a run it is the same boot, late in its stride.
float liftAt(float speed);
// How much the mud holds on: all of it when it is wet through, little when water stands on it. `above`: m over the sea.
float suction(float above);
inline constexpr float kPullWalking = 0.6f, kPullRunning = 0.3f; // of the steps in mud, how many are heard to pull
float pullChance(float strength);                                // strength: of the step, as in FxEvent
inline constexpr float kRunning = 0.85f;                         // a step this strong is a runner's
// After a while of walking on, the ear knows: the steps grow softer, until you stop or turn to something else.
float worn(float seconds);
} // namespace steps

} // namespace wl
