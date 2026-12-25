#include "Gantry.h"
#include "Rockets.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kMouth = color::hex(0xff2a10), kAmber = color::hex(0xff8a14), kLamp = color::hex(0xeaf1ff), kRed = color::hex(0xff2413);
const vec3 kShell = color::hex(0xd9d5c8), kDark = color::hex(0x2c2f31);

// Front is -Z, +X is its right. Metres above the ground, all measured from the model. The legs are
// those of the right rear corner; the others mirror them.
const vec3 kBridge{0.0f, 11.5f, 0.0f}, kTurret{0.0f, 11.06f, 0.0f}, kMuzzle{0.0f, 7.0f, 0.0f}, kCell{0.0f, 10.92f, 1.84f}, kEye{0.0f, 11.0f, -1.93f};
const vec3 kHip{4.092f, 11.2f, 2.13f}, kKnee{4.775f, 6.36f, 2.95f}, kAnkle{4.78f, 1.141f, 3.49f}, kWheel{0.482f, -0.305f, 0.945f};
constexpr float kBelly = 6.57f, kStump = 0.44f; // the turret's underside; what a foot is shorter without its wheels
constexpr float kReach = 10.2f;                 // hip to ankle, all but straight: what it stands on
constexpr float kLooks = 12.0f, kLooksAt = 20.0f; // degrees its turret turns each way, and a second: from 15 on its core would stand in the arms of the bridge
constexpr std::array<const char*, Gantry::kLegs> kNames{"FL", "FR", "RL", "RR"};

// How it walks. For the eye: how fast it goes is in GantryTuning.
constexpr float kSwing = 0.95f, kLift = 1.1f, kSettles = 0.35f; // s in the air; m; m off its place that a foot puts right
constexpr float kTreads = 1.4f;                 // m: what is lower than this it steps onto
constexpr float kGains = 1.2f, kTurnGains = 0.5f; // m/s², radians/s²
constexpr float kDown = 0.9f, kUp = 1.5f;       // s to kneel, and to get up again: part of GantryTuning::kneel
constexpr float kTick = 0.2f;                   // s from one bite of the beam to the next
constexpr float kAside = 60.0f;                 // m under the ground: where a shape waits that must not be in anyone's way
const vec3 kBlock{0.78f, 1.2f, 1.85f}, kColumn{1.75f, 2.8f, 1.75f}; // half of what you bump into: a foot, and the turret of a wreck

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flatOf(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
float smooth(float x) { return x * x * (3.0f - 2.0f * x); }
vec3 corner(int leg) { return {leg % 2 ? 1.0f : -1.0f, 1.0f, leg / 2 ? 1.0f : -1.0f}; }
int pairOf(int leg) { return leg == 0 || leg == 3 ? 0 : 1; }
quat leaning(const vec2& lean) { return turnX(-lean.x) * glm::angleAxis(-lean.y, vec3(0, 0, 1)); }

// Which way a knee goes: out of the line from hip to ankle, as it does in the model.
vec3 bendOf(const vec3& hip, const vec3& knee, const vec3& ankle) {
    const vec3 line = glm::normalize(ankle - hip);
    return glm::normalize((knee - hip) - line * glm::dot(knee - hip, line));
}
// A limb along `way`, turning in the plane that `hinge` stands upright on.
mat3 frame(const vec3& way, const vec3& hinge) { return mat3(hinge, way, glm::cross(hinge, way)); }
quat limb(const vec3& restWay, const vec3& restHinge, const vec3& way, const vec3& hinge) {
    return glm::normalize(glm::quat_cast(frame(way, hinge) * glm::transpose(frame(restWay, restHinge))));
}
} // namespace

// --- Building --------------------------------------------------------------------------------

