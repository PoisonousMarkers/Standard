#pragma once
// A raid on the screen: reads the devices, runs RaidSim on the grey ground, shows it with simple
// boxes, and keeps the file that a raid is saved in. The rules are in Raid.h, the numbers in
// RaidRules.h; the pack, the tide and the machines are stand-ins (RaidParts.h, RaidMachines.h).
#include "PlayerModel.h"
#include "RaidHud.h"
#include "RaidSim.h"

namespace wl {

struct RaidOptions {
    bool selftest = false;
    int shot = 0; // a staged moment for screenshots, 1..12, or 13..19 for a site from above; nothing is read or saved
};

class RaidScene : public Scene {
public:
    explicit RaidScene(RaidOptions o) : m_options(o) {}
    void onEnter() override;
    void onExit() override;
    void onQuit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    enum class Page { Start, Play, Pause, Ending, End }; // Ending: a moment to see it before the last page

    void look();
    void loadControls();

    // Pages and what their buttons do
    void openStart(bool keepFocus = false);
    void openPause();
    void openEnd();
    void play();
    void setOut(RaidSim::Kit kit);
    void goOn();
    void halt(Page page); // nothing moves behind a page
    bool playing() const { return m_page == Page::Play || m_page == Page::Ending; }

    void save();
    void finish(); // the raid has just ended
    void gather(); // devices to m_input, once a frame, before the first step that needs it
    void takeEvents();

    // What stands on the ground
    struct Prop {
        Entity root = kNullEntity;
        std::vector<Entity> pieces;
    };
    Prop prop(const vec3& at);
    Entity piece(Prop& p, const MeshRef& mesh, const vec3& at, const vec3& size, u32 colour, bool lit = false);
    void solid(const vec3& at, const vec3& size);
    void put(Prop& p, const vec3& at, bool visible, bool jump, float yaw = 0.0f);
    void buildProps();
    void placeProps(bool jump); // jump: no smooth way from where they were

    void draw(float alpha, float dt);
    void updateHud(float dt);
    float angleTo(const vec3& p) const; // radians clockwise from straight ahead
    void stage();        // --raid-shot
    void selftestStep(); // --selftest

    RaidOptions m_options;
    Tuning m_tuning;
    RaidRules m_rules;
    Art m_art;
    std::unique_ptr<RaidSim> m_sim;
    std::unique_ptr<RaidStore> m_store; // none for screenshots
    RaidProfile m_profile;
    PlayerModel m_player;
    RaidHud m_hud;
    RaidPages m_pages;

    Page m_page = Page::Start;
    PlayerInput m_input;
    bool m_use = false, m_skip = false, m_hurt = false;
    u64 m_gathered = ~u64(0); // frame the devices were last read on
    bool m_sprintOn = false, m_crouchWas = false, m_hadFocus = false;
    std::string m_saveError, m_error; // m_error: said once, on the start page
    float m_sinceSave = 0.0f, m_ending = 0.0f, m_healthWas = 0.0f, m_menuTime = 0.0f;
    std::optional<RaidResult> m_result;
    bool m_freeKit = false, m_oldPackGone = false;
    int m_oldPackRaid = 0;

    Entity m_water = kNullEntity;
    Prop m_gateLamp;
    std::vector<Prop> m_exitProps; // by exit: the buoy; the hatch and the gate have fixed ones
    std::vector<Prop> m_rides;     // by exit: the car or the boat
    std::vector<Prop> m_lootProps, m_machineProps;
    Prop m_packProp;

    // self-test
    int m_phase = 0, m_phaseStart = 0, m_frame = 0, m_failures = 0, m_round = 0, m_sub = 0;
    std::vector<std::pair<int, int>> m_releases; // key, frame it is let go on
    u64 m_stepsWas = 0;
    double m_secondsWas = 0.0, m_phaseTime = 0.0;
    float m_waterWas = 0.0f;
    vec3 m_feetWas{0.0f};
    Json m_resumed;
};

} // namespace wl
