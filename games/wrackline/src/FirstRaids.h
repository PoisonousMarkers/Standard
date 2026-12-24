#pragma once
// The first four raids of a new game, which teach it: what is different in each of them (data/first_raids.json), which
// one comes next, how far its goal is, and the hints. No screen and no devices: Campaign keeps it, RaidScene shows it.
//
//   first.due()                         // the raid that comes next, or that you are in; null: past them all
//   first.set(game, loot)               // what it changes, before RaidGame::begin() or resume()
//   first.step(first.look(game, ways), dt);  // every step of it
//   first.goal(); first.hint();         // for the display
//   first.finish(result, things);       // it has ended: is the goal met?
#include "RaidGame.h"
#include <set>

namespace wl {

// A place by its site, so that it stays right when a site moves: metres from the site's middle, x and z as in its file.
struct SitePlace {
    std::string site; // by its name: "Pumphouse Nine"
    vec2 at{0.0f};
    float up = 0.0f;  // over the ground
    float yaw = 0.0f; // degrees; 0 looks to -Z, as everywhere
    std::optional<vec3> position(const RaidLand& land) const; // none: that land has no such site
};

// Something that is so or not, in the words of the file: "have radio_valve", "sees 40". See kWords in FirstRaids.cpp.
struct Condition {
    std::string word, what; // what: of the ones that name something
    float number = 0.0f;
};
using All = std::vector<Condition>;    // all of them
using Conditions = std::vector<All>;   // any of these; none: never

struct FirstRaid {
    std::string id, name, about;
    // The clock, in seconds of this raid. 0: the usual one.
    float length = 0.0f, slackFrom = 0.0f, floodFrom = 0.0f, lastWaterFrom = 0.0f, lastHorn = 0.0f, skipFrom = 0.0f, skipTo = 0.0f, boatTo = 0.0f;
    float damageTaken = 1.0f, noticeTime = 1.0f; // as in DifficultyRules
    bool safe = false;  // you take what you are given, and nothing of yours can be lost
    bool radio = true;  // High Staithe can be heard
    std::optional<SitePlace> start;
    std::string danger;             // which machines are out, for the page
    std::vector<std::string> keys;  // the controls it is about, as RaidHud.cpp names them
    std::vector<std::string> exits; // that there are; none: all
    std::vector<KitItem> kit;       // given for this raid, and handed back. Only of a safe one
    bool allMachines = true;
    struct Machine {
        std::string id;               // of a post of the ground's own, or a new one:
        bool own = false;             // yes: with this kind and round
        RobotKind kind = RobotKind::Drover;
        std::optional<SitePlace> from; // where it stands at first, on its way to the round; none: at its first stop
        std::vector<SitePlace> round;
    };
    std::vector<Machine> machines;
    bool allLoot = true;            // no: only cases on `sites`, and nothing else lies about
    std::vector<std::string> sites; // as in loot.json: "lightship"
    struct Case {
        std::string site;           // as in loot.json, and which of its places: the land's, or without those loot.json's
        int place = 0;
        std::vector<KitItem> holds;
    };
    std::vector<Case> cases;
    struct Thing {
        KitItem item;
        SitePlace at;
    };
    std::vector<Thing> things;

    struct Goal {
        std::string line;
        Conditions until;               // the next one comes; none: the last, which is to leave
        enum class Mark { None, Case, Exit, Machine, Place } mark = Mark::None;
        std::optional<SitePlace> to;    // the place that is marked, and that "there 6" is about
        std::vector<std::string> leave; // the last one: by one of these, none: any
    };
    std::vector<Goal> goals;
    KitItem handsIn{"", 0};             // the town takes it when you bring it
    i64 money = 0;                      // the reward
    std::vector<KitItem> gives;
    std::string done, failed;           // for the report

