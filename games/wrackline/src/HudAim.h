#pragma once
// Where the eyes are: the aim of each gun, what a shot did, who hunts you unseen and from where you were hurt, and what
// your hands are busy with.
#include "Hud.h"
#include "HudInk.h"

namespace wl {

class HudAim {
public:
    void start(const HudState& s);
    void update(const HudState& s, float dt);
    void mark(Mark k);
    void hurt(float angle, float damage, VestTook vest);
    void turned(float by); // you turned to the right by this, radians: where you were hurt from stays where it is
    void draw(HudInk& ink) const;

private:
    struct Shown { // the last thing a shot did
        Mark mark = Mark::None;
        float age = 10.0f;
    };
    struct Hurt {
        float angle, damage, age = 0.0f;
        VestTook vest = kVestNone;
        int room = 0; // so many sizes smaller: another one is next to it
    };
    // A machine that hunts you. Only while you can't see it does it matter here: one that you see says enough itself.
    struct Hunter {
        HudState::Watcher w;
        float angle = 0.0f;
        float unseen = 0.0f;                  // seconds, up to kUnseen; it loses them when you see it
        float soon = 0.0f;                    // seconds it still counts as one that is about to fire
        bool hidden = false;                  // long enough to be told of it
        bool there = true;
    };
    // A piece of the quiet ring about the aim: that way. Where another machine takes over it glides on.
    struct Side {
        float angle, shown = 0.0f, fires = 0.0f; // fires: 1 while the machine there is about to
        int id = -1;
        bool there = true;
    };
    void watch(float dt);
    void aim(HudInk& ink, vec2 middle) const;
    void beside(HudInk& ink, vec2 middle, float out) const; // few rounds left, the range
    void target(HudInk& ink, vec2 middle) const;            // the machine you aim at
    void lineGun(HudInk& ink, vec2 middle) const;
    void busy(HudInk& ink, vec2 middle) const;   // reloading or changing guns
    void did(HudInk& ink, vec2 middle) const;
    void hurts(HudInk& ink, vec2 middle) const;
    void sides(HudInk& ink, vec2 middle) const;
    void tending(HudInk& ink, vec2 middle) const;
    void doing(HudInk& ink) const;
    void edges(HudInk& ink) const;

    HudState m;
    HudState::Target m_target;                 // it stays for a moment when the aim slips off
    float m_targetOn = 0.0f, m_targetOff = 10.0f, m_targetShown = 0.0f; // seconds on it, off it; opacity
    float m_busy = 0.0f, m_busyShare = 1.0f;   // the ring of a reload or a change of guns: opacity, how far
    struct Words {
        std::string text;
        float shown = 0.0f;
    } m_line, m_doing;                         // what the line gun would do, what your hands could
    float m_works = 0.0f;                      // the line would hold there
    float m_weakFor = 10.0f, m_sign = 0.0f;    // seconds since a shot would have hit the weak point; its sign on the plate
    Shown m_did;
    std::vector<Hurt> m_hurts;
    std::vector<Hunter> m_hunters;
    std::vector<Side> m_sides;
    float m_spread = 20.0f, m_aimed = 0.0f, m_on = 0.0f, m_weak = 0.0f, m_blocked = 0.0f, m_there = 0.0f; // eased, 0 to 1 but for the first, pixels
    float m_metres = -1.0f, m_empty = 0.0f, m_low = 10.0f, m_tended = 0.0f; // seconds: empty for, low since
    float m_flash = 0.0f, m_near = 0.0f, m_nearAge = 0.0f; // the edge: health just lost; near death, and since when
};

} // namespace wl
