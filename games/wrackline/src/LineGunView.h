#pragma once
// How the line gun, its hook, the lines and the trolley you hang from look: line_gun, line_hook, line_anchor and
// line_trolley in Props (tools/guns/export_line_gun.py). Without the files there is only the line.
#include "Arms.h"
#include "PlayerModel.h"

namespace wl {

// In the space of its file, as the guns are: the front is -Z and the hand at the trigger where it is on every long gun.
// Its mouth, where the point of a hook that is loaded stands; the rollers the line leaves from; the middle of the drum.
inline constexpr vec3 kLineGunPoint{0.0f, 0.052f, -0.520f}, kLineGunTip{0.0f, -0.006f, -0.450f}, kLineGunDrum{0.0f, -0.052f, -0.090f};
inline constexpr float kTrolleyBar = -0.092f; // m from the line to the bar you hang from

class LineGunView {
public:
    void build(World& world, const Art& art);
    void update(const Sim& sim, const PlayerModel& player, float alpha, float dt); // every drawn frame, after the player

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
