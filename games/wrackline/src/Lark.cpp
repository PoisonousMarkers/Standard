// The Lark: two ducted fans and two fixed guns. It circles out of easy reach, warns, flies one
// straight pass along a line that walks its shots over the ground, and climbs away belly first.
// Nodes and part names are those of models/stage-03/lark.glb (art/.../model-conventions-style-c.md).
#include "Flight.h"
#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kLamp = color::hex(0xeaf1ff), kRed = color::hex(0xff2413);
const vec3 kShell = color::hex(0xd9d5c8), kDark = color::hex(0x2c2f31);

// Metres from its middle; front is -Z.
const vec3 kCamera{0.0f, -0.123f, -0.11f}, kTail{0.0f, 0.012f, 0.23f};
constexpr float kDuct = 0.078f, kFan = 0.292f, kSkid = 0.138f;
const vec3 kGuns{0.09f, -0.055f, -0.585f}; // the mouth of the right one
constexpr float kLead = 7.0f;        // how far ahead of itself it shoots the ground
constexpr float kPairs = 1.0f;       // metres of ground from one pair of shots to the next
constexpr float kMostBank = 25.0f;   // degrees
constexpr float kCircle = 25.0f;     // middle of 20 to 30 m
constexpr float kShortest = kLead + 7.0f; // a run needs this much room before you
constexpr float kEdgeCircle = 9.0f;  // PLACEHOLDER: m round a place at the edge of its range, when you are farther out
constexpr float kPastEdge = 14.0f;   // PLACEHOLDER: m a dive may take it out of its range
constexpr float kSearchCircle = 6.0f; // PLACEHOLDER: m round a place it looks at
constexpr float kWide = 0.75f;        // m, from its middle to the end of a duct, with some room
constexpr float kOverSea = 2.5f;     // PLACEHOLDER: m over the water, however low its dive would take it

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
} // namespace

void Robot::buildLark(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    m_body.core = m_body.maxCore = t.larkCore;
    const int core = m_body.add("body", PartKind::Core);
    const int camera = m_body.add("weak_camera", PartKind::Weak);
    if (c.art->lark) c.world->add<RobotModel>(m_root).set(c.art->lark);
    m_torso = node(c, m_root, vec3(0.0f), "body");
    m_camera = node(c, m_torso, kCamera, "camera");
    m_tail = node(c, m_torso, kTail, "tail");
    piece(c, m_torso, core, Shape::Box, {0, 0.003f, -0.085f}, {0.128f, 0.176f, 0.55f}, kShell);
    if (!c.art->lark || !c.world->get<RobotModel>(m_root).partsOf("body_gun").empty()) { // pass 02 has no guns; they don't come off
        piece(c, m_torso, core, Shape::Box, {0, -0.055f, -0.275f}, {0.226f, 0.056f, 0.21f}, kDark);
        for (const float side : {-1.0f, 1.0f}) piece(c, m_torso, core, Shape::Box, {kGuns.x * side, kGuns.y, -0.48f}, {0.036f, 0.036f, 0.21f}, kDark);
    }
    piece(c, m_tail, core, Shape::Box, vec3(0, 0.045f, 0.18f) - kTail, {0.128f, 0.20f, 0.25f}, kShell);
    lamp(c, m_camera, camera, Shape::Ball, vec3(0, -0.128f, -0.11f) - kCamera, vec3(0.164f), kAmber, 5.0f);
    m_eye = lamp(c, m_torso, -1, Shape::Box, {0, 0.0f, -0.353f}, {0.046f, 0.012f, 0.012f}, kLamp, 3.0f);
    const char* names[] = {"part_fan_L", "part_fan_R"};
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        LarkFan& f = m_fans[static_cast<size_t>(i)];
        f.duct = node(c, m_torso, {kDuct * side, 0, 0}, i == 0 ? "duct_L" : "duct_R");
        f.rotor = node(c, f.duct, {(kFan - kDuct) * side, 0, 0}, i == 0 ? "fan_L" : "fan_R");
        f.skid = node(c, m_torso, {kSkid * side, -0.042f, 0}, i == 0 ? "skid_L" : "skid_R");
        f.part = m_body.add(names[i], PartKind::Part, t.larkFan);
        // The duct counts as its fan: it is one thing to shoot at.
        piece(c, f.duct, f.part, Shape::Disc, {(kFan + 0.005f - kDuct) * side, 0, -0.008f}, {0.53f, 0.14f, 0.53f}, kShell);
        piece(c, f.duct, f.part, Shape::Box, {(0.13f - kDuct) * side, 0, -0.025f}, {0.15f, 0.13f, 0.63f}, kShell); // its root, as long as the body
        piece(c, f.rotor, -1, Shape::Box, vec3(0.0f), {0.42f, 0.015f, 0.05f}, kDark);
        piece(c, f.skid, -1, Shape::Box, {0.02f * side, -0.11f, 0}, {0.03f, 0.20f, 0.40f}, kDark);
    }
    if (auto* model = c.world->tryGet<RobotModel>(m_root)) {
        model->bind("root", m_root);
        model->bind("body", m_torso);
        model->bind("camera", m_camera);
        model->bind("tail", m_tail);
        for (int i = 0; i < 2; ++i) {
            const std::string end = i == 0 ? "_L" : "_R";
            model->bind("duct" + end, m_fans[static_cast<size_t>(i)].duct);
            model->bind("fan" + end, m_fans[static_cast<size_t>(i)].rotor);
            model->bind("skid" + end, m_fans[static_cast<size_t>(i)].skid);
        }
    }
}

