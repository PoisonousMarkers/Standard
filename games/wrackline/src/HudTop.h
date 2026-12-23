#pragma once
// Along the top of a raid: the compass, the tide with the time that is left, the place you stand in, the ways out, the
// lost pack, what is said, and the marks that stand over things in the world.
#include "HudInk.h"
#include "RaidHud.h"

namespace wl {

class HudTop {
public:
    void start(const RaidHudState& s);
    void update(const RaidHudState& s, const std::vector<size_t>& near, float dt); // near: the ways out that show
    void draw(HudInk& ink, const RaidSays& says) const;

private:
    using Exit = RaidHudState::Exit;
    using Spot = RaidHudState::Spot;
    void compass(HudInk& ink) const;
    void tide(HudInk& ink) const;
    float place(HudInk& ink) const;          // these three: the height of their lower edge
    float ways(HudInk& ink) const;
    float lostPack(HudInk& ink, float y) const;
    void task(HudInk& ink, float y) const;
    void said(HudInk& ink, const RaidSays& says) const;
    void world(HudInk& ink) const;

    RaidHudState m;
    std::vector<size_t> m_near;
    std::string m_taskLine;
    float m_age = 0.0f;                      // since the raid began
    float m_all = 0.0f, m_now = 0.0f;        // 0 to 1: every way out shows; one is on its way or here
    float m_hurry = 0.0f, m_soon = 0.0f;     // seconds since the last water began, since it floods here soon
    float m_pack = 0.0f, m_taskAge = 100.0f, m_done = 0.0f;
    float m_water = 0.0f, m_ground = 0.0f;   // as they are shown, m
};

} // namespace wl
