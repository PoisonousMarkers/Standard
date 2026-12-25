// The Gannet: a small bomber. It never stops: it circles at a distance, comes round, opens its doors and lays six
// bombs in a line across you, then flies out and turns again. Two fans in its wings and a jet behind keep it up. With
// one of them gone it is slower; with two it comes down where it was going. Without the end of a wing it hangs to
// that side and turns badly. While its doors are open its bombs hang out of it, and they go off when hit.
#include "Machine.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413), kJet = color::hex(0xffa552);
constexpr std::array<const char*, 2> kSides{"_L", "_R"};
constexpr int kBombs = 6;
constexpr float kBelly = 0.18f;   // m from its middle to its underside
constexpr float kBeyond = 20.0f;  // m it may fly out over the edge of its home, to come round
constexpr float kLowers = 0.10f;  // m its rack comes down through the doors

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
vec3 triple(const Json& j) { return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()}; }
int hung(int dropped) { return (4 + dropped) % kBombs; } // the one that hangs lowest once so many are gone, from 0
} // namespace

class Gannet : public MachineOf<Gannet>, Flyer {
public:
    void step(Robot& r, RobotContext& c, float dt) override;
    void loses(Robot& r, RobotContext& c, int part) override;
    void dies(Robot& r, RobotContext& c) override;
    void shutsDown(Robot& r, RobotContext& c, float dt) override;
    void poseNow(Robot& r, RobotContext& c) override { pose(r, c, 0.0f); }
    bool struck(const Robot& r, const RobotContext& c, int& part, float& damage) const override;
    bool weak(int part) const override { return part >= 0 && (part == m_motors[0] || part == m_motors[1] || part == m_hot); }
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, -0.2f, 0); }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw); }
    bool threatens(const Robot&) const override { return m_does == Does::Runs; }
    bool busy(const Robot&) const override { return m_does == Does::Runs; }
    void breaksOff(Robot& r, RobotContext&) override { r.m_warn = r.m_charge = 0.0f; if (m_does == Does::Runs) does(Does::Out); }
    bool hears(const Robot& r) const override { return !r.m_crippled; }
    const char* doing() const override {
        constexpr const char* names[] = {"circles", "comes round", "bombs", "flies out"};
        return m_out >= 2 ? "falls" : names[static_cast<int>(m_does)];
    }

protected:
    float health(const std::string& part, const Tuning& tuning) const override {
        const GannetTuning& t = tuning.gannet;
        return part == "core" ? t.core : part == "part_jet" ? t.jet : part.starts_with("part_fan") ? t.fan : part.starts_with("part_wing") ? t.wing
             : part.starts_with("plate_wing") ? t.root : part.starts_with("part_door") ? t.door : part.starts_with("part_bomb") ? t.bomb : t.store;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Does { Circles, Comes, Runs, Out };
    void does(Does d) { m_does = d, m_time = 0.0f; }
    float cruises(const Robot& r, const GannetTuning& t) const { return (r.m_mood == Mood::Working ? t.patrol : t.speed) * (m_out > 0 ? t.onTwo : 1.0f); }
    void flies(Robot& r, RobotContext& c, vec3 to, float turns, float speed, float dt);
    vec3 round(Robot& r, const vec3& about, float radius);
    void bombs(Robot& r, RobotContext& c, float dt);
    void crashes(Robot& r, RobotContext& c);
    void pose(Robot& r, RobotContext& c, float dt);

    std::array<int, 2> m_fans{}, m_motors{}, m_ends{}, m_doors{}, m_stores{};
    int m_jet = -1, m_hot = -1;
    std::array<vec3, 2> m_flapAxis{math::kRight, math::kRight}, m_ailAxis{math::kRight, math::kRight}, m_fanAxis{math::kUp, math::kUp};
    Does m_does = Does::Circles;
    float m_time = 0.0f, m_rest = 2.0f, m_speed = 8.0f, m_turning = 0.0f, m_climb = 0.0f, m_bay = 0.0f, m_rack = 0.0f, m_side = 1.0f, m_flap = 0.0f, m_ail = 0.0f, m_drops = 0.0f, m_loads = 0.0f, m_floor = 0.0f;
    int m_dropped = 0, m_out = 0;
    bool m_down = false;
};
std::shared_ptr<Automaton> makeGannet() { return std::make_shared<Gannet>(); }

