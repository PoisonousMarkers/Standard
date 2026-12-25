#pragma once
// Mobility, Tech and Combat: what each of their steps gives, what earns them, and how far you are. All numbers come from
// assets/data/skills.json. No screen and no raid in here: SkillWork counts what you did in a raid, RaidGame puts the
// gains to use, SkillScreen shows them.
// The three and their eight steps are decided; what each step is, its number and what earns it is a proposal of
// 24 December 2026 that nobody has played or confirmed.
#include "Home.h"
#include "Tuning.h"
#include <map>

namespace wl {

enum class Skill { Mobility, Tech, Combat, Count };
inline constexpr size_t kSkills = static_cast<size_t>(Skill::Count);
inline constexpr int kSkillSteps = 8;
const char* skillKey(Skill s); // "mobility", as in the file and in a save

// What the steps change. As it is here nothing is changed. Every gain is a number: a switch is 0 or 1.
struct SkillEffects {
    // Mobility, times
    float sprintCost = 1.0f, jogHeard = 1.0f, climbTime = 1.0f, climbCost = 1.0f, climbHeard = 1.0f, swimSpeed = 1.0f, wadeHeard = 1.0f, swimHeard = 1.0f;
    // Tech: times, m, and what the mark of a machine you hear says
    float openHeard = 1.0f, openTime = 1.0f, searchTime = 1.0f, bellTime = 1.0f, fogTime = 1.0f;
    float hearsMachines = 0.0f, hearsCases = 0.0f, hearsCores = 0.0f;
    float tellsWeight = 0.0f, tellsName = 0.0f, tellsWay = 0.0f;
    // Combat, times. It changes how fast you are at a gun and how steady, never what a hit does
    float reloadTime = 1.0f, gunUpTime = 1.0f, aimTime = 1.0f, swapTime = 1.0f, moveSpread = 1.0f, settleTime = 1.0f, bandageTime = 1.0f;
    float magazineCounts = 0.0f, bandageAtJog = 0.0f;
    friend bool operator==(const SkillEffects&, const SkillEffects&) = default;

    void on(Tuning& t) const; // what of it is a number of the body and the guns
};
struct SkillGain { // one of those numbers
    const char* key;  // in the file
    Skill skill;
    float SkillEffects::*value;
    enum class Kind { Less, More, Metres, Switch } kind; // which way is better, and how it is meant
};
const std::vector<SkillGain>& skillGains();

// What you do in a raid that counts. The first five are for Mobility, the next four for Tech, the rest for Combat.
enum class Deed { Site, Climb, Swim, Shaken, Past, Search, Quiet, Heard, Gadget, Down, Part, Reload, Bandage, Count };
inline constexpr size_t kDeeds = static_cast<size_t>(Deed::Count);
using Deeds = std::array<int, kDeeds>; // how often each was done
const char* deedKey(Deed d);
Skill skillOf(Deed d);

struct SkillRules {
    int stepsInRaid = 1;    // of one skill
    float gotOut = 1.25f;   // times the points
    float near = 40.0f, swim = 10.0f; // m
    struct Worth { float points = 0.0f; int most = 0; };
    std::array<Worth, kDeeds> deeds{};
    std::array<float, 6> carries{70.0f, 28.0f, 45.0f, 60.0f, 90.0f, 250.0f}; // m, by machine: see soundCarries
};
struct SkillData {
    struct Step {
        std::string name;
        std::string does;  // in a few words
        std::string fresh; // something you couldn't do before; empty: only better numbers
        std::vector<std::pair<size_t, float>> gives; // place in skillGains(), value
    };
    struct Line {
        std::string name, about;
        std::vector<Step> steps;
    };
    std::array<Line, kSkills> lines;
    std::array<float, kSkillSteps> needs{}; // points from one step to the next
    SkillRules rules;

    bool ready() const { return !lines[0].steps.empty(); }
    const Line& line(Skill s) const { return lines[static_cast<size_t>(s)]; }
    const Step& step(Skill s, int number) const { return line(s).steps[static_cast<size_t>(number - 1)]; } // 1 to 8
    bool load(std::string* error = nullptr); // from the assets
};
// With any mistake in it `out` stays as it was and `error` says what is wrong and where.
bool parseSkills(SkillData& out, const std::string& text, std::string* error = nullptr);

std::string deedText(const SkillRules& r, Deed d); // "Climb a high wall near a machine"

// What a raid brought one skill.
struct SkillReport {
    bool any = false; // there was a raid to tell about
    bool out = true;  // you got out of it
    Deeds done{};     // only those that counted
    struct Line {
        float points = 0.0f;
        int before = 0, after = 0; // steps
        bool held = false;         // there was more than one step in it, and one is the most. The points stay
    };
    std::array<Line, kSkills> lines{};
    const Line& line(Skill s) const { return lines[static_cast<size_t>(s)]; }
};

class Skills {
public:
    explicit Skills(const SkillData& data) : m_data(data) {}
    const SkillData& data() const { return m_data; }

    int step(Skill s) const { return at(s).step; }        // 0 to 8
    float points(Skill s) const { return at(s).points; }  // since the last one
    float needed(Skill s) const;                          // from the last to the next; 0: there is none
    float share(Skill s) const;                           // of the way there; 1 at the top
    SkillEffects effects() const;
    SkillEffects effects(Skill s, int step) const;        // with that skill at another step
    const SkillReport& last() const { return m_last; }    // the last raid

    const SkillReport& earn(const Deeds& deeds, bool out); // a raid has ended, however it did
    void set(Skill s, int step, float points = 0.0f);      // to try things
    void reset() { *this = Skills(m_data); }
    Skills& operator=(const Skills& o) { return m_at = o.m_at, m_last = o.m_last, *this; } // not the data
    Skills(const Skills&) = default;

    Json save() const;
    bool load(const Json& j, std::string* error = nullptr); // null: a new game. False: it is damaged, and nothing has changed

private:
    struct At {
        int step = 0;
        float points = 0.0f;
    };
    const At& at(Skill s) const { return m_at[static_cast<size_t>(s)]; }
    const SkillData& m_data;
    std::array<At, kSkills> m_at{};
    SkillReport m_last;
};

HomeFile::Section skillSection(Skills& skills); // for the file

// One gain in words and in the game's own units: "Sprint in one breath", "10.0 s", "11.8 s".
struct GainText {
    std::string name, from, to;
    float before = 0.0f, after = 0.0f; // the same as numbers. For something the mark says, 0 or 1
};
GainText gainText(size_t gain, const SkillEffects& before, const SkillEffects& after, const Tuning& tuning, const LootRules& loot);

} // namespace wl