void Gantry::build(Robot& r, RobotContext& c) {
    const GantryTuning& t = c.tuning->gantry;
    World& w = *c.world;
    r.m_gantry = std::make_shared<Gantry>();
    Gantry& me = *r.m_gantry;
    r.m_body.core = r.m_body.maxCore = t.core;
    const int core = r.m_body.add("body", PartKind::Core);
    const int cell = r.m_body.add("weak_core", PartKind::Weak);
    if (c.art->gantry) w.add<RobotModel>(r.m_root).set(c.art->gantry);

    using Shape = Robot::Shape;
    const auto box = [&](Entity parent, const vec3& origin, int part, const vec3& lo, const vec3& hi, const vec3& colour) {
        r.piece(c, parent, part, Shape::Box, 0.5f * (lo + hi) - origin, hi - lo, colour);
    };
    me.m_bridge = r.node(c, r.m_root, kBridge, "bridge");
    const Entity turret = r.m_torso = r.node(c, me.m_bridge, kTurret - kBridge, "turret");
    me.m_muzzle = r.m_muzzle = r.node(c, turret, kMuzzle - kTurret, "muzzle");
    me.m_cell = r.node(c, turret, kCell - kTurret, "core_cell");
    for (const float side : {-1.0f, 1.0f}) {
        const vec3 a{2.60f * side, 10.3f, -3.20f}, b{4.50f * side, 12.40f, 2.71f};
        box(me.m_bridge, kBridge, core, glm::min(a, b), glm::max(a, b), kShell);
    }
    box(me.m_bridge, kBridge, core, {-2.60f, 10.15f, -1.80f}, {2.60f, 12.40f, 1.30f}, kDark); // carries the turret
    struct Ring { float from, to, radius; };
    for (const Ring& k : {Ring{kBelly, 10.0f, 1.70f}, Ring{10.0f, 12.45f, 1.79f}, Ring{12.45f, 13.2f, 1.45f}, Ring{13.2f, 13.96f, 0.70f}})
        r.piece(c, turret, core, Shape::Disc, vec3(0.0f, 0.5f * (k.from + k.to) - kTurret.y, 0.0f), {2.0f * k.radius, k.to - k.from, 2.0f * k.radius}, kShell);
    r.lamp(c, me.m_cell, cell, Shape::Box, {0.0f, 0.0f, -0.05f}, {2.50f, 1.68f, 0.58f}, kAmber, 5.0f);
    r.m_eye = r.lamp(c, turret, -1, Shape::Box, kEye - kTurret, {0.5f, 0.5f, 0.1f}, kLamp, 3.0f);
    for (int k = 0; k < kMissiles; ++k) {
        const float across = 3.228f + 0.4685f * static_cast<float>(k % 3), up = 11.111f + 0.469f * static_cast<float>(k % kBank / 3);
        // Both banks count from their left.
        me.m_tubes[static_cast<size_t>(k)] = r.node(c, me.m_bridge, vec3(k < kBank ? across - 7.392f : across, up, -3.163f) - kBridge, "muzzle");
    }
    for (int i = 0; i < kLegs; ++i) {
        Leg& leg = me.m_legs[static_cast<size_t>(i)];
        const vec3 at = corner(i), hip = kHip * at, knee = kKnee * at, ankle = kAnkle * at;
        leg.part = r.m_body.add(std::string("part_leg_") + kNames[static_cast<size_t>(i)], PartKind::Part, t.leg);
        leg.strut = r.node(c, r.m_root, hip, "strut");
        leg.shin = r.node(c, r.m_root, knee, "leg");
        leg.steer = r.node(c, r.m_root, ankle, "steer");
        // Along the limb, from its upper joint.
        const auto along = [&](Entity parent, int part, const vec3& way, float from, float to, float wide, float deep, const vec3& colour, const vec3& aside = vec3(0.0f)) {
            const quat turn = glm::rotation(vec3(0, -1, 0), way);
            r.piece(c, parent, part, Shape::Box, way * (0.5f * (from + to)) + turn * aside, {wide, to - from, deep}, colour, turn);
        };
        const vec3 upper = glm::normalize(knee - hip), lower = glm::normalize(ankle - knee);
        along(leg.strut, core, upper, -0.75f, 4.35f, 1.40f, 1.95f, kShell, {0.42f * at.x, 0.0f, 0.0f});
        along(leg.shin, leg.part, lower, -0.75f, 1.05f, 1.75f, 1.85f, kDark, {0.02f * at.x, 0.0f, -0.12f * at.z}); // the drive
        along(leg.shin, leg.part, lower, 1.05f, 4.6f, 1.20f, 1.35f, kShell);
        r.piece(c, leg.steer, leg.part, Shape::Box, {0.02f * at.x, 0.17f, 0.0f}, {1.40f, 1.60f, 3.50f}, kShell);
        for (size_t k = 0; k < 2; ++k) {
            leg.wheels[k] = r.node(c, leg.steer, kWheel * vec3(at.x, 1.0f, k == 0 ? -1.0f : 1.0f), "wheel");
            r.piece(c, leg.wheels[k], leg.part, Shape::Wheel, vec3(0.0f), {0.63f, 1.71f, 1.71f}, kDark);
        }
    }
    // What you bump into: a foot you can walk round, and the turret once it lies on the ground.
    const auto block = [&](const vec3& half) {
        const Entity e = r.node(c, r.m_root, {0.0f, -kAside, 0.0f}, "Collision");
        RigidBody rb = RigidBody::kinematic();
        rb.layer = kLayerRobotHull;
        rb.collidesWith = kLayerPlayer;
        w.add<RigidBody>(e, rb);
        w.add<CollisionShape>(e, CollisionShape::box(half));
        return e;
    };
    for (Leg& leg : me.m_legs) leg.block = block(kBlock);
    me.m_column = block(kColumn);

    if (auto* model = w.tryGet<RobotModel>(r.m_root)) {
        model->bind("root", r.m_root);
        model->bind("bridge", me.m_bridge);
        model->bind("turret", turret);
        model->bind("muzzle", me.m_muzzle);
        model->bind("core_cell", me.m_cell);
        for (int k = 0; k < kMissiles; ++k) model->bind((k < kBank ? "muzzle_L_" : "muzzle_R_") + std::to_string(k % kBank + 1), me.m_tubes[static_cast<size_t>(k)]);
        for (size_t i = 0; i < kLegs; ++i) {
            const std::string name = kNames[i];
            model->bind("strut_" + name, me.m_legs[i].strut);
            model->bind("leg_" + name, me.m_legs[i].shin);
            model->bind("steer_" + name, me.m_legs[i].steer);
            model->bind("wheel_" + name + "-1", me.m_legs[i].wheels[0]);
            model->bind("wheel_" + name + "1", me.m_legs[i].wheels[1]);
        }
    }
    me.settles(r, c);
}

// Standing where it is, with every foot in its place.
void Gantry::settles(Robot& r, RobotContext& c) {
    r.m_position.y = c.groundAt(r.m_position, r.m_position.y);
    for (int i = 0; i < kLegs; ++i) {
        Foot& f = m_feet[static_cast<size_t>(i)];
        f.at = home(i, r.m_position, r.m_yaw);
        f.yaw = r.m_yaw;
        f.swings = false;
        treads(r, c, f.yaw, f.at, f.pitch);
    }
    m_swing = -1.0f;
    m_speed = m_want = vec3(0.0f);
    m_turning = m_wantTurn = 0.0f;
    m_height = m_feet[0].at.y;
    for (int i = 0; i < 3; ++i) rises(r, 10.0f);
    pose(r, c);
}

vec3 Gantry::tube(const World& w, int number) const {
    // The banks take turns, each from its first tube to its last.
    return vec3(w.worldMatrix(m_tubes[static_cast<size_t>(number % 2 * kBank + number / 2)])[3]);
}

// --- Its round -------------------------------------------------------------------------------

float Gantry::lap(const Robot& r, size_t stops) const {
    float s = 0.0f;
    for (size_t i = 0; i < stops; ++i) s += flatDistance(r.m_route[i], r.m_route[(i + 1) % r.m_route.size()]);
    return s;
}

vec3 Gantry::lapPlace(const Robot& r, float s) const {
    const size_t n = r.m_route.size();
    if (n == 0) return r.m_position;
    const float all = lap(r, n);
    if (all < 0.01f) return r.m_route[0];
    s = s - all * std::floor(s / all);
    for (size_t i = 0; i < n; ++i) {
        const vec3 &a = r.m_route[i], &b = r.m_route[(i + 1) % n];
        const float d = flatDistance(a, b);
        if (s <= d && d > 0.0f) return math::lerp(a, b, s / d);
        s -= d;
    }
    return r.m_route[0];
}

float Gantry::lapNearest(const Robot& r, const vec3& p) const {
    float best = 0.0f, least = 1.0e9f, s = 0.0f;
    const size_t n = r.m_route.size();
    for (size_t i = 0; i < n; ++i) {
        const vec3 a = flatOf(r.m_route[i]), d = flatOf(r.m_route[(i + 1) % n]) - a;
        const float length = glm::length(d), u = length > 0.0f ? math::saturate(glm::dot(flatOf(p) - a, d) / (length * length)) : 0.0f;
        const float away = flatDistance(a + d * u, p);
        if (away < least) least = away, best = s + u * length;
        s += length;
    }
    return best;
}

