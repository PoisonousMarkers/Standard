#pragma once
// The Gantry, the boss: a crane 14 m high that walks its own round on four legs. You can go in under
// it, and that is where its beam burns; its core is on its back, out of easy reach until a leg breaks
// and it kneels. It needs no navmesh: its round is straight lines between places with room for it, and
// each foot finds its own ground.
// Nodes and part names are those of models/stage-03/gantry.glb.
#include "Robots.h"

namespace wl {

class Rockets;

class Gantry {
public:
    enum class Stage {
        Walks, // its round, or closer to you; missiles only, if you are far away
        Ring,  // stands still, the ring under it is lit and the circle marked
        Beam,  // it burns, and the ring creeps after you
        Kneels // a leg broke
    };
    // Its day: the other way round from every other machine, it leaves for the deep and not the heights.
    enum class Day { Early, Rounds, Leaves, Gone };
    static constexpr int kLegs = 4, kBank = 9, kMissiles = 2 * kBank;

    static void build(Robot& r, RobotContext& c);
    void step(Robot& r, RobotContext& c, float dt);
    void loses(Robot& r, RobotContext& c, int part);
    void dies(Robot& r, RobotContext& c);
    void shutsDown(Robot& r, RobotContext& c, float dt);
    void startWithTide(Robot& r, RobotContext& c);
    // For a save in the middle of a raid, as with the Locker: missiles that have not left come back
    // with their marks, those in the air don't.
    Json save() const;
    bool load(const Json& j);             // false when the data is not a Gantry's; then it is as it was
    void loaded(Robot& r, RobotContext& c); // everything about its body that follows from that
    void poseNow(Robot& r, RobotContext& c) { pose(r, c); }

    Stage stage() const { return m_stage; }
    float stageTime() const { return m_time; }
    Day day() const { return m_day; }
    const vec3& ring() const { return m_ring; } // its middle, on the ground
    bool ringLit() const { return m_stage == Stage::Ring || m_stage == Stage::Beam; }
    bool burns() const { return m_stage == Stage::Beam; }
    vec3 beamEnd() const { return m_beamEnd; } // on the ring, or on the roof that stops it
    int salvo() const { return m_salvo; }     // its last one's number in Rockets
    int legsLost() const { return m_lost; }
    float pace(const GantryTuning& t) const { return t.speed * (legsLost() > 0 ? t.limps : 1.0f); } // m/s
    float lowered() const { return m_drop; }  // m, of kneeling
    bool hears(const Robot& r) const { return m_day == Day::Rounds && m_stage != Stage::Kneels && !r.dead(); }
    float look() const { return m_look; }     // radians its turret has turned to you, on the bridge
    vec3 speed() const { return m_speed; }
    vec3 foot(int leg) const { return m_feet[static_cast<size_t>(leg)].at; } // the ground under it
    bool stands(int leg) const { return !m_feet[static_cast<size_t>(leg)].swings; }
    vec3 muzzle(const World& world) const { return vec3(world.worldMatrix(m_muzzle)[3]); }
    mat4 mouth(const World& world) const { return world.worldMatrix(m_muzzle); } // the same with the way it is turned
    vec3 eye() const { return m_eye; }
    vec3 core(const World& world) const { return vec3(world.worldMatrix(m_cell)[3]); }

private:
    struct Foot {
        vec3 at{0.0f};           // the ground under its ankle, or that far under it in the air
        float yaw = 0.0f, pitch = 0.0f;
        vec3 from{0.0f}, to{0.0f}; // of the step it takes
        float fromYaw = 0.0f, toYaw = 0.0f, fromPitch = 0.0f, toPitch = 0.0f;
        float shorter = 0.0f;    // m, with its wheels gone
        bool swings = false;
    };
    struct Leg {
        Entity strut = kNullEntity, shin = kNullEntity, steer = kNullEntity, block = kNullEntity;
        std::array<Entity, 2> wheels{kNullEntity, kNullEntity};
        int part = -1;
    };
    template <class Self, class Visitor> static void visit(Self& s, Visitor& v); // RobotSave.cpp
    void enter(Stage stage) { m_stage = stage, m_time = 0.0f; }
    void settles(Robot& r, RobotContext& c);
    // Its round as one line, by how far along it something is.
    float lap(const Robot& r, size_t stops) const; // to that stop; all of it for the last and one more
    vec3 lapPlace(const Robot& r, float s) const;
    float lapNearest(const Robot& r, const vec3& p) const;
    bool walksTo(Robot& r, const GantryTuning& t, float s, bool facing); // true: it is there. facing: turns that way first
    void turnsTo(const Robot& r, const GantryTuning& t, const vec3& at);
    void moves(Robot& r, RobotContext& c, float dt);
    // Its feet
    vec3 home(int leg, const vec3& at, float yaw) const; // where one belongs, with the Gantry there
    void treads(const Robot& r, RobotContext& c, float yaw, vec3& at, float& pitch) const; // height and slope there
    void steps(Robot& r, RobotContext& c, float dt);
    void rises(const Robot& r, float dt); // how high the bridge hangs
    void looks(const Robot& r, float dt);
    void pose(Robot& r, RobotContext& c);
    void blocks(Robot& r, RobotContext& c); // what you bump into
    // Its weapons
    vec3 onGround(RobotContext& c, const vec3& p, const vec3& from) const;
    void rings(Robot& r, RobotContext& c);
    void burnsYou(const Robot& r, RobotContext& c, float dt);
    void volley(Robot& r, RobotContext& c, int count); // at m_marks
    void marks(RobotContext& c);                       // of those that have not left
    void launches(RobotContext& c, float dt);
    void stops(Robot& r, RobotContext& c); // the ring, and what has not left yet
    static float leavesAfter(int number, int count);
    vec3 tube(const World& w, int number) const;
    // Its mind
    float senses(Robot& r, RobotContext& c, float dt);
    void dayGoes(const RobotContext& c);
    void fights(Robot& r, RobotContext& c, bool sees);
    void thinks(Robot& r, RobotContext& c, float dt, bool sees);
    void glows(Robot& r, RobotContext& c, float power) const;
    // Coming apart
    void throws(Robot& r, RobotContext& c, Entity node, const std::vector<std::string>& meshes, Tear how, const vec3& push, float wait);
    void throwsWheels(Robot& r, RobotContext& c, int leg, const vec3& push);
    void throwsShin(Robot& r, RobotContext& c, int leg, float wait);
    bool onLower(const World& w, Entity e, int leg) const;

