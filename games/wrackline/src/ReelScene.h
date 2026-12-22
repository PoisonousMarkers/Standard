#pragma once
// Plays the same short run through the yard every time and saves every picture of it, sixty for each
// second of the game however slow the machine is. For looking at how the player moves, and for putting
// two ways of moving side by side (MotionTuning in Tuning.h); tools/reel.sh makes the videos.
//   wrackline --reel <folder> [--old] [--side] [--size W H]
//   --old    the movement as in version 3, else the new one
//   --side   seen from beside the player, feet and all, else through the game's own camera
// The parts of the run and when they start go to the log and stand in the pictures.
#include "Effects.h"
#include "PlayerModel.h"
#include "Show.h"

namespace wl {

class ReelScene : public Scene {
public:
    ReelScene(std::string folder, bool old, bool side) : m_folder(std::move(folder)), m_old(old), m_side(side) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;

private:
    void begin(size_t part);
    void watch(const vec3& feet, float dt); // the camera of --side

    std::string m_folder;
    bool m_old, m_side;
    Tuning m_tuning;
    Art m_art;
    Show m_show;
    std::unique_ptr<Sim> m_sim;
    PlayerModel m_player;
    Effects m_effects;
    std::vector<FxEvent> m_shown;
    PlayerInput m_input;
    size_t m_part = 0;
    int m_step = 0;      // of this part
    int m_settle = 0;    // steps left before the pictures (go on)
    int m_pictures = 0;  // saved so far
    bool m_done = false;
    vec2 m_watched{0.0f}; // height and z the side camera is at
};

} // namespace wl
