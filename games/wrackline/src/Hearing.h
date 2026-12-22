#pragma once
// The one place every sound goes through on its way to the machines: how far it carries, who minds
// it, and the rules from board 03 of the design on top of the robots' own senses:
//   Distract - the nearest machine leaves its route for a broken thing;
//   Escalate - a shot brings a Drover or a Lark, a long fight a Bulwark;
//   a decoy bell - machines go to it before they go to you.
// Without setRules(true) it only passes the player's own noise on, as the Stage 03 test always did.
#include "Robots.h"

namespace wl {

class Hearing {
public:
    using Robots = std::vector<std::unique_ptr<Robot>>;
    explicit Hearing(const HearingTuning& tuning) : m_t(&tuning) {}
    void setRules(bool on) { m_rules = on; }
    bool rules() const { return m_rules; }
    void clear();

    // --- Making noise ---
    float distance(Sound kind) const; // metres, from the tuning; 0 for Body and Gunfire
    float length(Sound kind) const;   // seconds, 0 for what is over at once
    void make(Sound kind, const vec3& at) { make(kind, at, distance(kind)); }
    void make(Sound kind, const vec3& at, float metres);
    // One that goes on: heard in every step until its time is over or stop(). `seconds` below 0: length(kind).
    int start(Sound kind, const vec3& at, float seconds = -1.0f);
    void stop(int id);
    bool sounding(int id) const;
    // A cable cut, a crate tipped: draws the nearest machine that is not after you already.
    void broke(const vec3& at);

    // --- Hearing it ---
    // Once a step, before the robots' own: what was made since the last one is heard now.
    // `awake`: which robots take part (the test yard lets only the ones around you).
    void step(RobotContext& c, const Robots& robots, const std::function<bool(const Robot&)>& awake, float dt);
    // What this one gets to hear this step, for RobotContext::noises.
    std::vector<Noise> heardBy(const Robot& r) const;
    float loudest() const; // metres: your own sounds this step, for the screen

    // --- Escalate ---
    float fightTime() const { return m_fight; } // seconds from the first shot of this fight to the last
    bool longFight() const { return m_long; }

    // For the screen and for tests.
    struct Source { int id = 0; Sound kind = Sound::Winch; vec3 at{0.0f}; float left = 0.0f; };
    const std::vector<Source>& sources() const { return m_sources; }
    struct Errand { int robot = 0; vec3 at{0.0f}; float time = 0.0f; };
    const std::vector<Errand>& errands() const { return m_errands; }

private:
    const HearingTuning* m_t;
    bool m_rules = false;
    std::vector<Noise> m_next, m_now;
    std::vector<Source> m_sources;
    std::vector<vec3> m_broken; // nobody has been sent yet
    std::vector<Errand> m_errands;
    int m_nextId = 1;
    float m_fight = 0.0f, m_sinceShot = 1.0e9f;
    bool m_long = false;
    int m_sent = 0;             // heavy ones, in this fight
    std::vector<int> m_brought; // by the shots of this step, when only the nearest come
};

} // namespace wl