void Gantry::turnsTo(const Robot& r, const GantryTuning& t, const vec3& at) {
    const float most = math::radians(t.turn);
    m_wantTurn = flatDistance(at, r.m_position) < 0.3f ? 0.0f : math::clamp(wrap(yawTo(at - r.m_position) - r.m_yaw) * 1.5f, -most, most);
}

bool Gantry::walksTo(Robot& r, const GantryTuning& t, float s, bool facing) {
    const float all = lap(r, r.m_route.size());
    m_want = vec3(0.0f);
    if (all < 0.01f) return true;
    const float now = lapNearest(r, r.m_position);
    float left = s - now;
    left -= all * std::round(left / all); // the shorter way round
    if (std::abs(left) < 0.2f) return glm::length(m_speed) < 0.05f;
    const float way = left < 0.0f ? -1.0f : 1.0f;
    if (facing) {
        const vec3 ahead = lapPlace(r, now + way * std::min(std::abs(left), 2.5f));
        turnsTo(r, t, ahead);
        if (flatDistance(ahead, r.m_position) > 0.3f && std::abs(wrap(yawTo(ahead - r.m_position) - r.m_yaw)) > math::radians(12.0f)) return false; // on the spot
    }
    const vec3 to = flatOf(lapPlace(r, now + way * std::min(std::abs(left), 0.8f)) - r.m_position);
    if (glm::length(to) > 0.01f) m_want = glm::normalize(to) * std::min(pace(t), std::sqrt(1.6f * kGains * std::abs(left)));
    return false;
}

void Gantry::moves(Robot& r, RobotContext& c, float dt) {
    const vec3 more = m_want - m_speed;
    const float length = glm::length(more), limit = kGains * dt;
    m_speed = length <= limit ? m_want : m_speed + more * (limit / length);
    m_turning += math::clamp(m_wantTurn - m_turning, -kTurnGains * dt, kTurnGains * dt);
    r.m_yaw = wrap(r.m_yaw + m_turning * dt);
    r.m_position += m_speed * dt;
    r.m_position.y = c.groundAt(r.m_position, r.m_position.y);
    r.m_velocity = m_speed;
}

// --- Its feet --------------------------------------------------------------------------------

vec3 Gantry::home(int leg, const vec3& at, float yaw) const { return at + turnY(yaw) * (flatOf(kAnkle) * corner(leg)); }

// The height under both ends of a foot. It steps onto what is low enough and through the rest.
void Gantry::treads(const Robot& r, RobotContext& c, float yaw, vec3& at, float& pitch) const {
    const auto height = [&](const vec3& p) {
        const float ground = c.groundAt(p, r.m_position.y);
        const RayHit hit = c.physics->raycast(Ray{{p.x, ground + kTreads, p.z}, vec3(0, -1, 0)}, kTreads + 1.0f, kLayerWorld);
        return hit && hit.distance > 0.01f ? hit.point.y : ground;
    };
    const vec3 along = yawForward(yaw) * kWheel.z;
    float front = height(at + along), back = height(at - along);
    if (std::abs(front - back) > 0.8f) front = back = std::max(front, back); // one end on a block
    at.y = 0.5f * (front + back);
    pitch = std::atan2(front - back, 2.0f * kWheel.z);
}

// Two feet at a time, across the corners. A foot goes to where its place will be half a step after it
// lands, so that it is as far behind when it leaves again as it was ahead when it came down.
void Gantry::steps(Robot& r, RobotContext& c, float dt) {
    const bool moving = glm::length(m_speed) > 0.05f || std::abs(m_turning) > 0.01f;
    if (m_swing < 0.0f) {
        if (r.m_dead || m_stage == Stage::Kneels) return;
        std::array<float, 2> off{};
        for (int i = 0; i < kLegs; ++i) {
            const Foot& f = m_feet[static_cast<size_t>(i)];
            float& most = off[static_cast<size_t>(pairOf(i))];
            most = std::max({most, flatDistance(f.at, home(i, r.m_position, r.m_yaw)), 2.0f * std::abs(wrap(f.yaw - r.m_yaw))});
        }
        const int next = moving ? 1 - m_pair : off[0] > off[1] ? 0 : 1;
        if (!moving && off[static_cast<size_t>(next)] < kSettles) return;
        m_pair = next;
        m_swing = 0.0f;
        for (int i = 0; i < kLegs; ++i) {
            Foot& f = m_feet[static_cast<size_t>(i)];
            if (pairOf(i) != m_pair) continue;
            f.swings = true;
            f.from = f.to = f.at;
            f.fromYaw = f.toYaw = f.yaw;
            f.fromPitch = f.toPitch = f.pitch;
        }
    }
    m_swing += dt;
    const float u = math::saturate(m_swing / kSwing), later = std::max(kSwing - m_swing, 0.0f) + 0.5f * kSwing;
    for (int i = 0; i < kLegs; ++i) {
        Foot& f = m_feet[static_cast<size_t>(i)];
        if (!f.swings) continue;
        if (u < 0.75f) { // then it is on its way down
            const float speed = glm::length(m_speed), stops = 0.5f * speed / kGains; // s of its speed it still goes, if it is to stop
            const float goes = glm::length(m_want) > 0.01f ? later : std::min(later, stops);
            const float turns = std::abs(m_wantTurn) > 0.001f ? later : std::min(later, 0.5f * std::abs(m_turning) / kTurnGains);
            f.toYaw = r.m_yaw + m_turning * turns;
            vec3 to = home(i, r.m_position + m_speed * goes, f.toYaw);
            float pitch = 0.0f;
            treads(r, c, f.toYaw, to, pitch);
            f.to = {to.x, math::damp(f.to.y, to.y, 14.0f, dt), to.z}; // an edge does not make it jump
            f.toPitch = math::damp(f.toPitch, pitch, 14.0f, dt);
        }
        const float s = smooth(u), lift = kLift + 0.5f * std::max(f.to.y - f.from.y, 0.0f);
        f.at = math::lerp(f.from, f.to, s) + vec3(0.0f, lift * std::sin(math::kPi * u), 0.0f);
        f.yaw = wrap(f.fromYaw + wrap(f.toYaw - f.fromYaw) * s);
        f.pitch = math::lerp(f.fromPitch, f.toPitch, s);
        if (u < 1.0f) continue;
        f.swings = false;
        f.at = f.to;
        r.emit(c, Fx::GantryStep, f.at);
    }
    if (u < 1.0f) return;
    m_swing = -1.0f;
    m_sink = std::min(m_sink + 0.07f, 0.2f);
}