// --- What it does with itself ---------------------------------------------------------------

// Down to where its guns start, and on over the strip that they rake.
bool Robot::diveIsClear(RobotContext& c) const {
    const RobotTuning& t = c.tuning->robots;
    const vec3 at = c.playerThen.feet, way = glm::normalize(flat(at - m_position) + vec3(0, 0, 1.0e-4f));
    const float half = 0.5f * kPairs * static_cast<float>(t.larkPairs);
    const vec3 low = vec3(at.x, at.y + t.larkDive, at.z) - way * (half + kLead), end = low + way * (2.0f * half);
    const auto clear = [&](const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.05f || !c.physics->sphereCast(a, 0.4f, (b - a) / length, length, kLayerWorld);
    };
    const vec3 edge = range(c).clamp(at);
    return flat(edge - at) == vec3(0.0f) && clear(m_position, low) && clear(low, end); // only at someone in its range
}

// Something solid over you, and it has no line to walk along.
bool Robot::underRoof(RobotContext& c) const {
    return static_cast<bool>(c.physics->raycast(Ray{c.player.chest(), math::kUp}, 40.0f, kLayerWorld));
}

void Robot::larkTurnsOnYou(RobotContext& c) {
    setMood(c, Mood::Hostile);
    const vec3 from = flat(m_position - m_lastSeen);
    m_angle = std::atan2(from.z, from.x);
    m_sinceDive = std::max(c.tuning->robots.larkEvery - 2.0f, 0.0f); // the first one comes soon
}

// Hit before it knew of you: off to one side, and round.
void Robot::larkStarts(RobotContext& c) {
    m_lastSeen = c.player.feet;
    m_unseen = 0.0f;
    if (exposure(c, 360.0f, 200.0f) > 0.0f) larkTurnsOnYou(c);
    else setMood(c, Mood::Searching);
    m_side = -m_side;
    m_velocity += yawRight(yawTo(m_lastSeen - m_position)) * (4.0f * m_side);
}

void Robot::larkPass(Pass pass) {
    m_pass = pass;
    m_passTime = 0.0f;
    m_warn = 0.0f;
}

