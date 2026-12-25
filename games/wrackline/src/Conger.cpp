// The Conger: an eel of six sections on ten screws. It bores along flat on the ground, sinks in where that is soft,
// comes round you and bites, with an arc between its jaws; between two bites the guns on its back fire. The joints
// are what to shoot at: a broken one cuts off everything behind it, screws and guns and all, and what is left goes
// on, slower. Behind its head it has only one joint to lose.
#include "MachineParts.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413), kArc = color::hex(0xbfe4ff);
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }

constexpr size_t kPoints = 7;     // its joints: the neck, those between the sections, the tail and the end of it
constexpr std::array<float, 6> kLong{0.74f, 0.72f, 0.66f, 0.60f, 0.478f, 0.30f}; // m from one to the next
constexpr std::array<float, 6> kSag{0.0f, 0.0f, 0.005f, 0.023f, 0.047f, 0.073f}; // m each hangs lower than the neck, as built
constexpr std::array<float, 5> kLead{0.176f, 0.176f, 0.167f, 0.157f, 0.145f};    // m a pair of screws bores in a turn
constexpr float kNeck = 1.55f;    // m the neck is in front of the middle of the model
constexpr float kAhead = 0.35f;   // m the neck is in front of what drives it
constexpr float kSink = 0.088f, kDeep = 0.36f; // m it stands in the ground, and when it dives
constexpr float kBends = 0.72f;   // radians from one section to the next at most

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
std::string num(size_t i) { return std::to_string(i); }
} // namespace

class Conger : public MachineOf<Conger> {
public:
    void step(Robot& r, RobotContext& c, float dt) override;
    void loses(Robot& r, RobotContext& c, int part) override;
    void dies(Robot& r, RobotContext& c) override;
    void shutsDown(Robot& r, RobotContext& c, float dt) override;
    void poseNow(Robot& r, RobotContext& c) override { takesGun(r, m_now), pose(r, c, 0.0f); }
    PartKind kindOf(const std::string& part, PartKind kind) const override { return part.starts_with("weak_joint") ? PartKind::Part : kind; }
    bool weak(int part) const override { return part >= 0 && std::find(m_joints.begin(), m_joints.end(), part) != m_joints.end(); }
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, 0.55f, 0) + yawForward(r.m_yaw) * 0.6f; }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw); }
    bool threatens(const Robot&) const override { return m_does == Does::Rears || m_does == Does::Bites; }
    bool busy(const Robot& r) const override { return threatens(r) || m_gun.busy(r); }
    void breaksOff(Robot& r, RobotContext&) override { m_gun.stops(r); if (m_does != Does::Hunts) does(Does::Hunts); }
    float hull() const override { return 0.45f; }
    const char* doing() const override {
        constexpr const char* names[] = {"circles", "comes in", "rears up", "bites", "draws off"};
        return names[static_cast<int>(m_does)];
    }

