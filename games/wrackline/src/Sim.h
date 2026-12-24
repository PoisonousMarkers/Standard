#pragma once
// The test itself, without a screen: player, guns, bullets, robots, noise and the rules of the
// five areas. The scene feeds it input and draws what it reports; tests run it alone.
#include "Camera.h"
#include "Distractions.h"
#include "Field.h"
#include "Gadgets.h"
#include "Hearing.h"
#include "LineGun.h"
#include "Robots.h"
#include "Rockets.h"
#include "Smoke.h"
#include "StepUp.h"
#include <memory>
#include <unordered_map>

namespace wl {

struct Bullet {
    vec3 position{0.0f}, previous{0.0f}, velocity{0.0f};
    vec3 origin{0.0f};
    float travelled = 0.0f, gravity = 9.81f, life = 0.0f;
    int weapon = 0;
    bool robot = false;  // fired at the player
    float damage = 0.0f; // robots only; the player's comes from the gun
    WeaponTuning gun;    // the player's, as it was when it fired
    bool pulse = false;  // a Picker's: level, at knee height
    float level = 0.0f;  // the height a pulse flies at, here
    float drop = 0.0f;   // and how far below its gun that is
};

// Lobbed over your cover: marked on the ground until it lands.
struct Shell {
    vec3 from{0.0f}, to{0.0f};
    float time = 0.0f, flight = 1.2f, damage = 0.0f, radius = 3.0f;
    float high = 8.0f; // above the straight line, halfway
    vec3 at() const {
        const float u = math::saturate(time / flight);
        return math::lerp(from, to, u) + vec3(0.0f, 4.0f * high * u * (1.0f - u), 0.0f);
    }
    vec3 way() const { // not of length one
        return to - from + vec3(0.0f, 4.0f * high * (1.0f - 2.0f * math::saturate(time / flight)), 0.0f);
    }
};
enum VestTook { kVestNone = 0, kVestAll = 1, kVestSome = 2 };
struct RailLine {
    vec3 from{0.0f}, to{0.0f};
    bool frozen = false;
};

enum class Mark { None, Hit, Plate, PlateBreak, Weak, PartBreak, Kill };
struct RangeBoard {
    float damage = 0.0f;       // dealt since the first hit of this target
    float timeToKill = 0.0f;   // of the last target downed
    float distance = 0.0f;     // of the last hit
    int shots = 0, hits = 0;   // trigger pulls and those that touched something
    std::string part;          // last part hit
};

inline constexpr float kLineUp = 0.75f; // of the way the view comes in for an aimed gun, it comes in for the line gun

// Not copyable or movable: robots keep pointers into it.
class Sim {
public:
    // Builds the yard and its navmesh into the world.
    Sim(World& world, PhysicsWorld& physics, Navigation& nav, const Tuning& tuning, const Art& art, u32 seed = 1);

    // The same on another ground: no areas, nothing comes back, the gadgets and the rules for hearing are on, and
    // you are down when you are down. Give it the tide and what you carry before the first step.
    Sim(World& world, PhysicsWorld& physics, Navigation& nav, const Tuning& tuning, const Art& art, const wl::Field& field, u32 seed = 1);
    const wl::Field* field() const { return m_field ? &*m_field : nullptr; }

    // --- On a field ---
    // Every step. `jump`: the clock was set instead of stepped; machines that would be in the water are out of it.
    void setTide(const TideClock& tide, bool jump = false);
    float water() const { return m_water; }
    // What you have on you, as far as the simulation needs to know. Before every step; after it, the same less what
    // was used.
    struct Supplies {
        GunRack::Carried guns;
        int bandages = 0, stims = 0;
        std::array<int, kGadgetCount> gadgets{};
        bool lineGun = false; // in the Tool slot
        float vest = 0.0f, vestMost = 0.0f; // points left of the vest you wear, and of a whole one; 0: none
        friend bool operator==(const Supplies&, const Supplies&) = default;
    };
    void supply(const Supplies& s);
    Supplies supplies() const;
    // Asked when a part goes on a gun; "" for the standard one. False with a reason: it does not. Empty: every part there is.
    std::function<bool(int gun, GunSlot slot, const std::string& id, std::string* why)> takePart;
    void takeGun(int gun) { m_guns->take(gun), m_guns->refill(); } // in the hands, and every gun loaded
    void setMods(int gun, const std::vector<std::string>& ids); // what is on it, without a word
    void setLevel(int gun, int level) { m_loadout.setLevel(gun, level); } // 1 to kMostLevel
    // Everything that has to be as it was when a raid goes on: you, the machines, the noise, chance. Not what is in
    // the air or lies there working. The tide, the supplies and the mods come first.
    Json save() const;
    bool load(const Json& j); // false: it does not fit, and the raid should not be played on
    void reseed(u32 seed) { m_rng.seed(seed); }