// The bridge hangs level over the middle of the four, as high as the leg that reaches furthest lets it.
void Gantry::rises(const Robot& r, float dt) {
    m_sink = math::damp(m_sink, m_swing >= 0.0f ? 0.12f : 0.0f, 3.0f, dt);
    const quat turn = turnY(r.m_yaw) * leaning(m_lean);
    float middle = 0.0f, most = 1.0e9f;
    for (int i = 0; i < kLegs; ++i) {
        const Foot& f = m_feet[static_cast<size_t>(i)];
        middle += 0.25f * (f.swings ? math::lerp(f.from.y, f.to.y, smooth(math::saturate(m_swing / kSwing))) : f.at.y);
        const vec3 hip = turn * (kHip * corner(i) - kBridge);
        const float ankle = f.at.y + kAnkle.y - f.shorter, across = flatDistance(r.m_position + hip, f.at);
        most = std::min(most, ankle + std::sqrt(std::max(kReach * kReach - across * across, 0.0f)) - hip.y - kBridge.y + m_drop + m_sink);
    }
    m_height = std::min(math::damp(m_height, middle, 3.0f, dt), most);
}

// The turret looks a little further round than the whole of it has turned yet. While the ring is lit it holds still.
void Gantry::looks(const Robot& r, float dt) {
    if (ringLit()) return;
    const float most = math::radians(kLooks), off = wrap(yawTo(r.m_lastSeen - r.m_position) - r.m_yaw);
    const bool at = r.m_mood != Mood::Working && m_stage == Stage::Walks && flatDistance(r.m_lastSeen, r.m_position) > 2.0f;
    const float want = at ? math::clamp(off, -most, most) : 0.0f, step = math::radians(kLooksAt) * dt;
    m_look += math::clamp((want - m_look) * (1.0f - std::exp(-3.0f * dt)), -step, step);
}

void Gantry::pose(Robot& r, RobotContext& c) {
    World& w = *c.world;
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
    const quat back = glm::inverse(root.rotation), lean = leaning(m_lean);
    const auto local = [&](const vec3& p) { return back * (p - r.m_position); };
    // All of it on the root, which only turns: the bridge first, then each leg between its hip and its foot.
    Transform& bridge = w.get<Transform>(m_bridge);
    bridge.position = kBridge + vec3(0.0f, m_height - r.m_position.y - m_drop - m_sink, 0.0f);
    bridge.rotation = lean;
    const quat look = turnY(m_look);
    w.get<Transform>(r.m_torso).rotation = look;
    m_eye = r.m_position + root.rotation * (bridge.position + lean * (kTurret - kBridge + look * (kEye - kTurret)));
    static const float kUpper = glm::length(kKnee - kHip), kLower = glm::length(kAnkle - kKnee);
    for (int i = 0; i < kLegs; ++i) {
        const Leg& leg = m_legs[static_cast<size_t>(i)];
        const Foot& f = m_feet[static_cast<size_t>(i)];
        const vec3 at = corner(i), hip = bridge.position + lean * (kHip * at - kBridge);
        const quat foot = turnY(wrap(f.yaw - r.m_yaw)) * turnX(f.pitch);
        const vec3 ankle = local(f.at) + foot * vec3(0.0f, kAnkle.y - f.shorter, 0.0f);
        const vec3 restBend = bendOf(kHip * at, kKnee * at, kAnkle * at), restLine = glm::normalize((kAnkle - kHip) * at);
        const vec3 restHinge = glm::normalize(glm::cross(restLine, restBend));

        const float far = math::clamp(glm::length(ankle - hip), 1.0f, kUpper + kLower - 0.002f);
        const vec3 line = glm::normalize(ankle - hip), bend = glm::normalize(restBend - line * glm::dot(restBend, line));
        const float along = (kUpper * kUpper + far * far - kLower * kLower) / (2.0f * far);
        vec3 knee = hip + line * along + bend * std::sqrt(std::max(kUpper * kUpper - along * along, 0.0f));
        if (m_shinOff[static_cast<size_t>(i)]) {
            // Nothing holds it up: it swings down until its end lies on the ground.
            const float fallen = math::saturate((r.m_deadTime - r.m_landed) / 0.45f), low = local(f.at).y + 0.55f;
            const float down = math::clamp((hip.y - low) / kUpper, -0.99f, 0.99f);
            const vec3 lies = hip + glm::normalize(flatOf(restBend)) * (kUpper * std::sqrt(1.0f - down * down)) - vec3(0.0f, kUpper * down, 0.0f);
            knee = hip + glm::normalize(math::lerp(knee, lies, fallen * fallen) - hip) * kUpper;
        }
        const vec3 hinge = glm::normalize(glm::cross(line, bend));
        Transform& strut = w.get<Transform>(leg.strut);
        strut.position = hip;
        strut.rotation = limb(glm::normalize((kKnee - kHip) * at), restHinge, glm::normalize(knee - hip), hinge);
        Transform& shin = w.get<Transform>(leg.shin);
        shin.position = knee;
        shin.rotation = limb(glm::normalize((kAnkle - kKnee) * at), restHinge, glm::normalize(ankle - knee), hinge);
        Transform& steer = w.get<Transform>(leg.steer);
        steer.position = ankle;
        steer.rotation = foot;
    }
    blocks(r, c);
}

// A shape comes into being only where you are not, and not while its foot is in the air: whatever
// comes down on you, you can always walk out.
void Gantry::blocks(Robot& r, RobotContext& c) {
    World& w = *c.world;
    const quat back = glm::inverse(turnY(r.m_yaw));
    const auto put = [&](Entity e, bool there, const vec3& middle, float yaw, const vec3& half) {
        Transform& t = w.get<Transform>(e);
        if (there && t.position.y < -0.5f * kAside && c.player.alive) { // once solid it stays so
            const vec3 you = turnY(-yaw) * (c.player.feet - middle);
            there = std::abs(you.x) > half.x + 0.4f || std::abs(you.z) > half.z + 0.4f || you.y > half.y + 0.1f || you.y + c.player.height < -half.y;
        }
        t.position = back * (middle - r.m_position) - vec3(0.0f, there ? 0.0f : kAside, 0.0f);
        t.rotation = turnY(wrap(yaw - r.m_yaw));
    };
    for (int i = 0; i < kLegs; ++i) {
        const Foot& f = m_feet[static_cast<size_t>(i)];
        const bool there = !f.swings && !m_shinOff[static_cast<size_t>(i)];
        put(m_legs[static_cast<size_t>(i)].block, there, f.at + turnY(f.yaw) * vec3(0.12f * corner(i).x, kBlock.y - 0.1f, 0.0f), f.yaw, kBlock);
    }
    put(m_column, r.m_dead && r.m_landed > 0.0f, r.m_position + vec3(0.0f, kColumn.y - 0.1f, 0.0f), r.m_yaw, kColumn);
}

