// The Lurcher: a hunting dog with a gun on its back. It runs from one place round you to the next and only fires
// when all its feet are planted: that is when it can be hit, and when you have to be behind something. On three
// legs it limps; on two it drags itself over the ground, and still fires. Its amber pack is on its rump.
#include "MachineParts.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413);
constexpr std::array<const char*, 4> kEnds{"FL", "FR", "RL", "RR"};
constexpr std::array<vec2, 4> kCorners{vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(1, 1)}; // right, back
constexpr float kHull = 0.55f;
constexpr float kFlat = 0.27f; // m its middle is over the ground when it lies there

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
} // namespace

class Lurcher : public MachineOf<Lurcher> {
public:
    void step(Robot& r, RobotContext& c, float dt) override;
    void loses(Robot& r, RobotContext& c, int part) override;
    void dies(Robot& r, RobotContext& c) override;
    void shutsDown(Robot& r, RobotContext& c, float dt) override;
    void poseNow(Robot& r, RobotContext& c) override {
        m_way.drive.settleIn(*c.world, *c.physics, r.m_position, r.m_yaw);
        m_way.poseRoot(r, *c.world);
        pose(r, c, 0.0f);
    }
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, m_high + 0.12f, 0) + yawForward(r.m_yaw) * 0.35f; }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw + m_look.x); }
    bool busy(const Robot& r) const override { return m_gun.busy(r); }
    bool rooted(const Robot& r) const override { return m_gun.busy(r) || m_lost >= 2; }
    void breaksOff(Robot& r, RobotContext&) override { m_gun.stops(r), does(Does::Runs); }
    float hull() const override { return kHull; }
    const char* doing() const override { return m_lost >= 2 ? "crawls" : m_does == Does::Plants ? "plants its feet" : m_lost == 1 ? "limps" : "runs"; }

protected:
    Chassis* chassis() override { return &m_way.drive; }
    float health(const std::string& part, const Tuning& tuning) const override {
        const LurcherTuning& t = tuning.lurcher;
        return part == "core" ? t.core : part == "part_head" ? t.head : part == "part_gun" ? t.gun : part.starts_with("part_leg") ? t.leg : t.plate;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Does { Runs, Plants };
    void does(Does d) { m_does = d, m_time = 0.0f; }
    void fights(Robot& r, RobotContext& c, float dt, bool sees);
    void looks(Robot& r, const vec3& at, bool at_, float dt);
    void walks(Robot& r, RobotContext& c, float dt);
    void pose(Robot& r, RobotContext& c, float dt);
    void legOff(Robot& r, RobotContext& c, size_t i, const vec3& push);
    float pace(const LurcherTuning& t) const { return t.speed * (m_lost == 0 ? 1.0f : m_lost == 1 ? t.onThree : m_lost == 2 ? t.onTwo : 0.0f); }

    Driver m_way;
    Legs m_legs;
    MachineGun m_gun;
    std::array<int, 4> m_legParts{};
    int m_head = -1, m_gunPart = -1;
    Entity m_block = kNullEntity;
    Does m_does = Does::Runs;
    int m_lost = 0;
    float m_time = 0.0f, m_side = 1.0f, m_high = 0.82f, m_fast = 0.0f, m_sway = 0.0f, m_bend = 0.0f, m_nod = 0.0f, m_drop = 0.0f, m_blind = 0.0f;
    vec2 m_look{0.0f};   // its head: round, up
    vec2 m_lies{0.0f};   // how it lies, or hangs: nose up, right side up
    vec3 m_goal{0.0f};
};
std::shared_ptr<Automaton> makeLurcher() { return std::make_shared<Lurcher>(); }

void Lurcher::built(Robot& r, RobotContext& c) {
    World& w = *c.world;
    for (size_t i = 0; i < 4; ++i) m_legParts[i] = part(r, std::string("part_leg_") + kEnds[i]);
    m_head = part(r, "part_head");
    m_gunPart = part(r, "part_gun");
    m_gun.turret = joint("turret");
    m_gun.gun = joint("gun");
    m_gun.mouths = {joint("muzzle_L"), joint("muzzle_R")};
    r.m_gun = m_gun.gun;
    r.m_muzzle = m_gun.mouths[0];
    std::vector<Legs::Part> legs;
    for (size_t i = 0; i < 4; ++i) { // a trot: across the corners they step together
        const std::string e = kEnds[i];
        legs.push_back({"leg_" + e, "shank_" + e, "paw_" + e, "", "foot_" + e, i == 0 || i == 3 ? 0.0f : 0.5f});
    }
    m_legs.build(*this, std::move(legs));
    m_way.build(r, w, 0.24f, 0.42f, 0.6f);
    m_block = block(r, c, {0.26f, 0.42f, 0.72f}, {0, 0.62f, -0.05f});
    m_goal = r.m_position;
    m_way.poseRoot(r, w);
    m_legs.stand(c, r.m_position, r.m_yaw);
    pose(r, c, 0.0f);
}