    // Other machines, and another place to begin, than the field's own: before start().
    void plan(const Spot& start, std::vector<Post> posts);
    // One that comes in the middle of a raid: it has the next number, and a saved raid needs it among the posts. Its number.
    int arrive(const Post& p);
    Robot* robot(int id); // null: there is none
    const Robot* robot(int id) const { return const_cast<Sim*>(this)->robot(id); }

    void start(Area area);     // put the player at an area's start and reset everything in it
    void restart() { start(m_area); }

    // Every frame, before the steps: turns the view (degrees, mouse or stick) and applies recoil.
    void look(vec2 degrees, bool triggerHeld, float dt);
    void swapShoulder() { m_camera.swapShoulder(); }
    void step(PlayerInput in, float dt); // yaw and pitch are filled in here

    const PlayerMotor& motor() const { return *m_motor; }
    StepUp stepUp;             // to a container the player opens; whoever steps the loot tells it
    PlayerMotor& motor() { return *m_motor; }
    const GunRack& guns() const { return *m_guns; }
    const Tuning& tuning() const { return m_t; }
    PhysicsWorld& physics() const { return m_physics; }
    void setGuests(std::vector<RobotKind> kinds); // these fight in the yard from now on, in place of its own: the heavy ones on the ground of the Bulwark

    // --- Gun mods (SimMods.cpp) ---
    const GunLoadout& loadout() const { return m_loadout; }
    void setGunMods(GunModCatalog catalog); // also while playing: a magazine that is gone gives its rounds back
    void setGunLevels(GunLevels levels) { m_loadout.setLevels(std::move(levels)); }
    bool startWith(const std::string& id); // fits a mod on every gun it goes on and fills the guns again, wherever you are; false: no such mod
    // Puts a part on a gun, "" for the standard one, over GunModCatalog::seconds of standing still. `why`: a line for the screen when it is refused.
    FitAnswer fitPart(int gun, GunSlot slot, const std::string& id, std::string* why = nullptr);
    const PartChange& partChange() const { return m_change; }
    float partProgress() const { return m_change.active() ? math::saturate(m_change.time() / std::max(m_loadout.catalog().secondsFor(m_change.slot()), 0.01f)) : 1.0f; } // 1 when not changing one
    // Stand-in for the pack: rounds that came out of a gun with its magazine, since the area started.
    int returnedRounds(int gun) const { return m_returned[static_cast<size_t>(gun)]; }
    vec3 eyeAt(float alpha) const; // where the eye goes behind the fitted sight; nothing looks from there yet
    float aimedTurn() const;       // times the mouse speed while aiming: 1 with the standard view, less with a closer one
    const CameraRig& cameraRig() const { return m_camera; }
    CameraPose camera(float alpha) const;
    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }
    void setLook(float yaw, float pitch) { m_yaw = yaw; m_pitch = pitch; }
    GunLine gun(float alpha) const;
    Stance stance() const;
    float spread() const { return m_guns->spread(stance()); } // degrees
    float aimBlend(float alpha) const { return math::lerp(m_aimBefore, m_guns->aimBlend(), alpha); }
    float lineBlend(float alpha) const { return math::lerp(m_lineUpBefore, m_lineUp, alpha); } // the same with the line gun: the view comes in most of the way

    // Where the dot points, and what is in the way of the gun if something is.
    struct Aim {
        vec3 point{0.0f};
        float distance = 300.0f;
        bool onRobot = false, blocked = false;
        bool nothing = false; // out to there: the sky
        bool weak = false;    // a shot now would hit a weak point, with no plate before it, also with what a bullet falls on the way
        vec3 blockedAt{0.0f};
        int robot = -1, part = -1; // what the dot itself is on: the machine's id, and which of its parts; -1: none
    };
    Aim aim(float alpha = 1.0f) const;

