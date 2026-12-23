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
    static vec2 over(const Watched& o, vec2 size); // where the mark of one that you see stands
    void aim(HudInk& ink, vec2 middle) const;
    void beside(HudInk& ink, vec2 middle, float out) const; // the magazine, the range
    void busy(HudInk& ink, vec2 middle, float out) const;   // reloading or changing guns
    void did(HudInk& ink, vec2 middle) const;
    void hurts(HudInk& ink, vec2 middle) const;
    void watchers(HudInk& ink, vec2 middle) const;
    void tending(HudInk& ink, vec2 middle) const;
    void doing(HudInk& ink) const;
    void edges(HudInk& ink) const;

    HudState m;
    Shown m_did;
    std::vector<Hurt> m_hurts;
    std::vector<Watched> m_watched;
    float m_spread = 20.0f, m_aimed = 0.0f, m_on = 0.0f, m_weak = 0.0f, m_blocked = 0.0f, m_there = 0.0f; // eased, 0 to 1 but for the first, pixels
    float m_metres = -1.0f, m_empty = 0.0f, m_low = 10.0f, m_done = 10.0f, m_tended = 0.0f; // seconds: empty for, low since, reloaded since
    float m_flash = 0.0f, m_near = 0.0f, m_nearAge = 0.0f; // the edge: health just lost; near death, and since when
    float m_shot = 10.0f;  // seconds since the last round went
    int m_ammo = 0;
};

} // namespace wl