void Gannet::built(Robot& r, RobotContext& c) {
    const Json& notes = m_print->notes;
    for (size_t i = 0; i < 2; ++i) {
        const std::string s = kSides[i];
        m_fans[i] = part(r, "part_fan" + s), m_motors[i] = part(r, "weak_motor" + s), m_ends[i] = part(r, "part_wing" + s);
        m_doors[i] = part(r, "part_door" + s), m_stores[i] = part(r, "part_store" + s);
        if (notes.contains("surfaces")) {
            m_flapAxis[i] = glm::normalize(triple(notes["surfaces"].at("flap" + s).at("axis")));
            m_ailAxis[i] = glm::normalize(triple(notes["surfaces"].at("ail" + s).at("axis")));
            m_fanAxis[i] = glm::normalize(triple(notes.at("fans").at("fan" + s).at("axis")));
        }
    }
    m_jet = part(r, "part_jet"), m_hot = part(r, "weak_jet");
    r.m_muzzle = joint("rack");
    m_speed = c.tuning->gannet.patrol;
    m_side = r.m_id % 2 ? 1.0f : -1.0f;
    m_floor = over(c, r.m_position + vec3(0, 25, 0));
    pose(r, c, 0.0f);
}

void Gannet::keep(Keeper& k) {
    k.pick("does", m_does, 4);
    k("time", m_time);
    k("rest", m_rest);
    k("speed", m_speed);
    k("turning", m_turning);
    k("climb", m_climb);
    k("bay", m_bay);
    k("rack", m_rack);
    k("side", m_side);
    k("flap", m_flap);
    k("ail", m_ail);
    k("drops", m_drops);
    k("loads", m_loads);
    k("floor", m_floor);
    k("dropped", m_dropped, 0, kBombs);
    k("out", m_out, 0, 3);
    k("down", m_down);
}

bool Gannet::struck(const Robot& r, const RobotContext& c, int& part, float& damage) const {
    for (size_t i = 0; i < 2; ++i)
        if (part == m_motors[i]) part = m_fans[i], damage *= c.tuning->shooting.weakPoint;
    if (part == m_hot) part = m_jet, damage *= c.tuning->shooting.weakPoint;
    // One that it has dropped is not there any more.
    if (part >= 0 && r.m_body.parts[static_cast<size_t>(part)].name.starts_with("part_bomb_"))
        for (int k = 0; k < m_dropped; ++k)
            if (r.m_body.parts[static_cast<size_t>(part)].name == "part_bomb_" + std::to_string(hung(k) + 1)) part = r.m_body.find("body");
    return true;
}

// Somewhere ahead of it on a circle, so that it goes round and round.
vec3 Gannet::round(Robot& r, const vec3& about, float radius) {
    const vec3 off = flat(r.m_position - about);
    const float now = std::atan2(off.z, off.x), a = now - m_side * 0.55f;
    return about + vec3(std::cos(a), 0.0f, std::sin(a)) * radius;
}