void Robot::larkFlies(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const bool working = m_mood == Mood::Working;
    m_passTime += dt;
    m_sinceDive += dt;
    vec3 want(0.0f);
    float quick = 3.0f, yaw = yawTo(m_velocity), pitch = 0.0f;
    switch (m_pass) {
    case Pass::Circle: {
        // Looking for you it goes low round one place after the other.
        const Search::Spot* place = m_mood == Mood::Searching ? m_wits.search.next(m_position) : nullptr;
        vec3 centre = working ? m_home.centre() : place ? place->at : m_lastSeen;
        float radius = working ? 12.0f : m_mood == Mood::Hostile ? kCircle : place ? kSearchCircle : 10.0f;
        const float pace = working ? 3.5f : t.larkSpeed;
        // Round it only as fast as it gets round: what stands in its way must not leave it behind.
        // Where the edge of its range cuts the circle off it follows the edge.
        const Zone zone = range(c);
        if (flat(zone.clamp(centre, 1.0f) - centre) != vec3(0.0f)) { // out there it can't get at you: rounds at its edge, never a target that hangs still
            const float room = std::max(0.5f * std::min(zone.max.x - zone.min.x, zone.max.y - zone.min.y) - 1.0f, 1.0f);
            radius = std::min(kEdgeCircle, room);
            const vec3 near = zone.clamp(centre, radius + 1.0f);
            centre = {near.x, centre.y, near.z};
        }
        const float behind = glm::length(flat(zone.clamp(centre + vec3(std::cos(m_angle), 0.0f, std::sin(m_angle)) * radius, 1.0f) - m_position));
        if (behind < 7.0f) m_angle += pace / radius * dt * (m_id % 2 ? m_side : -m_side) * (behind > 4.0f ? 0.4f : 1.0f);
        m_turnTime = behind > 5.0f ? m_turnTime + dt : 0.0f;
        if (m_turnTime > 3.0f) { // no way through on that side
            m_turnTime = 0.0f;
            m_side = -m_side;
            const vec3 from = flat(m_position - centre);
            if (glm::length(from) > 1.0f) m_angle = std::atan2(from.z, from.x);
        }
        const float height = m_mood == Mood::Hostile ? t.larkHigh : 0.5f * (t.larkLow + t.larkHigh) + 0.5f * (t.larkHigh - t.larkLow) * std::sin(m_clock * 0.8f + static_cast<float>(m_id));
        const vec3 target = zone.clamp(centre + vec3(std::cos(m_angle), 0.0f, std::sin(m_angle)) * radius, 1.0f);
        // At work it follows the ground, and over the sea the water. Round you it keeps to your height, and clear of the hill.
        const float under = std::max(c.groundAt(target, 0.0f), c.water());
        if (working) centre.y = under;
        want = (vec3(target.x, std::max(centre.y + height, under + t.larkDive), target.z) - m_position) * 1.6f;
        float most = pace;
        if (working && m_marches > 0.0f) { // on its way with others, over whatever is there
            const float below = std::max(c.groundAt(m_position + glm::normalize(flat(m_marchTo - m_position) + vec3(0, 0, 1.0e-4f)) * 4.0f, 0.0f), c.water());
            want = (vec3(m_marchTo.x, below + t.larkHigh, m_marchTo.z) - m_position) * 1.6f;
            most = m_marches;
        }
        const float length = glm::length(want);
        if (length > most) want *= most / length;
        pitch = -0.02f * glm::length(flat(m_velocity));
        if (glm::length(flat(m_velocity)) < 0.6f) yaw = working ? m_yaw : yawTo(m_lastSeen - m_position); // hovering it looks your way
        const float away = glm::length(flat(m_lastSeen - m_position));
        if (m_mood == Mood::Hostile && sees && c.player.alive && m_sinceDive >= t.larkEvery && away > kShortest && !underRoof(c) && diveIsClear(c) && c.mayAttack(m_position)) {
            larkPass(Pass::Warn);
            m_warn = std::max(t.larkWarning, 0.01f);
            emit(c, Fx::LarkWarning, m_position);
        }
        break;
    }
    case Pass::Warn: {
        if (!sees && c.inSmoke(m_position, c.player.chest())) { // nothing to dive at
            larkPass(Pass::Circle);
            m_sinceDive = 0.0f;
            break;
        }
        // Stops, turns its nose to you and dips it.
        yaw = yawTo(m_lastSeen - m_position);
        pitch = -0.45f * math::saturate(m_passTime / 0.4f);
        quick = 5.0f;
        m_warn -= dt;
        if (m_warn > 0.0f) break;
        if (underRoof(c)) { // you got under one in time
            larkPass(Pass::Circle);
            m_sinceDive = 0.0f;
            break;
        }
        larkPass(Pass::Dive);
        m_pairs = 0;
        m_line = sees ? c.playerThen.feet : m_lastSeen; // fixed from here on
        m_lineWay = glm::normalize(flat(m_line - m_position) + vec3(0, 0, 1.0e-4f));
        break;
    }
    case Pass::Dive: {
        const float along = glm::dot(flat(m_position - m_line), m_lineWay);
        const float half = 0.5f * kPairs * static_cast<float>(t.larkPairs);
        // Down to its height by the first pair, and along the ground from there.
        const float left = std::max(-half - kLead - along, 0.5f);
        const float low = c.onSlope({m_position.x, m_line.y, m_position.z}, m_line).y;
        const float height = std::max(low + t.larkDive, c.water() + kOverSea);
        want = m_lineWay * t.larkDiveSpeed + vec3(0.0f, math::clamp((height - m_position.y) * t.larkDiveSpeed / left, -8.0f, 8.0f), 0.0f);
        quick = 7.0f;
        yaw = yawTo(m_lineWay);
        pitch = -std::atan2(m_position.y - low, kLead);
        const float next = -half + kPairs * (static_cast<float>(m_pairs) + 0.5f);
        if (along >= next - kLead) {
            const vec3 ground = c.onSlope(m_line + m_lineWay * next, m_line), side = glm::cross(m_lineWay, math::kUp) * kGuns.x;
            for (const float s : {-1.0f, 1.0f}) {
                const vec3 from = vec3(c.world->worldMatrix(m_torso) * vec4(s * kGuns.x, kGuns.y, kGuns.z, 1.0f));
                c.shoot(from, glm::normalize(ground + side * s - from), t.larkDamage);
            }
            emit(c, Fx::RobotMuzzle, vec3(c.world->worldMatrix(m_torso) * vec4(0, kGuns.y, kGuns.z, 1.0f)), glm::normalize(ground - m_position));
            if (++m_pairs == 1) ++m_bursts;
        }
        const bool wall = static_cast<bool>(c.physics->sphereCast(m_position, 0.45f, glm::normalize(m_velocity + m_lineWay * 0.1f), 0.45f * glm::length(m_velocity), kLayerWorld));
        if (m_pairs >= t.larkPairs || m_passTime > 6.0f || (wall && m_passTime > 0.3f)) {
            larkPass(Pass::Climb);
            m_sinceDive = 0.0f;
        }
        break;
    }
    case Pass::Climb:
        // Away over your head with its nose up: you look straight at its camera.
        want = m_lineWay * 4.5f + vec3(0, 5.0f, 0);
        yaw = yawTo(m_lineWay);
        pitch = 0.5f;
        if (m_position.y + m_velocity.y / 3.0f > m_line.y + t.larkClimb || m_passTime > 3.0f) { // it coasts the rest
            larkPass(Pass::Circle);
            const vec3 from = flat(m_position - m_lastSeen);
            m_angle = std::atan2(from.z, from.x);
        }
        break;
    }
    if (m_pass != Pass::Dive) want = fliesRound(*c.physics, {m_position, want, m_velocity, kWide, 1.3f, m_id, c.crew});
    const vec3 before = m_velocity;
    m_velocity = math::damp(m_velocity, want, quick, dt);
    vec3 next = m_position + m_velocity * dt;
    if (const float lowest = std::max(c.groundAt(next, -1.0e9f), c.water()) + 1.0f; next.y < lowest) { // the hill is steeper than it climbs
        next.y = lowest;
        m_velocity.y = std::max(m_velocity.y, 0.0f);
    }
    if (m_pass != Pass::Dive) next += offWalls(*c.physics, next, kWide) * std::min(6.0f * dt, 1.0f);
    // Not out of its range; one that is out there, after a chase or at the end of a dive, comes back.
    Zone zone = range(c);
    if (c.chase > 0.0f && (m_pass == Pass::Dive || m_pass == Pass::Climb)) zone.min -= vec2(kPastEdge), zone.max += vec2(kPastEdge);
    zone.min = glm::min(zone.min, vec2(m_position.x, m_position.z) - vec2(1.0f));
    zone.max = glm::max(zone.max, vec2(m_position.x, m_position.z) + vec2(1.0f));
    const vec3 kept = zone.clamp(next, 1.0f);
    m_position = vec3(kept.x, next.y, kept.z);
    if (flat(kept - next) != vec3(0.0f)) m_velocity = (m_position - (next - m_velocity * dt)) / dt;
    turnBody(yaw, m_pass == Pass::Circle ? 200.0f : 320.0f, dt);

    // It leans into its turns, more than it has to.
    const float across = glm::dot((m_velocity - before) / dt, yawRight(m_yaw));
    const float bank = math::clamp(-std::atan(across * 0.3f), -math::radians(kMostBank), math::radians(kMostBank));
    m_roll = math::damp(m_roll, bank, 3.0f, dt);
    m_pitch = math::damp(m_pitch, pitch, 6.0f, dt);
    m_fanSpeed = math::damp(m_fanSpeed, m_pass == Pass::Warn || m_pass == Pass::Dive ? 46.0f : 30.0f, 4.0f, dt);
}

