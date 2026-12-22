#pragma once
// How long a gun takes to kill each robot, worked out with the game's own GunRack and Body, for
// balancing gun mods. Two ways: as the design's table does it, and aimed from a distance.
#include "GunMods.h"
#include <string>
#include <vector>

namespace wl {

// Something to shoot at, as a disc as large as the face a shooter sees. Assumptions, estimated
// by hand from the hit boxes in Drover, Lark, Picker and Bulwark.cpp; nothing keeps the two in step.
struct KillTarget {
    std::string name;
    float core = 0.0f, plate = 0.0f; // health; without a plate the shot goes to the core
    bool weak = false;               // the spot aimed at is a weak point
    float radius = 0.2f;             // m, of the spot aimed at
    float around = 0.0f;             // m, of the bare body round it that takes what misses the spot; 0: a miss is a miss
};
enum KillTargetId { kDroverFront, kDroverRadiator, kLarkBody, kPickerBody, kBulwarkFront, kBulwarkRadiator, kKillTargetCount };
std::vector<KillTarget> killTargets(const RobotTuning& r); // in the order of KillTargetId

struct KillTime {
    int shots = 0;
    float seconds = 0.0f;
    bool killed = false; // false: not within kKillTimeCap
};
inline constexpr float kKillTimeCap = 60.0f;
inline constexpr std::array<float, 4> kKillDistances{10.0f, 25.0f, 50.0f, 80.0f}; // m

// The design's table: 5 m away, trigger held, every pellet hits. Seconds from the first shot to the last.
KillTime tableKill(const Tuning& t, int gun, const GunNumbers& n, const KillTarget& target);
// Standing still and aiming. Each bullet does its damage times its chance to hit, by the game's
// spread. Fires at whichever pace is quickest, from all out to waiting for the spread to settle.
// Seconds from raising the gun to the last bullet's arrival, reloads included. Leaves out recoil,
// bullet drop, targets that move and mistakes. The gun is only reloaded when it is empty, so
// someone who reloads at a good moment can be a little quicker.
KillTime aimedKill(const Tuning& t, int gun, const GunNumbers& n, const KillTarget& target, float metres);

// Of one bullet with this spread, on a disc aimed at its middle.
float hitChance(float radius, float degrees, float metres);

// Every way to fit one gun, the standard one first.
struct GunBuild {
    std::vector<const GunMod*> mods; // into the catalog of the loadout
    GunNumbers numbers;
    std::string name() const; // "Long barrel + Open sight", "Standard"
};
std::vector<GunBuild> gunBuilds(const Tuning& t, const GunModCatalog& catalog, int gun);

// a is no worse than b in every number the player can read and better in at least one. Two guns
// with a different aimed view are never compared: that is a matter of taste.
bool dominates(const GunNumbers& a, const GunNumbers& b);

} // namespace wl
