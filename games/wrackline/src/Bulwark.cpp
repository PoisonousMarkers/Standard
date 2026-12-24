// The Bulwark: six wheels, tiles all round, a rail gun that shows you where it will shoot, and
// tubes that lob shells over whatever you hide behind. Both its radiators open after every shot.
// It hunts, rams and falls like the Drover (Drover.cpp); this is what is its own.
// Nodes and part names are those of models/bulwark.glb (art/.../model-conventions-style-c.md).
#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kLamp = color::hex(0xeaf1ff);
const vec3 kShell = color::hex(0xd9d5c8), kPlate = color::hex(0xc4bfb0), kDark = color::hex(0x2c2f31);

// Front is -Z, +X is its right. Metres above the ground, all measured from the model.
const vec3 kHull{0.0f, 1.23f, 0.0f}, kTurret{0.0f, 1.65f, -0.1f}, kGun{0.0f, 1.86f, -0.4f}, kBarrel{0.0f, 1.86f, -0.588f}, kMuzzle{0.0f, 1.86f, -2.5f},
    kSight{-0.27f, 2.10f, -0.16f}, kTubes{0.45f, 1.905f, 0.65f}, kRear{0.0f, 1.468f, 1.613f}, kRoof{0.0f, 1.60f, 0.7985f};
constexpr float kRearOpen = 105.0f, kRoofOpen = 60.0f; // degrees; from 65 on the roof's would stand in the turning turret
constexpr float kFlight = 1.2f; // s a shell is in the air

ChassisSpec spec() {
    ChassisSpec s;
    s.hull = kHull;
    s.wheelRadius = 0.44f;
    s.travelUp = 0.16f;
    s.travelDown = 0.105f;
    s.foldTo = 0.80f;
    s.steering = 1.5f;
    struct End { const char* name; float hip, knee, hub; };
    for (const End& e : {End{"F", -1.02f, -1.52f, -1.32f}, End{"M", 0.02f, 0.245f, 0.155f}, End{"R", 1.06f, 1.56f, 1.36f}})
        for (const float x : {-1.0f, 1.0f}) {
            static const char* names[] = {"FL", "FR", "ML", "MR", "RL", "RR"};
            s.wheels.push_back({names[s.wheels.size()], {0.66f * x, 1.12f, e.hip}, {0.75f * x, 1.0f, e.knee}, {1.10f * x, 0.44f, e.hub}});
        }
    return s;
}

float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat along(const vec3& d) {
    const vec3 n = glm::normalize(d);
    return turnY(std::atan2(-n.x, -n.z)) * turnX(std::asin(n.y));
}
float smooth(float x) { return x * x * (3.0f - 2.0f * x); }
// With the gun back over it the roof's louvre has no room; `off`: the turret against the hull.
float roofRoom(float off) { return 1.0f - glm::smoothstep(math::radians(130.0f), math::radians(150.0f), std::abs(std::remainder(off, math::kTau))); }
} // namespace

Robot::Numbers Robot::bulwarkNumbers(const RobotTuning& t) {
    Numbers n;
    n.patrol = t.bulwarkPatrol;
    n.fight = n.dash = n.firing = t.bulwarkFight;
    n.keepFrom = t.bulwarkNear;
    n.keepWithin = t.bulwarkFar;
    n.spots = t.bulwarkFar;
    n.hullTurn = t.bulwarkTurn;
    n.turretTurn = t.bulwarkTurret;
    n.gunUp = 25.0f;
    n.gunDown = 8.0f;
    n.sight = t.bulwarkSees;
    n.senses = t.droverSenses;
    n.blind = t.bulwarkSees;
    n.gunHeight = kGun.y;
    n.ramSpeed = t.bulwarkRamSpeed;
    n.ramDamage = t.bulwarkRamDamage;
    n.ramWarning = t.bulwarkRamWarning;
    n.ramRest = t.ramRest;
    n.ramCrash = t.bulwarkCrash;
    n.ramFrom = 18.0f;
    n.halfWidth = 1.45f;
    n.nose = 2.05f;
    return n;
}

