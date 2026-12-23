#pragma once
// An item as a thing in the world: its own model, or a box of its kind's colour where there is none yet.
#include "Pack.h"

namespace wl {

struct Art;
// Puts it there, about its middle, as children of a new entity without a body. `half`: how far it reaches from there.
// Without `art.cube` nothing is seen.
Entity drawItem(World& world, const Art& art, const LootData& data, const Stack& s, const Transform& at, vec3& half);

} // namespace wl