    float health() const { return m_health; }
    bool alive() const { return m_health > 0.0f; }
    void setHealth(float health) { m_health = health; } // tests and staged screenshots
    // What it takes is not taken from your health. Only a raid has one, and nothing gives it points again there.
    float vest() const { return m_vest; }
    float vestMost() const { return m_vestMost; } // 0: you wear none
    void wearVest(float left, float most) { m_vest = left, m_vestMost = most; }
    // Health only comes back from bandages: found in the yard, used with both hands.
    int bandages() const { return m_bandages; }
    bool bandaging() const { return m_bandageTime >= 0.0f; }
    float bandageProgress() const { return bandaging() ? math::saturate(m_bandageTime / std::max(m_t.health.bandageTime, 0.1f)) : 1.0f; } // 1 when not using one
    // A stim fills up your stamina at its end, and is gone if it is stopped before that.
    int stims() const { return m_stims; }
    bool stimming() const { return m_stimTime >= 0.0f; }
    float stimProgress() const { return stimming() ? math::saturate(m_stimTime / std::max(m_t.health.stimTime, 0.1f)) : 1.0f; } // 1 when not using one
    bool tending() const { return bandaging() || stimming(); } // both hands are on one of them
    bool bandageAt(size_t spot) const { return m_pickups[spot].away <= 0.0f; } // lying there, see Yard::bandageSpots
    Area area() const { return m_area; }
    const std::vector<std::unique_ptr<Robot>>& robots() const { return m_robots; }
    RobotContext& context() { return m_context; } // for tests: fires what robots fire
    const std::vector<Bullet>& bullets() const { return m_bullets; }
    const std::vector<Shell>& shells() const { return m_shells; }
    const Rockets& rockets() const { return m_rockets; }
    std::vector<RailLine> railLines() const; // where rail guns that are charging will hit
    const RangeBoard& board() const { return m_board; }
    const Yard& yard() const { return m_yard; }
    float time() const { return m_time; }
    // --- Gadgets, smoke and the rules for hearing ---
    // Off until this is called: the Stage 03 test stays as it is without it. Starts the area over.
    void tryGadgets();
    bool gadgetsOn() const { return m_gadgetsOn; }
    GadgetInput gadgetInput;   // for the next step, which clears the presses
    const Gadgets& gadgets() const { return m_gadgets; }
    Gadgets& gadgets() { return m_gadgets; }
    const Smoke& smoke() const { return m_smoke; }
    Smoke& smoke() { return m_smoke; }
    const Distractions& distractions() const { return m_distractions; }
    Hearing& hearing() { return m_hearing; } // for winches, supply cases and whatever else makes noise
    const Hearing& hearing() const { return m_hearing; }
    Hands hands() const;
    // The line gun (SimLine.cpp): with the gadgets, in the yard always, on a field when supply() says so.
    LineInput lineInput;       // for the next step, which clears the press
    const LineGun& line() const { return m_line; }
    LineAim lineAim() const;   // what a shot would do now
    LineHands lineHands() const;
    float waterAt(const vec3& p) const { return m_field ? m_water : m_yard.tank.contains(p) ? Yard::kWater : -1.0e9f; }

    void makeNoise(const Noise& n) { m_hearing.make(n.kind, n.position, n.radius, n.robot); } // heard by the robots in the next step

    float lastNoise() const { return m_noiseShown; } // metres, fading, for the screen display
    int arenaClears() const { return m_clears; }

    // Since the last call; the caller empties them.
    std::vector<FxEvent> fx;
    std::vector<Mark> marks;
    std::string notice; // one line for the screen

private:
    Sim(World& world, PhysicsWorld& physics, Navigation& nav, const Tuning& tuning, const Art& art, const wl::Field* field, u32 seed);
    struct Pickup {
        vec3 at{0.0f};
        float away = 0.0f; // seconds until it is back
        std::vector<Entity> pieces;
    };
    void spawnArea(Area a);
    std::vector<RobotKind> m_guests; // instead of the arena's own
    void spawnPosts();
    void clearRobots(const std::function<bool(const Robot&)>& which);
    Robot& spawn(Area area, RobotKind kind, const vec3& at, float yaw, const Zone& home, std::vector<vec3> route = {});
    void fire(const GunEvents& e);
    void stepBullets(float dt);
    void hurt(float damage, const vec3& from, bool pastVest = false);
    void stepSounds(const MotorEvents& ev, int ground, float overWater, float dt); // ground: a Sounds::Surface
    void rules(float dt); // things that come back
    void buildPickups(const Art& art);
    void stepPickups(float dt);
    void stepBandage(PlayerInput& in, float dt); // takes away what busy hands can't do
    void stepStim(PlayerInput& in, float dt);       // the same, after it
    void stepPartChange(PlayerInput& in, float dt); // the same
    void stepAimedView(float dt);
    void putOn(int gun, GunSlot slot, const std::string& id);
    CameraTuning cameraTuning(float alpha) const; // with the view of the fitted sight
    Robot* find(int id);
    void refreshContext();
    void emit(Fx type, const vec3& at, const vec3& normal = vec3(0, 1, 0), int value = 0, float strength = 1.0f);
    void hitRobot(const Bullet& b, const RayHit& hit, const HitShape& shape, const vec3& direction);

