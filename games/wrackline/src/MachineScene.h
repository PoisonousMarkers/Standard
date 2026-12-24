#pragma once
// Films a fight with machines of the second set in the yard's arena, the real rules at work, the same every time.
// For looking at how they move.
//   wrackline --fight Skua[,Rookery...] --film <folder> [--every N] [--from S] [--seconds S] [--cam chase|side|you|top] [--near M]
//             [--shoot "S:part:damage;S:part:damage"] [--strafe] [--calm]
//   --every N    only each Nth of the sixty pictures a second; --from S: seconds that pass before the first
//   --cam        chase: goes along with it, from your side; side: across the line between you; you: over your shoulder
//   --shoot      at S seconds the first of them loses that much there ("core" goes to its body)
//   --strafe     you run to and fro; --calm: you are not there for them to see
// The log says what each of them does, second by second.
#include "Effects.h"
#include "PlayerModel.h"
#include "RobotSigns.h"
#include "RocketView.h"
#include "Show.h"

namespace wl {

class MachineScene : public Scene {
public:
    struct Options {
        std::string kinds, folder, cam = "chase", shoot;
        int every = 6;
        float from = 0.0f, seconds = 8.0f, near = 0.0f;
        bool strafe = false, calm = false;
    };
    explicit MachineScene(Options o) : m_o(std::move(o)) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    static std::vector<RobotKind> kindsIn(const std::string& names); // "Skua,Lurcher"; what it does not know it leaves out

private:
    struct Shot { float at; std::string part; float damage; };
    const Robot* first() const;
    void view(float alpha);

    Options m_o;
    std::vector<Shot> m_shots;
    Tuning m_tuning;
    Art m_art;
    Show m_show;
    std::unique_ptr<Sim> m_sim;
    PlayerModel m_player;
    Effects m_effects;
    RocketView m_rocketView;
    RobotSigns m_signs;
    std::vector<FxEvent> m_shown;
    PlayerInput m_input;
    vec3 m_at{0.0f}, m_eye{0.0f};
    float m_time = 0.0f, m_hurt = 0.0f, m_side = 1.0f;
    int m_frames = 0, m_pictures = 0;
    bool m_seen = false, m_done = false;
};

} // namespace wl
