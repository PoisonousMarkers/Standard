#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xffa326), kWhite = color::hex(0xdbe9ff);
const vec3 kShell = color::hex(0x5f6a63), kPlate = color::hex(0x8c8f86), kFrame = color::hex(0x3a3d3c), kRust = color::hex(0x7d4a33);
constexpr float kDroverEye = 1.70f; // height of its eye lamp: where it sees from
constexpr float kLampFade = 0.4f;

float wrap(float a) {
    while (a > math::kPi) a -= math::kTau;
    while (a < -math::kPi) a += math::kTau;
    return a;
}
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
} // namespace

const char* robotName(RobotKind k) {
    switch (k) {
    case RobotKind::Drover: return "Drover";
    case RobotKind::Lark: return "Lark";
    case RobotKind::Picker: return "Picker";
    case RobotKind::Board: return "Target";
    case RobotKind::RackPlate: return "Plate";
    case RobotKind::Dummy: return "Still Drover";
    }
    return "";
}

const char* moodName(Mood m) {
    switch (m) {
    case Mood::Working: return "Working";
    case Mood::Curious: return "Curious";
    case Mood::Hostile: return "Hostile";
    case Mood::Searching: return "Searching";
    }
    return "";
}

Entity spawnDebris(RobotContext& c, const Transform& where, const Material* look, const MeshRef& mesh, const vec3& velocity, float life, bool round) {
    const Entity e = c.world->create(where);
    if (look && mesh) c.world->add<MeshRenderer>(e, mesh, *look);
    const float volume = std::abs(where.scale.x * where.scale.y * where.scale.z);
    RigidBody rb = RigidBody::dynamic(math::clamp(volume * 600.0f, 1.5f, 60.0f));
    rb.layer = kLayerDebris;
    rb.collidesWith = kLayerWorld | kLayerDebris;
    rb.friction = 0.6f;
    rb.restitution = 0.25f;
    c.world->add<RigidBody>(e, rb);
    c.world->add<CollisionShape>(e, round ? CollisionShape::sphere(0.5f) : CollisionShape::box(vec3(0.5f)));
    c.world->add<Debris>(e, Debris{life});
    c.physics->sync();
    c.physics->setLinearVelocity(e, velocity);
    c.physics->setAngularVelocity(e, vec3(c.random(-7, 7), c.random(-7, 7), c.random(-7, 7)));
    return e;
}

// --- Building -----------------------------------------------------------------------

Entity Robot::node(RobotContext& c, Entity parent, const vec3& at, const char* name) {
    const Entity e = c.world->create(Transform{at}, name);
    if (parent != kNullEntity) c.world->setParent(e, parent, false);
    return e;
}

Entity Robot::piece(RobotContext& c, Entity parent, int part, Shape shape, const vec3& at, const vec3& size, const vec3& colour,
                    const quat& rotation, float metallic) {
    const Entity e = c.world->create(Transform{at, rotation, size});
    c.world->setParent(e, parent, false);
    const MeshRef& mesh = shape == Shape::Box ? c.art->cube : shape == Shape::Ball ? c.art->sphere : c.art->cylinder;
    if (mesh) {
        Material m;
        m.color = vec4(colour, 1.0f);
        m.metallic = metallic;
        m.roughness = 0.55f;
        c.world->add<MeshRenderer>(e, mesh, m);
    }
    if (part >= 0) {
        RigidBody rb = RigidBody::kinematic();
        rb.layer = kLayerRobotPart;
        rb.collidesWith = 0; // only bullets care
        c.world->add<RigidBody>(e, rb);
        c.world->add<CollisionShape>(e, shape == Shape::Ball ? CollisionShape::sphere(0.5f) : CollisionShape::box(vec3(0.5f)));
        c.world->add<HitShape>(e, HitShape{m_id, part});
    }
    m_pieces.push_back({e, part});
    return e;
}

Entity Robot::lamp(RobotContext& c, Entity parent, int part, Shape shape, const vec3& at, const vec3& size, const vec3& glow, float power) {
    const Entity e = piece(c, parent, part, shape, at, size, glow * 0.4f, quat(1, 0, 0, 0), 0.0f);
    Piece& p = m_pieces.back();
    p.lamp = true;
    p.glow = glow;
    p.glowPower = power;
    if (auto* mr = c.world->tryGet<MeshRenderer>(e)) {
        mr->material.emissive = glow;
        mr->material.emissiveIntensity = power;
        mr->material.castShadows = false;
    }
    return e;
}

