#pragma once
// Any robot file in the light of the game, before there is code that plays it: joints turned by hand, pieces hidden or
// broken off, and the hit shapes from the .json beside the .glb drawn over it. For model makers and for screenshots:
//   wrackline --model stage-03/skua   the file, below assets/models
//     [--turn "gun=x:10,turret=y:30"] joints, in degrees about their own x, y or z, or about any axis: "wing_L=0.4/0.8/0.3:90"
//     [--pose NAME]                   one of the "poses" in the .json
//     [--spin "fan_FL=y:900"]         the same, a second
//     [--glow "part_coil_1=3,..."]    glowing red with this power
//     [--drive M/S]                   its belts and wheels run ("tracks" in the .json)
//     [--hide "part_fan_FR,..."]      not there
//     [--break "part_gun,..."]        comes loose 20 steps in, and falls
//     [--scars FILE]                  a second model on the same joints: what shows once something is off
//     [--lift M] [--beside NAME]      so far above the ground; another model of the same folder beside it
//     [--outlines] [--steps N] [--eye X Y Z --look X Y Z --fov N] [--no-shadows]   as with --fit
#include "Breakup.h"
#include "FitScene.h"

namespace wl {

struct ModelOptions {
    std::string file, turn, spin, hide, breaks, scars, beside, pose, glow;
    float lift = 0.0f, drive = 0.0f;
    int steps = 0;
    bool outlines = false;
    FitScene::View view;
};

class ModelScene : public Scene {
public:
    explicit ModelScene(ModelOptions options) : m_options(std::move(options)) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    struct Turn {
        std::string joint;
        vec3 axis{0, 1, 0};
        float degrees = 0.0f;
    };
    static std::vector<std::string> list(const std::string& text);
    static std::vector<Turn> turns(const std::string& text);
    Entity stand(const ModelRef& model, const vec3& at); // every joint a node of its own
    Entity joint(const std::string& name);
    void runBelts(float metres);
    void aimRams();
    void breakOff();

    ModelOptions m_options;
    int m_steps = 0;
    Tuning m_tuning;
    Art m_art;
    RobotContext m_context;
    std::mt19937 m_rng{1};
    std::vector<FxEvent> m_fx;
    ModelRef m_scars;
    Entity m_model = kNullEntity;
    std::vector<Turn> m_turns, m_spins;
    std::vector<Entity> m_hanging;
    struct Run {
        Entity joint = kNullEntity;
        vec3 rest{0.0f}, slides{0.0f}; // a straight run slides by less than one plate and jumps back unseen, as all plates are alike
        float radius = 0.0f, pitch = 0.0f; // a bend turns the same way; a wheel (no pitch) simply turns
    };
    std::vector<Run> m_runs;
    struct Ram {
        Entity a = kNullEntity, b = kNullEntity;
        vec3 rest{0.0f}; // from a to b as built
    };
    std::vector<Ram> m_rams; // two halves that always point at each other ("aim" in the .json)
    struct Hit {
        std::string part, joint;
        std::string shape; // box, disc (standing along y), wheel (lying along x), ball
        vec3 at{0.0f}, size{1.0f}, turn{0.0f};
    };
    std::vector<Hit> m_hits;
};

} // namespace wl
