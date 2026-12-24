#pragma once
// Your three skills in High Staithe, as a page of HomeScreen: their eight steps side by side, and on the right what
// the chosen step changes, in the game's own numbers, how far it is, and what brings you there. There is nothing to
// buy or choose here: what you do in raids earns the steps (Skills.h).
// Mouse, arrow keys and a gamepad all work.
#include "Skills.h"

namespace wl {

class SkillScreen {
public:
    // Fills `parent`. All of them must outlive the screen.
    void build(Scene& scene, const Skills& skills, const Tuning& tuning, const LootData& items, UiNode& parent);
    void show(bool shown);
    void update(); // every frame while it is shown
    void choose(Skill skill, int step); // 1 to 8
    Skill skill() const;
    int step() const;

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
