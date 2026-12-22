#pragma once
// The tree simulation (GDD board 03b). Pure game logic with no rendering, so it can be
// unit tested and stepped thousands of times to grow a mature tree.
//
// A tree is a set of limbs: each limb starts part-way along its parent and has a
// direction, a length, an order (0 = trunk, 1 = scaffold, ...) and a wood age in years.
// Seven numbers describe its condition: Variety, Age, Health, Water, Vigour, Structure and
// the Bud count. Two steps change it:
//
//   nightly()     every night: water drains, health moves toward a target, fruit swells
//                 and ripens, an unhealthy tree drops fruit;
//   seasonStep()  at the start of each season: shoots grow in spring, wood ages and buds
//                 form in winter, unpicked fruit falls in winter.
//
// Pruning is cut(): it removes a limb and everything growing from it. Structure scores an
// open centre, no crossing limbs and a height under 4 m (evaluateStructure). Buds only
// form on wood two years old or more, so today's pruning shapes next year's crop.
#include "Calendar.h"
#include "math/Math.h"
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace ho {

using sd::vec3;

struct Variety {
    std::string_view name;
    std::string_view kind;      // Eater, Early, Show, Keeper, Cooker, Cider
    int sweetness, keeping, frost, colour; // traits 1..5
    uint32_t fruitColor;        // 0xRRGGBB when ripe
    int ripeDayOfYear;          // 0..31: the day of the year the fruit is fully ripe
    std::string_view note;
};

// The six starting varieties (board 03b).
extern const std::array<Variety, 6> kVarieties;
int varietyIndex(std::string_view name); // -1 if unknown

// Small deterministic random numbers (xorshift32), so a seed always grows the same tree.
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed) : state(seed ? seed : 0x9e3779b9u) {}
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float uniform() { return static_cast<float>(next() & 0xffffff) / static_cast<float>(0x1000000); } // [0, 1)
    float range(float a, float b) { return a + (b - a) * uniform(); }
};

struct Limb {
    int parent = -1;     // index of the parent limb, -1 for the trunk
    float at = 1.0f;     // where along the parent it starts, 0..1
    vec3 dir{0, 1, 0};   // unit direction in tree space (y up)
    float length = 0.5f; // metres
    int order = 0;       // 0 trunk, 1 scaffold, 2...
    int woodAge = 0;     // years; buds form on wood 2 years or older
    bool damaged = false;
};

struct Fruit {
    int limb = 0;        // the limb it hangs from
    float t = 0.5f;      // where along the limb
    float angle = 0.0f;  // around the limb, radians
    bool picked = false; // picked or fallen: no longer on the tree
};

enum class Grade { Eating, Keeping, Pressing };
std::string_view gradeName(Grade g);

struct StructureReport {
    float score = 100.0f;                     // 0..100
    float height = 0.0f;                      // metres, tallest limb end
    std::vector<std::pair<int, int>> crossings; // pairs of limbs that rub
    std::vector<int> centre;                  // limbs crowding the open centre
    std::vector<int> tooLow;                  // limbs hanging below 0.5 m
    std::vector<int> tooHigh;                 // limbs ending above 4 m
};

struct Tree {
    int variety = 0;
    float age = 0.0f;       // years, 0..40
    float health = 80.0f;   // 0..100
    float water = 60.0f;    // 0..100
    float vigour = 60.0f;   // 0..100
    float structure = 80.0f;// 0..100, from evaluateStructure
    int buds = 0;           // next crop's fruit buds
    int soil = 1;           // 0..4
    uint32_t seed = 1;
    std::vector<Limb> limbs;
    std::vector<Fruit> fruit;
    float fruitSize = 0.0f; // 0..1, swells through summer
    float cutThisYear = 0.0f;   // metres of wood cut since winter
    float woodAtYearStart = 0.0f;
    bool resting = false;   // health fell below 15: no crop this year
    int nightsWatered = 0;  // nights in a row the tree was watered (for the almanac)

    // Derived geometry, refreshed by updateGeometry().
    std::vector<vec3> start, end;
    std::vector<float> radius, tipRadius;
    std::vector<int> firstChild; // unused by game code; kept for tests

    int fruitOnTree() const;
};

struct NightContext {
    int dayOfYear = 0; // the day that is ending, 0..31
    Season season = Season::Spring;
    bool drought = false;
    bool rain = false;
};

// Grows a tree of the given age from a seed. `keptWell` prunes it every winter the way
// Mabry did (open centre, no crossings, under 4 m); otherwise it is left to grow wild for
// the last `wildYears` years.
Tree makeTree(int variety, int ageYears, uint32_t seed, bool keptWell = true, int wildYears = 0);

void updateGeometry(Tree& tree);
float totalWood(const Tree& tree);

// The start of a season. Updates Structure and geometry.
void seasonStep(Tree& tree, Season season, Rng& rng);
// One night. Updates water, health, fruit size and ripeness-related drops.
void nightly(Tree& tree, const NightContext& ctx, Rng& rng);

StructureReport evaluateStructure(const Tree& tree);

// The limb and every limb growing from it (the limb first).
std::vector<int> subtree(const Tree& tree, int limb);
// Cut a limb at its base: removes it and its subtree, and the fruit on them. Returns the
// metres of wood removed. Updates geometry and Structure.
float cut(Tree& tree, int limb);
// Fraction of this year's wood cut so far (over 0.3 costs next year's buds).
float cutFraction(const Tree& tree);

// Blossom set (spring day 5): fruit = buds x bee coverage x frost survival x health.
int setFruit(Tree& tree, float beeCoverage, float frostSurvival, Rng& rng);
// Ripeness 0..1 of the tree's fruit on a day of the year.
float ripeness(const Tree& tree, int dayOfYear);
// Tree-space position of a fruit (hanging just under its limb).
vec3 fruitPosition(const Tree& tree, const Fruit& fruit);
// Grade of fruit picked by hand now. Shaken fruit is always Pressing.
Grade gradeFor(const Tree& tree);

// Leaf-covered tips: terminal limbs (no children). Used for leaf clusters and blossom.
std::vector<int> tips(const Tree& tree);

// Closest limb hit by a ray in tree space, within maxDist. -1 if none. `tOut` gets the hit
// distance along the ray. Limbs are treated as capsules a little fatter than they look.
int pickLimb(const Tree& tree, const vec3& origin, const vec3& dir, float maxDist, float* tOut = nullptr);

} // namespace ho