// A fan short, or dead: it spins down on the side it lost.
void Robot::larkFalls(RobotContext& c, float dt) {
    const float lean = m_dead ? 0.0f : lost(m_fans[0].part) ? 1.0f : -1.0f;
    m_velocity.y -= 9.81f * (m_dead ? 1.0f : 0.8f) * dt;
    m_velocity.x *= 1.0f - 0.5f * dt;
    m_velocity.z *= 1.0f - 0.5f * dt;
    m_fanSpeed = std::max(m_fanSpeed - 22.0f * dt, 0.0f);
    m_yaw = wrap(m_yaw + (m_dead ? 2.0f : 7.0f * lean) * dt);
    m_roll = math::damp(m_roll, 0.75f * lean, 2.5f, dt);
    m_pitch = math::damp(m_pitch, -0.5f, 1.5f, dt);
    const vec3 next = m_position + m_velocity * dt;
    const float length = std::max(glm::length(next - m_position), 1.0e-4f);
    const RayHit ground = c.physics->raycast(Ray{m_position, (next - m_position) / length}, length + 0.18f, kLayerWorld);
    m_position = next;
    const bool splash = m_position.y < c.water();
    if (splash) emit(c, Fx::Splash, {m_position.x, c.water(), m_position.z});
    if (ground || splash || m_position.y < c.groundAt(m_position, 0.0f) + 0.15f) larkCrashes(c);
}

