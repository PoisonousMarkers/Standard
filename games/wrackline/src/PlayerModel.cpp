#include "PlayerModel.h"
#include <algorithm>
#include <array>

namespace wl {

namespace {

// Proportions, metres. Feet at 0, top of the helmet at 1.80.
constexpr float kPelvis = 1.0f, kThigh = 0.455f, kShin = 0.455f, kAnkle = 0.09f, kHipWidth = 0.105f;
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

enum Joint { kPelvisJ, kChestJ, kHeadJ, kThighL, kThighR, kShinL, kShinR, kFootL, kFootR, kArmL, kArmR, kForeL, kForeR, kHandL, kHandR,
             kGun0, kGun1, kGun2, kMagazine, kJointCount };

// Where hands and magazine go on each gun, in its own space: the origin is the shoulder end,
// the barrel runs down -Z to gunLength().
struct GunShape {
    vec3 grip, front, magazine;
};
constexpr std::array<GunShape, kWeaponCount> kGunShapes{{
    {{0.0f, -0.105f, -0.27f}, {0.0f, -0.055f, -0.56f}, {0.0f, -0.10f, -0.40f}},  // Halyard
    {{0.0f, -0.10f, -0.20f}, {0.0f, -0.075f, -0.50f}, {0.0f, -0.07f, -0.33f}},   // Scupper
    {{0.0f, -0.085f, -0.24f}, {-0.02f, -0.095f, -0.25f}, {0.0f, -0.14f, -0.235f}}, // Bodkin
}};

} // namespace

struct PlayerModel::Impl {
    struct Piece {
        Entity entity = kNullEntity;
        Joint joint = kPelvisJ;
        vec3 at{0.0f}, size{1.0f};
        quat turn{1.0f, 0.0f, 0.0f, 0.0f};
        int magazineOf = -1; // shown with this gun only
        bool bandage = false; // shown while using one
    };
    World* world = nullptr;
    std::vector<Piece> pieces;
    bool visible = true, fresh = true;

    // Eased between frames.
    float hips = 0.0f, chest = 0.0f, speed = 0.0f, forwardSpeed = 0.0f, sideSpeed = 0.0f;
    float sprint = 0.0f, air = 0.0f, slide = 0.0f, climb = 0.0f, roll = 0.0f, bandage = 0.0f, swim = 0.0f, stowed = 0.0f, down = 0.0f, still = 1.0f;
    float clock = 0.0f, rise = 0.0f;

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
        pieces.push_back({e, j, at, size, turn, magazineOf, false});
    }
};

void PlayerModel::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    const MeshRef &box = art.cube, &ball = art.sphere, &tube = art.cylinder;
    const quat along = rx(-0.5f * math::kPi); // a tube's length down -Z
    auto add = [&](Joint j, const MeshRef& mesh, const vec3& at, const vec3& size, const vec3& colour, const quat& turn = quat(1, 0, 0, 0),
                   float metallic = 0.0f, float glow = 0.0f, int magazineOf = -1) { b.part(art, j, mesh, at, size, colour, turn, metallic, glow, magazineOf); };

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
    // Using a bandage: the roll in one hand, the turns of cloth on the other arm.
    const vec3 cloth = color::hex(0xe9e4d4);
    add(kHandR, tube, {0, -0.10f, -0.02f}, {0.075f, 0.07f, 0.075f}, cloth, rz(0.5f * math::kPi));
    b.pieces.back().bandage = true;
    add(kForeL, box, {0, -0.02f, 0}, {0.10f, 0.15f, 0.11f}, cloth);
    b.pieces.back().bandage = true;
}

void PlayerModel::setVisible(bool visible) {
    if (!m) return;
    m->visible = visible;
    if (!visible)
        for (const Impl::Piece& p : m->pieces)
            if (auto* mr = m->world->tryGet<MeshRenderer>(p.entity)) mr->visible = false;
}

