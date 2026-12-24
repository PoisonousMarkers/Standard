#include "Gantry.h"
#include "Locker.h"
#include "Machine.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xffa326);
const vec3 kPlate = color::hex(0x8c8f86), kFrame = color::hex(0x3a3d3c);
constexpr float kComesAfter = 45.0f; // s it follows you out of its area. PLACEHOLDER
constexpr float kDroverEye = 1.427f; // the sensor drum: where it sees from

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
    case RobotKind::Bulwark: return "Bulwark";
    case RobotKind::Dummy: return "Still Drover";
    case RobotKind::Locker: return "Locker";
    case RobotKind::Gantry: return "Gantry";
    case RobotKind::Skua: return "Skua";
    case RobotKind::Rookery: return "Rookery";
    case RobotKind::Lurcher: return "Lurcher";
    case RobotKind::Mantlet: return "Mantlet";
    case RobotKind::Bailiff: return "Bailiff";
    case RobotKind::Heron: return "Heron";
    case RobotKind::Gannet: return "Gannet";
    case RobotKind::Urchin: return "Urchin";
    case RobotKind::Conger: return "Conger";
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

Entity spawnDebris(RobotContext& c, const Transform& where, const Material* look, const MeshRef& mesh, const vec3& velocity, float life, const CollisionShape& shape) {
    const Entity e = c.world->create(where);
    if (look && mesh) c.world->add<MeshRenderer>(e, mesh, *look);
    dropIt(c, e, shape, velocity, vec3(c.random(-7, 7), c.random(-7, 7), c.random(-7, 7)), life);
    return e;
}

bool RobotContext::mayAttack() {
    std::erase_if(attacks, [&](float at) { return time - at > 1.0f; });
    if (tuning->robots.attacksPerSecond > 0 && static_cast<int>(attacks.size()) >= tuning->robots.attacksPerSecond) return false;
    attacks.push_back(time);
    return true;
}

bool RobotContext::mayAttack(const vec3& from) {
    constexpr float kSeen = 1.05f, kBehind = 2.5f, kSteals = 0.7f; // radians to each side of where you look; s
    const float off = std::remainder(std::atan2(-(from.x - player.feet.x), -(from.z - player.feet.z)) - player.yaw, math::kTau);
    const bool behind = player.looks && std::abs(off) > kSeen;
    if (behind && (time - lastBehind < kBehind || std::any_of(attacks.begin(), attacks.end(), [&](float at) { return time - at < kSteals; }))) return false;
    if (!mayAttack()) return false;
    if (behind) lastBehind = time;
    return true;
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
    const MeshRef& mesh = shape == Shape::Box ? c.art->cube : shape == Shape::Ball ? c.art->sphere : shape == Shape::Wheel ? c.art->wheel : c.art->cylinder;
    if (mesh && !c.world->tryGet<RobotModel>(m_root)) { // a model file draws itself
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
        c.world->add<CollisionShape>(e, shape == Shape::Ball ? CollisionShape::sphere(0.5f) : shape == Shape::Wheel ? wheelShape() : shape == Shape::Disc ? discShape() : CollisionShape::box(vec3(0.5f)));
        c.world->add<HitShape>(e, HitShape{m_id, part});
    }
    Piece made{e, part};
    made.rest = glm::inverse(c.world->worldMatrix(m_root)) * withoutScale(c.world->worldMatrix(e));
    m_pieces.push_back(made);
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
    const int plate = m_body.add("plate", PartKind::Plate, c.tuning->robots.nosePlate);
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
    case RobotKind::Bulwark: buildBulwark(c); break;
    case RobotKind::Locker: Locker::build(*this, c); break;
    case RobotKind::Gantry: Gantry::build(*this, c); break;
    case RobotKind::Board: buildBoard(c); break;
    case RobotKind::RackPlate: buildRackPlate(c); break;
    default: Automaton::build(*this, c); break;
    }
    if (m_chassis) {
        // One smooth shape for the player to bump into.
        const bool little = kind == RobotKind::Picker, heavy = kind == RobotKind::Bulwark, low = kind == RobotKind::Locker;
        m_hull = node(c, m_root, {0, hullShapeAt(), 0}, "Collision");
        RigidBody rb = RigidBody::kinematic();
        rb.layer = kLayerRobotHull;
        rb.collidesWith = kLayerPlayer;
        c.world->add<RigidBody>(m_hull, rb);
        c.world->add<CollisionShape>(m_hull, CollisionShape::box(little ? vec3(0.28f, 0.24f, 0.44f) : heavy ? vec3(1.20f, 0.62f, 1.76f) : low ? vec3(0.58f, 0.42f, 0.50f) : vec3(0.60f, 0.52f, 0.86f)));
    }
    if (retreats()) {
        RetreatNumbers n;
        n.hull = hullHeight();
        n.early = c.tuning->robots.leavesEarly;
        m_tide = TideRetreat(n);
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
    std::erase_if(c.taken, [&](const RobotContext::Taken& t) { return t.robot == m_id; });
}

