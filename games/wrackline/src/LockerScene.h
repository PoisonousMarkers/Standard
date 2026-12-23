#pragma once
// Pictures of the Locker's fight, for screenshots and for model makers: the real rules on the real
// ground, seen by a free camera, and held still at the right moment.
//   wrackline --locker N   1 the warning, over its raised pod; 2 the sweep from the side; 3 it reloads, you behind it;
//                          4 the wreck; 5 the warning from your end; 6 a pod shot off; 7 the wreck after a kill through the core;
//                          8 the whole ground from above; 9 its rockets stopped by cover of 1.2 m
//   --steps N              holds N sixtieths of a second after the picture appears, instead of at its own moment
// The log says how many frames it took: --frames has to be more than that.
#include "Effects.h"
#include "Locker.h"
#include "PlayerModel.h"
#include "RobotSigns.h"
#include "RocketView.h"

namespace wl {

class LockerScene : public Scene {
public:
    LockerScene(int picture, int steps, bool pass02) : m_picture(picture), m_until(steps), m_pass02(pass02) {}
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    void look();
    void view();         // puts the camera where the picture wants it
    Robot* robot() const;
    bool begins() const; // what comes before is not shown
    void stage();        // as it begins
    bool moment() const; // the one to hold
    void hold();
    void step(float dt);
    void facesIt();
    void shoot(const char* part, float damage, const vec3& from); // from: on its hull, x right, z back

    int m_picture, m_until;
    bool m_pass02, m_shows = false, m_held = false;
    int m_steps = 0, m_shown = 0; // all of them; since it can be seen
    int m_bursts = 0, m_sinceBurst = 1000, m_near = 0; // near: close to you
    Tuning m_tuning;
    Art m_art;
    std::unique_ptr<Sim> m_sim;
    PlayerInput m_input;
    PlayerModel m_player;
    Effects m_effects;
    RocketView m_rocketView;
    RobotSigns m_signs;
    std::vector<FxEvent> m_fx;
};

} // namespace wl
