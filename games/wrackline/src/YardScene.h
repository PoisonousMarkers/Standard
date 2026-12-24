#pragma once
// The playable test: reads the devices, runs the simulation and shows it.
#include "Effects.h"
#include "GroundMist.h"
#include "GadgetView.h"
#include "LineGunView.h"
#include "GantryView.h"
#include "GunSheet.h"
#include "Graphics.h"
#include "GunParts.h"
#include "Hud.h"
#include "PlayerModel.h"
#include "RobotSigns.h"
#include "RocketView.h"
#include "SettingsPage.h"
#include "ScreenFx.h"
#include "Show.h"
#include "Sounds.h"
#include "Soundscape.h"
#include "Weather.h"
#include <map>
#include <memory>

namespace wl {

class Campaign;

struct Options {
    bool selftest = false;
    int area = -1; // skip the menu and start here (0..7)
    int shot = -1; // a staged moment for screenshots
    std::optional<float> beside; // --beside: the player seen from this many degrees round them, 0 from behind, for a picture
    bool pass02 = false; // the robot models before Stage 03
    bool greyPlayer = false; // boxes instead of the player's model
    bool gadgets = false; // the gadgets, and the rules for what machines hear
    bool bench = false; // open the parts of the gun at once
    std::string mods;   // ids of gun mods to start with, with commas between
    std::string swap;   // with bench: the part to put on at once
    bool panel = false; // F1 opens the slider panel (only said in the menu here)
    int weather = -1;   // for pictures: a WeatherKind instead of the raid's own,
    float skyAt = -1.0f; // and the sky as it is at this share of a raid
    std::optional<GraphicsSettings> graphics; // --quality: instead of the player's own, which stay in the file
    std::string looks;         // --looks: how the player looks, "helmet=runner,plates=rust"
    std::string screen;        // --screen: a screen effect held for a picture (ScreenFx::hold)
    bool graphicsPage = false; // for a picture: the graphics' page is open in the menu
    u64 seed = 0;       // of the next new game; 0: another one each time
};
extern int g_exitCode; // set by --selftest
TextureRef gridTexture(Renderer& r); // the yard's floors and walls: a line every metre

// The yard's light and picture, and what it is drawn with. The reel (ReelScene.h) uses the same.
void yardLook(Scene& scene);
void yardArt(Renderer& r, Art& art, bool pass02);

class YardScene : public Scene {
public:
    explicit YardScene(Options o) : m_options(o) {}
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;

    // For the slider panel: the live values once they are loaded, and who has the mouse.
    virtual Tuning* tuning() { return m_sim ? &m_tuning : nullptr; }
    virtual bool wantsMouse() const { return m_sim && !menuOpen() && !m_partsPage.visible(); }
    void setGraphics(const GraphicsSettings& g); // at once; what is in the file stays (GraphicsBench.h)
    bool atMainMenu() const { return m_mainMenu.visible(); }

protected: // for scenes that add to this one
    virtual Dress looks() const;     // of the player
    virtual Sim& makeSim(u32 seed);  // builds the ground too
    virtual void opened();           // everything is built: what comes first
    virtual bool restarts() const { return true; } // F5 starts the area over
    virtual bool testKeys() const { return true; } // F2 frames a second, F4 and F6 the old movement and reload
    void buildMenus();
    void enterGame(const std::string& notice);
    void watchTuning();
    void loadGunMods(const std::string& text); // gun_mods.json
    void loadGunLevels(const std::string& text);
    virtual bool partsShown() const { return false; } // the pack shows how far a change of a part is
    virtual void openParts(); // of the gun in your hands
    void openSettings(); // over whatever page is open: the menus' and a raid's
    void loadGraphics();
    void useGraphics(); // m_graphics changed: the renderer and all effects follow
    virtual SkyClock skyClock() const { return {}; }
    GraphicsActions graphicsActions(); // for the pages that change them
    void saveGraphics();
    void gather();      // devices to m_input, once a frame, before the first step that needs it
    void play(Area a);
    virtual void openMenu(bool mainMenu);
    virtual void closeMenus();
    void takeMouse(); // the game has the devices again, without what was pressed on a page
    virtual Soundscape::Place soundPlace() const { return m_mainMenu.visible() ? Soundscape::Place::Menu : menuOpen() ? Soundscape::Place::Paused : Soundscape::Place::Playing; }
    virtual Sounds::Tail shotTail() const { return m_soundscape.indoors() ? Sounds::Tail::Hall : Sounds::Tail::Open; } // what a shot rings with here
    virtual bool menuOpen() const { return m_mainMenu.visible() || m_pauseMenu.visible(); }
    void stepped();     // after a step: what happened is shown, what was pressed is used up
    virtual void draw(float alpha, float dt); // figure, tracers, camera
    virtual void dress(PlayerPose&) const {}       // pack and boots, where there is a kit; the vest is the simulation's
    virtual void dressPose(PlayerPose&, float) {} // what else the figure is busy with
    virtual void updateHud(float dt);
    virtual void fillHud(HudState&) {}  // what a scene has to add, last: the pack, and what the use key does
    virtual bool useTaken() const { return false; }  // the use key has something else to do than cut or tip
    virtual bool handsFull() const { return false; } // a page of what you carry is open: no aim and no gadgets under it
    virtual bool keysTaken() const { return false; } // something else is open and has the letters: G is not for the parts then
    vec2 toScreen(const vec3& p) const;
    // For the display, all of one moment, the one that is drawn: where you are between two steps, and what you see.
    std::optional<vec2> inFront(const vec3& p) const; // pixels, also past the edges; none: behind the camera
    float bearing(const vec3& p) const;  // radians clockwise from straight ahead
    float metresTo(const vec3& p) const { return glm::length(p - m_view.feet); }
    bool inSight(int id, const vec3& p); // in the picture and nothing before it; looked up a few times a frame
    std::string useKey(bool tap = false) const; // "E"; on a pad "Hold X", or "X" where a tap is enough
    void clearShow();   // nothing of before flies about
    void stage();       // --shot
    void stageStep();   // the ones with gadgets go on
    bool aimLineAt(LineOn what); // turns to it; false: none can be hit from here
    void stageMarks();  // 40 and up: marks on walls and machines (MarkShots.cpp)
    virtual void viewMarks(); // from where
    virtual void selftestStep(); // --selftest