float Robot::hullShapeAt() const {
    const float sunk = m_chassis->sunk();
    switch (m_kind) {
    case RobotKind::Picker: return 0.28f;
    case RobotKind::Bulwark: return 1.0f - 0.65f * sunk;
    case RobotKind::Locker: return 0.53f - 0.12f * sunk;
    default: return 0.62f - 0.45f * sunk;
    }
}

// It leans with the ground, but does not sway.
void Robot::hullShapePose(World& w) {
    Transform& t = w.get<Transform>(m_hull);
    t.rotation = m_chassis->lean();
    t.position = t.rotation * vec3(0.0f, hullShapeAt(), 0.0f);
}

// --- Senses --------------------------------------------------------------------------

vec3 Robot::facing() const { return m_machine ? m_machine->facing(*this) : yawForward(m_chassis ? m_turretYaw : m_yaw); }

vec3 Robot::eye() const {
    if (m_kind == RobotKind::Lark) return m_position;
    if (m_gantry) return m_gantry->eye();
    if (m_machine) return m_machine->eye(*this);
    const vec3 up(0.0f, m_kind == RobotKind::Picker ? 0.45f : m_kind == RobotKind::Bulwark ? 2.18f : m_kind == RobotKind::Locker ? 0.69f : kDroverEye, 0.0f);
    return m_position + (m_chassis && m_chassis->leans() ? upright() * up : up);
}

float Robot::exposure(RobotContext& c, float cone, float range) const {
    if (!c.player.alive) return 0.0f;
    const vec3 from = eye();
    const vec3 d = c.player.chest() - from;
    const float distance = glm::length(d);
    if (distance > range * c.clear || distance < 0.01f) return distance < 0.01f ? 1.0f : 0.0f;
    if (cone < 359.0f) {
        const vec3 flat = glm::normalize(vec3(d.x, 0.0f, d.z) + vec3(0, 0, 1e-5f));
        if (glm::dot(flat, facing()) < std::cos(math::radians(0.5f * cone)) && distance > 1.5f) return 0.0f;
    }
    auto clear = [&](float height) {
        const vec3 to = c.player.feet + vec3(0.0f, height, 0.0f);
        const float length = glm::length(to - from);
        return !c.physics->raycast(Ray{from, (to - from) / length}, length - 0.05f, kLayerWorld) && !c.inSmoke(from, to);
    };
    const bool head = clear(c.player.height - 0.15f), middle = clear(c.player.height * 0.6f), low = clear(0.3f);
    if (!head && !middle) return 0.0f;
    return head && middle && low ? 1.0f : 0.5f;
}

void Robot::emit(RobotContext& c, Fx fx, const vec3& at, const vec3& n) const {
    if (c.fx) c.fx->push_back({fx, at, n, static_cast<int>(m_kind)});
}

quat Robot::upright() const { return turnY(m_yaw) * m_chassis->lean(); }

void Robot::march(const vec3& to, float speed, const Zone& home) {
    m_home = home;
    m_marchTo = to;
    m_marches = std::max(speed, 0.0f);
    m_wait = 0.0f;
}

void Robot::shove(const RobotContext& c, const vec3& by) {
    if (dead() || m_kind == RobotKind::Lark || !m_chassis) return;
    const Navigation* nav = c.navFor(m_kind);
    if (!nav || !nav->hasNavMesh()) return;
    if (const auto on = nav->nearestPoint(m_position + by, vec3(1.0f, 1.5f, 1.0f))) m_position.x = on->x, m_position.z = on->z;
    m_chassis->brush();
}

void Robot::reassign(const Zone& home, std::vector<vec3> route) {
    m_home = home;
    m_route = std::move(route);
    m_leg = 0;
    m_marches = 0.0f;
    m_moving = false;
    if (m_mood == Mood::Working) halt();
}

// --- Moving --------------------------------------------------------------------------

void Robot::turnBody(float yaw, float degreesPerSecond, float dt) {
    const float limit = math::radians(degreesPerSecond) * dt;
    m_yaw = wrap(m_yaw + math::clamp(wrap(yaw - m_yaw), -limit, limit));
}

Chassis* Robot::drives() const { return m_machine ? m_machine->chassis() : m_chassis.get(); }

