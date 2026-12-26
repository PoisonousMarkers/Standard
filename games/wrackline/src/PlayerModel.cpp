#include "PlayerModel.h"
#include "PlayerGravity.h"
#include "LineGunView.h"
#include "Props.h"
#include "Footwork.h"
#include "Rig.h"
#include "Roll.h"
#include "Trunk.h"
#include "Arms.h"
#include "Contact.h"
#include "ReloadBody.h"
#include <filesystem>
#include <string>
#include <cstdlib>
#include <algorithm>
#include <array>

namespace wl {

namespace {

// Proportions, metres. Feet at 0, top of the helmet at 1.80.
constexpr float kPelvis = 1.0f, kThigh = 0.455f, kShin = 0.455f, kHipWidth = 0.105f;
constexpr float kToShoulder = 0.435f, kShoulderWidth = 0.205f, kUpperArm = 0.30f, kForearm = 0.31f;

const vec3 kSuit = color::hex(0x55606b), kSuitDark = color::hex(0x39424b), kVest = color::hex(0x7c6a4c);
const vec3 kPack = color::hex(0xb5552c), kStrap = color::hex(0x2b2f33), kHelmet = color::hex(0xc9c4b4);
const vec3 kVisor = color::hex(0x1b2b33), kGlove = color::hex(0x26292c), kBoot = color::hex(0x2c2a28);
const vec3 kSteel = color::hex(0x4a4f52), kWood = color::hex(0x8a5a34), kMark = color::hex(0xe0b43a), kBrass = color::hex(0xb98b3e);

quat rx(float a) { return glm::angleAxis(a, vec3(1, 0, 0)); }
quat ry(float a) { return glm::angleAxis(a, vec3(0, 1, 0)); }
quat rz(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }

float wrap(float a) {
    while (a > math::kPi) a -= math::kTau;
    while (a < -math::kPi) a += math::kTau;
    return a;
}
float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}
// 0 outside [a, d], 1 inside [b, c].
float bump(float t, float a, float b, float c, float d) { return smooth((t - a) / (b - a)) * (1.0f - smooth((t - c) / (d - c))); }

vec3 safeNormal(const vec3& v, const vec3& otherwise) {
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : otherwise;
}

struct Frame {
    vec3 at{0.0f};
    quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 point(const vec3& local) const { return at + turn * local; }
    static Frame mix(const Frame& a, const Frame& b, float t) { return {math::lerp(a.at, b.at, t), glm::slerp(a.turn, b.turn, t)}; }
};

// -Z along `forward`, +Y as close to `up` as it gets.
quat facing(const vec3& forward, const vec3& up) {
    const vec3 z = -forward;
    vec3 x = glm::cross(up, z);
    if (glm::length(x) < 1e-4f) x = glm::cross(vec3(0.0f, 0.0f, 1.0f), z);
    x = safeNormal(x, vec3(1, 0, 0));
    return glm::normalize(glm::quat_cast(mat3(x, glm::cross(z, x), z)));
}

// A limb piece from a to b: its -Y runs along the limb, its -Z looks towards `front`.
Frame limb(const vec3& a, const vec3& b, const vec3& front) {
    const vec3 y = safeNormal(a - b, vec3(0, 1, 0));
    vec3 z = -(front - y * glm::dot(front, y));
    z = safeNormal(z, safeNormal(glm::cross(vec3(1, 0, 0), y), vec3(0, 0, 1)));
    return {(a + b) * 0.5f, glm::normalize(glm::quat_cast(mat3(glm::cross(y, z), y, z)))};
}


struct Bend {
    vec3 middle{0.0f}, end{0.0f};
};
// Two bones from `root` towards `target`, the joint pushed out towards `pole`.
Bend reach(const vec3& root, const vec3& target, const vec3& pole, float upper, float lower) {
    const vec3 d = target - root;
    const vec3 along = safeNormal(d, vec3(0, -1, 0));
    const float length = math::clamp(glm::length(d), std::abs(upper - lower) + 0.02f, (upper + lower) * 0.998f);
    const float x = (length * length + upper * upper - lower * lower) / (2.0f * length);
    const float h = std::sqrt(std::max(upper * upper - x * x, 0.0f));
    const vec3 side = safeNormal(pole - along * glm::dot(pole, along), vec3(0, 0, 1));
    return {root + along * x + side * h, root + along * length};
}

// Follows a value the way something with weight does: no edge when the target jumps, and with
// `damping` below 1 a little past it and back.
struct Spring {
    float at = 0.0f, speed = 0.0f;
    float to(float target, float quick, float damping, float dt) {
        const int steps = std::max(1, static_cast<int>(std::ceil(dt * 120.0f)));
        const float h = dt / static_cast<float>(steps);
        for (int i = 0; i < steps; ++i) {
            speed += (quick * quick * (target - at) - 2.0f * damping * quick * speed) * h;
            at += speed * h;
        }
        return at;
    }
    void put(float v) { at = v, speed = 0.0f; }
};

// How far the hips turn from the look towards where you go, radians: all the way for a run half ahead,
// not quite when it goes sideways, and backwards the other way round. Less with the gun up, and less
// where the shoulder with the gun would be left behind.
float hipsFor(float travel, float steady, float side) {
    static constexpr float kAt[] = {0, 45, 70, 90, 112, 135, 180}, kFree[] = {0, 45, 66, 62, 0, -42, 0}, kAimed[] = {0, 40, 48, 38, 0, -36, 0};
    const float a = math::degrees(std::abs(travel));
    int i = 0;
    while (i < 5 && a > kAt[i + 1]) ++i;
    const float u = math::saturate((a - kAt[i]) / (kAt[i + 1] - kAt[i]));
    const float turn = math::lerp(math::lerp(kFree[i], kFree[i + 1], u), math::lerp(kAimed[i], kAimed[i + 1], u), steady);
    const float out = travel < 0.0f ? -1.0f : 1.0f; // 1: to the left
    return math::radians(turn) * out * (1.0f - 0.10f * std::max(out * side, 0.0f));
}

enum Joint { kPelvisJ, kChestJ, kHeadJ, kThighL, kThighR, kShinL, kShinR, kFootL, kFootR, kArmL, kArmR, kForeL, kForeR, kHandL, kHandR,
             kGun0, kGun1, kGun2, kMagazine = kGun0 + kWeaponCount, kHolsterR, kHolsterL, kJointCount };

// Values that follow a script, and don't jump when the script is broken off or taken up in the middle:
// what they were off by, and how fast they went, dies away.
struct Carried {
    vec3 last{0.0f}, speed{0.0f}, off{0.0f}, offSpeed{0.0f};
    vec3 to(const vec3& now, bool cut, float quick, float dt) {
        if (cut) off = last - now, offSpeed = speed;
        const int steps = std::max(1, static_cast<int>(std::ceil(dt * 120.0f)));
        const float h = dt / static_cast<float>(steps);
        for (int i = 0; i < steps; ++i) {
            offSpeed += (-quick * quick * off - 2.0f * quick * offSpeed) * h;
            off += offSpeed * h;
        }
        const vec3 next = now + off;
        if (dt > 1e-5f) {
            speed = (next - last) / dt;
            if (const float s = glm::length(speed); s > 6.0f) speed *= 6.0f / s;
        }
        return last = next;
    }
    void put(const vec3& v) { *this = {v}; }
};

// A place that is followed exactly as long as it moves no quicker than a hand can, and is run after when it does: off
// with a strong pull, and slower again before it is there.
struct Chased {
    static constexpr float kMost = 9.5f, kPull = 260.0f; // m/s, m/s^2
    vec3 at{0.0f}, speed{0.0f}, was{0.0f};
    bool behind = false;
    vec3 to(const vec3& now, bool jump, float dt) {
        const vec3 goes = dt > 1e-5f ? (now - was) / dt : vec3(0.0f);
        was = now;
        if (jump || dt <= 1e-5f) return behind = false, speed = vec3(0.0f), at = now;
        behind = behind || glm::length(now - at) > kMost * dt;
        if (!behind) return speed = (now - at) / dt, at = now;
        const int steps = std::max(1, static_cast<int>(std::ceil(dt * 240.0f)));
        const float h = dt / static_cast<float>(steps);
        for (int i = 0; i < steps; ++i) {
            const vec3 left = now - goes * (dt - h * static_cast<float>(i + 1)) - at;
            const float far = glm::length(left), gone = glm::length(goes);
            const vec3 with = gone > 0.8f * kMost ? goes * (0.8f * kMost / gone) : goes;
            vec3 wants = with + (far > 1e-5f ? left / far * std::min(kMost, std::min(std::sqrt(1.3f * kPull * far), far / h)) : vec3(0.0f));
            if (const float v = glm::length(wants); v > kMost) wants *= kMost / v;
            const vec3 more = wants - speed;
            const float m = glm::length(more), most = kPull * h;
            speed += m > most ? more * (most / m) : more;
            at += speed * h;
            if (far < 0.012f && glm::length(speed - goes) < 1.5f) { behind = false; break; }
        }
        return behind ? at : at = now;
    }
};

// Where hands and magazine go on each gun, in its own space: the origin is the shoulder end,
// the barrel runs down -Z to gunLength(). By gunLike(), as all that follows: the others borrow.
struct GunShape {
    vec3 grip, front, magazine;
    float muzzle; // how far ahead; the shot itself starts at gunLength()
};
const std::array<GunShape, 3> kGunShapes{{
    {{0.0f, -0.105f, -0.27f}, {0.0f, -0.055f, -0.56f}, {0.0f, -0.10f, -0.40f}, gunLength(kHalyard)},
    {{0.0f, -0.10f, -0.20f}, {0.0f, -0.075f, -0.50f}, {0.0f, -0.07f, -0.33f}, gunLength(kScupper)},
    {{0.0f, -0.085f, -0.24f}, {-0.02f, -0.095f, -0.25f}, {0.0f, -0.14f, -0.235f}, gunLength(kBodkin)},
}};
// The models: how far ahead of the shoulder their own origin sits (the barrel lies on the line of
// the shot), where the front hand takes them along the barrel, and how far the action slides.
struct GunFit {
    float ahead, front, slide;
    const char* action;
    vec3 well, palm; // which way the magazine comes out; where the palm takes it, from GunShape::magazine
};
const std::array<GunFit, 3> kGunFits{{{0.46f, -0.55f, 0.051f, "bolt", {0.0f, -1.0f, 0.0f}, {0.0f, -0.085f, 0.03f}},
                                      {0.43f, -0.43f, 0.051f, "bolt", {0.0f, -1.0f, 0.0f}, {0.0f, -0.055f, 0.01f}},
                                                 {0.27f, 0.0f, 0.028f, "slide", {0.0f, -0.955f, 0.297f}, {0.0f, -0.05f, 0.018f}}}};
// The fluid way: how a long gun is carried when nobody is about to shoot, and in a sprint; the pistol. Seen
// from the middle of the shoulders, for the right one: where its shoulder end is, then yaw, pitch and roll.
struct Carry {
    vec3 at, turn;
};
const std::array<Carry, 3> kEasy{{{{0.190f, -0.135f, -0.175f}, {0.60f, -0.44f, 0.18f}}, {{0.190f, -0.135f, -0.185f}, {0.62f, -0.47f, 0.18f}}, {{0.13f, -0.20f, -0.10f}, {0.42f, -0.75f, 0.10f}}}};
// In a sprint the long ones go up across the chest, far enough out for the butt to pass under the forearm; the
// pistol is in one hand, and both arms swing.
// An arm that runs along, in the space of the chest: it drives from the shoulder with the elbow bent, the hand from the
// hip up to before the chest. `forward` -1..1: how far ahead it is; `hard` 0 a jog .. 1 a sprint.
struct RunningArm {
    vec3 hand, elbow; // the palm, and where the elbow points
    float fore = 0.0f; // the forearm's angle in the side view: 0 straight down, a quarter turn level
};
RunningArm runningArm(float out, float forward, float hard, float bend) {
    const float upper = math::lerp(-0.22f, -0.12f, hard) + math::lerp(0.42f, 0.62f, hard) * forward, fore = upper + bend + 0.05f * forward;
    const vec3 way(out * (0.09f - 0.02f * forward), -std::cos(upper), -std::sin(upper));
    const vec3 on = glm::normalize(vec3(-out * (0.07f + 0.34f * std::max(forward, 0.0f)), -std::cos(fore), -std::sin(fore)));
    const vec3 elbow = vec3(out * 0.215f, -0.035f, -0.03f * forward) + 0.30f * glm::normalize(way);
    return {elbow + 0.375f * on, vec3(out * 0.08f, way.y * 0.6f - 0.2f, 0.75f - 0.35f * forward), fore};
}

// Free hands. Let the forearm follow the shoulder a little late. Keep a walking hand
// beside the thigh, folding the elbow progressively as the steps lengthen.
RunningArm freeArm(float out, float speed, float lead, float follow) {
    const float jog = smooth((speed - 2.4f) / 2.0f), sprint = smooth((speed - 4.4f) / 2.2f);
    const float range = (0.30f + 0.14f * jog + 0.12f * sprint) * math::saturate(speed / 2.6f);
    const float drive = out * range;
    const float back = 0.18f + 0.14f * jog;
    const float upper = drive * lead - back;
    // Fold the elbow as the hand comes up in front, open it as the hand passes the hip.
    const float bend = 0.50f + 0.68f * jog + 0.22f * sprint + 0.20f * jog * out * lead;
    const float fore = drive * follow - back + bend;
    const vec3 elbow = vec3(out * kShoulderWidth, -0.03f, 0.0f) + kUpperArm * glm::normalize(vec3(out * 0.16f, -std::cos(upper), -std::sin(upper)));
    const vec3 way = glm::normalize(vec3(out * (0.04f - 0.12f * jog - 0.16f * std::max(upper, 0.0f)), -std::cos(fore), -std::sin(fore)));
    return {elbow + (kForearm + 0.065f) * way, vec3(out * 0.16f, -std::sin(fore), std::cos(fore)), fore};
}

const std::array<Carry, 3> kRunning{{{{0.175f, -0.120f, -0.175f}, {1.08f, -0.52f, 0.30f}}, {{0.175f, -0.120f, -0.185f}, {1.06f, -0.54f, 0.30f}}, {{0.25f, -0.27f, -0.02f}, {0.20f, 0.10f, -0.10f}}}};
// Of the long guns on the back, how far the thicker side stands off the pack.
constexpr std::array<float, kWeaponCount> kOnPack{0.325f, 0.330f, 0.0f, 0.327f, 0.0f, 0.0f, 0.350f, 0.335f, 0.385f, 0.338f, 0.340f, 0.0f};
constexpr float kStandardReach = 0.282f; // m behind the middle of the body, the back of the standard pack
// What a shot does to each gun: metres back, radians up, sideways and round.
struct Push {
    float back, up, yaw, roll;
};
constexpr std::array<Push, kWeaponCount> kPush{{
    {0.032f, 0.027f, 0.008f, 0.031f}, // Halyard
    {0.087f, 0.109f, 0.019f, 0.075f}, // Scupper
    {0.029f, 0.115f, 0.017f, 0.062f}, // Bodkin
    {0.030f, 0.035f, 0.011f, 0.035f}, // Gaff: light, so it moves more
    {0.017f, 0.043f, 0.014f, 0.037f}, // Sprat: little and often
    {0.049f, 0.172f, 0.026f, 0.094f}, // Fid
    {0.075f, 0.084f, 0.012f, 0.044f}, // Longshore
    {0.065f, 0.078f, 0.017f, 0.062f}, // Windlass
    {0.026f, 0.016f, 0.011f, 0.022f}, // Donkey: its weight holds it down
    {0.055f, 0.049f, 0.011f, 0.037f}, // Keelson
    {0.123f, 0.144f, 0.024f, 0.094f}, // Bollard
    {0.020f, 0.074f, 0.012f, 0.044f}, // Kedge: the long tube is heavy in front
}};
// What holds a long gun on the back: two bands round it, where its model is slim enough. Half its width there, how far
// it reaches down and up, and where along it, in the model's space.
struct Band {
    int gun;
    float half, low, high, z;
};
constexpr Band kBands[] = {
    {kHalyard, 0.035f, -0.038f, 0.114f, 0.36f},   {kHalyard, 0.032f, -0.015f, 0.092f, -0.24f},
    {kScupper, 0.032f, -0.073f, 0.088f, 0.36f},   {kScupper, 0.031f, -0.042f, 0.084f, -0.24f},
    {kGaff, 0.023f, -0.031f, 0.087f, 0.36f},      {kGaff, 0.028f, -0.006f, 0.095f, -0.18f},
    {kLongshore, 0.030f, -0.047f, 0.117f, 0.36f}, {kLongshore, 0.034f, -0.010f, 0.093f, -0.24f},
    {kWindlass, 0.029f, -0.067f, 0.104f, 0.36f},  {kWindlass, 0.038f, -0.023f, 0.090f, -0.24f},
    {kDonkey, 0.036f, -0.037f, 0.104f, 0.36f},    {kDonkey, 0.077f, -0.019f, 0.181f, -0.28f},
    {kKeelson, 0.046f, -0.044f, 0.128f, 0.36f},   {kKeelson, 0.043f, -0.020f, 0.104f, -0.24f},
    {kBollard, 0.035f, -0.079f, 0.094f, 0.36f},   {kBollard, 0.036f, -0.050f, 0.088f, -0.24f},
};
constexpr vec3 kBoltHandle{0.085f, 0.068f, 0.150f}; // of the first two long guns, in the model's space; the others have a joint there
const GunFit& fitOf(size_t gun) { return kGunFits[static_cast<size_t>(gunLike(static_cast<int>(gun)))]; }

// Longer along the barrel, from the shoulder end. The front hand stays where the arm reaches.
GunShape longer(GunShape s, float by) {
    s.grip.z *= by, s.magazine.z *= by, s.muzzle *= by;
    return s;
}
std::array<GunShape, kWeaponCount> shapesOfAll() {
    std::array<GunShape, kWeaponCount> all;
    for (size_t g = 0; g < all.size(); ++g) all[g] = longer(kGunShapes[static_cast<size_t>(kGunKinds[g].like)], kGunKinds[g].length);
    return all;
}

} // namespace

PlayerPose playerPose(const Sim& sim, float alpha) {
    const PlayerMotor& motor = sim.motor();
    const GunRack& guns = sim.guns();
    PlayerPose p;
    p.feet = motor.feet(alpha);
    p.motion = sim.tuning().motion;
    p.world = &sim.physics();
    p.velocity = p.motion.fluid ? motor.velocity(alpha) : motor.velocity();
    p.rising = motor.velocity().y;
    p.yaw = sim.yaw();
    p.pitch = sim.pitch();
    p.state = motor.state();
    p.sprinting = motor.sprinting();
    p.bare = guns.bare();
    p.tool = sim.line().busy();
    p.gunLowered = motor.gunLowered() || sim.tending() || p.bare || p.tool; // with no gun the arms are their own
    p.alive = sim.alive();
    p.crouch = motor.crouchBlend(alpha);
    p.aim = std::max(sim.aimBlend(alpha), sim.lineBlend(alpha));
    p.stride = motor.stridePhase(alpha);
    p.climb = motor.climbProgress(alpha);
    p.climbsLedge = p.state == MoveState::Climb, p.ledge = motor.climbEdge(), p.ledgeWay = motor.climbDirection();
    p.roll = motor.rollProgress(alpha);
    p.rollDirection = motor.rollDirection();
    p.melee = sim.melee(alpha);
    p.bandage = sim.bandageProgress();
    p.stim = sim.stimProgress();
    p.vest = sim.vest();
    p.vestMost = sim.vestMost();
    p.reload = guns.reloadProgress();
    p.load = guns.reloadView(alpha / 60.0f);
    p.swap = guns.swapProgress();
    p.swapTime = guns.weapon(guns.next()).swapTime;
    p.sinceShot = guns.sinceShot();
    if (sim.partChange().active() && sim.partChange().gun() == guns.current() && !guns.swapping()) {
        p.change = std::min(sim.partProgress(), 0.999f);
        p.changing = sim.partChange().slot();
    }
    p.dip = sim.cameraRig().dip(alpha);
    p.kick = guns.kick(alpha / 60.0f);
    p.weapon = guns.current();
    p.nextWeapon = guns.next();
    for (int g = 0; g < kWeaponCount; ++g) p.has[static_cast<size_t>(g)] = guns.has(g);
    p.side = sim.cameraRig().side(alpha);
    p.slideDirection = motor.slideDirection();
    p.gun = sim.gun(alpha);
    p.hasTool = sim.line().has();
    p.toolOut = sim.line().out();
    p.toolPulls = sim.line().pulling() ? 1.0f : 0.0f;
    if (const LineGun::Ride* ride = sim.line().riding()) {
        const FixedLine& l = sim.line().lines()[static_cast<size_t>(ride->line)];
        const float at = ride->at - (ride->out ? 1.0f : -1.0f) * ride->speed * (1.0f - alpha) / 60.0f; // where the trolley is drawn
        p.line.hangs = l.at(at).y - p.feet.y; // also on the way up to it, so that the hands are on it at once
        p.line.along = at, p.line.slides = ride->slides;
        p.line.way = glm::normalize(l.to - l.from) * (ride->out ? 1.0f : -1.0f);
    }
    p.stepsUp = sim.stepUp.active();
    return p;
}

namespace {
// How a hand holds on to a line you hang from: the trolley's bar, or the line itself, one hand after the other.
struct LineHold {
    vec3 at, fingers, palm;
    float free = 0.0f, grip = 0.75f;
};
LineHold lineHold(const vec3& feet, const PlayerPose::Line& on, bool trolley, float out, const vec3& lookR) {
    const vec3 top = feet + vec3(0, on.hangs, 0), flat = safeNormal(vec3(on.way.x, 0.0f, on.way.z), vec3(0, 0, -1));
    vec3 across = glm::cross(flat, math::kUp);
    if (glm::dot(across, lookR) < 0.0f) across = -across;
    if (trolley) {
        const vec3 palm = glm::normalize(flat * 0.95f + math::kUp * 0.25f);
        return {top + math::kUp * kTrolleyBar + across * (0.145f * out) - palm * 0.018f, glm::normalize(math::kUp - 0.25f * flat - across * (0.12f * out)), palm, 0.15f, 0.78f};
    }
    const float turn = 5.0f * on.along + (out > 0.0f ? math::kPi : 0.0f), off = std::max(-std::sin(turn), 0.0f); // it lets go, and goes ahead under the line
    const vec3 palm = glm::normalize(-across * out + math::kUp * 0.35f);
    return {top + on.way * (0.17f * std::cos(turn)) - math::kUp * (0.075f * off) + across * (0.02f * off * out) - palm * 0.008f, glm::normalize(math::kUp + on.way * 0.25f), palm, 0.3f, 0.80f - 0.55f * off};
}
} // namespace

namespace { constexpr float kToolMoves = 0.76f; } // of toolAway: above it only the hand is on its way
namespace { constexpr float kToolOut = 0.025f, kToolBesideX = 0.46f, kToolBesideZ = -0.22f; } // up it is held this far out; where it goes past the arm
struct PlayerModel::Impl {
    struct Piece {
        Entity entity = kNullEntity;
        Joint joint = kPelvisJ;
        vec3 at{0.0f}, size{1.0f};
        quat turn{1.0f, 0.0f, 0.0f, 0.0f};
        int magazineOf = -1; // shown with this gun only
        bool bandage = false; // shown while using one
        bool stim = false;    // the same
        int holster = -1;     // 0 or 1: shown with a pistol that belongs on that hip
        bool fresh = false;   // the new reload only
        int strap = 0;        // on a gun that is on the back: 1 round it, 2 from there to the pack
    };
    World* world = nullptr;
    std::vector<Piece> pieces;
    MeshRef cube;
    bool visible = true, fresh = true;
    // A gun drawn from its file: all of it follows the gun, but for the action and the magazine.
    struct GunModel {
        Entity root = kNullEntity, action = kNullEntity, magazine = kNullEntity;
        mat4 actionRest{1.0f}, magazineRest{1.0f}; // in the model's space
        vec3 handle = kBoltHandle;                 // what the free hand cocks it by, out to the right
        vec3 origin{0.0f};                         // of the model, in the gun's
        float length = 1.0f;                       // a borrowed model is drawn this much longer
        vec3 point(const vec3& inModel) const { return (origin + inModel) * vec3(1.0f, 1.0f, length); } // in the gun's space
    };
    std::array<GunModel, kWeaponCount> models{};
    std::array<ModelRef, kWeaponCount> files; // those the player has are built when they first show
    std::shared_ptr<GunArt> gunArt; // null: no slots to reach for
    std::array<GunShape, kWeaponCount> shapes = shapesOfAll();
    // The body drawn from its file. Its joints are where the boxes have theirs, but for a shorter shin.
    struct Bone {
        Entity entity = kNullEntity;
        Joint joint = kPelvisJ;
        vec3 at{0.0f};                       // the pivot, in the joint's frame
        quat rest{1.0f, 0.0f, 0.0f, 0.0f};   // from the bone's axes to the joint's, in the file's pose
    };
    Entity body = kNullEntity, spine = kNullEntity;
    std::vector<Bone> bones;
    // What it can wear, on the same skeleton. Only what the pose names is drawn.
    enum Wear { SmallPack, StandardPack, BigPack, Vest50, Vest75, QuietBoots, LookHelmet, LookArms, LookLegs, kWears }; // as in FigureShapes
    std::array<Entity, kWears> worn{};
    static bool wears(const PlayerPose& p, int what) {
        switch (what) {
        case SmallPack: return p.pack == PlayerPose::Pack::Small;
        case StandardPack: return p.pack == PlayerPose::Pack::Standard;
        case BigPack: return p.pack == PlayerPose::Pack::Big;
        case Vest50: return p.vestMost > 0.0f && p.vestMost < 60.0f;
        case Vest75: return p.vestMost >= 60.0f;
        case QuietBoots: return p.quietBoots;
        default: return true; // part of the suit
        }
    }
    Rig rig;                                 // the joints beyond the nineteen, if the file has them
    std::array<Entity, Rig::kMore> more{};
    RigLife life;
    float shin = kShin, hand = 0.0f;         // hand: from the wrist to what it holds

