#pragma once
// What is on the screen while playing: the dot and its spread, hit marks, ammunition, health,
// stamina, who has noticed you, the area's name and the firing lane's numbers. Also the menus.
#include "GraphicsPage.h"
#include "Sim.h"
#include <optional>

namespace wl {

// What the use key does here, or why it does nothing.
struct HudPrompt {
    std::string key;            // "E", "Hold X"; "" when the key does nothing
    std::string verb, thing;    // "Take", "Copper cable"
    std::string more;           // "Opens in 4:10", or its weight when that would slow you
    std::string need;           // "3 more for Deck repairs", as in HudFind
    std::string item, sign;     // its picture (items.json) or a sign; may both be empty
    int count = 1, rare = 0;    // rare: 0 to 3, as in HudFind
    float held = 0.0f;          // how far holding the key, or the work itself, is: 0 to 1
    std::optional<vec2> at;     // pixels: the thing itself, when it is in the picture
    bool empty() const { return verb.empty() && thing.empty(); }
};
// Something that came into the pack.
struct HudFind {
    std::string item, name;     // "copper_cable", "Copper cable"
    int count = 1;
    float kg = 0.0f;            // of all of them
    int rare = 0;               // 0 to 3 pips
    std::string need;           // "3 more for Deck repairs"; empty: nothing wants it
};

// What to press, as the player has it in the hand now. On a pad "Down" and "Right" are the cross's.
struct HudKeys {
    bool pad = false;
    std::string reload = "R", bandage = "H", stim = "J", use = "E"; // stim and use can be "Hold Down", "Hold X"
    std::array<std::string, kGadgetCount> gadgets{"4", "5", "6"};   // on a pad only the chosen one has one, the others are ""
    std::string line = "F";                                         // the line gun
    static HudKeys of(bool pad, int gadget = 0);                    // gadget: the chosen one
};

// Below this share of your health it counts as low: the number and the track turn red, the top says so.
constexpr float kLowHealth = 0.35f;

struct HudState {
    vec2 screen{1920.0f, 1080.0f};       // pixels
    float heading = 0.0f;                // radians clockwise from anywhere: only how it changes counts
    HudKeys keys;
    // Aim
    bool showAim = true;
    float spreadPixels = 20.0f;          // radius of the spread on the screen
    float aimBlend = 0.0f;
    bool onRobot = false, blocked = false;
    bool onWeak = false;                 // a shot would hit a weak point: the only time the aim is amber
    float aimMetres = -1.0f;             // to what you aim at; below 0: too far to say
    vec2 blockedAt{0.0f};                // pixels
    // The machine you aim at: which plates and parts it still has, and how much its core can still take.
    struct Target {
        int id = -1;
        std::string name;                // "Drover"
        float metres = 0.0f;
        struct Piece {
            float left = 1.0f;           // 0: it is off
            bool plate = true, aimed = false; // no: a wheel, a fan, its gun; and the aim is on it
        };
        std::vector<Piece> pieces;       // the plates first
        bool weak = false;               // it has a weak point somewhere
        float core = 1.0f;               // what is left of its core, 0 to 1: at 0 it is dead, whatever its parts say
    };
    std::optional<Target> target;
    // Gun
    int weapon = 0, ammo = 0, magazine = 0;
    bool bare = false; // you hold none
    int level = 1; // of the gun, shown from II on
    bool automatic = false; // it goes on firing while you hold
    int reserve = -1; // rounds you carry besides; below 0: endless
    float reload = 1.0f, swap = 1.0f;
    int gunKey = 1;                      // the key of the gun in your hands
    struct Carried {
        int weapon = 0, level = 1, ammo = 0, magazine = 0, reserve = -1, key = 2;
    };
    std::vector<Carried> others;         // the guns on your back and hip, by their keys
    // Body
    float health = 100.0f, maxHealth = 100.0f, stamina = 100.0f, maxStamina = 100.0f;
    bool exhausted = false, alive = true;
    int bandages = 0;
    float bandageGives = 40.0f;          // points of health
    float bandage = 1.0f;                // progress; 1 = not using one
    int stims = -1;                      // the same; below 0: there are none here at all
    float stim = 1.0f;
    float vest = 0.0f, maxVest = 0.0f;   // points left; maxVest 0 = you wear none
    float noise = 0.0f;                  // metres it can be heard from
    float load = -1.0f, loadMost = 0.0f; // kg you carry in the pack, and can; below 0: there is no pack here
    float loadFactor = 1.0f;             // of your speed, under all you carry
    HudPrompt prompt;
    bool packOpen = false;               // its page lies over the right side, down to the guns
    // Gadgets, only when they are tried out
    bool gadgets = false;
    std::array<int, kGadgetCount> gadgetCounts{};
    int gadget = 0;                      // the chosen one
    bool gadgetAimed = false, gadgetDot = false; // one is in the hand; and it goes where a dot shows
    // The line gun
    bool lineGun = false, lineAimed = false; // you have one; it is in the hand
    float lineReady = 1.0f, linePulls = 0.0f; // wound in again; the winch at work, 0 = not
    int linesUp = 0;                     // that hang
    std::string atDot;                   // what it would do there; empty: not aiming it
    bool dotWorks = false;
    std::string doing;                   // what your hands could do, or are about to
    // Robots that are noticing or fighting you
    struct Watcher {
        float angle = 0.0f;              // radians clockwise from straight ahead
        float notice = 0.0f;             // 0..1
        Mood mood = Mood::Working;
        bool warning = false;            // about to fire
        RobotKind kind = RobotKind::Drover;
        float metres = 0.0f;
        bool inView = false;             // it is in the picture, with nothing before it
        std::optional<vec2> at;          // pixels: a little over it, then
        int id = -1;                     // of the machine; below 0: not said
    };
    std::vector<Watcher> watchers;
    vec2 figureFrom{0.0f}, figureTo{0.0f}; // pixels: the box your figure is in; the marks around the aim keep off it
    // Names over the models in the show area
    struct Label {
        vec2 at{0.0f}; // pixels
        std::string name, state, more;
        bool looked = false;
    };
    std::vector<Label> labels;
    // Place
    Area area = Area::Course;
    bool showBoard = false;
    RangeBoard board;
    float fps = 0.0f, frameMs = 0.0f;
    bool showFps = false;
    std::string line;                    // state of the body for tuning, e.g. "Slide 7.4 m/s"
    std::string notice;                  // one-off message such as "movement.json reloaded": set it for one frame
};

// The marks for those who watch you, and for where you were hurt from, lie on a ring that is wider than high.
// Where on it one belongs, in units from its middle. It grows with the height of the screen (in units), as your figure does.
// What the red bar on the plate of the machine you aim at says, 0 to 1: its core, never its wheels and guns.
float conditionOf(const HudState::Target& t);
vec2 onRing(float angle, float high = 1080.0f);
// The angle nearest to this one at which a mark is clear of the box; the same angle if all of the ring is covered.
float besideFigure(float angle, vec2 boxFrom, vec2 boxTo, float high = 1080.0f);
// The same for more than one box: from and to of each.
float besideBoxes(float angle, const std::vector<std::pair<vec2, vec2>>& boxes, float high = 1080.0f);

// Barlow and the cream accent. `fonts` is a folder inside the assets ("fonts"). Once, before
// anything is built: setting a theme restyles every widget that is already there.
void applyUiLook(UiContext& ui, const std::filesystem::path& fonts);

class Hud {
public:
    void build(Scene& scene);
    void mark(Mark m);
    void took(const HudFind& find);
    void hurt(float angle, float damage, VestTook vest = kVestNone); // from where, radians clockwise from ahead
    void update(const HudState& s, float dt);
    void setVisible(bool visible);
    const HudState& state() const; // as it was told last; for the self-tests
    size_t finds() const;          // how many lines of what you took show now

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

// The first screen and the pause screen: the areas and the list of controls, or the graphics in its place. The settings have
// their own page (SettingsPage.h).
// Mouse, arrow keys with Enter, and a gamepad all work; Esc or B on the pause screen resumes.
struct MenuGame { // what the main menu says about the game you are in
    bool there = false; // no: there is only a new one
    std::string where;  // "High Staithe, after 4 raids"
    std::string error;  // it can't be gone on with, and why
};
struct MenuActions {
    std::function<void()> resume, restart, quit, toMenu, settings;
    std::function<void(Area)> go;
    std::function<MenuGame()> game;           // asked each time the main menu opens
    std::function<void()> goOn, newGame;      // the real game
    std::function<void()> raid, home;         // the test pages of the two, among the test areas
    GraphicsActions graphics;
    bool panel = false;            // list the key of the slider panel
    bool gadgets = false;          // and those of the gadgets
};
class Menu {
public:
    void build(Scene& scene, bool mainMenu, MenuActions actions);
    void show(bool visible);
    void showGraphics(bool visible); // its page, in place of the list of controls
    bool visible() const;
    void update(float dt); // keyboard and pad focus
    void showError(const std::string& text); // on the main menu, until it opens again

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
