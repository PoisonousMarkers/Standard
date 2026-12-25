#pragma once
// The test targets: Drover (four driven wheels, a turret, a radiator behind louvres), Lark (flies strafing runs),
// Picker (rushes in), and the firing lane's boards and plates. Bodies are built from boxes
// whose hit shapes are kinematic physics bodies under the robot's root, so what you see is
// what a bullet hits. What drives does so on the scene's navmesh.
//
// The ground may slope and need not be at 0, and with a tide in the context (RobotContext::tide)
// what drives leaves for high ground before the water reaches its hull (RobotTide.cpp). Every robot
// can be saved in the middle of anything and put back (RobotSave.cpp). The line gun strips its plates
// and trips it (RobotLine.cpp).
#include "Crew.h"
#include "Search.h"
#include "Breakup.h"
#include "Chassis.h"
#include "Guns.h"
#include "Noise.h"
#include "RobotModel.h"
#include "TideRetreat.h"
#include "Yard.h"
#include <array>
#include <random>

namespace wl {

class Gantry;
class Locker;
class Rockets;
class Automaton; // the second set: Machine.h

// On every entity that belongs to a robot and can be shot.
struct HitShape {
    int robot = -1;
    int part = 0;
};

// Everything that can be seen or heard happening. The simulation lists them; the scene turns
// each into sparks, sounds and marks on the screen.
enum class Fx {
    MuzzleFlash, RobotMuzzle, WallHit, PlateHit, PlateBreak, CoreHit, WeakHit, PartBreak, Tear, RobotDown, RobotFall,
    RobotWarning, BarrelsSpin, PulseCharge, RobotPulse, RailCharge, RailLocked, Rail, Lob, Shell, RobotNotice, RobotHostile, LarkWarning, PlayerHit, Splash, Melee, BoardDown, BoardUp,
    PodUp, Rocket, RocketBurst, // the Locker's
    GantryStep, GantryRing, GantryMissiles, GantryKneel,
    RobotStep, PileDriver, Unfolds, // the second set (Machine.h); strength of a step: how heavy
    // The player's own body and gun; `value` is the weapon where that makes sense.
    Footstep, FootLift, Jump, Land, Slide, Climb, Roll, Stroke, DryClick, ReloadStart, MagazineOut, ShellIn, ReloadDone,
    ReloadHands, MagazineFree, MagazineIn, BoltBack, BoltHome, // the new reload (Reload.h); `value` is the gun
    Swap, BandageStart, BandageDone, PickUp,
    // Gadgets.h and Distractions.h
    GadgetThrow, GadgetLand, BellStroke, FogBurst, LimpetPlace, LimpetTick, LimpetBlast, CableCut, CrateTip,
    LineFire, LineHit, LineTear, LineLoose, // LineGun.h: the shot, the hook takes hold, the plate comes off, the hook lets go
    PlayerDown
};
struct FxEvent {
    Fx type;
    vec3 position{0.0f}, normal{0.0f, 1.0f, 0.0f};
    int value = 0;         // weapon id, or robot kind; PlayerHit: what your vest took of it (VestTook); BandageStart and BandageDone: 1 for a stim
    // RobotFall: or kLoadFell, for a case as big as a car engine that falls from the ropeway.
    static constexpr int kLoadFell = -1;
    // Rail: `normal` is its way and `strength` its length
    float strength = 1.0f; // 0..1 for footsteps and landings; damage for PlayerHit; FootLift: how much the mud holds on
    float steady = 0.0f;   // of a step: seconds you have walked on without a change
};

struct PlayerView {
    vec3 feet{0.0f}, velocity{0.0f};
    float height = 1.8f;
    bool alive = true, crouched = false;
    float yaw = 0.0f;    // where you look
    bool looks = false;  // it is known where
    vec3 chest() const { return feet + vec3(0.0f, height * 0.65f, 0.0f); }
};

enum class RobotKind { Drover, Lark, Picker, Board, RackPlate, Dummy, Bulwark, Locker, Gantry,
                       Skua, Rookery, Lurcher, Mantlet, Bailiff, Heron, Gannet, Urchin, Conger };
const char* robotName(RobotKind k);
enum class Mood { Working, Curious, Hostile, Searching };
const char* moodName(Mood m);

// What robots need from the game around them.
struct RobotContext {
    World* world = nullptr;
    PhysicsWorld* physics = nullptr;
    Navigation* nav = nullptr;
    Navigation* wideNav = nullptr; // for the Bulwark, which needs 3 m
    Navigation* smallNav = nullptr; // for the Picker, on ground that has one
    Navigation* navFor(RobotKind k) const {
        Navigation* own = k == RobotKind::Bulwark || k == RobotKind::Mantlet || k == RobotKind::Bailiff ? wideNav : k == RobotKind::Picker ? smallNav : nullptr;
        return own ? own : nav;
    }
    const Art* art = nullptr;
    const Tuning* tuning = nullptr;
    PlayerView player;      // now
    PlayerView playerThen;  // RobotTuning::aimLag seconds ago
    std::vector<Noise> noises; // made last step
    std::vector<FxEvent>* fx = nullptr;
    std::function<void(const vec3& from, const vec3& direction, float damage)> shoot;
    // A Picker's shot: comes to `height` (of the world) within a metre and flies level from there.
    std::function<void(const vec3& from, const vec3& direction, float damage, float height)> pulse;
    // Hits at once, all along the line, and goes through thin cover.
    std::function<void(const vec3& from, const vec3& way, float damage, float reach)> rail;
    // A shell that lands `to` after `flight` seconds and hurts within `radius`.
    std::function<void(const vec3& from, const vec3& to, float flight, float damage, float radius)> lob;
    // The same, but it flies as a thing that is dropped or fired flat does, bent by no more than its own weight.
    std::function<void(const vec3& from, const vec3& to, float flight, float damage, float radius)> drop;
    Rockets* rockets = nullptr; // the Locker's marks and what flies at them
    float time = 0.0f;
    // Robots take turns: only so many may start an attack within a second (RobotTuning::attacksPerSecond).
    bool mayAttack();
    std::vector<float> attacks; // when they started
    // The same for one at `from`: from behind your back only one at a time, and not while another one attacks.
    bool mayAttack(const vec3& from);
    float lastBehind = -1.0e9f; // when that was
    // All of them, as they stood when the step began (Crew.h): for ways, places and lines of fire.
    std::vector<Mate> crew;
    float chase = 0.0f; // m a machine leaves its home for, to get at you or to look for you
    std::function<void(float damage, const vec3& from)> hurtPlayer;
    std::mt19937* rng = nullptr;
    float clear = 1.0f; // how far they see, of what they see in clear air: less in fog and heavy rain (Happenings.h)
    // Is there smoke in the way of this line of sight (Smoke.h)? Also for a Locker's aim.
    std::function<bool(const vec3& from, const vec3& to)> smoked;
    // --- The coast. All of it left alone, as in the yard, there is no sea ---
    const TideClock* tide = nullptr;
    // Height of the bare ground there, without what stands on it. Left empty it is the lowest solid
    // thing under the place, which is wrong where the ground has something under it. With neither
    // this nor a tide the ground is level at 0, as in the yard.
    std::function<float(const vec3&)> ground;
    // Where the machines stand or are going to, so that no two choose the same high ground. The
    // robots keep this list themselves.
    struct Taken { int robot = 0; vec3 at{0.0f}; };
    std::vector<Taken> taken;
    float water() const { return tide ? tide->water() : -1.0e9f; }
    float groundAt(const vec3& p, float otherwise) const; // `otherwise`: where there is none
    // A place that was reached by going level from `from`, put on the slope between the two.
    vec3 onSlope(const vec3& p, const vec3& from) const;
    bool inSmoke(const vec3& from, const vec3& to) const { return smoked && smoked(from, to); }
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(*rng); }
};

