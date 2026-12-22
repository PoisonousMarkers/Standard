#pragma once
// The test targets: Drover (patrols, plates, vent, gun arm), Lark (flies, calls the others),
// Picker (runs away), and the firing lane's boards and plates. Bodies are built from boxes
// whose hit shapes are kinematic physics bodies under the robot's root, so what you see is
// what a bullet hits. They walk on the scene's navmesh.
#include "Guns.h"
#include "Yard.h"
#include <random>

namespace wl {

// On every entity that belongs to a robot and can be shot.
struct HitShape {
    int robot = -1;
    int part = 0;
};
// A loose piece on its way out.
struct Debris {
    float life = 10.0f;
};

// Everything that can be seen or heard happening. The simulation lists them; the scene turns
// each into sparks, sounds and marks on the screen.
enum class Fx {
    MuzzleFlash, RobotMuzzle, WallHit, PlateHit, PlateBreak, CoreHit, WeakHit, PartBreak, RobotDown, RobotFall,
    RobotWarning, RobotNotice, RobotHostile, LarkCall, PlayerHit, Splash, Melee, BoardDown, BoardUp,
    // The player's own body and gun; `value` is the weapon where that makes sense.
    Footstep, Jump, Land, Slide, Climb, Roll, Stroke, DryClick, ReloadStart, MagazineOut, ShellIn, ReloadDone,
    Swap, BandageStart, BandageDone, PickUp, PlayerDown
};
struct FxEvent {
    Fx type;
    vec3 position{0.0f}, normal{0.0f, 1.0f, 0.0f};
    int value = 0;         // weapon id, or robot kind
    float strength = 1.0f; // 0..1 for footsteps and landings; damage for PlayerHit
};

struct Noise {
    vec3 position{0.0f};
    float radius = 0.0f;
    bool gunfire = false;
};

struct PlayerView {
    vec3 feet{0.0f}, velocity{0.0f};
    float height = 1.8f;
    bool alive = true, crouched = false;
    vec3 chest() const { return feet + vec3(0.0f, height * 0.65f, 0.0f); }
};

enum class RobotKind { Drover, Lark, Picker, Board, RackPlate, Dummy };
const char* robotName(RobotKind k);
enum class Mood { Working, Curious, Hostile, Searching };
const char* moodName(Mood m);

// What robots need from the game around them.
struct RobotContext {
    World* world = nullptr;
    PhysicsWorld* physics = nullptr;
    Navigation* nav = nullptr;
    const Art* art = nullptr;
    const Tuning* tuning = nullptr;
    PlayerView player;      // now
    PlayerView playerThen;  // RobotTuning::aimLag seconds ago
    std::vector<Noise> noises; // made last step
    std::vector<FxEvent>* fx = nullptr;
    std::function<void(const vec3& from, const vec3& direction)> shoot;
    std::function<void(float damage, const vec3& from)> hurtPlayer;
    std::mt19937* rng = nullptr;
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(*rng); }
};

class Robot {
public:
    Robot(RobotContext& ctx, int id, RobotKind kind, const vec3& position, float yaw, const Zone& home, std::vector<vec3> route);

    void step(RobotContext& ctx, float dt);
    // Called by the bullet that hit one of its shapes.
    HitResult hit(RobotContext& ctx, Entity shape, int part, float damage, float plateShare, const vec3& point, const vec3& direction);
    // Someone (a Lark) says where the player is.
    void alert(RobotContext& ctx, const vec3& where);
    void remove(RobotContext& ctx);

