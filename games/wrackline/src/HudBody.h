#pragma once
// Lower left: the shell with your health and your breath, the plates of your vest, what mends you, and how far
// your noise carries.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudBody {
public:
    void start(const HudState& s); // a raid begins, or you are back on your feet: the cells light up
    void update(const HudState& s, float dt);
    void hurt(float damage, VestTook vest);
    void draw(HudInk& ink) const;

private:
    void gauge(HudInk& ink, vec2 centre) const;
    void vest(HudInk& ink, vec2 at, float wide) const;
    void aid(HudInk& ink, vec2 at, const char* item, int left, bool helps, const std::string& key, bool inHand) const;
    void noise(HudInk& ink, vec2 at) const;
    int vestPlates() const;

    HudState m;
    float m_age = 0.0f;         // since start()
    float m_health = 100.0f;    // as the track says it
    float m_ghost = 100.0f;     // to where the track is hatched: what you just lost
    float m_ghostWaits = 0.0f;  // seconds until it runs off
    float m_low = 0.0f;         // how red the number and the track are
    bool m_isLow = false;
    float m_critical = 0.0f, m_beat = 0.0f; // how strongly it beats, and where in the beat it is, 0 to 1
    float m_vest = 0.0f, m_vestGhost = 0.0f, m_vestWaits = 0.0f;
    float m_knock = 0.0f, m_vestKnock = 0.0f; // 1 at a hit, then falling
    std::array<float, 8> m_gone{}; // seconds since each plate broke; below 0: it is there
    std::array<float, 8> m_had{};  // the share it still had when it broke
    float m_breath = 0.0f;      // opacity of its track
    float m_noise = 0.0f, m_noiseSeen = 0.0f, m_noiseStill = 10.0f;
};

} // namespace wl