void Robot::buildDrover(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    m_body.core = m_body.maxCore = t.droverCore;
    const int core = m_body.add("body", PartKind::Core);
    m_chestPart = m_body.add("chest plate", PartKind::Plate, t.chestPlate);
    const int shoulder = m_body.add("shoulder plate", PartKind::Plate, t.shoulderPlate);
    const int thighL = m_body.add("left thigh plate", PartKind::Plate, t.thighPlate);
    const int thighR = m_body.add("right thigh plate", PartKind::Plate, t.thighPlate);
    const int vent = m_body.add("vent", PartKind::Weak);
    m_gunPart = m_body.add("gun arm", PartKind::Part, t.gunArm);
    m_kneeL = m_body.add("left knee", PartKind::Part, t.knee);
    m_kneeR = m_body.add("right knee", PartKind::Part, t.knee);

    // Front is -Z. 2.1 m tall.
    piece(c, m_root, core, Shape::Box, {0, 0.98f, 0}, {0.52f, 0.22f, 0.36f}, kFrame); // hips
    m_torso = node(c, m_root, {0, 1.08f, 0}, "Torso");
    piece(c, m_torso, core, Shape::Box, {0, 0.36f, 0}, {0.66f, 0.66f, 0.42f}, kShell);
    lamp(c, m_torso, -1, Shape::Box, {0, 0.38f, -0.19f}, {0.42f, 0.40f, 0.06f}, kAmber, 3.0f); // seen once the plate is off
    piece(c, m_torso, m_chestPart, Shape::Box, {0, 0.36f, -0.27f}, {0.74f, 0.68f, 0.07f}, kPlate, turnX(0.06f), 0.6f);
    piece(c, m_torso, shoulder, Shape::Box, {-0.45f, 0.56f, 0}, {0.16f, 0.34f, 0.50f}, kPlate, glm::angleAxis(0.15f, vec3(0, 0, 1)), 0.6f);
    piece(c, m_torso, core, Shape::Box, {-0.42f, 0.16f, -0.04f}, {0.15f, 0.62f, 0.17f}, kFrame); // the working arm
    piece(c, m_torso, core, Shape::Box, {-0.42f, -0.17f, -0.12f}, {0.20f, 0.12f, 0.28f}, kRust);
    // Vent: amber, in the back, framed so it reads from a distance.
    piece(c, m_torso, core, Shape::Box, {0, 0.40f, 0.24f}, {0.50f, 0.50f, 0.07f}, kFrame);
    lamp(c, m_torso, vent, Shape::Box, {0, 0.40f, 0.29f}, {0.36f, 0.36f, 0.07f}, kAmber, 6.0f);
    for (int i = 0; i < 3; ++i) piece(c, m_torso, -1, Shape::Box, {0, 0.29f + 0.11f * static_cast<float>(i), 0.33f}, {0.38f, 0.03f, 0.02f}, kFrame);
    // No head: the eye lamp sits on the body and looks out through the chest plate, so it stays
    // when the plate goes. It has no hit shape of its own, or it would be a hole in the plate.
    m_eye = lamp(c, m_torso, -1, Shape::Box, {-0.17f, kDroverEye - 1.08f, -0.26f}, {0.18f, 0.08f, 0.13f}, kAmber, 6.0f);
    // The lifting frame on top.
    for (const float side : {-1.0f, 1.0f}) piece(c, m_torso, core, Shape::Box, {0.21f * side, 0.855f, 0.06f}, {0.09f, 0.33f, 0.10f}, kFrame);
    piece(c, m_torso, -1, Shape::Box, {0, 0.94f, 0.06f}, {0.36f, 0.04f, 0.04f}, kFrame);
    // Gun arm.
    m_gun = node(c, m_torso, {0.46f, 0.52f, 0}, "Gun arm");
    piece(c, m_gun, m_gunPart, Shape::Box, {0, 0, -0.16f}, {0.19f, 0.21f, 0.52f}, kRust);
    piece(c, m_gun, m_gunPart, Shape::Box, {0, -0.02f, -0.62f}, {0.13f, 0.15f, 0.46f}, kFrame);
    piece(c, m_gun, -1, Shape::Cylinder, {0, -0.01f, -0.95f}, {0.07f, 0.26f, 0.07f}, kFrame, turnX(-0.5f * math::kPi));
    // Legs.
    for (const int side : {-1, 1}) {
        const Entity leg = node(c, m_root, {0.21f * static_cast<float>(side), 0.94f, 0}, "Leg");
        (side < 0 ? m_legL : m_legR) = leg;
        piece(c, leg, core, Shape::Box, {0, -0.20f, 0}, {0.19f, 0.40f, 0.21f}, kFrame);
        piece(c, leg, side < 0 ? thighL : thighR, Shape::Box, {0.02f * static_cast<float>(side), -0.19f, -0.13f}, {0.24f, 0.36f, 0.06f}, kPlate, quat(1, 0, 0, 0), 0.6f);
        piece(c, leg, side < 0 ? m_kneeL : m_kneeR, Shape::Ball, {0, -0.46f, -0.02f}, {0.23f, 0.23f, 0.23f}, kRust);
        piece(c, leg, core, Shape::Box, {0, -0.70f, 0.02f}, {0.15f, 0.36f, 0.17f}, kShell);
        piece(c, leg, core, Shape::Box, {0, -0.89f, -0.05f}, {0.22f, 0.10f, 0.36f}, kFrame);
    }
    if (m_kind == RobotKind::Drover) {
        NavAgent agent;
        agent.radius = 0.5f;
        agent.height = 2.1f;
        agent.maxSpeed = t.droverPatrol;
        agent.acceleration = 9.0f;
        agent.stoppingDistance = 0.5f;
        agent.faceMovement = false;
        c.world->add<NavAgent>(m_root, agent);
    }
}

void Robot::buildLark(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    m_body.core = m_body.maxCore = t.larkCore;
    const int core = m_body.add("body", PartKind::Core);
    const int tail = m_body.add("sensor tail", PartKind::Weak);
    m_fanPart = m_body.add("fan ring", PartKind::Part, t.larkFan);
    m_torso = node(c, m_root, vec3(0.0f), "Body");
    piece(c, m_torso, core, Shape::Ball, {0, 0, -0.05f}, {0.42f, 0.34f, 0.62f}, kShell);
    m_eye = lamp(c, m_torso, core, Shape::Ball, {0, -0.05f, -0.34f}, {0.16f, 0.12f, 0.10f}, kAmber, 6.0f);
    // The sensor tail: a jointed arm hanging underneath, amber at the tip.
    m_tail = node(c, m_torso, {0, -0.15f, 0}, "Tail");
    piece(c, m_tail, core, Shape::Box, {0, -0.09f, 0.05f}, {0.07f, 0.22f, 0.07f}, kFrame, turnX(-0.5f));
    piece(c, m_tail, core, Shape::Box, {0, -0.25f, 0.05f}, {0.06f, 0.20f, 0.06f}, kFrame, turnX(0.5f));
    lamp(c, m_tail, tail, Shape::Ball, {0, -0.42f, 0}, vec3(0.20f), kAmber, 6.0f);
    // The ring: eight blocks and a spinning blade.
    for (int i = 0; i < 8; ++i) {
        const float a = math::kTau * static_cast<float>(i) / 8.0f;
        piece(c, m_torso, m_fanPart, Shape::Box, {std::cos(a) * 0.48f, 0.12f, std::sin(a) * 0.48f - 0.02f}, {0.40f, 0.12f, 0.07f}, kPlate, turnY(-a + 0.5f * math::kPi), 0.6f);
    }
    m_fan = node(c, m_torso, {0, 0.14f, -0.02f}, "Fan");
    piece(c, m_fan, -1, Shape::Box, vec3(0.0f), {0.84f, 0.015f, 0.09f}, kFrame);
    piece(c, m_fan, -1, Shape::Box, vec3(0.0f), {0.09f, 0.015f, 0.84f}, kFrame);
}