protected:
    float health(const std::string& part, const Tuning& tuning) const override {
        const CongerTuning& t = tuning.conger;
        return part == "core" ? t.core : part.starts_with("part_jaw") ? t.jaw : part == "weak_joint_1" ? 2.0f * t.joint : part.starts_with("weak_joint") ? t.joint
             : part.starts_with("part_screw") ? t.screw : part.starts_with("part_gun") ? t.gun : t.tail;
    }
    Chassis* chassis() override { return &m_way.drive; }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Does { Hunts, Comes, Rears, Bites, Off_ };
    void does(Does d) { m_does = d, m_time = 0.0f; }
    size_t length() const { // sections that are still its own
        for (size_t k = 0; k < 5; ++k)
            if (m_cut[k]) return k;
        return 5;
    }
    float pace(const Robot& r) const;
    bool bites(const Robot& r) const { return !r.lost(m_jaws[0]) || !r.lost(m_jaws[1]); }
    bool soft(RobotContext& c, const vec3& p) const;
    void takesGun(Robot& r, int which);
    void fights(Robot& r, RobotContext& c, float dt, bool sees);
    void follows(Robot& r, RobotContext& c, float dt);
    void pose(Robot& r, RobotContext& c, float dt);

    Driver m_way;
    MachineGun m_gun;
    std::array<int, 5> m_joints{};
    std::array<int, 10> m_screws{};
    std::array<int, 2> m_jaws{}, m_guns{};
    std::array<Entity, 2> m_turrets{}, m_barrels{};
    std::array<vec3, 2> m_gunRest{};
    int m_tail = -1;
    // --- kept ---
    std::array<vec3, kPoints> m_at{}, m_speed{}; // its joints, on the ground; how fast what was cut off still slides
    std::array<bool, 5> m_cut{};
    std::array<float, 5> m_turns{}, m_rolls{};   // of each pair of screws; and how each section lies
    Does m_does = Does::Hunts;
    float m_time = 0.0f, m_rest = 2.0f, m_sink = 0.0f, m_rear = 0.0f, m_open = 0.0f, m_arc = 0.0f, m_side = 1.0f, m_look = 0.0f, m_stir = 0.0f, m_prop = 0.0f, m_flinch = 0.0f;
    int m_now = 0;       // the gun that fires
    vec2 m_other{0.0f};  // how the other one stands
    bool m_hit = false;
};
std::shared_ptr<Automaton> makeConger() { return std::make_shared<Conger>(); }

void Conger::built(Robot& r, RobotContext& c) {
    for (size_t k = 0; k < 5; ++k) {
        m_joints[k] = part(r, "weak_joint_" + num(k + 1));
        m_screws[2 * k] = part(r, "part_screw_" + num(k + 1) + "L"), m_screws[2 * k + 1] = part(r, "part_screw_" + num(k + 1) + "R");
    }
    m_jaws = {part(r, "part_jaw_L"), part(r, "part_jaw_R")};
    m_guns = {part(r, "part_gun_A"), part(r, "part_gun_B")};
    m_tail = part(r, "part_tail");
    m_turrets = {joint("turret_A"), joint("turret_B")};
    m_barrels = {joint("gun_A"), joint("gun_B")};
    m_gunRest = {restOf("gun_A"), restOf("gun_B")};
    m_way.build(r, *c.world, 0.22f, 0.30f, 0.4f);
    m_side = r.m_id % 2 ? 1.0f : -1.0f;
    vec3 at = r.m_position + yawForward(r.m_yaw) * kAhead;
    for (size_t i = 0; i < kPoints; ++i) {
        m_at[i] = onGround(c, at, r.m_position);
        if (i < kLong.size()) at -= yawForward(r.m_yaw) * kLong[i];
    }
    takesGun(r, 0);
    pose(r, c, 0.0f);
}

void Conger::keep(Keeper& k) {
    m_way.keep(k);
    m_gun.keep(k);
    for (size_t i = 0; i < kPoints; ++i) k(("at" + num(i)).c_str(), m_at[i]), k(("speed" + num(i)).c_str(), m_speed[i]);
    for (size_t i = 0; i < 5; ++i) {
        k(("cut" + num(i)).c_str(), m_cut[i]);
        k(("turns" + num(i)).c_str(), m_turns[i]);
        k(("rolls" + num(i)).c_str(), m_rolls[i]);
    }
    k.pick("does", m_does, 5);
    k("time", m_time);
    k("rest", m_rest);
    k("sink", m_sink);
    k("rear", m_rear);
    k("open", m_open);
    k("arc", m_arc);
    k("side", m_side);
    k("look", m_look);
    k("stir", m_stir);
    k("flinch", m_flinch);
    k("prop", m_prop);
    k("now", m_now, 0, 1);
    k("otherRound", m_other.x);
    k("otherUp", m_other.y);
    k("hit", m_hit);
}