    Options m_options;
    Tuning m_tuning;
    Art m_art;
    Show m_show;
    std::unique_ptr<Sim> m_yardSim;
    Sim* m_sim = nullptr; // that one, or the one of a scene that has its own
    PlayerModel m_player;
    GraphicsSettings m_graphics, m_ownGraphics; // in use; and the player's, for the file
    Weather m_weather;
    ScreenFx m_screenFx;
    Effects m_effects;
    GroundMist m_mist;
    GadgetView m_gadgetView;
    LineGunView m_lineView;
    bool m_lineOnIt = false; // of a picture: the wheel is under the dot
    float m_useHold = 0.0f; // how long X has been down on a gamepad
    float m_healHold = 0.0f; // and D-pad down
    RocketView m_rocketView;
    GantryView m_gantryView;
    RobotSigns m_signs;
    Sounds m_sounds;
    Soundscape m_soundscape;
    Hud m_hud;
    vec2 m_figureFrom{0.0f}, m_figureTo{0.0f}; // pixels: the box your figure is in, see HudState
    Menu m_mainMenu, m_pauseMenu;
    std::shared_ptr<Campaign> m_campaign; // the game that the main menu offers
    std::string m_gameNote;               // what there was to say when it was read
    SettingsPage m_settings;
    PartsPage m_partsPage; // the parts of a gun, out of nowhere: where there is no pack
    PartBar m_partBar;
    GunParts m_parts;
    float m_partsHealth = 0.0f; // when that page was opened
    int m_partsGun = -1; // named in --mods: its parts can be looked at though it is not carried

    PlayerInput m_input;
    u64 m_gathered = ~u64(0); // frame the devices were last read on
    bool m_fireWas = false, m_fireReady = true, m_sprintOn = false, m_aimOn = false, m_aimWas = false, m_crouchWas = false;
    bool m_showInfo = true, m_showGpu = false, m_hadFocus = false;
    float m_reloadHold = 0.0f;
    std::string m_notice;
    struct Seen {
        vec3 feet{0.0f}, eye{0.0f};
        float yaw = 0.0f, alpha = 1.0f;
    } m_view;                              // by draw()
    std::map<int, bool> m_sights;          // robots, by their number: whether you see them
    int m_looks = 0, m_lookFrom = 0;       // looked up in this frame; and which of them is the first in the next
    std::vector<FxEvent> m_shown;
    std::vector<Mark> m_marks;
    float m_shake = 0.0f, m_menuTime = 0.0f, m_gpuMs = 0.0f;
    std::vector<WatchId> m_watches;

    // self-test
    int m_step = 0, m_phase = 0, m_phaseStart = 0, m_failures = 0;
    u64 m_pressFrame = 0, m_heldUntil = 0; // frames
    int m_waited = 0;
    bool m_fired = false, m_paused = false;
    int m_stageStep = 0; // steps since a staged moment began
    float m_before = 0.0f;
    u32 m_seen = 0;
};

} // namespace wl