    World& m_world;
    PhysicsWorld& m_physics;
    Navigation& m_nav;
    const Tuning& m_t;
    Yard m_yard;
    std::optional<wl::Field> m_field; // none: the yard
    TideClock m_tide;
    float m_water = -1.0e9f;
    vec3 m_stood{0.0f};       // where the feet last were on something, or swimming
    bool m_crouchAgain = false; // loaded crouched: the body gets up when it is put somewhere
    std::unique_ptr<PlayerMotor> m_motor;
    GunLoadout m_loadout;
    PartChange m_change;
    std::array<int, kWeaponCount> m_returned{};
    float m_sinceChange = 10.0f;
    float m_view = 0.0f, m_viewBefore = 0.0f; // degrees the sight adds to the aimed view
    std::unique_ptr<GunRack> m_guns;
    Recoil m_recoil;
    CameraRig m_camera;
    RobotContext m_context;
    std::vector<std::unique_ptr<Robot>> m_robots;
    std::unordered_map<int, Area> m_homes; // which area each robot belongs to
    // Where a rail shot ends: thin cover does not stop it.
    vec3 railEnd(const vec3& from, const vec3& way, float reach, std::vector<RayHit>* through = nullptr) const;
    void fireRail(const vec3& from, const vec3& way, float damage, float reach);
    void stepShells(float dt);
    std::vector<Shell> m_shells;
    Rockets m_rockets;
    Navigation m_wideNav, m_smallNav;
    u32 m_steps = 0;
    std::vector<Bullet> m_bullets;
    Hearing m_hearing;
    bool m_gadgetsOn = false;
    Gadgets m_gadgets;
    Smoke m_smoke;
    Distractions m_distractions;
    void stepGadgets(float dt);
    void blast(const GadgetThing& limpet);
    void struck(Robot& r, Entity shape, int part, float damage, const vec3& at, const vec3& way); // all of it on that one plate or part
    LineGun m_line;
    float m_lineUp = 0.0f, m_lineUpBefore = 0.0f;
    bool m_lineAsked = false; // the key was down in the last step
    LineOn lineOn(const HitShape& shape) const;
    void stepLineHands(PlayerInput& in, float dt); // takes away what busy hands can't do, and moves you along a line
    void stepLine(float dt);
    bool useLine(); // the use key; false: no line has anything for it
    void broke(const Distractions::Broken& what);
    std::vector<PlayerView> m_past; // one a step, newest last, about a second of them
    std::mt19937 m_rng;
    Entity m_playerEntity = kNullEntity;
    Area m_area = Area::Course;
    float m_aimBefore = 0.0f;
    float m_yaw = 0.0f, m_pitch = 0.0f, m_health = 100.0f, m_downTime = 0.0f, m_time = 0.0f;
    float m_noiseShown = 0.0f, m_arenaTimer = 0.0f;
    int m_nextId = 1, m_clears = 0, m_bandages = 0, m_stims = 0;
    float m_bandageTime = -1.0f, m_stimTime = -1.0f; // seconds into using one, below 0 when not
    float m_sinceTending = 10.0f;                    // since either
    float m_vest = 0.0f, m_vestMost = 0.0f;
    std::vector<Pickup> m_pickups;
    bool m_wasInWater = false;
    float m_steady = 0.0f, m_lastStep = 0.0f; // s walked on without a change, and the last step's strength
    RangeBoard m_board;
};

} // namespace wl
