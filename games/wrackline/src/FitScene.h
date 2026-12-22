#pragma once
// Checks how a robot's model file fits the game: one robot held in a pose on an empty floor,
// with or without the outlines of what bullets hit. For model makers and for screenshots:
//   wrackline --fit N [--outlines]     1 front, 2 back, 3 louvres open, 4 turret and gun, 5 a bump, 6 shut down, 7 broken, 8 side
#include "Robots.h"

namespace wl {

class FitScene : public Scene {
public:
    FitScene(int pose, bool outlines) : m_pose(pose), m_outlines(outlines) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    int m_pose;
    bool m_outlines;
    int m_steps = 0;
    Tuning m_tuning;
    Art m_art;
    RobotContext m_context;
    std::mt19937 m_rng{1};
    std::vector<FxEvent> m_fx;
    std::unique_ptr<Robot> m_robot;
};

} // namespace wl