void Conger::takesGun(Robot& r, int which) {
    if (which != m_now) {
        std::swap(r.m_turretYaw, m_other.x);
        std::swap(r.m_gunPitch, m_other.y);
    }
    m_now = which;
    const auto i = static_cast<size_t>(which);
    m_gun.turret = m_turrets[i];
    m_gun.gun = m_barrels[i];
    m_gun.mouths = which == 0 ? std::vector<Entity>{joint("muzzle_AL"), joint("muzzle_AR")} : std::vector<Entity>{joint("muzzle_B")};
    r.m_gun = m_gun.gun;
    r.m_muzzle = m_gun.mouths[0];
}

// As fast as the screws it has left bore.
float Conger::pace(const Robot& r) const {
    float turning = 0.0f;
    for (size_t k = 0; k < 2 * length(); ++k) turning += r.lost(m_screws[k]) ? 0.0f : 0.1f;
    return 0.32f + 0.68f * turning;
}

bool Conger::soft(RobotContext& c, const vec3& p) const {
    if (!c.tide) return false; // the yard is concrete
    const float bare = c.groundAt(p, 1.0e6f);
    const RayHit hit = c.physics->raycast(Ray{p + vec3(0, 0.8f, 0), vec3(0, -1, 0)}, 2.0f, kLayerWorld);
    return std::abs(bare - p.y) < 0.12f && (!hit || std::abs(hit.point.y - bare) < 0.12f);
}

void Conger::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const CongerTuning& t = c.tuning->conger;
    const float fast = t.speed * pace(r) * (1.0f - 0.8f * m_flinch);
    const vec3 you = r.m_lastSeen, mouth = r.m_position + yawForward(r.m_yaw) * (kAhead + 0.7f);
    const float away = flatDistance(r.m_position, you), gap = flatDistance(mouth, c.player.feet);
    m_time += dt;
    m_rest -= dt;
    const bool shootsNow = m_does == Does::Hunts || m_does == Does::Off_;
    // Its guns, one after the other.
    std::array<bool, 2> has{};
    for (size_t i = 0; i < 2; ++i) has[i] = !r.lost(m_guns[i]);
    if (!m_gun.busy(r)) {
        const int other = 1 - m_now;
        if (!has[static_cast<size_t>(m_now)] && has[static_cast<size_t>(other)]) takesGun(r, other);
        else if (has[static_cast<size_t>(other)] && m_gun.fired % 2 == 1 && m_gun.rest > 0.0f) ++m_gun.fired, takesGun(r, other);
    }
    if (has[static_cast<size_t>(m_now)]) {
        MachineGun::Numbers n;
        n.turns = 150.0f, n.up = 60.0f, n.down = 6.0f, n.round = 160.0f;
        n.warning = t.gunWarning, n.burstTime = 0.7f, n.every = 0.5f * t.burstEvery, n.shots = t.shots, n.damage = t.damage, n.spread = 1.3f, n.far = 26.0f;
        const int before = r.m_bursts;
        m_gun.step(r, c, n, sees, shootsNow && m_sink < 0.3f, dt);
        if (r.m_bursts != before) m_gun.fired = 2 * (m_gun.fired / 2) + 1;
    }
    switch (m_does) {
    case Does::Hunts: { // round you, never still
        const vec3 out = r.m_position - you;
        const float a = std::atan2(out.z, out.x) + m_side * 0.8f, far = 7.5f;
        const vec3 to = r.within(c, you + vec3(std::cos(a), 0.0f, std::sin(a)) * far, 1.0f, you);
        m_way.go(r, c, to, 0.72f * fast);
        if (std::abs(m_way.drive.speed()) < 0.4f && m_time > 1.0f) m_side = -m_side, m_time = 0.2f;
        if (bites(r) && m_rest <= 0.0f && r.m_unseen < 1.5f && !m_gun.busy(r)) does(Does::Comes);
        break;
    }
    case Does::Comes:
        m_way.go(r, c, sees ? c.player.feet : you, fast);
        if (gap < t.reach + 1.1f && sees && c.mayAttack(r.m_position)) {
            does(Does::Rears);
            m_gun.stops(r);
            r.emit(c, Fx::PulseCharge, place(*c.world, "muzzle_arc"));
        } else if (m_time > 6.0f || (r.m_unseen > 2.0f && away < 2.0f)) does(Does::Hunts), m_rest = 1.5f;
        break;
    case Does::Rears: // up, its jaws open and spitting; it still turns to you, but slowly
        m_way.drive.stop();
        m_way.drive.turn(math::clamp(3.0f * wrap(yawTo(c.playerThen.feet - r.m_position) - r.m_yaw), -1.5f, 1.5f));
        if (m_time >= std::max(t.warning, 0.6f)) {
            does(Does::Bites);
            m_hit = false;
            r.emit(c, Fx::Melee, mouth);
        }
        break;
    case Does::Bites: { // straight on, as far as it goes
        if (flatDistance(m_at[0], c.player.feet) > 1.35f) m_way.go(r, c, r.m_position + yawForward(r.m_yaw) * 3.0f, 1.5f * t.speed);
        else m_way.drive.stop(); // its jaws are on you
        const vec3 to = c.player.feet - mouth;
        if (!m_hit && glm::length(vec2(to.x, to.z)) < 0.95f && std::abs(to.y) < 1.1f && (glm::dot(to, yawForward(r.m_yaw)) > -0.5f)) {
            m_hit = true;
            const float jaws = (r.lost(m_jaws[0]) ? 0.0f : 0.5f) + (r.lost(m_jaws[1]) ? 0.0f : 0.5f);
            c.hurtPlayer(t.bite * jaws, mouth);
            r.emit(c, Fx::RobotPulse, place(*c.world, "muzzle_arc"));
            ++r.m_bursts;
        }
        if (m_time > 0.42f || (m_hit && m_time > 0.15f)) {
            does(Does::Off_);
            m_rest = t.every * c.random(0.85f, 1.25f);
            m_side = wrap(yawTo(c.player.feet - r.m_position) - r.m_yaw) > 0.0f ? -1.0f : 1.0f; // away on the side you are not
        }
        break;
    }
    case Does::Off_: { // on past you and away
        const vec3 from = c.player.feet - m_at[0]; // not through you: its head goes round first
        if (c.player.alive && glm::length(flat(from)) < 1.7f && std::abs(from.y) < 1.2f && std::abs(wrap(yawTo(from) - r.m_yaw)) < 0.9f && m_time < 1.0f) {
            m_way.drive.stop();
            m_way.drive.turn(2.6f * m_side);
            break;
        }
        const vec3 past = r.m_position + yawForward(r.m_yaw + 0.9f * m_side) * 4.0f;
        m_way.go(r, c, r.within(c, past, 1.0f, r.m_position), 0.9f * fast);
        if (m_time > 1.1f) does(Does::Hunts);
        break;
    }
    }
}

