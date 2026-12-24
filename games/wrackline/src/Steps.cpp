#include "Steps.h"
#include "Marks.h"
#include "Sim.h"

namespace wl {

Sounds::Surface surfaceAt(const Sim& sim, const vec3& at) {
    if (groundAt(sim, at) == Ground::Silt) return Sounds::Silt;
    const Field* field = sim.field();
    return field && field->steel && field->steel(at) ? Sounds::Metal : Sounds::Concrete;
}

namespace steps {

float liftAt(float speed) { return math::lerp(0.22f, 0.8f, glm::smoothstep(3.0f, 6.0f, speed)); }

float suction(float above) { return math::lerp(0.35f, 1.0f, math::saturate(above / 0.4f)); }

float pullChance(float strength) { return strength >= kRunning ? kPullRunning : kPullWalking; }

// Whole for 8 s, then down to two thirds (-3.5 dB) over 10 s.
float worn(float seconds) { return math::lerp(1.0f, 0.67f, math::saturate((seconds - 8.0f) / 10.0f)); }

} // namespace steps
} // namespace wl
