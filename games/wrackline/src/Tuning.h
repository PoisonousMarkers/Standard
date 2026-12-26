#pragma once
// Every number that decides how the test feels, in plain structs described with the engine's
// reflection. The same description loads and saves them (assets/data/*.json, reloaded while
// the game runs) and draws the sliders of the live panel. The defaults here are the values on
// the "Build first" boards of the design document.
#include "GadgetTuning.h"
#include "GantryTuning.h"
#include "LockerTuning.h"
#include "MachineTuning.h"
#include <Standard.h>
#include <array>
#include <string>
#include <string_view>

namespace wl {

using namespace sd;

struct MovementTuning {
    // Speeds, m/s
    float jogSpeed = 4.4f, backSpeed = 3.6f, sprintSpeed = 6.6f, aimSpeed = 2.4f, crouchSpeed = 2.0f;
    float sprintCone = 50.0f;      // degrees either side of the look direction
    float acceleration = 12.0f;    // sharpness on the ground
    float sprintBuild = 5.0f;      // the same, for the last part up to a sprint
    float turning = 11.0f;         // how fast the way you go swings round to where you steer, keeping its speed
    float airControl = 0.25f;      // share of it in the air
    // Body
    float standHeight = 1.8f, crouchHeight = 1.2f, crouchTime = 0.18f;
    // Jump
    float jumpSpeed = 6.25f, coyoteTime = 0.10f, bufferTime = 0.12f;
    // Slide
    float slideSpeed = 8.0f, slideEndSpeed = 3.0f, slideTime = 0.9f;
    float slideKeepSlope = 8.0f;   // degrees downhill that keep it going
    float slideSteer = 70.0f;      // degrees a second
    // Climbing
    float mantleMin = 0.5f, mantleLowMax = 1.2f, mantleMax = 2.2f;
    float mantleLowTime = 0.45f, mantleHighTime = 0.95f, mantleKeepSpeed = 0.7f;
    // Roll
    float rollDistance = 4.0f, rollTime = 0.6f;
    // Stamina
    float staminaMax = 100.0f, staminaRefill = 20.0f, staminaDelay = 0.8f, staminaUnblock = 20.0f;
    float sprintCost = 10.0f, slideCost = 12.0f, jumpCost = 8.0f, mantleHighCost = 10.0f, rollCost = 25.0f;
    // Falling
    float fallSafe = 4.0f, fallDamage = 12.0f;
    // Load, water and silt
    float carried = 8.0f;          // kg
    float wadeSpeed = 0.75f, deepWadeSpeed = 0.5f, swimSpeed = 1.8f, siltSpeed = 0.7f;
    // Heard from, metres
    float noiseJog = 18, noiseSprint = 30, noiseAim = 8, noiseCrouch = 4, noiseSlide = 22, noiseJump = 18;
    float noiseMantleLow = 10, noiseMantleHigh = 14, noiseRoll = 20;
    float noiseSplash = 6, noiseWade = 28, noiseSwim = 12, noiseSilt = 8;
    float quietBoots = 0.6f;       // placeholder: share of the distance steps, landings and slides are heard from in quiet boots
    bool freeClimb = false;        // out of breath you can climb high too. Set by a skill, not by the file
};

struct CameraTuning {
    float distance = 2.6f, aimDistance = 1.3f;
    float shoulder = 0.45f, aimShoulder = 0.38f, shoulderTime = 0.18f;
    float pivotHeight = 1.55f, crouchPivot = 0.95f;
    float fov = 55.0f, aimFov = 40.0f, sprintFov = 5.0f;
    float pitchMin = -70.0f, pitchMax = 75.0f;
    float sweepRadius = 0.2f, returnTime = 0.25f, fadeDistance = 0.6f;
    float stepSmoothing = 16.0f;   // how fast the view follows a stair
    float follow = 14.0f;          // how closely the view keeps up when you start, stop and turn
    float landDip = 0.06f;         // metres the view drops on a 5 m/s landing
};

// How the body and the view carry their weight. None of it changes a speed, a distance or a time in
// MovementTuning: it is how the same movement looks. `fluid` off is the test as Ryan played it in version 3.
struct MotionTuning {
    bool fluid = true;
    float footTurn = 40.0f;        // degrees you can look round before the feet step after you
    float stepTime = 0.26f;        // seconds such a step takes
    float bounce = 1.0f;           // how much the body rises and sinks in a run, times
    float lean = 1.0f;             // how much it leans into a start, a stop and a turn, times
    float cameraBack = 0.25f;      // metres the view drops back in a sprint
    float cameraRoll = 1.0f;       // degrees the view tips into a turn at full speed
};

struct ControlSettings {
    float sensitivity = 1.0f, aimSensitivity = 0.75f, stickSpeed = 180.0f;
    bool invertY = false, sprintToggle = false, crouchHold = false, aimToggle = false, shake = true, hints = true;
    float volume = 0.8f;
};

struct WeaponTuning {
    float damage = 18.0f;          // per pellet
    int pellets = 1;
    int stepsBetweenShots = 7;     // fixed steps of 1/60 s
    bool automatic = true;
    int magazine = 28;
    float reload = 2.2f, reloadEmpty = 2.7f;
    bool shellByShell = false;     // reload is then the time per shell
    float bulletSpeed = 420.0f, bulletDrop = 1.0f; // m/s, share of gravity
    float falloffStart = 40.0f, falloffEnd = 80.0f, falloffDamage = 0.7f;
    float plateDamage = 0.6f;      // share of the damage a plate takes
    float aimTime = 0.22f;
    float hipSpread = 2.4f, aimSpread = 0.15f, spreadPerShot = 0.22f, aimSpreadMax = 1.6f; // degrees
    float recoilUp = 0.55f, recoilSide = 0.25f; // degrees
    float noise = 180.0f;          // metres
    float swapTime = 0.45f;
    friend bool operator==(const WeaponTuning&, const WeaponTuning&) = default;
};

struct ShootingTuning {
    float weakPoint = 2.5f, partToCore = 0.5f;
    float recoilReturn = 0.6f, recoilReturnTime = 0.25f;
    float moveSpreadHip = 0.8f, moveSpreadAim = 0.3f, airSpread = 3.0f, crouchSpread = 0.75f;
    float spreadSettle = 6.0f;     // degrees a second
    float sprintToFire = 0.20f;
    float kick = 0.04f, kickTime = 0.12f;
    float aimPractice = 1.0f;      // times the aim times that a gun's level sets outright. Set by a skill, not by the file
};

// `fresh` draws and sounds reloads the new way and keeps a press of the key that comes a moment too early;
// off is version 4. No reload takes longer or shorter for it. The other two are proposals and change the
// rules for a reload that is broken off: off until somebody chooses them.
struct ReloadTuning {
    bool fresh = true;
    bool seatedCounts = false; // once the new magazine clicks home the rounds are in, whatever comes after
    bool keepsTime = false;    // taken up again it needs the time that was left, not the longer one of an empty gun
    float practice = 1.0f;     // times every reload, on top of the gun and its parts. Set by a skill, not by the file
};

struct RobotTuning {
    // Drover
    float droverPatrol = 2.0f, droverFight = 4.5f, droverDash = 5.5f, droverFiring = 2.0f, droverNear = 12.0f, droverFar = 25.0f;
    float droverTurn = 60.0f, turretTurn = 70.0f; // degrees a second
    float gunUp = 25.0f, gunDown = 15.0f;         // degrees
    float ventTime = 3.0f, patrolStop = 4.0f;     // louvres open after two bursts, and at each stop on patrol
    float droverSenses = 8.0f, droverBlind = 20.0f; // notices you all round within this; how far it sees without its mast
    float droverSightRange = 45.0f, droverSightCone = 90.0f, noticeNear = 0.4f, noticeFar = 2.5f;
    float leavesEarly = 0.0f;  // s before the water is at its hull that a machine leaves for high ground. OPEN QUESTION: do the slow ones need it?
    int attacksPerSecond = 2; // how many robots may start an attack within a second; 0: all of them
    int burstShots = 12;
    float burstDamage = 3.0f, burstTime = 0.3f, burstEvery = 1.6f, burstWarning = 0.6f, aimLag = 0.25f, robotBulletSpeed = 90.0f;
    float aimLead = 0.0f;          // 0 aims where you were; 1 also adds the way you were moving
    float robotSpread = 0.6f;      // degrees
    float curiousTime = 8.0f, loseSightTime = 6.0f, searchTime = 20.0f;
    float chase = 20.0f; // PLACEHOLDER: m it leaves its own ground for, after you; half of that for a Bulwark
    float ramSpeed = 6.0f, ramDamage = 25.0f, ramWarning = 0.6f, ramRest = 1.2f;
    float droverCore = 240, nosePlate = 90, sidePlate = 60, louvrePlate = 60, turretPlate = 60, droverGun = 110, droverMast = 40, droverWheel = 70;
    float oneWheelGone = 0.7f, moreWheelsGone = 0.4f; // share of its speed
    // Bulwark
    float bulwarkCore = 700.0f, bulwarkFront = 200.0f, bulwarkSide = 150.0f, bulwarkLouvre = 120.0f, bulwarkGun = 220.0f, bulwarkSight = 60.0f,
          bulwarkWheel = 120.0f, bulwarkPatrol = 1.5f, bulwarkFight = 3.0f, bulwarkPerWheel = 0.15f, bulwarkTurn = 30.0f, bulwarkTurret = 35.0f,
          bulwarkNear = 15.0f, bulwarkFar = 40.0f, bulwarkSees = 60.0f, bulwarkRamSpeed = 7.0f, bulwarkRamDamage = 55.0f, bulwarkRamWarning = 1.0f,
          bulwarkCrash = 3.0f, railDamage = 70.0f, railReach = 150.0f, railCharge = 1.5f, railFreeze = 0.4f, railFreezeBlind = 0.8f,
          railEvery = 6.0f, railVent = 3.5f, shellsAfter = 4.0f, shellsEvery = 12.0f, shellReach = 40.0f, shellDamage = 40.0f,
          shellRadius = 3.0f;
    // Lark
    float larkCore = 45, larkFan = 30, larkSees = 40.0f, larkLow = 6.0f, larkHigh = 9.0f, larkSpeed = 6.0f;
    float larkNotice = 1.5f;   // s; twice that when you crouch
    float larkEvery = 6.0f, larkWarning = 0.8f, larkDiveSpeed = 9.0f, larkDive = 5.0f, larkClimb = 12.0f, larkDamage = 4.0f;
    int larkPairs = 12; // one a metre
    // Picker
    float pickerCore = 60, pickerEmitter = 30, pickerWheel = 25, pickerRun = 6.0f, pickerCrawl = 1.2f, pickerSees = 25.0f;
    float pickerNotice = 0.6f; // s; twice that when you crouch
    float pickerStops = 5.0f, pickerWarning = 0.6f, pickerAway = 2.0f, pickerRam = 10.0f;
    float pulseDamage = 3.0f, pulseReach = 8.0f, pulseHeight = 0.44f, pulseSpeed = 30.0f, pulseWidth = 0.12f;
};

// You: nothing heals by itself, only bandages do.
struct HealthTuning {
    float health = 100.0f;
    float bandageHeals = 40.0f, bandageTime = 3.0f;
    int bandagesAtStart = 2, bandagesMost = 4;
    float bandageReturns = 20.0f;  // seconds until a picked up one is back (test yard only)
    float stimTime = 1.5f;         // placeholder: seconds to use one
    bool bandageAtJog = false;     // else no faster than the aimed walk. Set by a skill, not by the file
};

// Saves hold these numbers, so a new gun goes at the end.
enum WeaponId { kHalyard = 0, kScupper = 1, kBodkin = 2, kGaff, kSprat, kFid, kLongshore, kWindlass, kDonkey, kKeelson, kBollard, kKedge, kWeaponCount };
inline constexpr int kYardGuns = 3; // the test yard has the first three, on keys 1 to 3
const char* weaponName(int id);     // "HALYARD", as in weapons.json
const char* weaponItem(int id);     // "halyard", as in items.json
int weaponOf(std::string_view item); // -1: no gun

struct Tuning {
    MovementTuning move;
    CameraTuning camera;
    MotionTuning motion;
    ControlSettings controls;
    ShootingTuning shooting;
    ReloadTuning reload;
    std::array<WeaponTuning, kWeaponCount> weapons;
    HealthTuning health;
    RobotTuning robots;
    LockerTuning locker;
    GantryTuning gantry;
    SkuaTuning skua;
    RookeryTuning rookery;
    LurcherTuning lurcher;
    MantletTuning mantlet;
    BailiffTuning bailiff;
    HeronTuning heron;
    GannetTuning gannet;
    UrchinTuning urchin;
    CongerTuning conger;
    HearingTuning hearing; // GadgetTuning.h
    GadgetTuning gadgets;
    LineGunTuning lineGun;
    Tuning();
};

// One named group of values: what the JSON files and the live panel are made of.
struct TuningSection {
    const char* file;  // "movement", "weapons", "robots" or "gadgets"
    std::string name;  // key in the file, title in the panel
    const ComponentInfo* info;
    void* data;
};
std::vector<TuningSection> tuningSections(Tuning& t);

// Reads assets/data/{movement,weapons,robots,gadgets}.json over `t`. Missing files and keys keep
// their value; a broken file is reported and skipped. False if any file was broken.
bool loadTuning(Tuning& t);
bool parseTuning(Tuning& t, const std::string& file, const std::string& text, std::string* error = nullptr);
std::string writeTuning(Tuning& t, const std::string& file);

} // namespace wl