void Robot::larkCrashes(RobotContext& c) {
    World& w = *c.world;
    if (!m_dead) {
        m_body.core = 0.0f;
        die(c);
    }
    emit(c, Fx::RobotFall, m_position);
    larkPose(c, 0.0f);
    const vec3 along = flat(m_velocity) * 0.5f;
    const auto off = [&](Entity on, std::vector<std::string> meshes, const vec3& at, const vec3& size, const vec3& out) {
        TearOff t;
        t.root = m_root;
        t.node = on;
        t.meshes = std::move(meshes);
        t.at = at;
        t.size = size;
        for (const Piece& p : m_pieces)
            if (!t.look && w.valid(p.entity) && w.parent(p.entity) == on) t.look = w.tryGet<MeshRenderer>(p.entity);
        t.push = along + turnY(m_yaw) * out + vec3(c.random(-0.5f, 0.5f), c.random(1.0f, 2.4f), c.random(-0.5f, 0.5f));
        t.spin = vec3(c.random(-5, 5), c.random(-5, 5), c.random(-5, 5));
        t.life = c.random(12.0f, 18.0f);
        dropNow(c, t);
    };
    for (size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const std::string end = i == 0 ? "_L" : "_R";
        off(m_fans[i].duct, {"body_duct" + end, "part_fan" + end}, {(kFan - kDuct) * side, 0, 0}, {0.53f, 0.18f, 0.53f}, {1.3f * side, 0, 0});
        off(m_fans[i].skid, {"body_skid" + end}, {0.02f * side, -0.11f, 0}, {0.05f, 0.22f, 0.46f}, {0.6f * side, 0, 0});
    }
    off(m_camera, {"weak_camera", "weak_camera_ring"}, {0, -0.012f, 0}, vec3(0.16f), {0, 0, -1.0f});
    off(m_tail, {"body_tail"}, {0, 0.033f, -0.05f}, {0.14f, 0.20f, 0.25f}, {0, 0, 1.2f});
    off(m_torso, {"body_core", "body_gun", "eye_lamp"}, {0, 0.003f, -0.085f}, {0.20f, 0.17f, 0.60f}, {0, 0, 0});
    m_pieces.clear();
    w.destroyWithChildren(m_root);
    m_root = kNullEntity;
    m_finished = true;
}

