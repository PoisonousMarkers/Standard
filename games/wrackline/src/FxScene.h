#pragma once
// Every effect by itself, played from its first moment, with pictures of it at set times:
//   wrackline --fx <folder> [--part N] [--size W H]
// The pictures are called <number>_<name>_<ms>.png; tools/fx_sheet.py puts them side by side. For judging how an effect
// moves without playing for it. It is played in the yard, by the real simulation where one belongs to it.
#include "Effects.h"
#include "GadgetView.h"
#include "PlayerModel.h"
#include "RocketView.h"

namespace wl {

class FxScene : public Scene {
public:
    FxScene(std::string folder, int only) : m_folder(std::move(folder)), m_only(only) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    void begin();
    void look(const vec3& eye, const vec3& at, float fov);

    std::string m_folder;
    int m_only = -1;
    Tuning m_tuning;
    Art m_art;
    std::unique_ptr<Sim> m_sim;
    PlayerModel m_player;
    Effects m_effects;
    RocketView m_rocketView;
    Rockets m_rockets;
    Entity m_wall = kNullEntity, m_plate = kNullEntity;
    std::vector<FxEvent> m_shown;
    PlayerInput m_input;
    size_t m_part = 0;
    int m_step = -1;    // of this part; below 0 the picture settles
    size_t m_taken = 0; // pictures of this part
    bool m_done = false;
};

} // namespace wl