// --- Its weapons -----------------------------------------------------------------------------

vec3 Gantry::onGround(RobotContext& c, const vec3& p, const vec3& from) const {
    vec3 at = c.onSlope(p, from);
    const RayHit floor = c.physics->raycast(Ray{at + vec3(0, 1.0f, 0), vec3(0, -1, 0)}, 6.0f, kLayerWorld);
    if (floor && floor.distance > 0.01f) at.y = floor.point.y;
    at.y = std::max(at.y, c.water()); // the beam and the missiles stop at the water
    return at;
}

void Gantry::rings(Robot& r, RobotContext& c) {
    const GantryTuning& t = c.tuning->gantry;
    enter(Stage::Ring);
    r.m_warn = t.ringWarning;
    m_ring = m_beamEnd = onGround(c, r.m_position, r.m_position);
    // Two halves of a circle with a gap between them at each end. One of the gaps is somewhere on your side.
    const float middle = 0.5f * (t.circleFrom + t.circleTo), inside = std::max(0.5f * (t.circleTo - t.circleFrom) - t.missileRadius, 0.0f);
    // Within a half no slit is left between one and the next, however narrow `gap` is set.
    const auto covers = [&](float at) { return std::asin(std::min(t.missileRadius / at, 1.0f)); };
    const float closes = covers(middle - inside) + covers(middle + inside) - 0.005f;
    const float each = std::min((math::kPi - (t.gap + 2.0f * t.missileRadius) / middle) / static_cast<float>(kBank - 1), closes);
    const float gap = math::kPi - each * static_cast<float>(kBank - 1);
    const float first = yawTo(c.playerThen.feet - r.m_position) + math::radians(c.random(-30.0f, 30.0f));
    for (int k = 0; k < kMissiles; ++k) {
        const int bank = k % 2, n = k / 2;
        const float yaw = first + (bank == 0 ? 1.0f : -1.0f) * (0.5f * gap + each * static_cast<float>(n));
        const vec3 at = r.m_position + yawForward(yaw) * (middle + (n % 2 ? inside : -inside));
        m_marks[static_cast<size_t>(k)] = onGround(c, at, r.m_position);
    }
    r.emit(c, Fx::GantryRing, m_ring);
    volley(r, c, kMissiles);
}

void Gantry::volley(Robot& r, RobotContext& c, int count) {
    m_count = count;
    m_left = 0;
    m_since = 0.0f;
    m_salvo = c.rockets ? c.rockets->salvo() : m_salvo + 1;
    marks(c);
    r.emit(c, Fx::GantryMissiles, vec3(c.world->worldMatrix(m_bridge)[3]));
}

float Gantry::leavesAfter(int number, int count) { return 0.15f + (count > 8 ? 0.05f : 0.1f) * static_cast<float>(number / 2); }

void Gantry::marks(RobotContext& c) {
    if (!c.rockets) return;
    const GantryTuning& t = c.tuning->gantry;
    RocketKind kind;
    kind.damage = t.missileDamage;
    kind.radius = t.missileRadius;
    kind.mostHits = 0;
    kind.arc = t.missileArc;
    for (int k = m_left; k < m_count; ++k) {
        const float leaves = leavesAfter(k, m_count);
        c.rockets->markArc(c, m_salvo, k, kind, tube(*c.world, k), m_marks[static_cast<size_t>(k)], leaves - m_since, t.missileWarning - leaves);
    }
}

void Gantry::launches(RobotContext& c, float dt) {
    if (m_left >= m_count) return;
    m_since += dt;
    for (; m_left < m_count && m_since >= leavesAfter(m_left, m_count) - 1.0e-3f; ++m_left)
        if (c.rockets) c.rockets->launch(c, m_salvo, m_left, tube(*c.world, m_left));
}

// What is in the air stays there.
void Gantry::stops(Robot& r, RobotContext& c) {
    if (c.rockets && m_left < m_count) c.rockets->drop(m_salvo);
    m_left = m_count;
    r.m_warn = 0.0f;
    if (ringLit()) enter(Stage::Walks);
}

void Gantry::burnsYou(const Robot& r, RobotContext& c, float dt) {
    const GantryTuning& t = c.tuning->gantry;
    const vec3 way = flatOf(c.playerThen.feet - m_ring);
    const float far = glm::length(way);
    if (far > 0.01f) m_ring = onGround(c, m_ring + way * (std::min(t.ringSpeed * dt, far) / far), m_ring);
    const vec3 from = muzzle(*c.world);
    const auto open = [&](const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.05f || !c.physics->raycast(Ray{a, (b - a) / length}, length - 0.02f, kLayerWorld);
    };
    const float down = glm::length(m_ring - from);
    const RayHit roof = c.physics->raycast(Ray{from, (m_ring - from) / std::max(down, 0.01f)}, down, kLayerWorld);
    m_beamEnd = roof ? roof.point : m_ring;
    m_tick -= dt;
    if (m_tick > 1.0e-4f) return;
    m_tick += kTick;
    if (!c.player.alive || flatDistance(c.player.feet, m_ring) > 0.5f * t.ring) return;
    // A roof over you keeps it off, and so does anything solid all the way between.
    const vec3 head = c.player.feet + vec3(0.0f, c.player.height, 0.0f);
    if (from.y > head.y && !open(head, {head.x, from.y, head.z})) return;
    if (!open(from, c.player.chest()) && !open(from, c.player.feet + vec3(0.0f, 0.3f, 0.0f))) return;
    c.hurtPlayer(t.beamDamage * kTick, r.m_position + vec3(0.0f, kMuzzle.y, 0.0f));
}

// --- Its mind --------------------------------------------------------------------------------