void Robot::larkLosesFan(RobotContext& c, int part, const vec3& push) {
    for (LarkFan& f : m_fans) {
        if (f.part != part) continue;
        TearOff t; // the blades fly; the duct stays on and hangs
        t.root = m_root;
        t.node = f.rotor;
        t.meshes = {&f == &m_fans[0] ? "part_fan_L" : "part_fan_R"};
        t.size = {0.42f, 0.10f, 0.42f};
        t.push = m_velocity * 0.5f + 0.5f * push + vec3(0, 2.5f, 0);
        t.spin = vec3(c.random(-3, 3), 14.0f, c.random(-3, 3));
        t.life = c.random(12.0f, 18.0f);
        for (const Piece& p : m_pieces)
            if (c.world->valid(p.entity) && c.world->parent(p.entity) == f.rotor) {
                t.look = c.world->tryGet<MeshRenderer>(p.entity);
                if (t.look) c.world->destroy(p.entity);
            }
        dropNow(c, t);
    }
    m_crippled = true;
    m_warn = 0.0f;
}

void Robot::larkPose(RobotContext& c, float dt) {
    World& w = *c.world;
    if (m_root == kNullEntity || !w.valid(m_root)) return;
    Transform& root = w.get<Transform>(m_root);
    root.position = m_position;
    root.rotation = turnY(m_yaw);
    w.get<Transform>(m_torso).rotation = turnX(m_pitch) * turnZ(m_roll);
    m_fanTurn = wrap(m_fanTurn + m_fanSpeed * dt);
    for (size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        LarkFan& f = m_fans[i];
        w.get<Transform>(f.rotor).rotation = turnY(m_fanTurn * -side);
        f.hangs = lost(f.part) ? std::min(f.hangs + 4.0f * dt, 1.0f) : 0.0f;
        w.get<Transform>(f.duct).rotation = turnZ(-side * f.hangs * (0.65f + 0.12f * std::sin(m_clock * 23.0f)));
    }
    // The camera looks at you as far as it turns; it looks down when nothing is there.
    const vec3 to = m_mood == Mood::Working || m_dead ? vec3(0, -1, 0) : glm::normalize(c.player.chest() - m_position);
    vec3 way = glm::inverse(glm::quat_cast(mat3(withoutScale(w.worldMatrix(m_torso))))) * to;
    const vec3 down(0, -1, 0);
    const float off = std::acos(math::clamp(glm::dot(way, down), -1.0f, 1.0f)), most = math::radians(60.0f);
    if (off > most) way = glm::normalize(math::lerp(down, way, most / off));
    if (dt > 0.0f) m_looks = glm::slerp(m_looks, glm::rotation(down, way), 1.0f - std::exp(-6.0f * dt));
    w.get<Transform>(m_camera).rotation = m_looks;
}

