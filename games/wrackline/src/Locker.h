#pragma once
// The Locker: two pods of nine rockets on a low cart. Each pod sweeps a strip of ground across the
// line between you; then it stands still and reloads, which is the time to go round to its core.
// It hunts, searches and rams with the Drover's mind (Drover.cpp); this is what is its own.
// Nodes and part names are those of models/stage-03/locker.glb.
#include "Robots.h"

namespace wl {

class Rockets;

class Locker {
public:
    enum class Stage {
        Ready,   // drives, looks for you, starts a warning when it can
        Warn,    // a pod is up, its marks are on the ground
        Sweep,   // it fires
        Between, // the other pod waits for its turn
        Reload,  // stands still with the pods level
    };
    static constexpr int kTubes = 9;
    static constexpr float kHull = 0.143f; // m from the ground to its underside, as built

    static void build(Robot& r, RobotContext& c);
    Robot::Numbers numbers() const { return m_numbers; }

    // Every step, before the shared mind picks what to do. True while the weapon has it busy.
    bool busy(Robot& r, RobotContext& c, float dt, bool sees);
    void fights(Robot& r, RobotContext& c, float dt, bool sees); // hostile, with nothing under way
    void pose(Robot& r, RobotContext& c, float dt);
    void loses(Robot& r, RobotContext& c, int part);
    void shutsDown(Robot& r, RobotContext& c, float dt);
    void breaksOff(Robot& r, RobotContext& c); // the tide sends it away
    // For a save in the middle of a raid. The rockets it has marked come back with it, those in the
    // air don't. load() leaves it alone and says false when the data is not a Locker's.
    Json save() const;
    bool load(Robot& r, RobotContext& c, const Json& j);

    Stage stage() const { return m_stage; }
    float stageTime() const { return m_time; }
    float lift(int pod) const { return m_lift[static_cast<size_t>(pod)]; } // 0 level, 1 up
    bool loaded(int pod) const { return m_loaded[static_cast<size_t>(pod)]; }
    int pod() const { return m_pod; }     // the one that warns or fires: 0 left, 1 right
    int salvo() const { return m_salvo; } // its number in Rockets
    vec3 tube(const World& world, int pod, int number) const; // its mouth

private:
    void enter(Stage stage) { m_stage = stage, m_time = 0.0f; }
    bool has(const Robot& r, int pod) const;
    int nextPod(const Robot& r) const; // loaded and still on it; -1: none
    bool fits(const Robot& r, const LockerTuning& t, const vec3& at) const; // the strip there is within the pods' sweep
    void aims(Robot& r, const LockerTuning& t, float yaw, float dt);
    void turnsTo(Robot& r, const LockerTuning& t, const vec3& at);
    void warns(Robot& r, RobotContext& c, int pod, const vec3& at);
    void stops(Robot& r, RobotContext& c); // nothing more comes of this salvo
    void next(Robot& r);                   // the other pod, or reload
    void marks(Robot& r, RobotContext& c, int first, float wait); // from this one on; wait: until number 0 is due
    template <class Self, class Visitor> static void visit(Self& s, Visitor& v); // RobotSave.cpp
    void takes(const Tuning& t);
    void glows(Robot& r, RobotContext& c, float power) const; // its core
    vec3 away(Robot& r, RobotContext& c) const;

    std::array<Entity, 2> m_pods{kNullEntity, kNullEntity};
    std::array<std::array<Entity, kTubes>, 2> m_mouths{};
    std::array<int, 2> m_parts{-1, -1};
    std::array<float, 2> m_lift{0.0f, 0.0f}, m_droop{0.0f, 0.0f};
    float m_raised = 0.0f; // its mount, above where it is on level ground
    std::array<bool, 2> m_loaded{true, true};
    std::array<vec3, kTubes> m_marks{};
    Stage m_stage = Stage::Ready;
    float m_time = 0.0f, m_sinceFirst = 1.0e3f, m_moving = 0.0f;
    bool m_first = true; // the first of its two pods
    int m_pod = 0, m_fired = 0, m_salvo = 0;
    float m_kept = 0.0f;  // the turret against the hull, while it is locked
    Robot::Numbers m_numbers; // for the mind it shares, from LockerTuning
};

} // namespace wl