float Gantry::senses(Robot& r, RobotContext& c, float dt) {
    const GantryTuning& t = c.tuning->gantry;
    const RobotTuning& all = c.tuning->robots;
    float seen = r.exposure(c, r.m_mood == Mood::Hostile ? 360.0f : t.cone, t.sees);
    if (seen <= 0.0f && !c.player.crouched && flatDistance(c.player.feet, r.m_position) < t.senses) seen = r.exposure(c, 360.0f, t.sees);
    if (r.m_mood != Mood::Hostile && hears(r)) {
        for (const Noise& n : c.noises) {
            // It is tall and loud itself: your steps it does not hear, a shot it does.
            if (!n.gunfire || flatDistance(n.position, r.m_position) > n.radius) continue;
            r.m_lastSeen = n.position;
            r.setMood(c, Mood::Searching);
        }
    }
    if (seen <= 0.0f) {
        r.m_unseen += dt;
        if (r.m_mood != Mood::Hostile) r.m_notice = std::max(r.m_notice - 0.5f * dt, 0.0f);
        return seen;
    }
    float time = math::lerp(all.noticeNear, all.noticeFar, math::saturate((flatDistance(c.player.feet, r.m_position) - 5.0f) / std::max(t.sees - 5.0f, 1.0f)));
    if (c.player.crouched) time *= 2.0f;
    if (seen < 1.0f) time *= 1.5f;
    if (r.wary()) time *= 0.65f;
    r.m_notice = std::min(r.m_notice + dt / std::max(time, 0.01f), 1.0f);
    r.m_lastSeen = c.player.feet;
    r.m_unseen = 0.0f;
    if (r.m_mood == Mood::Working && r.m_notice > 0.35f) r.setMood(c, Mood::Curious);
    if (r.m_notice >= 1.0f && r.m_mood != Mood::Hostile) r.setMood(c, Mood::Hostile);
    return seen;
}

void Gantry::dayGoes(const RobotContext& c) {
    if (!c.tide) {
        m_day = Day::Rounds;
        return;
    }
    const GantryTuning& t = c.tuning->gantry;
    const double now = c.tide->time();
    if (now < c.tide->chart().at(t.goesAt)) m_day = Day::Early;
    else if (now < c.tide->chart().at(t.leavesAt)) m_day = Day::Rounds;
    else if (m_day != Day::Gone) m_day = Day::Leaves;
}

void Gantry::startWithTide(Robot& r, RobotContext& c) {
    if (!c.tide || r.m_dead) return;
    dayGoes(c);
    if (m_day != Day::Leaves) return;
    m_day = Day::Gone; // it went when it was time
    if (!r.m_route.empty()) r.m_position = r.m_route[0];
    settles(r, c);
    c.physics->sync();
}

void Gantry::fights(Robot& r, RobotContext& c, bool sees) {
    const GantryTuning& t = c.tuning->gantry;
    const vec3 at = sees ? c.playerThen.feet : r.m_lastSeen;
    const float distance = flatDistance(at, r.m_position);
    const bool leaves = m_day == Day::Leaves;
    if (!leaves && sees && distance <= t.farFrom && m_rest <= 0.0f && m_left >= m_count) {
        // Stands still first, on all four.
        m_want = vec3(0.0f);
        m_wantTurn = 0.0f;
        if (glm::length(m_speed) < 0.02f && std::abs(m_turning) < 0.01f && m_swing < 0.0f && c.mayAttack()) rings(r, c);
        return;
    }
    if (sees && distance > t.farFrom && distance <= t.farWithin && m_farRest <= 0.0f && m_left >= m_count && c.mayAttack()) {
        m_farRest = t.farRest;
        const float first = c.random(0.0f, math::kTau);
        for (int k = 0; k < t.farMissiles; ++k) {
            const float yaw = first + math::kTau * static_cast<float>(k) / static_cast<float>(std::max(t.farMissiles - 1, 1));
            m_marks[static_cast<size_t>(k)] = onGround(c, k == 0 ? at : at + yawForward(yaw) * t.farSpread, at);
        }
        volley(r, c, t.farMissiles);
    }
    // As close as its round comes to you, stepping any way it has to; its back stays away from you if it can help it.
    if (!r.m_route.empty() && walksTo(r, t, leaves ? 0.0f : lapNearest(r, at), leaves) && leaves) m_day = Day::Gone;
    if (!leaves) turnsTo(r, t, at);
}

void Gantry::thinks(Robot& r, RobotContext& c, float dt, bool sees) {
    const GantryTuning& t = c.tuning->gantry;
    const RobotTuning& all = c.tuning->robots;
    m_want = vec3(0.0f);
    m_wantTurn = 0.0f;
    const auto round = [&] {
        if (r.m_route.size() < 2) return;
        if (m_day == Day::Leaves) {
            if (walksTo(r, t, 0.0f, true)) m_day = Day::Gone;
        } else if (m_day == Day::Rounds) {
            if (r.m_wait > 0.0f) {
                r.m_wait -= dt;
            } else if (walksTo(r, t, lap(r, r.m_leg), true)) {
                r.m_wait = t.stop;
                r.m_leg = (r.m_leg + 1) % r.m_route.size();
            }
        }
    };
    switch (r.m_mood) {
    case Mood::Working: round(); break;
    case Mood::Curious:
        // Something rang or broke: along its round to where that is nearest, and a look at it.
        if (r.m_attends && m_day == Day::Rounds && !r.m_route.empty()) walksTo(r, t, lapNearest(r, r.m_lastSeen), false);
        turnsTo(r, t, r.m_lastSeen);
        if (r.m_moodTime > all.curiousTime) r.setMood(c, Mood::Working);
        break;
    case Mood::Hostile:
        if (r.m_moodTime <= dt) m_rest = std::max(m_rest, 0.8f), m_farRest = std::max(m_farRest, 0.8f);
        if (r.m_unseen > all.loseSightTime || !c.player.alive) r.setMood(c, c.player.alive ? Mood::Searching : Mood::Working);
        else fights(r, c, sees);
        break;
    case Mood::Searching:
        if (m_day == Day::Leaves) {
            round();
        } else {
            const bool there = r.m_route.empty() || walksTo(r, t, lapNearest(r, r.m_lastSeen), false);
            // There it looks to both sides of the place, as far as something that size turns.
            const vec3 to = r.m_lastSeen - r.m_position;
            turnsTo(r, t, there ? r.m_position + glm::angleAxis(0.7f * std::sin(0.45f * r.m_moodTime), math::kUp) * to : r.m_lastSeen);
        }
        if (r.m_moodTime > all.searchTime) r.givesUp(c);
        break;
    }
}

