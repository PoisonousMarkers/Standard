#pragma once
// What is on the screen while playing: the dot and its spread, hit marks, ammunition, health,
// stamina, who has noticed you, the area's name and the firing lane's numbers. Also the menus.
#include "GraphicsPage.h"
#include "Sim.h"

namespace wl {

struct HudState {
    vec2 screen{1920.0f, 1080.0f};       // pixels
    // Aim
    bool showAim = true;
    float spreadPixels = 20.0f;          // radius of the spread on the screen
    float aimBlend = 0.0f;
    bool onRobot = false, blocked = false;
    vec2 blockedAt{0.0f};                // pixels
    // Gun
    int weapon = 0, ammo = 0, magazine = 0;
    bool bare = false; // you hold none
    int level = 1; // of the gun, shown from II on
    int reserve = -1; // rounds you carry besides; below 0: endless
    float reload = 1.0f, swap = 1.0f;
    // Body
    float health = 100.0f, maxHealth = 100.0f, stamina = 100.0f, maxStamina = 100.0f;
    bool exhausted = false, alive = true;
    int bandages = 0;
    float bandage = 1.0f;                // progress; 1 = not using one
    int stims = -1;                      // the same; below 0: there are none here at all
    float stim = 1.0f;
    float vest = 0.0f, maxVest = 0.0f;   // points left; maxVest 0 = you wear none
    float noise = 0.0f;                  // metres it can be heard from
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
vec2 onRing(float angle, float high = 1080.0f);
// The angle nearest to this one at which a mark is clear of the box; the same angle if all of the ring is covered.
float besideFigure(float angle, vec2 boxFrom, vec2 boxTo, float high = 1080.0f);

// Barlow and the cream accent. `fonts` is a folder inside the assets ("fonts"). Once, before
// anything is built: setting a theme restyles every widget that is already there.
void applyUiLook(UiContext& ui, const std::filesystem::path& fonts);

class Hud {
public:
    void build(Scene& scene);
    void mark(Mark m);
    void hurt(float angle, float damage, VestTook vest = kVestNone); // from where, radians clockwise from ahead
    void update(const HudState& s, float dt);
    void setVisible(bool visible);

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