// It cannot stop and cannot turn on the spot: it leans into a turn and goes round.
void Gannet::flies(Robot& r, RobotContext& c, vec3 to, float turns, float speed, float dt) {
    const GannetTuning& t = c.tuning->gannet;
    const vec3 way = yawForward(r.m_yaw), soon = r.m_position + way * (1.1f * m_speed);
    const Zone& home = r.m_home;
    const vec3 mid = vec3(home.centre().x, r.m_position.y, home.centre().z);
    const float beyond = r.m_mood == Mood::Working ? 0.4f * kBeyond : kBeyond;
    if (soon.x < home.min.x - beyond || soon.x > home.max.x + beyond || soon.z < home.min.y - beyond || soon.z > home.max.y + beyond) to = mid, turns = t.turns;
    const float ends = (r.lost(m_ends[0]) ? 1.0f : 0.0f) + (r.lost(m_ends[1]) ? 1.0f : 0.0f), hangs = (r.lost(m_ends[0]) ? 1.0f : 0.0f) - (r.lost(m_ends[1]) ? 1.0f : 0.0f);
    const float most = math::radians(turns) * (1.0f - 0.25f * ends) * (m_out > 0 ? 0.85f : 1.0f);
    float want = math::clamp(1.9f * wrap(yawTo(to - r.m_position) - r.m_yaw), -most, most);
    want += 0.10f * hangs + 0.05f * ends * std::sin(3.1f * r.m_clock); // it pulls to the side with less wing
    m_turning = math::damp(m_turning, want, 2.6f, dt);
    r.m_yaw = wrap(r.m_yaw + m_turning * dt);
    m_speed = math::damp(m_speed, speed, 0.9f, dt);
    // As high as it likes over the highest it will come to soon, wall or roof.
    float floor = -1.0e9f;
    for (const float s : {0.0f, 0.6f, 1.2f, 1.9f}) floor = std::max(floor, over(c, r.m_position + yawForward(r.m_yaw + 0.5f * m_turning * s) * (m_speed * s) + vec3(0, 25, 0)));
    // It can't stop for another one in the air: it goes over it, and of two alike the one with the higher number does.
    for (const Mate& m : c.crew) {
        if (m.id == r.m_id || !m.flies || m.dead) continue;
        const vec3 off = flat(r.m_position - m.at), closing = flat(r.m_velocity - m.velocity);
        const float when = math::clamp(-glm::dot(off, closing) / std::max(glm::dot(closing, closing), 0.01f), 0.0f, 2.2f);
        const bool mine = std::abs(r.m_position.y - m.at.y) > 1.0f ? r.m_position.y > m.at.y : r.m_id > m.id;
        if (mine && glm::length(off + closing * when) < 2.0f + m.radius + 1.0f) floor = std::max(floor, m.at.y + 3.0f - t.high * (m_out > 0 ? 0.75f : 1.0f));
    }
    m_floor = floor > m_floor ? math::damp(m_floor, floor, 4.0f, dt) : math::damp(m_floor, floor, 0.7f, dt);
    const float high = m_floor + t.high * (m_out > 0 ? 0.75f : 1.0f) + 0.5f * std::sin(0.6f * r.m_clock + static_cast<float>(r.m_id));
    const float up = math::clamp(1.1f * (high - r.m_position.y), -3.5f, 0.55f * m_speed);
    const float was = m_climb;
    m_climb = math::damp(m_climb, up, 2.2f, dt);
    r.m_velocity = yawForward(r.m_yaw) * m_speed + vec3(0, m_climb, 0);
    r.m_position += r.m_velocity * dt;
    const float shakes = m_out > 0 ? 0.03f * std::sin(17.0f * r.m_clock) : 0.0f;
    const float roll = std::atan(m_speed * m_turning / 9.81f) + 0.22f * hangs + shakes;
    const float before = r.m_roll;
    r.m_roll = math::damp(r.m_roll, roll, 4.5f, dt);
    r.m_pitch = math::damp(r.m_pitch, 0.9f * std::atan2(m_climb, m_speed) + 0.05f + 0.03f * (dt > 0.0f ? (m_climb - was) / dt : 0.0f), 4.0f, dt);
    m_ail = math::damp(m_ail, dt > 0.0f ? math::clamp(0.45f * (roll - before) * 4.5f, -1.0f, 1.0f) : 0.0f, 12.0f, dt);
}

