#pragma once
// What a raid adds to the screen: the time left, the water, the ways out and where your lost pack
// lies. Also the pages before, during and after one.
#include "PackCarried.h"
#include "Raid.h"
#include "Yard.h"
#include <algorithm>

namespace wl {

struct RaidHudState {
    // The clock
    std::string left, phase; // "21:00 left", "Slack water"
    std::string clock;       // "4:00 of 25:00"
    bool hurry = false;      // the last water
    float leftShare = 1.0f;  // of the time there was
    // Where you stand
    std::string place, water, floods;
    bool floodsSoon = false;
    float waterAt = 0.0f, groundAt = 0.0f; // m, over the chart's zero
    struct Exit {
        std::string name, status;
        ExitKind kind = ExitKind::Gate;
        float distance = 0.0f;
        bool now = false; // on its way or here
        bool open = false;
        double opens = 0.0; // seconds from now; kNever: it will not
    };
    std::vector<Exit> exits;
    bool all = false;     // while its key is held: every way out, the water's numbers and the clock
    std::string allKey = "V";
    // The lost pack
    bool lostPack = false;
    float packDistance = 0.0f, packAngle = 0.0f; // radians clockwise from straight ahead
    bool packOpen = false; // its page covers the ways out
    // One of the first raids: what to do now, and where
    std::string goalOf, goal; // its name, and the line; empty: none
    bool mark = false;
    vec2 markAt{0.0f};       // of the screen, 0 to 1 from the top left; may lie outside it
    bool markAhead = true;   // no: it is behind you, and markAt says only on which side
    float markDistance = 0.0f;
    std::string prompt;
    bool canUse = false; // the use key does what the prompt says
    std::string error;   // shown as long as it is there
    std::string ending;  // "You went down"; everything else is hidden then
};

// Those worth showing when only two are, by their places in the list: first what is on its way or here, then what is
// open, the nearest first. With nothing open: what opens next. `before` is what the last call said; one of those
// stays until another is clearly nearer.
std::vector<size_t> nearestExits(const std::vector<RaidHudState::Exit>& exits, const std::vector<size_t>& before = {});

// One line at a time; the others wait for their turn.
class RaidSays {
public:
    // A line takes the place of an older one on the same subject. `now`: before those that wait.
    void say(const std::string& line, const std::string& subject = {}, bool now = false);
    // A line that stays until it is dropped. All others go before it, and then it is back. Can be called every frame.
    void keep(const std::string& line, const std::string& subject);
    void drop(const std::string& subject);
    bool shows(const std::string& subject) const { return !m_lines.empty() && m_lines.front().subject == subject; }
    void update(float dt);
    void clear() { m_lines.clear(); }
    const std::string& line() const; // "" when there is none
    float shown() const;             // its opacity

private:
    struct Line {
        std::string text, subject;
        float age = 0.0f;
        bool kept = false;
    };
    std::vector<Line>::iterator firstKept() { return std::find_if(m_lines.begin(), m_lines.end(), [](const Line& l) { return l.kept; }); }
    float stays() const;
    std::vector<Line> m_lines; // the first one shows
};

class RaidHud {
public:
    void build(Scene& scene, bool tests = true); // tests: says which keys there are for trying things out
    void say(const std::string& line, const std::string& subject = {}, bool now = false); // for a few seconds, under the clock
    void keep(const std::string& line, const std::string& subject); // until it is dropped, or the line is ""
    bool shows(const std::string& subject) const;                   // it is the line on the screen now
    void clear();                         // a new raid: no lines of the old one
    void update(const RaidHudState& s, float dt);
    void setVisible(bool visible);
    size_t waysShown() const; // how many ways out are listed now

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
    std::string patrols;                 // empty: you don't know
    std::vector<std::string> boats;      // where one can wait for you; empty: the Boathouse can't do that yet
    std::string boat;                    // the one chosen
    std::string error;
    // One of the first raids, which has no difficulty to choose, and whose water nobody has to know.
    std::string first, about;
    std::vector<std::string> goals;
    int number = 0;    // of the four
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
    std::vector<std::string> contracts; // that can be delivered now
    std::vector<std::string> notes;
    std::string first, reward; // one of the first raids: what came of it, and what you get for that
    bool goal = false;         // it is met
    std::string error;
};
enum class RaidOutFocus { Go, Difficulty, Boat }; // where the page starts
struct RaidPageActions {
    std::function<void()> goOn;             // the raid from the file
    std::function<void(Difficulty)> choose;
    std::function<void(bool own)> setOut;
    std::function<void()> resume, toStart, toYard, saveAndQuit, quit, settings;
    // The real game: a town to come back to, the main menu in place of the start page, and no keys for trying
    // things out.
    bool real = false;
    std::function<void()> goOut, toTown, skipFirst;
    std::function<void(const std::string&)> boat;
};

// One page at a time, made anew each time it opens. Mouse, arrow keys with Enter and a gamepad.
class RaidPages {
public:
    void build(Scene& scene, RaidPageActions actions);
    void start(const RaidStartInfo& info, bool keepFocus = false); // keepFocus: on the difficulty chosen
    void out(const RaidOutInfo& info, RaidOutFocus focus = RaidOutFocus::Go); // needs choose, goOut, toTown and boat
    void pause(const std::string& error);
    void end(const RaidEndInfo& info);
    void close();
    bool visible() const;
    void update(); // gives the focus back after a click on empty space

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
