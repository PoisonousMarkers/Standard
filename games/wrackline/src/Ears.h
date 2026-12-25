#pragma once
// What your Ears tell you in a raid: a mark on the compass for a machine you hear, a closed supply container that hums, a wreck that
// still holds a core. The sounds themselves stay as they are: nothing is louder or nearer for it, and nothing is
// marked from further away than its sound carries.
// A machine that notices you loses its mark, and nothing takes its place. While one
// fights you no machine has a mark.
#include "RaidGame.h"

namespace wl {

struct HudInk;

struct HeardMark {
    enum class Kind { Machine, Case, Core } kind = Kind::Machine;
    int id = 0;               // of the robot, or its place in the list of containers
    vec3 at{0.0f};
    float distance = 0.0f;    // m
    int metres = 0;           // the same in fives, for the eye: it doesn't jump to and fro between two of them
    float shown = 0.0f;       // it comes and goes softly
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

// On the compass (HudTop): its small mark, standing on `at`, and what you know of a machine in words, from `at` on.
void drawHeard(HudInk& ink, const HeardMark& mark, vec2 at, float alpha);
float heardWidth(HudInk& ink, const HeardMark& mark, float points);
void sayHeard(HudInk& ink, const HeardMark& mark, vec2 at, float points);

} // namespace wl
