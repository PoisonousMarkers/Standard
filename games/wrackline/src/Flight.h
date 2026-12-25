#pragma once
// Flying between things instead of through them, for anything that hovers. It only says which way to go: how a
// machine leans into that, and what it still can do with a motor gone, is its own business.
#include "Crew.h"

namespace sd { class PhysicsWorld; }

namespace wl {

struct FlightAsk {
    vec3 at{0.0f};
    vec3 want{0.0f};      // m/s: where it would like to go
    vec3 now{0.0f};       // m/s: how it goes
    float radius = 0.6f;  // m, with its fans and some room
    float ahead = 1.3f;   // s it looks ahead
    int id = 0;
    std::span<const Mate> crew; // the others in the air
};
// The nearest way to `want` that has nothing in it, round it, over it or, when there is no other way, slower.
vec3 fliesRound(PhysicsWorld& physics, const FlightAsk& ask);
// Away from the others in the air, as they will be in `ahead` s: m/s to add to where it wants to go.
vec3 offOthers(std::span<const Mate> crew, int id, const vec3& at, const vec3& now, float radius, float ahead);
// Out of a wall it has got into or against: how far it has to move, nothing when it is clear.
vec3 offWalls(PhysicsWorld& physics, const vec3& at, float radius);

} // namespace wl
