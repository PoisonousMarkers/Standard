#pragma once
// Counts in a raid what makes you better at something (Deed, in Skills.h). It only looks: at your body, your hands,
// the machines and what is open. Most deeds are bound to a place, a machine or a container and count
// once for each; gadgets, reloads and bandages need a machine about. Only so many count in a raid.
#include "Skills.h"

namespace wl {

class RaidGame;
enum class RobotKind;

float soundCarries(const SkillRules& r, RobotKind k); // m; 0: it makes none
bool heavyMachine(RobotKind k);

class SkillWork {
public:
    void start(const SkillRules& rules); // a raid begins
    void step(const RaidGame& game, float dt);
    const Deeds& deeds() const { return m_done; }

    Json save() const;
    bool load(const Json& j); // false: it is damaged, and nothing has changed

private:
    int& count(Deed d) { return m_done[static_cast<size_t>(d)]; }
    bool firstAt(std::vector<vec3>& places, const vec3& at, float apart); // none of them is near; then it is one more

    SkillRules m_rules;
    Deeds m_done{};
    std::vector<std::string> m_sites; // reached, and the one you set out from
    std::vector<vec3> m_climbs, m_swims;
    std::vector<int> m_searched, m_opened; // containers and wrecks, by their place in the list; opened: those seen open
    enum Known { kHeard = 1, kNoticed = 2, kPast = 4, kHunted = 8, kShaken = 16, kHit = 32, kDown = 64, kBroke = 128 };
    std::map<int, int> m_known;       // of a machine, by its id
    // Since the last step only: a raid that is resumed begins with nothing in the hands.
    bool m_climbing = false, m_reloading = false, m_bandaging = false;
    int m_gun = 0, m_ammo = 0;
    float m_bandage = 0.0f;
    int m_gadget = 0; // the last one that was thrown or placed: their numbers begin anew with a raid that is resumed
    float m_swum = 0.0f;
    vec3 m_feet{0.0f};
    bool m_moved = false; // m_feet is known
    bool m_began = false; // this raid has had a step, before it was saved too
};

} // namespace wl
