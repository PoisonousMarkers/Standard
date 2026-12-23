// How evenly one move runs into the next: the largest change of speed from one step to the
// next, in m/s, for the body, for the camera and for any piece of the drawn figure.
#include "PlayerModel.h"
#include "Sim.h"
#include "Skeletons.h"
#include <doctest/doctest.h>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct Flow {
    World world, stage;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerModel model;
    PlayerInput in;
    std::vector<vec3> pieces, moved;
    vec3 feet{0.0f}, eye{0.0f}, feetV{0.0f}, eyeV{0.0f};
    int known = 0;
    float body = 0.0f, view = 0.0f, figure = 0.0f; // worst so far: m/s, m/s, m/s

    Flow(const vec3& at, float yaw, bool models = false) {
        if (models) {
            const auto load = [](const char* name) { return bonesOf(modelFile(name), name); };
            art.player = load("wracker");
            art.guns = {load("halyard"), load("scupper"), load("bodkin")};
        }
        model.build(stage, art);
        sim.start(wl::Area::Course);
        sim.motor().teleport(at);
        sim.setLook(yaw, 0.0f);
        run(40);
        body = view = figure = 0.0f;
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) step();
    }
    void step() {
        sim.look(vec2(0.0f), in.fireHeld, kDt);
        sim.step(in, kDt);
        physics.step(kDt);
        world.flushDestroyed();
        sim.fx.clear();
        sim.marks.clear();
        in.jumpPressed = in.crouchPressed = in.rollPressed = in.healPressed = false;
        in.selectWeapon = -1;

        const PlayerMotor& motor = sim.motor();
        PlayerPose p = playerPose(sim, 1.0f);
        model.pose(p, kDt);
        std::vector<vec3> now;
        for (const Entity e : stage.view<Transform, NoInterpolation>()) now.push_back(stage.get<Transform>(e).position - motor.feet());
        const vec3 f = motor.feet(), c = sim.camera(1.0f).eye;
        const vec3 fv = (f - feet) / kDt, cv = (c - eye) / kDt;
        std::vector<vec3> v(now.size(), vec3(0.0f));
        if (known > 0)
            for (size_t i = 0; i < now.size(); ++i) v[i] = (now[i] - pieces[i]) / kDt;
        if (known > 1) {
            body = std::max(body, glm::length(vec2(fv.x - feetV.x, fv.z - feetV.z)));
            view = std::max(view, glm::length(cv - eyeV));
            for (size_t i = 0; i < now.size(); ++i) figure = std::max(figure, glm::length(v[i] - moved[i]));
        }
        feet = f, eye = c, feetV = fv, eyeV = cv, pieces = now, moved = v;
        ++known;
    }
    void report(const std::string& what, float mostBody, float mostView, float mostFigure) {
        CAPTURE(what);
        CHECK(body < mostBody);
        CHECK(view < mostView);
        CHECK(figure < mostFigure);
        MESSAGE(what << ": body " << body << ", camera " << view << ", figure " << figure);
        body = view = figure = 0.0f;
    }
};
constexpr float kEast = -1.5707963f;
} // namespace