class Robot {
public:
    Robot(RobotContext& ctx, int id, RobotKind kind, const vec3& position, float yaw, const Zone& home, std::vector<vec3> route);

    void step(RobotContext& ctx, float dt);
    // Called by the bullet that hit one of its shapes.
    HitResult hit(RobotContext& ctx, Entity shape, int part, float damage, float plateShare, const vec3& point, const vec3& direction);
    // Sends a Drover to look there.
    void alert(RobotContext& ctx, const vec3& where);
    // Hearing.cpp. Goes to look there, like for a sound it heard: call it every step for as long as it goes on.
    // One that fights goes only once it has not seen you for `unseen` seconds. False: it does not go.
    bool attend(RobotContext& ctx, const vec3& where, float unseen = 1.0e9f);
    bool hears() const; // it moves, and has what it hears with
    // RobotLine.cpp, for the line gun. What the hook finds there:
    enum class Hold { Nothing, Plate, Wheel, HeavyWheel }; // HeavyWheel: that one does not fall over it
    Hold holds(int part) const;
    float stripDamage(int part) const; // what hit() needs for the plate there to come off, on a Bulwark one of its tiles
    void feels(RobotContext& ctx);     // something hit it or pulls at it: it turns on you
    bool heavy() const { return m_kind == RobotKind::Bulwark; }
    // Falls and lies there with its louvres open, for so many seconds; then it can't be tripped for `rest`.
    bool trip(RobotContext& ctx, float seconds, float rest); // false: it doesn't
    bool lies() const { return !m_dead && m_lies > 0.0f; }
    bool tripsAgain() const { return m_lies <= 0.0f && m_tripRest <= 0.0f; }
    void remove(RobotContext& ctx);
    // On the way with others: while it is at work it goes there, at this speed, instead of round its round. Call it every
    // step for as long as that lasts. `home`: where it fights now.
    void march(const vec3& to, float speed, const Zone& home);
    // Something solid that is not in its navmesh stands in its way: out of it by this much, and slower. A flier stays.
    void shove(const RobotContext& c, const vec3& by);
    void reassign(const Zone& home, std::vector<vec3> route); // another place to work at; a save needs both
    // For a raid that begins with the sea in: puts a new robot where it would have gone, if its post
    // is under water now. Call it once for each, when all have been built.
    void startWithTide(RobotContext& ctx);