void Gannet::bombs(Robot& r, RobotContext& c, float dt) {
    const GannetTuning& t = c.tuning->gannet;
    if (m_bay < 0.99f || m_dropped >= kBombs) return;
    const vec3 way = yawForward(r.m_yaw), chest = c.playerThen.feet;
    const float fall = std::sqrt(2.0f * std::max(r.m_position.y - chest.y, 1.0f) / 9.81f), ahead = glm::dot(flat(chest - r.m_position), way);
    if (r.m_warn > 0.0f) {
        r.m_warn = std::max(r.m_warn - dt, 1.0e-3f);
        r.m_charge = 1.0f - r.m_warn / std::max(t.warning, 0.01f);
        if (r.m_warn > 2.0e-3f || ahead > m_speed * (fall + 2.5f * t.gap)) return;
        r.m_warn = r.m_charge = 0.0f;
        m_drops = 0.0f;
        ++r.m_bursts;
    }
    for (m_drops -= dt; m_dropped < kBombs && m_drops <= 1.0e-4f; m_drops += t.gap) {
        const std::string n = std::to_string(hung(m_dropped) + 1);
        ++m_dropped;
        if (broken(r, "part_bomb_" + n)) continue;
        const vec3 from = place(*c.world, "bomb_" + n), under = from + flat(r.m_velocity) * std::sqrt(2.0f * std::max(from.y - over(c, from), 0.5f) / 9.81f);
        const vec3 to(under.x, over(c, vec3(under.x, from.y, under.z)), under.z);
        c.drop(from, to, std::max(std::sqrt(2.0f * std::max(from.y - to.y, 0.5f) / 9.81f), 0.6f), t.bombDamage, t.bombRadius);
        r.emit(c, Fx::Lob, from, -math::kUp);
        m_climb += 0.25f; // it is that much lighter
    }
}

void Gannet::step(Robot& r, RobotContext& c, float dt) {
    const GannetTuning& t = c.tuning->gannet;
    if (r.m_crippled) {
        r.m_clock += dt;
        crashes(r, c);
        if (falls(r, c, {r.m_pitch > -0.55f ? -0.5f : 0.0f, 0.35f * m_side, 0.0f}, kBelly, dt)) {
            r.m_body.core = 0.0f;
            r.die(c);
            r.m_landed = 0.01f;
            m_down = true;
            r.emit(c, r.m_position.y < c.water() + 0.3f ? Fx::Splash : Fx::RobotFall, r.m_position);
        }
        return pose(r, c, dt);
    }
    m_time += dt;
    m_rest -= dt;
    const bool seen = senses(r, c, {t.sees, 240.0f, 14.0f}, dt) > 0.0f;
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c), does(Does::Circles);
    if (was != Mood::Hostile && r.m_mood == Mood::Hostile) m_rest = std::max(m_rest, 1.5f);
    const vec3 mid(r.m_home.centre().x, 0.0f, r.m_home.centre().z), you = r.m_lastSeen;
    const float widest = 0.5f * std::min(r.m_home.max.x - r.m_home.min.x, r.m_home.max.y - r.m_home.min.y);
    const vec3 to = flat(you - r.m_position);
    const float away = glm::length(to), off = std::abs(wrap(yawTo(to) - r.m_yaw)), speed = cruises(r, t);
    if (r.m_mood == Mood::Working) flies(r, c, round(r, mid, math::clamp(0.75f * widest, 12.0f, 26.0f)), 0.8f * t.turns, speed, dt);
    else if (r.m_mood != Mood::Hostile) flies(r, c, round(r, r.m_mood == Mood::Searching ? looksForYou(r, c, 16.0f, dt) : you, 15.0f), t.turns, 0.75f * speed, dt);
    else switch (m_does) {
    case Does::Circles:
        flies(r, c, round(r, you, 26.0f), t.turns, speed, dt);
        if (m_rest <= 0.0f && m_dropped == 0 && r.m_unseen < 2.5f) does(Does::Comes);
        break;
    case Does::Comes: { // it needs room to line up, and time for the warning and the fall
        flies(r, c, you, t.turns, speed, dt);
        const float room = 0.92f * speed * (std::sqrt(2.0f * std::max(r.m_position.y - you.y, 1.0f) / 9.81f) + 2.5f * t.gap + t.warning + 0.15f);
        if (away < room && (off > 0.35f || m_time > 1.0f)) does(Does::Out);
        else if (off < 0.14f && away < room + 14.0f && away > room && seen && c.mayAttack(r.m_position)) {
            does(Does::Runs);
            r.m_warn = std::max(t.warning, 0.01f);
            r.emit(c, Fx::LarkWarning, r.m_position);
        }
        break;
    }
    case Does::Runs:
        flies(r, c, m_dropped > 0 || r.m_warn <= 2.0e-3f ? r.m_position + 20.0f * yawForward(r.m_yaw) : c.playerThen.feet + 0.8f * flat(c.playerThen.velocity), 0.35f * t.turns, 0.92f * speed, dt);
        bombs(r, c, dt);
        if (m_dropped >= kBombs || (m_dropped == 0 && m_time > 0.8f && glm::dot(to, yawForward(r.m_yaw)) < 0.0f) || m_time > 7.0f) {
            r.m_warn = r.m_charge = 0.0f;
            m_rest = t.every * c.random(0.8f, 1.15f);
            does(Does::Out);
        }
        break;
    case Does::Out:
        flies(r, c, r.m_position + yawForward(r.m_yaw) * 30.0f, t.turns, speed, dt);
        if (m_time > 1.2f && (away > 42.0f || m_time > 4.0f)) {
            m_side = c.random(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
            does(Does::Circles);
        }
        break;
    }
    const bool open = m_does == Does::Runs && r.m_mood == Mood::Hostile;
    m_bay = math::saturate(m_bay + (open ? dt / 0.35f : -dt / 0.7f));
    if (m_dropped > 0 && m_bay <= 0.0f) { // it takes a while to bring up the next six
        m_loads += dt;
        if (m_loads > 1.5f) m_dropped = 0, m_loads = 0.0f, m_rack = 0.0f;
    }
    lampFor(r, c);
    pose(r, c, dt);
}

