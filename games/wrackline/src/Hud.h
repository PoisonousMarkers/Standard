#pragma once
// What is on the screen while playing: the dot and its spread, hit marks, ammunition, health,
// stamina, who has noticed you, the area's name and the firing lane's numbers. Also the menus.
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
    float reload = 1.0f, swap = 1.0f;
    // Body
    float health = 100.0f, maxHealth = 100.0f, stamina = 100.0f, maxStamina = 100.0f;
    bool exhausted = false, alive = true;
    float noise = 0.0f;                  // metres it can be heard from
    // Robots that are noticing or fighting you
    struct Watcher {
        float angle = 0.0f;              // radians clockwise from straight ahead
        float notice = 0.0f;             // 0..1
        Mood mood = Mood::Working;
        bool warning = false;            // about to fire
    };
    std::vector<Watcher> watchers;
    // Place
    Area area = Area::Course;
    bool showBoard = false;
    RangeBoard board;
    float fps = 0.0f, frameMs = 0.0f;
    bool showFps = false;
    std::string line;                    // state of the body for tuning, e.g. "Slide 7.4 m/s"
    std::string notice;                  // one-off message such as "movement.json reloaded"
};

class Hud {
public:
    void build(Scene& scene, const std::filesystem::path& fonts);
    void mark(Mark m);
    void hurt(float angle, float damage); // from where, radians clockwise from ahead
    void update(const HudState& s, float dt);
    void setVisible(bool visible);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

// The first screen and the pause screen are the same list of buttons.
struct MenuActions {
    std::function<void()> resume, restart, quit, toMenu;
    std::function<void(Area)> go;
    std::function<void(float)> sensitivity, volume;
    std::function<void()> changed; // a setting was moved
};
class Menu {
public:
    void build(Scene& scene, const std::filesystem::path& fonts, bool mainMenu, MenuActions actions, const ControlSettings& settings);
    void show(bool visible);
    bool visible() const;
    void update(float dt); // keyboard and pad focus

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
