#pragma once
// How the robots show what they are: the lamp that tells their mood (its light, its halo and its rhythm), the
// mouth of a gun that is about to fire, what
// damage does to their skin, and the smoke and sparks of a wreck. Their tracks and scorches are in Marks.h, what
// their wheels throw up and the smoke of a damaged one in Effects.h.
// It only looks at the robots. Nothing here has a body, moves a node or draws from the game's random
// numbers, so a fight runs the same with and without it.
//
//   m_signs.update(*m_sim, world(), camera, alpha, dt); // once a frame, before drawRobotModels()
//   drawRobotModels(world(), renderer, alpha);
//   m_signs.draw(renderer, world(), alpha);
#include "RobotMotes.h"
#include "RobotWounds.h"
#include "Robots.h"
#include <span>

namespace wl {

class Sim;

// The lamp at one moment. White and slow: it works. White and quick: something caught its eye. White and
// going from side to side: it looks for you. Red and steady: it is after you, and brighter still: now.
struct LampSign {
    vec3 colour{1.0f};  // sRGB
    float power = 1.0f; // 0 out .. 1 full; up to 3 for a moment
    float turn = 0.0f;  // radians it looks to the side, left is positive
    bool beam = false;  // a searchlight instead of a glow
};
// inMood and inAttack: seconds since the mood began, and since a warning began; below 0: there is none.
LampSign lampSign(Mood mood, float inMood, float inAttack, float clock);

// The ground they are on. Left empty it is dry and level where they stand.
struct SignsGround {
    std::function<float(const vec3&)> water;
};

class RobotSigns {
public:
    static constexpr size_t kMostLights = 8, kMostSmoking = 5;
    static constexpr float kLightReach = 55.0f, kHaloReach = 160.0f; // m from the camera
    static constexpr float kSmokesAtLeast = 24.0f, kSmokesAtMost = 38.0f; // s

    void build(Renderer& r); // without it only the numbers run, for tests
    void update(const Sim& sim, World& world, const Camera& camera, float alpha, float dt);
    void update(std::span<const Robot* const> robots, World& world, const Camera& camera, const SignsGround& ground, float alpha, float dt);
    void draw(Renderer& r, const World& world, float alpha) const;
    void clear();

    size_t lamps() const { return m_lamps.size(); }
    size_t lights() const { return m_lights; }
    size_t charges() const { return m_charges.size(); }
    const RobotMotes& motes() const { return m_motes; }
    static float smokesFor(int robot); // s

private:
    struct Record { // of one robot, from one frame to the next
        int id = 0;
        Entity root = kNullEntity;
        Mood mood = Mood::Working;
        float inMood = 100.0f, inAttack = -1.0f, clock = 0.0f;
        bool seen = false, dead = false;
        float deadFor = 0.0f;
        int hidden = -1;
        std::vector<Torn> torn;
        std::vector<float> tornFor; // s
        float nextSpark = 0.0f, smoke = 0.0f, ember = 0.0f;
    };
    struct Lamp {
        vec3 at{0.0f}, way{0, 0, -1};
        LampSign sign;
        float away = 0.0f, size = 1.0f; // of the machine
        float shines = 1.0f; // on what is round it, of the usual
        int id = 0;
        bool low = false; // so close to the ground that a light all round would shine through the hull onto it
    };
    Record& recordOf(const Robot& robot);
    // The mouth of a gun that charges up: a red light in it that grows until it fires.
    struct Charge {
        vec3 at{0.0f}, way{0, 0, -1};
        float power = 0.0f, away = 0.0f; // 0..1; m from the camera
    };
    void lamp(const Robot& robot, Record& r, World& world, const vec3& eye, float alpha, float dt);
    void skin(const Robot& robot, Record& r, World& world, float dt);
    void wreck(const Robot& robot, Record& r, World& world, const SignsGround& ground, float alpha, float dt);
    void sparks(const vec3& at, const vec3& way, int count, const vec3& colour);

    std::vector<Record> m_records;
    std::vector<Lamp> m_lamps; // the nearest first
    std::vector<Charge> m_charges;
    size_t m_lights = 0;       // of those, how many light up what is round them
    RobotMotes m_motes;
    TextureRef m_halo, m_soot;
    std::array<MeshRef, 3> m_tornMesh;
    MeshRef m_sootMesh;
    bool m_built = false;
};

} // namespace wl
