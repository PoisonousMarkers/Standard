// The Drover: four driven wheels, a turret that turns slower than you can run round it, and a
// radiator in its back that it has to open up after firing.
// Nodes and part names are those of models/stage-03/drover.glb (art/.../model-conventions-style-c.md).
#include "Locker.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kLamp = color::hex(0xeaf1ff), kRed = color::hex(0xff2413);
const vec3 kShell = color::hex(0xd9d5c8), kPlate = color::hex(0xc4bfb0), kDark = color::hex(0x2c2f31);

// Front is -Z, +X is its right. Metres above the ground, all measured from the model.
const vec3 kHull{0.0f, 0.865f, 0.0f}, kTurret{0.0f, 1.06f, 0.02f}, kGun{0.0f, 1.168f, -0.10f}, kBarrel{0.0f, 1.168f, -0.225f},
    kMuzzle{0.0f, 1.168f, -1.06f}, kFlap{0.0f, 0.9575f, 0.6725f};
constexpr float kEye = 1.427f;
constexpr float kFlapOpen = 105.0f; // degrees
constexpr float kDraws = 0.10f, kKicks = 0.07f; // m its gun goes back into the turret: before a burst, and with every shot

// Pass 02 of the model has its legs hung elsewhere: then they turn where that file has them.
void where(const Model* model, const std::string& bone, vec3& at) {
    const int j = model ? model->skeleton.find(bone) : -1;
    if (j < 0) return;
    if (const vec3 there = vec3(model->restJointMatrices[static_cast<size_t>(j)][3]); glm::length(there - at) > 0.012f) at = there;
}

ChassisSpec spec(const Model* model) {
    ChassisSpec s;
    s.hull = kHull;
    struct End { const char* name; float x, z; };
    for (const End& e : {End{"FL", -1, -1}, End{"FR", 1, -1}, End{"RL", -1, 1}, End{"RR", 1, 1}})
        s.wheels.push_back({e.name, {0.290f * e.x, 0.8692f, 0.419f * e.z}, {0.430f * e.x, 0.7222f, 0.7985f * e.z}, {0.60f * e.x, 0.25f, 0.67f * e.z}});
    for (ChassisSpec::Wheel& w : s.wheels) where(model, std::string("arm_") + w.name, w.hip), where(model, std::string("shin_") + w.name, w.knee);
    return s;
}

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
// Lays a box's length (-Z) along a direction.
quat along(const vec3& d) {
    const vec3 n = glm::normalize(d);
    return turnY(std::atan2(-n.x, -n.z)) * turnX(std::asin(n.y));
}
float smooth(float x) { return x * x * (3.0f - 2.0f * x); }
} // namespace

void Robot::buildDrover(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    World& w = *c.world;
    m_body.core = m_body.maxCore = t.droverCore;
    const int core = m_body.add("body", PartKind::Core);
    const int nose = m_body.add("plate_hull_F", PartKind::Plate, t.nosePlate);
    const int left = m_body.add("plate_hull_L", PartKind::Plate, t.sidePlate), right = m_body.add("plate_hull_R", PartKind::Plate, t.sidePlate);
    m_flapPart = m_body.add("plate_hull_B", PartKind::Plate, t.louvrePlate);
    const int turretL = m_body.add("plate_turret_L", PartKind::Plate, t.turretPlate), turretR = m_body.add("plate_turret_R", PartKind::Plate, t.turretPlate);
    const int vent = m_body.add("weak_vent", PartKind::Weak);
    m_gunPart = m_body.add("part_gun", PartKind::Part, t.droverGun);
    m_mastPart = m_body.add("part_mast", PartKind::Part, t.droverMast);

    if (c.art->drover) w.add<RobotModel>(m_root).set(c.art->drover);
    m_turretYaw = m_yaw;
    m_chassis = std::make_unique<Chassis>();
    const ChassisSpec s = spec(c.art->drover.get());
    m_chassis->build(w, m_root, s);
    const Entity hull = m_chassis->hull();
    m_torso = node(c, hull, kTurret - kHull, "turret");
    m_gun = node(c, m_torso, kGun - kTurret, "gun");
    m_barrel = node(c, m_gun, kBarrel - kGun, "barrel");
    m_muzzle = node(c, m_barrel, kMuzzle - kBarrel, "muzzle");
    m_flap = node(c, hull, kFlap - kHull, "louvre");

    // What bullets hit, given where it is on the standing robot.
    const auto box = [&](Entity parent, const vec3& origin, int part, const vec3& at, const vec3& size, const vec3& colour, const quat& turn = quat(1, 0, 0, 0)) {
        piece(c, parent, part, Shape::Box, at - origin, size, colour, turn);
    };
    box(hull, kHull, core, {0, 0.862f, 0.08f}, {0.44f, 0.325f, 1.08f}, kShell);
    box(hull, kHull, core, {0, 0.858f, 0.61f}, {0.43f, 0.21f, 0.06f}, kDark); // the frame round the radiator
    lamp(c, hull, vent, Shape::Box, vec3(0, 0.856f, 0.622f) - kHull, {0.38f, 0.17f, 0.08f}, kAmber, 0.2f);
    box(hull, kHull, nose, {0, 0.872f, -0.557f}, {0.455f, 0.288f, 0.295f}, kPlate);
    for (const float side : {-1.0f, 1.0f}) {
        box(hull, kHull, side < 0 ? left : right, {0.222f * side, 0.874f, 0}, {0.12f, 0.298f, 0.76f}, kPlate);
        box(m_torso, kTurret, side < 0 ? turretL : turretR, {0.125f * side, 1.198f, -0.105f}, {0.08f, 0.15f, 0.59f}, kPlate);
    }
    box(m_flap, kFlap, m_flapPart, {0, 0.861f, 0.69f}, {0.42f, 0.21f, 0.05f}, kDark);
    box(m_torso, kTurret, core, {0, 1.055f, 0.02f}, {0.40f, 0.05f, 0.40f}, kDark);
    box(m_torso, kTurret, core, {0, 1.18f, 0.02f}, {0.25f, 0.20f, 0.82f}, kShell);
    box(m_torso, kTurret, m_mastPart, {0, 1.375f, 0.14f}, {0.165f, 0.27f, 0.19f}, kDark);
    m_eye = lamp(c, m_torso, -1, Shape::Box, vec3(0, kEye, 0.068f) - kTurret, {0.084f, 0.023f, 0.021f}, kLamp, 3.0f);
    box(m_gun, kGun, m_gunPart, {0, 1.185f, -0.30f}, {0.075f, 0.14f, 0.24f}, kDark);
    box(m_barrel, kBarrel, m_gunPart, {0, 1.168f, -0.74f}, {0.075f, 0.095f, 0.64f}, kDark);
    for (size_t i = 0; i < s.wheels.size(); ++i) {
        const ChassisSpec::Wheel& at = s.wheels[i];
        const Chassis::Leg& leg = m_chassis->legs()[i];
        const float out = at.hub.x < 0.0f ? -1.0f : 1.0f;
        const vec3 arm = at.knee - at.hip, shin(0.05f * out, at.hub.y - at.knee.y, at.hub.z - at.knee.z); // the lower half stands beside its wheel
        piece(c, leg.arm, core, Shape::Box, arm * 0.55f, {0.14f, 0.17f, glm::length(arm) + 0.10f}, kShell, along(arm));
        piece(c, leg.shin, core, Shape::Box, shin * 0.45f + vec3(0.025f * out, 0, 0), {0.10f, 0.15f, 0.54f}, kShell, along(shin));
        m_wheelParts.push_back(m_body.add(std::string("part_wheel_") + at.name, PartKind::Part, t.droverWheel));
        // The shape does not spin: it is round.
        piece(c, leg.hub, m_wheelParts.back(), Shape::Wheel, vec3(0.0f), {0.15f, 0.5f, 0.5f}, kDark);
    }

    if (auto* model = w.tryGet<RobotModel>(m_root)) {
        model->bind("root", m_root);
        model->bind("hull", hull);
        model->bind("turret", m_torso);
        model->bind("gun", m_gun);
        model->bind("barrel", m_barrel);
        model->bind("muzzle", m_muzzle);
        model->bind("louvre", m_flap);
        for (size_t i = 0; i < s.wheels.size(); ++i) {
            const std::string end = s.wheels[i].name;
            const Chassis::Leg& leg = m_chassis->legs()[i];
            model->bind("arm_" + end, leg.arm);
            model->bind("shin_" + end, leg.shin);
            model->bind("wheel_" + end, leg.wheel);
        }
    }
}