// Every joint goes where the one before it was, more or less, as far behind it as the section is long.
void Conger::follows(Robot& r, RobotContext& c, float dt) {
    const size_t own = length();
    const float lunge = m_does == Does::Bites ? std::sin(math::kPi * math::saturate(m_time / 0.42f)) : 0.0f;
    const float run = math::saturate(std::abs(m_way.drive.speed()) / 3.0f), wave = r.m_dead ? 0.0f : 0.07f * run * std::sin(3.2f * r.m_clock);
    const std::array<vec3, kPoints> before = m_at;
    m_at[0] = onGround(c, r.m_position + yawForward(r.m_yaw) * (kAhead + 0.16f * lunge) + yawRight(r.m_yaw) * wave, r.m_position);
    float ahead = r.m_yaw;
    const auto pulls = [&](size_t i, float most) { // point i behind point i - 1
        vec3 d = m_at[i - 1] - m_at[i];
        d.y = 0.0f;
        const float now = glm::length(d) > 1.0e-4f ? yawTo(d) : ahead;
        const float yaw = ahead + math::clamp(wrap(now - ahead), -most, most);
        vec3 at = m_at[i - 1] - yawForward(yaw) * kLong[i - 1];
        // Its side goes round your legs, not through them.
        if (const vec3 you = flat(c.player.feet - m_at[i - 1]); c.player.alive && std::abs(c.player.feet.y - at.y) < 1.0f && glm::length(you) < kLong[i - 1] + 0.5f) {
            const vec3 along = -yawForward(yaw), out = you - along * math::clamp(glm::dot(you, along), 0.0f, kLong[i - 1]);
            const float off = glm::length(out);
            if (off > 0.02f && off < 0.48f) at = m_at[i - 1] + glm::normalize(along * kLong[i - 1] - out / off * std::min(2.0f * (0.48f - off), 0.5f)) * kLong[i - 1];
        }
        m_at[i] = onGround(c, at, m_at[i - 1]);
        ahead = yawTo(m_at[i - 1] - at);
    };
    const size_t last = own == 5 ? kPoints - 1 : own; // the last point that is still its own
    for (size_t i = 1; i <= last; ++i) pulls(i, kBends);
    // What was cut off slides on a little and lies still.
    for (size_t k = own; k < 5; ++k)
        if (m_cut[k]) {
            size_t end = k + 1;
            while (end < 5 && !m_cut[end]) ++end;
            const size_t to = end == 5 ? kPoints - 1 : end;
            for (size_t i = k + 1; i <= to; ++i) {
                m_speed[i] *= std::max(1.0f - 4.0f * dt, 0.0f);
                if (glm::length(m_speed[i]) > 0.02f) m_at[i] = onGround(c, m_at[i] + m_speed[i] * dt, m_at[i]);
            }
        }
    // Its screws turn as fast as their section really moves along itself.
    for (size_t k = 0; k < 5; ++k) {
        const vec3 along = yawForward(yawTo(m_at[k] - m_at[k + 1]));
        const float moved = k < own ? glm::dot(m_at[k + 1] - before[k + 1], along) : 0.0f;
        const float idle = k < own && !r.m_dead && dt > 0.0f && r.m_mood == Mood::Hostile ? 0.25f * dt : 0.0f;
        m_turns[k] = wrap(m_turns[k] + math::clamp(moved, -0.3f, 0.3f) / kLead[k] * math::kTau + idle * math::kTau);
        if (k >= own) m_rolls[k] = math::damp(m_rolls[k], (k % 2 ? 0.34f : -0.40f) * (m_cut[k] ? 1.2f : 0.8f), 5.0f, dt);
    }
}