    int id() const { return m_id; }
    RobotKind kind() const { return m_kind; }
    Entity root() const { return m_root; }
    vec3 position() const { return m_position; }
    const Body& body() const { return m_body; }
    Mood mood() const { return m_mood; }
    float notice() const { return m_notice; }
    bool dead() const { return m_dead; }
    bool finished() const { return m_finished; } // fallen apart: can be removed or brought back
    float finishedFor() const { return m_finishedTime; }
    bool warning() const { return m_warn > 0.0f; }
    bool crippled() const { return m_crippled; } // slow leg, no fan, crawling
    bool disarmed() const { return m_disarmed; }
    int bursts() const { return m_bursts; }
    float firstHitAt = -1.0f; // simulation time, for time to kill
    vec3 eye() const;
    vec3 facing() const;

private:
    struct Piece {
        Entity entity = kNullEntity;
        int part = -1;       // -1: decoration
        bool lamp = false;
        vec3 glow{0.0f};
        float glowPower = 0.0f;
    };
    enum class Shape { Box, Cylinder, Ball };
    Entity node(RobotContext& c, Entity parent, const vec3& at, const char* name = "");
    Entity piece(RobotContext& c, Entity parent, int part, Shape shape, const vec3& at, const vec3& size, const vec3& colour,
                 const quat& rotation = quat(1, 0, 0, 0), float metallic = 0.3f);
    Entity lamp(RobotContext& c, Entity parent, int part, Shape shape, const vec3& at, const vec3& size, const vec3& glow, float power);
    void buildDrover(RobotContext& c);
    void buildLark(RobotContext& c);
    void buildPicker(RobotContext& c);
    void buildBoard(RobotContext& c);
    void buildRackPlate(RobotContext& c);

    void stepDrover(RobotContext& c, float dt);
    void droverFight(RobotContext& c, float dt, bool sees);
    void droverCharge(RobotContext& c, float dt);
    void stepLark(RobotContext& c, float dt);
    void stepPicker(RobotContext& c, float dt);
    void stepDead(RobotContext& c, float dt);
    void setMood(RobotContext& c, Mood mood);
    float exposure(RobotContext& c, float coneDegrees, float range) const; // 0 hidden, 0.5 half covered, 1 in the open
    void turnBody(float yaw, float degreesPerSecond, float dt);
    void go(RobotContext& c, const vec3& to, float speed);
    void halt(RobotContext& c);
    bool arrived(RobotContext& c) const;
    vec3 fightingSpot(RobotContext& c);
    void lampColour(RobotContext& c, const vec3& colour, float power);
    void loosen(RobotContext& c, const Piece& p, const vec3& push); // becomes a real object
    void die(RobotContext& c);
    void fallApart(RobotContext& c);
    void emit(RobotContext& c, Fx fx, const vec3& at, const vec3& n = vec3(0, 1, 0)) const;

    int m_id;
    RobotKind m_kind;
    Zone m_home;
    std::vector<vec3> m_route;
    Body m_body;
    std::vector<Piece> m_pieces;
    Entity m_root = kNullEntity, m_torso = kNullEntity, m_tail = kNullEntity, m_gun = kNullEntity, m_legL = kNullEntity,
           m_legR = kNullEntity, m_hull = kNullEntity, m_fan = kNullEntity, m_eye = kNullEntity, m_cargo = kNullEntity;
    int m_gunPart = -1, m_kneeL = -1, m_kneeR = -1, m_fanPart = -1, m_legPart = -1, m_chestPart = -1;

    vec3 m_position{0.0f};
    float m_yaw = 0.0f, m_torsoYaw = 0.0f, m_gunPitch = -0.9f;
    Mood m_mood = Mood::Working;
    float m_moodTime = 0.0f, m_notice = 0.0f, m_unseen = 0.0f, m_clock = 0.0f, m_flinch = 0.0f;
    vec3 m_lastSeen{0.0f};
    size_t m_leg = 0;        // where on the route
    float m_wait = 0.0f;
    // Drover
    float m_nextBurst = 0.0f, m_warn = 0.0f, m_shotTimer = 0.0f, m_moveTime = 0.0f, m_swing = 0.0f, m_swingRest = 0.0f;
    int m_shotsLeft = 0, m_sinceMove = 0, m_bursts = 0, m_searchStop = 0;
    bool m_moving = false, m_crippled = false, m_disarmed = false;
    // Lark
    vec3 m_velocity{0.0f};
    float m_angle = 0.0f, m_callTime = 0.0f, m_fanSpeed = 30.0f;
    // Picker
    bool m_fleeing = false;
    float m_turnTime = 0.0f, m_calm = 0.0f;
    // End
    bool m_dead = false, m_finished = false;
    float m_deadTime = 0.0f, m_finishedTime = 0.0f;
    float m_stride = 0.0f;
};

// A loose object made from an entity's place and look (plates, body parts, dropped cargo).
Entity spawnDebris(RobotContext& c, const Transform& where, const Material* look, const MeshRef& mesh, const vec3& velocity, float life,
                   bool round = false);

} // namespace wl