// --- What it does with itself ------------------------------------------------------------

// What the Drover and the Bulwark do alike, each with its own numbers.
Robot::Numbers Robot::numbers(const RobotTuning& t) const {
    if (m_kind == RobotKind::Bulwark) return bulwarkNumbers(t);
    if (m_locker) return m_locker->numbers();
    Numbers n;
    n.patrol = t.droverPatrol;
    n.fight = t.droverFight;
    n.dash = t.droverDash;
    n.firing = t.droverFiring;
    n.keepFrom = t.droverNear;
    n.keepWithin = t.droverFar;
    n.spots = 22.0f;
    n.hullTurn = t.droverTurn;
    n.turretTurn = t.turretTurn;
    n.gunUp = t.gunUp;
    n.gunDown = t.gunDown;
    n.sight = t.droverSightRange;
    n.senses = t.droverSenses;
    n.blind = t.droverBlind;
    n.gunHeight = kGun.y;
    n.ramSpeed = t.ramSpeed;
    n.ramDamage = t.ramDamage;
    n.ramWarning = t.ramWarning;
    n.ramRest = n.ramCrash = t.ramRest;
    n.ramFrom = 11.0f;
    n.halfWidth = 0.95f;
    n.nose = 1.45f;
    return n;
}

bool Robot::canRam(const Chassis& on) const { return m_kind == RobotKind::Bulwark ? bulwarkDrives(on) : on.lost() < 2; }

float Robot::droverPace(RobotContext& c, float speed) const {
    const int gone = m_chassis->lost();
    if (m_kind == RobotKind::Bulwark) return bulwarkDrives() ? speed * std::max(1.0f - c.tuning->robots.bulwarkPerWheel * static_cast<float>(gone), 0.1f) : 0.0f;
    return gone == 0 ? speed : speed * (gone == 1 ? c.tuning->robots.oneWheelGone : c.tuning->robots.moreWheelsGone);
}

void Robot::status(RobotContext& c, const vec3& colour, float power) {
    lampColour(c, colour, power);
    if (auto* model = c.world->tryGet<RobotModel>(m_root)) model->glow("eye_lamp", colour, power);
}

bool Robot::droverAims(RobotContext& c, const vec3& at, float dt) {
    const Numbers n = numbers(c.tuning->robots);
    const bool leans = m_chassis->leans();
    const vec3 up(0.0f, n.gunHeight, 0.0f), pivot = m_position + (leans ? upright() * up : up);
    const float off = wrap(yawTo(at - pivot) - m_turretYaw), limit = math::radians(n.turretTurn) * dt;
    m_turretYaw = wrap(m_turretYaw + math::clamp(off, -limit, limit));
    const float want = std::atan2(at.y - pivot.y, std::max(flatDistance(at, pivot), 0.3f));
    // Up and down from its hull: on a slope it reaches further one way and less far the other.
    float level = 0.0f;
    if (leans) {
        const vec3 square = upright() * math::kUp;
        level = std::atan(-glm::dot(square, yawForward(m_turretYaw)) / square.y);
    }
    const float pitch = math::clamp(want, level - math::radians(n.gunDown), level + math::radians(n.gunUp));
    m_gunPitch += math::clamp(pitch - m_gunPitch, -1.4f * dt, 1.4f * dt);
    return std::abs(off) < 0.10f && std::abs(want - pitch) < 0.03f;
}

