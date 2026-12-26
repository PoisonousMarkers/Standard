#pragma once
// The numbers of a raid: its clock, the four ways out, going down, the free kit and the three
// difficulty settings. They are in assets/data/raid.json; the defaults here are the same, from
// boards 02 and 09 of the design document, and a test keeps the two equal. The few the document
// does not give are marked "placeholder".
#include "Tuning.h"
#include <vector>

namespace wl {

// Seconds of a raid on Fair Tide. The other settings stretch or squeeze the clock (see timesFor);
// what is a wait or a distance stays as it is.
struct RaidTimes {
    // The clock
    float length = 1500.0f;                  // the sea takes what you carry
    float slackFrom = 240.0f, floodFrom = 780.0f, lastWaterFrom = 1200.0f;
    float lastHorn = 1440.0f;                // the Barrage horn sounds here and where the two last phases begin
    // Skips
    float skipFrom = 240.0f, skipTo = 1200.0f;
    float skipWait = 40.0f, skipNoise = 120.0f;       // seconds, metres
    float skipStays = 20.0f;                 // placeholder: how long the car waits for you
    float winchEvery = 4.0f;                 // placeholder: the winch is heard this often while it runs
    // Boats
    float boatDepth = 2.0f, boatTo = 1470.0f;         // metres of water at the buoy; the last boat leaves
    float boatWait = 45.0f, boatNoise = 200.0f;
    float boatStays = 20.0f;                 // placeholder
    // Places
    float reach = 2.5f, boards = 1.8f;       // placeholder: metres to use a thing; to be in the car or boat
    float wrackLine = 7.0f;                  // placeholder: height your lost pack lies at, the top of the tide
    bool seaLeavesPack = true;               // placeholder: 25:00 counts as going down, so the pack can be found
    // Saving
    float autosaveEvery = 60.0f;             // placeholder: seconds, in case the game stops without a goodbye
};

// The tide on board 02, for the stand-in only: the real one belongs to the tide clock.
struct TideShape {
    float start = 2.0f, low = -9.0f, high = 7.0f; // metres
};

enum class WhenDown {
    KeepAllButLoot, // Calm Water
    OneRaidToFetch, // Fair Tide: the pack lies on the wrack line for one raid
    LoseForGood,    // Spring Tide
    Count
};

struct DifficultyRules {
    std::string name;
    float minutes = 25.0f;     // length of a raid
    float damageTaken = 1.0f;  // share of what hurts you
    float noticeTime = 1.0f;   // share of the time machines need to notice you
    WhenDown whenDown = WhenDown::OneRaidToFetch;
};
enum class Difficulty { Calm, Fair, Spring, Count };
inline constexpr size_t kDifficulties = static_cast<size_t>(Difficulty::Count);

struct KitItem {
    std::string id;
    int count = 1;
};

inline constexpr const char* kSecurityNames[]{"Light security", "Standard security", "High security"}; // what a setting changes, from its numbers

struct RaidRules {
    RaidTimes times;
    TideShape tide;
    std::array<DifficultyRules, kDifficulties> difficulties;
    std::vector<KitItem> freeKit;
    RaidRules();
    const DifficultyRules& rules(Difficulty d) const { return difficulties[static_cast<size_t>(d)]; }
    // The clock of a raid on this setting.
    RaidTimes timesFor(Difficulty d) const;
};

bool parseRaidRules(RaidRules& r, const std::string& text, std::string* error = nullptr);
std::string writeRaidRules(const RaidRules& r);
bool loadRaidRules(RaidRules& r); // assets/data/raid.json over `r`; false if the file is broken

// The other numbers of the game as they are on this setting: what robots and falls take from you,
// and how long robots need to notice you.
Tuning tuningFor(const Tuning& t, const DifficultyRules& d);

std::string clockText(double seconds); // 1341.6 -> "22:21"

} // namespace wl