TEST_CASE("one move runs into the next") {
    Flow g({-20, 0, 9}, kEast); // open ground
    g.in.move = {0, 1};
    g.run(40);
    g.report("start to jog", 0.7f, 0.6f, 12.0f);
    g.in.move = {1, 0};
    g.run(40);
    g.report("quarter turn", 1.2f, 0.9f, 12.0f);
    g.in.move = {-1, 0};
    g.run(40);
    g.report("about turn", 1.3f, 1.0f, 12.0f);
    g.in.move = {0, 1};
    g.in.sprint = true;
    g.run(40);
    g.report("into a sprint", 1.3f, 1.0f, 14.0f);
    g.in.move = {0, 0};
    g.in.sprint = false;
    g.run(40);
    g.report("stop from a sprint", 1.0f, 0.8f, 10.0f);

    Flow w({-20, 0, 9}, kEast);
    for (const int gun : {kScupper, kBodkin, kHalyard}) {
        w.in.selectWeapon = gun;
        w.run(60);
        w.report(weaponName(gun), 0.1f, 0.1f, 7.0f);
    }

    Flow s({-30, 0, 9}, kEast);
    s.in.move = {0, 1};
    s.in.sprint = true;
    s.run(60);
    s.body = s.view = s.figure = 0.0f;
    s.in.crouchPressed = true;
    s.run(80);
    s.report("slide, and up into a sprint", 0.8f, 1.0f, 20.0f);
    s.in.rollPressed = true;
    s.run(60);
    s.report("roll in a sprint", 0.3f, 1.0f, 26.0f);
    s.in.move = {0, 0};
    s.in.sprint = false;
    s.run(40);
    s.body = s.view = s.figure = 0.0f;
    s.in.rollPressed = true;
    s.run(60);
    s.report("roll from standing", 1.3f, 1.2f, 20.0f); // 14 when it turned as one ball; now arms and legs have their own ways
    s.in.crouchPressed = true;
    s.run(30);
    s.in.crouchPressed = true;
    s.run(30);
    s.report("crouch and up", 0.1f, 1.0f, 6.0f);
    s.in.jumpPressed = true;
    s.run(80);
    s.report("jump on the spot", 0.1f, 5.5f, 8.0f);

    Flow c({-54, 0, 17}, kEast); // the first hurdles
    c.in.move = {0, 1};
    c.in.sprint = true;
    c.run(30);
    c.body = c.view = c.figure = 0.0f;
    c.in.jumpHeld = true;
    while (c.sim.motor().feet().x < -45.0f && c.known < 600) {
        c.in.jumpPressed = c.sim.motor().feet().x > -47.7f && c.sim.motor().feet().x < -47.4f;
        c.step();
    }
    c.report("vault at a sprint, 0.5 m", 2.0f, 3.0f, 24.0f);
    while (c.sim.motor().feet().x < -39.0f && c.known < 900) {
        c.in.jumpPressed = c.sim.motor().feet().x > -41.7f && c.sim.motor().feet().x < -41.4f;
        c.step();
    }
    c.report("vault at a sprint, 1.0 m", 2.0f, 5.0f, 26.0f);
    while (c.sim.motor().feet().x < -33.0f && c.known < 1200) {
        c.in.jumpPressed = c.sim.motor().feet().x > -35.7f && c.sim.motor().feet().x < -35.4f;
        c.step();
    }
    c.report("vault at a sprint, 1.2 m", 2.0f, 6.0f, 26.0f);
    while (c.sim.motor().feet().x < -25.5f && c.known < 1500) {
        c.in.jumpPressed = c.sim.motor().feet().x > -28.7f && c.sim.motor().feet().x < -28.4f;
        c.step();
    }
    c.report("high climb, 2 m, and down", 4.5f, 5.0f, 26.0f);
}

TEST_CASE("one move runs into the next with the models, whatever the hands are doing") {
    for (const bool slide : {false, true}) {
        Flow g({-30, 0, 9}, kEast, true);
        for (const int gun : {kScupper, kBodkin, kHalyard, kBodkin, kScupper, kHalyard}) {
            if (slide) {
                g.sim.motor().teleport({-30, 0, 9});
                g.in = {};
                g.in.move = {0, 1};
                g.in.sprint = true;
                g.run(60);
                g.in.crouchPressed = true;
                g.run(12);
            } else {
                g.in.aim = true;
                g.run(60);
            }
            g.body = g.view = g.figure = 0.0f;
            g.in.selectWeapon = gun;
            g.run(40);
            g.report(std::string(slide ? "in a slide, to the " : "aiming, to the ") + weaponName(gun), 0.2f, 5.0f, 7.0f);
        }
    }
    Flow g({-30, 0, 9}, kEast, true);
    g.in.aim = true;
    g.run(60);
    g.body = g.view = g.figure = 0.0f;
    g.sim.swapShoulder();
    g.run(60);
    g.report("aiming, to the other shoulder", 0.1f, 5.0f, 10.0f);
    g.in.selectWeapon = kBodkin; // and back again halfway
    g.run(14);
    g.in.selectWeapon = kHalyard;
    g.run(60);
    g.report("a change of mind", 0.1f, 5.0f, 11.0f);
}