void Robot::turretPose(World& w, float turretTurn) {
    float turn = turretTurn, pitch = m_gunPitch;
    if (m_chassis->leans()) {
        const vec3 way = glm::inverse(m_chassis->lean()) * (turnY(m_turretYaw - m_yaw) * vec3(0.0f, std::sin(m_gunPitch), -std::cos(m_gunPitch)));
        turn = yawTo(way);
        pitch = std::asin(math::clamp(way.y, -1.0f, 1.0f));
    }
    w.get<Transform>(m_torso).rotation = turnY(turn);
    w.get<Transform>(m_gun).rotation = turnX(pitch);
}

vec3 Robot::fightingSpot(RobotContext& c) {
    const Numbers n = numbers(c.tuning->robots);
    vec3 best = m_position;
    float bestScore = -1.0e9f;
    for (int i = 0; i < 16; ++i) {
        const float a = c.random(0.0f, math::kTau), r = c.random(n.keepFrom + 1.0f, std::max(std::min(n.keepWithin, n.spots), n.keepFrom + 2.0f));
        vec3 p = within(c, c.player.feet + vec3(std::cos(a) * r, 0.0f, std::sin(a) * r), 1.5f, c.player.feet);
        const auto on = c.nav->nearestPoint(p);
        if (!on || !dry(*on)) continue;
        p = *on;
        const float d = flatDistance(p, c.player.feet), way = flatDistance(p, m_position);
        const vec3 from = p + vec3(0, n.gunHeight, 0), to = c.player.chest();
        const float length = glm::length(to - from);
        const bool sees = !c.physics->raycast(Ray{from, (to - from) / std::max(length, 0.01f)}, length, kLayerWorld);
        float score = sees ? 6.0f : 0.0f;
        if (d < n.keepFrom) score -= (n.keepFrom - d) * 1.5f;
        if (d > n.keepWithin) score -= d - n.keepWithin;
        score -= std::abs(way - 9.0f) * 0.25f;
        if (way < 5.0f) score -= (5.0f - way) * 1.5f;                              // a shuffle is not a new spot
        score -= 1.6f * std::abs(std::sin(wrap(yawTo(p - m_position) - m_yaw)));  // nor does it like turning on the spot
        if (score > bestScore) {
            bestScore = score;
            best = p;
        }
    }
    return best;
}

void Robot::droverShoot(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const bool onYou = droverAims(c, sees ? c.playerThen.chest() : m_lastSeen + vec3(0, 1.1f, 0), dt);
    m_nextBurst -= dt;
    const vec3 from = muzzle(*c.world);
    if (m_shotsLeft > 0) {
        m_shotTimer -= dt;
        if (m_shotTimer > 0.0f) return;
        m_shotTimer += t.burstTime / static_cast<float>(std::max(t.burstShots - 1, 1));
        --m_shotsLeft;
        // Where you were a moment ago (and, with Aim Lead, where that would have taken you), as far
        // as the gun points there: run round it and the burst trails behind you.
        const float flight = glm::length(c.playerThen.chest() - from) / std::max(t.robotBulletSpeed, 1.0f);
        const vec3 at = c.playerThen.chest() + vec3(c.playerThen.velocity.x, 0.0f, c.playerThen.velocity.z) * ((t.aimLag + flight) * t.aimLead);
        const vec3 to = at - from;
        const float yaw = m_turretYaw + math::clamp(wrap(yawTo(to) - m_turretYaw), -0.07f, 0.07f);
        const float pitch = math::clamp(std::atan2(to.y, std::max(glm::length(vec2(to.x, to.z)), 0.3f)), m_gunPitch - 0.07f, m_gunPitch + 0.07f);
        const vec3 d = yawForward(yaw) * std::cos(pitch) + vec3(0, std::sin(pitch), 0);
        c.shoot(from, spreadDirection(d, t.robotSpread, c.random(0, 1), c.random(0, 1)), t.burstDamage);
        m_recoil = std::min(m_recoil + 0.35f, 1.0f);
        m_chassis->kick(0.4f / static_cast<float>(std::max(t.burstShots, 1)) * std::cos(wrap(m_turretYaw - m_yaw)));
        emit(c, Fx::RobotMuzzle, from, facing());
        if (m_shotsLeft == 0) {
            ++m_bursts;
            ++m_sinceMove;
        }
        return;
    }
    if (m_warn > 0.0f) {
        m_warn -= dt;
        if (m_warn <= 0.0f) {
            m_warn = 0.0f;
            m_shotsLeft = std::max(t.burstShots, 1);
            m_shotTimer = 0.0f;
            m_nextBurst = std::max(t.burstEvery - t.burstWarning, 0.1f); // bursts start this far apart
        }
        return;
    }
    if (m_nextBurst <= 0.0f && sees && onYou && !m_dashing && m_sinceMove < 2 && c.mayAttack()) {
        m_warn = std::max(t.burstWarning, 0.01f);
        emit(c, Fx::BarrelsSpin, from); // the name is from a gun it had once: what you hear is a gun charging up
    }
}