void Robot::halt() {
    if (Chassis* on = drives()) on->stop();
}

bool Robot::arrived() const { return !drives()->going(); }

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
    spawnDebris(c, at, &look, mesh, push, c.random(8.0f, 12.0f), mesh && mesh == c.art->sphere ? CollisionShape::sphere(0.5f) : CollisionShape::box(vec3(0.5f)));
    c.world->remove<HitShape>(p.entity);
    c.world->remove<RigidBody>(p.entity);
    c.world->remove<MeshRenderer>(p.entity);
    c.world->destroy(p.entity);
}

HitResult Robot::hit(RobotContext& c, Entity shape, int part, float damage, float plateShare, const vec3& point, const vec3& direction) {
    (void)shape;
    const int struck = part;
    if (m_machine && !m_dead && !m_machine->struck(*this, c, part, damage)) { // it is shut, or all steel there
        emit(c, Fx::PlateHit, point, -direction);
        HitResult none;
        none.kind = PartKind::Plate;
        return none;
    }
    HitResult r = m_body.hit(part, damage, plateShare, c.tuning->shooting);
    if (m_machine && r.kind == PartKind::Part && m_machine->weak(struck)) r.kind = PartKind::Weak;
    if (m_dead) return r;
    m_lastHit = point;
    m_lastPush = direction;
    m_burst = r.kind == PartKind::Weak;
    m_wits.sinceHit = 0.0f;
    m_wits.after = kComesAfter;
    m_wits.way = vec3(0.0f);
    m_flinch = std::min(m_flinch + (r.damage > 0.0f ? 0.5f : 0.25f), 1.0f);
    const vec3 back = -direction;
    if (m_kind == RobotKind::Lark && r.partBroke) {
        larkLosesFan(c, part, back);
    } else if (r.kind == PartKind::Plate && !r.plateBroke && !m_tiles.empty()) {
        bulwarkSheds(c, part, point, back * c.random(1.5f, 3.0f) + vec3(0, c.random(1.0f, 2.0f), 0));
    } else if (m_chassis && (r.plateBroke || r.partBroke)) {
        losesPart(c, part, back * c.random(1.5f, 3.0f) + vec3(c.random(-1, 1), c.random(2.0f, 3.5f), c.random(-1, 1)));
    } else if (m_gantry && r.partBroke) {
        m_gantry->loses(*this, c, part);
    } else if (m_machine && (r.plateBroke || r.partBroke)) {
        m_machine->loses(*this, c, part);
    } else if (r.plateBroke) { // on the rack
        for (const Piece& p : m_pieces)
            if (p.part == part) loosen(c, p, back * c.random(1.5f, 3.0f) + vec3(c.random(-1, 1), c.random(2.0f, 3.5f), c.random(-1, 1)));
        std::erase_if(m_pieces, [&](const Piece& p) { return p.part == part; });
    }
    if (r.plateBroke) emit(c, Fx::PlateBreak, point, back);
    else if (r.kind == PartKind::Plate) emit(c, Fx::PlateHit, point, back);
    else if (r.kind == PartKind::Weak) emit(c, Fx::WeakHit, point, back);
    else emit(c, Fx::CoreHit, point, back);
    if (r.partBroke) emit(c, Fx::PartBreak, point, back);
    if (r.killed) {
        die(c);
    } else if (m_kind == RobotKind::Picker && m_mood != Mood::Hostile) {
        m_lastSeen = c.player.feet;
        setMood(c, Mood::Hostile);
        pickerDoes(Rush::Weave);
    } else if (m_kind == RobotKind::Lark && !m_crippled && (m_mood == Mood::Working || m_mood == Mood::Curious)) {
        larkStarts(c);
    } else if ((m_kind == RobotKind::Drover || m_kind == RobotKind::Bulwark || m_locker || m_gantry || m_machine) && m_mood != Mood::Hostile) {
        m_lastSeen = c.player.feet;
        setMood(c, exposure(c, 360.0f, 200.0f) > 0.0f ? Mood::Hostile : Mood::Searching);
    }
    return r;
}

void Robot::die(RobotContext& c) {
    m_dead = true;
    m_deadTime = 0.0f;
    m_warn = 0.0f;
    halt();
    if (m_chassis) droverDies(c);
    if (m_gantry) m_gantry->dies(*this, c);
    if (m_machine) m_machine->dies(*this, c);
    std::erase_if(c.taken, [&](const RobotContext::Taken& t) { return t.robot == m_id; });
    emit(c, m_kind == RobotKind::Board ? Fx::BoardDown : Fx::RobotDown, eye());
}