void Lurcher::keep(Keeper& k) {
    m_way.keep(k);
    m_legs.keep(k);
    m_gun.keep(k);
    k.pick("does", m_does, 2);
    k("lost", m_lost, 0, 4);
    k("time", m_time);
    k("side", m_side);
    k("high", m_high);
    k("fast", m_fast);
    k("sway", m_sway);
    k("bend", m_bend);
    k("nod", m_nod);
    k("drop", m_drop);
    k("blind", m_blind);
    k("lookRound", m_look.x);
    k("lookUp", m_look.y);
    k("liesPitch", m_lies.x);
    k("liesRoll", m_lies.y);
    k("goal", m_goal);
}

void Lurcher::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const LurcherTuning& t = c.tuning->lurcher;
    m_time += dt;
    m_blind = sees ? 0.0f : m_blind + dt;
    const float away = flatDistance(r.m_position, r.m_lastSeen);
    const bool armed = !r.lost(m_gunPart), blind = r.lost(m_head), crawls = m_lost >= 2;
    MachineGun::Numbers n;
    n.turns = t.gunTurns, n.up = 40.0f, n.down = 22.0f, n.round = 150.0f;
    n.warning = t.warning, n.burstTime = t.burstTime, n.every = crawls ? 1.6f : 0.1f, n.shots = t.shots, n.damage = t.damage;
    n.spread = t.spread * (blind ? 3.2f : m_lost > 0 ? 1.7f : 1.0f);
    n.follows = 0.22f;
    n.far = 34.0f;
    const float slow = std::abs(m_way.drive.speed());
    const bool planted = (m_does == Does::Plants && slow < 0.35f && m_time > 0.12f) || crawls;
    const int bursts = r.m_bursts;
    if (armed) m_gun.step(r, c, n, sees, planted, dt);
    if (crawls) { // it can only come on
        if (m_lost >= 4 || m_gun.busy(r) || away < 3.0f) m_way.drive.stop();
        else m_way.go(r, c, r.m_lastSeen, pace(t));
        return;
    }
    if (m_does == Does::Plants) {
        m_way.drive.stop();
        const float off = wrap(yawTo(r.m_lastSeen - r.m_position) - r.m_yaw);
        if (!m_gun.busy(r) && slow < 0.6f) m_way.drive.turn(math::clamp(off * 7.0f, -3.4f, 3.4f));
        const bool done = r.m_bursts > bursts ? false : m_time > 0.5f && !m_gun.busy(r) && m_gun.rest > 0.0f;
        if (done || (m_time > 1.4f && !m_gun.busy(r)) || !armed) {
            does(Does::Runs);
            m_side = c.random(0.0f, 1.0f) < 0.7f ? -m_side : m_side;
            m_goal = r.m_position;
        }
        return;
    }
    // Round you, now on this side and now on that; without its gun it only gets in your way.
    const bool there = flatDistance(r.m_position, m_goal) < 1.2f;
    if (there || m_time < dt * 1.5f || (m_blind > 1.0f && m_time > 1.0f)) {
        const vec3 out = glm::normalize(vec3(r.m_position.x - r.m_lastSeen.x, 0.0f, r.m_position.z - r.m_lastSeen.z) + vec3(0, 0, 1.0e-4f));
        std::optional<vec3> best;
        float least = 1.0e9f;
        for (int i = 0; i < 4; ++i) { // where the others are not, and on round them if need be
            const vec3 round = turnY(m_side * c.random(0.5f, 1.1f + 0.3f * static_cast<float>(i))) * out;
            const auto on = c.nav->nearestPoint(r.within(c, r.m_lastSeen + round * t.keeps * c.random(0.85f, 1.15f), 1.0f));
            if (!on || flatDistance(*on, r.m_position) <= 2.5f) continue;
            if (const float cost = crowded(c.crew, r.m_id, *on, *on + vec3(0, 1.0f, 0), r.m_lastSeen, false) + 0.5f * static_cast<float>(i); cost < least) least = cost, best = on;
        }
        m_goal = best ? *best : Driver::spot(r, c, r.m_lastSeen, t.keeps, 2.2f);
        m_blind = 0.0f;
    }
    m_way.go(r, c, m_goal, pace(t));
    if (!armed || !sees || m_time < t.runs * 0.55f) return;
    if (away < 24.0f && (there || m_time > t.runs || (away < 0.75f * t.keeps && m_time > 0.5f * t.runs))) does(Does::Plants);
}