void Robot::droverFight(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const float distance = flatDistance(m_position, c.player.feet);
    droverShoot(c, dt, sees);
    const bool busy = m_warn > 0.0f || m_shotsLeft > 0;
    m_moveTime += dt;
    if (busy) m_chassis->slow(droverPace(c, t.droverFiring));
    if (m_dashing || m_moving) {
        // Without the wheels for a dash it stands there and cools.
        if (m_dashing && m_chassis->lost() >= 2 ? m_louvreTime <= 0.0f : arrived() || m_moveTime > 5.0f) m_dashing = m_moving = false;
        return;
    }
    if (busy || (m_sinceMove < 2 && sees && distance < t.droverFar && distance > t.droverNear * 0.7f)) {
        // Rolls slowly to and fro while it fires.
        if (arrived() || m_moveTime > 3.0f) {
            m_moveTime = 0.0f;
            const vec3 to = glm::normalize(c.player.feet - m_position + vec3(0, 0, 1.0e-4f));
            const vec3 side = vec3(-to.z, 0.0f, to.x) * (c.random(0, 1) < 0.5f ? -1.0f : 1.0f);
            const float back = distance < t.droverNear + 2.0f ? -2.5f : distance > t.droverFar - 3.0f ? 2.5f : 0.0f;
            const auto on = c.nav->nearestPoint(within(c, m_position + side * c.random(2.5f, 5.0f) + to * back, 1.5f, m_position));
            if (on && dry(*on))
                m_chassis->go(*c.nav, m_position, *on, droverPace(c, t.droverFiring), true);
        }
        return;
    }
    // Two bursts and it is too hot: off to another spot with the louvres open.
    if (m_sinceMove >= 2) {
        m_louvreTime = t.ventTime;
        m_dashing = true;
    }
    m_sinceMove = 0;
    m_moving = true;
    m_moveTime = 0.0f;
    if (m_dashing && m_chassis->lost() >= 2) {
        halt();
        return;
    }
    const vec3 spot = !sees && m_unseen > 1.0f ? within(c, m_lastSeen, 1.2f) : fightingSpot(c);
    m_chassis->go(*c.nav, m_position, spot, droverPace(c, m_dashing ? t.droverDash : t.droverFight), true);
}

// The gun is gone: a straight run at you. Step aside, or up onto something.
void Robot::droverRam(RobotContext& c, float dt, bool sees) {
    const Numbers n = numbers(c.tuning->robots);
    const vec3 there = sees ? c.player.feet : m_lastSeen;
    const float distance = flatDistance(m_position, there);
    if (!m_ramming) droverAims(c, there + vec3(0, 0.9f, 0), dt);
    if (m_ramRest > 0.0f) {
        halt();
        m_ramRest -= dt;
        return;
    }
    if (!canRam()) { // can't: only follows you about
        m_chassis->go(*c.nav, m_position, within(c, there, 1.2f), droverPace(c, n.fight), false);
        return;
    }
    if (m_ramming) {
        m_ramTime += dt;
        const vec3 d = glm::inverse(m_chassis->leans() ? upright() : turnY(m_yaw)) * (c.player.feet - m_position);
        if (!m_ramHit && c.player.alive && std::abs(d.x) < n.halfWidth && d.z < 0.3f && d.z > -n.nose && std::abs(d.y) < 0.4f && m_chassis->speed() > 2.0f) {
            m_ramHit = true;
            emit(c, Fx::Melee, m_position + vec3(0, 0.8f, 0) + yawForward(m_yaw) * 0.9f);
            c.hurtPlayer(n.ramDamage, m_position);
            halt();
        }
        if (m_ramHit || arrived() || m_ramTime > n.ramFrom / std::max(n.ramSpeed, 0.1f) + 1.5f) {
            m_ramming = false;
            m_ramRest = !m_ramHit && m_ramWall ? n.ramCrash : n.ramRest; // into something solid
            if (!m_ramHit && m_ramWall) emit(c, Fx::RobotFall, m_position + yawForward(m_yaw) * n.nose);
            m_louvreTime = m_ramRest;
            halt();
        }
        return;
    }
    const float off = wrap(yawTo(there - m_position) - m_yaw);
    if (m_ramWarn > 0.0f) {
        halt();
        // Keeps pointing at you until the last moment, then commits.
        if (m_ramWarn > 0.2f) m_chassis->turn(math::clamp(off * 5.0f, -math::radians(n.hullTurn), math::radians(n.hullTurn)));
        m_ramWarn -= dt;
        if (m_ramWarn <= 0.0f) {
            m_ramWarn = m_ramTime = 0.0f;
            m_ramHit = false;
            m_ramming = true;
            const vec3 ahead = m_position + yawForward(m_yaw) * (distance + 4.0f);
            const vec3 edge = within(c, ahead, 1.0f, m_position); // it does not leave its ground
            const NavRayHit wall = c.nav->raycast(m_position, ahead);
            m_ramWall = wall && flatDistance(m_position, wall.point) < flatDistance(m_position, edge) + 1.2f;
            m_chassis->go(*c.nav, m_position, m_ramWall ? wall.point : edge, droverPace(c, n.ramSpeed), false);
        }
        return;
    }
    const bool straight = sees && !c.nav->raycast(m_position, there);
    if (straight && distance < n.ramFrom) { // a ram waits for no turn: it has nothing else left
        halt();
        m_chassis->turn(math::clamp(off * 5.0f, -math::radians(n.hullTurn), math::radians(n.hullTurn)));
        if (std::abs(off) < 0.12f) {
            m_ramWarn = std::max(n.ramWarning, 0.01f);
            emit(c, Fx::RobotWarning, eye());
        }
    } else {
        m_chassis->go(*c.nav, m_position, within(c, there, 1.2f), droverPace(c, n.fight), false);
    }
}

// --- Mind -----------------------------------------------------------------------------------