void Robot::buildBulwark(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    World& w = *c.world;
    m_body.core = m_body.maxCore = t.bulwarkCore;
    const int core = m_body.add("body", PartKind::Core);
    const int front = m_body.add("plate_front", PartKind::Plate, t.bulwarkFront);
    const int sides[] = {m_body.add("plate_side_L", PartKind::Plate, t.bulwarkSide), m_body.add("plate_side_R", PartKind::Plate, t.bulwarkSide)};
    const int turrets[] = {m_body.add("plate_turret_L", PartKind::Plate, t.bulwarkSide), m_body.add("plate_turret_R", PartKind::Plate, t.bulwarkSide)};
    m_flapPart = m_body.add("plate_louvre_rear", PartKind::Plate, t.bulwarkLouvre);
    m_roofPart = m_body.add("plate_louvre_roof", PartKind::Plate, t.bulwarkLouvre);
    const int rear = m_body.add("weak_radiator_rear", PartKind::Weak), roof = m_body.add("weak_radiator_roof", PartKind::Weak);
    m_gunPart = m_body.add("part_gun", PartKind::Part, t.bulwarkGun);
    m_sightPart = m_body.add("part_sight", PartKind::Part, t.bulwarkSight);

    if (c.art->bulwark) w.add<RobotModel>(m_root).set(c.art->bulwark);
    m_turretYaw = m_yaw;
    m_chassis = std::make_unique<Chassis>();
    const ChassisSpec s = spec();
    m_chassis->build(w, m_root, s);
    const Entity hull = m_chassis->hull();
    m_torso = node(c, hull, kTurret - kHull, "turret");
    m_gun = node(c, m_torso, kGun - kTurret, "gun");
    m_barrel = node(c, m_gun, kBarrel - kGun, "barrel");
    m_muzzle = node(c, m_barrel, kMuzzle - kBarrel, "muzzle");
    m_camera = node(c, m_torso, kSight - kTurret, "sight");
    m_flap = node(c, hull, kRear - kHull, "louvre_rear");
    m_roofFlap = node(c, hull, kRoof - kHull, "louvre_roof");

    const auto box = [&](Entity parent, const vec3& origin, int part, const vec3& at, const vec3& size, const vec3& colour, const quat& turn = quat(1, 0, 0, 0)) {
        return piece(c, parent, part, Shape::Box, at - origin, size, colour, turn);
    };
    // One tile of a group that shares its health. Pass 02 of the model has none on the turret's front.
    m_tilesOf.assign(m_body.parts.size(), 0);
    const auto tile = [&](Entity parent, const vec3& origin, int part, const char* mesh, const vec3& at, const vec3& size, const quat& turn = quat(1, 0, 0, 0)) {
        if (const auto* model = w.tryGet<RobotModel>(m_root); model && model->partsOf(mesh).empty()) return;
        ++m_tilesOf[static_cast<size_t>(part)];
        m_tiles.push_back({box(parent, origin, part, at, size, kPlate, turn), part, mesh, {}});
    };
    box(hull, kHull, core, {0, 1.14f, -0.02f}, {1.20f, 0.36f, 3.19f}, kShell);
    box(hull, kHull, core, {0, 0.915f, 0.03f}, {0.94f, 0.13f, 2.90f}, kDark);
    box(hull, kHull, core, {0, 1.4375f, 0.08f}, {1.02f, 0.255f, 2.74f}, kShell);
    box(hull, kHull, core, {0, 1.12f, -1.67f}, {0.76f, 0.34f, 0.16f}, kDark); // the nose
    box(hull, kHull, core, {0, 1.27f, 1.42f}, {0.92f, 0.46f, 0.31f}, kDark);  // round the rear radiator
    // Their louvres are wider, and reach as far down as the hull around them, so that nothing gets in from the side while those are shut.
    lamp(c, hull, rear, Shape::Box, vec3(0, 1.27f, 1.574f) - kHull, {0.79f, 0.38f, 0.03f}, kAmber, 0.2f);
    lamp(c, hull, roof, Shape::Box, vec3(0, 1.562f, 1.008f) - kHull, {0.79f, 0.03f, 0.38f}, kAmber, 0.2f);
    // The hull's sides lean in, and its front bends twice.
    const auto lean = [](float x) { return glm::angleAxis(math::radians(30.0f) * x, vec3(0, 0, 1)); };
    for (const float x : {-1.0f, 1.0f}) {
        tile(hull, kHull, front, x < 0.0f ? "plate_front_1" : "plate_front_2", {0.285f * x, 1.425f, -1.435f}, {0.55f, 0.08f, 0.52f}, turnX(math::radians(-43.0f)));
        if (m_tiles.empty() || m_tiles.back().part != front) continue;
        std::vector<Entity>& more = m_tiles.back().more;
        more.push_back(box(hull, kHull, front, {0.225f * x, 1.59f, -1.03f}, {0.45f, 0.07f, 0.50f}, kPlate));
        more.push_back(box(hull, kHull, front, {0.545f * x, 1.41f, -1.37f}, {0.07f, 0.36f, 0.30f}, kPlate, lean(x)));
        more.push_back(box(hull, kHull, front, {0.115f * x, 0.90f, -1.41f}, {0.23f, 0.13f, 0.32f}, kPlate));
    }
    for (const int side : {0, 1}) {
        const float x = side == 0 ? -1.0f : 1.0f;
        static const char* names[2][3] = {{"plate_side_L_1", "plate_side_L_2", "plate_side_L_3"}, {"plate_side_R_1", "plate_side_R_2", "plate_side_R_3"}};
        // From the back. On the right there is a bay of tools in front of the middle one.
        const float at[] = {0.929f, side == 0 ? 0.05f : 0.226f, -0.829f}, length[] = {0.69f, side == 0 ? 1.04f : 0.69f, 0.69f};
        for (int k = 0; k < 3; ++k) tile(hull, kHull, sides[side], names[side][k], {0.558f * x, 1.425f, at[k]}, {0.07f, 0.36f, length[k]}, lean(x));
        tile(m_torso, kTurret, turrets[side], side == 0 ? "plate_turret_L_1" : "plate_turret_R_1", {0.374f * x, 1.956f, 0.1f}, {0.21f, 0.27f, 0.79f}); // a cheek
        tile(m_torso, kTurret, turrets[side], side == 0 ? "plate_turret_L_2" : "plate_turret_R_2", {0.296f * x, 1.86f, -0.51f}, {0.32f, 0.21f, 0.36f}); // beside the gun
        m_tubes[static_cast<size_t>(side)] = node(c, m_torso, vec3(kTubes.x * x, kTubes.y, kTubes.z) - kTurret, side == 0 ? "smoke_L" : "smoke_R");
    }
    box(m_flap, kRear, m_flapPart, {0, 1.275f, 1.612f}, {0.84f, 0.42f, 0.074f}, kDark);
    box(m_roofFlap, kRoof, m_roofPart, {0, 1.597f, 1.004f}, {0.84f, 0.066f, 0.42f}, kDark);
    box(m_torso, kTurret, core, {0, 1.80f, -0.05f}, {0.82f, 0.42f, 1.10f}, kShell);
    box(m_torso, kTurret, core, {0, 1.86f, 0.62f}, {0.76f, 0.30f, 0.36f}, kShell);
    box(m_torso, kTurret, core, {0, 1.865f, 0.66f}, {0.95f, 0.13f, 0.27f}, kDark); // the tubes for its shells
    m_eye = lamp(c, m_torso, -1, Shape::Box, vec3(0.1f, 2.375f, 0.42f) - kTurret, {0.18f, 0.02f, 0.18f}, kLamp, 3.0f);
    piece(c, m_torso, -1, Shape::Box, vec3(0.1f, 2.25f, 0.42f) - kTurret, {0.10f, 0.40f, 0.10f}, kDark);
    box(m_camera, kSight, m_sightPart, {-0.27f, 2.184f, -0.165f}, {0.17f, 0.17f, 0.37f}, kDark);
    box(m_barrel, kBarrel, m_gunPart, {0, 1.86f, -1.50f}, {0.18f, 0.18f, 2.00f}, kDark);
    for (size_t i = 0; i < s.wheels.size(); ++i) {
        const ChassisSpec::Wheel& at = s.wheels[i];
        const Chassis::Leg& leg = m_chassis->legs()[i];
        const vec3 arm = at.knee - at.hip, shin(0.0f, at.hub.y - at.knee.y, at.hub.z - at.knee.z); // which stands upright, inside the wheel
        const float out = at.hub.x < 0.0f ? -1.0f : 1.0f;
        piece(c, leg.arm, core, Shape::Box, arm * 0.5f + vec3(0.03f * out, 0.01f, 0), {0.36f, 0.32f, glm::length(arm) + 0.32f}, kShell, along(arm));
        piece(c, leg.shin, core, Shape::Box, shin * 0.40f + vec3(0.054f * out, 0, 0), {0.31f, 0.30f, glm::length(shin) * 1.15f}, kShell, along(shin));
        m_wheelParts.push_back(m_body.add(std::string("part_wheel_") + at.name, PartKind::Part, t.bulwarkWheel));
        piece(c, leg.hub, m_wheelParts.back(), Shape::Wheel, vec3(0.003f * out, 0, 0), {0.28f, 0.88f, 0.88f}, kDark);
    }

    if (auto* model = w.tryGet<RobotModel>(m_root)) {
        model->bind("root", m_root);
        model->bind("hull", hull);
        model->bind("turret", m_torso);
        model->bind("gun", m_gun);
        model->bind("barrel", m_barrel);
        model->bind("muzzle", m_muzzle);
        model->bind("sight", m_camera);
        model->bind("louvre_rear", m_flap);
        model->bind("louvre_roof", m_roofFlap);
        for (size_t i = 0; i < s.wheels.size(); ++i) {
            const std::string end = s.wheels[i].name;
            const Chassis::Leg& leg = m_chassis->legs()[i];
            model->bind("arm_" + end, leg.arm);
            model->bind("shin_" + end, leg.shin);
            model->bind("steer_" + end, leg.hub);
            model->bind("wheel_" + end, leg.wheel);
        }
    }
}