void Gannet::crashes(Robot& r, RobotContext& c) {
    m_climb = r.m_velocity.y;
    m_speed = glm::length(flat(r.m_velocity));
    // It rolls towards the side with nothing to hold it up.
    const float hangs = (r.lost(m_fans[0]) || r.lost(m_ends[0]) ? 1.0f : 0.0f) - (r.lost(m_fans[1]) || r.lost(m_ends[1]) ? 1.0f : 0.0f);
    r.m_roll += (hangs != 0.0f ? 1.1f * hangs : 0.5f * m_side) * (1.0f / 60.0f);
    (void)c;
}

void Gannet::pose(Robot& r, RobotContext& c, float dt) {
    World& w = *c.world;
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
    w.get<Transform>(joint("body")).rotation = turnX(r.m_pitch) * turnZ(r.m_roll);
    const bool on = !r.m_dead && !r.m_crippled;
    r.m_fanTurn = wrap(r.m_fanTurn + (r.m_dead ? 0.0f : 62.0f) * dt);
    m_flap = math::damp(m_flap, m_bay > 0.0f && m_does == Does::Runs ? 0.45f : math::clamp(0.05f * m_climb, -0.12f, 0.25f), 4.0f, dt);
    for (size_t i = 0; i < 2; ++i) {
        const std::string s = kSides[i];
        const float side = i == 0 ? 1.0f : -1.0f;
        if (!r.lost(m_fans[i])) w.get<Transform>(joint("fan" + s)).rotation = glm::angleAxis(side * r.m_fanTurn, m_fanAxis[i]);
        w.get<Transform>(joint("flap" + s)).rotation = glm::angleAxis(m_flap, m_flapAxis[i]);
        w.get<Transform>(joint("ail" + s)).rotation = glm::angleAxis(-0.33f * side * m_ail, m_ailAxis[i]);
        w.get<Transform>(joint("door" + s)).rotation = turnZ(-side * math::radians(100.0f) * smooth(math::saturate(1.6f * m_bay)));
        if (on && !r.lost(m_fans[i])) glows(r, c, "weak_motor" + s, kAmber, 4.5f + 1.2f * std::sin(r.m_clock * 5.0f + side));
    }
    if (on && !r.lost(m_jet)) glows(r, c, "weak_jet", kJet, 7.0f + 1.5f * std::sin(31.0f * r.m_clock) + 0.3f * m_speed);
    const float turn = math::radians(60.0f) * static_cast<float>(std::min(m_dropped, kBombs - 1));
    m_rack = dt > 0.0f ? math::damp(m_rack, turn, 26.0f, dt) : m_rack;
    Transform& rack = w.get<Transform>(joint("rack"));
    rack.position = restOf("rack") - vec3(0, kLowers * smooth(math::saturate(2.5f * m_bay - 1.5f)), 0);
    rack.rotation = turnZ(m_rack);
    if (auto* model = w.tryGet<RobotModel>(r.m_root))
        for (int k = 0; k < kBombs; ++k) {
            const std::string n = std::to_string(hung(k) + 1);
            if (isOff("part_bomb_" + n)) continue;
            for (const char* piece : {"part_bomb_", "glow_bomb_"}) model->hide(piece + n, k < m_dropped);
            glows(r, c, "glow_bomb_" + n, kRed, m_does == Does::Runs ? 6.0f + (std::fmod(r.m_clock, 0.16f) < 0.08f ? 12.0f : 0.0f) : 1.0f);
        }
    aimRams(w);
}

