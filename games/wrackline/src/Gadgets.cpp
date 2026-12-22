#include "Gadgets.h"

namespace wl {

const char* gadgetName(Gadget) { return ""; }
void Gadgets::reset() {}
std::vector<GadgetEvent> Gadgets::step(const GadgetInput&, const Hands&, const std::function<float(const vec3&)>&, float) { return {}; }
bool Gadgets::give(Gadget, int) { return false; }
std::vector<vec3> Gadgets::path(const Hands&, const std::function<float(const vec3&)>&) const { return {}; }
Gadgets::Spot Gadgets::spot(const Hands&) const { return {}; }

} // namespace wl
