#include "Locker.h"
#include "Rockets.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kLamp = color::hex(0xeaf1ff), kRed = color::hex(0xff2413);
const vec3 kShell = color::hex(0xd9d5c8), kDark = color::hex(0x2c2f31);

// Front is -Z, +X is its right. Metres above the ground, all measured from the model.
const vec3 kCase{0.0f, 0.398f, 0.0f}, kTurret{0.0f, 0.391f, 0.0f}, kPod{0.411f, 0.659f, 0.0f}, kCell{0.0f, 0.619f, 0.262f};
constexpr float kRaised = 0.36f; // radians: the file has its pods up; level is this much down
constexpr float kLiftTime = 0.33f, kLowerTime = 0.6f;
constexpr float kMostRaised = 0.08f; // m
constexpr float kGains = 3.0f;   // m/s²

ChassisSpec spec() {
    ChassisSpec s;
    s.hull = kCase;
    s.wheelRadius = 0.18f;
    s.travelUp = 0.06f;
    s.travelDown = 0.03f;
    s.foldTo = 0.13f;
    struct End { const char* name; float x, z; };
    // The model's legs are one piece each, so the knee is only for the sums.
    for (const End& e : {End{"FL", -1, -1}, End{"FR", 1, -1}, End{"RL", -1, 1}, End{"RR", 1, 1}})
        s.wheels.push_back({e.name, {0.386f * e.x, 0.292f, 0.088f * e.z}, {0.42f * e.x, 0.290f, 0.300f * e.z}, {0.502f * e.x, 0.180f, 0.338f * e.z}});
    return s;
}