// --- Coming apart ----------------------------------------------------------------------------

void Gannet::loses(Robot& r, RobotContext& c, int part) {
    const std::string name = r.m_body.parts[static_cast<size_t>(part)].name;
    const vec3 back = -r.m_lastPush;
    Off off;
    off.meshes = off.parts = {name};
    off.push = 0.8f * r.m_velocity + back + vec3(0, 0.8f, 0);
    int engine = 0;
    for (size_t i = 0; i < 2; ++i) {
        const std::string s = kSides[i];
        const float side = i == 0 ? -1.0f : 1.0f;
        const vec3 out = yawRight(r.m_yaw) * side;
        if (part == m_fans[i]) {
            engine = 1;
            off.on = joint("fan" + s);
            off.parts = {name, "weak_motor" + s};
            off.how = Tear::Twist;
            off.push = 0.6f * r.m_velocity + vec3(0, 4.0f, 0) + out;
            off.spin = {0, 14.0f * side, 2.0f};
            off.now = true;
            r.m_roll -= 0.30f * side;
            glows(r, c, "weak_motor" + s, kAmber, 0.0f);
        } else if (part == m_ends[i]) {
            off.on = joint("outer" + s);
            off.meshes = {name, "part_ail" + s, "part_jack_ail" + s + "0", "part_rod_ail" + s + "0", "part_store" + s};
            off.parts = {name, "part_store" + s};
            off.how = Tear::Droop;
            off.push = 0.45f * r.m_velocity + 2.8f * out + vec3(0, 1.5f, 0);
            off.spin = {1.0f, 0.0f, -5.0f * side};
            r.m_roll -= 0.35f * side;
        } else if (part == m_doors[i]) off.on = joint("door" + s), off.push -= vec3(0, 1.5f, 0);
        else if (part == m_stores[i]) off.on = joint("store" + s), off.push = 0.8f * r.m_velocity + out;
        else if (name == "plate_wing" + s) off.on = joint("wing" + s), off.push = 0.7f * r.m_velocity - vec3(0, 1.0f, 0);
    }
    if (part == m_jet) {
        engine = 1;
        off.on = joint("jet");
        off.meshes = {"part_jet", "weak_jet"};
        off.parts = {"part_jet", "weak_jet"};
        off.push = 0.5f * r.m_velocity - 3.0f * yawForward(r.m_yaw) + vec3(0, 1.0f, 0);
        off.now = true;
        r.m_pitch += 0.15f;
    }
    if (name.starts_with("part_bomb_")) { // it goes off where it hangs, and takes the doors with it
        const std::string n = name.substr(10);
        off.on = joint("bomb_" + n);
        off.meshes = {name, "glow_bomb_" + n};
        off.now = true;
        const vec3 at = place(*c.world, "bomb_" + n);
        if (c.fx) c.fx->push_back({Fx::RocketBurst, at, -math::kUp, 0, 1.6f});
        takeOff(r, c, off);
        r.m_body.core = std::min(r.m_body.core, std::max(r.m_body.core - 150.0f, 1.0f)); // the next bullet does the rest
        m_climb += 2.0f;
        r.m_roll += c.random(-0.4f, 0.4f);
        for (const int d : m_doors)
            if (!r.lost(d) && !r.m_dead) {
                r.m_body.parts[static_cast<size_t>(d)].broken = true;
                loses(r, c, d);
            }
        return;
    }
    if (off.on != kNullEntity) takeOff(r, c, off);
    m_out += engine;
    if (engine == 0 || m_out < 2 || r.m_crippled || r.m_dead) return;
    breaksOff(r, c);
    r.m_crippled = true;
}

