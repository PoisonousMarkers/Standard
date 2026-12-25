#pragma once
// A gun's own level, I to IV: what each one changes and what it costs at the upgrade table
// (assets/data/gun_levels.json). It has nothing to do with the parts on the gun. No screen.
// A proposal of 23 December 2026: nobody has played or confirmed the numbers.
#include "Bill.h"
#include "Tuning.h"

namespace wl {

inline constexpr int kMostLevel = 4;
const char* levelName(int level); // "II"; "" when there is no such level

struct GunLevels {
    struct Change {
        std::string stat; // named as in weapons.json
        bool set = false; // else times
        float value = 1.0f;
    };
    struct Step { // from one level to the next
        std::vector<Change> all;                           // on every gun
        std::array<std::vector<Change>, kWeaponCount> gun; // and on this one, after that
        int bench = 0;                                     // the level the Gun bench needs, besides the table
    };
    struct Cost {
        Bill parts;
        int money = 0;
    };
    std::array<Step, kMostLevel - 1> steps;                 // [0] is what level II brings
    Cost table;                                             // the upgrade table itself
    std::array<int, kWeaponCount> tier{};                   // 1 to 4; 0: no file was read
    std::array<std::array<Cost, kMostLevel - 1>, 4> costs;  // by the gun's tier, then as `steps`

    bool ready() const { return tier[0] > 0; }
    const Step& step(int level) const { return steps[static_cast<size_t>(level - 2)]; } // level: 2 to 4, the one it leads to
    const Cost& cost(int gun, int level) const { return costs[static_cast<size_t>(tier[static_cast<size_t>(gun)] - 1)][static_cast<size_t>(level - 2)]; }
};

// With any mistake in it `out` stays as it was and `error` says what is wrong and where.
bool parseGunLevels(GunLevels& out, const std::string& text, std::string* error = nullptr);

} // namespace wl