    // Eased between frames.
    float speed = 0.0f, forwardSpeed = 0.0f, sideSpeed = 0.0f;
    float pace = 0.0f;                  // m/s ahead, as the trunk feels it
    Spring hips, chest;                 // yaw
    Spring push, lean;                  // forward and sideways, from speeding up and slowing down
    Spring nearer;                      // how much nearer a gun lies on the back than on the standard pack
    Spring lagYaw, lagPitch;            // the gun trails a quick turn of the view
    Spring crossing;                    // the shoulder it is drawn at
    Spring reachOut; // longReach() of the gun in the hands
    Spring reachBack, settle, relaxed;  // a swap turns the shoulders; the gun coming up; 1 = not about to shoot
    Spring walk;
    std::array<Spring, 19> eased{};     // one for each value eased below
    vec3 velocity{0.0f}, along{0.0f, 0.0f, -1.0f};
    float yaw = 0.0f, pitch = 0.0f;
    // Each gun's way between the hands (0) and where it is carried (1), and the hands' share in it.
    std::array<float, kWeaponCount> out{}, hold{};
    std::array<vec3, 2> elbows{vec3(-0.5f, -1.0f, 0.3f), vec3(0.5f, -1.0f, 0.3f)}; // which way they point, seen from the chest
    float support = 1.0f;               // the front hand is on the gun
    int inHand = 0;
    float toolAway = 1.0f, haul = 0.0f; // the line gun: 1 on the pack; the winch pulls
    bool toolShot = false;
    PlayerPose::Line line;
    Spring swingAlong, swingAside;      // radians you hang aslant from a line
    float sprint = 0.0f, air = 0.0f, slide = 0.0f, climb = 0.0f, roll = 0.0f, bandage = 0.0f, stim = 0.0f, swim = 0.0f, hang = 0.0f, onBar = 0.0f, stowed = 0.0f, gunless = 0.0f, down = 0.0f, still = 1.0f;
    float clock = 0.0f, rise = 0.0f, climbed = 0.0f;
    vec3 ledge{0.0f}, ledgeWay{0.0f, 0.0f, -1.0f}; // the last one it climbed
    float ledgeHigh = 0.0f; // how high above the feet it was when the climb began
    bool hasLedge = false, onLedge = false;
    float bandaged = 0.0f, wound = 0.0f; // the last progress of a bandage; radians the hand went round
    Footwork steps;                     // the fluid way to move only
    int first = 1;                      // the leg ahead in a jump or a slide: 0 left, 1 right
    bool tookOff = false, leaves = false;
    MoveState lastState = MoveState::Ground;
    float sprung = 0.0f;                // 1: this jump is off both feet
    Trunk trunk;                        // the same: hips, chest and head
    Dangling packSwing, hoseSwing;       // what hangs on the body
    std::array<Dangling, 2> pouchSwing{};
    std::array<Weight, 3> hoseLag{};
    Searching search;                   // at a case, a wreck or a bag
    Weight slideUp;                     // metres the hips come up out of a slide
    float rolled = kRollOver;           // progress of the last roll, on past its end into the steps
    bool rolledBack = false;            // which way that was
    float rollSteps = 0.0f;             // radians the steps went on in rolls, where the motor doesn't count them
    quat floor{1.0f, 0.0f, 0.0f, 0.0f}; // how the ground slopes under a roll or a slide, eased
    std::array<float, 2> tiptoe{};      // radians a heel is up further than its step asks, to reach
    bool fluid = true;
    std::array<vec3, 2> knees{vec3(0, 0, -1), vec3(0, 0, -1)}; // which way they point, seen from the hips
    Spring sit;                         // how far a slide has sat down, with a little swing in it
    float slid = 0.0f, flying = 9.0f;   // seconds since a slide, a jump began
    Spring gather;                      // metres the hips stay behind as a jump leaves the floor
    std::array<vec3, 2> pushedAt{};     // where the feet that push it off stand
    std::array<vec3, 2> footWas{}, footLate{}; // the ankles, from the body; what is left of where they were before a climb
    std::array<bool, 2> legsClimb{};
    vec2 pushedHeel{0.0f};              // and how far their heels are up
    float leftFrom = 0.0f;              // how high the floor was
    std::array<bool, 2> pushes{};       // which ones do
    Spring reachDown;                   // 0..1: the legs go out for the ground
    float over = 0.0f;                  // metres the ground is under it in a jump
    Spring getUp;                       // 0..1 at the end of a slide
    std::array<Spring, kWeaponCount> swungOut{}; // radians a gun on the back is kept off the ground
    Spring lift;                        // metres the gun hangs behind the rise and the fall of a jump
    std::array<Frame, kJointCount> drawn{}, before{}; // the last picture, from the feet; the last one of the other way to move
    float feetY = 0.0f, below = 0.0f;   // metres the hips are still behind a step the body took at once, up or down
    float switching = 0.0f;             // 1 just after F4 or F6 .. 0
    // The new reload.
    bool freshReload = true, reloading = false;
    float reloadAt = 1.0f, handling = 0.0f;
    int magazineOf = 0;                  // the gun whose magazine is on the move
    bool magazineInHand = false, stowed0 = false; // stowed0: out since an earlier try
    Carried gunShift, gunTurn, effort, glance, freeHand, loose;
    std::array<Carried, ReloadBody::kParts.size()> worked{}; // the key poses of the body in it
    // Arms and guns, the fluid way.
    std::array<ArmKept, 2> arms{};
    std::array<Chased, 2> follows{};               // the hands, seen from the chest
    std::array<Spring, 2> shoulderUp{}, shoulderForward{};
    std::array<Spring, 3> usual{}, ride{};         // where the chest is on average, seen from the feet and the look; how a drawn gun goes with it
    Spring kickBack, kickUp, kickYaw, kickRoll;    // of the last shots
    Spring supporting;
    float sinceShot = 10.0f;
    uint32_t shots = 0;
    Frame carrier;                                 // the chest a moment ago, from the feet: what the gun hangs on
    std::array<Spring, kWeaponCount> outEased{};
    std::array<int, kWeaponCount> slot{}; // where each long gun is strapped to: 0 across the pack, 1 at its left side
    Spring wrap;                                   // as `bandage`, for the hands in the fluid way
    Spring both;                                   // 1: two of them are
    std::array<float, kWeaponCount> outBefore{};
    std::array<Spring, kWeaponCount> slotEased{};
    Spring sling, slingAside;                      // they swing a little against it
    // What is solid to what (Contact.h): the figure, what it wears, the guns and the holsters as they stand now.
    std::shared_ptr<const FigureShapes> shapesOf;
    Solid flesh;
    std::array<Solid, kWears> gear{};
    std::array<Solid, kWeaponCount> gunSolid{};
    std::array<Solid, 2> holsterSolid{};
    Solid toolSolid;                    // the line gun
    Yield toolYields;                   // seen from the chest
    Frame toolMeant;                    // where it was meant to be in the last picture, seen from the chest
    float toolAheadFound = 0.0f, toolSideOn = 0.42f, toolReached = 0.0f; // the last two: as sideOn and reached
    Spring toolEased, toolAhead, toolFrees; // the last: 1 when the hand that put it away may hold on to a line
    std::array<Yield, kWeaponCount> gunYields{};  // how far each gun gave way, seen from the chest
    std::array<Frame, kWeaponCount> gunMeant{};   // where its file's origin was meant to be in the last picture, seen from the chest
    std::array<Yield, 2> holsterYields{};
    Yield headYields;
    std::array<Spring, 3> headGoes{}, headTurns{};
    std::array<float, kWeaponCount> sideOn{};      // radians more side on behind this gun than usual, for the front arm to keep its bend
    std::array<vec3, 2> shoulderAtChest{};       // the shoulders as they were a moment ago, seen from the chest
    std::vector<Entity> ownNodes;                 // of Rig::own()
    std::array<std::array<std::array<float, 3>, HandBends::kFingers>, 2> fingerThick{}; // radius of each piece of each finger
    std::array<float, 2> holdsGun{};              // 0..1: the hand is on the gun
    std::array<float, 2> reached{};               // metres from each shoulder to where its hand is wanted, on a gun; 0 elsewhere
    float aheadFound = 0.0f;                      // as it was found in the last picture
    std::array<float, 7> didBefore{};
    Yield gunAtSide;                                // how the gun in the hands gave way when it was last at one shoulder, as if that were the right one
    Yield softly;                 // how the gun in the hands gives way in a run: the knocks softened
    Yield hungWell;               // how it gave way when it last hung near its own place with room for the arm
    Yield nearFrom, nearTo;       // the gun in the hands on its way back from a place it was pushed out to, to one nearer to its own
    float nearWay = 0.0f, farFor = 0.0f; // 0 to 1 of that way; s it has been that far out
    float newDoing = 1.0f;                        // 1: just began to do something else .. 0: at it for a while
    Spring sideTurn;
    Spring comesAhead;                            // metres a gun that is up stands further ahead than its line begins, for its butt to be before the shoulder
    std::array<Yield, 2> shoulderYields{};
    std::array<std::vector<uint8_t>, 2> shoulderBones{};
    std::array<bool, kWeaponCount> wasCarried{};
    enum Limb { Torso, Skull, Legs, UpperArms, Forearms, Hands, kLimbs };
    std::array<std::array<float, 3>, 2> upperThick{}; // radius of an arm, for ArmAsk
    std::array<std::array<float, 4>, 2> foreThick{};
    std::array<std::vector<uint8_t>, kLimbs> limbs{}; // which bones of the figure are which
    std::vector<uint8_t> bonesOfLimbs(std::initializer_list<Limb> of) const {
        std::vector<uint8_t> all(flesh.shape()->names.size(), 0);
        for (const Limb l : of)
            for (size_t i = 0; i < all.size(); ++i) all[i] |= limbs[l][i];
        return all;
    }
    static bool rigHas(std::string_view name) {
        for (int i = 0; i < Rig::kMain; ++i) if (Rig::name(static_cast<Rig::Main>(i)) == name) return true;
        for (int i = 0; i < Rig::kMore; ++i) if (Rig::name(static_cast<Rig::More>(i)) == name) return true;
        return false;
    }
    static std::shared_ptr<const Shape> lineGunShape() { // read once
        static const std::shared_ptr<const Shape> shape = []() -> std::shared_ptr<const Shape> {
            const std::string file = assets::path("models/props/line_gun.glb");
            if (!std::filesystem::exists(file)) return nullptr;
            const auto model = gltf::parseFile(file, gltf::Images::None);
            return model ? Shape::of(*model, 0.008f) : nullptr;
        }();
        return shape;
    }
    void solids(const std::shared_ptr<const FigureShapes>& shapes) {
        if (!shapes || !shapes->body || !rig.ready()) return;
        shapesOf = shapes;
        flesh.set(shapes->body);
        for (size_t n = 0; n < worn.size(); ++n) gear[n].set(shapes->worn[n]);
        for (Solid& h : holsterSolid) h.set(shapes->holster);
        toolSolid.set(lineGunShape());
        for (std::vector<uint8_t>& l : limbs) l.assign(shapes->body->names.size(), 0);
        const auto starts = [](const std::string& bone, std::initializer_list<const char*> with) { return std::any_of(with.begin(), with.end(), [&](const char* w) { return bone.starts_with(w); }); };
        for (size_t i = 0; i < shapes->body->names.size(); ++i) {
            // One it doesn't know, such as a plate, goes with what carries it.
            size_t of = i;
            while (!rigHas(shapes->body->names[of]) && shapes->body->parents[of] >= 0) of = static_cast<size_t>(shapes->body->parents[of]);
            const std::string& n = shapes->body->names[of];
            const Limb l = starts(n, {"hand", "thumb", "index", "grip"}) ? Hands : starts(n, {"fore"}) ? Forearms : starts(n, {"arm", "elbow"}) ? UpperArms
                         : starts(n, {"thigh", "shin", "foot", "toe", "knee", "hip_", "pouch"}) ? Legs : starts(n, {"head", "neck"}) ? Skull : Torso;
            limbs[l][i] = 1;
        }
        JointFrame open; // each hand as it is in the file
        for (const size_t s : {size_t(0), size_t(1)})
            for (int f = 0; f < HandBends::kFingers; ++f) {
                open.at = rig.rest(static_cast<Rig::Main>(Rig::HandL + s));
                const std::array<vec3, 4> at = rig.finger(f, s, open, {});
                for (size_t n = 0; n < 3; ++n) fingerThick[s][static_cast<size_t>(f)][n] = math::clamp(-shapes->body->distance((at[n] + at[n + 1]) * 0.5f), 0.006f, 0.013f);
            }
        for (const size_t s : {size_t(0), size_t(1)}) {
            shoulderBones[s].assign(shapes->body->names.size(), 0);
            for (size_t i = 0; i < shapes->body->names.size(); ++i)
                for (const char* n : {"arm", "arm_twist"})
                    if (shapes->body->names[i] == std::string(n) + (s ? "_R" : "_L")) shoulderBones[s][i] = 1;
            const vec3 shoulder = rig.rest(static_cast<Rig::Main>(Rig::ArmL + s)), elbow = rig.rest(static_cast<Rig::Main>(Rig::ForeL + s)), wrist = rig.rest(static_cast<Rig::Main>(Rig::HandL + s));
            const auto thick = [&](const vec3& at) { return math::clamp(-shapes->body->distance(at), 0.02f, 0.09f); };
            upperThick[s] = {thick(math::lerp(shoulder, elbow, 0.45f)), thick(math::lerp(shoulder, elbow, 0.70f)), thick(math::lerp(shoulder, elbow, 0.95f))};
            foreThick[s] = {thick(math::lerp(elbow, wrist, 0.15f)), thick(math::lerp(elbow, wrist, 0.40f)), thick(math::lerp(elbow, wrist, 0.65f)), thick(math::lerp(elbow, wrist, 0.88f))};
        }
    }
    // A finger shuts joint by joint, from the knuckle on, each until it lies on `on` or is bent by `most`.
    std::array<float, 3> closed(int finger, size_t side, const JointFrame& hand, const std::array<float, 3>& most, const Solid& on) const {
        Solid::Bones near;
        on.among(hand.at, 0.24f, {}, near);
        if (near.empty()) return most;
        std::array<float, 3> bends{-0.12f, 0.0f, 0.0f};
        for (size_t n = 0; n < 3; ++n) {
            const float thick = fingerThick[side][static_cast<size_t>(finger)][n];
            const auto free = [&](float bend) {
                std::array<float, 3> b = bends;
                b[n] = bend;
                const std::array<vec3, 4> at = rig.finger(finger, side, hand, b);
                for (const float t : {0.55f, 1.0f})
                    if (on.distance(math::lerp(at[n], at[n + 1], t), 0.03f, near) < thick) return false;
                return true;
            };
            float is = bends[n], step = 0.16f;
            if (!free(is)) continue;
            while (is < most[n] && free(std::min(is + step, most[n]))) is = std::min(is + step, most[n]);
            if (is < most[n])
                for (int i = 0; i < 4; ++i) step *= 0.5f, is += is + step < most[n] && free(is + step) ? step : 0.0f;
            bends[n] = is;
        }
        return bends;
    }
    // Puts the figure's bones where a pose has them.
    void stand(const std::array<Frame, kJointCount>& j, const std::array<bool, kWears>& on) {
        std::array<JointFrame, Rig::kMain> main;
        for (size_t i = 0; i < bones.size(); ++i) {
            const Frame& f = j[static_cast<size_t>(bones[i].joint)];
            main[i] = {f.point(bones[i].at), glm::normalize(f.turn * bones[i].rest)};
        }
        const auto rest = rig.solve(main, life);
        const auto own = rig.solveOwn(main, rest, life);
        const auto put = [&](Solid& s) {
            const auto one = [&](std::string_view name, const JointFrame& f) {
                const auto& names = s.shape()->names;
                if (const auto at = std::find(names.begin(), names.end(), name); at != names.end()) s.put(static_cast<int>(at - names.begin()), glm::translate(mat4(1.0f), f.at) * glm::mat4_cast(f.turn));
            };
            for (size_t i = 0; i < main.size(); ++i) one(Rig::name(static_cast<Rig::Main>(i)), main[i]);
            for (size_t i = 0; i < rest.size(); ++i) one(Rig::name(static_cast<Rig::More>(i)), rest[i]);
            for (size_t i = 0; i < own.size(); ++i) one(rig.own()[i], own[i]);
            s.rest();
        };
        put(flesh);
        for (size_t n = 0; n < gear.size(); ++n)
            if (gear[n].shape() && on[n]) put(gear[n]);
    }
    mat4 ofGun(int g, const Frame& f) const { return glm::translate(mat4(1.0f), f.point(models[static_cast<size_t>(g)].origin)) * glm::mat4_cast(f.turn); } // from its file to the world
    Frame gunFrom(int g, const mat4& at) const {
        const quat turn = glm::normalize(glm::quat_cast(mat3(at)));
        return {vec3(at[3]) - turn * models[static_cast<size_t>(g)].origin, turn};
    }
    quat looseTurn{1.0f, 0.0f, 0.0f, 0.0f};       // of a magazine the hand keeps when a reload is broken off, against the gun

    void gun(int weapon) {
        const size_t g = static_cast<size_t>(weapon);
        const GunFit& fit = fitOf(g);
        const bool own = files[g] != nullptr;
        const ModelRef& model = own ? files[g] : files[static_cast<size_t>(gunLike(weapon))];
        const auto rest = [&](const char* bone) {
            const int j = model->skeleton.find(bone);
            if (j < 0) SD_WARN("Gun '{}' has no bone '{}'", model->name, bone);
            return j < 0 ? mat4(1.0f) : model->restJointMatrices[static_cast<size_t>(j)];
        };
        const auto at = [&](const char* bone) { return vec3(rest(bone)[3]); };
        GunModel& m = models[g];
        const auto node = [&] {
            const Entity e = world->create(Transform{});
            world->add<NoInterpolation>(e);
            return e;
        };
        m.root = node(), m.action = node(), m.magazine = node();
        RobotModel& drawn = world->add<RobotModel>(m.root);
        drawn.set(model);
        const char* action = model->skeleton.find("slide") >= 0 ? "slide" : model->skeleton.find("bolt") >= 0 ? "bolt" : fit.action; // a new gun may have the other one
        drawn.bind(action, m.action);
        drawn.bind("magazine", m.magazine);
        m.actionRest = rest(action), m.magazineRest = rest("magazine");
        if (own && model->skeleton.find("handle") >= 0) m.handle = at("handle") + vec3(0.012f, 0.0f, 0.0f);
        m.origin = {0.0f, -at("muzzle").y, -fit.ahead};
        GunShape& s = shapes[g];
        s.grip = m.origin + at("grip");
        s.muzzle = -(m.origin + at("muzzle")).z;
        s.magazine = m.origin + at("magazine") + vec3(0.0f, -0.03f, 0.0f);
        if (!own) m.length = kGunKinds[g].length, s = longer(s, m.length);
        // Where the file says on a gun of its own, as far as the arm goes; the first three were fitted by eye.
        const float front = own && weapon >= kYardGuns ? math::clamp((m.origin + at("support")).z, fit.front - 0.05f, fit.front + 0.15f) : fit.front;
        s.front = isPistol(weapon) ? s.grip + vec3(-0.02f, -0.01f, -0.01f) : vec3(0.0f, m.origin.y + at("support").y, front);
        const auto strap = [&](const vec3& where, const vec3& size, int kind) {
            const Entity e = world->create(Transform{});
            world->add<NoInterpolation>(e);
            Material look;
            look.color = vec4(kStrap, 1.0f);
            look.roughness = 0.8f;
            if (cube) world->add<MeshRenderer>(e, cube, look).visible = false;
            Piece piece{e, static_cast<Joint>(kGun0 + weapon), m.point(where), size};
            piece.strap = kind;
            pieces.push_back(piece);
        };
        for (const Band& k : kBands)
            if (k.gun == weapon && own) {
                const float middle = 0.5f * (k.low + k.high);
                strap({0.0f, middle, k.z}, {2.0f * k.half + 0.010f, k.high - k.low + 0.010f, 0.030f}, 1);
                strap({k.half + 0.022f, middle, k.z}, {0.050f, 0.046f, 0.052f}, 2);
            }
    }

    void figure(const ModelRef& model, const std::array<ModelRef, kWears>& wear, const std::vector<PlateRule>& plates) {
        const auto node = [&] {
            const Entity e = world->create(Transform{});
            world->add<NoInterpolation>(e);
            return e;
        };
        body = node();
        RobotModel& drawn = world->add<RobotModel>(body);
        drawn.set(model);
        const auto pivot = [&](const std::string& bone) {
            const int j = model->skeleton.find(bone);
            return j < 0 ? vec3(0.0f) : vec3(model->restJointMatrices[static_cast<size_t>(j)][3]);
        };
        const auto bind = [&](const std::string& bone, Joint j, const vec3& at, const quat& rest = quat(1, 0, 0, 0)) {
            const Entity e = node();
            drawn.bind(bone, e);
            bones.push_back({e, j, at, rest});
        };
        shin = glm::length(pivot("shin_L") - pivot("foot_L"));
        hand = 0.085f;
        bind("pelvis", kPelvisJ, vec3(0.0f));
        spine = node();
        drawn.bind("spine", spine);
        bind("chest", kChestJ, {0.0f, -0.025f + pivot("chest").y - pivot("arm_L").y, 0.0f});
        bind("head", kHeadJ, vec3(0.0f));
        const std::array<std::string, 2> sides{"_L", "_R"}; // in the order of Rig::Main
        for (const int s : {0, 1}) bind("thigh" + sides[static_cast<size_t>(s)], s ? kThighR : kThighL, {0.0f, 0.5f * kThigh, 0.0f});
        for (const int s : {0, 1}) bind("shin" + sides[static_cast<size_t>(s)], s ? kShinR : kShinL, {0.0f, 0.5f * shin, 0.0f});
        for (const int s : {0, 1}) bind("foot" + sides[static_cast<size_t>(s)], s ? kFootR : kFootL, vec3(0.0f));
        // The arms hang out to the sides in the file.
        const auto armTurn = [&](int s, const char* from, const char* to) { return glm::inverse(limb(pivot(from + sides[static_cast<size_t>(s)]), pivot(to + sides[static_cast<size_t>(s)]), {0, 0, -1}).turn); };
        for (const int s : {0, 1}) bind("arm" + sides[static_cast<size_t>(s)], s ? kArmR : kArmL, {0.0f, 0.5f * kUpperArm, 0.0f}, armTurn(s, "arm", "fore"));
        for (const int s : {0, 1}) bind("fore" + sides[static_cast<size_t>(s)], s ? kForeR : kForeL, {0.0f, 0.5f * kForearm, 0.0f}, armTurn(s, "fore", "hand"));
        for (const int s : {0, 1}) bind("hand" + sides[static_cast<size_t>(s)], s ? kHandR : kHandL, vec3(0.0f), armTurn(s, "fore", "hand"));
        if (!rig.take(model->skeleton)) return;
        rig.takeOwn(model->skeleton, plates);
        for (const std::string& name : rig.own()) ownNodes.push_back(node()), drawn.bind(name, ownNodes.back());
        for (size_t i = 0; i < more.size(); ++i) {
            more[i] = i == Rig::Spine ? spine : node();
            if (i != Rig::Spine) drawn.bind(Rig::name(static_cast<Rig::More>(i)), more[i]);
        }
        for (size_t n = 0; n < worn.size(); ++n) {
            worn[n] = kNullEntity;
            if (!wear[n]) continue;
            worn[n] = node();
            RobotModel& gear = world->add<RobotModel>(worn[n]);
            gear.set(wear[n]);
            gear.opacity = 0.0f;
            for (size_t i = 0; i < bones.size(); ++i) gear.bind(Rig::name(static_cast<Rig::Main>(i)), bones[i].entity);
            for (size_t i = 0; i < more.size(); ++i) gear.bind(Rig::name(static_cast<Rig::More>(i)), more[i]);
            for (size_t i = 0; i < ownNodes.size(); ++i) gear.bind(rig.own()[i], ownNodes[i]);
        }
    }

    void bare(std::string_view piece, bool off) {
        RobotModel& drawn = world->get<RobotModel>(body);
        for (size_t i = 0; i < drawn.looks.size(); ++i)
            if (drawn.model->parts[i].name == piece) drawn.looks[i].hidden = off;
    }

    void part(const Art& art, Joint j, const MeshRef& mesh, const vec3& at, const vec3& size, const vec3& colour, const quat& turn = quat(1, 0, 0, 0),
              float metallic = 0.0f, float glow = 0.0f, int magazineOf = -1) {
        (void)art;
        const Entity e = world->create(Transform{at, turn, size});
        world->add<NoInterpolation>(e);
        if (mesh) {
            Material m;
            m.color = vec4(colour, 1.0f);
            m.metallic = metallic;
            m.roughness = metallic > 0.0f ? 0.42f : 0.75f;
            if (glow > 0.0f) {
                m.emissive = colour;
                m.emissiveIntensity = glow;
            }
            world->add<MeshRenderer>(e, mesh, m);
        }
        pieces.push_back({e, j, at, size, turn, magazineOf, false, false});
    }
};

void PlayerModel::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    b.search.build(world, art);
    const MeshRef &box = art.cube, &ball = art.sphere, &tube = art.cylinder;
    const quat along = rx(-0.5f * math::kPi); // a tube's length down -Z
    b.cube = box;
    auto add = [&](Joint j, const MeshRef& mesh, const vec3& at, const vec3& size, const vec3& colour, const quat& turn = quat(1, 0, 0, 0),
                   float metallic = 0.0f, float glow = 0.0f, int magazineOf = -1) { b.part(art, j, mesh, at, size, colour, turn, metallic, glow, magazineOf); };

    const auto boxes = [&] {
        // Body.
        add(kPelvisJ, box, {0, 0.0f, 0}, {0.30f, 0.18f, 0.20f}, kSuitDark);
        add(kPelvisJ, box, {0, 0.08f, 0}, {0.33f, 0.06f, 0.23f}, kStrap);
        add(kPelvisJ, box, {-0.17f, 0.02f, -0.02f}, {0.07f, 0.13f, 0.14f}, kVest); // pouch the reloads come from
        add(kPelvisJ, box, {0.10f, 0.03f, 0.12f}, {0.12f, 0.10f, 0.05f}, kVest);
        // The chest's origin is the middle of the shoulders.
        add(kChestJ, box, {0, -0.31f, 0}, {0.28f, 0.18f, 0.19f}, kSuit);
        add(kChestJ, box, {0, -0.11f, 0}, {0.37f, 0.28f, 0.23f}, kSuit);
        add(kChestJ, box, {0, -0.13f, -0.105f}, {0.31f, 0.26f, 0.05f}, kVest);
        add(kChestJ, box, {-0.115f, 0.035f, 0}, {0.05f, 0.03f, 0.26f}, kStrap);
        add(kChestJ, box, {0.115f, 0.035f, 0}, {0.05f, 0.03f, 0.26f}, kStrap);
        add(kChestJ, box, {0, -0.13f, 0.205f}, {0.32f, 0.38f, 0.17f}, kPack);
        add(kChestJ, box, {0, 0.075f, 0.195f}, {0.29f, 0.05f, 0.14f}, kStrap);
        add(kChestJ, box, {0, -0.20f, 0.305f}, {0.20f, 0.16f, 0.05f}, kPack * 0.75f);
        add(kChestJ, tube, {0, -0.355f, 0.215f}, {0.11f, 0.36f, 0.11f}, kVest, rz(0.5f * math::kPi)); // bedroll
        add(kChestJ, box, {0.12f, 0.12f, 0.26f}, {0.03f, 0.04f, 0.03f}, kMark, quat(1, 0, 0, 0), 0.0f, 2.5f); // marker lamp: find yourself in the dark
        add(kChestJ, tube, {0, 0.07f, 0}, {0.13f, 0.12f, 0.13f}, kSuitDark); // neck
        // Head: origin at the top of the neck.
        add(kHeadJ, ball, {0, 0.10f, -0.01f}, {0.21f, 0.25f, 0.24f}, kSuitDark);
        add(kHeadJ, ball, {0, 0.145f, 0.01f}, {0.275f, 0.225f, 0.30f}, kHelmet);
        add(kHeadJ, box, {0, 0.115f, -0.115f}, {0.20f, 0.08f, 0.06f}, kVisor, quat(1, 0, 0, 0), 0.6f);
        add(kHeadJ, box, {0, 0.195f, -0.12f}, {0.20f, 0.025f, 0.08f}, kHelmet * 0.85f);
        add(kHeadJ, box, {0, 0.24f, 0.02f}, {0.05f, 0.04f, 0.24f}, kPack); // crest: which way you face, from behind
        add(kHeadJ, box, {0.135f, 0.11f, 0.0f}, {0.03f, 0.10f, 0.09f}, kStrap);
        add(kHeadJ, box, {-0.135f, 0.11f, 0.0f}, {0.03f, 0.10f, 0.09f}, kStrap);
        for (const int s : {0, 1}) {
            const Joint thigh = s ? kThighR : kThighL, shin = s ? kShinR : kShinL, foot = s ? kFootR : kFootL;
            const Joint arm = s ? kArmR : kArmL, fore = s ? kForeR : kForeL, hand = s ? kHandR : kHandL;
            const float out = s ? 1.0f : -1.0f;
            add(thigh, box, {0, 0.0f, 0}, {0.155f, kThigh + 0.05f, 0.17f}, kSuit);
            add(thigh, box, {0.075f * out, 0.02f, 0}, {0.05f, 0.18f, 0.13f}, kVest);
            add(shin, box, {0, 0.0f, 0.01f}, {0.115f, kShin + 0.02f, 0.13f}, kSuitDark);
            add(shin, box, {0, 0.5f * kShin - 0.01f, -0.06f}, {0.125f, 0.15f, 0.06f}, kVest); // knee pad
            add(foot, box, {0, -0.035f, -0.055f}, {0.105f, 0.10f, 0.275f}, kBoot);
            add(foot, box, {0, 0.04f, 0.02f}, {0.125f, 0.10f, 0.14f}, kBoot);
            add(arm, box, {0, 0, 0}, {0.105f, kUpperArm + 0.03f, 0.115f}, kSuit);
            add(arm, box, {0.02f * out, 0.10f, 0}, {0.125f, 0.13f, 0.145f}, kVest);
            add(fore, box, {0, 0, 0}, {0.085f, kForearm + 0.01f, 0.095f}, kSuitDark);
            add(hand, box, {0, -0.035f, 0}, {0.08f, 0.105f, 0.09f}, kGlove);
        }
    };
    if (art.player) b.figure(art.player, {art.smallPack, art.pack, art.bigPack, art.vest50, art.vest75, art.quietBoots, art.looks[0], art.looks[1], art.looks[2]}, art.playerPlates), b.solids(art.shapes);
    else boxes();

    const auto cloth = [&] {
        // Using a bandage: the roll in one hand, the turns of cloth on the other arm.
        if (const Prop* model = art.player && art.props ? art.props->find("bandage_roll") : nullptr) {
            for (const PropPart& p : model->parts) {
                const bool roll = p.name == "roll";
                add(roll ? kHandR : kForeL, p.mesh, roll ? vec3(0, -0.10f, -0.02f) : vec3(0, -0.05f, 0), vec3(1.0f), vec3(1.0f));
                b.pieces.back().bandage = true;
                if (auto* mr = world.tryGet<MeshRenderer>(b.pieces.back().entity)) mr->material = p.material;
            }
            return;
        }
        const vec3 white = color::hex(0xe9e4d4);
        add(kHandR, tube, {0, -0.10f, -0.02f}, {0.075f, 0.07f, 0.075f}, white, rz(0.5f * math::kPi));
        b.pieces.back().bandage = true;
        if (art.player) add(kForeL, tube, {0, -0.05f, 0}, {0.165f, 0.12f, 0.165f}, white); // over the sleeve
        else add(kForeL, box, {0, -0.02f, 0}, {0.10f, 0.15f, 0.11f}, white);
        b.pieces.back().bandage = true;
    };
    cloth();
    // A stim, shut in the right hand with its nozzle out below the little finger.
    if (const Prop* model = art.player && art.props ? art.props->find("item_stim") : nullptr)
        for (const PropPart& p : model->parts) {
            add(kHandR, p.mesh, palmOf(1.0f) + vec3(-0.018f, 0.0f, -0.045f), vec3(1.0f), vec3(1.0f), rx(0.5f * math::kPi));
            b.pieces.back().stim = true;
            if (auto* mr = world.tryGet<MeshRenderer>(b.pieces.back().entity)) mr->material = p.material;
        }
    for (const int hip : {0, 1})
        if (const Prop* model = art.player && art.props ? art.props->find(hip ? "gear_holster_left" : "gear_holster") : nullptr)
            for (const PropPart& p : model->parts) {
                add(hip ? kHolsterL : kHolsterR, p.mesh, vec3(0.0f), vec3(1.0f), vec3(1.0f));
                b.pieces.back().holster = hip;
                if (auto* mr = world.tryGet<MeshRenderer>(b.pieces.back().entity)) mr->material = p.material;
            }
    m->gunArt = art.gunArt;
    if (art.guns[0] && art.guns[1] && art.guns[2]) {
        b.files = art.guns;
        for (int g = 0; g < kYardGuns; ++g) b.gun(g);
        add(kMagazine, tube, {0, 0, 0}, {0.030f, 0.075f, 0.030f}, kPack, rz(0.5f * math::kPi), 0.0f, 0.0f, kScupper); // a shell, for loading one at a time
        b.pieces.back().fresh = true;
        return;
    }
    // Halyard: long rifle, wooden stock, box magazine, sight rail.
    const float rifle = gunLength(kHalyard), shotgun = gunLength(kScupper), pistol = gunLength(kBodkin);
    add(kGun0, box, {0, -0.045f, -0.09f}, {0.04f, 0.11f, 0.19f}, kWood);
    add(kGun0, box, {0, -0.005f, -0.33f}, {0.055f, 0.085f, 0.34f}, kSteel, quat(1, 0, 0, 0), 0.7f);
    add(kGun0, box, {0, -0.10f, -0.265f}, {0.035f, 0.13f, 0.05f}, kWood, rx(-0.25f));
    add(kGun0, box, {0, -0.01f, -0.58f}, {0.06f, 0.07f, 0.20f}, kWood);
    add(kGun0, tube, {0, 0.005f, -0.5f * (0.66f + rifle)}, {0.026f, rifle - 0.66f, 0.026f}, kSteel, along, 0.8f);
    add(kGun0, tube, {0, 0.005f, -rifle + 0.03f}, {0.042f, 0.06f, 0.042f}, kSteel * 0.7f, along, 0.8f);
    add(kGun0, box, {0, 0.055f, -0.34f}, {0.022f, 0.03f, 0.13f}, kStrap);
    add(kGun0, box, {0, 0.075f, -0.38f}, {0.045f, 0.035f, 0.045f}, kStrap);
    add(kGun0, box, {0, 0.04f, -0.66f}, {0.01f, 0.05f, 0.012f}, kMark);
    // Scupper: short and fat, two barrels one above the other and a chunky pump.
    add(kGun1, box, {0, -0.04f, -0.07f}, {0.05f, 0.11f, 0.15f}, kStrap);
    add(kGun1, box, {0, -0.01f, -0.26f}, {0.085f, 0.12f, 0.25f}, kBrass * 0.8f, quat(1, 0, 0, 0), 0.7f);
    add(kGun1, box, {0, -0.105f, -0.19f}, {0.045f, 0.12f, 0.055f}, kStrap, rx(-0.3f));
    add(kGun1, tube, {0, 0.025f, -0.5f * (0.36f + shotgun)}, {0.058f, shotgun - 0.36f, 0.058f}, kSteel, along, 0.8f);
    add(kGun1, tube, {0, -0.035f, -0.5f * (0.36f + shotgun) + 0.02f}, {0.058f, shotgun - 0.40f, 0.058f}, kSteel, along, 0.8f);
    add(kGun1, box, {0, -0.045f, -0.50f}, {0.095f, 0.085f, 0.17f}, kWood);
    add(kGun1, box, {0, 0.0f, -shotgun + 0.025f}, {0.075f, 0.135f, 0.035f}, kStrap);
    // Bodkin: slim pistol with a long thin barrel.
    add(kGun2, box, {0, 0.0f, -0.30f}, {0.034f, 0.055f, 0.21f}, kSteel, quat(1, 0, 0, 0), 0.8f);
    add(kGun2, tube, {0, 0.005f, -0.5f * (0.38f + pistol)}, {0.022f, pistol - 0.38f + 0.01f, 0.022f}, kSteel * 0.7f, along, 0.8f);
    add(kGun2, box, {0, -0.08f, -0.235f}, {0.034f, 0.13f, 0.055f}, kWood, rx(-0.2f));
    add(kGun2, box, {0, 0.034f, -0.385f}, {0.008f, 0.018f, 0.012f}, kMark);
    // What the hand carries in a reload.
    add(kMagazine, box, {0, -0.03f, 0}, {0.032f, 0.17f, 0.07f}, kSteel * 0.7f, rx(0.12f), 0.6f, 0.0f, kHalyard);
    add(kMagazine, tube, {0, 0, 0}, {0.032f, 0.085f, 0.032f}, kPack, along, 0.0f, 0.0f, kScupper);
    add(kMagazine, box, {0, 0, 0}, {0.022f, 0.10f, 0.038f}, kSteel * 0.7f, rx(-0.2f), 0.6f, 0.0f, kBodkin);
}

const Footwork* PlayerModel::steps() const { return m && m->fluid ? &m->steps : nullptr; }

void PlayerModel::setVisible(bool visible) {
    if (!m) return;
    m->visible = visible;
    if (!visible) {
        for (const Impl::GunModel& g : m->models)
            if (g.root != kNullEntity) m->world->get<RobotModel>(g.root).opacity = 0.0f;
        if (m->body != kNullEntity) m->world->get<RobotModel>(m->body).opacity = 0.0f;
        for (const Entity e : m->worn)
            if (e != kNullEntity) m->world->get<RobotModel>(e).opacity = 0.0f;
        for (const Impl::Piece& p : m->pieces)
            if (auto* mr = m->world->tryGet<MeshRenderer>(p.entity)) mr->visible = false;
    }
}