    // Everything about it, in the middle of whatever it is doing. load() is for a robot just built
    // with the same kind, id, home and route, and says false when the data is damaged; then the robot
    // is as it was. What was coming off when it was saved is gone afterwards, and so is what lay
    // around it: a wreck comes back as it lay, but without its loose parts. The random numbers, the time
    // (RobotContext) and the robots' own turns to attack are the caller's to save.
    Json save() const;
    bool load(RobotContext& ctx, const Json& j);
    // The still Drover: stay like this instead of turning round (radians; turret from straight ahead).
    void hold(float turret, float gunPitch, bool open) { m_held = true; m_heldTurret = turret; m_heldPitch = gunPitch; m_heldOpen = open; }

    int id() const { return m_id; }
    RobotKind kind() const { return m_kind; }
    Entity root() const { return m_root; }
    vec3 position() const { return m_position; }
    float yaw() const { return m_yaw; }
    const Body& body() const { return m_body; }
    Mood mood() const { return m_mood; }
    float notice() const { return m_notice; }
    bool dead() const { return m_dead; }
    bool finished() const { return m_finished; } // fallen apart: can be removed or brought back
    float finishedFor() const { return m_finishedTime; }
    bool warning() const { return m_warn > 0.0f; }
    // For the drawing (RobotSigns.h).
    bool threatens() const { return !m_dead && (attacks() || m_warn > 0.0f || m_ramWarn > 0.0f || m_ramming || m_rush == Rush::Ram || m_rush == Rush::Fire); } // an attack is on its way
    bool rams() const { return m_ramming || m_rush == Rush::Ram; }
    float deadFor() const { return m_deadTime; }
    Entity lamp() const { return m_eye; }
    bool diving() const { return m_pass == Pass::Dive; }
    bool climbing() const { return m_pass == Pass::Climb; }
    // Where a rail gun that is charging points; nothing draws it. False when there is none.
    bool railLine(vec3& from, vec3& way, bool& frozen, const World& world) const;
    size_t tilesLeft() const { return m_tiles.size(); }
    bool leaving() const { return m_rush == Rush::Away; }
    float headUp() const { return m_headUp; }   // a Picker's: 0 down on its hull, 1 clear of it
    float headYaw() const { return m_headYaw; } // radians from where its hull points
    bool rushes() const { return m_rush == Rush::Ram; }
    bool crippled() const { return m_crippled; } // wheels gone, no fan, crawling
    bool disarmed() const { return m_disarmed; }
    int bursts() const { return m_bursts; }
    float gunCharge() const { return m_charge; } // a Drover before a burst: 0 to 1, then it fires
    float louvre() const { return m_louvre; } // 0 shut, 1 open: the radiator behind is bare
    TideRetreat::State tideState() const; // Working in the yard
    const TideRetreat& tide() const { return m_tide; }
    const Locker* locker() const { return m_locker.get(); }
    const Gantry* gantry() const { return m_gantry.get(); }
    const Automaton* machine() const { return m_machine.get(); }
    const Chassis* chassis() const { return m_chassis.get(); }
    Chassis* drives() const; // what it drives on, its own or its machine's; null: it flies, or stands
    Mate mate() const; // as the others see it
    const Search& search() const { return m_wits.search; }
    bool wary() const { return m_wits.wary > 0.0f; }
    const Zone& home() const { return m_home; }
    bool inCover() const { return m_wits.ducks > 0.0f; }
    mat4 mouth(const World& world, float alpha) const { return world.interpolatedWorldMatrix(m_muzzle, alpha); } // of its gun, with the way it points
    vec3 muzzle(const World& world) const { return vec3(world.worldMatrix(m_muzzle)[3]); }
    vec3 gunWay(const World& world) const { return -glm::normalize(vec3(world.worldMatrix(m_muzzle)[2])); }
    float firstHitAt = -1.0f; // simulation time, for time to kill
    bool partShot = false;    // you broke a part off it, while it ran
    vec3 eye() const;
    vec3 facing() const;

private:
    friend class Locker; // Locker.cpp: a Locker's own weapon, body and end
    friend class Gantry; // Gantry.cpp: all of a Gantry
    friend class Automaton; // and of each of these, in its own file
    friend class Flyer;
    friend class Driver;
    friend struct MachineGun;
    friend class Skua;
    friend class Rookery;
    friend class Lurcher;
    friend class Mantlet;
    friend class Bailiff;
    friend class Heron;
    friend class Gannet;
    friend class Urchin;
    friend class Conger;
    struct Piece {
        Entity entity = kNullEntity;
        int part = -1;       // -1: decoration
        bool lamp = false;
        vec3 glow{0.0f};
        float glowPower = 0.0f;
        mat4 rest{1.0f};     // where it sits on the robot as built, without its scale
    };
    enum class Shape { Box, Cylinder, Ball, Wheel, Disc }; // Wheel: a cylinder lying along X; Disc: one standing up
    Entity node(RobotContext& c, Entity parent, const vec3& at, const char* name = "");
    Entity piece(RobotContext& c, Entity parent, int part, Shape shape, const vec3& at, const vec3& size, const vec3& colour,
                 const quat& rotation = quat(1, 0, 0, 0), float metallic = 0.3f);
    Entity lamp(RobotContext& c, Entity parent, int part, Shape shape, const vec3& at, const vec3& size, const vec3& glow, float power);
    void buildDrover(RobotContext& c);
    void buildLark(RobotContext& c);
    void buildPicker(RobotContext& c);
    void buildBulwark(RobotContext& c);
    void buildBoard(RobotContext& c);
    void buildRackPlate(RobotContext& c);

