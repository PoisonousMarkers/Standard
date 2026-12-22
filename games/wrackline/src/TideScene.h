#pragma once
// The tide test ground with a screen (TideGround.h): walk or fly over it, speed the tide up,
// jump to any moment, and try both kinds of creek.
//   wrackline --tide                 today's creeks
//   wrackline --tide --tide-creeks   creeks that fill first (K swaps them while it runs)
//   wrackline --tide --shot N        a staged moment for screenshots, 1..8 (with --frames / --capture)
//   wrackline --tide --measure       what the 900 m sea costs, in the log (add --novsync)
//   wrackline --tide --selftest      presses real keys; exits 0 / 1
#include "Camera.h"
#include "TideGround.h"
#include <nlohmann/json.hpp>

namespace wl {

struct TideOptions {
    bool creeksFirst = false;
    bool selftest = false, measure = false;
    int shot = -1;
    nlohmann::ordered_json resume; // what another TideScene was doing: its onSave
    int selftestPhase = 0;
};

class TideScene : public Scene {
public:
    explicit TideScene(TideOptions o) : m_options(std::move(o)) {}
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void onSave(SaveData& data) override;
    void onLoad(const SaveData& data) override;

    struct Hud; // the text over the picture, in TideScene.cpp

private:
    void look();
    void keys();
    void pause(bool on);
    void setTime(float minutes); // of the design's 25 minute raid
    void walkTo(const vec3& feet, float yaw);
    void toOtherCreeks(nlohmann::ordered_json resume);
    nlohmann::ordered_json state() const;
    void resume(const nlohmann::ordered_json& s);
    void stage();
    void selftest();
    void measure();
    void updateHud();

    TideOptions m_options;
    Tuning m_tuning;
    Art m_art;
    TideDrill m_drill;
    std::unique_ptr<PlayerMotor> m_motor;
    CameraRig m_rig;
    Entity m_player = kNullEntity, m_figure = kNullEntity;
    Hud* m_hud = nullptr;

    float m_yaw = 0.0f, m_pitch = -0.1f;
    vec3 m_eye{0.0f}; // of the free camera
    bool m_fly = false, m_paused = false, m_mesh = false, m_sea = true;
    int m_speed = 1;  // times the tide and the machines run faster; you don't
    size_t m_visit = 0;
    std::string m_notice;
    float m_noticeTime = 0.0f;

    // self-test and measurement
    Key m_tapped{};
    int m_phase = 0, m_phaseFrames = 0, m_phaseSteps = 0, m_failures = 0;
    double m_before = 0.0;
    std::vector<vec3> m_were;
    vec3 m_wasAt{0.0f};
    struct Cost {
        double frame = 0.0, fluid = 0.0, gpu = 0.0;
        int frames = 0, gpuFrames = 0;
        u64 lastGpu = 0;
        std::vector<std::pair<std::string, double>> passes;
    };
    std::array<Cost, 3> m_costs;
};

} // namespace wl