void Gantry::step(Robot& r, RobotContext& c, float dt) {
    const GantryTuning& t = c.tuning->gantry;
    r.m_clock += dt;
    r.m_moodTime += dt;
    m_time += dt;
    m_rest -= dt;
    m_farRest -= dt;
    dayGoes(c);
    launches(c, dt);
    bool sees = false;
    if (m_day == Day::Gone) { // nobody is down there with it
        r.m_mood = Mood::Working;
        r.m_notice = 0.0f;
    } else {
        sees = senses(r, c, dt) > 0.0f;
    }
    if (!c.player.alive) stops(r, c);
    switch (m_stage) {
    case Stage::Walks: thinks(r, c, dt, sees); break;
    case Stage::Ring:
        m_want = vec3(0.0f);
        m_wantTurn = 0.0f;
        r.m_warn = std::max(t.ringWarning - m_time, 0.0f);
        if (r.m_warn > 1.0e-4f) break;
        r.m_warn = 0.0f;
        m_tick = 0.5f * kTick;
        enter(Stage::Beam);
        [[fallthrough]];
    case Stage::Beam:
        if (m_time >= t.beamTime - 1.0e-3f) {
            ++r.m_bursts;
            m_rest = t.rest;
            enter(Stage::Walks);
            break;
        }
        burnsYou(r, c, dt);
        break;
    case Stage::Kneels: {
        m_want = vec3(0.0f);
        m_wantTurn = 0.0f;
        const float down = math::saturate(m_time / kDown), up = math::saturate((m_time - t.kneel + kUp) / kUp);
        m_drop = up > 0.0f ? t.lowers * (1.0f - smooth(up)) : std::max(m_drop, t.lowers * down * down);
        if (m_time < t.kneel - 1.0e-3f) break;
        m_drop = 0.0f;
        m_rest = std::max(m_rest, 1.0f);
        m_farRest = std::max(m_farRest, 1.0f);
        enter(Stage::Walks);
        break;
    }
    }
    // It hangs a little to where a leg has lost its wheels, more so on its knees.
    vec2 lean(0.0f);
    for (int i = 0; i < kLegs; ++i) {
        Foot& f = m_feet[static_cast<size_t>(i)];
        if (!r.lost(m_legs[static_cast<size_t>(i)].part)) continue;
        f.shorter = math::damp(f.shorter, kStump, 6.0f, dt);
        lean += vec2(-corner(i).z, corner(i).x) * (m_stage == Stage::Kneels ? 0.07f : 0.035f);
    }
    m_lean = {math::damp(m_lean.x, lean.x, 3.0f, dt), math::damp(m_lean.y, lean.y, 3.0f, dt)};
    moves(r, c, dt);
    steps(r, c, dt);
    rises(r, dt);
    looks(r, dt);
    pose(r, c);
    const bool hostile = r.m_mood == Mood::Hostile;
    r.status(c, hostile || ringLit() ? kRed : kLamp, r.m_warn > 0.0f ? 14.0f : burns() ? 10.0f : hostile ? 6.0f : 2.6f + 1.8f * std::sin(r.m_clock * 1.6f));
    glows(r, c, 5.0f + 1.0f * std::sin(r.m_clock * 5.0f));
}

void Gantry::glows(Robot& r, RobotContext& c, float power) const {
    if (auto* model = c.world->tryGet<RobotModel>(r.m_root)) {
        model->glow("weak_core", kAmber, power);
        // The strips on its claws and the plate behind the mouth of its beam, which GantryView draws.
        model->glow("body_mount_turret", kMouth, r.dead() ? 0.0f : burns() ? 10.0f : r.m_warn > 0.0f ? 6.0f : r.m_mood == Mood::Hostile ? 3.0f : 1.2f);
    }
    for (const Robot::Piece& p : r.m_pieces)
        if (p.lamp && p.part >= 0)
            if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = power;
}

// --- Coming apart ----------------------------------------------------------------------------

void Gantry::throws(Robot& r, RobotContext& c, Entity node, const std::vector<std::string>& meshes, Tear how, const vec3& push, float wait) {
    World& w = *c.world;
    TearOff off;
    off.root = r.m_root;
    off.node = node;
    off.meshes = meshes;
    off.how = how;
    off.push = push;
    off.wait = wait;
    off.life = c.random(16.0f, 22.0f);
    for (const Robot::Piece& p : r.m_pieces) {
        if (!w.valid(p.entity) || w.parent(p.entity) != node) continue;
        off.at = w.get<Transform>(p.entity).position;
        off.size = w.get<Transform>(p.entity).scale;
        off.look = w.tryGet<MeshRenderer>(p.entity);
    }
    if (const Entity e = comeLoose(c, off); e != kNullEntity) r.m_hanging.push_back(e);
}

void Gantry::throwsWheels(Robot& r, RobotContext& c, int leg, const vec3& push) {
    const auto i = static_cast<size_t>(leg);
    if (m_wheelsOff[i]) return;
    m_wheelsOff[i] = true;
    const vec3 out = yawRight(m_feet[i].yaw) * corner(leg).x;
    for (size_t k = 0; k < 2; ++k)
        throws(r, c, m_legs[i].wheels[k], {std::string("part_wheel_") + kNames[i] + (k == 0 ? "-1" : "1")}, Tear::Wheel,
               push + out * c.random(1.2f, 2.4f) + yawForward(m_feet[i].yaw) * (k == 0 ? 0.8f : -0.8f) + vec3(0.0f, c.random(0.6f, 1.4f), 0.0f), 0.08f * static_cast<float>(k));
    r.takeOff(c, [&](const Robot::Piece& p) { return c.world->valid(p.entity) && (c.world->parent(p.entity) == m_legs[i].wheels[0] || c.world->parent(p.entity) == m_legs[i].wheels[1]); });
}

void Gantry::throwsShin(Robot& r, RobotContext& c, int leg, float wait) {
    const auto i = static_cast<size_t>(leg);
    if (m_shinOff[i]) return;
    m_shinOff[i] = true;
    std::vector<std::string> meshes{std::string("part_leg_") + kNames[i], std::string("body_steer_") + kNames[i]};
    if (!m_wheelsOff[i])
        for (const char* end : {"-1", "1"}) meshes.push_back(std::string("part_wheel_") + kNames[i] + end);
    const vec3 out = glm::normalize(flatOf(m_feet[i].at - r.m_position));
    throws(r, c, m_legs[i].shin, meshes, Tear::Tip, out * 1.2f, wait);
    r.takeOff(c, [&](const Robot::Piece& p) { return onLower(*c.world, p.entity, leg); });
}