void Robot::stepDrover(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    const Numbers n = numbers(t);
    m_moodTime += dt;
    m_clock += dt;
    const bool mast = !lost(m_mastPart);

    // --- Sight: a cone that follows the turret, and a short sense all round ---
    const float range = mast ? n.sight : std::min(n.blind, n.sight);
    float seen = exposure(c, m_mood == Mood::Hostile ? 220.0f : t.droverSightCone, range);
    if (seen <= 0.0f && mast && !c.player.crouched) seen = exposure(c, 360.0f, n.senses);
    if (seen > 0.0f) {
        const float d = glm::length(c.player.chest() - eye());
        float time = math::lerp(t.noticeNear, t.noticeFar, math::saturate((d - 5.0f) / std::max(n.sight - 5.0f, 1.0f)));
        if (c.player.crouched) time *= 2.0f;
        if (seen < 1.0f) time *= 1.5f;
        m_notice = std::min(m_notice + dt / std::max(time, 0.01f), 1.0f);
        m_lastSeen = c.player.feet;
        m_unseen = 0.0f;
        if (m_mood == Mood::Working && m_notice > 0.35f) setMood(c, Mood::Curious);
        if (m_notice >= 1.0f && m_mood != Mood::Hostile) setMood(c, Mood::Hostile);
    } else {
        m_unseen += dt;
        if (m_mood != Mood::Hostile) m_notice = std::max(m_notice - 0.5f * dt, 0.0f);
    }
    // --- Hearing ---
    if (m_mood != Mood::Hostile && mast) {
        for (const Noise& noise : c.noises) {
            if (glm::length(noise.position - m_position) > noise.radius) continue;
            m_lastSeen = noise.position;
            if (noise.gunfire) setMood(c, Mood::Searching);
            else if (m_mood == Mood::Working || m_mood == Mood::Curious) setMood(c, Mood::Curious);
            else setMood(c, Mood::Searching);
        }
    }

    // --- The sea ---
    if (stepTide(c, dt) == TideRetreat::State::Leaving) {
        droverLeaves(c, dt, seen > 0.0f);
        tankPose(c, dt);
        return;
    }
    if (m_locker && m_locker->busy(*this, c, dt, seen > 0.0f)) return;

    // --- What to do ---
    const auto look = [&](float yaw, float share = 1.0f) { // turret, with the gun level
        const float limit = math::radians(n.turretTurn) * share * dt;
        m_turretYaw = wrap(m_turretYaw + math::clamp(wrap(yaw - m_turretYaw), -limit, limit));
        m_gunPitch = math::damp(m_gunPitch, 0.0f, 3.0f, dt);
    };
    const float toLast = yawTo(m_lastSeen - m_position);
    const auto drive = [&](const vec3& to, float speed) { m_chassis->go(*c.nav, m_position, to, droverPace(c, speed), false); };
    switch (m_mood) {
    case Mood::Working:
        status(c, kLamp, 2.6f + 1.8f * std::sin(m_clock * 1.6f));
        look(m_yaw + 1.05f * std::sin(m_clock * 0.9f), 0.8f);
        if (waits()) { // for the ebb
            if (flatDistance(m_position, m_tide.goal()) > 2.0f) drive(m_tide.goal(), n.patrol);
        } else if (m_marches > 0.0f && !stranded()) {
            drive(m_marchTo, m_marches);
        } else if (!m_route.empty() && !stranded()) {
            if (m_wait > 0.0f) {
                m_wait -= dt;
                m_louvreTime = 0.1f; // cools down at every stop
            } else if (flatDistance(m_position, m_route[m_leg]) < 0.9f || m_chassis->atWater()) {
                nextStop(c);
                m_wait = t.patrolStop;
                halt();
            } else {
                drive(m_route[m_leg], n.patrol);
            }
        }
        break;
    case Mood::Curious:
        status(c, kLamp, 3.5f + 2.5f * std::sin(m_clock * 6.0f));
        if (m_moodTime < 1.0f) {
            halt();
            look(toLast);
        } else {
            drive(within(c, m_lastSeen, 1.2f), n.patrol);
            look(flatDistance(m_lastSeen, m_position) > 2.0f ? toLast + 0.5f * std::sin(m_clock * 1.6f) : m_yaw + 1.2f * std::sin(m_clock * 0.9f));
        }
        if (m_moodTime > t.curiousTime) setMood(c, Mood::Working);
        break;
    case Mood::Hostile:
        status(c, kRed, m_warn > 0.0f || m_ramWarn > 0.0f ? 14.0f : 6.0f);
        if (m_disarmed && stranded()) droverAims(c, m_lastSeen + vec3(0, 0.9f, 0), dt);
        else if (m_disarmed) droverRam(c, dt, seen > 0.0f);
        else if (m_kind == RobotKind::Bulwark) bulwarkFight(c, dt, seen > 0.0f);
        else if (m_locker) m_locker->fights(*this, c, dt, seen > 0.0f);
        else droverFight(c, dt, seen > 0.0f);
        if (m_disarmed && m_kind == RobotKind::Bulwark) bulwarkLobs(c, dt, seen > 0.0f);
        if (m_unseen > t.loseSightTime || !c.player.alive) {
            m_warn = m_ramWarn = 0.0f;
            m_shotsLeft = 0;
            m_dashing = m_ramming = false;
            setMood(c, Mood::Searching);
        }
        break;
    case Mood::Searching:
        status(c, kLamp, 5.0f + 3.0f * std::sin(m_clock * 9.0f));
        if (m_kind == RobotKind::Bulwark) bulwarkLobs(c, dt, seen > 0.0f);
        if (m_moodTime < 0.6f) {
            halt();
        } else if (m_searchStop < 3) {
            if (m_searchStop == 0 || m_moving) {
                if (m_searchStop == 0) {
                    drive(within(c, m_lastSeen, 1.2f), n.fight * 0.8f);
                    m_moving = true;
                }
                if (m_moodTime > 1.0f && arrived()) {
                    m_moving = false;
                    m_wait = 1.4f;
                    ++m_searchStop;
                }
            } else {
                m_wait -= dt;
                if (m_wait <= 0.0f) { // then two places near it
                    const auto p = c.nav->randomPoint(within(c, m_lastSeen, 1.2f), 9.0f);
                    drive(p ? within(c, *p, 1.2f) : m_position, n.fight * 0.8f);
                    m_moving = true;
                }
            }
        }
        look(m_searchStop == 0 && flatDistance(m_lastSeen, m_position) > 3.0f ? toLast + 0.4f * std::sin(m_clock * 2.0f) : m_yaw + 1.3f * std::sin(m_clock * 0.9f));
        if (m_moodTime > t.searchTime) setMood(c, Mood::Working);
        break;
    }
    if (stranded()) halt(); // in the water: it only turns
    tankPose(c, dt);
}