    std::array<Leg, kLegs> m_legs;
    std::array<Foot, kLegs> m_feet;
    Entity m_bridge = kNullEntity, m_muzzle = kNullEntity, m_cell = kNullEntity, m_column = kNullEntity;
    std::array<Entity, kMissiles> m_tubes{};

    Stage m_stage = Stage::Walks;
    Day m_day = Day::Rounds;
    float m_time = 0.0f, m_rest = 0.0f, m_farRest = 0.0f;
    vec3 m_ring{0.0f}, m_beamEnd{0.0f};
    float m_tick = 0.0f; // until the beam hurts again
    // Missiles
    std::array<vec3, kMissiles> m_marks{};
    int m_salvo = 0, m_count = 0, m_left = 0; // left: how many of them have gone
    float m_since = 0.0f;                     // s since they were marked
    // Walking
    vec3 m_want{0.0f}, m_speed{0.0f}; // m/s
    float m_wantTurn = 0.0f, m_turning = 0.0f; // radians a second
    int m_pair = 0;                   // the two feet that swing, or did last: 0 FL and RR, 1 FR and RL
    float m_swing = -1.0f;            // s into it; below zero they all stand
    float m_height = 0.0f;            // of the world: the ground its bridge is built over
    float m_drop = 0.0f, m_sink = 0.0f; // kneeling; a little with every step
    vec2 m_lean{0.0f};                // radians, front down and right down
    vec3 m_eye{0.0f};
    // Coming apart
    int m_lost = 0;                   // legs
    std::array<float, kLegs> m_gives{}; // when each leg does, in seconds after it died
    float m_fell = 0.0f;              // m it hung lower as it died
    std::array<bool, kLegs> m_wheelsOff{}, m_shinOff{};
    float m_look = 0.0f;              // radians its turret is turned on the bridge
    bool m_coreOff = false;
};

} // namespace wl
