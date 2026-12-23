#pragma once
// A raid on the real Flats that nobody plays: a plan with a clock instead of a simulation. It goes from place to place
// on the map of assets/sites, opens what is there (the game's own Loot decides what that is), meets the machines near
// its way, keeps what is worth most for its weight, and leaves by a real way out before the sea is back. For the market
// simulation: thousands of raids in a minute. How well somebody plays is a GUESS, all of it in the three structs marked so.
#include "FlatsLand.h"
#include "Forecast.h"
#include "Pack.h"
#include "RaidSea.h"
#include <functional>

namespace wl {

// --- Fights -----------------------------------------------------------------------------------

struct FightOdds {
    float seconds = 0.0f; // from the first shot to the last
    float damage = 0.0f;  // what it usually takes from you, vest and health together
    float rounds = 0.0f;  // fired
    float wins = 1.0f;    // share of the fights begun with 100 health and no vest that you win
};

// What a duel with one machine is like that you begin yourself. The table in the .cpp is a first run of wrackline_fight_sim,
// by the gun's tier; parse() puts newer or finer numbers in their place, as many as there are. Either the --csv file of that
// tool (run it with --bandages 0: here they are counted apart), or
//   {"fights": [{"robot": "drover", "gun": "halyard", "skill": "usual", "seconds": 16, "damage": 20, "rounds": 45, "wins": 0.94}]}
// "robot" as in loot.json; "gun" an item, or "tier": 1 to 4 for all guns of that tier; "skill": slow, usual or good, and
// without it the numbers are the usual raider's and the others' are worked out from them; "level" of the gun, 1 if left out.
class FightTable {
public:
    static constexpr int kSlow = 0, kUsual = 1, kGood = 2;
    // `level` of the gun, and `parts`: the tiers of the parts on it, added up.
    FightOdds of(const std::string& robot, const std::string& gun, int skill, int level = 1, int parts = 0) const;
    static int tier(const std::string& gun); // 0: the Bodkin, 1 to 4 as in gun_levels.json
    bool parse(const std::string& text, std::string* error = nullptr); // leaves everything as it was on a mistake
    size_t measured() const { return m_measured.size(); }

private:
    struct Key {
        std::string robot, gun; // gun: an item, or "tier 2"
        int skill = kUsual, level = 1;
        auto operator<=>(const Key&) const = default;
    };
    std::map<Key, FightOdds> m_measured;
};

// --- The raider -------------------------------------------------------------------------------

struct Walker { // GUESSES
    std::string name = "usual";
    int skill = FightTable::kUsual;
    float greed = 0.5f;    // 0: goes home early and keeps out of the way. 1: stays, and hunts machines
    float sprints = 0.4f;  // share of the time on the way in a sprint, as far as stamina and weight allow
    float looks = 13.0f;   // s to look round at each place, and to look at what is in it; three times that on arriving somewhere
    float finds = 0.8f;    // share of the places that are not overlooked
    float seen = 1.0f;     // how easily machines notice this one, times
    // CALIBRATED, not measured. A raid is worse than a duel: you are seen first, from behind, with full hands, in water, by two at
    // once. That costs so many good hits (WalkGuesses::hit) on top of what the duel costs, and 1.2 times as many in the very
    // first raid. With this one number for all three as many come home as the design asks for: 48% of the slow with the
    // free kit on a first raid, 70% of the usual ones over the story, 85% of the good ones (December, market_sim).
    // Whoever changes robots or guns leaves it alone and reads what comes out.
    float caught = 1.4f;
    float spare = 80.0f;   // s kept in hand for the way out...
    float misjudges = 45.0f; // ...give or take
    int raids = 0;         // behind you: the map is learned in the first dozen
    static Walker slow();
    static Walker usual();
    static Walker good();
};

struct WalkGuesses {       // GUESSES about the map and the machines
    float between = 1.07f; // the way between sites is that much longer than a straight line (measured, see market_sim --ways)
    float notices = 0.022f; // chance in a second that a machine notices you from close by, standing in the open
    float walls = 0.55f;   // of that, among the walls of a site
    float joins = 0.22f;   // chance that a machine within hearing of a fight comes to it as well
    float joinsWithin = 55.0f; // m
    float ambush = 0.3f;   // of being caught, when it is you who begins
    float runCosts = 0.35f; // of a fight's damage, for getting away from it
    float runTakes = 14.0f; // s
    // Health that one good hit of each costs, by the damages in robots.json.
    std::map<std::string, float> hit = {{"lark", 8.0f}, {"picker", 10.0f}, {"drover", 22.0f}, {"locker", 20.0f}, {"bulwark", 45.0f}, {"gantry", 60.0f}};
};

// --- The map ----------------------------------------------------------------------------------

// The real map, worked out once and shared by all raids and threads.
struct WalkedMap {
    using Worth = std::function<double(const std::string&)>; // of one of an item
    // `tries`: raids that are looked into for what is usually where.
    WalkedMap(const LootData& items, const RaidRules& rules, const MovementTuning& move, std::shared_ptr<const FlatsLand> land, const Worth& worth, int tries = 200);