void Conger::step(Robot& r, RobotContext& c, float dt) {
    const CongerTuning& t = c.tuning->conger;
    const float seen = senses(r, c, {t.sees, 150.0f, 8.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    if (was != Mood::Hostile && r.m_mood == Mood::Hostile) does(Does::Hunts), m_rest = 0.8f, m_gun.rest = 1.2f;
    const float fast = t.speed * pace(r);
    if (m_way.leaves(r, c, fast, hull(), dt)) breaksOff(r, c), m_gun.idles(r, dt);
    else if (r.m_mood == Mood::Hostile) fights(r, c, dt, seen > 0.0f);
    else {
        m_way.rounds(r, c, std::min(t.patrol, fast), 0.7f * fast, dt);
        m_gun.idles(r, dt);
    }
    if (r.stranded()) m_way.drive.stop();
    // Under, wherever the ground lets it: on its way in, and when nobody has woken it.
    const bool under = soft(c, m_at[0]) && soft(c, m_at[2]) && !m_gun.busy(r) && ((m_does == Does::Comes && flatDistance(r.m_position, c.player.feet) > 4.5f) || r.m_mood == Mood::Working || r.m_tide.state() == TideRetreat::State::Leaving) && std::abs(m_way.drive.speed()) > 0.5f;
    m_sink = math::damp(m_sink, under ? 1.0f : 0.0f, under ? 2.2f : 7.0f, dt);
    const bool up = m_does == Does::Rears, open = up || m_does == Does::Comes;
    m_rear = math::damp(m_rear, up ? 1.0f : 0.0f, up ? 9.0f : 16.0f, dt);
    m_open = math::damp(m_open, up ? 1.0f : open ? 0.4f : m_does == Does::Bites ? (m_time < 0.12f ? 1.0f : -1.0f) : 0.0f, m_does == Does::Bites ? 34.0f : 10.0f, dt);
    m_arc = up ? math::saturate(m_time / 0.5f) : m_does == Does::Bites ? 1.0f : math::damp(m_arc, 0.0f, 9.0f, dt);
    m_look = math::damp(m_look, r.m_mood == Mood::Hostile ? math::clamp(wrap(yawTo(r.m_lastSeen - m_at[0]) - r.m_yaw), -0.55f, 0.55f) : 0.30f * std::sin(0.8f * r.m_clock), 6.0f, dt);
    m_way.step(r, c, m_does == Does::Bites ? 20.0f : t.turns, m_does == Does::Bites ? 60.0f : 9.0f, dt);
    m_flinch = math::damp(m_flinch, 0.0f, 3.5f, dt);
    // It never lies through you: what is in front of its face stays there.
    if (const vec3 to = c.player.feet - m_at[0]; c.player.alive && std::abs(to.y) < 1.0f && glm::length(flat(to)) < 0.8f && glm::dot(to, yawForward(r.m_yaw)) > 0.0f)
        r.m_position -= flat(to) / std::max(glm::length(flat(to)), 0.05f) * std::min(0.8f - glm::length(flat(to)), 3.0f * dt);
    follows(r, c, dt);
    m_stir += std::abs(m_way.drive.speed()) * dt;
    if (m_stir > 1.6f) { // it stirs the ground up
        m_stir = 0.0f;
        if (c.fx) c.fx->push_back({Fx::RobotStep, m_at[std::min<size_t>(2, length())], math::kUp, static_cast<int>(r.m_kind), 0.25f + 0.25f * m_sink});
    }
    lampFor(r, c);
    pose(r, c, dt);
}

void Conger::pose(Robot& r, RobotContext& c, float dt) {
    World& w = *c.world;
    const size_t own = length();
    const vec3 rest = m_print->nodes.empty() ? vec3(0.0f) : m_print->nodes[static_cast<size_t>(m_print->find("body"))].at; // its neck
    Transform& root = w.get<Transform>(r.m_root);
    const float sinks = kSink + (kDeep - kSink) * smooth(m_sink);
    // The heads' own way: neck and root look the way the robot does.
    const quat facing = turnY(r.m_yaw);
    root.rotation = facing;
    const std::array<float, 3> lifts{0.34f * m_rear, 0.10f * m_rear, 0.0f}; // it rears: its neck comes up off the ground
    root.position = m_at[0] + vec3(0, 0.045f - sinks + lifts[0], 0) - facing * vec3(0, 0, -kNeck);
    const float snarl = m_arc > 0.05f ? 0.010f * std::sin(r.m_clock * 71.0f) * m_arc : 0.0f;
    w.get<Transform>(joint("head")).rotation = turnY(m_look + snarl + 0.55f * m_flinch * std::sin(24.0f * r.m_clock)) * turnX(0.30f * m_rear + r.m_pitch) * turnZ(r.m_roll);
    // Each section between its joint and the next; where one is cut, it lies where it was left.
    mat4 parent = mat4(1.0f);
    {
        const Transform& body = w.get<Transform>(joint("body"));
        parent = glm::translate(mat4(1.0f), root.position) * glm::mat4_cast(root.rotation) * glm::translate(mat4(1.0f), body.position) * glm::mat4_cast(body.rotation);
    }
    const auto put = [&](Entity e, const vec3& at, const quat& turn) {
        Transform& t = w.get<Transform>(e);
        t.position = vec3(glm::inverse(parent) * vec4(at, 1.0f));
        t.rotation = glm::normalize(glm::inverse(glm::quat_cast(mat3(parent))) * turn);
        parent = glm::translate(mat4(1.0f), at) * glm::mat4_cast(turn);
    };
    for (size_t k = 0; k <= 5; ++k) {
        const float lift = k < own ? lifts[std::min<size_t>(k, 2)] : 0.0f;
        const vec3 d = m_at[k] - m_at[k + 1] + vec3(0, k < own ? lift - lifts[std::min<size_t>(k + 1, 2)] : 0.0f, 0);
        const bool loose = k < 5 ? k >= own : own < 5;
        const float roll = k < 5 ? m_rolls[k] : m_rolls[4];
        const float wag = k == 5 && !loose && !r.m_dead ? 0.16f * std::sin(5.0f * r.m_clock) * math::saturate(std::abs(m_way.drive.speed())) : 0.0f;
        const quat turn = turnY(yawTo(d) + wag) * turnX(std::atan2(d.y, kLong[k])) * turnZ(roll);
        const float low = loose ? kSink + 0.03f : sinks;
        // Its neck is carried a little higher than the rest: the first section comes up to it.
        put(k < 5 ? joint("seg_" + num(k + 1)) : joint("tail"), m_at[k] + vec3(0, rest.y - kSag[k] - low + (k == 0 ? 0.045f : 0.0f) + lift, 0), turn);
        if (k < 5) {
            const float a = m_turns[k];
            w.get<Transform>(joint("screw_" + num(k + 1) + "L")).rotation = turnZ(a);
            w.get<Transform>(joint("screw_" + num(k + 1) + "R")).rotation = turnZ(-a);
        }
    }
    m_prop = wrap(m_prop + (own == 5 && !r.m_dead ? 3.0f + 5.0f * std::abs(m_way.drive.speed()) : 0.0f) * dt);
    w.get<Transform>(joint("prop")).rotation = turnZ(m_prop);
    for (size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0f : -1.0f; // open out, shut in
        const float open = m_open > 0.0f ? math::radians(12.0f) * m_open : math::radians(8.0f) * m_open;
        if (!r.lost(m_jaws[i])) w.get<Transform>(joint(i == 0 ? "jaw_L" : "jaw_R")).rotation = turnY(side * open);
    }
    const auto gun = static_cast<size_t>(m_now), other = 1 - gun;
    m_gun.pose(r, w, m_gunRest[gun], 0.03f, dt);
    if (dt > 0.0f && !r.m_dead) m_other = math::damp(m_other, vec2(0.0f), 2.0f, dt);
    w.get<Transform>(m_turrets[other]).rotation = turnY(m_other.x);
    Transform& idle = w.get<Transform>(m_barrels[other]);
    idle.position = m_gunRest[other], idle.rotation = turnX(m_other.y);
    const float flicker = 0.6f + 0.4f * std::sin(97.0f * r.m_clock) * std::sin(61.0f * r.m_clock);
    glows(r, c, "glow_arc", kArc, r.m_dead || m_does == Does::Rears ? 0.0f : 0.4f + 26.0f * m_arc * flicker);
    if (!r.m_dead)
        for (size_t k = 0; k < own; ++k) glows(r, c, "weak_joint_" + num(k + 1), kAmber, 4.0f + 1.4f * std::sin(4.0f * r.m_clock - 0.9f * static_cast<float>(k)));
    for (size_t k = own; k < 5; ++k) glows(r, c, "weak_joint_" + num(k + 1), kAmber, 0.0f);
}

void Conger::loses(Robot& r, RobotContext& c, int part) {
    const std::string name = r.m_body.parts[static_cast<size_t>(part)].name;
    const vec3 back = -r.m_lastPush;
    for (size_t k = 0; k < 5; ++k) {
        if (part != m_joints[k]) continue;
        const std::string n = num(k + 1);
        Off ring;
        ring.on = joint("seg_" + n);
        ring.meshes = {"part_joint_" + n, "weak_joint_" + n};
        ring.parts = {name};
        ring.push = 1.6f * back + vec3(0, 2.4f, 0);
        ring.now = true;
        takeOff(r, c, ring);
        const size_t was = length();
        m_cut[k] = true;
        if (k >= was) return;
        // Everything behind it is dead weight now: nothing there is worth a bullet, and none of it shoots.
        if (m_gun.busy(r)) m_gun.stops(r);
        std::vector<std::string> parts;
        for (size_t i = k; i < 5; ++i) {
            const std::string s = num(i + 1);
            parts.insert(parts.end(), {"weak_joint_" + s, "part_screw_" + s + "L", "part_screw_" + s + "R", "@seg_" + s});
            if (i == 1) parts.push_back("part_gun_A");
            if (i == 3) parts.push_back("part_gun_B");
        }
        parts.push_back("part_tail");
        for (const std::string& p : parts)
            if (const int at = r.m_body.find(p); at >= 0) r.m_body.parts[static_cast<size_t>(at)].broken = true;
        forget(r, c, parts);
        const vec3 going = m_way.moved();
        for (size_t i = k + 1; i < kPoints; ++i) m_speed[i] = 0.55f * going + 0.5f * back + yawRight(r.m_yaw) * c.random(-0.35f, 0.35f);
        m_flinch = 1.0f; // the whole of it jerks
        r.emit(c, Fx::PartBreak, m_at[k] + vec3(0, 0.3f, 0));
        r.m_disarmed = r.lost(m_guns[0]) && r.lost(m_guns[1]) && !bites(r);
        if (k == 0 && !r.m_dead) r.m_body.core = 0.0f, r.die(c); // a head alone does nothing
        return;
    }
    Off off;
    off.meshes = off.parts = {name};
    off.push = 1.8f * back + vec3(0, 1.8f, 0);
    off.now = true;
    if (part == m_jaws[0] || part == m_jaws[1]) {
        off.on = joint(part == m_jaws[0] ? "jaw_L" : "jaw_R");
        if (!bites(r) && m_does != Does::Hunts) does(Does::Hunts);
    } else if (part == m_guns[0] || part == m_guns[1]) {
        const size_t i = part == m_guns[0] ? 0 : 1;
        off.on = m_barrels[i];
        if (static_cast<size_t>(m_now) == i) m_gun.stops(r);
    } else if (part == m_tail) off.on = joint("tail"), off.meshes = {"part_tail", "part_prop"};
    else off.on = joint(name.substr(5)), off.spin = {0, 0, name.ends_with("L") ? 14.0f : -14.0f}; // a screw, still turning
    r.m_disarmed = r.lost(m_guns[0]) && r.lost(m_guns[1]) && !bites(r);
    takeOff(r, c, off);
}

void Conger::dies(Robot& r, RobotContext& c) {
    m_way.drive.stop();
    m_gun.stops(r);
    r.emit(c, Fx::RobotFall, m_at[0]);
}

void Conger::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.7f)) : 0.0f);
    for (size_t k = 0; k < 5; ++k) glows(r, c, "weak_joint_" + num(k + 1), kAmber, std::max(5.0f - 3.0f * t, 0.0f));
    // It writhes once and goes limp, over on its side.
    const float limp = smooth(math::saturate(t / 1.1f)), jerk = std::exp(-3.0f * t) * std::sin(19.0f * t);
    m_way.step(r, c, 60.0f, 6.0f, dt);
    follows(r, c, dt);
    for (size_t k = 0; k < length(); ++k) m_rolls[k] = (k % 2 ? 0.22f : 0.38f) * m_side * limp + 0.25f * jerk * (k % 2 ? 1.0f : -1.0f);
    m_rear = math::damp(m_rear, 0.35f * std::exp(-2.5f * t), 8.0f, dt);
    m_open = math::damp(m_open, 0.6f, 3.0f, dt);
    m_arc = 0.0f;
    m_sink = math::damp(m_sink, 0.0f, 4.0f, dt);
    r.m_pitch = math::damp(r.m_pitch, -0.10f * limp, 6.0f, dt);
    r.m_roll = 0.45f * m_side * limp + 0.2f * jerk;
    if (r.m_landed == 0.0f && t > 0.9f) r.m_landed = t;
    pose(r, c, dt);
    if (t > 2.4f) r.m_finished = true;
}

} // namespace wl