void PlayerModel::pose(const PlayerPose& p, float dt) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;

    // --- What the body is doing, eased ---
    const vec3 flat(p.velocity.x, 0.0f, p.velocity.z);
    const vec3 lookF = yawForward(p.yaw), lookR = yawRight(p.yaw);
    const float speed = glm::length(flat), ahead = glm::dot(flat, lookF), across = glm::dot(flat, lookR);
    const MoveState st = p.alive ? p.state : MoveState::Ground;
    auto ease = [&](float& v, float to, float sharpness) { v = b.fresh ? to : math::damp(v, to, sharpness, dt); };
    ease(b.speed, speed, 14.0f);
    ease(b.forwardSpeed, ahead, 10.0f);
    ease(b.sideSpeed, across, 10.0f);
    ease(b.sprint, p.sprinting && st == MoveState::Ground ? 1.0f : 0.0f, 12.0f);
    ease(b.air, st == MoveState::Air ? 1.0f : 0.0f, 14.0f);
    ease(b.slide, st == MoveState::Slide ? 1.0f : 0.0f, 16.0f);
    ease(b.climb, st == MoveState::Climb ? 1.0f : 0.0f, 20.0f);
    ease(b.roll, st == MoveState::Roll ? 1.0f : 0.0f, 22.0f);
    ease(b.bandage, p.bandage < 1.0f && p.alive ? 1.0f : 0.0f, 12.0f);
    ease(b.swim, st == MoveState::Swim ? 1.0f : 0.0f, 8.0f);
    ease(b.stowed, p.gunLowered || !p.alive ? 1.0f : 0.0f, 14.0f);
    ease(b.down, p.alive ? 0.0f : 1.0f, 7.0f);
    ease(b.still, speed < 0.35f && st == MoveState::Ground ? 1.0f : 0.0f, 10.0f);
    ease(b.rise, p.velocity.y, 12.0f);
    b.clock += dt;
    // A roll: into a ball, once round, out of it again.
    const bool rolling = st == MoveState::Roll;
    const float tuck = rolling ? bump(p.roll, 0.0f, 0.20f, 0.72f, 1.0f) : 0.0f;
    const bool backwards = rolling && glm::dot(p.rollDirection, lookF) < -0.35f;

    // Hips turn toward the way you walk, up to a point; walking back they turn the other way.
    float hipsTo = p.yaw;
    if (speed > 0.35f) {
        float travel = wrap(std::atan2(-flat.x, -flat.z) - p.yaw);
        if (ahead < -0.25f * speed) travel = wrap(travel + math::kPi);
        hipsTo += math::clamp(travel, -0.85f, 0.85f);
    }
    if (st == MoveState::Slide) hipsTo = std::atan2(-p.slideDirection.x, -p.slideDirection.z);
    if (rolling) {
        const vec3 front = backwards ? -p.rollDirection : p.rollDirection;
        hipsTo = std::atan2(-front.x, -front.z);
    }
    if (b.fresh) b.hips = hipsTo;
    b.hips = wrap(b.hips + wrap(hipsTo - b.hips) * (1.0f - std::exp((rolling ? -28.0f : -11.0f) * dt)));
    b.fresh = false;

    const float land = 1.0f - std::max({b.air, b.slide, b.climb, b.swim, b.down});
    const float ground = math::saturate(land);
    const float walk = ground * math::saturate(b.speed / 1.2f) * (1.0f - b.roll);
    const vec3 along = speed > 0.2f ? flat / speed : yawForward(b.hips);
    const float strideLength = 0.55f + 0.18f * b.speed; // as in PlayerMotor
    const float phase = p.stride / math::kTau;          // 0..1, two steps

    std::array<Frame, kJointCount> j;
    const quat hipsTurn = ry(b.hips), lookTurn = ry(p.yaw);

    // --- Pelvis ---
    float height = math::lerp(kPelvis, 0.49f, p.crouch);
    const float bounce = std::cos(phase * 2.0f * math::kTau);
    height += walk * (-0.025f - 0.012f * b.speed / 4.4f + bounce * (0.012f + 0.006f * b.speed / 4.4f));
    height += b.still * ground * 0.004f * std::sin(b.clock * 1.9f);
    height = math::lerp(height, 0.30f, b.slide);
    height = math::lerp(height, 0.92f, b.climb);
    height = math::lerp(height, 1.02f, b.swim);
    height = math::lerp(height, 0.16f, b.down);
    height = math::lerp(height, 0.30f, tuck);
    const float leanForward = walk * (0.02f * b.forwardSpeed) + 0.16f * b.sprint + 0.16f * p.crouch * ground; // radians
    const float leanSide = walk * (-0.022f * b.sideSpeed);
    Frame& pelvis = j[kPelvisJ];
    pelvis.at = p.feet + vec3(0, height, 0) + yawForward(b.hips) * (-0.5f * leanForward * kToShoulder - 0.05f * p.crouch * ground);
    pelvis.turn = hipsTurn * rz(leanSide * 0.5f + walk * 0.05f * std::sin(phase * math::kTau)) * rx(-0.5f * leanForward);
    pelvis.turn = glm::slerp(pelvis.turn, ry(b.hips) * rx(0.75f), b.slide);
    pelvis.turn = glm::slerp(pelvis.turn, lookTurn * rx(-1.05f), b.swim);
    pelvis.turn = glm::slerp(pelvis.turn, ry(b.hips) * rx(1.45f), b.down);
    pelvis.turn = glm::slerp(pelvis.turn, ry(b.hips) * rx(0.15f), tuck);

    // --- Chest and head ---
    const float pitchShare = 0.45f * p.pitch * (1.0f - std::max({b.swim, b.climb, b.down}));
    float twist = wrap(p.yaw - b.hips);
    twist = math::clamp(twist, -1.35f, 1.35f);
    const float sway = b.sprint * 0.22f * std::sin(phase * math::kTau);
    quat chestTurn = ry(b.hips + twist * 0.55f) * rx(-leanForward * 0.7f + 0.4f * pitchShare) * rz(leanSide);
    chestTurn = glm::slerp(chestTurn, ry(b.hips) * rx(0.14f), b.slide);
    chestTurn = glm::slerp(chestTurn, lookTurn * rx(-1.05f), b.swim);
    chestTurn = glm::slerp(chestTurn, lookTurn * rx(-0.25f), b.climb);
    chestTurn = glm::slerp(chestTurn, ry(b.hips) * rx(1.5f), b.down);
    chestTurn = glm::slerp(chestTurn, ry(b.hips) * rx(-0.95f), tuck); // curled over the knees
    Frame& chest = j[kChestJ];
    chest.at = pelvis.at + pelvis.turn * vec3(0, 0.16f, 0) + chestTurn * vec3(0, kToShoulder - 0.16f, 0);
    const quat upperFree = ry(p.yaw - p.side * 0.18f + sway) * rx(-leanForward + pitchShare) * rz(leanSide);
    chest.turn = glm::slerp(upperFree, chestTurn, std::max({b.slide * 0.55f, b.swim, b.climb, b.down, tuck}));

    Frame& head = j[kHeadJ];
    head.at = chest.point({0, 0.095f, -0.015f});
    const float cheek = p.aim * (1.0f - b.stowed);
    quat headTurn = ry(p.yaw) * rx(math::clamp(p.pitch, -0.9f, 0.9f) * 0.85f) * rz(-0.16f * cheek * p.side);
    headTurn = glm::slerp(headTurn, chest.turn * rx(0.9f), b.swim);
    headTurn = glm::slerp(headTurn, chest.turn, b.down);
    headTurn = glm::slerp(headTurn, chest.turn * rx(-0.75f), tuck);
    headTurn = glm::slerp(headTurn, ry(p.yaw) * rx(-0.45f), 0.8f * b.bandage); // looking at the arm
    head.turn = headTurn;
    head.at += head.turn * vec3(0.045f * p.side, -0.03f, -0.03f) * cheek;

    // --- Legs ---
    for (const int s : {0, 1}) {
        const float out = s ? 1.0f : -1.0f;
        const vec3 hip = pelvis.point({out * kHipWidth, -0.04f, 0});
        const vec3 hipsF = yawForward(b.hips), hipsR = yawRight(b.hips);
        const float ph = phase + (s ? 0.5f : 0.0f), t = ph - std::floor(ph);
        // Standing: feet a little apart. Crouched: one ahead, one behind on the toes.
        vec3 rest = hipsR * (out * (0.125f + 0.03f * p.crouch)) + hipsF * (s == (p.side > 0.0f ? 1 : 0) ? -0.07f - 0.17f * p.crouch : 0.07f + 0.15f * p.crouch);
        // Walking: on the ground for half the cycle, moving back exactly as fast as the body goes on.
        const float half = 0.5f * strideLength;
        float swing, lift;
        if (t < 0.5f) {
            swing = math::lerp(half, -half, t * 2.0f);
            lift = 0.0f;
        } else {
            const float u = t * 2.0f - 1.0f;
            swing = math::lerp(-half, half, smooth(u));
            lift = std::sin(u * math::kPi) * (0.07f + 0.026f * b.speed) + b.sprint * 0.14f * bump(u, 0.0f, 0.25f, 0.4f, 0.9f);
        }
        const vec3 step = hipsR * (out * 0.075f) + along * swing + vec3(0, lift, 0);
        vec3 foot = p.feet + math::lerp(rest, step, walk) + vec3(0, kAnkle, 0);
        vec3 knee = hipsF + hipsR * (out * (0.12f + 0.25f * p.crouch));
        float toe = walk * (t < 0.5f ? 0.55f * smooth((t - 0.3f) / 0.2f) : 0.7f * (1.0f - smooth((t - 0.5f) * 3.0f)) - 0.25f * bump(t, 0.75f, 0.9f, 0.95f, 1.0f)); // heel up
        if (s == (p.side > 0.0f ? 1 : 0)) toe += 0.8f * p.crouch * (1.0f - walk);

        const float ahead1 = s ? 1.0f : 0.0f; // the leg that goes first
        // In the air: leading knee up, the other trailing; both reach down when falling.
        const float falling = smooth((-b.rise - 0.5f) / 5.0f);
        const vec3 airFoot = hip + hipsF * math::lerp(ahead1 > 0.0f ? 0.20f : -0.30f, ahead1 > 0.0f ? 0.16f : -0.10f, falling) +
                             vec3(0, -math::lerp(ahead1 > 0.0f ? 0.48f : 0.66f, 0.76f, falling), 0) + hipsR * (out * 0.05f);
        foot = math::lerp(foot, airFoot, b.air);
        toe = math::lerp(toe, ahead1 > 0.0f ? 0.2f : 0.7f, b.air);
        // Sliding: one leg out ahead, the other folded under.
        const vec3 slideF = p.slideDirection, slideR = yawRight(b.hips);
        const vec3 slideFoot = ahead1 > 0.0f ? p.feet + slideF * 0.82f + slideR * 0.10f + vec3(0, 0.12f, 0) : p.feet + slideF * 0.18f - slideR * 0.24f + vec3(0, 0.10f, 0);
        foot = math::lerp(foot, slideFoot, b.slide);
        toe = math::lerp(toe, ahead1 > 0.0f ? -0.7f : 0.3f, b.slide);
        knee = math::lerp(knee, ahead1 > 0.0f ? vec3(0, 1, 0) + slideF * 0.2f : -slideR + vec3(0, 0.5f, 0) + slideF * 0.5f, b.slide);
        // Climbing: knees up in turn against the wall, then stand on it.
        const float c = p.climb, up = ahead1 > 0.0f ? bump(c, 0.10f, 0.45f, 0.75f, 1.0f) : bump(c, 0.35f, 0.75f, 0.85f, 1.05f);
        const vec3 climbFoot = p.feet + lookR * (out * 0.13f) + lookF * (0.04f + 0.22f * up) + vec3(0, kAnkle + 0.42f * up - 0.05f * (1.0f - up), 0);
        foot = math::lerp(foot, climbFoot, b.climb);
        toe = math::lerp(toe, 0.35f, b.climb);
        // Rolling: heels to the seat, knees to the chest.
        foot = math::lerp(foot, pelvis.at + hipsF * 0.20f + hipsR * (out * 0.10f) + vec3(0, -0.17f, 0), tuck);
        knee = math::lerp(knee, hipsF + vec3(0, 0.9f, 0) + hipsR * (out * 0.25f), tuck);
        toe = math::lerp(toe, 0.5f, tuck);
        // Swimming: a slow kick behind.
        const float kick = std::sin(b.clock * (3.0f + 2.0f * b.speed) + (s ? math::kPi : 0.0f));
        foot = math::lerp(foot, pelvis.point({out * 0.12f, -0.78f, 0.05f + 0.20f * kick}), b.swim);
        toe = math::lerp(toe, 1.7f, b.swim);
        foot = math::lerp(foot, p.feet + hipsF * (0.75f + 0.05f * out) + hipsR * (out * 0.22f) + vec3(0, 0.10f, 0), b.down);

        const Bend leg = reach(hip, foot, knee, kThigh, kShin);
        const vec3 shinFront = safeNormal(leg.middle - (hip + leg.end) * 0.5f, hipsF) + hipsF * 0.4f;
        j[s ? kThighR : kThighL] = limb(hip, leg.middle, shinFront);
        j[s ? kShinR : kShinL] = limb(leg.middle, leg.end, shinFront);
        Frame& f = j[s ? kFootR : kFootL];
        f.at = leg.end;
        f.turn = ry(b.hips - out * 0.12f * (1.0f - walk)) * rx(-toe);
        f.at.y += 0.10f * std::max(toe, 0.0f) * (1.0f - std::max({b.air, b.swim, b.slide, b.climb, tuck})); // on the toes: heel and ankle rise
        if (b.swim > 0.0f) f.turn = glm::slerp(f.turn, pelvis.turn * rx(-0.9f), b.swim);
    }

    // --- Guns ---
    const bool swapping = p.swap < 1.0f;
    const int held = swapping && p.swap > 0.5f ? p.nextWeapon : p.weapon;
    // 0 in the hands, 1 where it is carried.
    const float swapAway = swapping ? 1.0f - std::abs(p.swap * 2.0f - 1.0f) : 0.0f;
    const float away = std::max(smooth(swapAway), smooth(b.stowed));
    const bool reloading = p.reload < 1.0f;
    const float reloadTilt = reloading ? bump(p.reload, 0.0f, 0.12f, 0.86f, 1.0f) : 0.0f;

    const Frame ready{p.gun.grip, facing(p.gun.direction, math::kUp)};
    // Sprinting: across the chest, muzzle down to the off side.
    const float pump = std::sin(phase * math::kTau);
    const Frame lowered{chest.point({0.13f * p.side + 0.02f * pump, -0.10f - 0.02f * std::abs(pump), -0.16f}), chest.turn * ry(0.95f * p.side) * rx(-0.55f)};
    const Frame tilted{ready.at - math::kUp * 0.035f + yawForward(p.yaw) * 0.02f, ready.turn * rx(0.22f) * rz(-0.55f * p.side)};
    Frame inHands = Frame::mix(ready, tilted, reloadTilt);
    inHands = Frame::mix(inHands, lowered, std::max(smooth(b.sprint) * (1.0f - reloadTilt), tuck));
    // Kick: straight back, muzzle a touch up.
    inHands.at -= p.gun.direction * (0.04f * p.kick);
    inHands.turn = inHands.turn * rx(0.035f * p.kick);

    const std::array<Frame, kWeaponCount> carried{{
        {chest.point({-0.13f, 0.16f, 0.325f}), chest.turn * rz(0.42f) * rx(-0.5f * math::kPi) * rz(0.5f * math::kPi)},
        {chest.point({0.15f, 0.10f, 0.345f}), chest.turn * rz(-0.42f) * rx(-0.5f * math::kPi) * rz(0.5f * math::kPi)},
        {pelvis.point({0.20f, 0.16f, 0.02f}), pelvis.turn * rx(-0.5f * math::kPi + 0.15f)},
    }};
    for (int g = 0; g < kWeaponCount; ++g) {
        const size_t i = static_cast<size_t>(g);
        j[static_cast<size_t>(kGun0 + g)] = g == held ? Frame::mix(inHands, carried[i], away) : carried[i];
    }
    const Frame gun = j[static_cast<size_t>(kGun0 + held)];
    const GunShape& shape = kGunShapes[static_cast<size_t>(held)];
    m_muzzle = gun.point({0.0f, 0.0f, -gunLength(held)});

    // --- Arms ---
    // The hand on the trigger is the one on the shoulder's side; they trade places in a swap.
    const float left = math::saturate(0.5f - 0.5f * p.side);
    const vec3 pouch = pelvis.point({-0.20f * p.side, 0.02f, -0.06f});
    const vec3 magazineAt = gun.point(shape.magazine);
    vec3 support = gun.point(shape.front);
    float withMagazine = 0.0f;
    if (reloading) {
        const float t = p.reload;
        const float atGun = bump(t, 0.05f, 0.18f, 0.25f, 0.42f) + bump(t, 0.52f, 0.72f, 0.82f, 0.95f);
        const float atPouch = bump(t, 0.25f, 0.42f, 0.52f, 0.72f);
        const float rest = math::saturate(1.0f - atGun - atPouch);
        support = support * rest + (magazineAt + gun.turn * vec3(0, -0.07f, 0)) * atGun + pouch * atPouch;
        support /= std::max(rest + atGun + atPouch, 0.01f);
        withMagazine = t > 0.2f && t < 0.76f ? 1.0f : 0.0f;
    }
    const float offGun = smooth(std::max(away, b.stowed));
    for (const int s : {0, 1}) {
        const float out = s ? 1.0f : -1.0f;
        const vec3 shoulder = chest.point({out * kShoulderWidth, -0.025f, 0});
        const float trigger = s ? 1.0f - left : left;
        vec3 hand = math::lerp(support, gun.point(shape.grip), smooth(trigger));
        // Hands free of the gun: swap reaches back for it, otherwise by the sides.
        const vec3 side = chest.point({out * 0.27f, -0.48f, -0.10f});
        const vec3 toCarried = trigger > 0.5f ? (held == kBodkin ? pelvis.point({0.22f, 0.10f, 0.0f}) : chest.point({out * 0.20f, 0.12f, 0.10f})) : side;
        hand = math::lerp(hand, swapping && !p.gunLowered ? toCarried : side, offGun);
        // One hand on the ledge for a low climb, both for a high one.
        const float c = p.climb;
        const vec3 ledge = p.feet + lookF * 0.42f + lookR * (out * 0.24f) + vec3(0, math::lerp(1.75f, 0.35f, smooth(c)), 0);
        const float holds = b.climb * (1.0f - smooth((c - 0.75f) / 0.25f)) * (p.gunLowered ? 1.0f : 1.0f - trigger);
        hand = math::lerp(hand, ledge, holds);
        // The free hand balances a slide.
        hand = math::lerp(hand, chest.point({out * 0.42f, -0.36f, 0.22f}), b.slide * (1.0f - trigger) * (1.0f - reloadTilt) * (1.0f - p.aim) * 0.9f);
        // Breaststroke.
        const float stroke = b.clock * (1.6f + 1.4f * b.speed), open = 0.5f - 0.5f * std::cos(stroke);
        hand = math::lerp(hand, chest.point({out * (0.10f + 0.42f * open), 0.42f - 0.36f * open, -0.16f}), b.swim);
        hand = math::lerp(hand, chest.point({out * 0.48f, -0.30f, 0.02f}), b.down);
        // Bandaging: the left arm held out in front, the right hand going round it.
        if (b.bandage > 0.0f) {
            const float round = b.clock * 9.0f;
            const vec3 held = chest.point({0.02f, -0.24f, -0.36f});
            const vec3 wrapping = s == 0 ? held : j[kForeL].at + chest.turn * vec3(0.05f, 0.0f, 0.0f) + chest.turn * vec3(0.02f, 0.11f * std::sin(round), 0.11f * std::cos(round));
            hand = math::lerp(hand, wrapping, smooth(b.bandage));
        }

        const vec3 elbow = chest.turn * vec3(out * 0.55f, -1.0f, 0.35f);
        const Bend arm = reach(shoulder, hand, elbow, kUpperArm, kForearm);
        const vec3 front = chest.turn * vec3(0, 0, -1) + chest.turn * vec3(0, 0.3f, 0);
        j[s ? kArmR : kArmL] = limb(shoulder, arm.middle, front);
        j[s ? kForeR : kForeL] = limb(arm.middle, arm.end, front);
        j[s ? kHandR : kHandL] = {arm.end, j[s ? kForeR : kForeL].turn};
    }
    Frame& magazine = j[kMagazine];
    magazine = {magazineAt, gun.turn};
    if (withMagazine > 0.0f) {
        const Frame& hand = j[left > 0.5f ? kHandR : kHandL];
        magazine.at = hand.at + gun.turn * vec3(0, 0.05f, 0);
    }

    // --- Once round ---
    // The whole tucked figure turns about its middle, and is set on the ground by its lowest point.
    if (rolling) {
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
        for (const Joint k : {kShinL, kShinR}) under(j[k].point({0, 0.5f * kShin, 0}), 0.07f);
        const float up = p.feet.y - lowest;
        for (Frame& f : j) f.at.y += up > 0.0f ? up : up * tuck;
        m_muzzle = j[static_cast<size_t>(kGun0 + held)].point({0.0f, 0.0f, -gunLength(held)});
    }

    // --- Place the pieces ---
    // Close to the camera the figure turns glassy, then goes.
    const float fade = p.fadeDistance > 0.0f ? math::saturate((p.cameraDistance - 0.45f * p.fadeDistance) / (0.55f * p.fadeDistance)) : 1.0f;
    const bool shown = b.visible && fade > 0.02f;
    for (const Impl::Piece& piece : b.pieces) {
        const Frame& f = j[static_cast<size_t>(piece.joint)];
        Transform& t = world.get<Transform>(piece.entity);
        t.position = f.point(piece.at);
        t.rotation = glm::normalize(f.turn * piece.turn);
        t.scale = piece.size;
        if (auto* mr = world.tryGet<MeshRenderer>(piece.entity)) {
            const bool shell = piece.magazineOf == kScupper && withMagazine <= 0.0f; // shells only show in the hand
            mr->visible = shown && !shell && (!piece.bandage || b.bandage > 0.5f) && (piece.magazineOf < 0 || piece.magazineOf == held);
            mr->material.color.a = fade;
        }
    }
}

} // namespace wl