// From above: a place is done once it has looked down at it. False: that was all.
bool Robot::larkSearches(RobotContext& c, float dt) {
    Wits& w = m_wits;
    w.searched += dt;
    if (!w.began) beginSearch(c, 4);
    const auto clear = [&c](const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.05f || !c.physics->raycast(Ray{a, (b - a) / length}, length, kLayerWorld);
    };
    const Search::Spot* s = w.search.next(m_position);
    if (s && glm::length(flat(s->at - m_position)) < kSearchCircle + 2.5f) {
        w.stop += dt; // it goes round it for a moment
        if (w.stop > (clear(m_position, s->at + vec3(0, 0.9f, 0)) ? 1.6f : 5.0f)) w.search.done(), w.stop = 0.0f;
    }
    return !w.search.over() && w.searched < c.tuning->robots.searchTime;
}

void Robot::stepLark(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    m_clock += dt;
    m_moodTime += dt;
    if (m_crippled) {
        larkFalls(c, dt);
        larkPose(c, dt);
        return;
    }
    const float seen = exposure(c, 360.0f, t.larkSees);
    for (const Noise& n : c.noises)
        if (n.gunfire && glm::length(n.position - m_position) < n.radius && m_mood == Mood::Working) {
            m_lastSeen = n.position;
            m_unseen = 0.0f; // else it would be back at work in the same step
            m_wits.way = vec3(0.0f);
            setMood(c, Mood::Curious);
        } else if (n.gunfire && glm::length(n.position - m_position) < n.radius && m_mood == Mood::Searching) {
            m_lastSeen = n.position;
            m_unseen = 0.0f;
            m_wits.way = vec3(0.0f);
            setMood(c, Mood::Searching);
        }
    if (seen > 0.0f) {
        saw(c);
        m_notice = std::min(m_notice + dt / std::max(t.larkNotice * (c.player.crouched ? 2.0f : 1.0f) * (wary() ? 0.65f : 1.0f), 0.01f), 1.0f);
        if (m_notice >= 1.0f && m_mood != Mood::Hostile) {
            larkTurnsOnYou(c);
        }
    } else {
        m_unseen += dt;
        m_notice = std::max(m_notice - 0.4f * dt, 0.0f);
        if (m_mood == Mood::Hostile && m_unseen > t.loseSightTime && m_pass == Pass::Circle) setMood(c, c.player.alive ? Mood::Searching : Mood::Working);
        else if (m_mood == Mood::Curious && m_unseen > t.loseSightTime) givesUp(c);
    }
    if (m_mood == Mood::Searching && !larkSearches(c, dt)) givesUp(c);
    larkFlies(c, dt, seen > 0.0f);
    if (m_mood == Mood::Hostile) status(c, kRed, m_warn > 0.0f ? 14.0f : 6.0f);
    else status(c, kLamp, m_mood == Mood::Working ? 2.6f + 1.8f * std::sin(m_clock * 1.6f) : 4.0f + 3.0f * std::sin(m_clock * 6.0f));
    larkPose(c, dt);
}

} // namespace wl