void Gannet::dies(Robot& r, RobotContext& c) {
    breaksOff(r, c);
    r.m_crippled = true;
}

void Gannet::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.7f)) : 0.0f);
    for (const char* piece : {"weak_motor_L", "weak_motor_R", "weak_jet"}) glows(r, c, piece, kAmber, std::max(5.0f - 3.0f * t, 0.0f));
    m_bay = std::max(m_bay - dt, 0.0f);
    if (!m_down) {
        crashes(r, c);
        if (falls(r, c, {r.m_pitch > -0.55f ? -0.5f : 0.0f, 0.35f * m_side, 0.0f}, kBelly, dt)) {
            m_down = true;
            r.m_landed = std::max(t, 0.01f);
            r.emit(c, r.m_position.y < c.water() + 0.3f ? Fx::Splash : Fx::RobotFall, r.m_position);
        }
    } else { // it ploughs on, on its belly, and turns as it goes
        const float since = t - r.m_landed, fast = glm::length(flat(r.m_velocity));
        if (since < 0.02f + dt) // the end of the wing that touched first
            for (size_t i = 0; i < 2; ++i)
                if (!r.lost(m_ends[i]) && (r.m_roll > 0.0f) == (i == 0) && std::abs(r.m_roll) > 0.25f) {
                    r.m_body.parts[static_cast<size_t>(m_ends[i])].broken = true;
                    loses(r, c, m_ends[i]);
                }
        vec3 next = r.m_position + flat(r.m_velocity) * dt;
        if (fast > 0.2f)
            if (const RayHit hit = c.physics->raycast(Ray{r.m_position + vec3(0, 0.2f, 0), flat(r.m_velocity) / fast}, 1.6f + fast * dt, kLayerWorld); hit && hit.normal.y < 0.6f) r.m_velocity = vec3(0.0f), next = r.m_position;
        const float ground = over(c, next + vec3(0, 0.6f, 0));
        r.m_position = {next.x, math::damp(r.m_position.y, (c.water() > c.groundAt(next, ground) + 0.4f ? c.water() - 0.2f : ground + 0.45f * std::exp(-2.2f * since) * std::abs(std::sin(5.5f * since))) + kBelly, 14.0f, dt), next.z};
        r.m_velocity = flat(r.m_velocity) * std::max(1.0f - 1.2f * dt, 0.0f);
        r.m_yaw = wrap(r.m_yaw + 0.14f * fast * m_side * dt);
        r.m_pitch = math::damp(r.m_pitch, 0.02f + 0.02f * fast * std::sin(23.0f * t), 9.0f, dt);
        r.m_roll = math::damp(r.m_roll, 0.05f * m_side + 0.012f * fast * std::sin(17.0f * t), 9.0f, dt);
        for (const float thud : {0.55f, 1.12f, 1.65f}) // it comes down again, less each time
            if (since >= thud && since - dt < thud && fast > 1.0f && c.fx) c.fx->push_back({Fx::RobotStep, r.m_position, math::kUp, static_cast<int>(r.m_kind), 1.2f - 0.5f * thud});
        if (since > 2.2f && fast < 0.6f) r.m_finished = true;
    }
    pose(r, c, dt);
}

} // namespace wl