    struct Site {
        std::string id, name; // id: as in loot.json
        vec3 at{0.0f};
        Zone bounds;
        bool land = false;    // what is between the sites
        float detour = 1.4f;
        double dryFrom = 0.0, floods = kNever; // when the sea is off it, and back
        double worth = 0.0;   // of all that is usually there, without the machines
        int places = 0;
        double wayIn = 0.0;   // m from the start, in a straight line
    };
    struct Place { // where something stands or lies
        int site = 0;
        vec3 at{0.0f};
        std::string piece, label; // "loot_case"; "" for a thing that lies about, and `label` is the thing
        int tier = 1, count = 1;
        double there = 1.0, worth = 0.0; // share of raids, and what is in it when it is
    };
    struct Robot {
        std::string id, kind; // kind: as in loot.json
        int site = 0;
        std::vector<vec3> round; // it is somewhere on this
        double worth = 0.0;      // of its wreck, on average
    };
    const LootData& items;
    RaidRules rules;
    MovementTuning move;
    std::shared_ptr<const FlatsLand> land;
    RealTide tide;
    RaidMap map;
    Forecast times;
    Spot start;
    std::vector<Loot::Site> lootSites;
    std::vector<Site> sites;
    std::vector<Place> places;
    std::vector<Robot> robots;

    float ground(float x, float z) const; // of the land, from a grid
    int siteAt(const vec3& p) const;      // the land between them where there is none
    int place(const std::string& site, const vec3& at) const; // -1: none

private:
    static constexpr int kGrid = 226;
    std::vector<float> m_heights;
};

// --- One raid --------------------------------------------------------------------------------

struct WalkedFind {
    enum class From { Case, Furniture, Wreck, Lying, Fetched } from = From::Case; // Fetched: out of the pack lost last time
    Stack what;
    int tier = 0;         // of a case or furniture
    std::string site;     // as in loot.json
    std::string robot;    // of a wreck
    int carried = 0;      // how many were in the pack when it ended
    int home = 0;         // and how many came home
};

struct WalkedLost { // a pack left on the wrack line, for the next raid
    vec3 at{0.0f};
    Things things;
};

struct WalkedHaul {
    RaidEnd how = RaidEnd::Left;
    bool home = false;
    std::string exit;             // the one used
    std::string why;              // it was time to go home
    double seconds = 0.0;         // on the raid's clock
    Things things;                // for Home::comeBack
    std::optional<WalkedLost> lost;
    std::vector<WalkedFind> finds; // everything that turned up, also what stayed there
    int cases = 0, furniture = 0, machines = 0; // opened, broken
    std::map<std::string, double> at;  // s at each site; "" on the way
    struct Met {
        int fights = 0, broken = 0, ran = 0, downed = 0;
        double seconds = 0.0, damage = 0.0;
    };
    std::map<std::string, Met> met; // by kind of machine
    int sites = 0;
    int rounds = 0, bandages = 0;  // used up
    float slots = 0.0f, kg = 0.0f; // how full the pack was at the end, 0 to 1
    bool fetched = false;          // the lost pack
    std::vector<std::string> log;
};

struct WalkedInput {
    Pack pack;       // from Home::setOut
    u64 seed = 1;
    Walker who;
    WalkedMap::Worth worth; // to this raider: what gives 0 is left lying
    double kitWorth = 0.0;  // what is lost by going down
    std::optional<WalkedLost> lost;
    float boatWait = 45.0f; // s, as the Boathouse has it
    std::string boat;       // the exit where one waits
    std::string quarry;     // a kind of machine that is looked for: only its wreck has what is wanted
    bool log = false;
};

// Plays raids one after another; one for each thread. The same input gives the same raid.
class WalkedRaid {
public:
    WalkedRaid(const WalkedMap& map, const FightTable& fights, const WalkGuesses& guesses = {});
    ~WalkedRaid();
    WalkedHaul play(WalkedInput in);
    struct Ground; // a world without a ground, for the real Loot

private:
    const WalkedMap& m_map;
    const FightTable& m_fights;
    WalkGuesses m_guesses;
    std::unique_ptr<Ground> m_ground;
};

} // namespace wl