void PlayerModel::pose(const PlayerPose& asked, float dt) {
    if (!m) return;
    Impl& b = *m;
    PlayerPose shown1 = b.search.begin(asked, dt);
    if (shown1.motion.fluid) { // from one shoulder to the other a gun takes its time, unless it is about to shoot
        if (b.fresh) b.crossing.put(shown1.side);
        shown1.side = math::clamp(b.crossing.to(shown1.side, math::lerp(48.0f, 13.0f, math::saturate(b.relaxed.at)), 1.0f, dt), -1.0f, 1.0f);
        if (std::abs(std::abs(shown1.side) - 1.0f) < 1e-3f) shown1.side = shown1.side < 0.0f ? -1.0f : 1.0f;
    }
    const PlayerPose& p = shown1;
    const PoseAdjustments& adjust = p.adjust;
    b.life.shoulderPlate = vec2(adjust.plateOut, adjust.plateUp) * 0.01f;
    World& world = *b.world;
    if (b.models[0].root != kNullEntity)
        for (int g = 0; g < kWeaponCount; ++g)
            if (p.has[static_cast<size_t>(g)] && b.models[static_cast<size_t>(g)].root == kNullEntity) b.gun(g);

    // --- What the body is doing, eased ---
    const vec3 flat(p.velocity.x, 0.0f, p.velocity.z);
    const vec3 lookF = yawForward(p.yaw), lookR = yawRight(p.yaw);
    const float speed = glm::length(flat), ahead = glm::dot(flat, lookF), across = glm::dot(flat, lookR);
    const MoveState st = p.alive ? p.state : MoveState::Ground;
    if (st == MoveState::Hang) b.line = p.line;
    const PlayerPose::Line& line = b.line; // the last one, while the pose lets go of it
    const bool fluid = p.motion.fluid;
    const bool fresh = p.load.fresh && b.models[0].root != kNullEntity; // the box guns keep the old way
    if ((fluid != b.fluid || fresh != b.freshReload) && !b.fresh) {
        if (fluid != b.fluid) b.steps.restart();
        b.before = b.drawn;
        b.switching = 1.0f;
    }
    b.switching = std::max(b.switching - dt / 0.18f, 0.0f);
    b.fluid = fluid;
    // The reload runs on a script. Where that breaks off or is taken up in the middle, nothing may jump.
    const bool cut = fresh && !b.fresh && (p.load.active != b.reloading || (p.load.active && !p.load.shells && (p.load.at < b.reloadAt - 0.02f || p.load.at > b.reloadAt + 0.05f + 3.0f * dt / std::max(p.load.length, 0.1f))));
    if (fresh && p.load.active && !b.reloading) b.magazineOf = p.weapon, b.stowed0 = p.load.resumed;
    const float letGo = p.sinceShot < 0.1f ? 45.0f : fluid ? 11.0f : 17.0f;
    const ReloadPose script = fresh ? reloadPose(p.load, p.weapon, fluid) : ReloadPose{};
    const vec3 gunShift = b.gunShift.to(script.shift, cut, letGo, dt), gunTurn = b.gunTurn.to(script.turn, cut, letGo, dt);
    const vec3 effort3 = b.effort.to({script.work, fluid ? 0.0f : script.look, fluid ? 0.0f : script.dig}, cut, letGo, dt);
    const float glance = math::saturate(b.glance.to(vec3(fluid ? 0.0f : script.glance, 0.0f, 0.0f), cut, letGo, dt).x);
    ReloadBody works; // the fluid way: what the whole body does in it
    if (fluid) {
        if (p.load.active) works = reloadBody(p.load, p.weapon);
        else for (size_t i = 0; i < b.worked.size(); ++i) works.*ReloadBody::kParts[i] = b.worked[i].last;
        for (size_t i = 0; i < b.worked.size(); ++i) works.*ReloadBody::kParts[i] = b.worked[i].to(works.*ReloadBody::kParts[i], cut && p.load.active && effort3.x > 0.01f, letGo, dt);
    }
    const float handling = math::saturate(effort3.x), lookDown = math::saturate(effort3.y), dig = math::saturate(effort3.z);
    b.reloading = p.load.active, b.reloadAt = p.load.active ? p.load.at : 1.0f;
    b.freshReload = fresh;
    size_t next = 0;
    auto ease = [&](float& v, float to, float sharpness) {
        Spring& s = b.eased.at(next++);
        if (b.fresh) s.put(to);
        v = s.to(to, 1.7f * sharpness, 1.0f, dt);
    };
    ease(b.speed, speed, 14.0f);
    ease(b.forwardSpeed, ahead, 10.0f);
    ease(b.sideSpeed, across, 10.0f);
    ease(b.sprint, p.sprinting && st == MoveState::Ground ? 1.0f : 0.0f, 12.0f);
    ease(b.air, st == MoveState::Air || st == MoveState::Hang ? 1.0f : 0.0f, fluid && st != MoveState::Air ? 22.0f : 14.0f); // the feet find the floor at once, the knees give after them
    ease(b.slide, st == MoveState::Slide ? 1.0f : 0.0f, fluid ? (st == MoveState::Slide ? 8.0f : 10.0f) : 16.0f);
    ease(b.climb, st == MoveState::Climb ? 1.0f : 0.0f, 20.0f);
    ease(b.roll, st == MoveState::Roll ? 1.0f : 0.0f, 22.0f);
    ease(b.bandage, p.bandage < 1.0f && p.alive ? 1.0f : 0.0f, 12.0f);
    ease(b.stim, p.stim < 1.0f && p.alive ? 1.0f : 0.0f, 12.0f);
    ease(b.swim, st == MoveState::Swim ? 1.0f : 0.0f, 8.0f);
    ease(b.stowed, p.gunLowered || !p.alive ? 1.0f : 0.0f, 14.0f);
    ease(b.gunless, p.bare ? 1.0f : 0.0f, 8.0f);
    ease(b.down, p.alive ? 0.0f : 1.0f, 7.0f);
    ease(b.still, speed < 0.35f && st == MoveState::Ground ? 1.0f : 0.0f, 10.0f);
    ease(b.rise, p.velocity.y, 12.0f);
    ease(b.haul, p.toolPulls, 9.0f);
    ease(b.hang, st == MoveState::Hang ? 1.0f : 0.0f, 12.0f);
    ease(b.onBar, line.slides ? 1.0f : 0.0f, 14.0f);
    b.clock += dt;
    if (p.bandage < 1.0f) b.bandaged = p.bandage;
    b.wrap.to(p.bandage < 1.0f && p.alive ? 1.0f : 0.0f, 11.0f, 1.0f, dt);
    b.wound = b.wrap.at > 0.01f ? b.wound + 8.5f * dt : 0.0f;
    if (st == MoveState::Climb) b.climbed = p.climb; // the end of it holds while the pose lets go
    // A roll: into a ball, once round, out of it again.
    const bool rolling = st == MoveState::Roll;
    if (fluid) {
        const bool begins = rolling && b.lastState != MoveState::Roll, brokenOff = !rolling && (b.lastState == MoveState::Roll ? b.rolled < 0.9f || st != MoveState::Ground : b.rolled < kRollOver && st != MoveState::Ground);
        if ((begins && b.rolled < kRollOver) || brokenOff) b.before = b.drawn, b.switching = 1.0f; // over to the next pose, no jump
        if (begins) b.rolledBack = glm::dot(p.rollDirection, lookF) < -0.35f;
        if (rolling) b.rolled = p.roll;
        else b.rolled = brokenOff || b.fresh ? kRollOver : std::min(std::max(b.rolled, 1.0f) + dt / 0.6f, kRollOver);
    }
    if (fluid && (b.rolled < kRollOver || b.slide > 0.0f || st == MoveState::Slide) && p.world) {
        const RayHit hit = p.world->raycast(Ray{p.feet + vec3(0, 0.5f, 0), vec3(0, -1, 0)}, 1.0f, kLayerDefault);
        const quat floor = hit && hit.normal.y > 0.75f ? glm::rotation(math::kUp, hit.normal) : quat(1, 0, 0, 0);
        b.floor = glm::slerp(b.floor, floor, 1.0f - std::exp(-16.0f * dt));
    } else b.floor = quat(1, 0, 0, 0);
    const quat slideFloor = glm::slerp(quat(1, 0, 0, 0), b.floor, b.slide); // the whole figure lies along the ground it slides on
    const RollPose over = fluid && b.rolled < kRollOver ? rollPose(b.rolled, b.rolledBack) : RollPose{};
    b.rollSteps += math::kPi * speed * dt / stepLength(speed, speed > 0.1f ? ahead / speed : 1.0f) * (1.0f / over.shorter - (rolling ? 0.0f : 1.0f));
    const float tuck = fluid ? over.weight : rolling ? bump(p.roll, 0.0f, 0.20f, 0.72f, 1.0f) : 0.0f, close = fluid ? over.gun : tuck;
    const bool backwards = rolling && (fluid ? b.rolledBack : glm::dot(p.rollDirection, lookF) < -0.35f);

    // Speeding up leans you into it, slowing down sits you back.
    const float per = std::max(dt, 1e-4f);
    vec3 gain = b.fresh || dt <= 0.0f ? vec3(0.0f) : (flat - b.velocity) / per;
    if (const float g = glm::length(gain); g > 25.0f) gain *= 25.0f / g;
    b.velocity = flat;
    // A wall stops the body from one picture to the next. The hips ride lower the faster it goes, and would jump up by
    // 4 cm. No brake of the legs is as hard as this, so whatever slows down by itself is felt as it is.
    const float lets = 60.0f * dt;
    const bool sudden = !b.fresh && st == MoveState::Ground && std::abs(ahead) < std::abs(b.pace) && std::abs(ahead - b.pace) > lets;
    b.pace = sudden ? b.pace + std::copysign(lets, ahead - b.pace) : ahead;
    const float onFeet = st == MoveState::Ground ? 1.0f : fluid && st == MoveState::Slide ? 0.7f : 0.0f;
    // The body goes up a step of half a metre in one go; the hips take a moment longer.
    const float up = b.fresh ? 0.0f : p.feet.y - b.feetY, slope = (0.7f * speed + 0.5f) * dt;
    b.feetY = p.feet.y;
    b.below = fluid && std::abs(up) < 0.7f && onFeet > 0.0f && b.lastState != MoveState::Air ? math::damp(b.below, 0.0f, 11.0f, dt) + math::clamp(up, -slope, slope) - up : 0.0f;
    // A moving deck carries the hips with both boots. Its rise isn't a stair to absorb.
    const float scripted = std::min(p.boots[0].weight, p.boots[1].weight);
    b.below = math::clamp(b.below, -0.45f, 0.30f) * (1.0f - scripted);
    b.sit.to(st == MoveState::Slide ? 1.0f : 0.0f, 9.0f, 0.4f, dt);
    b.slid = st != MoveState::Slide ? b.slid : b.lastState == MoveState::Slide ? b.slid + dt : 0.0f; // it holds while the pose lets go
    b.flying = st != MoveState::Air ? 9.0f : b.lastState == MoveState::Air ? b.flying + dt : 0.0f;
    if (fluid) b.lift.to(st == MoveState::Air ? math::clamp(0.01f - 0.016f * p.velocity.y, -0.07f, 0.08f) : -0.9f * b.steps.sunk(), st == MoveState::Air ? 9.0f : 14.0f * kPlayerJumpRate, 0.55f, dt);
    else b.lift.to(st == MoveState::Air ? math::clamp(-0.011f * p.velocity.y, -0.06f, 0.07f) : 0.0f, 11.0f, 0.55f, dt);
    if (fluid) { // the same at every frame rate, further over, and with a little more weight in it
        b.push.to(0.017f * p.motion.lean * onFeet * glm::dot(gain, lookF), 9.5f, 0.65f, dt);
        b.lean.to(0.020f * p.motion.lean * onFeet * glm::dot(gain, lookR), 9.5f, 0.70f, dt);
    } else {
        b.push.to(0.013f * onFeet * glm::dot(gain, lookF), 11.0f, 0.8f, dt);
        b.lean.to(0.011f * onFeet * glm::dot(gain, lookR), 11.0f, 0.8f, dt);
    }
    // How fast the view turns, radians a second.
    const float turning = b.fresh || dt <= 0.0f ? 0.0f : math::clamp(wrap(p.yaw - b.yaw) / per, -9.0f, 9.0f);
    const float tilting = b.fresh || dt <= 0.0f ? 0.0f : math::clamp((p.pitch - b.pitch) / per, -9.0f, 9.0f);
    b.yaw = p.yaw;
    b.pitch = p.pitch;
    // About to shoot, or not: then the gun hangs lower and moves with the body.
    const bool busy = p.aim > 0.0f || p.sinceShot < 1.1f || p.reload < 1.0f || p.swap < 1.0f || p.tool;
    if (b.fresh) b.relaxed.put(busy ? 0.0f : 1.0f);
    if (p.sinceShot < 0.03f) b.relaxed.put(0.0f); // up at once: the flash lasts two frames, and at the hip nobody sees it
    b.relaxed.to(busy ? 0.0f : 1.0f, busy ? 20.0f : 7.0f, 1.0f, dt);
    const float loose = math::saturate(b.relaxed.at);
    const float stiff = std::max(p.aim, 0.6f * (1.0f - loose)); // what steadies the gun

    // Hips turn toward the way you walk, up to a point; walking back they turn the other way.
    float hipsTo = p.yaw;
    if (speed > 0.35f) {
        float travel = wrap(std::atan2(-flat.x, -flat.z) - p.yaw);
        if (fluid) hipsTo += hipsFor(travel, std::max(p.aim, 0.5f * stiff), p.side);
        else {
            if (ahead < -0.25f * speed) travel = wrap(travel + math::kPi);
            hipsTo += math::clamp(travel, -0.85f, 0.85f);
        }
    }
    if (fluid) {
        Gait g;
        g.feet = p.feet, g.velocity = flat;
        g.look = p.yaw, g.travel = hipsTo, g.stride = p.stride + b.rollSteps, g.shorter = over.shorter;
        g.crouch = p.crouch * (1.0f - tuck), g.aim = p.aim, g.sprint = b.sprint, g.lead = p.side;
        const bool steps = !rolling || over.steps; // in a roll they go on until the boots leave the ground, and begin again when one is down
        g.onFeet = st == MoveState::Ground || (rolling && steps);
        if (rolling && steps) g.travel = std::atan2(-p.rollDirection.x, -p.rollDirection.z) + (b.rolledBack ? math::kPi : 0.0f);
        g.rise = p.velocity.y;
        g.before = p.search.id >= 0;
        if (st == MoveState::Air && b.lastState != MoveState::Air) { // it may be a jump: the speed shows a picture later
            b.leaves = !b.fresh, b.leftFrom = p.feet.y;
            for (const int s : {0, 1})
                b.pushedAt[static_cast<size_t>(s)] = b.steps.foot(s).at, b.pushedHeel[static_cast<size_t>(s)] = b.steps.foot(s).heel;
        }
        const bool jumped = b.leaves && st == MoveState::Air && p.rising > 2.5f && b.flying < 0.06f;
        const bool free = b.air < 0.35f && b.slide < 0.35f && b.climb < 0.35f; // or they would change places in the middle of it
        if (free && st == MoveState::Slide && b.lastState != MoveState::Slide) b.first = b.steps.foremost();
        if (free && st == MoveState::Roll && b.lastState != MoveState::Roll) b.first = 1; // it gets up on the right foot
        if (free && st == MoveState::Air && b.lastState != MoveState::Air) b.tookOff = true;
        b.lastState = st;
        g.first = b.first;
        g.fell = b.air > 0.6f; // the few frames in the air at the end of a climb are no fall
        if (st == MoveState::Slide) g.way = p.slideDirection, g.spread = b.first ? vec2(0.12f, 0.60f) : vec2(0.60f, 0.12f);
        if (rolling && !steps) g.way = p.rollDirection, g.spread = b.first ? vec2(-0.05f, 0.66f) : vec2(0.66f, -0.05f);
        g.world = p.world;
        if (b.fresh) b.steps.restart();
        b.steps.step(g, p.motion, dt);
        if (b.tookOff) b.first = 1 - b.steps.back(), b.tookOff = false;
        if (jumped) { // bent into it: the body goes, hips and the foot that pushes come a moment after
            b.gather.speed = -1.85f * p.rising;
            b.pushes = {b.first == 1 || speed < 1.0f, b.first == 0 || speed < 1.0f};
            b.leaves = false;
        } else if (st != MoveState::Air) b.leaves = false, b.pushes = {};
        b.gather.to(0.0f, 25.0f, 1.0f, dt);
        // How far it still is to the ground, and when it will be there.
        float left = 9.0f;
        if (st == MoveState::Air) {
            constexpr float kFall = kPlayerGravity;
            const auto until = [&](float high) { return (p.velocity.y + std::sqrt(p.velocity.y * p.velocity.y + 2.0f * kFall * std::max(high, 0.0f))) / kFall; };
            float high = b.flying < 8.0f ? b.over : 9.0f;
            if (p.world)
                for (int i = 0; i < 2; ++i) { // under where it is, then under where it comes down
                    const vec3 there = p.feet + (i ? flat * std::min(until(high), 1.5f) : vec3(0.0f));
                    const RayHit hit = p.world->raycast(Ray{there + vec3(0, 0.4f, 0), vec3(0, -1, 0)}, 9.0f, kLayerDefault);
                    if (hit && hit.distance > 0.0f) high = p.feet.y - hit.point.y;
                }
            else high = 0.0f;
            b.over = high, left = until(high);
        }
        b.reachDown.to(left < 0.32f && p.velocity.y < 1.0f ? 1.0f : 0.0f, st == MoveState::Air ? 11.0f : 30.0f, 1.0f, dt);
        b.sprung = speed < 1.0f && st == MoveState::Air ? math::damp(b.sprung, 1.0f, 30.0f, dt) : st == MoveState::Air ? math::damp(b.sprung, 0.0f, 6.0f, dt) : b.sprung;
        hipsTo = b.steps.hips();
    }
    if (st == MoveState::Slide) hipsTo = std::atan2(-p.slideDirection.x, -p.slideDirection.z);
    if (rolling) {
        const vec3 front = backwards ? -p.rollDirection : p.rollDirection;
        hipsTo = std::atan2(-front.x, -front.z);
    }
    if (b.hang > 0.01f && st == MoveState::Hang) { // along the line, only as far round as you look over your shoulder
        const float way = std::atan2(-line.way.x, -line.way.z), off = wrap(p.yaw - way);
        hipsTo = way + (std::abs(off) > 1.1f ? off - std::copysign(1.1f, off) : 0.0f);
    }
    if (b.fresh) {
        b.hips.put(hipsTo);
        b.chest.put(p.yaw);
        b.along = yawForward(hipsTo);
        b.inHand = p.weapon;
        // Arriving in town with empty hands, there is no gun to sling over the shoulder.
        for (int g = 0; g < kWeaponCount; ++g) {
            b.out[static_cast<size_t>(g)] = g == p.weapon && !p.bare ? 0.0f : 1.0f;
            b.hold[static_cast<size_t>(g)] = g == p.weapon ? 1.0f : 0.0f;
        }
    }
    // Kept within half a turn of the target, so they take the short way round.
    const auto follow = [&](Spring& s, float to, float quick, float damping) {
        s.at = to - wrap(to - s.at);
        s.to(to, quick, damping, dt);
    };
    follow(b.hips, hipsTo, rolling ? 45.0f : 17.0f, 1.0f);
    follow(b.chest, st == MoveState::Hang ? hipsTo : p.yaw, math::lerp(16.0f, 45.0f, stiff), 0.85f);
    const float hipsYaw = b.hips.at;
    const bool starting = b.fresh;
    b.fresh = false;
    if (speed > 0.2f) b.along = math::damp(b.along, flat / speed, 18.0f, dt);

    const float land = 1.0f - std::max({b.air, b.slide, b.climb, b.swim, b.down});
    const float ground = math::saturate(land);
    b.walk.to(speed > 0.25f ? 1.0f : 0.0f, 20.0f, 1.0f, dt);
    const float walk = ground * math::saturate(b.walk.at) * (1.0f - b.roll);
    const vec3 along = b.along;
    const float strideLength = stepLength(b.speed, speed > 0.1f ? ahead / speed : 1.0f);
    const float phase = fluid ? b.steps.phase() : p.stride / math::kTau; // 0..1, two steps

    std::array<Frame, kJointCount> j;
    // The walk goes through the whole body: the hips swing with the leading leg and sink to the free
    // side, the shoulders turn against them, and the weight goes over the foot that stands.
    const float cycle = phase * math::kTau, run = walk * math::saturate(b.speed / 4.4f);
    const float effort = walk * (0.35f + 0.65f * math::saturate(b.speed / 4.4f)) * (1.0f - (fluid ? 0.35f : 0.55f) * p.aim) * (1.0f + 0.35f * b.sprint);
    const float swing = effort * std::cos(cycle), shift = effort * std::sin(cycle); // left foot ahead; standing on the left
    const float forwards = fluid ? 1.0f - 2.0f * smooth((-b.forwardSpeed - 0.1f) / 1.4f) : b.forwardSpeed < -0.5f ? -1.0f : 1.0f; // -1 walking back
    const quat hipsTurn = ry(hipsYaw), lookTurn = ry(p.yaw);

    // --- Pelvis ---
    float height = math::lerp(kPelvis - 0.75f * (kShin - b.shin), 0.49f, p.crouch); // shorter legs, lower hips
    const float bounce = std::cos(phase * 2.0f * math::kTau);
    // The direction of travel, signed and eased through a sidestep or reversal.
    const float alongStride = b.forwardSpeed / std::max(2.6f, std::hypot(b.forwardSpeed, b.sideSpeed));
    const float emptyHands = fluid && !p.tool && p.search.id < 0 ? smooth(b.gunless) * ground * (1.0f - std::max({b.roll, b.bandage, b.stim})) : 0.0f;
    // At speed the boots pass each other well before the nominal half step. Follow their
    // actual spread, keeping a little of the smooth cycle to carry the wrist through contact.
    float armLead = 0.0f, wristLead = 0.0f;
    if (emptyHands > 0.0f) {
        const float spread = glm::dot(b.steps.foot(0).at - b.steps.foot(1).at, lookF);
        const float boots = std::tanh(spread / 0.64f) * std::abs(alongStride);
        armLead = math::lerp(alongStride * std::cos(cycle), boots, 0.65f);
        wristLead = math::lerp(alongStride * std::cos(cycle - 0.18f), boots, 0.55f);
    }
    TrunkPose body;
    if (fluid) {
        TrunkInput in;
        in.fresh = starting;
        in.phase = phase, in.share = b.steps.share();
        in.effort = effort, in.walk = walk, in.forwards = forwards;
        in.ahead = b.pace, in.across = b.sideSpeed;
        in.emptyHands = emptyHands, in.alongStride = armLead;
        in.gain = {glm::dot(gain, lookF), glm::dot(gain, lookR)};
        in.yaw = p.yaw, in.turning = turning;
        in.sprint = b.sprint, in.aim = p.aim, in.loose = loose, in.crouch = p.crouch, in.air = b.air;
        in.ground = ground * (1.0f - b.roll), in.still = b.still;
        // The back has its own spring. A second filter on the way up leaves it folded at the apex.
        in.rise = (st == MoveState::Air ? p.velocity.y : b.rise) / kPlayerJumpRate;
        in.dip = 0.50f * b.steps.sunk(), in.reach = b.reachDown.at, in.slope = b.steps.slope();
        in.leap = math::saturate(0.5f - 0.1f * b.rise), in.knee = (b.first ? 1.0f : -1.0f) * (1.0f - b.sprung) * math::saturate(b.speed / 3.0f);
        const vec3 middle2 = 0.5f * (b.steps.foot(0).at + b.steps.foot(1).at) - p.feet;
        in.feet = {glm::dot(middle2, yawRight(hipsYaw)), glm::dot(middle2, yawForward(hipsYaw))};
        in.stands = b.steps.front() ? -1.0f : 1.0f;
        in.side = p.side, in.sinceShot = p.sinceShot, in.weapon = p.weapon;
        body = b.trunk.step(in, p.motion, dt);
        if (adjust.idleSway != 0.0f) body.across += 0.01f * adjust.idleSway * body.rest * std::sin(b.clock * 1.7f);
        b.search.trunk(body);
        height += body.height + b.steps.drop() * ground + b.gather.at + 0.06f * b.air * math::saturate(b.reachDown.at + 0.5f);
    } else {
        height += walk * (-0.03f - 0.012f * b.speed / 4.4f) + effort * bounce * 0.030f;
        height += 1.6f * p.dip * ground; // the knees take a landing
    }
    height += b.below;
    if (!fluid) height += b.still * ground * 0.004f * std::sin(b.clock * 1.9f);
    // A slide: the long leg goes first, the hips drop after it, the back last.
    const float toFolded = b.first ? 1.0f : -1.0f; // which side it lies on: 1 left
    const float quick = math::saturate((b.speed - 3.0f) / 4.5f), shaken = fluid ? quick * (0.55f * std::sin(b.clock * 31.0f) + 0.30f * std::sin(b.clock * 47.0f + 1.0f) + 0.20f * std::sin(b.clock * 67.0f)) : 0.0f;
    const float rocks = fluid ? std::sqrt(quick) * (std::sin(b.slid * 13.0f - 0.6f) + 0.45f * std::sin(b.slid * 21.0f + 1.3f)) : 0.0f; // over the unevenness of the ground, slower than the shaking
    const float getsUp = !fluid ? 0.0f : st != MoveState::Slide ? 1.0f : smooth((4.75f - b.speed) / 1.7f);
    // Off an edge there is nothing to push up from: the back comes up only as fast as the slide itself lets go.
    // Any faster and it throws the shoulders, and both arms with them.
    const float upBy = st == MoveState::Air ? 17.0f : 26.0f;
    const ThighSlide lie = fluid && b.slide > 0.0f ? thighSlide(b.slid, quick, b.getUp.to(getsUp, upBy, 1.0f, dt), b.sit.at - b.slide) : ThighSlide{};
    if (b.slide < 0.01f) b.getUp.put(0.0f);
    const float hipsLie = std::pow(b.slide, st == MoveState::Slide ? 1.6f : 1.2f), legLies = 1.0f - std::pow(1.0f - b.slide, 1.5f);
    height = math::lerp(height, fluid ? lie.hips + 0.007f * shaken + 0.009f * rocks : 0.30f, fluid ? hipsLie : b.slide);
    if (fluid && p.climbsLedge) {
        if (!b.onLedge) b.ledgeHigh = p.ledge.y - p.feet.y;
        b.ledge = p.ledge, b.ledgeWay = p.ledgeWay, b.hasLedge = true;
    }
    b.onLedge = p.climbsLedge;
    // The upright empty-handed stride must fold over a low edge before the supporting hand takes the weight.
    const bool waistHigh = fluid && p.bare && p.climbsLedge && b.ledgeHigh > 0.55f && b.ledgeHigh <= 1.25f;
    const float overHand = waistHigh ? bump(b.climbed, 0.0f, 0.20f, 0.33f, 0.54f) : 0.0f;
    height = math::lerp(height, 0.92f - 0.10f * overHand - (fluid && p.climbsLedge ? 0.25f * bump(b.climbed, 0.02f, 0.26f, 0.55f, 0.92f) : 0.0f), b.climb); // low over the hands, the knees drawn up
    height = math::lerp(height, fluid ? 1.22f : 1.02f, b.swim);
    height = math::lerp(height, line.hangs - 0.97f, b.hang); // the arms reach the line
    height = math::lerp(height, b.body != kNullEntity ? 0.27f : 0.16f, b.down);
    const float upAgain = fluid && st == MoveState::Slide ? 0.36f * getsUp : 0.0f;
    b.slideUp.to(upAgain, upAgain > 0.0f ? 16.0f : 6.0f, 1.0f, dt); // up off the knee without waiting for the end of the crouch
    if (fluid) height += b.slideUp.at * p.crouch;
    height = math::lerp(height, fluid ? over.hips : 0.30f, tuck);
    const float leanForward = walk * (0.028f * b.forwardSpeed) + 0.16f * b.sprint + 0.16f * p.crouch * ground + b.push.at + run * 0.03f * std::cos(2.0f * cycle - 1.1f) - 0.9f * p.dip * ground; // radians
    const float leanSide = walk * (-0.022f * b.sideSpeed) - b.lean.at;
    Frame& pelvis = j[kPelvisJ];
    pelvis.at = p.feet + vec3(0, height, 0) - yawRight(hipsYaw) * (0.028f * shift) + yawForward(hipsYaw) * (-0.5f * leanForward * kToShoulder - 0.05f * p.crouch * ground);
    pelvis.turn = hipsTurn * ry(-0.20f * swing * forwards) * rz(leanSide * 0.5f - 0.065f * shift) * rx(-0.5f * leanForward);
    if (fluid) {
        pelvis.at = p.feet + vec3(0, height, 0) + yawRight(hipsYaw) * body.across + yawForward(hipsYaw) * body.ahead;
        pelvis.turn = hipsTurn * ry(body.pelvis.y) * rz(body.pelvis.z) * rx(-body.pelvis.x);
        pelvis.at -= hipsLie * (yawForward(hipsYaw) * lie.behind + yawRight(hipsYaw) * (toFolded * lie.out));
    }
    if (fluid) { // a reload shifts the weight, and turns the hips a little with the chest
        const float share = handling * (1.0f - 0.6f * walk) * ground;
        pelvis.at += yawRight(p.yaw) * (-p.side * works.hips.x * share) + yawForward(p.yaw) * (works.hips.y * share) + math::kUp * (works.hips.z * share);
        pelvis.turn = ry(-0.30f * p.side * works.chest.y * handling) * pelvis.turn;
    }
    // The left foot keeps its hold on the ground. Put the weight over it before the
    // right knee comes up, then drive that hip forward as the sole meets the target.
    const float brace = p.alive && st == MoveState::Ground ? bump(p.melee, 0.0f, 0.19f, 0.64f, 1.0f) : 0.0f;
    const float bootLift = bump(p.melee, 0.07f, 0.29f, 0.58f, 0.94f) * brace;
    const float kickDrive = bump(p.melee, 0.21f, 0.40f, 0.44f, 0.73f) * brace;
    if (brace > 0.0f) {
        const vec3 shiftToLeft = p.feet - lookR * 0.102f + lookF * (0.025f + 0.10f * kickDrive) + math::kUp * (0.916f + 0.025f * kickDrive);
        pelvis = Frame::mix(pelvis, {shiftToLeft, lookTurn * ry(0.10f + 0.23f * kickDrive) * rz(0.09f) * rx(0.07f)}, brace);
    }
    const float slideLean = fluid ? b.lean.at : 0.0f;
    if (fluid && b.slide > 0.0f) pelvis.at = p.feet + slideFloor * (pelvis.at - p.feet);
    pelvis.turn = glm::slerp(pelvis.turn, fluid ? b.floor * hipsTurn * rx(lie.seat + 0.02f * shaken + 0.03f * rocks) * rz(toFolded * (lie.seatOver + 0.025f * rocks) - slideLean) * ry(toFolded * lie.open) : hipsTurn * rx(0.75f), b.slide);
    pelvis.turn = glm::slerp(pelvis.turn, lookTurn * rx(-1.05f), b.swim);
    pelvis.turn = glm::slerp(pelvis.turn, ry(hipsYaw) * rx(1.45f), b.down);
    const auto rolled = [&](float more) { return b.floor * ry(hipsYaw) * rx(-over.over - more) * rz(over.tilt) * ry(over.lead); }; // over the right shoulder
    if (fluid && tuck > 0.0f) {
        pelvis.at += yawForward(hipsYaw) * (over.ahead * tuck);
        pelvis.turn = glm::slerp(pelvis.turn, rolled(0.0f), tuck);
    } else pelvis.turn = glm::slerp(pelvis.turn, ry(hipsYaw) * rx(0.15f), tuck);

    // --- Chest and head ---
    const float pitchShare = 0.45f * p.pitch * (1.0f - std::max({b.swim, b.climb, b.down}));
    float twist = wrap(b.chest.at - hipsYaw);
    twist = math::clamp(twist, -1.35f, 1.35f);
    // Reaching for a gun on the back takes the shoulder with it.
    float between = 0.0f;
    for (const float o : b.out) between = std::max(between, 4.0f * o * (1.0f - o));
    b.reachBack.to(st == MoveState::Climb ? 0.0f : between, 24.0f, 0.75f, dt);
    const float breath = b.still * ground * std::sin(b.clock * 1.7f);
    const float sway = 0.23f * swing * forwards - 0.34f * p.side * b.reachBack.at + p.side * (0.22f * dig - 0.32f * handling);
    const float roll = leanSide + 0.075f * shift - 0.09f * p.side * b.reachBack.at + 0.05f * p.side * dig;
    const float nod = -leanForward + 0.012f * breath - 0.07f * b.reachBack.at - 0.05f * dig;
    quat chestTurn = ry(hipsYaw + twist * 0.55f + 0.4f * sway) * rx(0.7f * nod + 0.4f * pitchShare) * rz(roll * 0.6f);
    // Seen from the hips a little against the look, more with a gun on its way; the steps go on top.
    // Working on the gun the free shoulder comes forward; at the pouch it goes back and down.
    const float events = fluid ? p.side * (-works.chest.y * handling - 0.34f * b.reachBack.at) + 0.45f * smooth(b.bandage) : sway - 0.23f * swing * forwards;
    const float bow = fluid ? works.chest.x * handling : 0.09f * dig + 0.05f * handling, tip = p.side * (fluid ? works.chest.z * handling : 0.08f * dig - 0.04f * handling); // radians forward; to the pouch's side
    if (fluid) { // the back bends evenly from the hips up to the chest
        const vec3 upper(body.chest.x - (0.012f * breath - 0.07f * b.reachBack.at - bow) - pitchShare, body.chest.y + events, body.chest.z - 0.09f * p.side * b.reachBack.at + tip);
        chestTurn = ry(hipsYaw + twist * 0.55f + 0.5f * (body.pelvis.y + upper.y)) * rx(-math::lerp(body.pelvis.x, upper.x, 0.62f)) * rz(math::lerp(body.pelvis.z, upper.z, 0.6f));
    }
    const quat leansAway = b.floor * hipsTurn * rx(lie.back + 0.025f * shaken - 0.045f * rocks) * rz(toFolded * (lie.over - 0.045f * rocks) - 1.5f * slideLean); // in a slide
    chestTurn = glm::slerp(chestTurn, fluid ? leansAway * ry(0.5f * (toFolded * lie.open + twist)) : hipsTurn * rx(0.14f), b.slide);
    chestTurn = glm::slerp(chestTurn, lookTurn * rx(-1.05f), b.swim);
    // Over the hands that push while it goes up, upright again on top.
    const float bends = fluid && b.hasLedge ? 0.60f * bump(b.climbed, 0.10f, 0.40f, 0.58f, 0.95f) : 0.0f;
    chestTurn = glm::slerp(chestTurn, lookTurn * rx(-0.25f - bends - 0.24f * overHand), b.climb);
    chestTurn = glm::slerp(chestTurn, ry(hipsYaw) * rx(1.5f), b.down);
    chestTurn = glm::slerp(chestTurn, fluid ? rolled(over.curl) : ry(hipsYaw) * rx(-0.95f), tuck); // curled over the knees
    // A little counter-rotation keeps the head behind the rising knee.
    const quat braceTurn = lookTurn * ry(-0.16f - 0.13f * kickDrive) * rx(0.045f + 0.25f * kickDrive) * rz(0.13f);
    if (brace > 0.0f) chestTurn = glm::slerp(chestTurn, braceTurn, brace);
    Frame& chest = j[kChestJ];
    chest.at = pelvis.at + pelvis.turn * vec3(0, 0.16f, 0) + chestTurn * vec3(0, kToShoulder - 0.16f, 0);
    if (fluid) chest.at += yawRight(b.chest.at) * body.give.x + math::kUp * body.give.y - yawForward(b.chest.at) * body.give.z;
    else chest.at += math::kUp * (0.012f * effort * std::cos(2.0f * cycle - 1.2f) + 0.003f * breath); // the spine gives a little, late
    // With the butt of a long gun at the shoulder you stand side on and a little behind it, or it
    // would go through the chest and the helmet.
    float longOut = 1.0f;
    for (int g = 0; g < kWeaponCount; ++g)
        if (!isPistol(g)) longOut = std::min(longOut, b.out[static_cast<size_t>(g)]);
    longOut = std::min(longOut, b.toolAway);
    const float shouldered = b.body == kNullEntity ? 0.0f
                             : (1.0f - loose) * (1.0f - b.sprint) * (1.0f - smooth(longOut)) * (1.0f - std::max({b.swim, b.climb, b.down, tuck}));
    const bool solid = fluid && b.shapesOf != nullptr; // then the gun finds its place before the shoulder by itself, and the body leans into it
    if (solid) chest.at += (lookR * (0.05f * p.side) - math::kUp * 0.012f) * shouldered; // so that the butt is in the pocket of the shoulder, not on the arm
    else chest.at += (yawForward(p.yaw) * (fluid ? 0.030f * p.aim - 0.055f : -0.055f) - lookR * (0.02f * p.side)) * shouldered;
    quat upperFree = ry(b.chest.at - p.side * (0.18f + 0.14f * loose + 0.30f * shouldered) + sway) * rx(nod + pitchShare) * rz(roll);
    if (b.fresh) b.reachOut.put(longReach(p.weapon));
    const float further = 1.9f * b.reachOut.to(longReach(p.weapon), 9.0f, 1.0f, dt) * shouldered; // more side on, so the front arm keeps its bend
    // Whoever stands behind a long gun turns side on until the front arm has its bend; how far that is, is learned as it goes.
    float sideOn = 0.0f;
    if (solid) {
        float& more = b.sideOn[static_cast<size_t>(p.weapon)];
        const float reached = b.reached[p.side > 0.0f ? 0 : 1];
        if (reached > 0.0f && !isPistol(p.weapon)) more = math::clamp(more + 25.0f * shouldered * (reached - 0.605f) * dt, 0.0f, 0.45f);
        const float low = loose * (1.0f - b.sprint) * (1.0f - std::max({b.slide, b.swim, b.climb, b.down, tuck, b.roll})); // carried low it is always the same
        if (b.toolReached > 0.0f) b.toolSideOn = math::clamp(b.toolSideOn + 25.0f * shouldered * (b.toolReached - 0.605f) * dt, 0.0f, 0.65f);
        const float stands = b.toolAway < 1.0f ? math::lerp(b.toolSideOn, more, smooth(b.toolAway)) : more; // without it exactly the gun's own
        const float turns = stands * shouldered + (isPistol(p.weapon) ? 0.0f : 0.15f) * low;
        if (b.fresh) b.sideTurn.put(turns);
        sideOn = b.sideTurn.to(turns, 14.0f, 1.0f, dt);
    }
    if (fluid) // aiming squares the chest up behind the gun
        upperFree = ry(b.chest.at - p.side * (1.0f - b.gunless) * (0.16f + 0.14f * loose + (0.30f - 0.12f * p.aim) * shouldered + further + sideOn) + body.chest.y + events) *
                    rx(-body.chest.x - (solid ? (0.11f - 0.04f * p.aim) * shouldered * (1.0f - p.crouch) * ground : 0.0f) + 0.012f * breath - 0.07f * b.reachBack.at - bow + pitchShare) *
                    rz(body.chest.z - 0.09f * p.side * b.reachBack.at + tip);
    if (fluid) upperFree = glm::slerp(upperFree, leansAway * ry(twist - p.side * (0.16f + 0.18f * shouldered)) * rx(pitchShare), b.slide);
    chest.turn = glm::slerp(upperFree, chestTurn, std::max({fluid ? 0.0f : b.slide * 0.55f, b.swim, b.climb, b.down, tuck}));

    if (brace > 0.0f) chest.turn = glm::slerp(chest.turn, braceTurn, brace);

    Frame& head = j[kHeadJ];
    head.at = chest.point({0, 0.095f, -0.015f});
    const float cheek = p.aim * (1.0f - b.stowed) * (1.0f - handling);
    quat headTurn = ry(p.yaw) * rx(math::clamp(p.pitch, -0.9f, 0.9f) * 0.85f - 0.25f * b.push.at) * rz(-0.16f * cheek * p.side + 0.35f * roll);
    if (fluid) headTurn = ry(p.yaw + body.head.y) * rx(math::clamp(p.pitch, -0.9f, 0.9f) * 0.85f - body.head.x) * rz(-0.30f * cheek * p.side + body.head.z);
    if (fluid) headTurn = glm::slerp(headTurn, ry(p.yaw) * rx(math::clamp(p.pitch, -0.9f, 0.9f) * 0.85f + 0.06f) * rz(0.45f * toFolded * lie.over), b.slide);
    headTurn = headTurn * ry(-0.38f * p.side * lookDown + 0.50f * p.side * glance) * rx(-0.36f * lookDown - 0.42f * glance); // at what the hands do
    if (fluid) headTurn = headTurn * ry(p.side * works.head.y * handling) * rx(-works.head.x * handling) * rz(p.side * works.head.z * handling);
    headTurn = glm::slerp(headTurn, chest.turn * rx(0.9f), b.swim);
    headTurn = glm::slerp(headTurn, chest.turn, b.down);
    headTurn = glm::slerp(headTurn, fluid ? chest.turn * rx(-over.nod) * ry(0.5f * over.lead) * rz(0.6f * over.nod) : chest.turn * rx(-0.75f), fluid ? tuck * (1.0f - over.sees) : tuck); // chin in, and away from the shoulder that takes the ground
    headTurn = glm::slerp(headTurn, fluid ? ry(p.yaw + 0.70f) * rx(-0.35f) : ry(p.yaw) * rx(-0.45f), 0.8f * b.bandage); // looking at the arm
    headTurn = glm::slerp(headTurn, ry(p.yaw - 0.30f) * rx(-0.42f), 0.75f * b.stim * (1.0f - smooth((p.stim - 0.72f) / 0.2f))); // and at the thigh
    head.turn = headTurn;
    head.at += head.turn * vec3(0.045f * p.side, -0.03f, -0.03f) * cheek;

    // In a roll something of it always lies on the ground: head, shoulders, pack, back or seat.
    if (fluid && tuck > 0.0f) {
        const vec3 floor = b.floor * math::kUp;
        float lowest = 1e9f;
        const auto under = [&](const vec3& at, float radius) { lowest = std::min(lowest, glm::dot(at - p.feet, floor) / floor.y - radius); };
        under(head.point({0, 0.12f, 0.0f}), 0.15f);
        under(head.point({0, 0.04f, -0.03f}), 0.13f);
        under(pelvis.at, 0.125f);
        const float packs = p.pack == PlayerPose::Pack::Big ? -0.41f : p.pack == PlayerPose::Pack::Small ? -0.24f : -0.29f;
        for (const float x : {-1.0f, 1.0f}) {
            for (const float y : {-0.03f, packs}) under(chest.point({0.13f * x, y, p.pack == PlayerPose::Pack::None ? 0.10f : 0.25f}), 0.03f);
            under(chest.point({kShoulderWidth * x, -0.02f, 0}), 0.08f);
            under(pelvis.point({kHipWidth * x, -0.03f, 0.02f}), 0.11f);
        }
        const float up = tuck * 0.5f * (std::sqrt(lowest * lowest + 0.0004f) - lowest);
        for (Frame* f : {&pelvis, &chest, &head}) f->at.y += up;
    }

    // --- Legs ---
    const float sunk = smooth(std::max(-(b.steps.drop() * ground + b.below) / 0.05f, 4.0f * b.slide)); // the hips are lower than a steady run has them
    for (const int s : {0, 1}) {
        const float out = s ? 1.0f : -1.0f;
        const vec3 hip = pelvis.point({out * kHipWidth, -0.04f, 0});
        const vec3 hipsF = yawForward(hipsYaw), hipsR = yawRight(hipsYaw);
        const float ph = phase + (s ? 0.5f : 0.0f), t = ph - std::floor(ph);
        // Standing: feet a little apart. Crouched: one ahead, one behind on the toes.
        vec3 rest = hipsR * (out * (0.125f + 0.03f * p.crouch)) + hipsF * (s == (p.side > 0.0f ? 1 : 0) ? -0.07f - 0.17f * p.crouch : 0.07f + 0.15f * p.crouch);
        // Walking: on the ground for half the cycle, moving back exactly as fast as the body goes on.
        const float half = 0.5f * strideLength;
        float stepAt, lift;
        if (t < 0.5f) {
            stepAt = math::lerp(half, -half, t * 2.0f);
            lift = 0.0f;
        } else {
            const float u = t * 2.0f - 1.0f;
            stepAt = math::lerp(-half, half, smooth(u));
            lift = std::sin(u * math::kPi) * (0.07f + 0.026f * b.speed) + b.sprint * 0.14f * bump(u, 0.0f, 0.25f, 0.4f, 0.9f);
        }
        const vec3 step = hipsR * (out * 0.075f) + along * stepAt + vec3(0, lift, 0);
        vec3 foot = p.feet + math::lerp(rest, step, walk) + vec3(0, kAnkle, 0);
        vec3 knee = hipsF + hipsR * (out * (0.12f + 0.25f * p.crouch));
        Foothold hold = b.steps.foot(s);
        const auto& boot = p.boots[static_cast<size_t>(s)];
        if (boot.weight > 0.0f) {
            hold.at = glm::mix(hold.at, boot.at, boot.weight);
            hold.heading += boot.weight * std::atan2(std::sin(p.yaw - hold.heading), std::cos(p.yaw - hold.heading));
            hold.heel *= 1.0f - boot.weight;
            hold.standing = true;
        }
        quat sole(1, 0, 0, 0); // how the floor turns it
        float toe = walk * (t < 0.5f ? 0.55f * smooth((t - 0.3f) / 0.2f) : 0.7f * (1.0f - smooth((t - 0.5f) * 3.0f)) - 0.25f * bump(t, 0.75f, 0.9f, 0.95f, 1.0f)); // heel up
        if (s == (p.side > 0.0f ? 1 : 0)) toe += 0.8f * p.crouch * (1.0f - walk);
        if (fluid) {
            // Over the ball of the foot with the heel up, over the heel with the toes up: whichever touches stays put.
            sole = glm::slerp(quat(1, 0, 0, 0), glm::rotation(math::kUp, hold.up), hold.standing ? 1.0f : 0.5f);
            const quat turn = sole * ry(hold.heading);
            const auto ankle = [&](float heel) {
                const vec3 touch(0.0f, -kAnkle, heel > 0.0f ? -kBallAhead : kHeelBehind);
                vec3 at = vec3(0, kAnkle, 0) + touch - rx(-std::min(heel, kToeBend)) * touch;
                if (heel > kToeBend) { // the front bends only so far: then up on its tip
                    const vec3 tip(0.0f, 0.0f, -kTipAhead);
                    at = tip + rx(kToeBend - heel) * (at - tip);
                }
                return hold.at + turn * at;
            };
            toe = hold.heel;
            // A leg that trails too far behind lifts its heel before the foot has to move.
            const float leg = (0.96f + 0.034f * body.rest) * (kThigh + b.shin); // at ease it stands on nearly straight legs
            const float behind = hold.standing ? smooth(glm::dot(hip - hold.at, yawForward(hold.heading)) / 0.15f) * math::saturate(forwards) : 0.0f;
            float want = 0.0f;
            if (behind > 0.0f && glm::length(ankle(toe) - hip) > leg) {
                float low = toe, high = 0.95f;
                for (int i = 0; i < 10; ++i) (glm::length(ankle(0.5f * (low + high)) - hip) > leg ? low : high) = 0.5f * (low + high);
                want = (high - toe) * behind;
            }
            float& tiptoe = b.tiptoe[static_cast<size_t>(s)];
            tiptoe = math::damp(tiptoe, want, want > tiptoe ? 32.0f : 14.0f, dt);
            toe += tiptoe;
            foot = ankle(toe);
            if (!hold.standing) {
                const float clear = p.feet.y + kAnkle + 0.06f;
                foot.y = std::min(foot.y, std::max(hip.y - 0.22f, clear)); // low down, up from a slide: no higher than the knee can follow
                // Hips sunk by a landing or by braking come down on a foot that swings under them. The nearer the two get,
                // the further the knee jumps for the same step, so the foot stays lower instead. A steady run is left as it is:
                // there the knees and the gun have found room for each other.
                const float least = 0.41f * (kThigh + b.shin), drop = hip.y - foot.y, apart = glm::length(foot - hip), room = apart - least;
                const float wanted = least + 0.5f * (room + std::sqrt(room * room + 0.0016f)); // softly, it never stops at a limit
                const float under = hip.y - std::sqrt(drop * drop + std::max(wanted * wanted - apart * apart, 0.0f));
                foot.y = math::lerp(foot.y, std::max(under, std::min(foot.y, clear)), sunk * (1.0f - p.crouch)); // crouched, the legs are folded further anyway
            }
            knee = yawForward(hipsYaw + 0.6f * std::sin(hold.heading - hipsYaw)) + hipsR * (out * (0.12f + 0.25f * p.crouch));
        }

        const bool first = fluid ? s == b.first : s == 1;
        const float rolledLegs = !fluid ? tuck : first ? over.legs : over.through;
        const float ahead1 = first ? 1.0f : 0.0f; // the leg that goes first
        // In the air: leading knee up, the other trailing; both reach down when falling.
        const float falling = smooth((-b.rise - 0.5f) / 5.0f);
        float airHeel = ahead1 > 0.0f ? 0.2f : 0.7f;
        vec3 airFoot = hip + hipsF * math::lerp(ahead1 > 0.0f ? 0.20f : -0.30f, ahead1 > 0.0f ? 0.16f : -0.10f, falling) +
                             vec3(0, -math::lerp(ahead1 > 0.0f ? 0.48f : 0.66f, 0.76f, falling), 0) + hipsR * (out * 0.05f);
        if (fluid) {
            // Running, one long stride: the leg that pushed trails and swings through late, the other one
            // drives up and reaches for the ground. Off both feet: they hang, fold and reach down together.
            // How far under the hip and ahead of it the foot is, and how far its heel is up: at the start,
            // a third in, two thirds in and at the end; first the leg that pushed.
            static constexpr float kDown[2][4] = {{0.88f, 0.58f, 0.46f, 0.66f}, {0.48f, 0.44f, 0.58f, 0.86f}};
            static constexpr float kAhead[2][4] = {{-0.40f, -0.38f, 0.00f, 0.00f}, {0.26f, 0.32f, 0.34f, 0.26f}};
            static constexpr float kHeel[2][4] = {{1.05f, 1.40f, 0.70f, 0.35f}, {0.45f, 0.30f, 0.05f, -0.08f}};
            static constexpr float kDownBoth[2][4] = {{0.87f, 0.72f, 0.62f, 0.84f}, {0.87f, 0.64f, 0.58f, 0.86f}};
            static constexpr float kAheadBoth[2][4] = {{-0.08f, -0.14f, -0.04f, 0.02f}, {0.02f, 0.10f, 0.16f, 0.10f}};
            static constexpr float kHeelBoth[2][4] = {{1.00f, 0.80f, 0.55f, 0.30f}, {0.90f, 0.45f, 0.25f, 0.22f}};
            const float through = 3.0f * math::saturate(0.5f - 0.1f * b.rise), going = math::saturate(b.speed / 4.4f);
            const auto along = [&](const float (&key)[4]) { // a curve through the four
                const int i = std::min(static_cast<int>(through), 2);
                const float u = through - static_cast<float>(i), p0 = key[std::max(i - 1, 0)], p1 = key[i], p2 = key[i + 1], p3 = key[std::min(i + 2, 3)];
                return p1 + 0.5f * u * (p2 - p0 + u * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + u * (3.0f * (p1 - p2) + p3 - p0)));
            };
            const auto both = [&](const float (&one)[4], const float (&two)[4]) { return math::lerp(along(one), along(two), b.sprung); };
            // A long fall: they tread a little, looking for the ground.
            const float tread = smooth((-b.rise - 5.5f) / 4.0f), pedal = b.clock * 7.5f + (first ? 0.0f : math::kPi);
            airFoot = hip + hipsF * (both(kAhead[first], kAheadBoth[first]) * (0.55f + 0.45f * std::max(going, b.sprung)) * forwards + 0.13f * tread * std::sin(pedal)) -
                      vec3(0, both(kDown[first], kDownBoth[first]) - tread * (0.07f - 0.07f * std::cos(pedal)), 0) + hipsR * (out * (0.03f + 0.04f * b.sprung));
            airHeel = both(kHeel[first], kHeelBoth[first]) * (forwards > 0.0f ? 1.0f : 0.5f);
        }
        foot = math::lerp(foot, airFoot, b.air);
        toe = math::lerp(toe, airHeel, b.air);
        if (fluid && (st == MoveState::Air || (b.air > 0.01f && ground < 1.0f && st == MoveState::Ground))) {
            const quat turn = ry(hold.heading);
            const auto on = [&](const vec3& floor, float heel) { // the ankle over a boot that stands there
                const vec3 touch(0.0f, -kAnkle, heel > 0.0f ? -kBallAhead : kHeelBehind);
                return floor + turn * (vec3(0, kAnkle, 0) + touch - rx(-heel) * touch);
            };
            // Long before the ground comes the legs go out for it: nearly straight, the heel of the one ahead first in a run, both toes on the spot.
            if (const float reach = math::saturate(b.reachDown.at) * (st == MoveState::Air ? 1.0f : smooth(1.3f * b.air)); reach > 0.0f) {
                const float runs = math::saturate((b.speed - 0.8f) / 2.0f);
                const vec3 stands = p.feet + (hold.at - p.feet) * vec3(1, 0, 1), runsOn = p.feet + b.along * (first ? 0.31f : -0.16f) * (forwards > 0.0f ? 1.0f : 0.8f) + hipsR * (out * 0.075f) + vec3(0, first ? 0.0f : 0.17f, 0);
                const float heel = math::lerp(0.40f, first ? (forwards > 0.0f ? -0.12f : 0.30f) : 0.75f, runs);
                foot = math::lerp(foot, on(math::lerp(stands, runsOn, runs), heel), reach);
                toe = math::lerp(toe, heel, reach);
            }
            // The one that pushes stays on the floor until the leg is long, then its toe leaves last.
            if (b.pushes[static_cast<size_t>(s)] && b.flying < 0.20f) {
                const float stays = 1.0f - smooth((b.flying - 0.065f) / 0.11f), heel = math::lerp(b.pushedHeel[s], 1.15f, smooth(b.flying / 0.085f));
                vec3 stood = b.pushedAt[static_cast<size_t>(s)];
                stood.y = math::lerp(stood.y, std::min(stood.y, b.leftFrom), smooth(b.flying / 0.05f)); // one that is not down yet gets there first
                foot = math::lerp(foot, on(stood, heel), stays);
                toe = math::lerp(toe, heel, stays);
            }
        }
        if (fluid && b.air > 0.0f && b.flying > 0.06f) // the ground is not to be stepped into, however low the hips come
            foot.y = math::lerp(foot.y, std::max(foot.y, (st == MoveState::Air ? p.feet.y - std::max(b.over, 0.0f) : std::min(p.feet.y, hold.at.y)) + kAnkle + 0.11f * std::max(std::sin(toe), 0.0f)), st == MoveState::Air ? math::saturate(b.reachDown.at) : smooth(3.0f * b.air));
        // Sliding: one leg out ahead, the other folded under.
        const vec3 slideF = p.slideDirection, slideR = yawRight(hipsYaw);
        vec3 slideFoot = ahead1 > 0.0f ? p.feet + slideF * 0.82f + slideR * 0.10f + vec3(0, 0.12f, 0) : p.feet + slideF * 0.18f - slideR * 0.24f + vec3(0, 0.10f, 0);
        float slideHeel = ahead1 > 0.0f ? -0.7f : 0.3f;
        vec3 slideKnee = ahead1 > 0.0f ? vec3(0, 1, 0) + slideF * 0.2f : slideR * out + vec3(0, 0.5f, 0) + slideF * 0.5f;
        if (fluid) {
            const vec3 &to = first ? lie.lead : lie.folded, &bends = first ? lie.leadKnee : lie.foldedKnee;
            slideFoot = p.feet + b.floor * (slideF * (to.z + (first ? 0.008f : 0.0f) * shaken) + slideR * (out * to.x) + vec3(0, to.y + (first ? 0.006f * std::abs(shaken) : 0.0f), 0));
            slideHeel = (first ? lie.leadHeel : lie.foldedHeel) + (first ? 0.05f * shaken : 0.0f);
            slideKnee = b.floor * (slideR * (out * bends.x) + vec3(0, bends.y, 0) + slideF * bends.z);
        }
        const float slides = !fluid ? b.slide : first ? legLies : b.slide;
        foot = math::lerp(foot, slideFoot, slides);
        toe = math::lerp(toe, slideHeel, slides);
        knee = math::lerp(knee, slideKnee, b.slide);
        // Climbing: knees up in turn against the wall, then stand on it.
        const float c = b.climbed, up = ahead1 > 0.0f ? bump(c, 0.10f, 0.45f, 0.75f, 1.0f) : bump(c, 0.35f, 0.75f, 0.85f, 1.05f);
        vec3 climbFoot = p.feet + lookR * (out * 0.13f) + lookF * (0.04f + 0.22f * up) + vec3(0, kAnkle + 0.42f * up - 0.05f * (1.0f - up), 0);
        float climbHeel = 0.35f;
        if (fluid) { // toes against the wall, then it pushes: down and back over them until the leg is long
            const float push = ahead1 > 0.0f ? smooth((c - 0.40f) / 0.40f) : smooth((c - 0.70f) / 0.35f);
            climbFoot += vec3(0, -0.20f * push * up, 0) - lookF * (0.05f * push * up);
            climbHeel = math::lerp(math::lerp(0.55f, -0.30f, up), 0.75f, push * up);
        }
        foot = math::lerp(foot, climbFoot, b.climb);
        toe = math::lerp(toe, climbHeel, b.climb);
        // Rolling: heels to the seat, knees to the chest.
        const vec3 folded = over.leg[static_cast<size_t>(s)];
        if (fluid && rolledLegs > 0.0f) {
            const auto limb = [&](float a) { return pelvis.turn * vec3(0.10f * out, -std::cos(a), -std::sin(a)); };
            vec3 at = hip + limb(folded.x) * kThigh + limb(folded.x - folded.y) * b.shin;
            at.y = std::max(at.y, p.feet.y + 0.075f);
            foot = math::lerp(foot, at, rolledLegs);
            knee = math::lerp(knee, limb(folded.x), rolledLegs);
        } else if (!fluid) {
            foot = math::lerp(foot, pelvis.at + hipsF * 0.20f + hipsR * (out * 0.10f) + vec3(0, -0.17f, 0), tuck);
            knee = math::lerp(knee, hipsF + vec3(0, 0.9f, 0) + hipsR * (out * 0.25f), tuck);
            toe = math::lerp(toe, 0.5f, tuck);
        }
        // Hanging on a line: the legs swing a little, or are drawn up under you.
        const float legsUp = math::saturate((1.95f - line.hangs) / 0.85f);
        const vec3 hangFoot = pelvis.at + lookR * (out * 0.10f) + lookF * (0.30f * legsUp - 0.06f + 0.05f * std::sin(b.clock * 2.3f + (s ? 1.4f : 0.0f))) + line.way * (0.45f * b.swingAlong.at * (s ? 1.15f : 0.85f)) - vec3(0, math::lerp(0.86f, 0.40f, legsUp), 0);
        foot = math::lerp(foot, hangFoot, b.hang);
        toe = math::lerp(toe, 0.8f, b.hang);
        // Swimming: a slow kick behind.
        const float kick = std::sin(b.clock * (3.0f + 2.0f * b.speed) + (s ? math::kPi : 0.0f));
        foot = math::lerp(foot, pelvis.point({out * 0.12f, -0.78f, 0.05f + 0.20f * kick}), b.swim);
        toe = math::lerp(toe, 1.7f, b.swim);
        foot = math::lerp(foot, p.feet + hipsF * (0.75f + 0.05f * out) + hipsR * (out * 0.22f) + vec3(0, 0.10f, 0), b.down);

        if (s && bootLift > 0.0f) {
            // Fold at the knee on both sides of the strike, clearing the floor on the way back.
            const vec3 chamber = p.feet + lookR * 0.105f + lookF * 0.245f + math::kUp * 0.49f;
            const vec3 extended = p.feet + lookF * 0.975f + math::kUp * 0.60f;
            foot = math::lerp(foot, math::lerp(chamber, extended, kickDrive), bootLift);
            knee = math::lerp(knee, lookF + math::kUp * 0.68f + lookR * 0.075f, bootLift);
            toe *= 1.0f - bootLift;
        }
        if (fluid) { // a climb takes them over from wherever they are
            vec3 &was = b.footWas[static_cast<size_t>(s)], &late = b.footLate[static_cast<size_t>(s)];
            const vec3 seen = foot - p.feet;
            const bool climbs = st == MoveState::Climb;
            if (climbs && !b.legsClimb[static_cast<size_t>(s)] && !starting) late = was - seen;
            b.legsClimb[static_cast<size_t>(s)] = climbs;
            late = starting ? vec3(0.0f) : math::damp(late, vec3(0.0f), 16.0f, dt);
            was = seen + late;
            foot += late;
        }
        if (fluid) { // it straightens softly instead of snapping to its full length
            const float full = 0.995f * (kThigh + b.shin), soft = (0.048f - 0.030f * body.rest) * full, far = glm::length(foot - hip);
            if (far > full - soft) foot = hip + (foot - hip) * ((full - soft * std::exp(-(far - full + soft) / soft)) / far);
        }
        if (fluid) { // knees swing round, they never flip
            const quat hipsY = ry(hipsYaw);
            const vec3 legTo = glm::inverse(hipsY) * safeNormal(foot - hip, vec3(0, -1, 0));
            vec3 point = glm::inverse(hipsY) * knee;
            point = safeNormal(point - legTo * glm::dot(point, legTo), vec3(0, 0, -1));
            vec3& kept = b.knees[static_cast<size_t>(s)];
            const vec3 from = safeNormal(kept - legTo * glm::dot(kept, legTo), point);
            const float yet = std::atan2(glm::dot(glm::cross(from, point), legTo), glm::dot(from, point)), most = math::lerp(18.0f, 45.0f, rolledLegs) * dt;
            kept = glm::angleAxis(math::clamp(yet * (1.0f - std::exp(-math::lerp(28.0f, 300.0f, rolledLegs) * dt)), -most, most), legTo) * from;
            knee = hipsY * kept;
        }
        Bend leg = reach(hip, foot, knee, kThigh, b.shin);
        const float lowDown = fluid ? std::max(tuck, b.slide) * (1.0f - b.air) : 0.0f;
        const auto overFloor = [&](const vec3& at) { return glm::dot(at - p.feet, b.floor * math::kUp); };
        if (lowDown > 0.0f) { // a knee near the ground swings up round the leg's own line until it is clear
            const vec3 line = safeNormal(foot - hip, vec3(0, -1, 0)), bends = safeNormal(knee - line * glm::dot(knee, line), hipsF), high = safeNormal(math::kUp - line * line.y, bends);
            const float off = std::atan2(glm::dot(glm::cross(bends, high), line), glm::dot(bends, high));
            const float round = math::clamp(off, -0.55f, 0.55f) * (1.0f - smooth((std::abs(off) - 2.1f) / 0.9f)); // one that points right down has no better side
            const auto swung = [&](float by) { return reach(hip, foot, glm::angleAxis(round * by, line) * bends, kThigh, b.shin); };
            if (overFloor(leg.middle) < 0.060f) {
                float less = 0.0f, more = 1.0f;
                for (int i = 0; i < 9; ++i) (overFloor(swung(0.5f * (less + more)).middle) < 0.060f ? less : more) = 0.5f * (less + more);
                knee = glm::angleAxis(round * more * lowDown, line) * bends;
                leg = reach(hip, foot, knee, kThigh, b.shin);
            }
        }
        const vec3 shinFront = safeNormal(leg.middle - (hip + leg.end) * 0.5f, hipsF) + hipsF * 0.4f;
        j[s ? kThighR : kThighL] = limb(hip, leg.middle, shinFront);
        j[s ? kShinR : kShinL] = limb(leg.middle, leg.end, shinFront);
        Frame& f = j[s ? kFootR : kFootL];
        f.at = leg.end;
        const float loosened = std::max({b.air, b.swim, b.slide, b.climb, fluid ? 0.0f : tuck});
        if (fluid) f.turn = glm::slerp(glm::slerp(sole * ry(hold.heading), ry(hipsYaw), loosened) * rx(-toe), j[s ? kShinR : kShinL].turn * rx(-folded.z), rolledLegs);
        else f.turn = ry(hipsYaw - out * 0.12f * (1.0f - walk)) * rx(-toe);
        if (s && bootLift > 0.0f) f.turn = glm::slerp(f.turn, lookTurn * rx(-0.20f + 1.29f * kickDrive), bootLift);
        if (fluid && !first && b.slide * lie.lies > 0.0f) { // the folded one lies on its side, the way the shin goes
            const vec3 shin = safeNormal(leg.end - leg.middle, vec3(0, -1, 0)), bend = leg.middle - (hip + leg.end) * 0.5f, front = safeNormal(bend - shin * glm::dot(bend, shin), hipsF);
            f.turn = glm::slerp(f.turn, facing(front * 0.55f + shin * 0.83f, front * 0.83f - shin * 0.55f), b.slide * lie.lies);
        }
        if (!fluid) f.at.y += 0.10f * std::max(toe, 0.0f) * (1.0f - std::max({b.air, b.swim, b.slide, b.climb, tuck})); // on the toes: heel and ankle rise
        if (b.swim > 0.0f) f.turn = glm::slerp(f.turn, pelvis.turn * rx(-0.9f), b.swim);
        float raise = 0.0f;
        // Even a settling boot can be swinging while the body stands on a ramp.
        // Probe the final pose from above the step, keeping exits and kicks in charge of their own feet.
        if (fluid && p.world && st == MoveState::Ground && boot.weight == 0.0f && brace == 0.0f) {
            const quat drawn = glm::normalize(f.turn);
            for (float z : {kHeelBehind, -kBallAhead}) {
                const vec3 at = f.at + drawn * vec3(0.0f, -kAnkle, z);
                const Ray ray{{at.x, p.feet.y + 0.6f, at.z}, {0, -1, 0}};
                const RayHit hit = p.world->raycast(ray, 1.1f, kLayerWorld);
                if (!hit || hit.distance <= 0.0f || hit.normal.y < 0.6f) continue;
                const float depth = hit.point.y - at.y;
                if (depth < 0.12f) raise = std::max(raise, depth);
            }
            if (raise <= 0.001f) raise = 0.0f;
        }
        if (lowDown > 0.0f) { // no part of the sole goes into the ground
            float lowest = 1.0f;
            for (const vec3& at : {vec3(0, -kAnkle, kHeelBehind), vec3(0, -kAnkle, -kBallAhead), vec3(0, 0.02f - kAnkle, -kTipAhead)}) lowest = std::min(lowest, overFloor(f.point(at)));
            raise = std::max(raise, -lowest * lowDown);
        }
        if (raise > 0.0f) {
            leg = reach(hip, leg.end + math::kUp * raise, knee, kThigh, b.shin);
            const vec3 front = safeNormal(leg.middle - (hip + leg.end) * 0.5f, hipsF) + hipsF * 0.4f;
            j[s ? kThighR : kThighL] = limb(hip, leg.middle, front);
            j[s ? kShinR : kShinL] = limb(leg.middle, leg.end, front);
            f.at = leg.end;
        }
        // The front of the boot stays flat on the floor while the heel comes up; off the floor it hangs straight.
        const float onFloor = fluid ? (1.0f - std::max({b.air, b.swim, b.down, rolledLegs})) * (hold.standing ? 1.0f : 0.25f) : 0.0f;
        float& bent = b.life.toe[static_cast<size_t>(s)];
        bent = math::damp(bent, onFloor * math::clamp(toe, 0.0f, kToeBend), hold.standing ? 60.0f : 22.0f, dt);
    }

    // --- Guns ---
    const bool swapping = p.swap < 1.0f;
    b.inHand = swapping ? p.nextWeapon : p.weapon;
    const int held = b.inHand;
    const size_t hand0 = static_cast<size_t>(held);
    // The old one starts down at once, the new one up a little later, so the two overlap. Changing
    // your mind halfway turns them round where they are.
    const bool hidden = p.gunLowered || !p.alive;
    const float swapTime = std::max(p.swapTime, 0.05f);
    float othersOut = 1.0f;
    for (int g = 0; g < kWeaponCount; ++g)
        if (g != held) othersOut = std::min(othersOut, b.out[static_cast<size_t>(g)]);
    for (int g = 0; g < kWeaponCount; ++g) {
        float& o = b.out[static_cast<size_t>(g)];
        const bool wanted = g == held && !hidden;
        // Allow the extra turn around the hip when bandaging interrupts a reload.
        const float stowTime = p.bandage < 1.0f ? 0.34f : 0.32f;
        if (!wanted) o = std::min(o + dt / (swapping ? 0.62f * swapTime : stowTime), 1.0f);
        else if (othersOut > 0.42f && b.toolAway > (b.slot[static_cast<size_t>(g)] == 0 && !isPistol(g) ? 0.50f : 0.25f)) o = std::max(o - dt / (swapping ? 0.66f * swapTime : 0.32f), 0.0f);
        float& h = b.hold[static_cast<size_t>(g)];
        const float share = dt / (0.5f * swapTime);
        h = g == held && (othersOut > 0.4f || o < 0.5f) ? std::min(h + share, 1.0f) : g == held ? h : std::max(h - (othersOut > 0.4f ? share : 0.0f), 0.0f);
    }
    const float away = smooth(b.out[hand0]);
    // Arrives with a little weight.
    b.settle.to(between * 0.10f, 20.0f, 0.45f, dt);
    const bool reloading = p.reload < 1.0f;
    const bool changing = p.change < 1.0f;
    const PartSwap swap = changing ? partSwap(p.change) : PartSwap{};
    const float reloadTilt = fresh && !changing ? handling : reloading ? bump(p.reload, 0.0f, 0.12f, 0.86f, 1.0f) : changing ? 0.6f * bump(p.change, 0.0f, 0.10f, 0.90f, 1.0f) : 0.0f;

    // The gun follows the view a moment late and rides on the walk, much less when it is up and aimed.
    const float free = 1.0f - 0.88f * stiff;
    b.lagYaw.to(-0.028f * turning, 15.0f, 0.6f, dt);
    b.lagPitch.to(-0.020f * tilting, 15.0f, 0.6f, dt);
    const quat aimTurn = facing(p.gun.direction, math::kUp);
    Frame ready;
    ready.turn = aimTurn * ry(free * (b.lagYaw.at + 0.05f * swing)) * rx(free * (b.lagPitch.at - 0.025f * std::cos(2.0f * cycle - 1.4f) * effort) - b.settle.at) *
                 rz(free * (0.05f * shift + 0.5f * b.lagYaw.at));
    ready.at = p.gun.grip + aimTurn * vec3(free * (-0.018f * shift + 0.10f * b.lagYaw.at), free * (0.020f * effort * std::cos(2.0f * cycle - 1.4f) + 0.004f * breath) - 0.35f * std::abs(b.settle.at), free * 0.25f * b.push.at);
    if (fluid) ready.at.y += free * b.lift.at + b.below;
    Frame aimReady = ready;
    Frame carrier;
    if (fluid) {
        const vec3 seen = glm::inverse(lookTurn) * (chest.at - p.feet);
        if (starting) {
            for (int i = 0; i < 3; ++i) b.usual[static_cast<size_t>(i)].put(seen[i]), b.ride[static_cast<size_t>(i)].put(0.0f);
            b.carrier = {chest.at - p.feet, chest.turn};
        }
        for (int i = 0; i < 3; ++i) {
            const size_t k = static_cast<size_t>(i);
            const float off = seen[i] - b.usual[k].to(seen[i], 5.0f, 1.0f, dt);
            b.ride[k].to(0.55f * off / (1.0f + std::abs(off) / 0.03f) * (1.0f - loose), 15.0f, 0.7f, dt);
        }
        b.carrier.at = math::damp(b.carrier.at, chest.at - p.feet, 30.0f, dt);
        b.carrier.turn = glm::normalize(glm::slerp(b.carrier.turn, chest.turn, 1.0f - std::exp(-26.0f * dt)));
        carrier = Frame::mix({b.carrier.at + p.feet, b.carrier.turn}, chest, math::saturate(close + b.climb + b.swim + b.down + 0.6f * b.slide)); // held close when it gets rough
        // Every shot is one push, no two the same.
        if (p.sinceShot < 0.1f && p.sinceShot < b.sinceShot - 1e-4f && !starting) {
            uint32_t n = ++b.shots * 2654435761u;
            const auto chance = [&] { n ^= n >> 15, n *= 2246822519u, n ^= n >> 13; return static_cast<float>(n & 0xffffu) / 32767.5f - 1.0f; }; // -1..1
            const Push& r = kPush[static_cast<size_t>(held)];
            b.kickBack.speed += 57.0f * r.back * (1.0f + 0.20f * chance());
            b.kickUp.speed += 42.0f * r.up * (1.0f + 0.25f * chance());
            b.kickYaw.speed += 42.0f * r.yaw * (0.3f * p.side + chance());
            b.kickRoll.speed += 42.0f * r.roll * (0.4f * p.side + 0.8f * chance());
        }
        b.kickBack.to(0.0f, 30.0f, 0.62f, dt);
        b.kickUp.to(0.0f, 22.0f, 0.55f, dt);
        b.kickYaw.to(0.0f, 22.0f, 0.5f, dt);
        b.kickRoll.to(0.0f, 20.0f, 0.5f, dt);
    }
    b.sinceShot = p.sinceShot;
    // Not about to shoot: lower, across the body, carried by the shoulders.
    const Frame easy{chest.point({0.15f * p.side, -0.15f + (fluid ? b.lift.at : 0.0f) + 0.016f * effort * std::cos(2.0f * cycle - 1.6f), -0.13f + 0.02f * swing}),
                     chest.turn * ry(0.42f * p.side) * rx(-0.34f - 0.06f * b.settle.at) * rz(0.05f * shift)};
    ready = Frame::mix(ready, easy, 0.92f * loose * (fluid ? math::saturate(1.0f - std::max({b.slide, b.climb, b.swim, b.down})) : ground) * (1.0f - b.sprint)); // a jump alone doesn't raise it
    // Sprinting: across the chest, muzzle down to the off side.
    const float pump = std::sin(cycle);
    const Frame lowered{chest.point({0.13f * p.side + 0.035f * pump, -0.11f + 0.022f * std::cos(2.0f * cycle - 1.6f), -0.16f + 0.03f * std::cos(cycle)}),
                        chest.turn * ry(0.95f * p.side + 0.09f * pump) * rx(-0.55f + 0.05f * std::cos(2.0f * cycle - 1.6f)) * rz(0.07f * pump)};
    const Frame tilted{ready.at - math::kUp * 0.035f + yawForward(p.yaw) * 0.02f, ready.turn * rx(0.22f) * rz(-0.55f * p.side)};
    Frame inHands = Frame::mix(ready, tilted, reloadTilt);
    if (fresh) {
        const vec3 s = gunShift, r = gunTurn;
        inHands = {ready.at + ready.turn * vec3(s.x * p.side, s.y, s.z), glm::normalize(ready.turn * rx(r.x) * ry(r.y * p.side) * rz(-r.z * p.side))};
    }
    inHands = Frame::mix(inHands, lowered, smooth(b.sprint) * (1.0f - reloadTilt));
    vec3 longOnly(0.0f); // for the two that reach back to the shoulder
    if (b.body != kNullEntity) {
        // Halfway from one shoulder to the other: held out in front, or the butt goes through the neck.
        const float across = 1.0f - p.side * p.side;
        longOnly = (p.gun.direction * 0.17f - math::kUp * 0.05f) * (across * (1.0f - loose)) + chest.turn * vec3(0.0f, 0.0f, -0.10f) * (across * loose);
        // Sitting back in a slide the shoulder is lower than the line of the shot.
        longOnly -= math::kUp * (0.15f * b.slide);
        longOnly *= 1.0f - close;
    }
    // Rolling: along the side, clear of the knees.
    Frame tucked{chest.point({0.33f * p.side, -0.10f, -0.08f}), chest.turn * ry(-0.05f * p.side) * rx(-0.45f)};
    if (fluid) tucked = {chest.point({0.13f * p.side, 0.06f, -0.22f}), chest.turn * ry(1.40f * p.side) * rx(-0.85f)}; // flat before the chest, the muzzle down past the other hip
    inHands = Frame::mix(inHands, b.body != kNullEntity ? Frame::mix(lowered, tucked, smooth(2.0f * close - 1.0f)) : lowered, close);
    // Kick: straight back, muzzle a touch up.
    if (!fluid) {
        inHands.at -= p.gun.direction * (0.05f * p.kick);
        inHands.turn = inHands.turn * rx(0.035f * p.kick);
    }
    // Standing about, every now and then: up a little, and the front hand takes it anew.
    const float idle = fluid ? std::fmod(b.clock, 6.7f) : 0.0f, grips = b.still * loose * bump(idle, 4.2f, 4.55f, 4.65f, 5.2f), regrip = b.still * loose * bump(idle, 4.3f, 4.5f, 4.6f, 4.9f);
    const auto holdOf = [&](int g) { // the fluid way: where this gun is when the hands have it
        const size_t i = static_cast<size_t>(g);
        const vec3 mirror(p.side, 1.0f, 1.0f);
        const auto turned = [&](const vec3& t) { return ry(t.x * p.side) * rx(t.y) * rz(t.z * p.side); };
        // Aimed: on the line of the shot. The body carries it, so it goes with the body a little, and a little late.
        Frame aimed = aimReady;
        aimed.at += lookTurn * vec3(b.ride[0].at, b.ride[1].at, b.ride[2].at);
        aimed.turn = aimed.turn * ry(0.30f * b.ride[0].at) * rx(0.45f * b.ride[1].at + 0.0022f * breath);
        if (!isPistol(g)) aimed.at += longOnly - (b.shapesOf ? 0.055f : 0.0f) * (aimed.turn * math::kUp); // down into the shoulder, not over it
        else aimed.at += p.gun.direction * (g == kSprat ? 0.12f : 0.27f); // at the end of the arms, not before the chest
        const size_t like = static_cast<size_t>(gunLike(g));
        Carry rest = kEasy[like];
        if (g == kWindlass || g == kDonkey) rest.at.z += 0.015f; // the hand is further out on these
        Carry quick = b.body == kNullEntity ? kEasy[like] : kRunning[like]; // the arms of the boxes don't reach across
        Carry past = quick; // on its way into a roll and out of it
        if (g == kHalyard || g == kKeelson) // the magazine is behind the hand
            quick = {{0.184f, -0.217f, -0.187f}, {1.00f, 0.51f, 0.36f}}, past = {{0.219f, -0.157f, -0.192f}, {1.23f, -0.10f, 0.61f}};
        if (b.shapesOf) { // low down the thighs are where it hung
            const float low = p.crouch * ground;
            if (isPistol(g)) rest.at += vec3(0.0f, 0.05f, -0.02f) * low, rest.turn += vec3(0.0f, 0.16f, 0.0f) * low;
            else rest.at += vec3(0.0f, 0.026f, -0.028f) * low, rest.turn += vec3(-0.26f, 0.0f, 0.0f) * low;
        }
        // The shoulders carry it: it swings with them, a little after them, and drops into every step.
        const float late = effort * std::cos(cycle - 0.9f), fall = effort * std::cos(2.0f * cycle - 2.3f);
        Frame low{carrier.point(rest.at * mirror + vec3(0.024f * late, b.lift.at + 0.020f * fall + 0.005f * breath + 0.016f * grips, 0.018f * late * p.side - 0.012f * grips)),
                        carrier.turn * turned(rest.turn + vec3(0.085f * late * p.side, 0.055f * fall + 0.20f * b.air + 1.1f * b.lift.at - 0.06f * b.settle.at + 0.020f * breath + 0.05f * grips, 0.075f * late * p.side + 0.06f * grips))};
        const float across = 1.0f - p.side * p.side; // on its way to the other shoulder: up and out before the chest
        low.at += carrier.turn * vec3(0.0f, 0.05f * across, -0.10f * across), low.turn = low.turn * rx(0.30f * across);
        const vec3 closer(0.0f, 0.0f, longReach(g)); // a gun with its front hand far out hangs further back
        low.at += low.turn * closer;
        aimed.at += aimed.turn * (0.20f * closer);
        // With the bulky Vest75 the rear magazine must travel directly between low carry and sprint.
        // A second sprint fade here would steer it through the aiming pose on braking.
        Frame f = Frame::mix(aimed, low, loose * math::saturate(1.0f - std::max({b.climb, b.swim, b.down})) * (g == kHalyard && p.vestMost >= 60.0f ? 1.0f : 1.0f - b.sprint));
        // Sliding: low against the front, along the leg that is ahead.
        if (b.slide > 0.0f) f = Frame::mix(f, {chest.point(vec3(0.20f, -0.14f, -0.15f) * mirror), lookTurn * turned({0.16f, -0.02f + 0.025f * shaken, -0.15f})}, loose * b.slide);
        if (fresh) {
            const vec3 s = gunShift, r = gunTurn;
            // Brought in to the chest to be worked on. It is never quite still there.
            const float drift = std::sin(1.9f * b.clock) + 0.6f * std::sin(3.1f * b.clock + 1.0f), other = std::sin(2.3f * b.clock + 2.0f) + 0.5f * std::sin(4.3f * b.clock);
            f = Frame::mix(f, {carrier.point(works.at * mirror + vec3(0.003f * other, 0.004f * drift + 0.012f * fall, 0.012f * late * p.side)),
                               carrier.turn * turned(works.turn + vec3(0.010f * drift + 0.05f * late * p.side, 0.012f * other + 0.03f * fall, 0.014f * drift))}, handling);
            f = {f.at + f.turn * vec3(s.x * p.side, s.y, s.z), glm::normalize(f.turn * rx(r.x) * ry(r.y * p.side) * rz(-r.z * p.side))};
            if (changing) f = Frame::mix(f, {f.at - math::kUp * 0.035f + yawForward(p.yaw) * 0.02f, f.turn * rx(0.22f) * rz(-0.55f * p.side)}, reloadTilt);
        } else f = Frame::mix(f, {f.at - math::kUp * 0.035f + yawForward(p.yaw) * 0.02f, f.turn * rx(0.22f) * rz(-0.55f * p.side)}, reloadTilt);
        // Sprinting it swings across the chest with the arms, a moment after the shoulders.
        const float arms = std::sin(cycle - 0.5f), beat = std::cos(2.0f * cycle - 2.3f);
        const float pumped = std::cos(cycle - 0.5f); // 1: the left foot and the right arm are ahead
        // A pistol goes with the arm that has it, which drives a little less than the other; its muzzle ahead and down.
        Frame inFist;
        if (fluid && isPistol(g)) {
            const RunningArm arm = runningArm(p.side < 0.0f ? -1.0f : 1.0f, 0.55f * effort * pumped * p.side, b.sprint, 1.52f);
            inFist.turn = carrier.turn * turned(vec3(0.10f, arm.fore - 0.5f * math::kPi - 0.22f, 0.06f));
            inFist.at = carrier.point(arm.hand) - inFist.turn * b.shapes[i].grip;
        }
        const auto swung = [&](const Carry& by) {
            Frame run = isPistol(g) ? fluid ? inFist
                                            : Frame{carrier.point(by.at * mirror + vec3(-0.05f * pumped, 0.05f * pumped * p.side + 0.02f * beat, -0.13f * pumped * p.side)),
                                                    carrier.turn * turned(by.turn + vec3(0.10f * pumped, 0.35f * pumped * p.side, 0.0f))}
                                           : Frame{carrier.point(by.at * mirror + vec3(0.050f * pumped, 0.026f * beat + 0.020f * arms, 0.030f * pumped * p.side)),
                                                   carrier.turn * turned(by.turn + vec3(0.13f * pumped * p.side, 0.09f * beat + 0.08f * arms * p.side, 0.10f * arms * p.side))};
            run.at += run.turn * closer;
            return run;
        };
        const Frame run = swung(quick);
        f = Frame::mix(f, run, smooth(std::max(b.sprint, fluid ? b.climb * (1.0f - p.aim) : 0.0f)) * (1.0f - reloadTilt)); // held close on the way over something, too
        f = close > 0.0f ? Frame::mix(f, Frame::mix(swung(past), tucked, close), close) : f;
        if (brace > 0.0f) { // lift the muzzle clear of the knee without letting go of either grip
            const vec3 pivot = f.point(b.shapes[i].grip);
            f.turn = glm::angleAxis(0.22f * brace, lookR) * f.turn;
            f.at = pivot + math::kUp * (0.09f * brace) - f.turn * b.shapes[i].grip;
        }
        // The shot pushes it back into the shoulder; it turns about the hand that holds it there.
        const vec3 about = b.shapes[i].grip;
        const vec3 grip = f.point(about) + f.turn * vec3(0.0f, 0.0f, b.kickBack.at);
        f.turn = glm::normalize(f.turn * ry(b.kickYaw.at) * rx(b.kickUp.at) * rz(b.kickRoll.at));
        f.at = grip - f.turn * about;
        return f;
    };

    // Two places on the back, one on each hip. A gun goes to its usual one, or beside it when that is taken.
    std::array<Frame, 4> places{{
        {chest.point({-0.13f, 0.16f, 0.325f}), chest.turn * rz(0.42f) * rx(-0.5f * math::kPi) * rz(0.5f * math::kPi)},
        {chest.point({0.15f, 0.10f, 0.345f}), chest.turn * rz(-0.42f) * rx(-0.5f * math::kPi) * rz(0.5f * math::kPi)},
        {pelvis.point({0.20f, 0.16f, 0.02f}), pelvis.turn * rx(-0.5f * math::kPi + 0.15f)},
        {pelvis.point({-0.20f, 0.16f, 0.02f}), pelvis.turn * rx(-0.5f * math::kPi + 0.15f)},
    }};
    if (b.models[0].root != kNullEntity) // longer than the boxes: lower, or the butt stands beside the head
        for (const size_t back : {0u, 1u}) places[back].at = places[back].point({0.0f, 0.0f, -0.13f});
    if (b.body != kNullEntity) places[2].at = pelvis.point({0.20f, 0.17f, 0.11f}), places[3].at = pelvis.point({-0.20f, 0.17f, 0.11f}); // behind the pouch on the thigh
    const bool straps = fluid && b.body != kNullEntity;
    if (straps) // a holster goes with the thigh a little, and with all of it in a slide, or it would scrape along the ground
        for (const size_t hip : {2u, 3u})
            places[hip].turn = glm::slerp(pelvis.turn, j[hip == 2 ? kThighR : kThighL].turn, 0.20f + 0.45f * b.slide) * rx(-0.5f * math::kPi + 0.15f);
    std::array<Frame, kWeaponCount> carried;
    std::array<bool, 4> taken{};
    std::array<bool, 2> holsters{};
    std::array<int, kWeaponCount> inHolster{}; // 1 the right one, 2 the left, 0 none
    std::array<float, kWeaponCount> ofHip{}; // 1 the right one, -1 the left
    for (int g = 0; g < kWeaponCount; ++g) {
        const size_t i = static_cast<size_t>(g);
        if (!p.has[i] && g != held && b.out[i] >= 1.0f) continue; // you don't have it
        size_t place = static_cast<size_t>(gunLike(g)); // rifle, shotgun, pistol
        if (taken[place]) place ^= 1u;
        taken[place] = true;
        carried[i] = places[place];
        ofHip[i] = place == 3 ? -1.0f : 1.0f;
        // The Sprat is too thick for the holster: it hangs from the belt.
        if (place >= 2 && p.has[i]) holsters[place - 2] = g != kSprat, inHolster[i] = g != kSprat ? static_cast<int>(place) - 1 : 0, j[place == 2 ? kHolsterR : kHolsterL] = {places[place].point(b.models[i].origin), places[place].turn};
    }
    std::array<float, kWeaponCount> round{}; // metres further back the way of a gun goes, round behind the pack to the other side
    if (straps) {
        // Strapped flat across the pack, muzzle down to the right. A second one goes to the left side of the pack, away
        // from the camera at the right shoulder, and the first stands up straight to make room; neither changes its place.
        const auto otherOf = [&](int g) { // the other long gun you have; there is never a third
            for (int o = 0; o < kWeaponCount; ++o)
                if (o != g && !isPistol(o) && p.has[static_cast<size_t>(o)]) return o;
            return -1;
        };
        const auto strapped = [&](int o) { return o >= 0 && o != held; };
        for (int g = 0; g < kWeaponCount; ++g) {
            if (isPistol(g)) continue;
            const size_t i = static_cast<size_t>(g);
            const int other = otherOf(g);
            if (starting) b.slot[i] = strapped(other) && other < g ? 1 : 0;
            else if (b.outBefore[i] <= 0.0f && b.out[i] > 0.0f) b.slot[i] = strapped(other) ? 1 - b.slot[static_cast<size_t>(other)] : 0;
            // Two that were changed in a hurry are after the same place: the one that has further to go takes the other.
            else if (other >= 0 && g != held && other != held && b.slot[i] == b.slot[static_cast<size_t>(other)] && b.out[i] < b.out[static_cast<size_t>(other)]) b.slot[i] = 1 - b.slot[i];
            if (starting || b.out[i] <= 0.0f) b.slotEased[i].put(static_cast<float>(b.slot[i]));
            b.slotEased[i].to(static_cast<float>(b.slot[i]), 14.0f, 1.0f, dt);
            b.outBefore[i] = b.out[i];
        }
        float two = 0.0f; // both are there
        for (int g = 0; g < kWeaponCount; ++g)
            if (const int o = isPistol(g) ? -1 : otherOf(g); o > g && p.has[static_cast<size_t>(g)] && b.slot[static_cast<size_t>(g)] != b.slot[static_cast<size_t>(o)])
                two = std::min(b.out[static_cast<size_t>(g)], b.out[static_cast<size_t>(o)]) * (1.0f - smooth(b.bandage));
        if (starting) b.both.put(two);
        const float both = math::saturate(b.both.to(two, 12.0f, 1.0f, dt));
        const vec3 lag = glm::inverse(chest.turn) * (carrier.at - chest.at);
        b.sling.to(math::clamp(2.2f * lag.y, -0.10f, 0.10f), 13.0f, 0.35f, dt);
        b.slingAside.to(math::clamp(2.2f * lag.x, -0.08f, 0.08f), 13.0f, 0.35f, dt);
        // Low down there is no room for the muzzle: it swings across, in its sling.
        const float low = b.slide * (1.0f - close), slant = math::lerp(0.30f + 0.15f * p.crouch * ground, 0.45f, low) * (1.0f - both) + 0.06f * both + b.slingAside.at;
        const float back = 0.05f + (0.30f * p.crouch * ground + 0.60f * b.slide) + b.sling.at; // the one at the side, and both when there are two
        const Frame pack{chest.point({0.0f, 0.0f, 0.12f}), chest.turn * b.life.pack}; // they go with it
        // kOnPack is for the standard pack. On a flatter one, or on the bare back, a gun lies nearer.
        float reach = kStandardReach;
        if (b.flesh.shape()) {
            reach = b.flesh.shape()->bounds.max.z;
            for (int n = 0; n < Impl::kWears; ++n)
                if (n < Impl::QuietBoots && Impl::wears(p, n) && b.gear[static_cast<size_t>(n)].shape()) reach = std::max(reach, b.gear[static_cast<size_t>(n)].shape()->bounds.max.z);
        }
        if (starting) b.nearer.put(kStandardReach - reach);
        const float nearer = b.nearer.to(kStandardReach - reach, 12.0f, 1.0f, dt);
        for (int g = 0; g < kWeaponCount; ++g) {
            if (isPistol(g)) continue;
            const size_t i = static_cast<size_t>(g);
            // One that comes while the other is just leaving the same place waits further out.
            const int o = otherOf(g);
            const float aside = o >= 0 && g != held ? 0.17f * smooth(b.outEased[static_cast<size_t>(o)].at) * math::saturate(1.0f - std::abs(b.slotEased[i].at - b.slotEased[static_cast<size_t>(o)].at)) : 0.0f;
            const float moved = math::saturate(b.slotEased[i].at); // 0: across the back, 1: at the side
            if (moved < 0.999f) {
                const vec3 barrel(std::sin(slant), -std::cos(slant), 0.0f), middle(-0.035f, -0.29f - 0.10f * p.aim * (1.0f - b.slide) + 0.20f * low + 0.02f * both * b.slide, kOnPack[i] - nearer - 0.12f + aside + (0.10f - 0.08f * low * (1.0f - both)) * std::max(b.sling.at, 0.0f));
                const float tilt = 0.7f * both * (back - 0.05f); // about its upper end, or that goes into the pack
                const quat turn = rx(-tilt) * facing(barrel, {std::cos(slant), std::sin(slant), 0.0f});
                carried[i] = {pack.point(middle + vec3(0.0f, 0.0f, 0.44f * std::max(tilt, 0.0f)) + turn * vec3(0.0f, 0.03f, 0.46f)), pack.turn * turn};
                // Rolling: round to the side that stays off the ground, along the bent back, or the figure would stand on its ends.
                carried[i] = Frame::mix(carried[i], {chest.point({(both > 0.5f ? 1.0f : -1.0f) * 0.38f, 0.12f, 0.10f}), chest.turn * rx(-0.5f * math::kPi + 0.37f)}, close);
                carried[i].at += chest.turn * vec3(both > 0.5f ? 0.10f : -0.10f, 0.0f, 0.05f) * std::sin(math::kPi * close);
                round[i] = 0.42f;
            }
            if (moved > 0.001f) {
                const Frame across = carried[i];
                const float under = b.slide * (b.first ? 1.0f : 0.0f) * (1.0f - close); // in a slide on that side it would drag along the ground
                carried[i] = {pack.point({-0.232f - aside - 0.024f * under, 0.03f + 0.15f * under, 0.055f}), pack.turn * rz(0.03f + b.slingAside.at * (1.0f - under)) * rx(-0.5f * math::kPi - back - 0.30f * under)};
                // Rolling: drawn up along the bent back, or the figure would stand on its ends.
                carried[i] = Frame::mix(carried[i], {chest.point({-0.38f, 0.12f, 0.10f}), chest.turn * rx(-0.5f * math::kPi + 0.37f)}, close);
                round[i] = math::lerp(0.42f, 0.10f + 0.55f * math::saturate(0.5f + 0.5f * p.side), moved);
                if (moved < 0.999f) carried[i] = Frame::mix(across, carried[i], moved), carried[i].at += pack.turn * vec3(-0.10f, 0.0f, 0.10f) * std::sin(math::kPi * moved); // round the corner of the pack
            }
        }
        // While a bandage is put on it only hangs down the right side in its sling: the left arm must be seen.
        if (!isPistol(held)) {
            const size_t i = hand0;
            const Frame hung{chest.point({0.325f, -0.06f, 0.08f}), chest.turn * rz(0.05f + b.slingAside.at) * rx(-0.5f * math::kPi - 0.10f - b.sling.at)};
            carried[i] = Frame::mix(carried[i], hung, smooth(b.bandage));
            round[i] = math::lerp(round[i], 0.12f, smooth(b.bandage));
        }
    }
    // The line gun: on the pack, flat, its mouth down; in the hands it is held like the long guns.
    // First the hand reaches for it, then it comes along. One that goes round on the right goes first.
    const bool sameWay = !isPistol(held) && b.slot[hand0] == 0;
    const float gone = std::min(othersOut, b.out[hand0]);
    const float toolStops = gone > (sameWay ? 0.75f : 0.30f) ? 0.0f : !sameWay && gone > 0.08f ? kToolMoves : 1.0f;
    if (starting) b.toolAway = p.tool ? 0.0f : 1.0f;
    else if (p.tool && p.alive) b.toolAway = std::max(b.toolAway - dt / 0.40f, std::min(b.toolAway, toolStops));
    else b.toolAway = std::min(b.toolAway + dt / 0.42f, 1.0f);
    if (starting) b.toolEased.put(math::saturate(b.toolAway / kToolMoves));
    const float toolTo = b.toolEased.to(math::saturate(b.toolAway / kToolMoves), 48.0f, 1.0f, dt), toolGoes = 0.6f * toolTo + 0.4f * smooth(toolTo); // 1: on the pack
    const float toolHeld = smooth((1.0f - b.toolAway) / (1.0f - kToolMoves)); // the hand is on its grip
    if (starting) b.toolFrees.put(1.0f - toolHeld);
    b.toolFrees.to(b.toolAway < 0.70f ? 0.0f : 1.0f, b.toolAway < 0.70f ? 40.0f : 15.0f, 1.0f, dt);
    if (p.toolOut && !b.toolShot && !starting) b.kickBack.speed += 2.6f, b.kickUp.speed += 2.4f, b.kickRoll.speed += 0.9f; // a push of air
    b.toolShot = p.toolOut;
    // Down past the hip and round to the back, or from there up: a curve, never through the body.
    const Frame passing{chest.point({0.36f * p.side, -0.20f, -0.10f}), chest.turn * ry(0.25f * p.side) * rx(-1.25f) * rz(0.4f * p.side)};
    float leftTakes = 0.0f; // the left hand carries this one between the hands and the left side
    int leftHas = held;
    for (int g = 0; g < kWeaponCount; ++g) {
        const size_t i = static_cast<size_t>(g);
        Frame& at = j[static_cast<size_t>(kGun0 + g)];
        at = inHands;
        if (starting) b.outEased[i].put(b.out[i]);
        const float t = smooth(fluid ? b.outEased[i].to(b.out[i], 48.0f, 1.0f, dt) : b.out[i]); // a gun has weight: it doesn't turn round at once
        if (!p.has[i] && g != held && b.out[i] >= 1.0f) continue; // you don't have it
        Frame ahead = fluid ? holdOf(g) : inHands;
        if (!isPistol(g) && !fluid) ahead.at += longOnly;
        // Alter the held target before holstering, collision and the hand solves.
        if (g == held) {
            if (adjust.gunRight != 0.0f || adjust.gunUp != 0.0f || adjust.gunForward != 0.0f)
                ahead.at += chest.turn * (0.01f * vec3(adjust.gunRight, adjust.gunUp, -adjust.gunForward));
            if (adjust.gunPitch != 0.0f || adjust.gunYaw != 0.0f || adjust.gunRoll != 0.0f)
                ahead.turn = glm::normalize(ahead.turn * ry(math::radians(adjust.gunYaw)) * rx(math::radians(adjust.gunPitch)) * rz(math::radians(adjust.gunRoll)));
        }
        Frame by{passing.at + chest.turn * vec3(0.0f, 0.0f, round[i]), passing.turn};
        if (solid && isPistol(g)) { // outside of the hip on its own side, before the belly to the other
            const float same = 0.5f + 0.5f * ofHip[i] * p.side;
            by = Frame::mix({pelvis.point({-0.06f * p.side, 0.16f, -0.34f}), pelvis.turn * ry(0.9f * p.side) * rx(-0.9f)}, {pelvis.point({0.36f * p.side, 0.24f, -0.06f}), pelvis.turn * rx(-0.95f)}, same);
        }
        if (solid && !isPistol(g)) { // out past the arm, then round behind the pack; one that is worn on the left goes there on the left, in the left hand
            const float way = b.slot[i] == 0 ? p.side : -1.0f;
            const quat down = chest.turn * ry(0.17f * way) * rx(-1.21f) * rz(0.65f * way);
            const bool r = b.slot[i] == 0;
            const Frame beside{chest.point(r ? vec3(0.42f * way, 0.02f, -0.10f) : vec3(0.44f * way, -0.18f, -0.10f)), down};
            const Frame behind{chest.point(r ? vec3(0.22f * p.side, 0.08f, 0.50f) : vec3(-0.34f, 0.04f, 0.16f)), glm::slerp(down, glm::dot(down, carried[i].turn) < 0.0f ? -carried[i].turn : carried[i].turn, 0.6f)};
            const Frame a = Frame::mix(ahead, beside, t), m = Frame::mix(beside, behind, t), c = Frame::mix(behind, carried[i], t);
            const float hung = g == held ? smooth(b.bandage) : 0.0f; // for a bandage it only goes down the right side
            at = Frame::mix(Frame::mix(Frame::mix(a, m, t), Frame::mix(m, c, t), t), Frame::mix(Frame::mix(ahead, by, t), Frame::mix(by, carried[i], t), t), hung);
            if (b.slot[i] == 1 && p.side > 0.0f)
                if (const float has = bump(t, 0.02f, 0.18f, 0.72f, 0.95f) * p.side * (1.0f - hung); has > leftTakes) leftTakes = has, leftHas = g;
        } else at = Frame::mix(Frame::mix(ahead, by, t), Frame::mix(by, carried[i], t), t);
    }
    Frame tool; // the line gun, in the space of its file
    {
        const vec3 origin = b.models[kScupper].root != kNullEntity ? b.models[kScupper].origin : b.shapes[kScupper].grip - gunGrasps(kScupper).grip.at;
        // On the right side of the pack, its mouth down: across the pack and on the left there are the long guns.
        const Frame pack{chest.point({0.0f, 0.0f, 0.12f}), chest.turn * b.life.pack};
        const float bent = 0.05f + (0.30f * p.crouch * ground + 0.60f * b.slide) + b.sling.at;
        Frame onPack{chest.point({0.0f, -0.235f, 0.330f}), chest.turn * rz(0.10f) * rx(-0.5f * math::kPi) * rz(-0.5f * math::kPi)};
        const float raised = std::max(smooth(b.hang), b.climb); // the shoulders come up beside it
        if (solid) onPack = {pack.point({0.245f, -0.42f - 0.12f * raised, 0.06f + 0.13f * raised}), pack.turn * rz(-0.03f + b.slingAside.at) * rx(-0.5f * math::kPi - bent)};
        Frame ahead = fluid ? holdOf(kScupper) : inHands;
        ahead.at = ahead.point(origin);
        const float shakes = b.haul * (0.0035f * std::sin(b.clock * 71.0f) + 0.0025f * std::sin(b.clock * 43.0f + 1.0f));
        ahead.at += ahead.turn * vec3(shakes + kToolOut * p.side, 0.6f * shakes, -0.012f * b.haul); // the winch draws it off the shoulder
        ahead.turn = ahead.turn * rx(-0.03f * b.haul + 1.5f * shakes);
        const Frame by{passing.at + chest.turn * vec3(0.0f, 0.0f, 0.34f), passing.turn};
        const float t = toolGoes;
        if (solid) { // out past the arm; to the left hand round behind the pack
            const float right = 0.5f + 0.5f * p.side;
            const quat down = chest.turn * ry(0.17f * p.side) * rx(-1.21f) * rz(0.35f * p.side);
            const Frame beside{chest.point({kToolBesideX * p.side, -0.38f, kToolBesideZ}), down};
            const Frame behind{chest.point(math::lerp(vec3(-0.20f, -0.34f, 0.50f), vec3(0.42f, -0.38f, 0.16f), right)), glm::slerp(down, glm::dot(down, onPack.turn) < 0.0f ? -onPack.turn : onPack.turn, 0.6f)};
            const Frame a = Frame::mix(ahead, beside, t), m = Frame::mix(beside, behind, t), c = Frame::mix(behind, onPack, t);
            tool = Frame::mix(Frame::mix(a, m, t), Frame::mix(m, c, t), t);
        } else tool = Frame::mix(Frame::mix(ahead, by, t), Frame::mix(by, onPack, t), t);
    }
    // Close to the ground the long guns on the back swing out behind, they don't go into it.
    if (fluid && !rolling && b.swim < 0.5f)
        for (int g = 0; g < kWeaponCount; ++g) {
            if (isPistol(g) || !p.has[static_cast<size_t>(g)]) continue;
            Frame& f = j[static_cast<size_t>(kGun0 + g)];
            const vec3 along = f.turn * vec3(0, 0, -1), right = yawRight(hipsYaw), behind = -yawForward(hipsYaw);
            const float across = glm::dot(along, right), flatOut = std::sqrt(std::max(1.0f - across * across, 1e-4f)), high = f.at.y - p.feet.y - 0.09f;
            const float hangs = std::atan2(glm::dot(along, behind), -along.y), least = std::acos(math::clamp(high / b.shapes[static_cast<size_t>(g)].muzzle / flatOut, 0.0f, 1.0f)); // radians from straight down to the back
            const float worn = smooth(b.out[static_cast<size_t>(g)]) * (1.0f - b.roll) * smooth(1.0f + hangs / std::max(least, 0.1f)); // not on its way to the hands
            Spring& out = b.swungOut[static_cast<size_t>(g)];
            const float turn = worn * std::max(least - hangs, 0.0f);
            if (starting) out.put(turn);
            f.turn = glm::angleAxis(-std::max(out.to(turn, 20.0f, 1.0f, dt), 0.0f), right) * f.turn;
        }

    // In a roll the ground pushes up whichever end comes down on it; the gun turns about its other end.
    const auto offTheGround = [&](int g) {
        Frame& f = j[static_cast<size_t>(kGun0 + g)];
        const vec3 up = b.floor * math::kUp;
        const float ahead = b.shapes[static_cast<size_t>(g)].muzzle, behind = isPistol(g) ? 0.05f : 0.32f;
        const std::array<vec3, 2> ends{f.point({0.0f, 0.0f, -ahead}), f.point({0.0f, 0.0f, behind})};
        const auto raised = [&](const vec3& end) { // softly
            const float in = 0.075f - glm::dot(end - p.feet, up);
            return end + up * (smooth(6.0f * tuck) * 0.5f * (in + std::sqrt(in * in + 0.0009f)));
        };
        const vec3 a = raised(ends[0]), z = raised(ends[1]);
        f = {math::lerp(z, a, behind / (ahead + behind)), glm::normalize(glm::rotation(glm::normalize(ends[0] - ends[1]), glm::normalize(a - z)) * f.turn)};
    };
    if (fluid && tuck > 0.0f)
        for (int g = 0; g < kWeaponCount; ++g)
            if (g != held && p.has[static_cast<size_t>(g)]) offTheGround(g);

    // The hand on the trigger is the one on the shoulder's side; they trade places in a swap.
    const float left = math::saturate(0.5f - 0.5f * p.side);

    // --- Solid to each other ---
    // The guns that are carried make room for the body, the one in the hands for both; on the line of a shot it
    // only goes ahead or back, and the head and the arms make room for it.
    std::array<bool, Impl::kWears> wearing{};
    std::vector<Obstacle> gunsNow; // for the arms
    if (solid) {
        for (size_t n = 0; n < wearing.size(); ++n) wearing[n] = b.worn[n] != kNullEntity && b.gear[n].shape() && Impl::wears(p, static_cast<int>(n));
        // The arms are where they were a moment ago, seen from the chest.
        if (!starting) {
            const Frame& was = b.drawn[kChestJ];
            const quat turn = glm::normalize(chest.turn * glm::inverse(was.turn));
            for (const Joint k : {kArmL, kArmR, kForeL, kForeR, kHandL, kHandR}) j[k] = {chest.at + turn * (b.drawn[k].at - was.at), glm::normalize(turn * b.drawn[k].turn)};
        }
        b.stand(j, wearing);
        std::vector<Obstacle> body{{&b.flesh, b.bonesOfLimbs({Impl::Torso}), 0.001f}, {&b.flesh, b.bonesOfLimbs({Impl::Skull, Impl::Legs}), 0.004f}};
        for (size_t n = 0; n < wearing.size(); ++n)
            if (wearing[n]) body.push_back({&b.gear[n], {}, 0.002f});
        const auto solidOf = [&](int g) -> Solid& {
            Solid& s = b.gunSolid[static_cast<size_t>(g)];
            if (!s.shape()) s.set(b.shapesOf->guns[static_cast<size_t>(g)]);
            return s;
        };
        const auto withoutMagazine = [&](int g) {
            std::vector<uint8_t> all(b.gunSolid[static_cast<size_t>(g)].shape()->names.size(), 1);
            for (size_t i = 0; i < all.size(); ++i) all[i] = b.gunSolid[static_cast<size_t>(g)].shape()->names[i] != "magazine";
            return all;
        };
        // Where the body has pushed a gun it mostly stays: the next step would push it there again. Only when something
        // else begins does it come back quickly.
        const std::array<float, 7> doing{loose, b.sprint, p.crouch, b.slide + b.roll, handling, b.air, b.stowed};
        float begins = 0.0f;
        for (size_t i = 0; i < doing.size(); ++i) begins += std::abs(doing[i] - b.didBefore[i]) / std::max(dt, 1e-4f);
        b.didBefore = doing;
        b.newDoing = std::max(b.newDoing * std::exp(-5.0f * dt), math::saturate(0.6f * begins));
        // A holster hangs clear of the leg, and the pistol in it goes along.
        std::array<Frame, 2> hangs{};
        const auto putAway = [&](size_t i) { return smooth(math::saturate((b.outEased[i].at - 0.6f) / 0.4f)); };
        for (const size_t hip : {size_t(0), size_t(1)}) {
            if (starting) b.holsterYields[hip] = {};
            Solid& s = b.holsterSolid[hip];
            if (!holsters[hip] || !s.shape()) continue;
            Frame& h = j[hip ? kHolsterL : kHolsterR];
            const mat4 on = glm::translate(mat4(1.0f), h.at) * glm::mat4_cast(h.turn);
            Yield& gives = b.holsterYields[hip];
            const Yield before = gives;
            gives.ease(math::lerp(1.0f, 14.0f, b.newDoing), dt);
            s.moveAll(on);
            yield(s, {}, on, vec3(0.0f), body, {vec3(1.0f, 0.5f, 0.3f), vec3(0.35f), 0.12f, 0.5f}, gives, starting ? 8 : 3);
            if (!starting) {
                if (const float l = glm::length(gives.move - before.move), most = 4.5f * dt; l > most) gives.move = before.move + (gives.move - before.move) * (most / l);
                if (const float l = glm::length(gives.turn - before.turn), most = 11.0f * dt; l > most) gives.turn = before.turn + (gives.turn - before.turn) * (most / l);
            }
            const mat4 to = yielded(on, vec3(0.0f), gives);
            h = hangs[hip] = {vec3(to[3]), glm::normalize(glm::quat_cast(mat3(to)))};
        }
        for (const bool inHandsNow : {false, true})
            for (int g = 0; g < kWeaponCount; ++g) {
                const size_t i = static_cast<size_t>(g);
                if ((g == held) != inHandsNow || !p.has[i] || b.models[i].root == kNullEntity || !solidOf(g).shape()) continue;
                Solid& s = b.gunSolid[i];
                Yield& gives = b.gunYields[i];
                if (starting) gives = {}, b.hungWell = {};
                Frame& f = j[static_cast<size_t>(kGun0) + i];
                if (inHolster[i]) {
                    const Frame& h = hangs[static_cast<size_t>(inHolster[i] - 1)];
                    const Frame home = b.gunFrom(g, glm::translate(mat4(1.0f), h.at) * glm::mat4_cast(h.turn));
                    f = Frame::mix(f, home, putAway(i));
                    carried[i] = home;
                }
                mat4 at = b.ofGun(g, f);
                s.moveAll(at);
                gives.ease(math::lerp(1.0f, 14.0f, std::max(b.newDoing, bump(b.outEased[i].at, 0.0f, 0.1f, 0.9f, 1.0f))), dt);
                const Yield gaveBefore = gives;
                // From one shoulder to the other what gave way at the one does so at the other, the other way round.
                if (inHandsNow) {
                    if (std::abs(p.side) > 0.99f || starting) b.gunAtSide = {gives.move * vec3(p.side, 1.0f, 1.0f), gives.turn * vec3(1.0f, p.side, p.side)};
                    else gives = {b.gunAtSide.move * vec3(p.side, 1.0f, 1.0f), b.gunAtSide.turn * vec3(1.0f, p.side, p.side)};
                }
                const quat fromChest = glm::inverse(f.turn) * chest.turn; // kept as seen from the chest: the gun itself may turn right round
                gives.move = fromChest * gives.move, gives.turn = fromChest * gives.turn;
                Willing willing;
                vec3 about(0.0f);
                std::vector<Obstacle> in = body;
                float line = 0.0f; // 1: it is up, on the line of the shot
                if (inHandsNow) {
                    line = (1.0f - loose) * (1.0f - reloadTilt) * (1.0f - handling) * (1.0f - std::max(tuck, close)) * (1.0f - smooth(math::saturate(4.0f * b.outEased[i].at))) * (1.0f - smooth(b.stowed) * away);
                    const float free = 1.0f - 0.97f * line;
                    willing.move = vec3(free), willing.turn = vec3(0.15f * free);
                    willing.mostMove = math::lerp(0.35f, 0.05f, line), willing.mostTurn = math::lerp(tuck > 0.0f ? 1.2f : 0.35f, 0.02f, line);
                    about = gunGrasps(g).grip.at;
                    if (b.outEased[i].at < 0.25f) in.push_back({&b.flesh, b.bonesOfLimbs({Impl::UpperArms}), 0.0f}); // on its way to the back the arm takes it along
                    for (const Obstacle& o : gunsNow) in.push_back(o);
                    // Low, before legs that come up high: what hangs under it is held clear of them.
                    if (loose > 0.0f && !isPistol(g)) {
                        const float high = smooth(math::saturate(std::max(b.sprint, b.air))) * loose;
                        const float under = math::clamp(-s.shape()->bounds.min.y - 0.12f, 0.0f, 0.12f);
                        const vec3 off = chest.turn * vec3(0.0f, 0.9f, 0.0f) * under * high + chest.turn * vec3(0.0f, 0.10f, -0.05f) * p.crouch * loose;
                        at = glm::translate(mat4(1.0f), off) * at;
                        s.moveAll(at);
                    }
                    // Up: ahead along that line until its butt is before the shoulder.
                    float ahead = 0.0f;
                    if (line > 0.01f) {
                        std::vector<uint8_t> root = b.shoulderBones[left > 0.5f ? 0 : 1];
                        std::vector<Obstacle> behind{{&b.flesh, b.bonesOfLimbs({Impl::Torso}), -0.002f}, {&b.flesh, root, -0.022f}, {&b.flesh, b.bonesOfLimbs({Impl::Skull}), 0.004f}}; // the sight before the face
                        for (size_t n = 0; n < wearing.size(); ++n)
                            if (wearing[n]) behind.push_back({&b.gear[n], {}, -0.002f});
                        const auto free1 = [&](float by) {
                            Yield none;
                            const mat4 there = at * glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, -by));
                            s.moveAll(there);
                            return yield(s, withoutMagazine(g), there, about, behind, willing, none, 0) <= 0.0f;
                        };
                        constexpr float kMost = 0.25f;
                        // From where it was found last: it changes little from one picture to the next.
                        float step = starting ? 0.03f : 0.006f;
                        ahead = starting ? 0.0f : b.aheadFound;
                        if (free1(ahead)) {
                            while (ahead > 0.0f && free1(std::max(ahead - step, 0.0f))) ahead = std::max(ahead - step, 0.0f), step *= 2.0f;
                        } else {
                            do ahead += step, step *= 2.0f;
                            while (ahead < kMost && !free1(ahead));
                            step *= 0.5f;
                        }
                        if (ahead > 0.0f && ahead < kMost)
                            for (step *= 0.5f; step > 0.0015f; step *= 0.5f) ahead -= ahead > step && free1(ahead - step) ? step : 0.0f;
                        b.aheadFound = ahead = std::min(ahead, kMost);
                    }
                    if (starting) b.comesAhead.put(ahead);
                    ahead = b.comesAhead.to(ahead, 32.0f, 1.0f, dt) * line;
                    at = at * glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, -ahead));
                    s.moveAll(at);
                } else {
                    willing.turn = vec3(0.35f);
                    if (b.outEased[i].at > 0.69f) in.push_back({&b.flesh, b.bonesOfLimbs({Impl::UpperArms}), -0.004f});
                    for (const Obstacle& o : gunsNow) in.push_back(o);
                }
                const bool magazineOff = fresh && (p.load.out[i] || (inHandsNow && p.load.active));
                if (const float o = b.outEased[i].at; o > 0.04f && o < 0.96f) willing.mostMove = 0.60f, willing.mostTurn = 1.4f, willing.turn = glm::max(willing.turn, vec3(0.21f)); // between the hands and the back
                // Both arms hold it: no further from a shoulder than an arm reaches with its bend, no nearer than it folds.
                std::vector<Reach> arms;
                if (inHandsNow && !starting) {
                    const size_t front = left > 0.5f ? 1 : 0;
                    const float holds = (1.0f - smooth(math::saturate(6.0f * b.outEased[i].at))) * std::abs(p.side) * (1.0f - std::max(tuck, close)) * (1.0f - smooth(b.stowed)), both = holds * (1.0f - smooth(math::saturate(4.0f * handling)));
                    const float out = front ? -1.0f : 1.0f;
                    const float too = isPistol(g) ? both * smooth(b.support) : both; // in a sprint one hand is enough for a pistol
                    if (too > 0.0f) arms.push_back({chest.point(b.shoulderAtChest[front]), mirrored(gunGrasps(g).front, out).at, (isPistol(g) ? 0.61f : 0.63f) + 0.5f * (1.0f - too), 0.0f});
                    if (holds > 0.0f) arms.push_back({chest.point(b.shoulderAtChest[1 - front]), mirrored(gunGrasps(g).grip, out).at, 0.63f + 0.5f * (1.0f - holds), 0.30f * holds});
                }
                const std::vector<uint8_t> parts = magazineOff ? withoutMagazine(g) : std::vector<uint8_t>{};
                gives.move = glm::inverse(fromChest) * gives.move, gives.turn = glm::inverse(fromChest) * gives.turn;
                // On its way it is followed step by step from where it was meant to be a moment ago, so that it goes round
                // a leg and not through it.
                const Frame now{glm::inverse(chest.turn) * (vec3(at[3]) - chest.at), glm::normalize(glm::inverse(chest.turn) * glm::quat_cast(mat3(at)))};
                Frame& was = b.gunMeant[i];
                if (starting) was = now;
                float way = std::max(glm::length(now.at - was.at) / 0.035f, 2.0f * std::acos(math::clamp(std::abs(glm::dot(now.turn, was.turn)), 0.0f, 1.0f)) / 0.12f);
                // The legs go step by step too: a knee that comes up quickly takes the gun along, it doesn't pass through it.
                constexpr std::array<Joint, 7> kLegs{kPelvisJ, kThighL, kThighR, kShinL, kShinR, kFootL, kFootR};
                const auto fromTheChest = [](const Frame& c, const Frame& f) { return Frame{glm::inverse(c.turn) * (f.at - c.at), glm::normalize(glm::inverse(c.turn) * f.turn)}; };
                bool legsToo = false;
                if (inHandsNow && !starting)
                    for (const Joint k : {kShinL, kShinR}) {
                        const Frame a = fromTheChest(b.drawn[kChestJ], b.drawn[k]), c = fromTheChest({chest.at, chest.turn}, j[k]);
                        const float gone = glm::length(c.point({0.0f, 0.5f * kShin, 0.0f}) - a.point({0.0f, 0.5f * kShin, 0.0f})) / 0.035f;
                        if (gone > 1.5f) legsToo = true, way = std::max(way, gone);
                    }
                const int steps = way < 1.5f ? 1 : std::min(static_cast<int>(std::ceil(way)), 8);
                for (int step = 1; step <= steps; ++step) {
                    const float part = static_cast<float>(step) / static_cast<float>(steps);
                    const Frame there = step == steps ? now : Frame::mix(was, now, part);
                    if (legsToo) {
                        auto between = j;
                        if (step < steps)
                            for (const Joint k : kLegs) {
                                const Frame f0 = Frame::mix(fromTheChest(b.drawn[kChestJ], b.drawn[k]), fromTheChest({chest.at, chest.turn}, j[k]), part);
                                between[k] = {chest.at + chest.turn * f0.at, glm::normalize(chest.turn * f0.turn)};
                            }
                        b.stand(between, wearing);
                    }
                    const quat fromThere = glm::inverse(there.turn);
                    const mat4 on = glm::translate(mat4(1.0f), chest.at + chest.turn * there.at) * glm::mat4_cast(chest.turn * there.turn);
                    s.moveAll(on);
                    gives.move = fromThere * gives.move, gives.turn = fromThere * gives.turn;
                    const Yield came = gives;
                    float deep = yield(s, parts, on, about, in, willing, gives, step == steps ? 3 : 2, arms);
                    const vec3 noseUp = vec3(0.30f, 0.12f * p.side, 0.0f); // where a long gun most often finds room over the knees, seen from the chest
                    // How far the arm on the trigger would be in it or in the trunk, however it bends.
                    const size_t holds = left > 0.5f ? 0 : 1;
                    std::vector<Obstacle> besideArm{{&s, {}, 0.003f}, {&b.flesh, b.bonesOfLimbs({Impl::Torso}), -0.010f}};
                    const auto noRoom = [&](const Yield& y) {
                        const mat4 at1 = yielded(on, about, y);
                        s.moveAll(at1);
                        ArmAsk arm;
                        arm.shoulder = chest.point(b.shoulderAtChest[holds]), arm.chest = chest.turn, arm.middle = chest.at;
                        arm.out = holds ? 1.0f : -1.0f, arm.upper = kUpperArm, arm.lower = kForearm;
                        arm.hand = placed(mirrored(gunGrasps(g).grip, arm.out), vec3(at1[3]), glm::normalize(glm::quat_cast(mat3(at1))));
                        arm.solid = &besideArm, arm.upperThick = b.upperThick[holds], arm.foreThick = b.foreThick[holds];
                        return armIsIn(arm);
                    };
                    // In the middle of a limb there is no way out that is shorter than another: it looks for one from further off.
                    if (inHandsNow && step == steps && deep > 0.025f && line < 0.5f) {
                        const bool runs = !starting && b.sprint > 0.5f && loose > 0.95f && std::max({tuck, handling, reloadTilt, b.stowed, b.air, b.outEased[i].at}) < 0.01f;
                        const auto armIn = [&](const Yield& y) { return runs ? std::max(noRoom(y) - 0.004f, 0.0f) : 0.0f; };
                        float worst = deep + armIn(gives);
                        std::vector<Yield> tries;
                        if (runs) tries = {{fromThere * b.hungWell.move, fromThere * b.hungWell.turn}, {vec3(0.0f), fromThere * noseUp}};
                        for (const vec3& off : {vec3(0.0f, 0.0f, -0.14f), vec3(0.0f, 0.14f, -0.04f), vec3(0.14f * p.side, 0.04f, -0.06f), vec3(-0.12f * p.side, 0.04f, -0.06f)}) tries.push_back({came.move + fromThere * off, came.turn});
                        for (Yield other : tries) {
                            s.moveAll(on);
                            const float left1 = yield(s, parts, on, about, in, willing, other, 3, arms);
                            if (left1 >= worst - 0.01f) continue;
                            if (const float all = left1 + armIn(other); all < worst - 0.01f) deep = left1, worst = all, gives = other;
                            if (worst < 0.012f) break;
                        }
                    }
                    // A rear magazine can trap the trigger arm even at rest, especially
                    // after a sprint. Let the gun finish moving clear as the player stops.
                    if (inHandsNow && step == steps) {
                        const auto far = [](const Yield& y) { return glm::length(y.move) + 0.15f * glm::length(y.turn); };
                        const quat back = glm::inverse(fromThere);
                        const bool settled = !starting && loose > 0.95f && std::abs(p.side) > 0.99f && std::max({tuck, close, handling, reloadTilt, b.stowed, b.outEased[i].at}) < 0.01f;
                        const bool sprinting = b.sprint >= 0.5f;
                        const bool rearMagazine = g == kHalyard || g == kKeelson;
                        if (!settled || (!sprinting && !rearMagazine) || b.air > 0.25f) b.nearWay = b.farFor = 0.0f;
                        else if (b.nearWay > 0.0f) {
                            Yield to{fromThere * b.nearTo.move, fromThere * b.nearTo.turn};
                            s.moveAll(on), yield(s, parts, on, about, in, willing, to, 3, arms);
                            b.nearTo = {back * to.move, back * to.turn};
                            b.nearWay = std::min(b.nearWay + dt / 0.22f, 1.0f);
                            const float t = smooth(b.nearWay);
                            gives = {math::lerp(fromThere * b.nearFrom.move, to.move, t), math::lerp(fromThere * b.nearFrom.turn, to.turn, t)};
                            if (b.nearWay >= 1.0f) b.nearWay = 0.0f;
                        } else {
                            const float room = noRoom(gives);
                            // At rest a comfortable carry need not be the closest one.
                            b.farFor = (sprinting && far(gives) > 0.12f) || room > 0.008f ? b.farFor + dt * (room > 0.008f ? 3.0f : 1.0f) : 0.0f;
                            if (room < 0.004f && deep < 0.006f && far(gives) < 0.12f) b.hungWell = {back * gives.move, back * gives.turn};
                            if (b.farFor > 0.20f) {
                                b.farFor = 0.05f; // and looks again a little later
                                const auto bad = [&](float in1, float room1, const Yield& y) { return std::max(in1 - 0.002f, 0.0f) + std::max(room1 - 0.004f, 0.0f) + 0.25f * far(y); };
                                float least = bad(deep, room, gives) - 0.010f;
                                for (const Yield& from : {b.hungWell, Yield{}, Yield{vec3(0.0f), noseUp}, Yield{vec3(0.0f, 0.0f, -0.06f), {}}, Yield{vec3(0.0f, 0.06f, 0.0f), {}}, Yield{vec3(0.0f, -0.06f, 0.0f), {}}, Yield{vec3(0.06f, 0.0f, 0.0f), {}}, Yield{vec3(-0.06f, 0.0f, 0.0f), {}}}) {
                                    Yield other{fromThere * from.move, fromThere * from.turn};
                                    s.moveAll(on);
                                    const float in1 = yield(s, parts, on, about, in, willing, other, 3, arms), now1 = bad(in1, noRoom(other), other);
                                    if (now1 < least) least = now1, b.nearTo = {back * other.move, back * other.turn}, b.nearFrom = {back * gives.move, back * gives.turn}, b.nearWay = 1e-3f, b.farFor = 0.0f;
                                }
                            }
                        }
                    }
                    if (step == steps) f = b.gunFrom(g, yielded(on, about, gives));
                    gives.move = there.turn * gives.move, gives.turn = there.turn * gives.turn;
                }
                was = now;
                // It gives way quickly, but not from one picture to the next.
                if (!starting) {
                    const auto within = [&](const vec3& from, const vec3& to, float most) { const float l = glm::length(to - from); return l > most ? from + (to - from) * (most / l) : to; };
                    const Yield asked = gives;
                    // In a run every knee knocks against it; the hands soften that.
                    const float running1 = std::max(smooth(b.sprint), smooth(math::saturate((b.speed - 1.5f) / 2.0f)) * ground);
                    // As the gun returns to low carry, let it shed the push it needed in the sprint pose.
                    const float sprintWeight = math::saturate(b.sprint);
                    const float braking = st == MoveState::Ground && !p.sprinting ? 4.0f * sprintWeight * (1.0f - sprintWeight) : 0.0f;
                    const float soft = !inHandsNow ? 0.0f : running1 * loose * (1.0f - std::max({tuck, handling, reloadTilt, smooth(b.stowed)})) * (1.0f - smooth(math::saturate(4.0f * b.outEased[i].at))) * (1.0f - braking);
                    if (soft > 0.0f) { // in two stages: it sets off as softly as it arrives
                        const float by = 1.0f - std::exp(-50.0f * dt);
                        b.softly = {math::lerp(b.softly.move, asked.move, by), math::lerp(b.softly.turn, asked.turn, by)};
                        gives.move = math::lerp(asked.move, math::lerp(gaveBefore.move, b.softly.move, by), soft), gives.turn = math::lerp(asked.turn, math::lerp(gaveBefore.turn, b.softly.turn, by), soft);
                    } else if (inHandsNow) b.softly = asked;
                    gives.move = within(gaveBefore.move, gives.move, 4.5f * dt), gives.turn = within(gaveBefore.turn, gives.turn, 11.0f * dt);
                    if (gives.move != asked.move || gives.turn != asked.turn) {
                        const quat fromNow = glm::inverse(now.turn);
                        const mat4 on = yielded(glm::translate(mat4(1.0f), chest.at + chest.turn * now.at) * glm::mat4_cast(chest.turn * now.turn), about, {fromNow * gives.move, fromNow * gives.turn});
                        s.moveAll(on), f = b.gunFrom(g, on);
                    }
                }
                if (fluid && tuck > 0.0f) // in a roll the ground pushes up the end that comes down on it
                    for (int again = 0; again < 3; ++again) { // twice about its other end, and what is left straight up
                        const mat4 on = b.ofGun(g, f);
                        const vec3 up = b.floor * math::kUp, ahead1 = f.point({0.0f, 0.0f, -0.45f}), behind1 = f.point({0.0f, 0.0f, 0.30f});
                        float front = 0.0f, back = 0.0f; // how far each half is under
                        for (const Shape::Point& q : s.shape()->skin) {
                            const vec3 at1 = vec3(on * vec4(q.at, 1.0f));
                            const float under = 0.01f - glm::dot(at1 - p.feet, up);
                            float& half = glm::dot(at1 - f.at, ahead1 - behind1) > 0.0f ? front : back;
                            half = std::max(half, under);
                        }
                        const float most = smooth(6.0f * tuck);
                        if (again == 2) front = back = std::max(front, back);
                        const vec3 a = ahead1 + up * (front * most), z = behind1 + up * (back * most);
                        f = {math::lerp(z, a, 0.4f), glm::normalize(glm::rotation(glm::normalize(ahead1 - behind1), glm::normalize(a - z)) * f.turn)};
                        s.moveAll(b.ofGun(g, f));
                    }
                // In a slide the ground pushes a gun on the back along the back.
                if (!inHandsNow && b.slide > 0.0f) {
                    const mat4 on = b.ofGun(g, f);
                    float under = 0.0f;
                    for (const Shape::Point& q : s.shape()->skin)
                        if (const float d = p.feet.y + 0.01f - (on * vec4(q.at, 1.0f)).y; d > under) under = d;
                    vec3 along = glm::normalize(vec3(on[2]));
                    if (along.y < 0.0f) along = -along;
                    if (under > 0.0f) f.at += along * std::min(under / std::max(along.y, 0.35f), 0.15f) * smooth(b.slide), s.moveAll(b.ofGun(g, f));
                    if (under > 0.0f) { // past the shoulder, not into it
                        Yield aside;
                        const mat4 up = b.ofGun(g, f);
                        yield(s, {}, up, about, in, {vec3(1.0f, 1.0f, 0.1f), vec3(0.35f), 0.15f, 0.5f}, aside, 3);
                        f = b.gunFrom(g, yielded(up, about, aside));
                    }
                }
                if (inHolster[i]) { // what the grip still had to give way, the holster does too
                    const mat4 on = b.ofGun(g, f);
                    Frame& h = j[inHolster[i] == 2 ? kHolsterL : kHolsterR];
                    h = Frame::mix(h, {vec3(on[3]), glm::normalize(glm::quat_cast(mat3(on)))}, putAway(i));
                }
                // Alternative grip trials move the collision shape, even for rejected poses.
                // Arms and armour must see the rifle in the pose actually being drawn.
                if (inHandsNow) s.moveAll(b.ofGun(g, f));
                gunsNow.push_back({&s, magazineOff ? withoutMagazine(g) : std::vector<uint8_t>{}, 0.003f});
            }
        std::vector<Obstacle> inHand(gunsNow.empty() ? gunsNow.end() : gunsNow.end() - 1, gunsNow.end()); // none without a gun
        if (!inHand.empty() && inHand[0].solid != &b.gunSolid[hand0]) inHand.clear();
        // The line gun gives way to all of them.
        if (b.toolSolid.shape() && p.hasTool) {
            Solid& s = b.toolSolid;
            const auto matrix = [](const Frame& f) { return glm::translate(mat4(1.0f), f.at) * glm::mat4_cast(f.turn); };
            const quat toChest = glm::inverse(chest.turn);
            const vec3 about = gunGrasps(kScupper).grip.at;
            const float up = (1.0f - smooth(math::saturate(4.0f * b.toolEased.at))) * (1.0f - std::max(tuck, close)), way = bump(b.toolEased.at, 0.0f, 0.1f, 0.9f, 1.0f);
            std::vector<Obstacle> in = body;
            for (const Obstacle& o : gunsNow) in.push_back(o);
            for (const size_t hip : {size_t(0), size_t(1)})
                if (holsters[hip] && b.holsterSolid[hip].shape()) in.push_back({&b.holsterSolid[hip], {}, 0.002f});
            in.push_back({&b.flesh, b.bonesOfLimbs({Impl::UpperArms}), -0.004f});
            Willing willing;
            willing.move = vec3(1.0f - 0.97f * up), willing.turn = vec3(math::lerp(0.35f, 0.005f, up));
            willing.mostMove = math::lerp(math::lerp(0.35f, 0.60f, way), 0.05f, up), willing.mostTurn = math::lerp(math::lerp(1.0f, 1.4f, way), 0.02f, up);
            // Up: ahead along the line of the shot until its butt is before the shoulder.
            if (up > 0.01f) {
                std::vector<Obstacle> behind{{&b.flesh, b.bonesOfLimbs({Impl::Torso}), -0.002f}, {&b.flesh, b.shoulderBones[left > 0.5f ? 0 : 1], -0.022f}};
                for (size_t n = 0; n < wearing.size(); ++n)
                    if (wearing[n]) behind.push_back({&b.gear[n], {}, -0.002f});
                const auto clear = [&](float by) {
                    Yield none;
                    const mat4 there = matrix({tool.point({0.0f, 0.0f, -by}), tool.turn});
                    s.moveAll(there);
                    return yield(s, {}, there, about, behind, willing, none, 0) <= 0.0f;
                };
                constexpr float kMost = 0.24f;
                float by = b.toolAheadFound, step = 0.006f; // from where it was found last
                if (clear(by)) while (by > 0.0f && clear(std::max(by - step, 0.0f))) by = std::max(by - step, 0.0f), step *= 2.0f;
                else {
                    do by += step, step *= 2.0f;
                    while (by < kMost && !clear(by));
                    step *= 0.5f;
                }
                if (by > 0.0f && by < kMost)
                    for (step *= 0.5f; step > 0.0015f; step *= 0.5f) by -= by > step && clear(by - step) ? step : 0.0f;
                b.toolAheadFound = std::min(by, kMost);
            }
            if (starting) b.toolAhead.put(b.toolAheadFound), b.toolYields = {};
            tool.at = tool.point({0.0f, 0.0f, -b.toolAhead.to(b.toolAheadFound, 32.0f, 1.0f, dt) * up});
            const Frame now{toChest * (tool.at - chest.at), glm::normalize(toChest * tool.turn)};
            if (starting) b.toolMeant = now;
            Yield& gives = b.toolYields;
            gives.ease(math::lerp(1.0f, 14.0f, std::max(b.newDoing, way)), dt);
            const Yield before = gives;
            // Step by step from where it was meant to be, so that it goes round a hip and not through it.
            const float far = std::max(glm::length(now.at - b.toolMeant.at) / 0.035f, 2.0f * std::acos(math::clamp(std::abs(glm::dot(now.turn, b.toolMeant.turn)), 0.0f, 1.0f)) / 0.12f);
            const int steps = far < 1.5f ? 1 : std::min(static_cast<int>(std::ceil(far)), 8);
            for (int step = 1; step <= steps; ++step) {
                const Frame there = Frame::mix(b.toolMeant, now, static_cast<float>(step) / static_cast<float>(steps));
                const mat4 on = matrix({chest.at + chest.turn * there.at, chest.turn * there.turn});
                const quat back = glm::inverse(there.turn);
                Yield y{back * gives.move, back * gives.turn};
                s.moveAll(on);
                float deep = yield(s, {}, on, about, in, willing, y, step == steps ? 3 : 2);
                if (step == steps && deep > 0.02f && up < 0.5f) // stuck: a way out from further off
                    for (const vec3& off : {vec3(0.0f), vec3(0.0f, 0.0f, 0.12f), vec3(0.12f, 0.0f, 0.08f), vec3(0.0f, -0.12f, 0.08f)}) {
                        Yield other{back * off, vec3(0.0f)};
                        s.moveAll(on);
                        if (const float left1 = yield(s, {}, on, about, in, willing, other, 3); left1 < deep - 0.01f) deep = left1, y = other;
                    }
                gives = {there.turn * y.move, there.turn * y.turn};
            }
            b.toolMeant = now;
            if (!starting) {
                const auto within = [](const vec3& from, const vec3& to, float most) { const float l = glm::length(to - from); return l > most ? from + (to - from) * (most / l) : to; };
                gives.move = within(before.move, gives.move, 4.5f * dt), gives.turn = within(before.turn, gives.turn, 11.0f * dt);
            }
            const quat back = glm::inverse(now.turn);
            const mat4 at = yielded(matrix(tool), about, {back * gives.move, back * gives.turn});
            tool = {vec3(at[3]), glm::normalize(glm::quat_cast(mat3(at)))};
            s.moveAll(matrix(tool));
            // On the pack the arms leave it alone: they go as they would without it.
            if (b.toolEased.at < 0.99f) gunsNow.push_back({&s, {}, 0.003f - 0.06f * smooth(math::saturate(2.5f * b.toolEased.at - 1.5f))});
        }
        // What the gun still touches in the line of a shot makes room for it: the head leans away, the shoulders go back or up.
        if (b.toolSolid.shape() && p.hasTool && b.toolEased.at < 0.5f) inHand.assign(1, gunsNow.back()); // the line gun instead
        const auto matrixOf = [](const Frame& f) { return glm::translate(mat4(1.0f), f.at) * glm::mat4_cast(f.turn); };
        if (starting) b.headYields = {}, b.shoulderYields = {};
        if (!inHand.empty() && (inHand[0].solid == &b.gunSolid[hand0] || inHand[0].solid == &b.toolSolid)) {
            // Always looked for from where the head would be, so that it never ends up now on one side of the sight, now
            // on the other; and the head goes there at its own pace, however suddenly something comes close.
            const mat4 head = matrixOf(j[kHeadJ]);
            const vec3 neck(0.0f, -0.05f, 0.02f);
            Yield asked;
            yield(b.flesh, b.bonesOfLimbs({Impl::Skull}), head, neck, inHand, {vec3(0.25f), vec3(0.6f), 0.07f, 0.55f}, asked, 8);
            const auto calmly = [&](std::array<Spring, 3>& s, const vec3& to) {
                for (int a = 0; a < 3; ++a) {
                    Spring& one = s[static_cast<size_t>(a)];
                    if (starting) one.put(to[a]);
                    one.to(to[a], 11.0f, 1.0f, dt);
                }
                return vec3(s[0].at, s[1].at, s[2].at);
            };
            b.headYields = {calmly(b.headGoes, asked.move), calmly(b.headTurns, asked.turn)};
            const mat4 leans = yielded(head, neck, b.headYields);
            j[kHeadJ].at = vec3(leans[3]), j[kHeadJ].turn = glm::normalize(glm::quat_cast(mat3(leans)));
            const mat4 trunk = matrixOf(chest);
            for (const size_t s : {size_t(0), size_t(1)}) {
                Yield& gives = b.shoulderYields[s];
                // stand() starts from last frame's arms, including their offsets. Ask
                // for the change towards rest, then apply the collision correction once.
                Yield delta;
                delta.move = gives.move * std::expm1(-9.0f * dt);
                yield(b.flesh, b.shoulderBones[s], trunk, vec3(0.0f), inHand, {vec3(1.0f), vec3(0.0f), 0.065f, 0.0f}, delta, 2);
                gives.move = shoulderOffset(gives.move, delta.move, dt);
            }
        } else {
            for (Yield& gives : b.shoulderYields) gives.ease(9.0f, dt);
        }
        // The arms go round all of it.
        gunsNow.push_back({&b.flesh, b.bonesOfLimbs({Impl::Torso, Impl::Skull}), -0.010f});
        gunsNow.push_back({&b.flesh, b.bonesOfLimbs({Impl::Legs}), 0.0f});
        for (size_t n = 0; n < wearing.size(); ++n)
            if (wearing[n]) gunsNow.push_back({&b.gear[n], {}, -0.004f});
    }
    const Frame byHip = isPistol(held) ? carried[hand0] : Frame{passing.at + chest.turn * vec3(0.0f, 0.0f, 0.6f * round[hand0]), passing.turn}; // where the hand leaves it, and finds it again
    const Frame gun = j[static_cast<size_t>(kGun0 + held)];
    const GunShape& shape = b.shapes[static_cast<size_t>(held)];
    m_muzzle = gun.point({0.0f, 0.0f, -shape.muzzle});

    // --- Arms ---
    const vec3 pouch = pelvis.point({-0.20f * p.side, 0.02f, -0.06f});
    const vec3 magazineAt = gun.point(shape.magazine);
    // Both hands share the guns by how much each is held.
    float whole = 0.0f;
    vec3 gripAt(0.0f), frontAt(0.0f);
    for (int g = 0; g < kWeaponCount; ++g) {
        const float w = smooth(b.hold[static_cast<size_t>(g)]) + (g == held ? 1e-3f : 0.0f);
        const Frame& f = j[static_cast<size_t>(kGun0 + g)];
        gripAt += f.point(b.shapes[static_cast<size_t>(g)].grip) * w;
        frontAt += f.point(b.shapes[static_cast<size_t>(g)].front) * w;
        whole += w;
    }
    gripAt /= whole;
    frontAt /= whole;
    // The fluid way: how each hand would lie on the guns, as the one that shoots and as the one in front.
    const bool grasping = fluid && b.body != kNullEntity;
    std::array<Grasp, 2> gripOn{}, frontOn{};
    const size_t offHand = left > 0.5f ? 1 : 0;
    if (grasping) {
        for (const size_t s : {size_t(0), size_t(1)}) {
            const float out = s ? 1.0f : -1.0f;
            Grasp grip{vec3(0.0f), vec3(0.0f), vec3(0.0f), 0.0f}, front = grip;
            const auto add = [](Grasp& sum, const Grasp& g, float w) { sum.at += g.at * w, sum.fingers += g.fingers * w, sum.palm += g.palm * w, sum.free += g.free * w; };
            for (int g = 0; g < kWeaponCount; ++g) {
                const size_t i = static_cast<size_t>(g);
                const float w = (smooth(b.hold[i]) + (g == held ? 1e-3f : 0.0f)) / whole;
                const Frame& f = j[static_cast<size_t>(kGun0 + g)];
                const vec3 at = b.models[i].root != kNullEntity ? f.point(b.models[i].origin) : f.point(b.shapes[i].grip - gunGrasps(g).grip.at);
                add(grip, placed(mirrored(gunGrasps(g).grip, out), at, f.turn), w);
                add(front, placed(mirrored(gunGrasps(g).front, -out), at, f.turn), w);
            }
            gripOn[s] = Grasp::mix(grip, grip, 0.0f), frontOn[s] = Grasp::mix(front, front, 0.0f);
        }
        frontAt = frontOn[offHand].at;
    }
    // The front hand lets go early and waits where the next gun will come up.
    const float supports = b.out[hand0] < 0.38f ? 1.0f : 0.0f;
    if (starting) b.supporting.put(supports);
    b.support = fluid ? math::saturate(b.supporting.to(supports, 30.0f, 1.0f, dt)) : math::damp(b.support, supports, 22.0f, dt);
    vec3 support = math::lerp(chest.point({-0.10f * p.side, -0.24f, -0.34f}), frontAt, smooth(b.support));
    float withMagazine = 0.0f, magazineSize = 1.0f, action = 0.0f;
    bool shellInHand = false, lost = false; // lost: out since an earlier try, the hand comes back with another one
    Frame carriedMagazine, lastSeen; // where the script has it; where one that is lost was let go
    if (fresh) {
        // The magazine's way: down out of the gun, over to the pouch, and the new one back. The hand is where it is.
        const size_t mine = static_cast<size_t>(b.magazineOf);
        const GunFit& fit = fitOf(mine);
        const Frame& of = j[static_cast<size_t>(kGun0) + mine];
        const bool loading = p.load.active && !p.load.shells;
        lost = p.load.out[mine] && (!loading || b.stowed0) && !(loading && script.carried > 0.0f && p.load.at > 0.58f);
        // Out of the gun, tipped, and there at all.
        const vec3 loose = b.loose.to({loading && !lost ? script.pulled : 0.0f, loading && !lost ? script.rock : 0.0f, lost && !(loading && p.load.at > 0.58f) ? 0.0f : 1.0f - script.inPouch}, cut, letGo, dt);
        if (loading && p.load.at > 0.58f) b.stowed0 = false;
        magazineSize = math::saturate(loose.z);
        const vec3 seat = b.shapes[mine].magazine;
        const auto below = [&](float pulled, float tipped) { return Frame{of.point(seat + fit.well * pulled), of.turn * rx(tipped)}; };
        lastSeen = below(loose.x, loose.y);
        const Frame under = lost ? below(script.pulled, script.rock) : lastSeen;
        // In the pouch it stands on its head; the hand comes from above.
        const Frame inPouch{pelvis.point(vec3(-0.215f * p.side, -0.01f - 0.05f * script.inPouch, -0.075f) + (fluid ? vec3(0.035f * p.side, -0.015f, -0.030f) : vec3(0.0f))), pelvis.turn * rx(-2.5f)};
        // It always turns over forwards. That is close to half a turn, so the shorter way would now be one side, now the other.
        quat over = glm::inverse(under.turn) * inPouch.turn;
        if (glm::dot(over, rx(-2.5f)) < 0.0f) over = -over;
        const float half = std::acos(math::clamp(over.w, -1.0f, 1.0f));
        const vec3 about = safeNormal(vec3(over.x, over.y, over.z), vec3(-1, 0, 0));
        carriedMagazine = {math::lerp(under.at, inPouch.at, script.carried), glm::normalize(under.turn * glm::angleAxis(2.0f * half * script.carried, about))};
        carriedMagazine.at += pelvis.turn * vec3(-0.07f * p.side, 0.0f, -0.07f) * std::sin(math::kPi * script.carried); // round the belly
        const auto placed = [&](ReloadPose::Place at) {
            const float s = p.side < 0.0f ? -1.0f : 1.0f;
            switch (at) {
            case ReloadPose::Bolt: return gun.point(b.models[hand0].point(b.models[hand0].handle * vec3(-s, 1.0f, 1.0f) + vec3(0.0f, script.lift, fit.slide * script.action)));
            case ReloadPose::Magazine: if (!p.load.shells) return carriedMagazine.point(fit.palm); return gun.point(shape.magazine + vec3(-0.20f * s, -0.03f, 0.02f));
            case ReloadPose::Pouch: return pelvis.point(fluid ? vec3(-0.18f * p.side, 0.04f, -0.13f) : vec3(-0.23f * p.side, 0.05f, -0.12f));
            case ReloadPose::Port: return gun.point(shape.magazine + vec3(-0.11f * s, 0.01f, 0.0f));
            default: return frontAt;
            }
        };
        if (p.load.active) support = math::lerp(placed(script.from), placed(script.to), script.way);
        const quat toChest = glm::inverse(chest.turn);
        support = chest.point(b.freeHand.to(toChest * (support - chest.at), cut, letGo, dt));
        b.magazineInHand = loading && !lost ? script.carried > 0.0f : b.magazineInHand && magazineSize > 0.03f;
        withMagazine = b.magazineInHand || (p.load.active && p.load.shells) ? 1.0f : 0.0f;
        shellInHand = p.load.active && p.load.shells && (p.load.loaded > 0 ? p.load.at > 0.3f : p.load.at > 0.44f);
        action = script.action;
    } else if (reloading) {
        const float t = p.reload;
        const float atGun = bump(t, 0.05f, 0.18f, 0.25f, 0.42f) + bump(t, 0.52f, 0.72f, 0.82f, 0.95f);
        const float atPouch = bump(t, 0.25f, 0.42f, 0.52f, 0.72f);
        const float rest = math::saturate(1.0f - atGun - atPouch);
        support = support * rest + (magazineAt + gun.turn * vec3(0, -0.07f, 0)) * atGun + pouch * atPouch;
        support /= std::max(rest + atGun + atPouch, 0.01f);
        withMagazine = t > 0.2f && t < 0.76f ? 1.0f : 0.0f;
    }
    // Swapping a part: the free hand takes it off, away to the pouch, and comes back with the other one.
    const vec3 partGrip = gun.turn * (p.changing == GunSlot::Magazine ? vec3(0.0f, -0.08f, 0.0f) : p.changing == GunSlot::Sight ? vec3(0.0f, 0.05f, 0.0f) : vec3(0.0f, -0.02f, 0.0f));
    const vec3 slotAt = b.models[static_cast<size_t>(held)].root == kNullEntity || !b.gunArt ? magazineAt : gun.point(b.models[static_cast<size_t>(held)].point(b.gunArt->places[static_cast<size_t>(held)][static_cast<size_t>(p.changing)].at));
    vec3 partAt = slotAt;
    if (changing) {
        partAt = math::lerp(slotAt + gun.turn * (partSlides(p.changing) * swap.out), pouch, swap.away);
        support = math::lerp(support, partAt + partGrip, swap.hand);
    }
    const float offGun = smooth(b.stowed) * away; // nothing in the hands
    std::array<HandShape, 2> shapes{{{0.62f, 0.55f, 0.7f}, {0.62f, 0.55f, 0.7f}}};
    const auto palmPoint = [&](size_t s) { return j[s ? kHandR : kHandL].point(grasping ? palmOf(s ? 1.0f : -1.0f) : vec3(0.0f, -b.hand, 0.0f)); };
    if (grasping) {
        const float firing = p.sinceShot < 0.25f ? 1.0f : p.aim * (1.0f - reloadTilt);
        const float shoulderedNow = (1.0f - loose) * (1.0f - offGun) * (1.0f - reloadTilt);
        for (const size_t s : {size_t(0), size_t(1)}) {
            const float out = s ? 1.0f : -1.0f;
            const float trigger = 1.0f - smooth(((s ? left : 1.0f - left) - 0.35f) / 0.65f), freeHand = 1.0f - trigger;
            const auto inChest = [&](const vec3& v) { return chest.turn * v; };
            HandShape& shape1 = shapes[s];
            const auto shaped = [&](const HandShape& to, float w) { shape1 = {math::lerp(shape1.grip, to.grip, w), math::lerp(shape1.index, to.index, w), math::lerp(shape1.thumb, to.thumb, w)}; };

            // --- What it does ---
            Grasp front = frontOn[s];
            const HandShape round = isPistol(held) && held != kSprat ? HandShape{0.62f, 0.58f, 0.35f} : gunGrasps(held).closed ? HandShape{0.72f, 0.66f, 0.6f} : HandShape{0.66f, 0.62f, 0.50f};
            shape1 = round;
            // On its way to the next gun it is open.
            shaped({0.18f, 0.12f, 0.2f}, 1.0f - smooth(b.support));
            front.palm = safeNormal(math::lerp(inChest({-out * 0.6f, 0.4f, -0.5f}), front.palm, smooth(b.support)), front.palm);
            front.free = math::lerp(0.8f, front.free, smooth(b.support));
            if (fresh && p.load.active) {
                const auto palmFor = [&](ReloadPose::Place at) {
                    switch (at) {
                    case ReloadPose::Bolt: return gun.turn * vec3(-out, 0.25f, 0.15f);
                    case ReloadPose::Magazine:
                    case ReloadPose::Port: return math::lerp(gun.turn * vec3(-out * 0.55f, 0.83f, 0.0f), pelvis.turn * vec3(-out * 0.9f, -0.1f, 0.4f), p.load.shells ? 0.0f : smooth(script.carried));
                    case ReloadPose::Pouch: return pelvis.turn * vec3(-out * 0.9f, -0.1f, 0.4f);
                    default: return front.palm;
                    }
                };
                const auto shapeFor = [&](ReloadPose::Place at) {
                    switch (at) {
                    case ReloadPose::Bolt: return HandShape{0.62f, 0.60f, 0.35f};
                    case ReloadPose::Magazine: return isPistol(held) ? HandShape{0.60f, 0.55f, 0.6f} : HandShape{0.48f, 0.44f, 0.5f};
                    case ReloadPose::Pouch:
                    case ReloadPose::Port: return HandShape{0.60f, 0.45f, 0.7f};
                    default: return round;
                    }
                };
                front.palm = safeNormal(math::lerp(palmFor(script.from), palmFor(script.to), script.way), front.palm);
                front.free = math::lerp(script.from == ReloadPose::Front ? front.free : 1.0f, script.to == ReloadPose::Front ? front.free : 1.0f, script.way);
                const HandShape from = shapeFor(script.from), to = shapeFor(script.to);
                shape1 = {math::lerp(from.grip, to.grip, script.way), math::lerp(from.index, to.index, script.way), math::lerp(from.thumb, to.thumb, script.way)};
                // It opens on its way to something, and once more in the pouch for the new one.
                const float open = script.from != script.to ? bump(script.way, 0.05f, 0.40f, 0.70f, 1.0f) : p.load.shells ? 0.0f : bump(script.inPouch, 0.2f, 0.7f, 1.0f, 1.1f);
                shaped({0.12f, 0.08f, 0.12f}, 0.9f * open);
            }
            if (s == 0 && leftTakes > 0.0f) {
                const size_t i = static_cast<size_t>(leftHas);
                const Frame& f = j[static_cast<size_t>(kGun0) + i];
                const Grasp on = placed(gunGrasps(leftHas).front, f.point(b.models[i].origin), f.turn);
                support = math::lerp(support, on.at, leftTakes);
                front.palm = safeNormal(math::lerp(front.palm, on.palm, leftTakes), on.palm), front.fingers = safeNormal(math::lerp(front.fingers, on.fingers, leftTakes), on.fingers), front.free = math::lerp(front.free, on.free, leftTakes);
                shaped({0.68f, 0.64f, 0.5f}, leftTakes);
            }
            front.at = support + (grasping ? gun.turn * vec3(0.0f, -0.018f * regrip, -0.035f * regrip) : vec3(0.0f));
            shaped({0.16f, 0.12f, 0.2f}, 0.8f * regrip * (1.0f - reloadTilt));
            if (changing) { // a part of the gun
                const vec3 on = p.changing == GunSlot::Sight ? vec3(-out * 0.4f, -0.9f, 0.0f) : vec3(-out * 0.5f, 0.85f, 0.0f);
                front.palm = safeNormal(math::lerp(front.palm, math::lerp(gun.turn * on, pelvis.turn * vec3(-out, 0.0f, 0.3f), swap.away), swap.hand), front.palm);
                front.free = math::lerp(front.free, 1.0f, swap.hand);
                const bool has = swap.out > 0.0f && !(swap.away > 0.9f);
                shaped(has ? HandShape{0.55f, 0.5f, 0.55f} : HandShape{0.14f, 0.10f, 0.15f}, swap.hand);
            }
            const Grasp& grip = gripOn[s];
            const HandShape trigHand{isPistol(held) ? 0.74f : 0.70f, math::lerp(0.06f, 0.44f, firing), 0.62f};
            Grasp hand = Grasp::mix(front, grip, trigger);
            shaped(trigHand, trigger);

            const auto instead = [&](const Grasp& g, const HandShape& h, float w) {
                if (w <= 0.0f) return;
                hand = Grasp::mix(hand, g, std::min(w, 1.0f));
                shaped(h, std::min(w, 1.0f));
            };
            const HandShape easyHand{0.30f, 0.22f, 0.30f}, flat{0.05f, 0.03f, 0.10f};
            // Free of the gun: by the sides, and in a run they swing against the legs.
            const float running = math::saturate(walk * b.speed / 4.4f), arm = swing * out;
            const float freeRun = std::max(offGun, isPistol(held) ? smooth(b.sprint) * freeHand * (1.0f - reloadTilt) : 0.0f);
            const RunningArm runs = runningArm(out, arm, b.sprint, math::lerp(1.55f, 1.84f, b.sprint));
            vec3 relaxed = math::lerp(vec3(out * 0.275f, -0.60f, -0.055f - 0.09f * arm), runs.hand, smooth(running));
            // Keep the walking arm's hinge as the stride dies away. A high hand and
            // an outward pole otherwise leave the elbow free to swing around the wrist.
            const float strides = emptyHands * walk * smooth(b.speed / 1.4f);
            const float resting = (emptyHands - strides) * (1.0f - brace);
            const float naturalArm = strides + resting;
            vec3 elbowDrive = runs.elbow;
            if (naturalArm > 0.0f) {
                const RunningArm natural = freeArm(out, b.speed, armLead, wristLead);
                relaxed = math::lerp(relaxed, natural.hand, naturalArm);
                relaxed.y -= 0.015f * resting; // follow the dropped shoulder
                elbowDrive = math::lerp(elbowDrive, natural.elbow, naturalArm);
            }
            instead({chest.point(relaxed),
                     inChest({0.0f, -1.0f, -0.3f}), inChest({-out, 0.0f, 0.15f}), 1.0f},
                    {0.30f + 0.38f * running, 0.22f + 0.38f * running, 0.35f + 0.15f * running}, freeRun);
            shaped({0.16f, 0.11f, 0.18f}, resting * freeRun);
            // The line gun: at its grip as on a long gun, the other round the grip in front of its drum.
            if (b.toolAway < 1.0f) {
                instead(placed(mirrored(gunGrasps(kScupper).grip, out), tool.at, tool.turn), {0.70f, p.toolOut ? 0.44f : 0.10f, 0.62f}, std::max(toolHeld, (1.0f - math::saturate(b.toolFrees.at)) * smooth(b.hang)) * trigger);
                instead(placed(mirrored(lineGunFront(), -out), tool.at, tool.turn), {0.74f, 0.70f, 0.6f}, smooth(1.0f - 3.0f * b.toolAway) * freeHand);
            }
            // On a line: one hand after the other over it, or both at the trolley's bar.
            if (b.hang > 0.0f) {
                const LineHold rope = lineHold(p.feet, line, false, out, lookR), bar = lineHold(p.feet, line, true, out, lookR);
                const float grip = math::lerp(rope.grip, bar.grip, b.onBar), up = smooth(b.hang) * math::lerp(1.0f, math::saturate(b.toolFrees.at), trigger); // the line gun goes to its place first
                instead(Grasp::mix({rope.at, rope.fingers, rope.palm, rope.free}, {bar.at, bar.fingers, bar.palm, bar.free}, b.onBar), {grip, grip, 0.7f * grip}, up);
                hand.at += lookF * (1.0f * up * (1.0f - up)) + (lookR * (0.32f * out) - math::kUp * 0.10f) * (6.75f * up * (1.0f - up) * (1.0f - up)); // round before the shoulder, or the elbow would fold right up
            }
            // One hand on the ledge for a low climb, both for a high one.
            const float c = b.climbed;
            const vec3 ledge = p.feet + lookF * 0.42f + lookR * (out * 0.24f) + vec3(0, math::lerp(1.75f, 0.35f, smooth(c)), 0);
            const float mayHold = p.gunLowered ? 1.0f : freeHand;
            float plants = 0.0f, balances = 0.0f;
            // In a jump at speed a hand that is free goes up and out, and balances the body on its way across.
            const float flies = smooth(b.air) * std::max(offGun * smooth((b.speed - 1.0f) / 1.8f), smooth((b.speed - 3.6f) / 1.6f) * smooth(3.0f * loose) * smooth(3.0f * p.sinceShot) * freeHand * (1.0f - reloadTilt) * (1.0f - handling)) * (1.0f - p.aim) * (1.0f - std::max(b.climb, tuck));
            if (flies > 0.0f) {
                const float falls = smooth(0.5f - 0.13f * p.rising), leads = s == 0 ? 1.0f : -1.0f;
                instead({chest.point(math::lerp(vec3(out * 0.33f, -0.15f, -0.33f - 0.09f * leads), vec3(out * 0.47f, -0.34f, -0.15f - 0.11f * leads), falls) + vec3(out * 0.10f, 0.05f, 0.0f) * bump(falls, 0.1f, 0.5f, 0.5f, 0.9f)), inChest({out * 0.45f, 0.0f, -0.9f}), inChest({-0.35f * out, -0.9f, 0.0f}), 0.6f},
                        {0.48f, 0.42f, 0.4f}, flies);
            }
            if (!b.hasLedge) instead({ledge, lookF, vec3(0, -1, 0), 0.2f}, flat, b.climb * (1.0f - smooth((c - 0.75f) / 0.25f)) * mayHold);
            else if (b.climb * mayHold > 0.0f) {
                // The hand goes onto the edge itself and stays there while the body comes up over it and past it. It lets
                // go when the arm is long; on a step that is too low for a hand it goes out for the balance.
                const vec3 sideways = glm::normalize(glm::cross(b.ledgeWay, math::kUp));
                const vec3 on = b.ledge + b.ledgeWay * 0.07f + sideways * (out * (b.ledgeHigh > 1.25f ? 0.215f : 0.29f)) + vec3(0.0f, 0.018f, 0.0f);
                const vec3 from = chest.point({out * kShoulderWidth, -0.025f, 0.0f});
                const float far = glm::length(on - from), low = 1.0f - smooth((b.ledgeHigh - 0.55f) / 0.20f);
                const float passed = smooth((glm::dot(p.feet - b.ledge, b.ledgeWay) - 0.10f) / 0.30f);
                const float both = b.ledgeHigh > 1.25f || !p.gunLowered || s == 0 ? 1.0f : 0.0f; // over a low one a single hand is enough
                plants = math::saturate(1.8f * b.climb) * both * mayHold * (1.0f - low) * (1.0f - std::max(smooth((c - 0.48f) / 0.24f) * passed, smooth((c - 0.28f) / 0.10f) * smooth((far - 0.62f) / 0.10f)));
                balances = b.climb * std::max({low, 1.0f - both, smooth((c - 0.40f) / 0.20f)}) * mayHold * (1.0f - smooth((c - 0.7f) / 0.3f));
                const vec3 aside = math::lerp(vec3(out * 0.09f, -0.36f, s == 0 ? -0.30f : -0.12f), vec3(out * 0.20f, -0.26f, s == 0 ? -0.30f : -0.16f), low); // from the shoulder, however far the back is bent
                instead({from + lookTurn * aside, lookTurn * vec3(out * 0.1f, -0.1f, -1.0f), lookTurn * vec3(-out, -0.3f, 0.0f), 0.9f}, {0.45f, 0.38f, 0.4f}, balances);
                instead({on, b.ledgeWay, vec3(0, -1, 0), 0.25f}, flat, smooth(plants));
            }
            // The free hand balances a slide, low behind.
            const vec3 down = chest.point({out * (0.50f + 0.02f * rocks), -0.33f + 0.04f * rocks, 0.05f - 0.03f * rocks});
            instead({vec3(down.x, std::max(down.y, p.feet.y + 0.09f), down.z), inChest({out, 0, 0.6f}), vec3(0, -1, 0), 0.8f}, {0.12f, 0.08f, 0.1f}, b.slide * (1.0f - smooth(b.getUp.at)) * freeHand * (1.0f - reloadTilt) * (1.0f - p.aim) * loose);
            // Into a roll the free hand goes to the ground first, and the body over it.
            if (over.reach > 0.0f) {
                const vec3 on = p.feet + b.floor * (yawForward(hipsYaw) * (b.rolledBack ? 0.05f + 2.0f * b.rolled : 1.22f - 3.7f * b.rolled) + yawRight(hipsYaw) * (out * 0.20f) + vec3(0, 0.05f, 0));
                instead({on, b.floor * yawForward(hipsYaw), vec3(0, -1, 0), 0.4f}, {0.10f, 0.06f, 0.1f}, over.reach * tuck * freeHand);
                // On its way back it goes round in front of the face, not through its own shoulder.
                const vec3 joint(out * kShoulderWidth, -0.025f, 0.0f), from = glm::inverse(chest.turn) * (hand.at - chest.at) - joint;
                const float front = -std::sqrt(std::max(0.44f * 0.44f - from.x * from.x - from.y * from.y, 0.0f)), over1 = from.z - front;
                hand.at -= chest.turn * vec3(0, 0, tuck * freeHand * 0.5f * (over1 + std::sqrt(over1 * over1 + 0.0036f)) * math::saturate(-8.0f * front));
            }
            // Breaststroke.
            const float stroke = b.clock * (1.6f + 1.4f * b.speed), open = 0.5f - 0.5f * std::cos(stroke);
            instead({chest.point({out * (0.10f + 0.42f * open), 0.42f - 0.36f * open, -0.16f}), inChest({0, 1, 0}), inChest({out * 0.7f * open, -0.4f * open, -0.8f}), 0.6f}, flat, b.swim);
            instead({chest.point({out * 0.48f, -0.30f, 0.02f}), inChest({out, -0.5f, 0}), vec3(0, -1, 0), 1.0f}, easyHand, b.down);
            // Bandaging: the left arm held out in front, the right hand going round it.
            if (b.wrap.at > 0.001f) {
                // Out at the side, where the player sees it past the back. First the roll from the pouch, then round and
                // round from the wrist to the elbow, and a pull to end with.
                const float q = b.bandaged, fetch = 1.0f - smooth((q - 0.05f) / 0.10f), pull = bump(q, 0.86f, 0.91f, 0.94f, 1.0f), turn = b.wound, bob = std::sin(turn);
                if (s == 0) instead({chest.point(vec3(-0.40f, -0.05f, -0.27f) + vec3(0.012f * bob, 0.010f * std::cos(turn) - 0.03f * fetch, 0.0f) + vec3(-0.03f, 0.02f, 0.0f) * pull), inChest({-0.15f, 0.9f, -0.35f}), inChest({0.5f, 0.2f, 0.8f}), 1.0f}, {0.72f, 0.70f, 0.6f}, b.wrap.at);
                else {
                    const Frame& arm = j[kForeL];
                    const vec3 way = arm.turn * vec3(std::cos(turn), 0.0f, std::sin(turn)), along = arm.turn * vec3(0.0f, 1.0f, 0.0f);
                    const vec3 round = arm.at + along * math::lerp(-0.09f, 0.06f, math::saturate((q - 0.12f) / 0.75f)) + way * 0.095f;
                    const vec3 tight = arm.at + chest.turn * vec3(0.24f, 0.08f, -0.02f);
                    instead({math::lerp(math::lerp(round, tight, pull), pelvis.point({0.22f, 0.05f, -0.09f}), fetch), inChest({-0.7f, 0.1f, -0.7f}), safeNormal(-way + inChest({-0.5f, 0.0f, 0.0f}), inChest({-1, 0, 0})), 1.0f}, {0.55f, 0.50f, 0.6f}, b.wrap.at);
                }
            }

            // A stim: out of the pouch, up in front where the other hand pulls its cap, down into the thigh, and held there.
            if (b.stim > 0.0f) {
                const float t = p.stim, out1 = smooth(t / 0.18f), up = smooth((t - 0.14f) / 0.20f), hit = smooth((t - 0.50f) / 0.10f), done = smooth((t - 0.86f) / 0.14f);
                const float w = smooth(b.stim) * (1.0f - 0.8f * done);
                const Frame& thigh = j[kThighR];
                const vec3 in = safeNormal(thigh.turn * vec3(-0.45f, -0.55f, 0.70f), vec3(-0.5f, -0.6f, 0.6f)), knuckles = safeNormal(thigh.turn * vec3(-0.75f, -0.10f, -0.65f), lookF);
                const Grasp pouch{pelvis.point({0.21f, 0.03f, -0.08f}), pelvis.turn * vec3(-0.1f, -1.0f, -0.1f), pelvis.turn * vec3(-1.0f, 0.0f, 0.0f), 0.6f};
                const Grasp shows{chest.point({0.085f, -0.20f + 0.10f * bump(t, 0.40f, 0.49f, 0.50f, 0.56f), -0.37f}), inChest({-0.35f, 0.15f, -0.92f}), inChest({-0.92f, 0.0f, 0.35f}), 0.7f};
                const Grasp thrust{thigh.point({0.040f, 0.07f, -0.088f}) - in * (0.108f - 0.012f * bump(t, 0.60f, 0.66f, 0.80f, 0.86f)), knuckles, glm::cross(knuckles, in), 0.3f};
                if (s == 1) instead(Grasp::mix(Grasp::mix(pouch, shows, up), thrust, hit), {math::lerp(0.25f, 0.80f, out1), math::lerp(0.2f, 0.78f, out1), math::lerp(0.2f, 0.85f, out1)}, w);
                else {
                    // The other one takes the cap off below it and lets it go, then stays low.
                    const float at = bump(t, 0.18f, 0.32f, 0.38f, 0.52f), pulls = smooth((t - 0.36f) / 0.08f);
                    instead({chest.point(math::lerp(vec3(-0.25f, -0.44f, -0.20f), vec3(0.055f - 0.10f * pulls, -0.315f - 0.05f * pulls, -0.37f), at)), inChest({0.75f, 0.1f, -0.65f}), inChest({0.35f, 0.75f, 0.1f}), 0.8f},
                            {0.35f + 0.3f * at, 0.35f + 0.3f * at, 0.35f + 0.35f * at}, w);
                }
            }
            if (p.bare && brace > 0.0f) { // left hand guards, right arm sweeps back for balance
                const vec3 guard = s ? vec3(0.39f, -0.35f, -0.12f + 0.26f * kickDrive) : vec3(-0.25f, -0.10f, -0.35f);
                instead({chest.point(guard), inChest({0.0f, s ? -0.70f : 0.60f, -0.75f}), inChest({-out, 0.0f, 0.0f}), 1.0f},
                        {0.72f, 0.75f, 0.65f}, brace);
            }
            // At a container: the hand that shoots takes the gun round to its place, then both are at work.
            if (b.search.brings(b.out[hand0]) && trigger > 0.0f) {
                const Grasp round = placed(mirrored(gunGrasps(held).grip, out), byHip.point(b.models[hand0].origin), byHip.turn);
                instead(Grasp::mix(grip, round, smooth((b.outEased[hand0].at - 0.45f) / 0.25f)), trigHand, trigger);
            }
            b.search.work(static_cast<int>(s), hand, shape1, chest.point(shoulderAt({out * kShoulderWidth, -0.025f, 0.0f}, b.shoulderUp[s].at, b.shoulderForward[s].at, out)), kUpperArm + kForearm + 0.07f);

            if (adjust.handSpacing != 0.0f || adjust.handHeight != 0.0f || adjust.handForward != 0.0f)
                hand.at += chest.turn * (0.01f * vec3(out * adjust.handSpacing, adjust.handHeight, -adjust.handForward));
            hand.at = chest.point(b.follows[s].to(glm::inverse(chest.turn) * (hand.at - chest.at), starting || !solid, dt)); // no hand is quicker than a hand

            // --- The shoulder ---
            // Up and forward into the butt of a gun that is up, down when nothing is asked of it; it goes along
            // with a hand that reaches far, gives under a shot and has its part in every step.
            const vec3 rest(out * kShoulderWidth, -0.025f, 0.0f);
            const vec3 toHand = glm::inverse(chest.turn) * (hand.at - chest.at) - rest;
            const float far = math::clamp((glm::length(toHand) - 0.80f * (kUpperArm + kForearm + 0.07f)) / 0.14f, 0.0f, 1.0f);
            const vec3 way = safeNormal(toHand, vec3(0, -1, 0));
            const float onGun = 1.0f - offGun;
            float lift = -0.09f + 0.17f * shoulderedNow * (0.35f + 0.65f * trigger) + 0.45f * far * std::max(way.y + 0.25f, 0.0f) + 0.05f * b.sprint * onGun;
            float ahead = 0.04f + onGun * (0.05f + 0.12f * shoulderedNow * (1.0f - 0.35f * trigger)) + 0.42f * far * std::max(-way.z, 0.0f) - 0.15f * far * std::max(way.z, 0.0f);
            lift += 0.045f * effort * std::cos(2.0f * cycle - 2.0f) + 0.9f * (carrier.at.y - chest.at.y) + 0.010f * breath;
            ahead += math::lerp(-0.10f * swing, 0.05f * armLead, strides) * out * run * (1.0f - 0.6f * p.aim);
            ahead -= 4.5f * b.kickBack.at * trigger, lift += 1.6f * b.kickBack.at * trigger;
            lift += 0.9f * b.lift.at * onGun + handling * (trigger * works.shoulders.x + freeHand * works.shoulders.y), ahead += handling * freeHand * works.shoulders.z;
            lift = math::clamp(lift, -0.17f, 0.43f), ahead = math::clamp(ahead, -0.26f, 0.43f);
            // Keep the trigger shoulder ahead of the Halyard's rear magazine in low carry.
            // Blend across shoulders instead of switching both elbows on at the midpoint.
            const float rearGrip = held == kHalyard && p.vestMost >= 60.0f ? loose * (1.0f - offGun) * smooth(0.5f + 0.5f * out * p.side) : 0.0f;
            ahead += 0.18f * rearGrip;
            if (adjust.shoulderLift != 0.0f) lift += math::radians(adjust.shoulderLift);
            if (adjust.shoulderForward != 0.0f) ahead += math::radians(adjust.shoulderForward);
            if (starting) b.shoulderUp[s].put(lift), b.shoulderForward[s].put(ahead);
            const vec3 shoulder = chest.point(shoulderAt(rest, b.shoulderUp[s].to(lift, 24.0f, 0.8f, dt), b.shoulderForward[s].to(ahead, 24.0f, 0.8f, dt), out) + (solid ? b.shoulderYields[s].move : vec3(0.0f)));

            b.holdsGun[s] = math::saturate(onGun * (trigger > 0.5f ? 1.0f : 1.0f - smooth(2.0f * handling)));
            b.shoulderAtChest[s] = glm::inverse(chest.turn) * (shoulder - chest.at);
            b.reached[s] = trigger < 0.5f && onGun > 0.9f && handling < 0.1f ? glm::length(hand.at - shoulder) : 0.0f;

            if (trigger < 0.5f) b.toolReached = b.toolAway <= 0.0f && b.hang <= 0.0f ? glm::length(hand.at - shoulder) : 0.0f;

            // --- The arm ---
            ArmAsk ask;
            ask.shoulder = shoulder, ask.chest = chest.turn, ask.middle = chest.at, ask.hand = hand;
            ask.out = out, ask.upper = kUpperArm, ask.lower = kForearm;
            // Elbows hang, a little outward; the arm that goes straight up or down has them out to the side.
            const vec3 armTo = glm::inverse(chest.turn) * safeNormal(hand.at - shoulder, vec3(0, -1, 0));
            const float upright = armTo.y * armTo.y;
            ask.elbow = vec3(out * (0.42f - 0.16f * shoulderedNow * trigger - 0.30f * loose * trigger * onGun + 0.6f * upright), -1.0f + 0.8f * upright, 0.35f + 0.5f * upright);
            const float level = 1.0f - smooth((upright - 0.35f) / 0.35f); // straight down means nothing to an arm that hangs
            ask.elbow += vec3(0.0f, -0.10f * effort * std::cos(2.0f * cycle - 2.6f), 0.12f * swing * out) * run;
            { // in a reload the key poses say
                const vec3 key = math::lerp(works.free, works.grip, trigger);
                ask.elbow = math::lerp(ask.elbow, key * vec3(out, 1.0f, 1.0f), handling), ask.hang += (2.0f + 4.0f * trigger) * handling + 3.0f * loose * trigger * onGun;
            }
            ask.elbow = math::lerp(ask.elbow, vec3(out * 0.08f, -1.0f, 0.12f), shoulderedNow * trigger * level), ask.hang += 7.0f * shoulderedNow * trigger * level; // under the gun
            if (!isPistol(held)) ask.elbow = math::lerp(ask.elbow, vec3(out, -1.0f - 0.12f * swing * out, 0.30f), smooth(b.sprint) * trigger * onGun);
            else ask.elbow = math::lerp(ask.elbow, runningArm(out, 0.55f * arm, b.sprint, 1.52f).elbow, smooth(b.sprint) * trigger * onGun * (1.0f - handling)); // in one hand it runs with the arm, close to the ribs
            const float drive = freeRun * math::lerp(running, 1.0f, naturalArm);
            ask.elbow = math::lerp(ask.elbow, elbowDrive, drive), ask.hang += 3.0f * drive; // it drives back, not out to the side
            ask.elbow += vec3(0.5f * out, 0.0f, 0.0f) * std::max(b.air, 0.0f);
            ask.elbow = math::lerp(ask.elbow, glm::inverse(chest.turn) * (lookTurn * vec3(out * 0.22f, -0.7f, 0.65f)), balances);
            ask.elbow = math::lerp(ask.elbow, vec3(out * 0.75f, 0.10f, 0.65f), smooth(plants) * smooth(0.5f - 2.5f * armTo.y)); // it pushes: the elbow behind and out, over the hand
            ask.elbow = math::lerp(ask.elbow, vec3(out, -0.25f, 0.25f), tuck * freeHand), ask.hang += 14.0f * tuck * freeHand; // round over the ground it is out at the side all the way
            if (fluid) { // the free arm in a slide: out over the ground, bent a little, however the back rocks
                const float slides = b.slide * (1.0f - smooth(b.getUp.at)) * freeHand * (1.0f - reloadTilt) * (1.0f - p.aim) * loose;
                ask.elbow = math::lerp(ask.elbow, vec3(out, -0.30f, 0.55f), slides), ask.hang += 14.0f * slides;
            }
            if ((held == kHalyard || held == kKeelson) && trigger > 0.5f && offGun < 0.5f) { // it stands right behind the grip
                const vec3 at = b.models[hand0].origin + vec3(0.0f, 0.0f, 0.265f);
                ask.clear[0] = gun.point(at + vec3(0, -0.06f, 0)), ask.clear[1] = gun.point(at + vec3(0, -0.18f, 0)), ask.room = 0.08f;
            }
            if (adjust.elbowFlare != 0.0f) ask.elbow = glm::angleAxis(-out * math::radians(adjust.elbowFlare), armTo) * ask.elbow;
            if (solid) ask.solid = &gunsNow, ask.upperThick = b.upperThick[s], ask.foreThick = b.foreThick[s];
            if (rearGrip > 0.0f) {
                ask.elbow.x += out * 0.48f * rearGrip;
                ask.elbow.z += 0.30f * rearGrip;
            }
            if (starting) b.arms[s].fresh = true;
            const ArmPose arm1 = solveArm(ask, b.arms[s], dt);
            j[s ? kArmR : kArmL] = {(shoulder + arm1.elbow) * 0.5f, arm1.upper};
            j[s ? kForeR : kForeL] = {(arm1.elbow + arm1.wrist) * 0.5f, arm1.fore};
            j[s ? kHandR : kHandL] = {arm1.wrist, arm1.hand};
            b.search.drawn(static_cast<int>(s), arm1.wrist + arm1.hand * palmOf(out), arm1.hand, b.visible ? 1.0f : 0.0f);
        }
    }
    for (const int s : {0, 1}) {
        if (grasping) break;
        const float out = s ? 1.0f : -1.0f;
        const vec3 shoulder = chest.point({out * kShoulderWidth, -0.025f, 0});
        const float trigger = s ? 1.0f - left : left;
        vec3 hand = math::lerp(support, gripAt, smooth(trigger));
        // Free of the gun: by the sides.
        const vec3 side = chest.point({out * 0.27f, -0.48f, -0.10f});
        hand = math::lerp(hand, side, offGun);
        // One hand on the ledge for a low climb, both for a high one.
        const float c = b.climbed;
        const vec3 ledge = p.feet + lookF * 0.42f + lookR * (out * 0.24f) + vec3(0, math::lerp(1.75f, 0.35f, smooth(c)), 0);
        const float holds = b.climb * (1.0f - smooth((c - 0.75f) / 0.25f)) * (p.gunLowered ? 1.0f : 1.0f - trigger);
        hand = math::lerp(hand, ledge, holds);
        // The free hand balances a slide.
        hand = math::lerp(hand, chest.point({out * 0.42f, -0.36f, 0.22f}), b.slide * (1.0f - trigger) * (1.0f - reloadTilt) * (1.0f - p.aim) * 0.9f);
        // Breaststroke.
        const float stroke = b.clock * (1.6f + 1.4f * b.speed), open = 0.5f - 0.5f * std::cos(stroke);
        hand = math::lerp(hand, chest.point({out * (0.10f + 0.42f * open), 0.42f - 0.36f * open, -0.16f}), b.swim);
        // The line gun, and hanging from a line.
        hand = math::lerp(hand, tool.point(math::lerp(lineGunFront().at, gunGrasps(kScupper).grip.at, smooth(trigger))), smooth(1.0f - b.toolAway));
        if (b.hang > 0.0f) hand = math::lerp(hand, math::lerp(lineHold(p.feet, line, false, out, lookR).at, lineHold(p.feet, line, true, out, lookR).at, b.onBar), smooth(b.hang));
        hand = math::lerp(hand, chest.point({out * 0.48f, -0.30f, 0.02f}), b.down);
        // Bandaging: the left arm held out in front, the right hand going round it.
        if (b.bandage > 0.0f) {
            const float round = b.clock * 9.0f;
            const vec3 held = chest.point({0.02f, -0.24f, -0.36f});
            const vec3 wrapping = s == 0 ? held : j[kForeL].at + chest.turn * vec3(0.05f, 0.0f, 0.0f) + chest.turn * vec3(0.02f, 0.11f * std::sin(round), 0.11f * std::cos(round));
            hand = math::lerp(hand, wrapping, smooth(b.bandage));
        }

        if (s == 1 && b.stim > 0.0f) hand = math::lerp(hand, j[kThighR].point({0.15f, 0.08f, -0.05f}), smooth(b.stim));

        // Elbows point down, and outward when the arm itself goes straight up or down; they swing round, never flip.
        const vec3 armTo = glm::inverse(chest.turn) * safeNormal(hand - shoulder, vec3(0, -1, 0));
        const float upright = armTo.y * armTo.y;
        vec3 point(out * (0.55f + 0.9f * upright), -1.0f + 0.8f * upright, 0.35f + 0.25f * swing * out);
        if (handling > 0.0f && !isPistol(held)) point += vec3(1.1f * out, 0.45f, 0.0f) * (handling * smooth(trigger)); // out of the magazine's way
        point = safeNormal(point - armTo * glm::dot(point, armTo), vec3(out, 0, 0));
        vec3& kept = b.elbows[static_cast<size_t>(s)];
        kept = safeNormal(math::damp(kept, point, 22.0f, dt), point);
        const vec3 elbow = chest.turn * kept;
        Bend arm = reach(shoulder, hand, elbow, kUpperArm, kForearm);
        if (b.hand > 0.0f && fresh) { // the hand goes on in the forearm's line, so it is a longer forearm
            arm = reach(shoulder, hand, elbow, kUpperArm, kForearm + b.hand);
            arm.end = arm.middle + safeNormal(arm.end - arm.middle, vec3(0, -1, 0)) * kForearm;
        } else if (b.hand > 0.0f) // the wrist stops short of what the palm closes round
            for (int i = 0; i < 3; ++i) arm = reach(shoulder, hand - safeNormal(arm.end - arm.middle, vec3(0, -1, 0)) * b.hand, elbow, kUpperArm, kForearm);
        const vec3 front = chest.turn * vec3(0, 0, -1) + chest.turn * vec3(0, 0.3f, 0);
        j[s ? kArmR : kArmL] = limb(shoulder, arm.middle, front);
        j[s ? kForeR : kForeL] = limb(arm.middle, arm.end, front);
        j[s ? kHandR : kHandL] = {arm.end, j[s ? kForeR : kForeL].turn};
    }
    vec3 partMoved(0.0f);
    if (changing) { // in the palm, wherever the arm got to
        partMoved = math::lerp(partAt, palmPoint(offHand) - partGrip, std::max(swap.away, 0.0f) * swap.hand) - slotAt;
    }
    Frame& magazine = j[kMagazine];
    magazine = {magazineAt, gun.turn};
    if (fresh) {
        const vec3 palm = palmPoint(offHand);
        const vec3 grab = fitOf(static_cast<size_t>(b.magazineOf)).palm;
        const quat ofGun = j[static_cast<size_t>(kGun0) + static_cast<size_t>(b.magazineOf)].turn;
        if (p.load.active && p.load.shells) magazine = {palm, gun.turn};
        else if (p.load.active && !lost) {
            // In the palm, wherever the arm really got to; under the gun it is the gun that says where.
            const float free = smooth(4.0f * script.carried);
            magazine = {math::lerp(carriedMagazine.at, palm - carriedMagazine.turn * grab * (fluid ? magazineSize : 1.0f), free), carriedMagazine.turn};
            b.looseTurn = glm::inverse(ofGun) * magazine.turn;
        } else if (b.magazineInHand) {
            const quat turn = glm::normalize(ofGun * b.looseTurn);
            magazine = {palm - turn * grab, turn};
        } else magazine = lastSeen;
    } else if (withMagazine > 0.0f) {
        magazine.at = palmPoint(offHand) + gun.turn * vec3(0, 0.05f, 0); // in the palm
    }

    // --- On a line ---
    // You hang from the hands: behind them while it speeds up, ahead as it brakes, from side to side hand over hand.
    {
        const vec3 way = safeNormal(vec3(line.way.x, 0.0f, line.way.z), vec3(0, 0, -1));
        const float hangs = st == MoveState::Hang ? 1.0f : 0.0f, steps = (1.0f - b.onBar) * std::sin(5.0f * line.along);
        b.swingAlong.to(hangs * math::clamp(-0.030f * glm::dot(p.velocity, way) - 0.028f * glm::dot(gain, way), -0.50f, 0.50f), 4.2f, 0.32f, dt);
        b.swingAside.to(hangs * 0.10f * steps, 6.0f, 0.6f, dt);
        if (b.hang > 0.001f) {
            const vec3 top = p.feet + vec3(0, line.hangs, 0);
            const float share = smooth(b.hang);
            const quat turn = glm::angleAxis(-share * b.swingAlong.at, glm::cross(math::kUp, way)) * glm::angleAxis(share * b.swingAside.at, way);
            const quat head = j[kHeadJ].turn;
            for (Frame& f : j) f = {top + turn * (f.at - top), glm::normalize(turn * f.turn)};
            j[kHeadJ].turn = glm::slerp(j[kHeadJ].turn, head, 0.7f); // the eyes stay level
        }
    }

    // --- Once round, the old way ---
    // The whole tucked figure turns about its middle, and is set on the ground by its lowest point.
    if (rolling && !fluid) {
        const float turned = math::kTau * smooth((p.roll - 0.05f) / 0.83f);
        const quat over = glm::angleAxis(turned, safeNormal(glm::cross(math::kUp, p.rollDirection), vec3(1, 0, 0)));
        const vec3 centre = p.feet + vec3(0, 0.42f, 0);
        for (Frame& f : j) f = {centre + over * (f.at - centre), glm::normalize(over * f.turn)};
        float lowest = 1e9f;
        auto under = [&](const vec3& at, float radius) { lowest = std::min(lowest, at.y - radius); };
        under(j[kHeadJ].point({0, 0.14f, 0.0f}), 0.14f);
        under(j[kChestJ].point({0, -0.02f, 0.24f}), 0.07f);
        under(j[kChestJ].point({0, -0.33f, 0.24f}), 0.07f);
        under(j[kPelvisJ].at, 0.10f);
        for (const Joint k : {kFootL, kFootR}) under(j[k].at, kAnkle);
        for (const Joint k : {kShinL, kShinR}) under(j[k].point({0, 0.5f * b.shin, 0}), 0.07f);
        const float up = p.feet.y - lowest;
        for (Frame& f : j) f.at.y += up > 0.0f ? up : up * tuck;
        m_muzzle = j[static_cast<size_t>(kGun0 + held)].point({0.0f, 0.0f, -shape.muzzle});
    }

    if (b.switching > 0.0f) // from the old way to the new one, or back: over to it, no jump
        for (size_t i = 0; i < j.size(); ++i) j[i] = Frame::mix(j[i], {b.before[i].at + p.feet, b.before[i].turn}, smooth(b.switching));
    for (size_t i = 0; i < j.size(); ++i) b.drawn[i] = {j[i].at - p.feet, j[i].turn};

    // --- Place the pieces ---
    // Close to the camera the figure turns glassy, then goes.
    const float fade = p.fadeDistance > 0.0f ? math::saturate((p.cameraDistance - 0.45f * p.fadeDistance) / (0.55f * p.fadeDistance)) : 1.0f;
    const bool shown = b.visible && fade > 0.02f;
    for (const Impl::Piece& piece : b.pieces) {
        Frame f = j[static_cast<size_t>(piece.joint)];
        const bool ofHeld = piece.magazineOf >= 0 && piece.magazineOf == gunLike(held);
        if (piece.magazineOf >= 0 && (!ofHeld || withMagazine <= 0.0f)) { // in its own gun
            const size_t g = static_cast<size_t>(piece.magazineOf);
            f = j[static_cast<size_t>(kGun0) + g];
            f.at = f.point(b.shapes[g].magazine);
        }
        Transform& t = world.get<Transform>(piece.entity);
        t.position = f.point(piece.at);
        if (grasping && piece.bandage && piece.joint == kHandR) t.position = f.point({-0.060f, -0.085f, 0.0f}); // the roll, in the palm
        t.rotation = glm::normalize(f.turn * piece.turn);
        t.scale = piece.size;
        if (auto* mr = world.tryGet<MeshRenderer>(piece.entity)) {
            const bool shell = piece.magazineOf == kScupper && withMagazine <= 0.0f; // shells only show in the hand
            const int gun = ofHeld ? held : piece.magazineOf >= 0 ? piece.magazineOf : static_cast<int>(piece.joint) - static_cast<int>(kGun0);
            if (piece.strap && gun >= 0) { // shut round it once it is there
                const auto n = static_cast<size_t>(gun);
                mr->visible = shown && p.has[n] && gun != held && b.outEased[n].at > 0.96f && b.models[n].root != kNullEntity;
                mr->material.color.a = fade;
                if (piece.strap == 2) t.position = f.point(piece.at * vec3(b.slot[n] == 0 ? -1.0f : 1.0f, 1.0f, 1.0f));
                continue;
            }
            const bool has = gun < 0 || gun >= kWeaponCount || p.has[static_cast<size_t>(gun)];
            mr->visible = shown && has && (piece.fresh ? shellInHand : !shell) && (!piece.bandage || b.bandage > 0.5f) && (piece.holster < 0 || holsters[static_cast<size_t>(piece.holster)]) && (!piece.stim || (b.stim > 0.3f && p.stim > 0.10f && p.stim < 0.93f));
            mr->material.color.a = fade;
        }
    }
    m_tool = {tool.at, glm::normalize(tool.turn), shown && p.hasTool ? fade : 0.0f, 1.0f - b.toolAway};
    if (b.body != kNullEntity) {
        world.get<RobotModel>(b.body).opacity = shown ? fade : 0.0f;
        const auto place = [&](Entity e, const vec3& at, const quat& turn) { world.get<Transform>(e) = Transform{at, glm::normalize(turn)}; };
        place(b.body, p.feet, quat(1, 0, 0, 0));
        std::array<JointFrame, Rig::kMain> main;
        for (size_t i = 0; i < b.bones.size(); ++i) {
            const Impl::Bone& bone = b.bones[i];
            const Frame& f = j[static_cast<size_t>(bone.joint)];
            place(bone.entity, f.point(bone.at), f.turn * bone.rest);
            main[i] = {f.point(bone.at), glm::normalize(f.turn * bone.rest)};
        }
        for (size_t n = 0; n < b.worn.size(); ++n) {
            const Entity e = b.worn[n];
            if (e == kNullEntity) continue;
            const bool on = Impl::wears(p, static_cast<int>(n));
            RobotModel& gear = world.get<RobotModel>(e);
            gear.opacity = shown && on ? fade : 0.0f;
            // Plates that have taken hits look it: black where it struck, all over once they are spent.
            if (n == Impl::Vest50 || n == Impl::Vest75)
                for (RobotModel::Look& look : gear.looks) look.scorch = p.vestMost > 0.0f ? 0.75f * (1.0f - math::saturate(p.vest / p.vestMost)) : 0.0f;
            // A vest takes the place of the plates on the chest, the soft boots that of the boots.
            const char* under = n == Impl::Vest50 || n == Impl::Vest75 ? "body_torso" : n == Impl::QuietBoots ? "body_boots" : nullptr;
            if (under && (on || n != Impl::Vest75)) b.bare(under, on);
            place(e, p.feet, quat(1, 0, 0, 0));
        }
        if (b.rig.ready()) {
            for (size_t i = 0; i < shapes.size(); ++i) { // they open and close in a moment, never at once
                HandBends& h = b.life.hands[i];
                const float quick = grasping && !starting ? 1.0f - std::exp(-24.0f * dt) : 1.0f;
                HandBends to = HandBends::from(shapes[i]);
                if (solid && grasping && b.gunSolid[hand0].shape()) {
                    const bool trigger = i != offHand;
                    for (int f = 0; f < HandBends::kFingers; ++f) {
                        std::array<float, 3>& most = to.of[static_cast<size_t>(f)];
                        // On a gun each finger closes as far as it can.
                        if (!(trigger && f == 0))
                            for (float& m1 : most) m1 = math::lerp(m1, std::min(1.5f * m1 + 0.15f, 1.85f), b.holdsGun[i]);
                        most = b.closed(f, i, main[Rig::HandL + i], most, b.gunSolid[hand0]);
                    }
                }
                for (size_t f = 0; f < h.of.size(); ++f)
                    for (size_t n = 0; n < 3; ++n) h.of[f][n] = math::lerp(h.of[f][n], to.of[f][n], quick);
            }
            if (fluid) {
                // The pack is heavy and tied on, the pouches are light, the hose is a hose.
                static constexpr Dangling::Nature kPackNature{15.0f, 0.38f, {0.34f, 0.24f, 0.20f}, 0.13f, 0.11f}, kPouchNature{13.0f, 0.22f, {0.40f, 0.95f, 0.95f}, 0.40f, 0.30f};
                const Frame &back = j[kChestJ], &belt = j[kPelvisJ];
                b.life.pack = b.packSwing.step(back.at, back.turn, kPackNature, starting, dt);
                for (const int s : {0, 1}) b.life.pouches[static_cast<size_t>(s)] = b.pouchSwing[static_cast<size_t>(s)].step(belt.point({s ? kHipWidth : -kHipWidth, 0, 0}), belt.turn, kPouchNature, starting, dt);
                b.hoseSwing.step(back.at, back.turn, kPackNature, starting, dt);
                for (int i = 0; i < 3; ++i) {
                    Weight& lag = b.hoseLag[static_cast<size_t>(i)];
                    lag.speed -= 0.30f * b.hoseSwing.pushed()[i];
                    b.life.hose[i] = 0.030f * std::tanh(lag.to(0.0f, 14.0f, 0.25f, dt) / 0.030f);
                }
            } else b.life.pack = b.life.pouches[0] = b.life.pouches[1] = quat(1, 0, 0, 0), b.life.hose = vec3(0.0f);
            const auto more = b.rig.solve(main, b.life);
            for (size_t i = 0; i < more.size(); ++i) place(b.more[i], more[i].at, more[i].turn);
            const auto own = b.rig.solveOwn(main, more, b.life);
            for (size_t i = 0; i < own.size(); ++i) place(b.ownNodes[i], own[i].at, own[i].turn);
        } else place(b.spine, j[kPelvisJ].point({0.0f, 0.16f, 0.0f}), glm::slerp(j[kPelvisJ].turn, j[kChestJ].turn, 0.5f));
    }
    for (size_t g = 0; g < b.models.size(); ++g) {
        const Impl::GunModel& drawn = b.models[g];
        if (drawn.root == kNullEntity) continue;
        if (!p.has[g] && m_gunFrames[g].opacity <= 0.0f && static_cast<int>(g) >= kYardGuns) continue; // not there, and out of sight already
        const float opacity = shown && p.has[g] ? fade : 0.0f;
        world.get<RobotModel>(drawn.root).opacity = m_leaveGuns ? 0.0f : opacity;
        const auto matrix = [&](const Frame& f, const vec3& moved) { return glm::translate(mat4(1.0f), f.point(drawn.point(moved))) * glm::mat4_cast(f.turn) * glm::scale(mat4(1.0f), vec3(1.0f, 1.0f, drawn.length)); };
        const auto place = [&](Entity e, const mat4& at) { world.get<Transform>(e) = Transform::fromMatrix(at); };
        const Frame f = j[static_cast<size_t>(kGun0) + g];
        const bool mine = static_cast<int>(g) == held;
        // The action jumps back with the shot and closes again.
        const float open = mine ? bump(p.sinceShot, -0.01f, 0.02f, 0.04f, 0.11f) : 0.0f;
        const float back = !fresh ? open : std::max(open, mine && p.load.active ? action : p.load.open[g] ? (mine ? smooth(p.sinceShot / 0.02f) : 1.0f) : 0.0f);
        const bool moving = fresh ? static_cast<int>(g) == b.magazineOf && !p.load.shells : mine && withMagazine > 0.0f;
        const Frame loaded = moving ? Frame{magazine.at - magazine.turn * b.shapes[g].magazine, magazine.turn} : f;
        GunFrame& out = m_gunFrames[g];
        out = {matrix(f, vec3(0.0f)), matrix(f, vec3(0.0f, 0.0f, fitOf(g).slide * back)), matrix(loaded, vec3(0.0f)), opacity};
        if (fresh) out.magazineSize = static_cast<int>(g) == b.magazineOf ? magazineSize : p.load.out[g] ? 0.0f : 1.0f;
        if (mine && changing) out.change = p.change, out.changing = p.changing, out.carried = partMoved;
        place(drawn.root, out.body);
        place(drawn.action, out.action * drawn.actionRest);
        place(drawn.magazine, out.magazine * drawn.magazineRest);
        if (out.magazineSize < 0.999f) world.get<Transform>(drawn.magazine).scale = vec3(std::max(out.magazineSize, 1e-3f)); // one of nothing can't be turned
    }
}

} // namespace wl