    void stepMind(RobotContext& c, float dt);
    bool attacks() const; // one of the second set, with something other than its gun
    // Drover.cpp
    void stepDrover(RobotContext& c, float dt);
    void stepDummy(RobotContext& c, float dt);
    void droverFight(RobotContext& c, float dt, bool sees);
    void droverShoot(RobotContext& c, float dt, bool sees);
    void droverRam(RobotContext& c, float dt, bool sees);
    void droverPose(RobotContext& c, float dt);
    void droverShutsDown(RobotContext& c, float dt);
    void losesPart(RobotContext& c, int part, const vec3& push, float wait = 0.0f);
    void droverDies(RobotContext& c);
    void droverHitsGround(RobotContext& c);
    void throwTurret(RobotContext& c, const vec3& push, const vec3& spin);
    void wheelsLetGo(RobotContext& c);
    void throwPart(RobotContext& c, int part, const vec3& push, float wait);
    float droverPace(RobotContext& c, float speed) const; // with the wheels it has left
    bool droverAims(RobotContext& c, const vec3& at, float dt); // turns turret and gun; true when on it
    void turretPose(World& w, float turretTurn); // turret and gun, so that they point right on a hull that leans
    void status(RobotContext& c, const vec3& colour, float power);
    bool lost(int part) const { return part >= 0 && m_body.parts[static_cast<size_t>(part)].broken; }
    // Shared by the two robots with a turret.
    struct Numbers {
        float patrol = 0, fight = 0, dash = 0, firing = 0;             // m/s
        float keepFrom = 0, keepWithin = 0, spots = 0;                 // m from you; spots: no new place further than this
        float hullTurn = 0, turretTurn = 0, gunUp = 0, gunDown = 0;    // degrees (a second)
        float sight = 0, senses = 0, blind = 0;                        // m
        float gunHeight = 0, halfWidth = 0, nose = 0;                  // m
        float ramSpeed = 0, ramDamage = 0, ramWarning = 0, ramRest = 0, ramCrash = 0, ramFrom = 0; // crash: the rest after hitting a wall
    };
    Numbers numbers(const RobotTuning& t) const;
    bool canRam() const { return canRam(*m_chassis); }
    bool canRam(const Chassis& on) const;
    void tankPose(RobotContext& c, float dt);
    // Bulwark.cpp
    static Numbers bulwarkNumbers(const RobotTuning& t);
    void bulwarkFight(RobotContext& c, float dt, bool sees);
    void bulwarkLobs(RobotContext& c, float dt, bool sees);
    void bulwarkPose(RobotContext& c, float dt);
    void bulwarkSheds(RobotContext& c, int part, const vec3& point, const vec3& push);
    bool bulwarkDrives() const { return bulwarkDrives(*m_chassis); }
    static bool bulwarkDrives(const Chassis& on);
    float railFreeze(const RobotTuning& t) const;
    // Lark.cpp
    enum class Pass { Circle, Warn, Dive, Climb };
    void stepLark(RobotContext& c, float dt);
    void larkPass(Pass pass);
    void larkTurnsOnYou(RobotContext& c);
    void larkStarts(RobotContext& c);
    void larkFlies(RobotContext& c, float dt, bool sees);
    void larkFalls(RobotContext& c, float dt);
    void larkCrashes(RobotContext& c);
    void larkLosesFan(RobotContext& c, int part, const vec3& push);
    void larkPose(RobotContext& c, float dt);
    bool underRoof(RobotContext& c) const; // the player
    bool diveIsClear(RobotContext& c) const;
    bool larkSearches(RobotContext& c, float dt);
    // Picker.cpp
    enum class Rush { Weave, Warn, Ram, Away, Fire }; // new ones at the end: saves hold the number
    void stepPicker(RobotContext& c, float dt);
    void pickerDoes(Rush what);
    void pickerFights(RobotContext& c, float dt, bool sees);
    void pickerFires(RobotContext& c);
    void pickerPose(RobotContext& c, float dt);
    void pickerLooks(World& w, float dt); // its head
    void pickerShutsDown(RobotContext& c, float dt);
    int emittersLeft() const;
    // RobotTide.cpp
    bool retreats() const; // it drives, so the tide drives it off
    float hullHeight() const;
    TideRetreat::State stepTide(RobotContext& c, float dt);
    void breaksOff(RobotContext& c); // what it was doing, to leave
    void droverLeaves(RobotContext& c, float dt, bool sees);
    // Where it may go, of what it would like: in its home, or close to where it waits for the ebb.
    // `from`: the place that p was reached from by going level.
    vec3 within(RobotContext& c, const vec3& p, float inside, const vec3& from) const;
    vec3 within(RobotContext& c, const vec3& p, float inside) const { return within(c, p, inside, p); }
    bool dry(const vec3& p) const { return p.y > m_wet; } // a place to fight from
    bool waits() const { return m_tide.state() == TideRetreat::State::Waiting; }
    bool stranded() const { return tideState() == TideRetreat::State::Stranded; }
    void nextStop(RobotContext& c); // the next one of its round that is dry
    void stepLies(RobotContext& c, float dt); // RobotLine.cpp
    void buckles(size_t leg, float amount);
    // RobotSave.cpp
    template <class Self, class Visitor> static void visit(Self& s, Visitor& v);
    std::vector<std::string> meshesOf(int part) const; // of the model, that go with it
    std::vector<std::string> turretMeshes() const;
    void takeOff(RobotContext& c, const std::function<bool(const Piece&)>& which); // without a trace
    void poseNow(RobotContext& c); // everything where it belongs
    void goesDark(RobotContext& c);
    float hullShapeAt() const; // how high the shape that you bump into is
    void hullShapePose(World& w);
    void wreckCollides(World& w); // the hull is there for what falls on it
    bool onTurret(const World& w, const Piece& p) const;
    void boardPose(World& w);
    float boardUp() const; // 1: it stands again
    quat upright() const;  // as it stands on its ground, heading and slope
    void stepDead(RobotContext& c, float dt);
    void setMood(RobotContext& c, Mood mood);
    float exposure(RobotContext& c, float coneDegrees, float range) const; // 0 hidden, 0.5 half covered, 1 in the open
    void turnBody(float yaw, float degreesPerSecond, float dt);
    void halt();
    bool arrived() const;
    // RobotWits.cpp: what it does with what it knows of you and of the others
    struct Wits {
        Search search;
        bool began = false;                       // its search
        bool hunts = false;                       // it drives to where you may be: not on once it sees you
        vec3 about{0.0f};                         // where the search is about
        vec3 way{0.0f};                           // m/s, how you went when it last saw you
        vec3 goal{0.0f};                          // the place it looks at next
        float stop = 0.0f, searched = 0.0f;       // s it stands there; s it has looked for you
        float wary = 0.0f;                        // s after that it still notices you sooner
        float ducks = 0.0f, sinceHit = 1.0e3f;    // s behind something; s since you hit it
        float shut = 0.0f;                        // s another one stood in its line of fire
        float after = 0.0f;                       // s it still comes after you out of its area
    };
    void saw(const RobotContext& c);              // you, where and how you go
    vec3 guess(RobotContext& c) const;            // where you may be by now
    std::function<std::optional<vec3>(const vec3&)> standsFor(RobotContext& c, float inside) const;
    void beginSearch(RobotContext& c, int places);
    bool looksForYou(RobotContext& c, float dt, float speed, int places); // on the ground. False: it has looked everywhere
    void givesUp(RobotContext& c);                // back to work, but it has not forgotten
    vec3 fightingSpot(RobotContext& c);
    vec3 huntingSpot(RobotContext& c);            // it can't see you: after you, or round the other way if another one is after you
    bool takesCover(RobotContext& c, float dt, bool sees); // from someone it can't get at
    bool goesBehind(RobotContext& c);             // something near that hides it from there. False: there is nothing
    void seesAgain(RobotContext& c, float speed); // not on to where it thought you were, but to ground of its choice
    bool laneShut(RobotContext& c, const vec3& from, const vec3& to, float dt); // one of its own is in the line. After a while it goes elsewhere
    Zone range(const RobotContext& c) const;      // its home, and some more while it is after you
    void lampColour(RobotContext& c, const vec3& colour, float power);
    void loosen(RobotContext& c, const Piece& p, const vec3& push); // becomes a real object
    void die(RobotContext& c);
    void emit(RobotContext& c, Fx fx, const vec3& at, const vec3& n = vec3(0, 1, 0)) const;

