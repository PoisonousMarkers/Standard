#pragma once
// The body in a reload, as key poses: where the gun is held for each step of it, and what hips, chest,
// shoulders, elbows and head do there. The hips set off first, then chest and gun, the hands last; the hard
// knocks, and where the free hand goes, are in Reload.h. Only for the fluid way to move.
#include "Reload.h"

namespace wl {

// All for a gun at the right shoulder.
struct ReloadBody {
    vec3 at{0.0f}, turn{0.0f};  // of the gun, seen from the middle of the shoulders: its shoulder end; radians yaw to the left, pitch up, roll to the left
    vec3 hips{0.0f};            // metres they go to the free hand's side, ahead, up
    vec3 chest{0.0f};           // radians it bends forward, turns to the gun's side, tips to the free hand's side
    vec3 head{0.0f};            // radians it looks down, to the free hand's side, leans to that side
    vec3 grip{0.3f, -1.0f, 0.3f}, free{0.4f, -1.0f, 0.3f}; // which way the elbows point: outward, up, back
    vec3 shoulders{0.0f};       // radians the one with the gun goes up, the free one up, the free one ahead
    static const std::array<vec3 ReloadBody::*, 8> kParts;
};
inline constexpr std::array<vec3 ReloadBody::*, 8> ReloadBody::kParts{&ReloadBody::at, &ReloadBody::turn, &ReloadBody::hips, &ReloadBody::chest, &ReloadBody::head, &ReloadBody::grip, &ReloadBody::free, &ReloadBody::shoulders};
ReloadBody reloadBody(const ReloadView& v, int weapon);

} // namespace wl