// The mouth of a tube with its pod up: rows from the bottom, each from its left to its right.
vec3 mouth(int pod, int number) {
    static constexpr float kX[] = {0.2575f, 0.411f, 0.5645f}, kY[] = {0.660f, 0.798f, 0.936f}, kZ[] = {-0.421f, -0.371f, -0.3205f};
    const int across = number % 3, row = number / 3;
    return {pod == 0 ? -kX[2 - across] : kX[across], kY[row], kZ[row]};
}

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flatWay(const vec3& from, const vec3& to) { return glm::normalize(vec3(to.x - from.x, 0.0f, to.z - from.z) + vec3(0, 0, 1.0e-4f)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
float smooth(float x) { return x * x * (3.0f - 2.0f * x); }
} // namespace

void Locker::build(Robot& r, RobotContext& c) {
    const LockerTuning& t = c.tuning->locker;
    World& w = *c.world;
    r.m_locker = std::make_shared<Locker>();
    Locker& me = *r.m_locker;
    me.takes(*c.tuning);
    r.m_body.core = r.m_body.maxCore = t.core;
    const int core = r.m_body.add("body", PartKind::Core);
    const int cell = r.m_body.add("weak_core", PartKind::Weak);
    if (c.art->locker) w.add<RobotModel>(r.m_root).set(c.art->locker);
    r.m_turretYaw = r.m_yaw;
    r.m_chassis = std::make_unique<Chassis>();
    const ChassisSpec s = spec();
    r.m_chassis->build(w, r.m_root, s);
    const Entity hull = r.m_chassis->hull();
    r.m_torso = r.node(c, hull, kTurret - kCase, "turret");

    using Shape = Robot::Shape;
    const auto box = [&](Entity parent, const vec3& origin, int part, const vec3& at, const vec3& size, const vec3& colour) {
        r.piece(c, parent, part, Shape::Box, at - origin, size, colour);
    };
    box(hull, kCase, core, {0, 0.275f, 0}, {0.70f, 0.19f, 0.97f}, kShell);
    box(hull, kCase, core, {0, 0.145f, 0}, {0.54f, 0.08f, 0.88f}, kDark);
    box(r.m_torso, kTurret, core, {0, 0.605f, -0.046f}, {0.27f, 0.35f, 0.55f}, kDark);
    box(r.m_torso, kTurret, core, {0, 0.659f, 0}, {0.42f, 0.24f, 0.24f}, kDark); // the hinge, which carries the pods
    box(r.m_torso, kTurret, core, {0, 0.40f, 0.01f}, {0.42f, 0.09f, 0.43f}, kDark); // its ring
    box(r.m_torso, kTurret, core, {0, 0.815f, 0}, {0.23f, 0.12f, 0.40f}, kShell);
    for (const float x : {-1.0f, 1.0f}) box(r.m_torso, kTurret, core, {0.130f * x, 0.62f, 0.264f}, {0.03f, 0.32f, 0.10f}, kDark); // the cage of its core, open behind
    box(r.m_torso, kTurret, core, {0, 0.764f, 0.264f}, {0.27f, 0.03f, 0.10f}, kDark);
    r.lamp(c, r.m_torso, cell, Shape::Box, kCell - kTurret, {0.22f, 0.25f, 0.08f}, kAmber, 5.0f);
    r.m_eye = r.lamp(c, r.m_torso, -1, Shape::Box, vec3(0, 0.673f, -0.315f) - kTurret, {0.08f, 0.08f, 0.012f}, kLamp, 3.0f);
    for (int pod = 0; pod < 2; ++pod) {
        const auto i = static_cast<size_t>(pod);
        const vec3 at = kPod * vec3(pod == 0 ? -1.0f : 1.0f, 1.0f, 1.0f);
        me.m_pods[i] = r.node(c, r.m_torso, at - kTurret, pod == 0 ? "salvo_L" : "salvo_R");
        me.m_parts[i] = r.m_body.add(pod == 0 ? "part_pod_L" : "part_pod_R", PartKind::Part, t.pod);
        const quat up = turnX(kRaised);
        r.piece(c, me.m_pods[i], me.m_parts[i], Shape::Box, up * vec3(0.0f, 0.010f, -0.139f), {0.53f, 0.47f, 0.538f}, kShell, up);
        r.piece(c, me.m_pods[i], me.m_parts[i], Shape::Box, up * vec3(0, 0.060f, 0.255f), {0.50f, 0.34f, 0.25f}, kShell, up); // its back is cut off below
        for (int k = 0; k < kTubes; ++k)
            me.m_mouths[i][static_cast<size_t>(k)] = r.node(c, me.m_pods[i], mouth(pod, k) - at, "muzzle");
    }
    for (size_t i = 0; i < s.wheels.size(); ++i) {
        const Chassis::Leg& leg = r.m_chassis->legs()[i];
        const vec3 out{s.wheels[i].hub.x < 0.0f ? -1.0f : 1.0f, 1.0f, s.wheels[i].hub.z < 0.0f ? -1.0f : 1.0f};
        r.m_arms.push_back(r.node(c, hull, s.wheels[i].hip - kCase, "fold"));
        r.piece(c, r.m_arms.back(), core, Shape::Box, vec3(0.42f, 0.245f, 0.22f) * out - s.wheels[i].hip, {0.19f, 0.20f, 0.38f}, kDark);
        r.piece(c, r.m_arms.back(), core, Shape::Box, vec3(0.50f, 0.375f, 0.29f) * out - s.wheels[i].hip, {0.19f, 0.09f, 0.47f}, kShell); // the mudguard
        r.m_wheelParts.push_back(r.m_body.add(std::string("part_wheel_") + s.wheels[i].name, PartKind::Part, t.wheel));
        r.piece(c, leg.hub, r.m_wheelParts.back(), Shape::Wheel, vec3(0.002f * out.x, 0, 0), {0.176f, 0.36f, 0.36f}, kDark);
    }

    if (auto* model = w.tryGet<RobotModel>(r.m_root)) {
        model->bind("root", r.m_root);
        model->bind("case", hull);
        model->bind("turret", r.m_torso);
        for (size_t i = 0; i < 2; ++i) {
            const std::string end = i == 0 ? "_L" : "_R";
            model->bind("salvo" + end, me.m_pods[i]);
            for (size_t k = 0; k < kTubes; ++k) model->bind("muzzle" + end + "_" + std::to_string(k + 1), me.m_mouths[i][k]);
        }
        for (size_t i = 0; i < s.wheels.size(); ++i) {
            model->bind(std::string("fold_") + s.wheels[i].name, r.m_arms[i]);
            model->bind(std::string("wheel_") + s.wheels[i].name, r.m_chassis->legs()[i].wheel);
        }
    }
}

// What the Drover's mind asks for, in the Locker's numbers.
void Locker::takes(const Tuning& tuning) {
    const LockerTuning& t = tuning.locker;
    Robot::Numbers& n = m_numbers;
    n.patrol = t.patrol;
    n.fight = n.dash = n.firing = t.speed;
    n.keepFrom = t.keepFrom;
    n.keepWithin = n.spots = t.keepWithin;
    n.hullTurn = t.hullTurn;
    n.turretTurn = t.podTurn;
    n.sight = n.blind = t.sees;
    n.senses = tuning.robots.droverSenses;
    n.gunHeight = kPod.y;
    n.halfWidth = 0.89f;
    n.nose = 0.95f;
    n.ramSpeed = t.ramSpeed;
    n.ramDamage = t.ramDamage;
    n.ramWarning = t.ramWarning;
    n.ramRest = n.ramCrash = t.ramRest;
    n.ramFrom = t.ramFrom;
}

vec3 Locker::tube(const World& world, int pod, int number) const {
    return vec3(world.worldMatrix(m_mouths[static_cast<size_t>(pod)][static_cast<size_t>(number)])[3]);
}

bool Locker::has(const Robot& r, int pod) const { return !r.lost(m_parts[static_cast<size_t>(pod)]); }

int Locker::nextPod(const Robot& r) const {
    for (int pod = 0; pod < 2; ++pod)
        if (loaded(pod) && has(r, pod)) return pod;
    return -1;
}

// --- Aiming ----------------------------------------------------------------------------------

bool Locker::fits(const Robot& r, const LockerTuning& t, const vec3& at) const {
    const vec3 to = flatWay(r.m_position, at), side(-to.z, 0.0f, to.x);
    for (const float end : {-0.5f, 0.5f})
        if (std::abs(wrap(yawTo(at + side * (end * t.strip) - r.m_position) - r.m_yaw)) > math::radians(t.podSweep)) return false;
    return true;
}

// The pods' mount, as far as it goes against the hull.
void Locker::aims(Robot& r, const LockerTuning& t, float yaw, float dt) {
    const float most = math::radians(t.podSweep), limit = math::radians(t.podTurn) * dt;
    const float now = wrap(r.m_turretYaw - r.m_yaw), want = math::clamp(wrap(yaw - r.m_yaw), -most, most);
    r.m_turretYaw = wrap(r.m_yaw + now + math::clamp(want - now, -limit, limit));
}

void Locker::turnsTo(Robot& r, const LockerTuning& t, const vec3& at) {
    const float most = math::radians(t.hullTurn);
    r.m_chassis->turn(math::clamp(wrap(yawTo(at - r.m_position) - r.m_yaw) * 5.0f, -most, most));
}

// Straight back, or to the side of it where there is more room.
vec3 Locker::away(Robot& r, RobotContext& c) const {
    const vec3 back = flatWay(c.player.feet, r.m_position);
    vec3 best = r.m_position;
    float most = -1.0e9f;
    for (int i = 0; i < 11; ++i) {
        const float turn = 0.28f * static_cast<float>((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f);
        const vec3 way = r.within(c, r.m_position + turnY(turn) * back * 10.0f, 1.0f, r.m_position);
        const NavRayHit wall = c.nav->raycast(r.m_position, way);
        const vec3 to = wall ? wall.point : way;
        if (!r.dry(to)) continue;
        const float score = flatDistance(to, r.m_position) - 3.0f * std::abs(turn);
        if (score > most) {
            most = score;
            best = to;
        }
    }
    return best;
}

// --- Its weapon ------------------------------------------------------------------------------

void Locker::warns(Robot& r, RobotContext& c, int pod, const vec3& at) {
    const LockerTuning& t = c.tuning->locker;
    m_pod = pod;
    m_fired = 0;
    m_moving = 0.0f;
    m_salvo = c.rockets ? c.rockets->salvo() : m_salvo + 1;
    r.m_warn = std::max(t.warning, 0.01f);
    enter(Stage::Warn);
    // Nine marks across the line between you; the left pod starts on its left.
    const vec3 to = flatWay(r.m_position, at), side = vec3(-to.z, 0.0f, to.x) * (pod == 0 ? 1.0f : -1.0f);
    for (int k = 0; k < kTubes; ++k) {
        const float along = static_cast<float>(k) / static_cast<float>(kTubes - 1);
        vec3 mark = c.onSlope(at + side * (t.strip * (along - 0.5f)), at);
        const RayHit floor = c.physics->raycast(Ray{mark + vec3(0, 1.0f, 0), vec3(0, -1, 0)}, 6.0f, kLayerWorld);
        if (floor && floor.distance > 0.01f) mark.y = floor.point.y;
        mark.y = std::max(mark.y, c.water()); // it bursts on the water
        m_marks[static_cast<size_t>(k)] = mark;
    }
    marks(r, c, 0, t.warning);
    r.emit(c, Fx::PodUp, vec3(c.world->worldMatrix(m_pods[static_cast<size_t>(pod)])[3]));
}

void Locker::marks(Robot& r, RobotContext& c, int first, float wait) {
    if (!c.rockets) return;
    for (int k = first; k < kTubes; ++k) {
        const vec3 mark = m_marks[static_cast<size_t>(k)];
        const float along = static_cast<float>(k) / static_cast<float>(kTubes - 1);
        const vec3 from = r.m_position + turnY(yawTo(mark - r.m_position)) * mouth(m_pod, k);
        c.rockets->mark(c, m_salvo, k, from, mark, r.m_position.y, wait + along * c.tuning->locker.sweepTime);
    }
}

void Locker::breaksOff(Robot& r, RobotContext& c) {
    if (m_stage == Stage::Ready || m_stage == Stage::Reload) return;
    if (m_stage != Stage::Between) {
        stops(r, c); // what is in the air stays there
        if (m_fired > 0) m_loaded[static_cast<size_t>(m_pod)] = false;
    }
    enter(Stage::Ready);
}

void Locker::stops(Robot& r, RobotContext& c) {
    if (c.rockets) c.rockets->drop(m_salvo);
    r.m_warn = 0.0f;
}

void Locker::next(Robot& r) {
    if (nextPod(r) >= 0) {
        enter(Stage::Between);
    } else {
        enter(Stage::Reload);
        m_kept = wrap(r.m_turretYaw - r.m_yaw);
    }
}

bool Locker::busy(Robot& r, RobotContext& c, float dt, bool sees) {
    const LockerTuning& t = c.tuning->locker;
    takes(*c.tuning);
    m_time += dt;
    m_sinceFirst += dt;
    if (r.m_disarmed) return false;
    if (!c.player.alive && m_stage != Stage::Ready && m_stage != Stage::Reload) {
        stops(r, c);
        enter(Stage::Ready);
    }
    if (m_stage == Stage::Ready) {
        const bool full = (loaded(0) || !has(r, 0)) && (loaded(1) || !has(r, 1));
        if (r.m_mood == Mood::Hostile || full) return false;
        enter(Stage::Reload); // nobody to shoot at: a good time for it
        m_kept = wrap(r.m_turretYaw - r.m_yaw);
    }
    r.halt();
    const vec3 at = sees ? c.playerThen.feet : r.m_lastSeen;
    switch (m_stage) {
    case Stage::Warn:
        aims(r, t, yawTo(m_marks[0] - r.m_position), dt);
        r.m_warn -= dt;
        if (r.m_warn > 1.0e-4f) break;
        r.m_warn = 0.0f;
        if (m_first) m_sinceFirst = 0.0f;
        enter(Stage::Sweep);
        [[fallthrough]];
    case Stage::Sweep: {
        const float each = t.sweepTime / static_cast<float>(kTubes - 1);
        const float on = math::clamp(m_time / std::max(each, 1.0e-3f), 0.0f, static_cast<float>(kTubes - 1));
        const size_t mark = std::min(static_cast<size_t>(on), static_cast<size_t>(kTubes - 2));
        aims(r, t, yawTo(math::lerp(m_marks[mark], m_marks[mark + 1], on - static_cast<float>(mark)) - r.m_position), dt);
        while (m_fired < kTubes && m_time >= each * static_cast<float>(m_fired) - 1.0e-3f) {
            if (c.rockets) c.rockets->launch(c, m_salvo, m_fired, tube(*c.world, m_pod, m_fired));
            r.m_recoil = std::min(r.m_recoil + 0.5f, 1.0f);
            const float off = r.m_turretYaw - r.m_yaw;
            r.m_chassis->kick(0.05f * std::cos(off), 0.05f * std::sin(off));
            ++m_fired;
        }
        if (m_fired < kTubes) break;
        ++r.m_bursts;
        m_loaded[static_cast<size_t>(m_pod)] = false;
        next(r);
        break;
    }
    case Stage::Between: {
        const float distance = flatDistance(r.m_position, at);
        if (distance < t.closest || distance > t.keepWithin || m_time > 5.0f) { // drives first
            enter(Stage::Ready);
            break;
        }
        aims(r, t, yawTo(at - r.m_position), dt);
        if (!fits(r, t, at)) turnsTo(r, t, at);
        else if (m_sinceFirst >= t.podGap - t.warning - 1.0e-3f && c.mayAttack()) {
            m_first = false;
            warns(r, c, nextPod(r), at);
        }
        break;
    }
    case Stage::Reload:
        if (m_time < t.reload) break;
        for (int pod = 0; pod < 2; ++pod) m_loaded[static_cast<size_t>(pod)] = has(r, pod);
        enter(Stage::Ready);
        break;
    case Stage::Ready: break;
    }
    const bool hostile = r.m_mood == Mood::Hostile;
    r.status(c, hostile || r.m_warn > 0.0f ? kRed : kLamp, r.m_warn > 0.0f ? 14.0f : m_stage == Stage::Sweep ? 10.0f : hostile ? 6.0f : 2.6f + 1.8f * std::sin(r.m_clock * 1.6f));
    pose(r, c, dt);
    return true;
}

void Locker::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const LockerTuning& t = c.tuning->locker;
    const vec3 at = sees ? c.playerThen.feet : r.m_lastSeen;
    const float distance = flatDistance(r.m_position, at);
    r.m_nextBurst -= dt;
    r.m_turnTime -= dt;
    if (nextPod(r) < 0) { // starts to reload with the next step
        r.halt();
        next(r);
        return;
    }
    aims(r, t, yawTo(at - r.m_position), dt);
    if (r.takesCover(c, dt, sees)) return;
    if (r.m_moving) { // off to where none of its own is in the way
        r.m_moveTime += dt;
        if (!r.arrived() && r.m_moveTime < 5.0f) return;
        r.m_moving = false;
    }
    const auto drive = [&](const vec3& to, bool reverse) { r.m_chassis->go(*c.nav, r.m_position, r.within(c, to, 1.0f), r.droverPace(c, t.speed), reverse); };
    if (!sees) {
        // To where it saw you, but no closer than it likes.
        if (r.m_unseen > 1.0f && distance > t.keepFrom) {
            drive(at, false);
            return;
        }
        r.halt();
        if (!fits(r, t, at)) turnsTo(r, t, at); // you came at it from behind: round it comes
        return;
    }
    if (distance > t.keepWithin) {
        drive(at, false);
        return;
    }
    if (distance < t.closest || (distance < t.keepFrom && m_moving < t.moves)) {
        m_moving += dt;
        if (distance < t.closest) m_moving = 0.0f;
        if (r.m_turnTime <= 0.0f || r.arrived()) {
            r.m_turnTime = 0.7f;
            drive(away(r, c), true);
        }
        return;
    }
    r.halt();
    if (!fits(r, t, at)) {
        turnsTo(r, t, at);
        return;
    }
    const bool onYou = std::abs(wrap(yawTo(at - r.m_position) - r.m_turretYaw)) < 0.15f;
    if (r.m_nextBurst <= 0.0f && onYou && std::abs(r.m_chassis->speed()) < 0.15f && !r.laneShut(c, r.eye(), at + vec3(0.0f, 1.0f, 0.0f), dt) && c.mayAttack(r.m_position)) {
        m_first = true;
        m_sinceFirst = 1.0e3f; // until its first rocket
        warns(r, c, nextPod(r), at);
    }
}

// --- Its body --------------------------------------------------------------------------------

void Locker::pose(Robot& r, RobotContext& c, float dt) {
    const LockerTuning& t = c.tuning->locker;
    World& w = *c.world;
    r.wheelsLetGo(c);
    r.m_chassis->settle = r.m_dead ? 0.0f : r.m_warn > 0.0f || m_stage == Stage::Sweep ? 0.02f : r.m_ramWarn > 0.0f || r.m_ramming ? 0.03f : 0.0f;
    const vec3 before = r.m_position;
    r.m_chassis->step(w, *c.physics, *c.nav, r.m_position, r.m_yaw, math::radians(t.hullTurn), r.m_ramming ? 9.0f : kGains, dt);
    if (dt > 0.0f) r.m_velocity = (r.m_position - before) / dt;
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
    r.hullShapePose(w);
    // Whoever turned it, the mount goes no further than this.
    const float most = math::radians(t.podSweep);
    if (m_stage == Stage::Reload && !r.m_dead) r.m_turretYaw = wrap(r.m_yaw + m_kept);
    else r.m_turretYaw = wrap(r.m_yaw + math::clamp(wrap(r.m_turretYaw - r.m_yaw), -most, most));
    w.get<Transform>(r.m_torso).rotation = turnY(wrap(r.m_turretYaw - r.m_yaw));

    r.m_recoil = math::damp(r.m_recoil, 0.0f, 9.0f, dt);
    for (int pod = 0; pod < 2; ++pod) {
        const auto i = static_cast<size_t>(pod);
        const bool up = !r.m_dead && pod == m_pod && (m_stage == Stage::Warn || m_stage == Stage::Sweep);
        m_lift[i] = math::saturate(m_lift[i] + (up ? dt / kLiftTime : -dt / kLowerTime));
        Transform& node = w.get<Transform>(m_pods[i]);
        node.rotation = turnX(kRaised * (smooth(m_lift[i]) - 1.0f) - m_droop[i]);
        // Pushed back along its tubes as it fires.
        const vec3 at = kPod * vec3(pod == 0 ? -1.0f : 1.0f, 1.0f, 1.0f) - kTurret;
        node.position = at + (up ? turnX(kRaised) * vec3(0, 0, 0.025f * r.m_recoil) : vec3(0.0f));
    }
    // Each leg swings about its hip so that it points at its hub.
    const ChassisSpec s = spec();
    float highest = 0.0f;
    for (size_t i = 0; i < r.m_arms.size(); ++i) {
        const vec3 rest = s.wheels[i].hub - s.wheels[i].hip;
        const vec3 hub = vec3(glm::inverse(w.worldMatrix(r.m_chassis->hull())) * w.worldMatrix(r.m_chassis->legs()[i].hub)[3]) + kCase - s.wheels[i].hip;
        w.get<Transform>(r.m_arms[i]).rotation = turnX(wrap(std::atan2(-hub.y, hub.z) - std::atan2(-rest.y, rest.z)));
        highest = std::max(highest, hub.y - rest.y);
    }
    // The mount rises with the highest wheel, or its mudguard would stand in the pod above it.
    const float want = has(r, 0) || has(r, 1) ? std::min(highest, kMostRaised) : 0.0f;
    m_raised = math::damp(m_raised, want, want > m_raised ? 30.0f : 6.0f, dt);
    w.get<Transform>(r.m_torso).position = kTurret - kCase + vec3(0.0f, m_raised, 0.0f);
    if (!r.m_dead) glows(r, c, 5.0f + 1.0f * std::sin(r.m_clock * 5.0f));
}

void Locker::glows(Robot& r, RobotContext& c, float power) const {
    if (auto* model = c.world->tryGet<RobotModel>(r.m_root)) model->glow("weak_core", kAmber, power);
    for (const Robot::Piece& p : r.m_pieces)
        if (p.lamp && p.part >= 0)
            if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = power;
}

void Locker::loses(Robot& r, RobotContext& c, int part) {
    if (r.m_dead) return;
    for (int pod = 0; pod < 2; ++pod) {
        if (part != m_parts[static_cast<size_t>(pod)]) continue;
        m_loaded[static_cast<size_t>(pod)] = false;
        const bool firing = m_pod == pod && (m_stage == Stage::Warn || m_stage == Stage::Sweep);
        if (firing) stops(r, c); // what is in the air stays there
        if (!has(r, 0) && !has(r, 1)) {
            r.m_disarmed = true;
            r.m_moving = false;
            enter(Stage::Ready);
            r.halt();
        } else if (firing || (m_stage == Stage::Between && nextPod(r) < 0)) { // the one that waited its turn is gone: nothing left to fire
            next(r);
        }
    }
}

// --- The end ---------------------------------------------------------------------------------

void Locker::shutsDown(Robot& r, RobotContext& c, float dt) {
    constexpr float kFall = 0.26f;
    World& w = *c.world;
    const float t = r.m_deadTime, before = t - dt;
    const auto passes = [&](float when) { return before < when && t >= when; };
    if (before <= 0.0f) stops(r, c);
    r.m_warn = r.m_ramWarn = 0.0f;
    r.m_ramming = false;
    float last = 0.0f;
    for (size_t i = 0; i < r.m_givesWay.size(); ++i) {
        const float u = math::saturate((t - r.m_givesWay[i]) / kFall);
        r.m_chassis->buckle(i, u * u * (i % 3 == 0 ? 1.0f : 0.82f)); // it never lies quite level
        last = std::max(last, r.m_givesWay[i] + kFall);
        if (passes(r.m_givesWay[i])) r.emit(c, Fx::Tear, vec3(w.worldMatrix(r.m_chassis->legs()[i].hub)[3]));
    }
    // The mount runs down and the pods sink on their hinges, one further than the other.
    r.m_turretYaw = wrap(r.m_turretYaw + 0.7f * std::exp(-3.0f * t) * dt * (r.m_id % 2 ? 1.0f : -1.0f));
    for (size_t i = 0; i < 2; ++i) m_droop[i] = math::damp(m_droop[i], i == static_cast<size_t>(r.m_id % 2) ? 0.30f : 0.12f, 5.0f, dt);
    if (r.m_burst && passes(0.12f)) {
        // The core goes up between the pods and throws them off their hinges.
        const vec3 back = -yawForward(r.m_turretYaw), side = yawRight(r.m_turretYaw);
        r.emit(c, Fx::PartBreak, vec3(w.worldMatrix(r.m_torso) * vec4(kCell - kTurret, 1.0f)), back);
        r.throwPart(c, r.m_body.find("weak_core"), back * 3.5f + vec3(0, 3.0f, 0), 0.0f);
        for (int pod = 0; pod < 2; ++pod)
            if (has(r, pod)) r.losesPart(c, m_parts[static_cast<size_t>(pod)], side * (pod == 0 ? -2.2f : 2.2f) + vec3(0, c.random(2.8f, 3.8f), 0) - back * 0.8f);
        r.m_chassis->kick(-1.6f, c.random(-0.8f, 0.8f), 0.8f);
    }
    pose(r, c, dt);
    if (r.m_landed == 0.0f && t >= last) {
        r.m_landed = t;
        r.emit(c, Fx::RobotFall, r.m_position);
        r.m_chassis->kick(c.random(-0.6f, 0.6f), c.random(-0.7f, 0.7f), 0.4f);
        r.wreckCollides(w);
        // The pod that hung lower tears off, and a wheel or two.
        const int pod = r.m_id % 2;
        if (has(r, pod)) r.losesPart(c, m_parts[static_cast<size_t>(pod)], yawRight(r.m_turretYaw) * (pod == 0 ? -1.4f : 1.4f) + vec3(0, 0.9f, 0), 0.05f);
        int wheels = 0;
        for (const int part : r.m_wheelParts) {
            if (r.lost(part) || wheels >= 2 || (wheels > 0 && c.random(0, 1) > 0.5f)) continue;
            ++wheels;
            r.losesPart(c, part, vec3(c.random(-0.7f, 0.7f), c.random(0.6f, 1.5f), c.random(-0.7f, 0.7f)), c.random(0.0f, 0.18f));
        }
    }
    // The lamp stutters out and the core cools.
    const float left = 1.0f - math::saturate(t / 0.5f);
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 8.0f * left : 0.0f);
    glows(r, c, (r.m_burst ? 8.0f : 4.0f) * (1.0f - math::saturate(t / 1.4f)));
    if (r.m_landed > 0.0f && t >= r.m_landed + 0.9f) r.m_finished = true;
}

} // namespace wl