// --- Its two weapons ------------------------------------------------------------------------

float Robot::railFreeze(const RobotTuning& t) const { return lost(m_sightPart) ? t.railFreezeBlind : t.railFreeze; }

// While it charges: from the muzzle to where the shot will end.
bool Robot::railLine(vec3& from, vec3& way, bool& frozen, const World& world) const {
    if ((m_kind != RobotKind::Bulwark && m_kind != RobotKind::Heron) || m_dead || m_disarmed || m_warn <= 0.0f) return false;
    frozen = m_railLocked;
    from = frozen ? m_railFrom : muzzle(world);
    way = frozen ? m_railWay : gunWay(world);
    return true;
}

void Robot::bulwarkLobs(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    m_sinceLob += dt;
    if (sees || !c.player.alive || m_unseen < t.shellsAfter || m_sinceLob < t.shellsEvery) return;
    if (flatDistance(m_position, m_lastSeen) > t.shellReach || m_warn > 0.0f || !c.mayAttack(m_position)) return;
    m_sinceLob = 0.0f;
    // One where it last saw you, one to each side of it: stay and it hurts, a few steps are enough.
    const vec3 to = glm::normalize(vec3(m_lastSeen.x - m_position.x, 0, m_lastSeen.z - m_position.z) + vec3(0, 0, 1.0e-4f)), side(-to.z, 0, to.x);
    const float turn = c.random(-0.6f, 0.6f);
    for (int i = 0; i < 3; ++i) {
        const vec3 at = c.onSlope(m_lastSeen + turnY(turn) * side * (t.shellRadius * 1.1f * static_cast<float>(i - 1)), m_lastSeen);
        const Entity tube = m_tubes[static_cast<size_t>(i % 2)];
        const vec3 from = vec3(c.world->worldMatrix(tube)[3]);
        c.lob(from, at, kFlight, t.shellDamage, t.shellRadius);
        emit(c, Fx::Lob, from);
    }
    m_chassis->kick(-0.12f);
}