// Off to high ground, whatever its mood: it shoots back as it goes, if it can do that driving, and
// does not come after you.
void Robot::droverLeaves(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const Numbers n = numbers(t);
    m_chassis->go(*c.nav, m_position, m_tide.goal(), droverPace(c, n.fight), false);
    if (m_kind == RobotKind::Bulwark) bulwarkLobs(c, dt, sees);
    if (m_mood == Mood::Hostile) {
        status(c, kRed, m_warn > 0.0f ? 14.0f : 6.0f);
        if (m_kind == RobotKind::Drover && !m_disarmed) {
            droverShoot(c, dt, sees);
            if (m_sinceMove >= 2) { // too hot, as ever
                m_sinceMove = 0;
                m_louvreTime = t.ventTime;
                m_nextBurst = std::max(m_nextBurst, t.ventTime);
            }
        } else {
            droverAims(c, (sees ? c.player.feet : m_lastSeen) + vec3(0, 1.1f, 0), dt);
        }
        if (m_unseen > t.loseSightTime || !c.player.alive) {
            m_warn = 0.0f;
            m_shotsLeft = 0;
            setMood(c, Mood::Searching);
        }
        return;
    }
    status(c, kLamp, 3.5f + 2.5f * std::sin(m_clock * 6.0f));
    const float limit = math::radians(n.turretTurn) * dt;
    m_turretYaw = wrap(m_turretYaw + math::clamp(wrap(m_yaw + 0.6f * std::sin(m_clock * 0.9f) - m_turretYaw), -limit, limit));
    m_gunPitch = math::damp(m_gunPitch, 0.0f, 3.0f, dt);
    if (m_moodTime > (m_mood == Mood::Searching ? t.searchTime : t.curiousTime) && m_mood != Mood::Working) setMood(c, Mood::Working);
}

void Robot::stepDummy(RobotContext& c, float dt) {
    // Turns slowly, so every side comes round, and opens up for three seconds in every seven.
    m_clock += dt;
    if (!m_held) m_chassis->turn(math::radians(24.0f));
    m_turretYaw = m_yaw + m_heldTurret;
    m_gunPitch = m_heldPitch;
    if (m_held ? m_heldOpen : std::fmod(m_clock, 7.0f) > 4.0f) m_louvreTime = 0.1f;
    status(c, kLamp, 3.0f);
    droverPose(c, dt);
}

// A leg carries on until its broken wheel is off.
void Robot::wheelsLetGo(RobotContext& c) {
    World& w = *c.world;
    std::erase_if(m_wheelsGoing, [&](size_t i) {
        for (const Entity child : w.children(m_chassis->legs()[i].wheel))
            if (w.has<Hanging>(child)) return false;
        m_chassis->lose(i);
        if (!canRam()) m_ramWarn = 0.0f, m_ramming = false;
        return true;
    });
}

void Robot::tankPose(RobotContext& c, float dt) {
    if (m_kind == RobotKind::Bulwark) bulwarkPose(c, dt);
    else if (m_locker) m_locker->pose(*this, c, dt);
    else droverPose(c, dt);
}

