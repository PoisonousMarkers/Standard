#pragma once
// Pictures of the Gantry's fight, for screenshots and for model makers: the real rules on the raid's
// own ground at 6:00, seen by a free camera, and held still at the right moment.
//   wrackline --gantry N   1 on its round; 2 just before the beam, from in front; 3 the beam; 4 all eighteen in the air, from above;
//                          5 on its knees, from behind; 6 the wreck; 7 the wreck after a kill through the core;
//                          8 its far missiles, from your end; 9 under it as it walks; 10 the same and the circle, from in it
//   --steps N              holds N sixtieths of a second after the picture appears, instead of at its own moment
// The log says how many frames it took: --frames has to be more than that.
#include "Effects.h"
#include "Gantry.h"
#include "GantryView.h"
#include "PlayerModel.h"
#include "RaidGround.h"
#include "RobotSigns.h"
#include "RocketView.h"

namespace wl {

class GantryScene : public Scene {
public:
    GantryScene(int picture, int steps) : m_picture(picture), m_until(steps) {}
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
    void shoot(const char* part, float damage);
    vec3 beside(const vec3& p) const; // x right of it, y over the ground there, z behind it

    int m_picture, m_until;
    bool m_shows = false, m_held = false;
    int m_steps = 0, m_shown = 0; // all of them; since it can be seen
    Tuning m_tuning;
    Art m_art;
    RaidGround m_ground;
    TideClock m_tide;
    std::unique_ptr<Sim> m_sim;
    PlayerInput m_input;
    PlayerModel m_player;
    Effects m_effects;
    RocketView m_rocketView;
    GantryView m_gantryView;
    RobotSigns m_signs;
    std::vector<FxEvent> m_fx;
};

} // namespace wl