void Robot::bulwarkFight(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const Numbers n = numbers(t);
    const float distance = flatDistance(m_position, c.player.feet);
    bulwarkLobs(c, dt, sees);
    m_nextBurst -= dt;
    m_moveTime += dt;
    if (m_warn > 0.0f) {
        halt();
        m_warn -= dt;
        if (!m_railLocked && m_warn > railFreeze(t)) droverAims(c, sees ? c.player.chest() : m_lastSeen + vec3(0, 1.1f, 0), dt);
        else if (!m_railLocked) { // also when its sight goes in the middle of a charge
            m_railLocked = true;
            m_railFrom = muzzle(*c.world);
            m_railWay = gunWay(*c.world);
            emit(c, Fx::RailLocked, m_railFrom);
        }
        if (m_warn > 0.0f) return;
        m_warn = 0.0f;
        const vec3 from = m_railFrom, way = m_railWay; // where the line stood, whatever the hull did since
        c.rail(from, way, t.railDamage, t.railReach);
        emit(c, Fx::RobotMuzzle, from, way);
        m_recoil = 1.0f;
        m_chassis->kick(0.35f * std::cos(m_turretYaw - m_yaw), 0.35f * std::sin(m_turretYaw - m_yaw));
        ++m_bursts;
        m_nextBurst = std::max(t.railEvery - t.railCharge, 0.1f);
        m_louvreTime = t.railVent;
        m_moving = false;
        return;
    }
    const bool onYou = droverAims(c, sees ? c.player.chest() : m_lastSeen + vec3(0, 1.1f, 0), dt);
    if (m_nextBurst <= 0.0f && sees && onYou && !laneShut(c, m_position + vec3(0.0f, n.gunHeight, 0.0f), c.player.chest(), dt) && c.mayAttack(m_position)) {
        m_warn = std::max(t.railCharge, 0.01f);
        m_railLocked = false;
        emit(c, Fx::RailCharge, muzzle(*c.world));
        halt();
        return;
    }
    if (takesCover(c, dt, sees)) return;
    if (sees && m_moving && m_wits.hunts) seesAgain(c, n.fight);
    if (m_nextBurst <= 0.3f && sees) { // stands still for the shot
        halt();
        return;
    }
    if (m_moving && !arrived() && m_moveTime < 6.0f) return;
    m_moving = true;
    m_moveTime = 0.0f;
    if (!sees && m_unseen < 1.0f) return;
    const vec3 spot = !sees ? huntingSpot(c) : distance < n.keepFrom || distance > n.keepWithin || c.random(0, 1) < 0.6f ? fightingSpot(c) : m_position;
    m_chassis->go(*c.nav, m_position, spot, droverPace(c, n.fight), true);
}

