#pragma once
// Checks how a robot's model file fits the game: one robot held in a pose on an empty floor,
// with or without the outlines of what bullets hit. For model makers and for screenshots:
//   wrackline --fit N [--outlines]     1 front, 2 back, 3 louvres open, 4 turret and gun, 5 a bump, 6 shut down, 7 broken, 8 side
//                                      9 and 10 Lark, posed and in pieces; 11 and 12 Bulwark, the same;
//                                      13 shut down through the radiator; 14 the Lark as it flies, 15 with a fan shot off, 16 shot down;
//                                      17 the Picker, 18 broken, 19 shut down, 20 shut down through its battery;
//                                      21 the Bulwark, 22 its back with the louvres open, 23 broken, 24 shut down, 25 through a radiator
//                                      26 to 28 the player aiming each gun, 29 to 31 reloading it, 32 to 34 carrying it, 35 to 40 the first six from the left;
//                                      41 crouched, 42 creeping, 43 running, 44 sprinting, 45 sliding, 46 rolling, 47 climbing, 48 swimming, 49 bandaging,
//                                      50 aiming up, 51 down, 52 in the air, 53 changing guns, 54 dead, 55 on the left shoulder,
//                                      56 to 58 each gun from the right shoulder to the left (with --pass-02: box guns)
//                                      59 changing a part of a gun in four seconds: --swap ID, with --mods ID,ID on it before
//   --eye X Y Z --look X Y Z [--fov N]   from there instead, for a close look at one place
//   --no-shadows                     tells a pattern in the shadows from one in the model
//                                      60 a stim, from its start
//                                      61 a Drover that sees you and fires bursts, 62 a Picker while you walk round it, 63 a Lark that hovers over you: awake, up to --steps N
//                                      64 a Locker, broken, 65 shut down, 66 shut down through its core; 67 a Bulwark that sees you and fires, 68 with you behind it: awake
//   --wears BPV                      with quiet boots (1), pack 0 to 3, vest 0 to 3 (3: the light one, spent); 20 is how it starts
//   --steps N                        stops there, N sixtieths of a second in (what breaks breaks at 20)
#include "GunParts.h"
#include "RobotSigns.h"

namespace wl {

class FitScene : public Scene {
public:
    struct View {
        vec3 eye{0.0f}, look{0.0f};
        float fov = 0.0f; // degrees; 0: the pose's own view
        bool shadows = true;
        int wears = 20;   // boots, pack 0..3, vest: 0 none, 1 and 2 the two, 3 the first when it is spent
        std::string looks = {}; // --looks: "helmet=runner,plates=rust"
    };
    FitScene(int pose, bool outlines, int steps, bool pass02, const View& view, std::string mods = {}, std::string swap = {})
        : m_pose(pose), m_until(steps), m_outlines(outlines), m_pass02(pass02), m_view(view), m_mods(std::move(mods)), m_swap(std::move(swap)) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;

private:
    void standIn(const ModelRef& model); // a model without a robot behind it yet
    void pose();
    void shoot(const char* part, const vec3& at, const vec3& direction);
    vec3 m_look{0.0f, 0.82f, 0.0f};
    void takeApart();
    bool awake() const { return (m_pose >= 61 && m_pose <= 63) || m_pose == 67 || m_pose == 68; } // it does what it does in a raid, on the spot
    bool locker() const { return m_pose >= 64 && m_pose <= 66; }
    void player(float dt);

    int m_pose, m_until;
    bool m_outlines, m_pass02;
    View m_view;
    int m_steps = 0;
    Tuning m_tuning;
    Art m_art;
    RobotContext m_context;
    std::mt19937 m_rng{1};
    std::vector<FxEvent> m_fx;
    std::unique_ptr<Robot> m_robot;
    Entity m_model = kNullEntity;
    PlayerModel m_player;
    std::string m_mods, m_swap; // ids of gun mods: on the guns, and going on
    int m_gun = -1;             // the gun to show, when --mods names one; -1: the one of the pose
    GunLoadout m_loadout{m_tuning};
    GunParts m_parts;
    std::vector<Entity> m_hanging;
    RobotSigns m_signs;
};

} // namespace wl
