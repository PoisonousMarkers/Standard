#pragma once
// What the marks and the beam of the big machines are painted with, shared by RocketView and GantryView.
#include "Yard.h"

namespace wl {

inline const vec3 kThreat = color::hex(0xff1a0c), kThreatHot = color::hex(0xffd2b4);

// Flat on the ground and seen from both sides, one metre from the middle to where the painted edge is.
MeshData threatDecal();
// A disc one metre in radius that looks down, with the whole of a picture on it.
MeshData threatMouth(int sides);
// One metre tall and wide, upright: three crossed sheets, so there is something to see from every side.
// up: how much of the picture's height goes on it; from: where in the picture it begins, so that a row of these runs.
MeshData threatSheets(float up, float from);
// One metre across, round the middle: a sheet square to Z, or all three of them, for a burst seen from anywhere.
MeshData threatStar(bool everyWay);
// Shines by itself, and lets the ground through where the picture does.
Material threatPaint(const TextureRef& picture, const vec3& colour, float power);

} // namespace wl