void Robot::buildPicker(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    m_body.core = m_body.maxCore = t.pickerCore;
    const int core = m_body.add("body", PartKind::Core);
    const int hip = m_body.add("hip joint", PartKind::Weak);
    m_legPart = m_body.add("leg", PartKind::Part, t.pickerLeg);
    m_torso = node(c, m_root, {0, 0.44f, 0}, "Body");
    piece(c, m_torso, core, Shape::Box, {0, 0.12f, 0}, {0.34f, 0.26f, 0.46f}, kRust);
    piece(c, m_torso, core, Shape::Box, {0, 0.29f, -0.20f}, {0.18f, 0.14f, 0.20f}, kShell);
    m_eye = lamp(c, m_torso, core, Shape::Box, {0, 0.30f, -0.31f}, {0.12f, 0.06f, 0.03f}, kAmber, 6.0f);
    lamp(c, m_torso, hip, Shape::Ball, {0, -0.05f, 0.10f}, vec3(0.20f), kAmber, 6.0f);
    for (const int side : {-1, 1}) {
        const Entity leg = node(c, m_root, {0.17f * static_cast<float>(side), 0.42f, 0.06f}, "Leg");
        (side < 0 ? m_legL : m_legR) = leg;
        piece(c, leg, m_legPart, Shape::Box, {0, -0.10f, 0.05f}, {0.08f, 0.26f, 0.10f}, kFrame, turnX(0.5f));
        piece(c, leg, m_legPart, Shape::Box, {0, -0.29f, 0.02f}, {0.06f, 0.24f, 0.07f}, kFrame, turnX(-0.4f));
    }
    m_cargo = piece(c, m_torso, -1, Shape::Box, {0, 0.36f, 0.12f}, {0.36f, 0.22f, 0.28f}, color::hex(0xc99a3a));
    NavAgent agent;
    agent.radius = 0.3f;
    agent.height = 0.8f;
    agent.maxSpeed = 2.0f;
    agent.acceleration = 34.0f;
    agent.stoppingDistance = 0.4f;
    agent.faceMovement = false;
    c.world->add<NavAgent>(m_root, agent);
}

void Robot::buildBoard(RobotContext& c) {
    // As tough as a Drover without its plates, so times on the board mean something.
    m_body.core = m_body.maxCore = c.tuning->robots.droverCore;
    const int core = m_body.add("board", PartKind::Core);
    const int ring = m_body.add("bullseye", PartKind::Weak);
    m_torso = node(c, m_root, vec3(0.0f), "Board");
    piece(c, m_torso, core, Shape::Box, {0, 1.10f, 0}, {0.72f, 1.10f, 0.07f}, color::hex(0xd8d2c0), quat(1, 0, 0, 0), 0.0f);
    piece(c, m_torso, core, Shape::Box, {0, 1.80f, 0}, {0.32f, 0.30f, 0.07f}, color::hex(0xd8d2c0), quat(1, 0, 0, 0), 0.0f);
    lamp(c, m_torso, ring, Shape::Box, {0, 1.25f, -0.05f}, {0.22f, 0.22f, 0.05f}, kAmber, 3.0f);
    piece(c, m_torso, -1, Shape::Box, {-0.22f, 0.28f, 0}, {0.07f, 0.56f, 0.07f}, kFrame);
    piece(c, m_torso, -1, Shape::Box, {0.22f, 0.28f, 0}, {0.07f, 0.56f, 0.07f}, kFrame);
}

void Robot::buildRackPlate(RobotContext& c) {
    m_body.core = m_body.maxCore = 1.0e9f;
    const int plate = m_body.add("plate", PartKind::Plate, c.tuning->robots.chestPlate);
    m_torso = node(c, m_root, vec3(0.0f), "Rack");
    piece(c, m_torso, plate, Shape::Box, vec3(0.0f), {0.60f, 0.70f, 0.07f}, kPlate, quat(1, 0, 0, 0), 0.6f);
}

Robot::Robot(RobotContext& c, int id, RobotKind kind, const vec3& position, float yaw, const Zone& home, std::vector<vec3> route)
    : m_id(id), m_kind(kind), m_home(home), m_route(std::move(route)), m_position(position), m_yaw(yaw) {
    m_root = c.world->create(Transform{position, turnY(yaw)}, robotName(kind));
    switch (kind) {
    case RobotKind::Drover:
    case RobotKind::Dummy: buildDrover(c); break;
    case RobotKind::Lark: buildLark(c); break;
    case RobotKind::Picker: buildPicker(c); break;
    case RobotKind::Board: buildBoard(c); break;
    case RobotKind::RackPlate: buildRackPlate(c); break;
    }
    if (kind == RobotKind::Drover || kind == RobotKind::Dummy) {
        // One smooth shape for the player to bump into.
        m_hull = node(c, m_root, {0, 1.0f, 0}, "Hull");
        RigidBody rb = RigidBody::kinematic();
        rb.layer = kLayerRobotHull;
        rb.collidesWith = kLayerPlayer;
        c.world->add<RigidBody>(m_hull, rb);
        c.world->add<CollisionShape>(m_hull, CollisionShape::capsule(0.42f, 0.55f));
    }
    m_angle = c.random(0.0f, math::kTau);
    m_clock = c.random(0.0f, 3.0f);
    m_nextBurst = 0.4f;
    if (!m_route.empty()) {
        // Start with the nearest stop.
        for (size_t i = 0; i < m_route.size(); ++i)
            if (flatDistance(m_route[i], position) < flatDistance(m_route[m_leg], position)) m_leg = i;
    }
    c.physics->sync();
}

void Robot::remove(RobotContext& c) {
    if (c.world->valid(m_root)) c.world->destroyWithChildren(m_root);
    m_pieces.clear();
}

// --- Senses --------------------------------------------------------------------------

vec3 Robot::facing() const { return yawForward(m_yaw + m_torsoYaw); }

vec3 Robot::eye() const {
    if (m_kind == RobotKind::Lark) return m_position;
    return m_position + vec3(0.0f, m_kind == RobotKind::Picker ? 0.7f : kDroverEye, 0.0f);
}

