#include "Smoke.h"

namespace wl {

float Cloud::radius() const { return full; }
void Smoke::add(const vec3&, float, float, float) {}
void Smoke::step(float) {}
float Smoke::through(const vec3&, const vec3&) const { return 0.0f; }

} // namespace wl
