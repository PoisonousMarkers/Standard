#pragma once
// What is on the screen in a raid: the time left, the water, the ways out, health, what you carry
// and where your lost pack lies. Also the pages before, during and after one.
#include "Raid.h"
#include "Yard.h"

namespace wl {

struct RaidHudState {
    // The clock
    std::string left, phase; // "21:00 left", "Slack water, clock 4:00 of 25:00"
    bool hurry = false;      // the last water
    // Where you stand
    std::string place, water, floods;
    bool floodsSoon = false;
    struct Exit {
        std::string name, status;
        float distance = 0.0f;
        bool now = false; // on its way or here
        bool open = false;
    };
    std::vector<Exit> exits;
    // The lost pack
    bool lostPack = false;
    float packDistance = 0.0f, packAngle = 0.0f; // radians clockwise from straight ahead
    // You
    float health = 100.0f, maxHealth = 100.0f, stamina = 100.0f, maxStamina = 100.0f;
    struct Thing {
        std::string name;
        bool found = false; // on the way, not brought along
    };
    std::vector<Thing> things;
    std::string prompt;
    bool canUse = false; // the use key does what the prompt says
    std::string error;   // shown as long as it is there
    std::string ending;  // "You went down"; everything else is hidden then
};

class RaidHud {
public:
    void build(Scene& scene);
    void say(const std::string& line);    // for a few seconds, under the clock
    void hurt(float angle, float damage); // from where, radians clockwise from ahead
    void clear();                         // a new raid: no lines or marks of the old one
    void update(const RaidHudState& s, float dt);
    void setVisible(bool visible);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

struct RaidStartInfo {
    int goOn = 0;           // number of the raid you are in, 0 = at home
    std::string where;      // of that raid: difficulty, time left, place
    std::array<std::pair<std::string, std::string>, kDifficulties> difficulties; // name, what it changes
    Difficulty chosen = Difficulty::Fair;
    std::vector<std::string> freeKit, own;
    std::vector<std::string> pack; // lost and waiting
    std::string error;
};
struct RaidEndInfo {
    std::string title;
    std::vector<std::pair<std::string, std::string>> facts;
    std::vector<std::string> home, lost, notes;
    std::string error;
};
struct RaidPageActions {
    std::function<void()> goOn;             // the raid from the file
    std::function<void(Difficulty)> choose;
    std::function<void(bool own)> setOut;
    std::function<void()> resume, toStart, saveAndQuit, quit;
};

// One page at a time, made anew each time it opens. Mouse, arrow keys with Enter and a gamepad.
class RaidPages {
public:
    void build(Scene& scene, RaidPageActions actions);
    void start(const RaidStartInfo& info, bool keepFocus = false); // keepFocus: on the difficulty chosen
    void pause(const std::string& error);
    void end(const RaidEndInfo& info);
    void close();
    void update(); // gives the focus back after a click on empty space

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