float Robot::exposure(RobotContext& c, float cone, float range) const {
    if (!c.player.alive) return 0.0f;
    const vec3 from = eye();
    const vec3 d = c.player.chest() - from;
    const float distance = glm::length(d);
    if (distance > range || distance < 0.01f) return distance < 0.01f ? 1.0f : 0.0f;
    if (cone < 359.0f) {
        const vec3 flat = glm::normalize(vec3(d.x, 0.0f, d.z) + vec3(0, 0, 1e-5f));
        if (glm::dot(flat, facing()) < std::cos(math::radians(0.5f * cone)) && distance > 1.5f) return 0.0f;
    }
    auto clear = [&](float height) {
        const vec3 to = c.player.feet + vec3(0.0f, height, 0.0f);
        const float length = glm::length(to - from);
        return !c.physics->raycast(Ray{from, (to - from) / length}, length - 0.05f, kLayerWorld);
    };
    const bool head = clear(c.player.height - 0.15f), middle = clear(c.player.height * 0.6f), low = clear(0.3f);
    if (!head && !middle) return 0.0f;
    return head && middle && low ? 1.0f : 0.5f;
}

void Robot::emit(RobotContext& c, Fx fx, const vec3& at, const vec3& n) const {
    if (c.fx) c.fx->push_back({fx, at, n, static_cast<int>(m_kind)});
}

// --- Moving --------------------------------------------------------------------------

void Robot::turnBody(float yaw, float degreesPerSecond, float dt) {
    const float limit = math::radians(degreesPerSecond) * dt;
    m_yaw = wrap(m_yaw + math::clamp(wrap(yaw - m_yaw), -limit, limit));
}

void Robot::go(RobotContext& c, const vec3& to, float speed) {
    if (m_crippled) speed *= m_kind == RobotKind::Drover ? c.tuning->robots.kneeSpeed : 0.15f;
    if (auto* a = c.world->tryGet<NavAgent>(m_root)) a->maxSpeed = std::max(speed, 0.1f);
    if (!c.nav->hasDestination(m_root) || flatDistance(c.nav->destination(m_root), to) > 0.3f) c.nav->setDestination(m_root, to);
}

void Robot::halt(RobotContext& c) {
    if (c.nav->hasDestination(m_root)) c.nav->stop(m_root);
}

bool Robot::arrived(RobotContext& c) const { return c.nav->arrived(m_root); }

vec3 Robot::fightingSpot(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    vec3 best = m_position;
    float bestScore = -1.0e9f;
    for (int i = 0; i < 14; ++i) {
        const float a = c.random(0.0f, math::kTau), r = c.random(t.droverNear + 1.0f, std::max(std::min(t.droverFar, 22.0f), t.droverNear + 2.0f));
        vec3 p = m_home.clamp(c.player.feet + vec3(std::cos(a) * r, 0.0f, std::sin(a) * r), 1.0f);
        const auto on = c.nav->nearestPoint(p);
        if (!on) continue;
        p = *on;
        const float d = flatDistance(p, c.player.feet), walk = flatDistance(p, m_position);
        const vec3 from = p + vec3(0, kDroverEye, 0), to = c.player.chest();
        const float length = glm::length(to - from);
        const bool sees = !c.physics->raycast(Ray{from, (to - from) / std::max(length, 0.01f)}, length, kLayerWorld);
        float score = sees ? 6.0f : 0.0f;
        if (d < t.droverNear) score -= (t.droverNear - d) * 1.5f;
        if (d > t.droverFar) score -= d - t.droverFar;
        score -= std::abs(walk - 7.0f) * 0.25f;
        if (walk < 4.0f) score -= (4.0f - walk) * 1.5f; // a shuffle is not a new spot
        if (score > bestScore) {
            bestScore = score;
            best = p;
        }
    }
    return best;
}

// --- Damage --------------------------------------------------------------------------

void Robot::loosen(RobotContext& c, const Piece& p, const vec3& push) {
    if (!c.world->valid(p.entity) || c.world->pendingDestroy(p.entity)) return;
    const Transform at = Transform::fromMatrix(c.world->worldMatrix(p.entity));
    Material look;
    MeshRef mesh;
    if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) {
        look = mr->material;
        mesh = mr->mesh;
        if (p.lamp) look.emissiveIntensity = 0.0f;
    }
    spawnDebris(c, at, &look, mesh, push, c.random(8.0f, 12.0f), mesh && mesh == c.art->sphere);
    c.world->remove<HitShape>(p.entity);
    c.world->remove<RigidBody>(p.entity);
    c.world->remove<MeshRenderer>(p.entity);
    c.world->destroy(p.entity);
}

