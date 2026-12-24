#pragma once
// What your Ears tell you in a raid: a mark for a machine you hear, a closed supply container that hums, a wreck that
// still holds a core. The sounds themselves stay as they are: nothing is louder or nearer for it, and nothing is
// marked from further away than its sound carries.
// A machine that notices you loses its mark, because the display's own one for those who do takes over (Hud.h).
#include "RaidGame.h"

namespace wl {

struct HeardMark {
    enum class Kind { Machine, Case, Core } kind = Kind::Machine;
    int id = 0;               // of the robot, or its place in the list of containers
    vec3 at{0.0f};
    float distance = 0.0f;    // m
    int metres = 0;           // the same in fives, for the eye: it doesn't jump to and fro between two of them
    float shown = 0.0f;       // it comes and goes softly
    float words = 1.0f;       // the same of its name: there may be no room for that
    // Of a machine, as far as you can tell
    enum class Weight { Unknown, Light, Heavy } weight = Weight::Unknown;
    std::string name;         // "Drover"; "" when you don't know it
    int way = 0;              // 1: it comes closer, -1: it goes away; 0: neither, or you can't tell
};

class Ears {
public:
    void clear() { m_all.clear(); }
    void update(const RaidGame& game, const SkillEffects& can, const SkillRules& rules, float dt); // every frame
    const std::vector<HeardMark>& marks() const { return m_marks; } // the nearest first

private:
    struct Heard {
        HeardMark mark;
        bool now = false;
        vec3 last{0.0f};
        float closing = 0.0f; // m/s it comes nearer by its own going, smoothed
        float held = 0.0f;    // s since `way` last changed
    };
    Heard& heard(HeardMark::Kind kind, int id, const vec3& at);
    std::map<std::pair<int, int>, Heard> m_all;
    std::vector<HeardMark> m_marks;
};

// One mark, `at` in units of the screen's scale `k`; `towards`: which way on the screen what makes the sound is.
void drawHeard(UiContext& ctx, UiDrawList& list, const HeardMark& mark, vec2 at, vec2 towards, float k, float alpha);

// Draws them on the ring of those who watch you.
class EarsView {
public:
    struct State {
        const std::vector<HeardMark>* marks = nullptr;
        vec3 feet{0.0f};
        float yaw = 0.0f;
        vec2 figureFrom{0.0f}, figureTo{0.0f}; // pixels, as in HudState
        std::vector<float> watchers;           // the angles of the marks that go before these
    };
    void build(Scene& scene);
    void update(const State& s, float dt);
    void setVisible(bool visible);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