// On a shin, its foot or its wheels.
bool Gantry::onLower(const World& w, Entity e, int leg) const {
    const Leg& l = m_legs[static_cast<size_t>(leg)];
    if (!w.valid(e)) return false;
    const Entity on = w.parent(e);
    return on == l.shin || on == l.steer || on == l.wheels[0] || on == l.wheels[1];
}

void Gantry::loses(Robot& r, RobotContext& c, int part) {
    if (r.m_dead) return;
    for (int i = 0; i < kLegs; ++i) {
        const auto n = static_cast<size_t>(i);
        if (m_legs[n].part != part) continue;
        ++m_lost;
        stops(r, c);
        throwsWheels(r, c, i, flatOf(r.m_lastPush) * -0.4f);
        enter(Stage::Kneels); // again, if it already does
        r.emit(c, Fx::GantryKneel, m_feet[n].at);
    }
}

void Gantry::dies(Robot& r, RobotContext& c) {
    stops(r, c);
    m_speed = m_want = r.m_velocity = vec3(0.0f);
    m_turning = m_wantTurn = 0.0f;
    // One leg after another, the one nearest the last hit first.
    std::array<int, kLegs> order{0, 1, 2, 3};
    std::sort(order.begin(), order.end(), [&](int a, int b) { return flatDistance(foot(a), r.m_lastHit) < flatDistance(foot(b), r.m_lastHit); });
    for (int k = 0; k < kLegs; ++k) m_gives[static_cast<size_t>(order[static_cast<size_t>(k)])] = 0.35f + 0.2f * static_cast<float>(k) + c.random(0.0f, 0.06f);
    m_fell = m_drop;
    r.m_landed = 0.0f;
}

void Gantry::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) {
        blocks(r, c); // you may still be where its turret came down
        return;
    }
    constexpr float kFalls = 6.0f; // m/s²: the legs hold it back a little
    World& w = *c.world;
    const float t = r.m_deadTime, before = t - dt;
    const auto passes = [&](float when) { return before < when && t >= when; };
    int first = 0;
    std::array<float, kLegs> gives = m_gives;
    std::sort(gives.begin(), gives.end());
    for (int i = 0; i < kLegs; ++i) {
        const auto n = static_cast<size_t>(i);
        if (m_gives[n] < m_gives[static_cast<size_t>(first)]) first = i;
        if (passes(m_gives[n])) r.emit(c, Fx::Tear, vec3(w.worldMatrix(m_legs[n].shin)[3]));
    }
    if (r.m_burst && !m_coreOff && passes(0.12f)) {
        const vec3 back = -yawForward(r.m_yaw);
        r.emit(c, Fx::PartBreak, core(w), back);
        m_coreOff = true;
        throws(r, c, m_cell, {"weak_core"}, Tear::Plate, back * 4.0f + vec3(0.0f, 3.0f, 0.0f), 0.0f);
        r.takeOff(c, [&](const Robot::Piece& p) { return w.valid(p.entity) && w.parent(p.entity) == m_cell; });
    }
    // The first two tip it, then all of it comes down on its turret.
    const float all = std::max(m_height - r.m_position.y + kBelly - 0.25f, m_fell + 0.1f), tips = math::saturate((t - gives[0]) / std::max(gives[1] - gives[0], 0.01f));
    const float falls = std::max(t - gives[1], 0.0f);
    m_drop = std::min(m_fell + 0.25f * tips * tips + 0.5f * kFalls * falls * falls, all);
    const float down = math::saturate((m_drop - m_fell) / (all - m_fell)), goal = 0.05f * tips + 0.05f * down;
    const vec2 lean = vec2(-corner(first).z, corner(first).x) * goal;
    m_lean = {math::damp(m_lean.x, lean.x, 6.0f, dt), math::damp(m_lean.y, lean.y, 6.0f, dt)};
    if (m_swing >= 0.0f) steps(r, c, dt);
    m_sink = math::damp(m_sink, 0.0f, 3.0f, dt);
    if (r.m_landed == 0.0f && m_drop >= all - 1.0e-3f) {
        r.m_landed = t;
        r.emit(c, Fx::RobotFall, r.m_position);
        throwsShin(r, c, first, 0.05f);
        if (r.m_burst) throwsShin(r, c, kLegs - 1 - first, 0.15f); // the one across from it too
        for (int i = 0, wheels = 0; i < kLegs && wheels < 1; ++i)
            if (!m_wheelsOff[static_cast<size_t>(i)] && !m_shinOff[static_cast<size_t>(i)]) throwsWheels(r, c, i, vec3(0.0f)), ++wheels;
    }
    pose(r, c);
    // The lamp stutters out and the core cools.
    const float left = 1.0f - math::saturate(t / 0.8f);
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 8.0f * left : 0.0f);
    glows(r, c, (r.m_burst ? 8.0f : 4.0f) * (1.0f - math::saturate(t / 2.4f)));
    if (r.m_landed > 0.0f && t >= r.m_landed + 1.2f) r.m_finished = true;
}

// --- After a load ----------------------------------------------------------------------------

void Gantry::loaded(Robot& r, RobotContext& c) {
    World& w = *c.world;
    auto* model = w.tryGet<RobotModel>(r.m_root);
    const auto hide = [&](const std::string& mesh) {
        if (model) model->hide(mesh);
    };
    for (int i = 0; i < kLegs; ++i) {
        const auto n = static_cast<size_t>(i);
        if (m_wheelsOff[n] || m_shinOff[n]) {
            for (const char* end : {"-1", "1"}) hide(std::string("part_wheel_") + kNames[n] + end);
            r.takeOff(c, [&](const Robot::Piece& p) { return w.valid(p.entity) && (w.parent(p.entity) == m_legs[n].wheels[0] || w.parent(p.entity) == m_legs[n].wheels[1]); });
        }
        if (!m_shinOff[n]) continue;
        hide(std::string("part_leg_") + kNames[n]);
        hide(std::string("body_steer_") + kNames[n]);
        r.takeOff(c, [&](const Robot::Piece& p) { return onLower(w, p.entity, i); });
    }
    if (m_coreOff) {
        hide("weak_core");
        r.takeOff(c, [&](const Robot::Piece& p) { return w.valid(p.entity) && w.parent(p.entity) == m_cell; });
    }
    pose(r, c);
    if (!c.rockets) return;
    c.rockets->taken(m_salvo);
    if (r.m_dead || m_left >= m_count) return;
    c.rockets->drop(m_salvo);
    marks(c);
}

} // namespace wl