float Robot::boardUp() const { return math::saturate((m_deadTime - 2.0f) / 0.3f); }

// Falls over backwards, stands up again after two seconds.
void Robot::boardPose(World& w) {
    const float down = math::saturate(m_deadTime / 0.25f);
    w.get<Transform>(m_torso).rotation = turnX(0.48f * math::kPi * (down * down - boardUp()));
}

void Robot::stepDead(RobotContext& c, float dt) {
    m_deadTime += dt;
    if (m_finished) {
        m_finishedTime += dt;
        if (m_gantry) m_gantry->shutsDown(*this, c, dt);
        return;
    }
    if (m_kind == RobotKind::Board) {
        boardPose(*c.world);
        if (boardUp() >= 1.0f) {
            m_dead = false;
            m_body.core = m_body.maxCore;
            firstHitAt = -1.0f;
            emit(c, Fx::BoardUp, m_position);
        }
        return;
    }
    if (m_kind == RobotKind::Picker) pickerShutsDown(c, dt);
    else if (m_locker) m_locker->shutsDown(*this, c, dt);
    else if (m_gantry) m_gantry->shutsDown(*this, c, dt);
    else if (m_machine) m_machine->shutsDown(*this, c, dt);
    else if (m_chassis) droverShutsDown(c, dt);
    if (m_kind == RobotKind::Lark) {
        m_clock += dt;
        const float power = 6.0f * (1.0f - math::saturate(m_deadTime / 0.5f));
        status(c, color::hex(0xff2413), std::fmod(m_deadTime, 0.13f) < 0.07f ? power : 0.0f);
        larkFalls(c, dt);
        larkPose(c, dt);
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
        if (m_wits.began && flatDistance(m_wits.about, m_lastSeen) < 4.0f) m_wits.search.goBack(); // the same place again: it keeps its plan
        else m_wits.began = false;
        if (mood == Mood::Searching) m_moving = false;
        return;
    }
    const Mood old = m_mood;
    // Whoever gets away and is only found again doesn't wind this up again.
    if (old == Mood::Working || (old == Mood::Curious && mood == Mood::Hostile)) m_wits.after = kComesAfter;
    m_mood = mood;
    m_moodTime = 0.0f;
    m_searchStop = 0;
    m_moving = false;
    m_wait = 0.0f;
    m_wits.began = m_wits.hunts = false;
    m_wits.searched = m_wits.stop = m_wits.ducks = m_wits.shut = 0.0f;
    if (mood == Mood::Hostile) {
        halt(); // it was on its way to where you are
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

void Robot::step(RobotContext& c, float dt) {
    // Its own ways, for its own width.
    Navigation* usual = std::exchange(c.nav, c.navFor(m_kind));
    if (Chassis* on = drives()) {
        const Mate me = mate();
        on->among(c.crew, m_id, me.radius, me.weight, threatens() || (m_machine && m_machine->rooted(*this)) || m_shotsLeft > 0 || m_kind == RobotKind::Dummy || stunned() > 0.0f, m_ramming || (m_kind == RobotKind::Picker && m_rush == Rush::Ram));
    }
    stepMind(c, dt);
    c.nav = usual;
    m_attends = false;
    m_wits.sinceHit = std::min(m_wits.sinceHit + dt, 1.0e3f);
    if (m_mood != Mood::Working) m_wits.after = std::max(m_wits.after - dt, 0.0f);
    m_wits.wary = std::max(m_wits.wary - dt, 0.0f);
    m_marches = 0.0f;
}

void Robot::stepMind(RobotContext& c, float dt) {
    stepHanging(c, m_hanging, dt);
    if (m_dead) {
        stepDead(c, dt);
        return;
    }
    if (m_stun.left > 0.0f || m_stun.rest > 0.0f) {
        dt = stunStep(c, dt);
        if (dt <= 0.0f) return;
    }
    switch (m_kind) {
    case RobotKind::Bulwark:
    case RobotKind::Locker:
    case RobotKind::Drover: stepDrover(c, dt); break;
    case RobotKind::Gantry: m_gantry->step(*this, c, dt); break;
    case RobotKind::Lark: stepLark(c, dt); break;
    case RobotKind::Picker: stepPicker(c, dt); break;
    case RobotKind::Dummy: stepDummy(c, dt); break;
    case RobotKind::RackPlate:
        if (m_body.parts[0].broken) {
            m_finished = m_dead = true;
        }
        break;
    case RobotKind::Board: break;
    default: m_machine->step(*this, c, dt); break;
    }
}

bool Robot::attacks() const { return m_machine && m_machine->threatens(*this); }

} // namespace wl