// --- Its body ---------------------------------------------------------------------------------

bool Robot::bulwarkDrives(const Chassis& on) {
    int left = 0, right = 0;
    for (const Chassis::Leg& leg : on.legs()) (leg.right ? right : left) += leg.lost ? 1 : 0;
    return left < 3 && right < 3;
}

void Robot::bulwarkPose(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    World& w = *c.world;
    wheelsLetGo(c);
    if (!bulwarkDrives()) m_chassis->stop();
    m_chassis->settle = m_warn > 0.0f ? 0.10f : m_ramWarn > 0.0f || m_ramming ? 0.14f : 0.0f;
    const vec3 before = m_position;
    m_chassis->step(w, *c.physics, *c.nav, m_position, m_yaw, bulwarkDrives() ? math::radians(t.bulwarkTurn) : 0.0f, m_ramming ? 7.0f : 3.0f, dt);
    if (dt > 0.0f) m_velocity = (m_position - before) / dt;
    Transform& root = w.get<Transform>(m_root);
    root.position = m_position;
    root.rotation = turnY(m_yaw);
    if (m_disarmed) m_gunPitch = math::damp(m_gunPitch, -0.14f, 4.0f, dt);
    turretPose(w, m_turretYaw - m_yaw);
    hullShapePose(w);
    m_recoil = math::damp(m_recoil, 0.0f, 5.0f, dt);
    w.get<Transform>(m_barrel).position = kBarrel - kGun + vec3(0, 0, 0.28f * m_recoil);
    // The sight looks at you on its own.
    const vec3 to = c.player.chest() - (m_position + kSight);
    const float look = m_mood == Mood::Hostile && !m_dead ? math::clamp(std::remainder(yawTo(to) - m_turretYaw, math::kTau), -0.7f, 0.7f) : 0.5f * std::sin(m_clock * 0.7f);
    if (dt > 0.0f) m_looks = glm::slerp(m_looks, turnY(m_dead ? 0.0f : look), 1.0f - std::exp(-5.0f * dt));
    w.get<Transform>(m_camera).rotation = m_looks;

    m_louvreTime = std::max(m_louvreTime - dt, 0.0f);
    m_louvre = math::saturate(m_louvre + (m_louvreTime > 0.0f ? dt / 0.45f : -dt / 0.6f));
    w.get<Transform>(m_flap).rotation = turnX(-math::radians(kRearOpen) * smooth(m_louvre));
    const float roof = smooth(m_louvre) * (m_turretOff ? 1.0f : roofRoom(m_turretYaw - m_yaw));
    w.get<Transform>(m_roofFlap).rotation = turnX(-math::radians(kRoofOpen) * roof);
    auto* model = w.tryGet<RobotModel>(m_root);
    for (const auto& [flap, name] : {std::pair{m_flapPart, "weak_radiator_rear"}, std::pair{m_roofPart, "weak_radiator_roof"}}) {
        const float power = m_dead ? 0.0f : 0.15f + (lost(flap) ? 1.0f : flap == m_roofPart ? roof : m_louvre) * (5.5f + 1.2f * std::sin(m_clock * 5.0f));
        if (model) model->glow(name, kAmber, power);
        const int part = m_body.find(name);
        for (const Piece& p : m_pieces)
            if (p.part == part)
                if (auto* mr = w.tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = power;
    }
}

// Tiles share their group's health and fall off one by one as it drops, nearest to the hit first.
void Robot::bulwarkSheds(RobotContext& c, int part, const vec3& point, const vec3& push) {
    World& w = *c.world;
    const BodyPart& group = m_body.parts[static_cast<size_t>(part)];
    const auto mine = [&](const Tile& t) { return t.part == part; };
    const int all = m_tilesOf[static_cast<size_t>(part)];
    const int keep = group.broken ? 0 : static_cast<int>(std::ceil(group.health / std::max(group.maxHealth, 1.0f) * static_cast<float>(all) - 1.0e-4f));
    while (static_cast<int>(std::count_if(m_tiles.begin(), m_tiles.end(), mine)) > keep) {
        size_t nearest = m_tiles.size();
        float least = 1.0e9f;
        for (size_t i = 0; i < m_tiles.size(); ++i) {
            if (!mine(m_tiles[i])) continue;
            const float d = glm::length(vec3(w.worldMatrix(m_tiles[i].entity)[3]) - point);
            if (d < least) least = d, nearest = i;
        }
        const Tile gone = m_tiles[nearest];
        m_tiles.erase(m_tiles.begin() + static_cast<std::ptrdiff_t>(nearest));
        TearOff off;
        off.root = m_root;
        off.node = w.parent(gone.entity);
        off.meshes = {gone.mesh};
        off.at = w.get<Transform>(gone.entity).position;
        off.size = w.get<Transform>(gone.entity).scale;
        off.turn = w.get<Transform>(gone.entity).rotation;
        off.look = w.tryGet<MeshRenderer>(gone.entity);
        off.push = push;
        off.life = c.random(14.0f, 20.0f);
        if (const Entity e = comeLoose(c, off); e != kNullEntity) m_hanging.push_back(e);
        takeOff(c, [&](const Piece& p) { return gone.is(p.entity); });
        emit(c, Fx::PlateBreak, point, glm::normalize(push + vec3(0, 1.0e-3f, 0)));
    }
}

} // namespace wl
