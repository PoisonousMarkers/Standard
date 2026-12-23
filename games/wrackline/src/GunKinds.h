#pragma once
// What a gun is held, reloaded, heard and seen like. Three guns have a model and sounds of their own; each of the
// others borrows from the nearest of them until it has its own.
#include "Tuning.h"

namespace wl {

struct GunKind {
    int like;             // kHalyard: held as a rifle; kScupper: as a shotgun; kBodkin: as a pistol
    float length = 1.0f;  // PLACEHOLDER: the borrowed model is this much longer. A model of its own is drawn as it is
    bool walkOnly = false; // too heavy to do more than walk while it is out
};

inline constexpr std::array<GunKind, kWeaponCount> kGunKinds{{
    {kHalyard},              // Halyard
    {kScupper},              // Scupper
    {kBodkin},               // Bodkin
    {kHalyard, 1.10f},       // Gaff
    {kBodkin, 1.25f},        // Sprat
    {kBodkin, 1.15f},        // Fid
    {kHalyard, 1.30f},       // Longshore
    {kScupper, 1.05f},       // Windlass
    {kHalyard, 1.20f, true}, // Donkey
    {kHalyard, 1.15f},       // Keelson
    {kScupper, 1.20f},       // Bollard
    {kBodkin, 1.20f},        // Kedge
}};

// Anything that is no gun is itself, so this can be asked of any event's value.
constexpr int gunLike(int gun) { return gun >= 0 && gun < kWeaponCount ? kGunKinds[static_cast<size_t>(gun)].like : gun; }
constexpr bool isPistol(int gun) { return gunLike(gun) == kBodkin; }

} // namespace wl
