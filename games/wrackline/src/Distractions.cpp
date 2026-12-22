#include "Distractions.h"

namespace wl {

void Distractions::build(World&, const Art&, std::vector<Spot>) {}
void Distractions::reset() {}
std::optional<Distractions::Broken> Distractions::shot(Entity, const vec3&) { return {}; }
std::optional<Distractions::Broken> Distractions::use(const vec3&, const vec3&) { return {}; }
std::optional<BreakKind> Distractions::inReach(const vec3&, const vec3&) const { return {}; }

} // namespace wl
