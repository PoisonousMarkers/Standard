#pragma once
// Checks how a robot's model file fits the game: one robot held in a pose on an empty floor,
// with or without the outlines of what bullets hit. For model makers and for screenshots:
//   wrackline --fit N [--outlines]     1 front, 2 back, 3 louvres open, 4 turret and gun, 5 a bump, 6 shut down, 7 broken, 8 side
//                                      9 and 10 Lark, posed and in pieces; 11 and 12 Bulwark, the same;
//                                      13 shut down through the radiator
//   --steps N                        stops there, N sixtieths of a second in (6, 7, 10, 12 and 13 begin at 20)
#include "Robots.h"

namespace wl {

class FitScene : public Scene {
public:
    FitScene(int pose, bool outlines, int steps) : m_pose(pose), m_until(steps), m_outlines(outlines) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    void standIn(const char* file); // a model without a robot behind it yet
    void pose();
    void takeApart();

    int m_pose, m_until;
    bool m_outlines;
    int m_steps = 0;
    Tuning m_tuning;
    Art m_art;
    RobotContext m_context;
    std::mt19937 m_rng{1};
    std::vector<FxEvent> m_fx;
    std::unique_ptr<Robot> m_robot;
    Entity m_model = kNullEntity;
    std::vector<Entity> m_hanging;
};

} // namespace wl
