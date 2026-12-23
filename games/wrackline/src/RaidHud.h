#pragma once
// What a raid adds to the screen: the time left, the water, the ways out and where your lost pack
// lies. Also the pages before, during and after one.
#include "PackCarried.h"
#include "Raid.h"
#include "Yard.h"

namespace wl {

struct RaidHudState {
    // The clock
    std::string left, phase; // "21:00 left", "Slack water, clock 4:00 of 25:00"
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
    };
    std::vector<Exit> exits;
    // The lost pack
    bool lostPack = false;
    float packDistance = 0.0f, packAngle = 0.0f; // radians clockwise from straight ahead
    bool packOpen = false; // its page covers the ways out
    std::string prompt;
    bool canUse = false; // the use key does what the prompt says
    std::string error;   // shown as long as it is there
    std::string ending;  // "You went down"; everything else is hidden then
};

class RaidHud {
public:
    void build(Scene& scene, bool tests = true); // tests: says which keys there are for trying things out
    void say(const std::string& line);    // for a few seconds, under the clock
    void clear();                         // a new raid: no lines of the old one
    void update(const RaidHudState& s, float dt);
    void setVisible(bool visible);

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
};
struct RaidEndInfo {
    std::string title;
    std::vector<std::pair<std::string, std::string>> facts;
    std::vector<PackCarried::Line> home, lost;
    std::vector<std::string> notes;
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
    std::function<void()> goOut, toTown;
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
