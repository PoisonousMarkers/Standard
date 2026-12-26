#pragma once
// Along the top of a raid: the compass, the time that is left, the place you stand in with the map's hazard, the ways out, the
// lost pack, what is said, and the marks that stand over things in the world.
#include "HudInk.h"
#include "RaidHud.h"

namespace wl {

// Holding the exits key: up to three usable ways out, with room for at most one that opens later.
std::vector<size_t> exitPreview(const std::vector<RaidHudState::Exit>& exits);

class HudTop {
public:
    void start(const RaidHudState& s);
    void update(const RaidHudState& s, const std::vector<size_t>& near, float dt); // near: the ways out that show
    void draw(HudInk& ink, const RaidSays& says) const;
    size_t waysShown() const;

private:
    using Exit = RaidHudState::Exit;
    using Spot = RaidHudState::Spot;
    void compass(HudInk& ink, float half) const;
    void clock(HudInk& ink, float half) const;
    void place(HudInk& ink, float half) const;
    float ways(HudInk& ink, float top) const;
    float lostPack(HudInk& ink, float y) const;
    float news(HudInk& ink, float y) const;
    float task(HudInk& ink, float y) const;
    bool lowHere() const;                    // of the two plates that can turn pale here only one does, and none beside a low health
    bool lowTime() const;
    float loudness(int part, bool words = false) const; // the opacity of a part, and of what is written on it
    void said(HudInk& ink, const RaidSays& says, float top) const;
    void world(HudInk& ink) const;

    struct Told {                            // what happens, as its plate comes and goes
        RaidHudState::News news;
        float shown = 0.0f, on = 0.0f;       // 0 to 1; seconds since it began
        bool now = true;
    };
    std::vector<Told> m_told;
    RaidHudState m;
    std::vector<size_t> m_near;
    std::string m_taskLine;
    float m_age = 0.0f;                      // since the raid began
    float m_all = 0.0f, m_now = 0.0f;        // 0 to 1: preview held; one is on its way or here
    float m_hurry = 0.0f, m_soon = 0.0f;     // seconds since it is time to go, since you can't stay here
    // In a fight all but the compass, the time and what is urgent steps back, and comes again a while after it. A part that has
    // something new to say comes forward for that long.
    enum Part { Clock, Place, Ways, Parts };
    float m_fight = 0.0f, m_aims = 0.0f;     // seconds it still goes on; seconds you have been aiming
    float m_new[Parts] = {}, m_loud[Parts] = {1.0f, 1.0f, 1.0f}; // seconds left; 0 to 1
    std::string m_phase, m_place;            // that were told
    float m_placeAge = 0.0f;                 // seconds you have been in another
    float m_page = 0.0f;                     // 0 to 1: the pack's page is open
    HeardMark m_heard;                       // the machine you hear that you look towards: its name stands beside the clock
    float m_heardShown = 0.0f;
    mutable float m_foot[2] = {};            // where the plates on the left and on the right ended when they were drawn last
    float m_pack = 0.0f, m_taskAge = 100.0f, m_done = 0.0f;
};

} // namespace wl