    struct Hint {
        std::string id, text; // with {crouch} and such for a key, see keyText()
        std::string open;     // in place of the text while the pack is open, if it says something else then
        Conditions when, gone;
        float stays = 0.0f;   // seconds at most
        bool now = false;     // it can't wait: in place of one that shows
        bool pack = false;    // it is about the pack, so it shows over it too. The others wait until that is closed
    };
    std::vector<Hint> hints;
};

struct FirstRaidData {
    std::vector<FirstRaid> raids;
    struct HintTimes { // seconds. PLACEHOLDERS, the same as in the file
        float untilNext = 2.5f; // without a hint after one
        float atLeast = 2.0f;   // one shows, also when you do at once what it says
        float stays = 12.0f;    // and at most, when it says nothing else
        float again = 40.0f;    // one that you did not do comes back after that
        int most = 3;           // times in one raid
    } times;
    // Leaves it as it was and says why when the text has a mistake, also when it names an item there isn't.
    bool parse(const std::string& text, const LootData& loot, std::string* error = nullptr);
    // Does that land have every place, way out, machine and case that they name? The first that it hasn't is said.
    bool fits(const RaidLand& land, const LootData& loot, std::string* error = nullptr) const;
};

// A hint with the keys of the device in use, each in [ ] to be drawn as one: "Hold [Ctrl] to crouch".
std::string keyText(const std::string& text, bool gamepad, const ControlSettings& c);
std::string plainText(std::string keys); // the same without the [ ]

class FirstRaids {
public:
    explicit FirstRaids(const FirstRaidData& data) : m_data(data) {} // which must outlive it

    const FirstRaid* due() const;    // null: past them
    int number() const { return m_next + 1; } // 1 to 4
    void skip();                     // past them all, for good
    void startOver();                // a new game

    // --- Of the one that is due ---
    void begin();                                         // you go out: nothing of the last try counts
    RaidRules rules(RaidRules usual) const;               // with its clock and what it does to you
    void set(RaidGame& game, const LootData& loot) const; // exits, machines, loot, start
    Pack kit(const LootData& loot) const;                 // what is given; it goes back like the free kit

    // What the rules look at, in plain numbers.
    struct Facts {
        double seconds = 0.0;
        vec3 feet{0.0f};
        std::string site;
        std::set<std::string> does; // what goes on in this step: "crouched", "fired" ... kept until the raid is over
        std::map<std::string, int> has;
        bool gunHeld = false, gunPacked = false; // one in its place, or only in the bag
        bool pack = false, searching = false;    // the pack is open, or a case and the pack
        int ammo = -1;                 // in the gun in your hands
        float health = 100.0f;
        float machine = 1.0e9f, seen = 1.0e9f, heavy = 1.0e9f; // metres to the nearest; seen: with nothing in between, heavy: one of those
        float notice = 0.0f;           // of the one that has noticed you most, 0 to 1
        std::vector<float> to;         // metres to the place of each goal, across; far for one without
        float sealed = 1.0e9f, wreck = 1.0e9f; // metres to the nearest supply case, and to a wreck
        std::map<ExitKind, float> exits;       // metres to the nearest one that can be used
        bool coming = false;           // a car or a boat is on its way or here
        Phase phase = Phase::Ebb;
    };
    struct Screen {
        bool ways = false, pack = false, searching = false; // the key for all ways out is held; the pack is open; and a case
    };
    Facts look(const RaidGame& game, const Screen& screen) const;
    Facts look(const RaidGame& game) const { return look(game, Screen()); }
    void step(const Facts& f, float dt, bool hints = true); // `hints`: they are on

    const FirstRaid::Goal* goal() const; // what to do now
    std::optional<vec3> mark(const RaidGame& game) const; // where
    const FirstRaid::Hint* hint() const; // what to say now; null: nothing

    struct Outcome {
        bool met = false, safe = false;
        int number = 0;
        std::string name, says;
        i64 money = 0;
        std::string took; // an item that the town keeps
        std::vector<KitItem> gives;
        bool last = false; // the usual raids begin
    };
    // It has ended with these things coming home. Moves on when the goal is met, and takes out what is handed in.
    Outcome finish(const RaidResult& r, Things& things);

    Json save() const;
    bool load(const Json& j); // null: past them, a game from before there were any. False, and unchanged: it can't be read

private:
    bool holds(const Conditions& any, const Facts& f, size_t goal) const; // goal: that the words are about
    bool holds(const Condition& c, const Facts& f, size_t goal) const;
    void stepHints(const FirstRaid& r, const Facts& f, float dt);
    struct Said {
        int times = 0;
        float rests = 0.0f; // seconds until it may come again
    };

    const FirstRaidData& m_data;
    int m_next = 0;
    // Of this try, and in the file while you are out:
    std::set<std::string> m_did;  // see Facts::does
    float m_walked = 0.0f;
    size_t m_goal = 0;
    std::string m_hint;           // the one that shows
    float m_hintTime = 0.0f, m_quiet = 0.0f;
    std::map<std::string, Said> m_said;
    // For good:
    std::set<std::string> m_known; // hints that you have done, or did before they came
    // Of the step before
    std::optional<vec3> m_feetWas;
    int m_ammoWas = -1, m_gadgetsWas = -1;
};

} // namespace wl
