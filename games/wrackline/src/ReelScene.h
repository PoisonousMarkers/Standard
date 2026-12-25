#pragma once
// Plays the same short run through the yard every time and saves every picture of it, sixty for each
// second of the game however slow the machine is. For looking at how the player moves, and for putting
// two ways of moving side by side (MotionTuning in Tuning.h); tools/reel.sh makes the videos.
//   wrackline --reel <folder> [--old] [--side] [--reloads] [--every N] [--part N] [--size W H]
//   --old    the movement as in version 3, else the new one
//   --side   seen from beside the player, feet and all, else through the game's own camera
//   --reloads  another run: every gun reloaded, on the spot, on the move and broken off. --old is then the reload
//              of version 4 with its five single shells, --side from ahead and to the left; tools/reload-reel.sh
//   --mods ID,ID  with these gun parts fitted
//   --every N  only each Nth picture, for a quick look; --part N only that part, counted from 0
// The parts of the run and when they start go to the log and stand in the pictures.
#include "Effects.h"
#include "GunParts.h"
#include "PlayerModel.h"
#include "Show.h"
#include <algorithm>

namespace wl {

class ReelScene : public Scene {
public:
    struct Options {
        bool old = false, side = false, reloads = false;
        int every = 1, only = -1;
        std::string mods;
    };
    ReelScene(std::string folder, const Options& o) : m_folder(std::move(folder)), m_old(o.old), m_side(o.side), m_reloads(o.reloads), m_every(std::max(o.every, 1)), m_only(o.only), m_mods(o.mods) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;

private:
    void begin(size_t part);
    void beginReload(size_t part);
    void playReload(float dt);
    void watch(const vec3& feet, float dt); // the camera of --side

    std::string m_folder;
    bool m_old, m_side, m_reloads;
    int m_every, m_only, m_frames = 0;
    std::string m_mods;
    Tuning m_tuning;
    Art m_art;
    Show m_show;
    std::unique_ptr<Sim> m_sim;
    PlayerModel m_player;
    GunParts m_parts;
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
