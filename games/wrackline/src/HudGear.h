#pragma once
// Lower right: the gun in your hands with its magazine, the guns you carry besides, the gadgets and the line gun, the weight of the
// pack, and over them what you just picked up.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudGear {
public:
    void start(const HudState& s);
    void update(const HudState& s, float dt);
    void took(const HudFind& find); // the same thing again soon after joins the line that is there
    void draw(HudInk& ink) const;

    size_t finds() const { return m_finds.size(); }

private:
    struct Shot { // a round on its way out
        int place;
        float age = 0.0f;
    };
    struct Find {
        HudFind what;
        float age = 0.0f;  // since the last of them came in
        float came = 0.0f; // since the first
        float stays() const { return what.rare > 0 ? 4.5f : 3.0f; }
    };
    bool low() const { return m.ammo * 4 <= m.magazine; }
    int inRow() const; // rounds, as the row shows them
    void card(HudInk& ink, vec2 at) const;
    void rounds(HudInk& ink, vec2 at, vec2 extent) const;
    void strip(HudInk& ink, vec2 at, const HudState::Carried& gun) const;
    struct Tool {
        const char* item;
        std::string key, count = "";
        bool none = false, hand = false; // you have none; it is in your hands
        float next = 0.0f, bump = 0.0f, ready = 1.0f; // it comes next; one just left the hand; how far it is ready again
    };
    void tile(HudInk& ink, vec2 at, const Tool& t) const;
    void tiles(HudInk& ink, vec2 at) const;
    void line(HudInk& ink, vec2 at) const;
    void load(HudInk& ink, vec2 at) const;
    void list(HudInk& ink, vec2 foot) const;

    HudState m;
    std::vector<Shot> m_shots;
    std::vector<Find> m_finds;               // the oldest first
    std::array<float, kGadgetCount> m_used{}; // seconds since one left the hand
    float m_swapped = 100.0f, m_filled = 100.0f, m_lowFor = 100.0f, m_emptyFor = 100.0f, m_chosen = 100.0f; // seconds since
    float m_load = 0.0f, m_loadWas = 0.0f;   // kg: as it is drawn; before the last changes
    float m_loadFor = 100.0f, m_loadShown = 0.0f, m_open = 0.0f; // seconds since it changed; opacity; the pack's page is open
    float m_away = 0.0f;                     // 1: something else than the gun is in your hands
};

} // namespace wl
