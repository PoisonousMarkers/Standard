#include "Tuning.h" // before it: Opening.h knows vec3 from there
#include "Opening.h"

namespace wl {

// STAND-IN until the containers come with their own.
float Opening::amount(int part, float t) const {
    const Part& p = parts[static_cast<size_t>(part)];
    const float u = math::saturate((t - p.from) / std::max(p.to - p.from, 1e-4f));
    return u * u * (3.0f - 2.0f * u);
}

mat4 Opening::pose(int part, float t) const {
    if (part < 0) return mat4(1.0f);
    const Part& p = parts[static_cast<size_t>(part)];
    const float a = amount(part, t);
    mat4 m = glm::translate(mat4(1.0f), p.slide * a + p.hinge);
    if (p.angle != 0.0f) m = m * glm::mat4_cast(glm::angleAxis(p.angle * a, glm::normalize(p.axis)));
    return pose(p.on, t) * glm::translate(m, -p.hinge);
}

} // namespace wl