HitResult Robot::hit(RobotContext& c, Entity shape, int part, float damage, float plateShare, const vec3& point, const vec3& direction) {
    (void)shape;
    const HitResult r = m_body.hit(part, damage, plateShare, c.tuning->shooting);
    if (m_dead) return r;
    m_flinch = std::min(m_flinch + (r.damage > 0.0f ? 0.5f : 0.25f), 1.0f);
    const vec3 back = -direction;
    if (r.plateBroke || r.partBroke) {
        for (size_t i = 0; i < m_pieces.size();) {
            const Piece p = m_pieces[i];
            const bool ring = part == m_fanPart || part == m_legPart || part == m_kneeL || part == m_kneeR || part == m_gunPart;
            if (p.part == part && !ring) { // plates fly off; broken limbs stay on and hang
                loosen(c, p, back * c.random(1.5f, 3.0f) + vec3(c.random(-1, 1), c.random(2.0f, 3.5f), c.random(-1, 1)));
                m_pieces.erase(m_pieces.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }
    if (r.plateBroke) emit(c, Fx::PlateBreak, point, back);
    else if (r.kind == PartKind::Plate) emit(c, Fx::PlateHit, point, back);
    else if (r.kind == PartKind::Weak) emit(c, Fx::WeakHit, point, back);
    else emit(c, Fx::CoreHit, point, back);
    if (r.partBroke) {
        emit(c, Fx::PartBreak, point, back);
        if (part == m_gunPart) {
            m_disarmed = true;
            m_warn = 0.0f;
            m_shotsLeft = 0;
        }
        if (part == m_kneeL || part == m_kneeR || part == m_fanPart || part == m_legPart) m_crippled = true;
    }
    if (m_kind == RobotKind::Picker && m_cargo != kNullEntity) {
        for (size_t i = 0; i < m_pieces.size(); ++i) {
            if (m_pieces[i].entity != m_cargo) continue;
            const Piece p = m_pieces[i];
            m_pieces.erase(m_pieces.begin() + static_cast<std::ptrdiff_t>(i));
            loosen(c, p, vec3(c.random(-1, 1), 2.5f, c.random(-1, 1)));
            break;
        }
        m_cargo = kNullEntity;
        m_fleeing = true;
        m_calm = 0.0f;
    }
    if (r.killed) {
        die(c);
    } else if (m_kind == RobotKind::Drover && m_mood != Mood::Hostile) {
        m_lastSeen = c.player.feet;
        setMood(c, exposure(c, 360.0f, 200.0f) > 0.0f ? Mood::Hostile : Mood::Searching);
    }
    return r;
}

void Robot::die(RobotContext& c) {
    m_dead = true;
    m_deadTime = 0.0f;
    m_warn = 0.0f;
    halt(c);
    if (m_hull != kNullEntity && c.world->valid(m_hull)) c.world->remove<RigidBody>(m_hull);
    emit(c, m_kind == RobotKind::Board ? Fx::BoardDown : Fx::RobotDown, eye());
}

void Robot::fallApart(RobotContext& c) {
    const vec3 middle = m_position + vec3(0.0f, 0.9f, 0.0f);
    for (const Piece& p : m_pieces) {
        if (!c.world->valid(p.entity)) continue;
        const vec3 at = vec3(c.world->worldMatrix(p.entity)[3]);
        const vec3 out = at - middle;
        loosen(c, p, m_velocity * 0.5f + out * c.random(0.8f, 1.8f) + vec3(0.0f, c.random(0.0f, 1.0f), 0.0f));
    }
    m_pieces.clear();
    emit(c, Fx::RobotFall, m_position);
    c.world->destroyWithChildren(m_root);
    m_root = kNullEntity;
}

void Robot::stepDead(RobotContext& c, float dt) {
    m_deadTime += dt;
    if (m_finished) {
        m_finishedTime += dt;
        return;
    }
    if (m_kind == RobotKind::Board) {
        // Falls over backwards, stands up again after two seconds.
        const float down = math::saturate(m_deadTime / 0.25f), up = math::saturate((m_deadTime - 2.0f) / 0.3f);
        c.world->get<Transform>(m_torso).rotation = turnX(0.48f * math::kPi * (down * down - up));
        if (up >= 1.0f) {
            m_dead = false;
            m_body.core = m_body.maxCore;
            firstHitAt = -1.0f;
            emit(c, Fx::BoardUp, m_position);
        }
        return;
    }
    // Lamps go out, the body sags, then it drops as loose parts.
    const float left = 1.0f - math::saturate(m_deadTime / kLampFade);
    for (const Piece& p : m_pieces)
        if (p.lamp)
            if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = p.glowPower * left * left;
    if (m_torso != kNullEntity && m_kind != RobotKind::Lark)
        c.world->get<Transform>(m_torso).rotation = turnY(m_torsoYaw) * turnX(-0.35f * (1.0f - left));
    if (m_kind == RobotKind::Lark) {
        m_velocity.y -= 9.81f * dt;
        m_position += m_velocity * dt;
        c.world->get<Transform>(m_root).position = m_position;
    }
    if (m_deadTime >= kLampFade) {
        fallApart(c);
        m_finished = true;
    }
}

// --- Minds ---------------------------------------------------------------------------

void Robot::lampColour(RobotContext& c, const vec3& colour, float power) {
    if (!c.world->valid(m_eye)) return;
    if (auto* mr = c.world->tryGet<MeshRenderer>(m_eye)) {
        mr->material.emissive = colour;
        mr->material.emissiveIntensity = power;
    }
}

void Robot::setMood(RobotContext& c, Mood mood) {
    if (mood == m_mood) {
        // Something new while it is already looking: go there, without stopping to think again.
        m_moodTime = std::min(m_moodTime, 1.0f);
        m_searchStop = 0;
        if (mood == Mood::Searching) m_moving = false;
        return;
    }
    const Mood old = m_mood;
    m_mood = mood;
    m_moodTime = 0.0f;
    m_searchStop = 0;
    m_moving = false;
    m_wait = 0.0f;
    if (mood == Mood::Hostile) {
        m_unseen = 0.0f;
        m_nextBurst = 0.35f;
        m_sinceMove = 0;
        emit(c, Fx::RobotHostile, eye());
    } else if (old == Mood::Working) {
        emit(c, Fx::RobotNotice, eye());
    }
    if (mood == Mood::Working) m_notice = 0.0f;
}

void Robot::alert(RobotContext& c, const vec3& where) {
    if (m_dead || m_kind != RobotKind::Drover || m_mood == Mood::Hostile) return;
    m_lastSeen = where;
    setMood(c, Mood::Searching);
}

void Robot::droverFight(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const vec3 gunAt = m_position + vec3(0.0f, 1.6f, 0.0f) + yawRight(m_yaw + m_torsoYaw) * 0.46f + facing() * 1.0f;
    const float distance = flatDistance(m_position, c.player.feet);
    m_nextBurst -= dt;

    if (m_shotsLeft > 0) {
        halt(c);
        m_shotTimer -= dt;
        if (m_shotTimer <= 0.0f) {
            m_shotTimer += 6.0f / 60.0f;
            --m_shotsLeft;
            // Where you were a moment ago (and, with Aim Lead, where that would have taken you).
            const float flight = glm::length(c.playerThen.chest() - gunAt) / std::max(t.robotBulletSpeed, 1.0f);
            const vec3 target = c.playerThen.chest() + vec3(c.playerThen.velocity.x, 0.0f, c.playerThen.velocity.z) * ((t.aimLag + flight) * t.aimLead);
            c.shoot(gunAt, spreadDirection(target - gunAt, t.robotSpread, c.random(0, 1), c.random(0, 1)));
            m_gunPitch += 0.05f;
            emit(c, Fx::RobotMuzzle, gunAt, facing());
            if (m_shotsLeft == 0) {
                ++m_bursts;
                ++m_sinceMove;
            }
        }
        return;
    }
    if (m_warn > 0.0f) {
        halt(c);
        m_warn -= dt;
        if (m_warn <= 0.0f) {
            m_warn = 0.0f;
            m_shotsLeft = std::max(t.burstShots, 1);
            m_shotTimer = 0.0f;
            m_nextBurst = std::max(t.burstEvery - t.burstWarning, 0.1f); // bursts start this far apart
        }
        return;
    }
    if (m_moving) {
        m_moveTime += dt;
        if (arrived(c) || m_moveTime > 3.5f) m_moving = false;
        return;
    }
    if (m_sinceMove >= 2 || !sees || distance > t.droverFar || distance < t.droverNear * 0.7f) {
        m_sinceMove = 0;
        m_moving = true;
        m_moveTime = 0.0f;
        const vec3 spot = !sees && m_unseen > 1.0f ? m_home.clamp(m_lastSeen, 0.8f) : fightingSpot(c);
        go(c, spot, t.droverFight);
        return;
    }
    if (m_nextBurst <= 0.0f && sees) {
        const float off = std::abs(wrap(yawTo(c.player.feet - m_position) - m_yaw - m_torsoYaw));
        if (off < 0.2f) {
            m_warn = std::max(t.burstWarning, 0.01f);
            emit(c, Fx::RobotWarning, gunAt);
        }
    }
}

void Robot::droverCharge(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    const float distance = flatDistance(m_position, c.player.feet);
    m_swingRest = std::max(m_swingRest - dt, 0.0f);
    if (m_swing > 0.0f) {
        halt(c);
        m_swing -= dt;
        if (m_swing <= 0.0f) {
            m_swing = 0.0f;
            m_swingRest = 1.2f;
            emit(c, Fx::Melee, eye());
            const vec3 d = glm::normalize(c.player.feet - m_position + vec3(0, 0, 1e-5f));
            if (distance < 2.3f && std::abs(c.player.feet.y - m_position.y) < 1.5f && glm::dot(d, facing()) > 0.3f)
                c.hurtPlayer(t.chargeDamage, m_position);
        }
    } else if (distance < 1.9f && m_swingRest <= 0.0f && std::abs(c.player.feet.y - m_position.y) < 1.5f) {
        m_swing = 0.5f; // arm back: time to step away
        emit(c, Fx::RobotWarning, eye());
    } else if (m_swingRest <= 0.0f) {
        go(c, m_home.clamp(c.player.feet, 0.6f), t.chargeSpeed);
    } else {
        halt(c);
    }
}

void Robot::stepDrover(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    m_position = c.world->get<Transform>(m_root).position;
    const vec3 velocity = c.nav->velocity(m_root);
    const float speed = glm::length(vec2(velocity.x, velocity.z));
    m_moodTime += dt;

    // --- Sight ---
    const float seen = exposure(c, m_mood == Mood::Hostile ? 220.0f : t.droverSightCone, t.droverSightRange);
    if (seen > 0.0f) {
        const float d = glm::length(c.player.chest() - eye());
        float time = math::lerp(t.noticeNear, t.noticeFar, math::saturate((d - 5.0f) / std::max(t.droverSightRange - 5.0f, 1.0f)));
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
    if (m_mood != Mood::Hostile) {
        for (const Noise& n : c.noises) {
            if (glm::length(n.position - m_position) > n.radius) continue;
            m_lastSeen = n.position;
            if (n.gunfire) setMood(c, Mood::Searching);
            else if (m_mood == Mood::Working || m_mood == Mood::Curious) setMood(c, Mood::Curious);
            else setMood(c, Mood::Searching);
        }
    }

    // --- What to do ---
    float lookYaw = speed > 0.2f ? yawTo(velocity) : m_yaw;
    float wantTorso = 0.0f;
    const vec3 toLast = m_lastSeen - m_position;
    m_clock += dt;
    float gunPitch = -1.0f; // hanging
    switch (m_mood) {
    case Mood::Working:
        lampColour(c, kAmber, 4.5f + 2.5f * std::sin(m_clock * 2.2f));
        if (!m_route.empty()) {
            if (m_wait > 0.0f) {
                m_wait -= dt;
            } else if (flatDistance(m_position, m_route[m_leg]) < 0.9f) {
                m_leg = (m_leg + 1) % m_route.size();
                m_wait = 1.5f; // sets something down, picks something up
                halt(c);
            } else {
                go(c, m_route[m_leg], t.droverPatrol);
            }
        }
        break;
    case Mood::Curious:
        lampColour(c, kAmber, 8.0f);
        if (m_moodTime < 1.0f) {
            halt(c);
            lookYaw = yawTo(toLast);
        } else {
            go(c, m_home.clamp(m_lastSeen, 0.8f), t.droverPatrol);
            wantTorso = 0.5f * std::sin(m_clock * 2.0f);
        }
        if (m_moodTime > t.curiousTime) setMood(c, Mood::Working);
        break;
    case Mood::Hostile: {
        lampColour(c, kWhite, m_warn > 0.0f ? 22.0f : 9.0f);
        const bool sees = seen > 0.0f;
        const vec3 aim = sees ? c.player.feet : m_lastSeen;
        const float yaw = yawTo(aim - m_position);
        if (m_disarmed) droverCharge(c, dt);
        else droverFight(c, dt, sees);
        // Legs follow the way it walks, the body keeps facing you.
        if (speed < 0.3f) lookYaw = yaw;
        else if (std::abs(wrap(yaw - lookYaw)) > 1.4f) lookYaw = wrap(lookYaw + math::kPi); // walks backwards
        wantTorso = wrap(yaw - m_yaw);
        gunPitch = std::atan2(c.player.chest().y - (m_position.y + 1.6f), std::max(flatDistance(m_position, c.player.feet), 0.5f));
        if (m_warn <= 0.0f && m_shotsLeft == 0) gunPitch -= 0.35f; // lowered between bursts, so raising it is a warning
        if (m_unseen > t.loseSightTime || !c.player.alive) {
            m_warn = 0.0f;
            m_shotsLeft = 0;
            setMood(c, Mood::Searching);
        }
        break;
    }
    case Mood::Searching:
        lampColour(c, kWhite, 6.0f + 3.0f * std::sin(m_clock * 6.0f));
        if (m_moodTime < 0.6f) {
            halt(c);
            lookYaw = yawTo(toLast);
        } else if (m_searchStop < 3) {
            if (m_searchStop == 0 || m_moving) {
                if (m_searchStop == 0) {
                    go(c, m_home.clamp(m_lastSeen, 0.8f), t.droverFight * 0.8f);
                    m_moving = true;
                }
                if (m_moodTime > 1.0f && arrived(c)) {
                    m_moving = false;
                    m_wait = 1.4f;
                    ++m_searchStop;
                }
            } else {
                m_wait -= dt;
                if (m_wait <= 0.0f) { // then two places near it
                    const auto p = c.nav->randomPoint(m_home.clamp(m_lastSeen, 0.8f), 9.0f);
                    go(c, p ? m_home.clamp(*p, 0.8f) : m_position, t.droverFight * 0.8f);
                    m_moving = true;
                }
            }
        }
        wantTorso = 0.7f * std::sin(m_clock * 2.4f);
        if (m_moodTime > t.searchTime) setMood(c, Mood::Working);
        break;
    }

    turnBody(lookYaw, m_mood == Mood::Hostile ? 260.0f : 160.0f, dt);
    const float torsoLimit = math::radians(m_mood == Mood::Hostile ? 260.0f : 120.0f) * dt;
    m_torsoYaw += math::clamp(math::clamp(wantTorso, -1.9f, 1.9f) - m_torsoYaw, -torsoLimit, torsoLimit);

    // --- Pose ---
    m_flinch = std::max(m_flinch - 4.0f * dt, 0.0f);
    World& w = *c.world;
    w.get<Transform>(m_root).rotation = turnY(m_yaw);
    m_stride += speed * dt * 3.0f;
    const float swing = std::sin(m_stride) * math::clamp(speed / 2.5f, 0.0f, 1.0f) * 0.55f;
    const bool dragL = m_kneeL >= 0 && m_body.parts[static_cast<size_t>(m_kneeL)].broken;
    const bool dragR = m_kneeR >= 0 && m_body.parts[static_cast<size_t>(m_kneeR)].broken;
    w.get<Transform>(m_legL).rotation = turnX(dragL ? -0.45f : swing);
    w.get<Transform>(m_legR).rotation = turnX(dragR ? -0.45f : -swing);
    const float lean = m_swing > 0.0f ? 0.25f : m_disarmed && speed > 2.0f ? -0.25f : 0.0f;
    w.get<Transform>(m_torso).rotation = glm::angleAxis((dragL ? 0.12f : 0.0f) - (dragR ? 0.12f : 0.0f), vec3(0, 0, 1)) * turnY(m_torsoYaw) *
                                         turnX(lean + 0.12f * m_flinch);
    if (m_disarmed) gunPitch = -1.45f; // hangs
    m_gunPitch = math::damp(m_gunPitch, gunPitch, m_disarmed ? 5.0f : 9.0f, dt);
    w.get<Transform>(m_gun).rotation = turnX(m_gunPitch);
}

void Robot::stepLark(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    m_clock += dt;
    m_moodTime += dt;
    World& w = *c.world;
    if (m_crippled) {
        // The ring spins down and it drops.
        m_velocity.y -= 9.81f * 0.8f * dt;
        m_velocity.x *= 1.0f - 0.4f * dt;
        m_velocity.z *= 1.0f - 0.4f * dt;
        m_fanSpeed = std::max(m_fanSpeed - 40.0f * dt, 0.0f);
        const vec3 next = m_position + m_velocity * dt;
        const float length = glm::length(next - m_position);
        const RayHit ground = length > 1e-4f ? c.physics->raycast(Ray{m_position, (next - m_position) / length}, length + 0.3f, kLayerWorld) : RayHit{};
        m_position = next;
        m_yaw += 6.0f * dt;
        if (ground || m_position.y < 0.3f) {
            m_body.core = 0.0f;
            m_velocity = vec3(0.0f);
            die(c);
            m_deadTime = kLampFade * 0.6f;
        }
    } else {
        const float seen = exposure(c, 360.0f, 38.0f);
        for (const Noise& n : c.noises)
            if (n.gunfire && glm::length(n.position - m_position) < n.radius && m_mood == Mood::Working) {
                m_lastSeen = n.position;
                setMood(c, Mood::Curious);
            }
        if (seen > 0.0f) {
            m_lastSeen = c.player.feet;
            m_unseen = 0.0f;
            m_notice = std::min(m_notice + dt / (c.player.crouched ? 3.0f : 1.5f), 1.0f);
            if (m_notice >= 1.0f && m_mood != Mood::Hostile) {
                setMood(c, Mood::Hostile);
                m_callTime = 0.0f;
            }
        } else {
            m_unseen += dt;
            m_notice = std::max(m_notice - 0.4f * dt, 0.0f);
            if (m_mood != Mood::Working && m_unseen > t.loseSightTime) setMood(c, Mood::Working);
        }
        if (m_mood == Mood::Hostile && seen > 0.0f) {
            m_callTime += dt;
            if (m_callTime >= t.larkCircle) {
                m_callTime = -5.0f; // and again after a while
                emit(c, Fx::LarkCall, m_position);
            }
        }
        // Circles its patch, or you.
        const vec3 centre = m_mood == Mood::Working ? m_home.centre() : m_home.clamp(m_lastSeen, 3.0f);
        const float radius = m_mood == Mood::Working ? 12.0f : 8.0f;
        const float pace = m_mood == Mood::Working ? 3.5f : 6.5f;
        m_angle += pace / radius * dt * (m_id % 2 ? 1.0f : -1.0f);
        const float middle = 0.5f * (t.larkLow + t.larkHigh), sway = 0.5f * (t.larkHigh - t.larkLow);
        const vec3 target = m_home.clamp(centre + vec3(std::cos(m_angle) * radius, 0.0f, std::sin(m_angle) * radius), 1.0f) +
                            vec3(0.0f, middle + sway * std::sin(m_clock * 0.8f + static_cast<float>(m_id)), 0.0f);
        const vec3 want = (target - m_position) * 1.6f;
        const float length = glm::length(want);
        m_velocity = math::damp(m_velocity, length > pace * 1.3f ? want / length * pace * 1.3f : want, 3.0f, dt);
        m_position += m_velocity * dt;
        const float yaw = m_mood == Mood::Working ? yawTo(m_velocity) : yawTo(m_lastSeen - m_position);
        turnBody(yaw, 200.0f, dt);
        lampColour(c, m_mood == Mood::Hostile ? kWhite : kAmber, m_mood == Mood::Hostile ? 12.0f : 6.0f);
    }
    if (m_root == kNullEntity || !w.valid(m_root)) return;
    Transform& root = w.get<Transform>(m_root);
    root.position = m_position;
    root.rotation = turnY(m_yaw);
    const vec3 local = glm::inverse(turnY(m_yaw)) * m_velocity;
    const quat tilt = turnX(math::clamp(local.z * 0.05f, -0.4f, 0.4f)) * glm::angleAxis(math::clamp(-local.x * 0.05f, -0.4f, 0.4f), vec3(0, 0, 1));
    w.get<Transform>(m_torso).rotation = tilt;
    w.get<Transform>(m_tail).rotation = glm::inverse(tilt); // hangs straight down
    Transform& fan = w.get<Transform>(m_fan);
    fan.rotation = glm::normalize(fan.rotation * turnY(m_fanSpeed * dt));
}

void Robot::stepPicker(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    World& w = *c.world;
    m_position = w.get<Transform>(m_root).position;
    m_clock += dt;
    m_moodTime += dt;
    const vec3 velocity = c.nav->velocity(m_root);
    const float speed = glm::length(vec2(velocity.x, velocity.z));
    bool scared = exposure(c, 360.0f, t.pickerSees) > 0.0f;
    for (const Noise& n : c.noises) scared = scared || glm::length(n.position - m_position) < (n.gunfire ? std::min(n.radius, 40.0f) : n.radius * 0.6f);
    if (scared) {
        if (!m_fleeing) {
            m_turnTime = 0.0f;
            emit(c, Fx::RobotNotice, m_position);
        }
        m_fleeing = true;
        m_calm = 0.0f;
        m_mood = Mood::Hostile;
    }
    if (m_fleeing) {
        m_calm += dt;
        m_turnTime -= dt;
        if (m_calm > 5.0f) {
            m_fleeing = false;
            m_mood = Mood::Working;
        } else if (m_turnTime <= 0.0f || arrived(c)) {
            // Away from you, with a sharp turn every one to two seconds.
            m_turnTime = c.random(1.0f, 2.0f);
            const vec3 away = glm::normalize(vec3(m_position.x - c.player.feet.x, 0.0f, m_position.z - c.player.feet.z) + vec3(1e-3f, 0, 0));
            vec3 best = m_position;
            float bestScore = -1e9f;
            for (int i = 0; i < 8; ++i) {
                const float turn = c.random(-1.5f, 1.5f);
                const vec3 d = turnY(turn) * away;
                const vec3 want = m_home.clamp(m_position + d * c.random(8.0f, 12.0f), 1.0f);
                const auto p = c.nav->nearestPoint(want);
                if (!p) continue;
                const float score = flatDistance(*p, c.player.feet) + 0.6f * flatDistance(*p, m_position) + c.random(0.0f, 4.0f);
                if (score > bestScore) {
                    bestScore = score;
                    best = *p;
                }
            }
            go(c, best, t.pickerRun);
        }
    } else if (!m_route.empty()) {
        if (m_wait > 0.0f) {
            m_wait -= dt;
        } else if (flatDistance(m_position, m_route[m_leg]) < 1.0f || m_moodTime > 20.0f) {
            m_moodTime = 0.0f;
            m_leg = static_cast<size_t>(c.random(0.0f, static_cast<float>(m_route.size()) - 0.01f));
            m_wait = 1.2f;
            halt(c);
        } else {
            go(c, m_route[m_leg], 2.0f);
        }
    }
    if (speed > 0.2f) turnBody(yawTo(velocity), 540.0f, dt);
    lampColour(c, m_fleeing ? kWhite : kAmber, 6.0f);
    w.get<Transform>(m_root).rotation = turnY(m_yaw);
    m_stride += speed * dt * 5.0f;
    const float swing = std::sin(m_stride) * math::clamp(speed / 3.0f, 0.0f, 1.0f) * 0.8f;
    w.get<Transform>(m_legL).rotation = turnX(m_crippled ? -1.3f : swing);
    w.get<Transform>(m_legR).rotation = turnX(m_crippled ? -1.1f : -swing);
    Transform& body = w.get<Transform>(m_torso);
    body.position.y = math::damp(body.position.y, m_crippled ? 0.14f : 0.44f, 9.0f, dt);
    body.rotation = turnX(m_crippled ? -0.15f + 0.08f * std::sin(m_clock * 9.0f) : -0.12f * math::clamp(speed / 6.0f, 0.0f, 1.0f));
}

void Robot::step(RobotContext& c, float dt) {
    if (m_dead) {
        stepDead(c, dt);
        return;
    }
    switch (m_kind) {
    case RobotKind::Drover: stepDrover(c, dt); break;
    case RobotKind::Lark: stepLark(c, dt); break;
    case RobotKind::Picker: stepPicker(c, dt); break;
    case RobotKind::Dummy:
        m_yaw = wrap(m_yaw + math::radians(24.0f) * dt); // turns slowly, so every side comes round
        c.world->get<Transform>(m_root).rotation = turnY(m_yaw);
        c.world->get<Transform>(m_gun).rotation = turnX(m_disarmed ? -1.45f : -0.9f);
        break;
    case RobotKind::RackPlate:
        if (m_body.parts[0].broken) {
            m_finished = m_dead = true;
        }
        break;
    case RobotKind::Board: break;
    }
}

} // namespace wl
