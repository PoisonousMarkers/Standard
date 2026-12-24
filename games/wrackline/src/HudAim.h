#pragma once
// Where the eyes are: the aim of each gun, what a shot did, who has noticed you and from where you were hurt, and what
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
    // A machine that has something to do with you, from the moment it does until its mark is gone.
    struct Watched {
        HudState::Watcher w;
        float angle = 0.0f, place = 0.0f;  // where it is, and where on the ring its mark lies: clear of your figure
        float shown = 0.0f, notice = 0.0f; // opacity; the fill
        float state = 10.0f;               // seconds since its mood or its warning changed
        float seen = 0.0f, quiet = 0.0f;   // 1: you see it yourself, so its mark goes to it; and only its lights stay
        vec2 at{0.0f};                     // units: where it is seen
        float lift = 0.0f;                 // over the mark of one that is seen next to it
        int more = 1;                      // how many this mark stands for
        bool there = true;
    };
    void watch(float dt);
    float freePlace(float angle, float k, vec2 middle, float high) const; // on the ring: clear of your figure and of the use key's card
    static vec2 over(const Watched& o, vec2 size, vec2 boxFrom, vec2 boxTo); // units; the box: your figure, which it keeps off // where the mark of one that you see stands
    void aim(HudInk& ink, vec2 middle) const;
    void beside(HudInk& ink, vec2 middle, float out) const; // few rounds left, the range
    void target(HudInk& ink, vec2 middle) const;            // the machine you aim at
    void lineGun(HudInk& ink, vec2 middle) const;
    void busy(HudInk& ink, vec2 middle) const;   // reloading or changing guns
    void did(HudInk& ink, vec2 middle) const;
    void hurts(HudInk& ink, vec2 middle) const;
    void watchers(HudInk& ink, vec2 middle) const;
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
    std::vector<Watched> m_watched;
    float m_spread = 20.0f, m_aimed = 0.0f, m_on = 0.0f, m_weak = 0.0f, m_blocked = 0.0f, m_there = 0.0f; // eased, 0 to 1 but for the first, pixels
    float m_metres = -1.0f, m_empty = 0.0f, m_low = 10.0f, m_tended = 0.0f; // seconds: empty for, low since
    float m_flash = 0.0f, m_near = 0.0f, m_nearAge = 0.0f; // the edge: health just lost; near death, and since when
};

} // namespace wl