void Lurcher::looks(Robot& r, const vec3& at, bool sees, float dt) {
    vec2 to(0.0f);
    if (sees) {
        const vec3 d = turnY(-r.m_yaw) * (at - r.m_position - vec3(0, m_high, 0));
        to = {math::clamp(yawTo(d), -1.1f, 1.1f), math::clamp(std::atan2(d.y, glm::length(vec2(d.x, d.z))), -0.5f, 0.6f)};
    } else { // nose down, along its way
        to = {0.55f * std::sin(0.9f * r.m_clock) * std::sin(0.37f * r.m_clock), -0.28f + 0.12f * std::sin(1.3f * r.m_clock)};
    }
    m_look = math::damp(m_look, to, 8.0f, dt);
}

void Lurcher::step(Robot& r, RobotContext& c, float dt) {
    const LurcherTuning& t = c.tuning->lurcher;
    const float seen = senses(r, c, {t.sees * (r.lost(m_head) ? 0.55f : 1.0f), 150.0f, 7.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    if (was != Mood::Hostile && r.m_mood == Mood::Hostile) does(Does::Runs), m_goal = r.m_position, m_gun.rest = 0.3f;
    if (m_way.leaves(r, c, pace(t), kHull, dt)) {
        m_gun.idles(r, dt);
    } else if (r.m_mood == Mood::Hostile) {
        fights(r, c, dt, seen > 0.0f);
    } else {
        m_way.rounds(r, c, std::min(t.patrol, pace(t)), 0.6f * pace(t), dt);
        m_gun.idles(r, dt);
    }
    if (r.stranded() || m_lost >= 4) m_way.drive.stop();
    looks(r, r.m_lastSeen + vec3(0, 1.2f, 0), r.m_mood != Mood::Working, dt);
    lampFor(r, c);
    m_way.step(r, c, m_lost >= 2 ? 40.0f : t.turns, 15.0f, dt);
    walks(r, c, dt);
    pose(r, c, dt);
}

// How the body goes along with its legs.
void Lurcher::walks(Robot& r, RobotContext& c, float dt) {
    const LurcherTuning& t = c.tuning->lurcher;
    const float speed = m_way.drive.speed(), gains = dt > 0.0f ? (speed - m_fast) / dt : 0.0f;
    m_fast = speed;
    const bool plants = m_does == Does::Plants && r.m_mood == Mood::Hostile && m_lost < 2;
    Legs::Numbers n;
    n.stride = 0.75f, n.longest = 2.1f, n.full = t.speed;
    n.air = 0.36f, n.fastAir = 0.60f;
    n.lift = 0.15f;
    n.quick = 0.15f;
    n.spread = plants ? 1.55f : 1.0f; // broad, to stand against its gun
    n.curl = 0.9f;
    if (m_lost >= 2) n.lift = 0.10f, n.stride = 0.5f, n.spread = 1.9f;
    const int down = m_legs.step(c, r.m_position, r.m_yaw, m_way.moved(), m_way.turned(), n, dt);
    if (down > 0) {
        m_drop = std::min(m_drop + 0.35f, 1.0f);
        if (std::abs(speed) > 0.5f && c.fx) c.fx->push_back({Fx::RobotStep, r.m_position, math::kUp, static_cast<int>(r.m_kind), 0.25f + 0.2f * math::saturate(std::abs(speed) / t.speed)});
    }
    const float run = math::saturate(std::abs(speed) / t.speed);
    const float high = m_lost >= 2 ? 0.40f : plants ? 0.70f : math::lerp(0.80f, 0.76f, run) - (m_lost == 1 ? 0.05f : 0.0f);
    m_high = math::damp(m_high, high, m_lost >= 2 ? 5.0f : 9.0f, dt);
    m_nod = math::damp(m_nod, math::clamp(-0.020f * gains, -0.22f, 0.22f), 9.0f, dt); // nose down as it sets off
    m_sway = math::damp(m_sway, math::clamp(-0.035f * m_way.turned() * std::abs(speed), -0.30f, 0.30f), 7.0f, dt);
    m_bend = math::damp(m_bend, math::clamp(-0.13f * m_way.turned(), -0.30f, 0.30f), 7.0f, dt);
    m_drop = math::damp(m_drop, 0.0f, 11.0f, dt);
}

void Lurcher::pose(Robot& r, RobotContext& c, float dt) {
    World& w = *c.world;
    const float run = math::saturate(std::abs(m_fast) / std::max(c.tuning->lurcher.speed, 0.1f)), a = math::kTau * m_legs.cycle();
    vec3 at(0.0f, m_high, 0.0f);
    float pitch = m_nod, roll = m_sway;
    if (!r.m_dead) {
        // Up when two feet leave the ground, twice in every cycle.
        at.y += (0.012f + 0.035f * run) * std::sin(2.0f * a + 0.6f) * (std::abs(m_fast) > 0.15f ? 1.0f : 0.0f) - 0.015f * m_drop + 0.006f * std::sin(1.7f * r.m_clock);
        pitch += 0.05f * run * std::sin(2.0f * a);
        roll += 0.025f * run * std::sin(a);
        vec2 off(0.0f); // which corners have nothing under them
        for (size_t i = 0; i < 4; ++i)
            if (r.lost(m_legParts[i])) off += kCorners[i];
        if (m_lost > 0) { // it leans on what is left, and dips each time that leg would have been the one to stand on
            const float dips = 0.5f + 0.5f * std::sin(a);
            at += vec3(-0.035f * off.x, m_lost == 1 ? -0.05f * dips : 0.0f, -0.05f * off.y);
            pitch += off.y * (m_lost >= 2 ? 0.16f : 0.05f + 0.06f * dips);
            roll -= off.x * (m_lost >= 2 ? 0.13f : 0.05f + 0.07f * dips);
            if (m_lost >= 2) at.y += 0.03f * std::sin(a) * run * 8.0f, pitch += 0.05f * std::sin(a);
        }
    }
    r.m_pitch = math::damp(r.m_pitch, pitch + m_lies.x, 16.0f, dt);
    r.m_roll = math::damp(r.m_roll, roll + m_lies.y, 16.0f, dt);
    m_gun.pose(r, w, restOf("gun"), 0.03f, dt); // first: its kick goes through the body
    const quat ground = m_way.drive.lean();
    Transform& body = w.get<Transform>(joint("body"));
    body.position = ground * at;
    body.rotation = ground * turnX(r.m_pitch + 0.03f * m_gun.kick) * turnZ(r.m_roll);
    const quat hips = turnY(m_bend) * turnX(-0.05f * run * std::sin(2.0f * a + 1.2f) - 0.5f * m_nod);
    w.get<Transform>(joint("hips")).rotation = hips;
    for (int i = 0; i < 3; ++i) w.get<Transform>(joint("scute_" + std::to_string(i))).rotation = glm::slerp(quat(1, 0, 0, 0), hips, 0.25f * static_cast<float>(i + 1));
    w.get<Transform>(joint("neck")).rotation = turnY(0.45f * m_look.x) * turnX(0.5f * m_look.y - 0.6f * r.m_pitch);
    w.get<Transform>(joint("head")).rotation = turnY(0.55f * m_look.x) * turnX(0.5f * m_look.y - 0.4f * r.m_pitch);
    m_legs.bend(*this, w, r.m_yaw, 0.9f);
    for (size_t i = 0; i < 4; ++i)
        if (r.lost(m_legParts[i])) w.get<Transform>(joint(std::string("leg_") + kEnds[i])).rotation = turnX(0.25f * std::sin(5.0f * r.m_clock + static_cast<float>(i)) * (r.m_dead ? 0.0f : 1.0f));
    aimRams(w);
    Transform& bumps = w.get<Transform>(m_block);
    bumps.position.y = 0.62f - 0.75f * (0.82f - m_high);
    if (!r.m_dead) glows(r, c, "weak_pack", kAmber, 4.5f + 1.2f * std::sin(r.m_clock * 4.0f));
}

// --- Coming apart ----------------------------------------------------------------------------

void Lurcher::legOff(Robot& r, RobotContext& c, size_t i, const vec3& push) {
    const std::string e = kEnds[i];
    Off off;
    off.on = joint("leg_" + e);
    off.meshes = {"part_leg_" + e, "part_shank_" + e, "part_paw_" + e, "part_ram_" + e + "_a", "part_ram_" + e + "_b"};
    off.parts = {"part_leg_" + e};
    off.sizedBy = 3;
    off.push = push;
    off.spin = {c.random(-5, 5), c.random(-3, 3), c.random(-5, 5)};
    off.now = true;
    takeOff(r, c, off);
    m_legs.feet()[i].lost = true;
}

void Lurcher::loses(Robot& r, RobotContext& c, int part) {
    const vec3 back = -r.m_lastPush, up(0, 2.0f, 0);
    const std::string name = r.m_body.parts[static_cast<size_t>(part)].name;
    for (size_t i = 0; i < 4; ++i) {
        if (part != m_legParts[i]) continue;
        legOff(r, c, i, 2.0f * back + yawRight(r.m_yaw) * (1.4f * kCorners[i].x) + up);
        ++m_lost;
        // It falls into the gap and catches itself.
        r.m_pitch += 0.28f * kCorners[i].y;
        r.m_roll -= 0.30f * kCorners[i].x;
        m_high -= 0.16f;
        if (m_lost == 1) m_way.drive.stop();
        if (m_lost >= 2) r.m_crippled = true, m_gun.stops(r);
        return;
    }
    Off off;
    off.meshes = {name};
    off.parts = {name};
    off.push = 2.2f * back + up;
    if (part == m_head) {
        off.on = joint("head");
        off.meshes = {"part_head", "eye_lamp"};
        off.how = Tear::Droop;
    } else if (part == m_gunPart) {
        off.on = m_gun.gun;
        off.how = Tear::Droop;
        m_gun.stops(r);
        r.m_disarmed = true;
    } else {
        off.on = joint(name.starts_with("plate_haunch") ? "hips" : "body");
        off.push += yawRight(r.m_yaw) * (name.ends_with("_L") ? -1.2f : 1.2f);
    }
    takeOff(r, c, off);
}

void Lurcher::dies(Robot& r, RobotContext& c) {
    m_way.drive.stop();
    m_gun.stops(r);
    // Over to the side it has fewest legs on, else away from the last hit.
    float side = 0.0f;
    for (size_t i = 0; i < 4; ++i)
        if (r.lost(m_legParts[i])) side += kCorners[i].x;
    if (side == 0.0f) side = glm::dot(r.m_lastPush, yawRight(r.m_yaw)) >= 0.0f ? 1.0f : -1.0f;
    m_side = side > 0.0f ? 1.0f : -1.0f;
    m_time = 0.0f;
    if (r.m_burst) { // through its pack: that blows its rump up
        r.emit(c, Fx::PartBreak, place(*c.world, "pack"), math::kUp);
        r.m_pitch -= 0.35f;
    }
}

void Lurcher::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.7f)) : 0.0f);
    glows(r, c, "weak_pack", kAmber, std::max(6.0f - 4.0f * t, 0.0f));
    // The legs give way, front first; it goes down on its chest and over onto its side.
    m_time += 9.0f * dt; // how fast it falls by now
    const bool down = m_high <= kFlat;
    if (t > 0.12f && !down) {
        m_high = std::max(m_high - std::min(0.35f * m_time, 3.2f) * dt, kFlat);
        if (m_high <= kFlat) {
            r.m_landed = t;
            m_drop = 1.0f;
            r.emit(c, Fx::RobotFall, r.m_position);
        }
    }
    const float share = math::saturate((0.82f - m_high) / (0.82f - kFlat));
    m_lies = {-0.20f * std::sin(share * math::kPi), -m_side * 0.42f * share * share};
    if (r.m_landed > 0.0f) m_lies.y += 0.06f * std::exp(-7.0f * (t - r.m_landed)) * std::sin(24.0f * (t - r.m_landed));
    m_look = math::damp(m_look, vec2(-0.3f * m_side, -0.45f), 4.0f, dt);
    r.m_gunPitch = math::damp(r.m_gunPitch, -0.30f, 4.0f, dt);
    m_nod = math::damp(m_nod, 0.0f, 5.0f, dt);
    m_sway = math::damp(m_sway, 0.0f, 5.0f, dt);
    m_way.step(r, c, 40.0f, 9.0f, dt);
    m_fast = m_way.drive.speed();
    // Its feet slide out from under it.
    for (size_t i = 0; i < 4; ++i) {
        Legs::Foot& f = m_legs.feet()[i];
        const vec3 out = r.m_position + turnY(r.m_yaw) * vec3(kCorners[i].x * (0.42f + 0.10f * m_side * kCorners[i].x), 0.0f, kCorners[i].y * 0.72f + 0.08f);
        const vec3 lies(out.x, f.t < 1.0f ? r.m_position.y : f.at.y, out.z);
        if (t > 0.12f) f.at = math::damp(f.at, lies, 5.0f * share, dt);
    }
    pose(r, c, dt);
    if (r.m_landed > 0.0f && t > r.m_landed + 1.4f) r.m_finished = true;
}

} // namespace wl