void Robot::droverPose(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    World& w = *c.world;
    m_flinch = std::max(m_flinch - 4.0f * dt, 0.0f);
    wheelsLetGo(c);
    m_chassis->settle = m_warn > 0.0f || m_shotsLeft > 0 ? 0.055f : m_ramWarn > 0.0f || m_ramming ? 0.08f : 0.0f;
    const vec3 before = m_position;
    m_chassis->step(w, *c.physics, *c.nav, m_position, m_yaw, math::radians(t.droverTurn), m_ramming ? 11.0f : 5.0f, dt);
    if (dt > 0.0f) m_velocity = (m_position - before) / dt;
    Transform& root = w.get<Transform>(m_root);
    root.position = m_position;
    root.rotation = turnY(m_yaw);
    if (m_disarmed) m_gunPitch = math::damp(m_gunPitch, -0.2f, 4.0f, dt);
    turretPose(w, wrap(m_turretYaw - m_yaw));
    hullShapePose(w);
    // Before a burst the gun draws back into the turret and its mouth lights up (RobotSigns). It is all the way
    // back well before the warning ends, and the first shot lets it go.
    m_charge = m_warn > 0.0f ? 1.0f - math::saturate(m_warn / std::max(t.burstWarning, 0.01f)) : 0.0f;
    m_recoil = math::damp(m_recoil, 0.0f, 16.0f, dt);
    const float back = std::max(kDraws * smooth(math::saturate(m_charge / 0.7f)), kKicks * m_recoil);
    Transform& gun = w.get<Transform>(m_gun);
    gun.position = kGun - kTurret + gun.rotation * vec3(0, 0, back);

    m_louvreTime = std::max(m_louvreTime - dt, 0.0f);
    m_louvre = math::saturate(m_louvre + (m_louvreTime > 0.0f ? dt / 0.35f : -dt / 0.5f));
    w.get<Transform>(m_flap).rotation = turnX(-math::radians(kFlapOpen) * smooth(m_louvre));
    // The radiator only glows when you can hit it.
    const float hot = lost(m_flapPart) ? 1.0f : m_louvre;
    const float power = 0.15f + hot * (5.5f + 1.2f * std::sin(m_clock * 5.0f));
    for (const Piece& p : m_pieces)
        if (p.part >= 0 && p.lamp)
            if (auto* mr = w.tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = power;
    if (auto* model = w.tryGet<RobotModel>(m_root)) model->glow("weak_vent", kAmber, power);
}

// --- Damage ---------------------------------------------------------------------------------

void Robot::throwPart(RobotContext& c, int part, const vec3& push, float wait) {
    World& w = *c.world;
    TearOff off;
    off.root = m_root;
    off.meshes = meshesOf(part);
    off.push = push;
    off.wait = wait;
    off.life = c.random(14.0f, 20.0f);
    const auto wheel = std::find(m_wheelParts.begin(), m_wheelParts.end(), part);
    for (const Piece& p : m_pieces) {
        if (p.part != part || !w.valid(p.entity) || off.node != kNullEntity) continue;
        off.node = w.parent(p.entity);
        off.at = w.get<Transform>(p.entity).position;
        if (m_locker && wheel == m_wheelParts.end()) off.turn = w.get<Transform>(p.entity).rotation; // its pods point up
        off.size = w.get<Transform>(p.entity).scale;
        off.look = w.tryGet<MeshRenderer>(p.entity);
    }
    if (off.node == kNullEntity) return;
    if (part == m_gunPart) {
        off.how = Tear::Droop;
        off.sizedBy = 2;
    }
    if (part == m_mastPart) {
        off.how = Tear::Tip;
        if (auto* mr = w.tryGet<MeshRenderer>(m_eye)) mr->visible = false;
    }
    if (wheel != m_wheelParts.end()) {
        // Rolls on the way it was going.
        const Chassis::Leg& leg = m_chassis->legs()[static_cast<size_t>(wheel - m_wheelParts.begin())];
        off.how = Tear::Wheel;
        off.node = leg.wheel;
        const quat turn = turnY(m_yaw);
        const float side = leg.right ? 1.0f : -1.0f, speed = m_chassis->speed() + c.random(-1.2f, 1.2f);
        off.push = 0.25f * push + turn * vec3(side * c.random(0.5f, 1.1f), 0.0f, -speed * 0.5f);
        off.spin = turn * vec3(-speed / m_chassis->radius(), 0.0f, 0.0f);
    }
    if (const Entity e = comeLoose(c, off); e != kNullEntity) m_hanging.push_back(e);
    takeOff(c, [&](const Piece& p) { return p.part == part && w.valid(p.entity); });
}

// Of the model: what goes with a part, itself first.
std::vector<std::string> Robot::meshesOf(int part) const {
    std::vector<std::string> meshes{m_body.parts[static_cast<size_t>(part)].name};
    if (part == m_mastPart) meshes.push_back("eye_lamp");
    return meshes;
}

std::vector<std::string> Robot::turretMeshes() const {
    if (m_kind == RobotKind::Bulwark)
        return {"body_turret", "plate_turret_L_1", "plate_turret_R_1", "plate_turret_L_2", "plate_turret_R_2", "part_gun", "part_mast", "part_sight", "eye_lamp", "body_launcher"};
    return {"body_turret", "plate_turret_L", "plate_turret_R", "part_gun", "part_mast", "eye_lamp"};
}

void Robot::takeOff(RobotContext& c, const std::function<bool(const Piece&)>& which) {
    World& w = *c.world;
    std::erase_if(m_pieces, [&](const Piece& p) {
        if (!which(p)) return false;
        if (!w.valid(p.entity)) return true;
        w.remove<HitShape>(p.entity);
        w.remove<RigidBody>(p.entity);
        w.destroy(p.entity);
        return true;
    });
}

void Robot::losesPart(RobotContext& c, int part, const vec3& push, float wait) {
    m_body.parts[static_cast<size_t>(part)].broken = true;
    if (std::any_of(m_tiles.begin(), m_tiles.end(), [&](const Tile& t) { return t.part == part; })) {
        bulwarkSheds(c, part, m_lastHit, push);
        return;
    }
    throwPart(c, part, push, wait);
    if (m_locker) m_locker->loses(*this, c, part);
    if (part == m_gunPart) {
        m_disarmed = true;
        m_warn = 0.0f;
        m_shotsLeft = 0;
        m_dashing = m_moving = false;
        halt();
    }
    for (size_t i = 0; i < m_wheelParts.size(); ++i) {
        if (part != m_wheelParts[i]) continue;
        m_crippled = true;
        m_wheelsGoing.push_back(i); // the leg carries on until the wheel is off
    }
}

// --- The end --------------------------------------------------------------------------------

// The power goes, then one leg after another, the one nearest the last hit first.
void Robot::droverDies(RobotContext& c) {
    const size_t n = m_chassis->legs().size();
    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i) order[i] = i;
    const auto away = [&](size_t i) { return flatDistance(vec3(c.world->worldMatrix(m_chassis->legs()[i].hub)[3]), m_lastHit); };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return away(a) < away(b); });
    m_givesWay.assign(n, 0.0f);
    for (size_t i = 0; i < n; ++i) m_givesWay[order[i]] = m_burst ? 0.22f + 0.05f * static_cast<float>(i) : 0.24f + 0.14f * static_cast<float>(i) + c.random(0.0f, 0.05f);
    m_landed = 0.0f;
    const vec3 push = glm::inverse(turnY(m_yaw)) * m_lastPush;
    m_chassis->kick(push.z * 0.9f, -push.x * 0.9f);
}

// The turret with everything that is still on it, as one piece.
void Robot::throwTurret(RobotContext& c, const vec3& push, const vec3& spin) {
    World& w = *c.world;
    TearOff off;
    off.root = m_root;
    off.node = m_torso;
    off.meshes = turretMeshes();
    off.at = vec3(0, 0.12f, 0);
    off.size = {0.44f, 0.30f, 0.78f};
    if (m_kind == RobotKind::Bulwark) {
        off.at = vec3(0, 0.20f, 0.19f);
        off.size = {0.96f, 0.50f, 1.43f};
        std::erase_if(m_tiles, [&](const Tile& t) { return w.parent(t.entity) == m_torso; });
    }
    off.how = Tear::Lift;
    if (!lost(m_gunPart))
        for (const float x : {-0.04f, 0.04f})
            for (const float y : {-0.05f, 0.05f}) off.ends.push_back(vec3(w.worldMatrix(m_muzzle) * vec4(x, y, 0, 1)));
    // It must not lie with its sensor head in the ground either.
    const bool heavy = m_kind == RobotKind::Bulwark;
    const vec3 head = heavy ? vec3(0.10f, 0.79f, 0.52f) : vec3(0.0f, 0.413f, 0.11f); // from the turret's pivot
    if (heavy || !lost(m_mastPart))
        for (const float x : {-0.07f, 0.07f})
            for (const float z : {-0.07f, 0.07f}) off.ends.push_back(vec3(w.worldMatrix(m_torso) * vec4(head + vec3(x, 0, z), 1)));
    off.push = push;
    off.spin = spin;
    off.life = c.random(14.0f, 20.0f);
    if (const Entity e = comeLoose(c, off); e != kNullEntity) m_hanging.push_back(e);
    takeOff(c, [&](const Piece& p) {
        if (!w.valid(p.entity)) return true;
        if (!onTurret(w, p)) return false;
        if (p.part > 0) m_body.parts[static_cast<size_t>(p.part)].broken = true;
        return true;
    });
    m_turretOff = true;
}

