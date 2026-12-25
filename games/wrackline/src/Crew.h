#pragma once
// What a machine knows of the others: where they stand, how big they are and what they are busy with. For keeping
// out of each other's way, for taking places round you that nobody else has, and for not firing through a friend.
// It is never about you: no machine tells another where you are.
//
// Nothing here asks what kind of machine it is, so it does for any of them: a place, a speed and a radius.
#include "core/Types.h"
#include "math/Geometry.h"
#include <functional>
#include <span>

namespace wl {
using namespace sd;

struct Mate {
    int id = 0;
    vec3 at{0.0f}, velocity{0.0f}, goal{0.0f}; // goal: where it drives, or where it stands
    float radius = 1.0f, weight = 1.0f; // m; who has to make room: the lighter one, more of it
    float height = 1.0f;                // m, for what flies over it or fires past it
    bool flies = false, dead = false;
    vec3 wants{0.0f};                   // m/s: the way it would go if nobody stood there,
    float held = 0.0f;                  // and s that somebody has
    bool fights = false;                // it is after you, from what it saw itself
    bool searches = false;
};

// How it would have to go instead of `want` (m/s, along the ground) to run into nobody within the next moments.
// `now`: how it goes at present. `open`: may it go that far that way? The same as `want` when nobody is in the way.
// `eager`, 0 to 1: it has waited, and squeezes past closer than it would like to.
vec3 keepsClear(std::span<const Mate> crew, int id, const vec3& at, float radius, float weight, const vec3& want, const vec3& now,
                const std::function<bool(const vec3& way)>& open, float eager = 0.0f);

// The one that stands in its way, or that it is about to run into; null: none.
const Mate* inTheWay(std::span<const Mate> crew, int id, const vec3& at, float radius, const vec3& way, float ahead);

// Who gives way when two of them can't get past each other: the lighter, and of two alike the one with the higher number.
bool givesWay(float weight, int id, const Mate& other);

// Is one of them in the line of fire?
bool firesThrough(std::span<const Mate> crew, int id, const vec3& from, const vec3& to);

// How little a place suits it for the others' sake, in points: one of them stands or goes there, stands on the same side
// of you, or is in the line of fire from `gun`. For what flies only the ones in the air count as near, and the other way round.
float crowded(std::span<const Mate> crew, int id, const vec3& at, const vec3& gun, const vec3& you, bool flies);

} // namespace wl
