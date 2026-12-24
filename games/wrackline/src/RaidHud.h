#pragma once
// What a raid adds to the screen: the time left, the map's own hazard, the ways out and where your lost pack
// lies. Also the pages before, during and after one.
#include "Ears.h"
#include "GraphicsPage.h"
#include <optional>
#include "PackCarried.h"
#include "Raid.h"
#include "Yard.h"
#include <algorithm>

namespace wl {

class HudHazard;
struct HudState;

struct RaidHudState {
    vec2 screen{1920.0f, 1080.0f};       // pixels
    double seconds = 0.0, length = 0.0;  // of this raid: how much is over, and all of it
    std::shared_ptr<const HudHazard> hazard; // the map's own, with its words and its instrument; none: only the time runs
    float heading = 0.0f;                // where you look, radians clockwise from north
    struct Danger {                      // machines, for the compass
        float angle = 0.0f;              // radians clockwise from straight ahead, as everywhere here
        bool hostile = false;            // else it only looks for you, or has noticed something
        float notice = 1.0f;             // 0..1, then: how much
    };
    std::vector<Danger> dangers;
    struct Heard {                       // what your ears tell you, for the compass too
        float angle = 0.0f;
        HeardMark mark;
    };
    std::vector<Heard> heard;            // the nearest first
    // Where something stands: on the compass, and over the thing itself when it is in the picture.
    struct Spot {
        float angle = 0.0f, metres = 0.0f, rise = 0.0f; // rise: m it is higher than you
        std::optional<vec2> at;          // pixels; none: behind you
    };
    struct Task {                        // what a teaching raid, or a contract, asks of you now
        std::string title, line, key;    // "First raid", "Ring the bell at the buoy", "E": only while it can be pressed
        int count = 0, of = 0;           // of 0: it is not counted
        std::optional<Spot> where;
        bool done = false;               // it shows so for a moment
        bool compass = true;             // the angle of its place is known
    };
    std::optional<Task> task;
    // The same for a teaching raid, which knows its place only in the picture. It counts when there is no `task`.
    std::string goalOf, goal;            // its name, and the line; empty: none
    bool mark = false, markAhead = true; // it has a place; no: that is behind you, and markAt says only on which side
    vec2 markAt{0.0f};                   // of the screen, 0 to 1 from the top left; may lie outside it
    float markDistance = 0.0f;
    std::optional<float> markAngle;      // radians clockwise from ahead, for the compass; none: it is not on it
    std::string place; // where you stand
    struct Exit {
        std::string name, status;
        ExitKind kind = ExitKind::Gate;
        float distance = 0.0f;
        bool now = false; // on its way or here
        bool open = false;
        double opens = 0.0; // seconds from now; kNever: it will not
        double closes = kNever; // the same
        Spot spot;
    };
    std::vector<Exit> exits;
    bool all = false;     // while its key is held: every way out, and the hazard's numbers
    std::string allKey = "V";
    // What happens now or soon
    struct News {
        std::string head, line, when; // "Convoy", "Break its second machine", "in 0:45"
        std::string sign = "clock";   // of those in assets/ui/signs
        bool on = false, danger = false, hostile = false; // danger: keep away; hostile: because it hunts you
        float distance = -1.0f, angle = 0.0f; // to where it is; less than 0: nowhere in particular
    };
    std::vector<News> news;
    std::optional<Spot> course; // where you said on the map that you mean to go
    // The lost pack
    bool lostPack = false;
    float packDistance = 0.0f, packAngle = 0.0f; // radians clockwise from straight ahead
    Spot packSpot;
    bool packOpen = false; // its page covers the ways out
    // What the marks in the world stay out of
    float aim = 0.0f; // 0 to 1: you look along the gun
    float body = -1.0f;      // points of health and vest together; below 0: not told. When it drops there is a fight
    struct Busy { vec2 from{0.0f}, to{0.0f}; }; // pixels
    std::vector<Busy> busy;
    Busy figure;             // the box your figure is in, as in HudState
    std::string hint;    // one short sentence with its keys in [ ]: "[Ctrl] to crouch. Low, you are harder to notice."
    std::string error;   // shown as long as it is there
    std::string ending;  // "You went down"; everything else is hidden then
};

// Where the rest of the display has something in the middle of the picture: the use key's card, those who watch you.
std::vector<RaidHudState::Busy> busyWith(const HudState& s);
void tellBody(RaidHudState& r, const HudState& s); // all that the top has to know of the rest: aim, body, busy, the machines

std::string wayName(const std::string& name); // as it is shown in a raid: "Skip, lightship" is "Skip at the lightship"

// Those worth showing when only two are, by their places in the list: first what is on its way or here, then what is
// open, the nearest first. With nothing open: what opens next. `before` is what the last call said; one of those
// stays until another is clearly nearer.
std::vector<size_t> nearestExits(const std::vector<RaidHudState::Exit>& exits, const std::vector<size_t>& before = {});

// One line at a time; the others wait for their turn.
class RaidSays {
public:
    // A line takes the place of an older one on the same subject. `now`: before those that wait.
    void say(const std::string& line, const std::string& subject = {}, bool now = false);
    void update(float dt);
    void clear() { m_lines.clear(); }
    const std::string& line() const; // "" when there is none
    float shown() const;             // its opacity

private:
    struct Line {
        std::string text, subject;
        float age = 0.0f;
    };
    float stays() const;
    std::vector<Line> m_lines; // the first one shows
};

class RaidHud {
public:
    void build(Scene& scene, bool tests = true); // tests: says which keys there are for trying things out
    void say(const std::string& line, const std::string& subject = {}, bool now = false); // for a few seconds, under the clock
    void clear();                         // a new raid: no lines of the old one
    void update(const RaidHudState& s, float dt);
    void setVisible(bool visible);
    size_t waysShown() const; // how many ways out are listed now
    const RaidHudState& state() const; // as it was told last; for the self-tests

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

std::string difficultyText(const DifficultyRules& d); // what a setting changes, from its numbers

struct RaidStartInfo {
    int goOn = 0;           // number of the raid you are in, 0 = at home
    std::string where;      // of that raid: difficulty, time left, place
    std::array<std::pair<std::string, std::string>, kDifficulties> difficulties; // name, what it changes
    Difficulty chosen = Difficulty::Fair;
    std::vector<PackCarried::Line> freeKit, own; // what you would set out with
    int stays = 0;                         // things at home besides
    std::vector<PackCarried::Line> pack; // lost and waiting
    std::string error;
};
// The page before a raid of the real game, in High Staithe.
struct RaidOutInfo {
    int raid = 1; // the number it will have
    std::array<std::pair<std::string, std::string>, kDifficulties> difficulties;
    Difficulty chosen = Difficulty::Fair;
    std::vector<PackCarried::Line> take; // what you would go out with
    bool freeKit = false;                // nothing is packed, so it is this one
    std::string load;                    // "14.2 of 30 kg", and what is missing
    std::vector<PackCarried::Line> pack; // lost and waiting
    std::string packNote;                // where, and that it is not there on this difficulty, say
    std::vector<std::pair<std::string, std::string>> forecast; // what, when; empty: no Radio room yet
    std::vector<std::string> word;       // what is different this time, a line each (RaidDeal::word)
    std::string patrols;                 // empty: you don't know
    std::vector<std::string> boats;      // where one can wait for you; empty: the Boathouse can't do that yet
    std::string boat;                    // the one chosen
    std::string error;
    // One of the first raids, which has no difficulty to choose, and whose water nobody has to know.
    std::string first, about;
    std::vector<std::string> goals;
    int number = 0;    // of the four
    std::vector<std::pair<std::string, std::string>> expect; // what, and how much of it
    std::vector<std::string> keys;                           // the controls it is about; the pause page has them all
    bool lent = false; // you take what the town gives you, and nothing of yours
};
struct RaidEndInfo {
    struct Thing { // all of one item
        std::string name, item;
        int count = 1;
        i64 worth = 0; // of all of them, to the traders; 0: nobody knows
    };
    bool out = true; // you got out; else the page has another mood
    std::string title;
    std::vector<std::pair<std::string, std::string>> facts;
    std::vector<Thing> found, own; // came home: what you found there, and what you had brought
    std::vector<Thing> lost;
    std::string coins = "chits";
    std::string pack;                   // where your pack waits for you; empty: it does not
    std::string guns;                   // the raised ones that are gone for good; empty: none
    std::vector<std::string> contracts; // that can be delivered now
    std::vector<std::string> notes;
    std::string first, reward; // one of the first raids: what came of it, and what you get for that
    std::string next;          // the one after it
    bool goal = false;         // it is met
    struct Skill { // of the three: how far it is now, and what this raid brought it
        std::string name, sign, line, got; // "Mobility", "mobility", "Step 3: Quick over" or "34 of 48 to step 3", "+18 points"
        float share = 0.0f, was = 0.0f; // of the way to the next step
        bool up = false;
        std::string does; // a step it brought: "Climb faster"
    };
    std::vector<Skill> skills; // empty: not told
    std::string error;
};
enum class RaidOutFocus { Go, Difficulty, Boat }; // where the page starts
struct RaidPageActions {
    std::function<void()> goOn;             // the raid from the file
    std::function<void(Difficulty)> choose;
    std::function<void(bool own)> setOut;
    std::function<void()> resume, toStart, toYard, saveAndQuit, quit, settings;
    GraphicsActions graphics;
    // The real game: a town to come back to, the main menu in place of the start page, and no keys for trying
    // things out.
    bool real = false;
    std::function<void()> goOut, toTown, skipFirst;
    std::function<void()> chart; // the map, on the page before a raid; none: no button
    std::function<void(const std::string&)> boat;
};

// One page at a time, made anew each time it opens. Mouse, arrow keys with Enter and a gamepad.
class RaidPages {
public:
    void build(Scene& scene, RaidPageActions actions, const std::string& about); // about: the ground
    void start(const RaidStartInfo& info, bool keepFocus = false); // keepFocus: on the difficulty chosen
    void out(const RaidOutInfo& info, RaidOutFocus focus = RaidOutFocus::Go); // needs choose, goOut, toTown and boat
    void arrive(const std::string& tide, const std::string& goal = {}); // while the ground comes in; arriving(): how much of it is there, 0 to 1. `goal`: of a first raid
    void arriving(float share);
    void pause(const std::string& error, bool graphics = false); // graphics: their page in place of the controls
    void end(const RaidEndInfo& info);
    void close();
    bool visible() const;
    void update(); // gives the focus back after a click on empty space

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