bool Robot::onTurret(const World& w, const Piece& p) const {
    const Entity on = w.parent(p.entity);
    return on == m_torso || on == m_gun || on == m_barrel || on == m_camera;
}

void Robot::wreckCollides(World& w) {
    for (const Piece& p : m_pieces)
        if (w.valid(p.entity) && w.parent(p.entity) == m_chassis->hull())
            if (auto* rb = w.tryGet<RigidBody>(p.entity)) rb->collidesWith = kLayerDebris;
}

// What was still holding on comes off with the blow.
void Robot::droverHitsGround(RobotContext& c) {
    World& w = *c.world;
    emit(c, Fx::RobotFall, m_position);
    m_chassis->kick(c.random(-0.5f, 0.5f), c.random(-0.6f, 0.6f), 0.9f);
    wreckCollides(w);
    int wheels = 0;
    for (int part = 1; part < static_cast<int>(m_body.parts.size()); ++part) {
        if (lost(part) || part == m_roofPart) continue;
        const bool wheel = std::find(m_wheelParts.begin(), m_wheelParts.end(), part) != m_wheelParts.end();
        const bool plate = m_body.parts[static_cast<size_t>(part)].kind == PartKind::Plate && part != m_flapPart;
        if (!wheel && !plate) continue;
        if (c.random(0, 1) > (plate ? 0.7f : 0.5f) || (wheel && ++wheels > 2)) continue;
        losesPart(c, part, vec3(c.random(-0.6f, 0.6f), c.random(0.6f, 1.6f), c.random(-0.6f, 0.6f)), c.random(0.0f, 0.22f));
    }
}

void Robot::droverShutsDown(RobotContext& c, float dt) {
    const bool heavy = m_kind == RobotKind::Bulwark;
    const float kFall = heavy ? 0.5f : 0.36f; // how long a leg takes to give way
    const float t = m_deadTime, before = t - dt;
    const auto passes = [&](float when) { return before < when && t >= when; };
    m_chassis->settle = 0.0f;
    m_warn = m_ramWarn = 0.0f;
    m_shotsLeft = 0;
    float last = 0.0f;
    for (size_t i = 0; i < m_givesWay.size(); ++i) {
        const float u = math::saturate((t - m_givesWay[i]) / kFall);
        m_chassis->buckle(i, u * u * (i % 3 == 0 ? 1.0f : 0.93f)); // it never lies quite level
        last = std::max(last, m_givesWay[i] + kFall);
        if (passes(m_givesWay[i])) emit(c, Fx::Tear, vec3(c.world->worldMatrix(m_chassis->legs()[i].shin)[3]));
    }
    // The turret runs down, the gun sinks and the louvres fall open.
    m_turretYaw = wrap(m_turretYaw + 0.9f * std::exp(-3.0f * t) * dt * (m_id % 2 ? 1.0f : -1.0f));
    m_gunPitch = math::damp(m_gunPitch, -0.30f, 3.5f, dt);
    m_louvreTime = 1.0f;
    if (m_burst && passes(0.16f)) {
        // The radiator goes up: the louvres fly and the turret jumps off its ring.
        const vec3 at = vec3(c.world->worldMatrix(m_chassis->hull()) * vec4(0, 0, heavy ? 1.6f : 0.6f, 1)), back = -yawForward(m_yaw);
        emit(c, Fx::PartBreak, at, back);
        if (!lost(m_flapPart)) losesPart(c, m_flapPart, back * 4.0f + vec3(0, 2.5f, 0));
        if (heavy && !lost(m_roofPart)) losesPart(c, m_roofPart, back * 1.0f + vec3(0, 5.0f, 0));
        m_chassis->kick(-1.2f, 0.0f, 1.0f);
        throwTurret(c, vec3(c.random(-0.8f, 0.8f), c.random(3.8f, 4.8f), c.random(-0.8f, 0.8f)) - back * 0.6f, vec3(c.random(-4, 4), c.random(-2, 2), c.random(-4, 4)));
    }
    tankPose(c, dt);
    if (m_landed == 0.0f && t >= last) {
        m_landed = t;
        droverHitsGround(c);
    }
    // Then the turret slides off to the lower side.
    if (m_landed > 0.0f && !m_burst && passes(m_landed + 0.14f)) {
        const vec3 low = glm::inverse(glm::quat_cast(mat3(withoutScale(c.world->worldMatrix(m_chassis->hull()))))) * vec3(0, -1, 0);
        const vec3 side = turnY(m_yaw) * (std::abs(low.x) > std::abs(low.z) ? vec3(low.x < 0 ? -1 : 1, 0, 0) : vec3(0, 0, low.z < 0 ? -1 : 1));
        throwTurret(c, side * 1.5f + vec3(0, 0.9f, 0), glm::cross(math::kUp, side) * 2.5f);
    }
    // The lamp stutters out and the radiator cools.
    const float left = 1.0f - math::saturate(t / 0.55f);
    status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 8.0f * left : 0.0f);
    const float hot = (m_burst ? 9.0f : 4.0f) * (1.0f - math::saturate(t / 1.6f));
    if (auto* model = c.world->tryGet<RobotModel>(m_root))
        for (const char* vent : {"weak_vent", "weak_radiator_rear", "weak_radiator_roof"})
            if (m_body.find(vent) >= 0) model->glow(vent, kAmber, hot);
    for (const Piece& p : m_pieces)
        if (p.lamp && p.part >= 0)
            if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = hot;
    if (m_landed > 0.0f && t >= m_landed + 1.0f) m_finished = true; // a wreck from now on
}

} // namespace wl