    int m_id;
    RobotKind m_kind;
    Zone m_home;
    std::vector<vec3> m_route;
    Body m_body;
    std::vector<Piece> m_pieces;
    Entity m_root = kNullEntity, m_torso = kNullEntity, m_tail = kNullEntity, m_gun = kNullEntity, m_barrel = kNullEntity, m_muzzle = kNullEntity, m_flap = kNullEntity, m_hull = kNullEntity,
           m_camera = kNullEntity, m_eye = kNullEntity;
    int m_gunPart = -1, m_mastPart = -1, m_flapPart = -1;
    std::vector<int> m_wheelParts;
    std::vector<size_t> m_wheelsGoing;
    std::unique_ptr<Chassis> m_chassis;
    std::shared_ptr<Locker> m_locker; // only a Locker has one
    std::shared_ptr<Gantry> m_gantry; // and only a Gantry this
    std::shared_ptr<Automaton> m_machine; // each of the second set
    Wits m_wits;
    TideRetreat m_tide;
    float m_wet = -1.0e9f; // ground below this is under water, or soon will be

    vec3 m_position{0.0f};
    float m_yaw = 0.0f, m_gunPitch = 0.0f;
    Mood m_mood = Mood::Working;
    float m_moodTime = 0.0f, m_notice = 0.0f, m_unseen = 0.0f, m_clock = 0.0f, m_flinch = 0.0f;
    vec3 m_lastSeen{0.0f};
    size_t m_leg = 0;        // where on the route
    float m_wait = 0.0f;
    // Drover
    float m_nextBurst = 0.0f, m_warn = 0.0f, m_shotTimer = 0.0f, m_moveTime = 0.0f;
    float m_turretYaw = 0.0f, m_louvre = 0.0f, m_louvreTime = 0.0f, m_recoil = 0.0f, m_ramWarn = 0.0f, m_ramTime = 0.0f, m_ramRest = 0.0f, m_scan = 0.0f;
    int m_shotsLeft = 0, m_sinceMove = 0, m_bursts = 0, m_searchStop = 0;
    bool m_moving = false, m_dashing = false, m_ramming = false, m_ramHit = false, m_crippled = false, m_disarmed = false;
    bool m_held = false, m_heldOpen = false;
    float m_heldTurret = 0.0f, m_heldPitch = 0.0f, m_charge = 0.0f; // the charge follows from m_warn
    bool m_ramWall = false;
    float m_marches = 0.0f; // m/s, for this step: march()
    vec3 m_marchTo{0.0f};
    bool m_attends = false; // for this step: stays with what draws it
    // Bulwark
    struct Tile {
        Entity entity = kNullEntity;
        int part = -1;
        const char* mesh = "";
        std::vector<Entity> more; // boxes, where one does not follow its shape
        bool is(Entity e) const { return e == entity || std::find(more.begin(), more.end(), e) != more.end(); }
    };
    std::vector<Tile> m_tiles; // still on it
    std::vector<int> m_tilesOf; // how many each part had
    Entity m_roofFlap = kNullEntity;
    std::array<Entity, 2> m_tubes{kNullEntity, kNullEntity};
    int m_roofPart = -1, m_sightPart = -1;
    float m_sinceLob = 1.0e3f;
    vec3 m_railFrom{0.0f}, m_railWay{0.0f}; // the line once it stands still
    bool m_railLocked = false;
    // Lark
    vec3 m_velocity{0.0f};
    struct LarkFan {
        Entity duct = kNullEntity, rotor = kNullEntity, skid = kNullEntity;
        int part = -1;
        float hangs = 0.0f; // 0..1: the duct sags once its fan is gone
    };
    std::array<LarkFan, 2> m_fans;
    Pass m_pass = Pass::Circle;
    float m_passTime = 0.0f, m_sinceDive = 0.0f;
    vec3 m_line{0.0f}, m_lineWay{0, 0, -1}; // the middle of the ground it shoots along, and which way
    int m_pairs = 0;
    float m_angle = 0.0f, m_fanSpeed = 30.0f, m_fanTurn = 0.0f, m_pitch = 0.0f, m_roll = 0.0f;
    // Picker
    Rush m_rush = Rush::Weave;
    std::array<int, 2> m_emitters{-1, -1};
    std::array<Entity, 2> m_glows{kNullEntity, kNullEntity}, m_muzzles{kNullEntity, kNullEntity};
    std::vector<Entity> m_arms; // the model's legs are one piece each, from hip to hub
    float m_rushTime = 0.0f, m_turnTime = 0.0f, m_side = 1.0f;
    float m_headUp = 0.0f, m_headYaw = 0.0f; // of the way up; radians from where its hull points
    bool m_blocked = false; // can't get any closer
    // Tripped by a line
    float m_lies = 0.0f, m_tripRest = 0.0f; // s left of each; the rest begins when it is up
    // End
    bool m_dead = false, m_finished = false;
    float m_deadTime = 0.0f, m_finishedTime = 0.0f;
    std::vector<Entity> m_hanging;  // broken, but not off yet
    vec3 m_lastHit{0.0f}, m_lastPush{0.0f};
    bool m_burst = false;           // killed through its weak point
    std::vector<float> m_givesWay;  // when each leg does, in seconds after it died
    float m_landed = 0.0f;          // when its hull came down; zero before that
    bool m_turretOff = false;
    quat m_looks{1, 0, 0, 0};       // the Bulwark's sight, the Lark's camera
};

// A loose object made from an entity's place and look (plates, body parts, dropped cargo).
Entity spawnDebris(RobotContext& c, const Transform& where, const Material* look, const MeshRef& mesh, const vec3& velocity, float life,
                   const CollisionShape& shape = CollisionShape::box(vec3(0.5f)));

} // namespace wl
