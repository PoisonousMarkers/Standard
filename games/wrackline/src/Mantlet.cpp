// The Mantlet: a gun behind a wall of plates, on tracks. It comes straight at you and never fast, lines its gun up
// in the slot first, and then walks its fire up to you over the ground. In front only the slot and the visor over
// it are soft. The ten plates break one by one; its sides are thin, and its cells glow at the back. Whatever is
// with it keeps behind it, and its wreck stays where it is: cover for both of you.
#include "MachineParts.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413);
constexpr float kHull = 0.23f;
constexpr float kGauge = 0.66f; // m from its middle to the middle of a track
constexpr std::array<const char*, 2> kSides{"_L", "_R"};

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
} // namespace

class Mantlet : public MachineOf<Mantlet> {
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
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, 1.6f, 0) + yawForward(r.m_yaw) * 0.75f; }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw); }
    bool busy(const Robot& r) const override { return m_gun.busy(r); }
    bool rooted(const Robot& r) const override { return m_gun.busy(r) || m_tracks < 2; }
    void breaksOff(Robot& r, RobotContext&) override { m_gun.stops(r); }
    float hull() const override { return kHull; }
    const char* doing() const override { return m_tracks == 0 ? "stands" : m_tracks == 1 ? "turns on one track" : "comes on"; }

protected:
    Chassis* chassis() override { return &m_way.drive; }
    float health(const std::string& part, const Tuning& tuning) const override {
        const MantletTuning& t = tuning.mantlet;
        return part == "core" ? t.core : part == "part_gun" ? t.gun : part == "part_visor" ? t.visor : part.starts_with("part_track") ? t.track : part.starts_with("plate_skirt") ? t.skirt : part.starts_with("plate_wing") ? t.wing : t.plate;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    void fights(Robot& r, RobotContext& c, float dt, bool sees);
    void pose(Robot& r, RobotContext& c, float dt);

    Driver m_way;
    MachineGun m_gun;
    std::array<int, 2> m_trackParts{};
    int m_visor = -1, m_gunPart = -1, m_tracks = 2;
    std::array<float, 2> m_run{};  // m each track has run
    float m_wings = 0.0f;          // 0 spread, 1 folded in, for the way
    float m_rock = 0.0f, m_rocks = 0.0f, m_fast = 0.0f, m_slot = 0.0f, m_sag = 0.0f, m_waits = 0.0f;
    vec3 m_axis{0, 1, 0};
};
std::shared_ptr<Automaton> makeMantlet() { return std::make_shared<Mantlet>(); }

void Mantlet::built(Robot& r, RobotContext& c) {
    World& w = *c.world;
    m_trackParts = {part(r, "part_track_L"), part(r, "part_track_R")};
    m_visor = part(r, "part_visor");
    m_gunPart = part(r, "part_gun");
    m_gun.turret = joint("turret");
    m_gun.gun = joint("gun");
    m_gun.mouths = {joint("muzzle_L"), joint("muzzle_R")};
    r.m_gun = m_gun.gun;
    r.m_muzzle = m_gun.mouths[0];
    if (const auto it = m_print->notes.find("wing_axis"); it != m_print->notes.end()) m_axis = glm::normalize(vec3((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()));
    m_way.build(r, w, kGauge, 0.62f, 0.4f);
    block(r, c, {0.80f, 0.55f, 0.95f}, {0, 0.60f, 0.0f});
    block(r, c, {1.0f, 0.70f, 0.28f}, {0, 0.95f, -0.80f});
    m_way.poseRoot(r, w);
    pose(r, c, 0.0f);
}

void Mantlet::keep(Keeper& k) {
    m_way.keep(k);
    m_gun.keep(k);
    k("tracks", m_tracks, 0, 2);
    k("runLeft", m_run[0]);
    k("runRight", m_run[1]);
    k("wings", m_wings);
    k("rock", m_rock);
    k("rocks", m_rocks);
    k("fast", m_fast);
    k("slot", m_slot);
    k("sag", m_sag);
    k("waits", m_waits);
}

void Mantlet::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const MantletTuning& t = c.tuning->mantlet;
    MachineGun::Numbers n;
    n.turns = t.gunTurns, n.up = 14.0f, n.down = 16.0f, n.round = 13.0f; // the slot is no wider
    n.warning = t.warning, n.burstTime = t.burstTime, n.every = t.burstEvery, n.shots = t.shots, n.damage = t.damage;
    n.spread = t.spread * (r.lost(m_visor) ? 3.0f : 1.0f);
    n.walks = t.walksFrom;
    n.follows = 0.55f;
    n.far = 45.0f;
    n.holds = 1.0f; // it fires on at the edge of your cover
    n.before = 9.0f;
    if (!r.lost(m_gunPart)) m_gun.step(r, c, n, sees, true, dt);
    else m_gun.stops(r);
    const float away = flatDistance(r.m_position, r.m_lastSeen), off = wrap(yawTo(r.m_lastSeen - r.m_position) - r.m_yaw);
    const float turns = math::radians(t.turns) * (m_tracks == 2 ? 1.0f : t.onOne);
    const bool fires = m_gun.busy(r);
    if (m_tracks == 0) return m_way.drive.stop();
    // One of its own stands in its line of fire: it drives round to where it has a clear one.
    if (r.m_wits.shut > 1.5f && m_tracks == 2 && !r.m_moving) {
        r.m_wits.shut = 0.0f;
        r.m_wits.goal = Driver::spot(r, c, r.m_lastSeen, std::max(away, t.keeps), 1.0f);
        r.m_moving = true;
        r.m_moveTime = 0.0f;
    }
    if (r.m_moving) {
        r.m_moveTime += dt;
        if (fires || m_tracks < 2 || r.m_moveTime > 5.0f || flatDistance(r.m_position, r.m_wits.goal) < 1.0f) r.m_moving = false;
        else return m_way.go(r, c, r.m_wits.goal, t.speed);
    }
    // Its face to you, always; it only comes on when that is so.
    if (std::abs(off) > (fires ? 0.02f : 0.30f) || away < t.keeps || m_tracks < 2) {
        m_way.drive.stop();
        m_way.drive.turn(math::clamp(off * 3.0f, -turns, turns) * (fires ? 0.55f : 1.0f));
    } else {
        m_way.go(r, c, sees ? r.m_lastSeen : r.guess(c), t.speed * (fires ? 0.45f : 1.0f));
    }
}

void Mantlet::step(Robot& r, RobotContext& c, float dt) {
    const MantletTuning& t = c.tuning->mantlet;
    const float seen = senses(r, c, {t.sees * (r.lost(m_visor) ? 0.5f : 1.0f), 130.0f, 6.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    if (was != Mood::Hostile && r.m_mood == Mood::Hostile) m_gun.rest = 0.8f;
    if (m_way.leaves(r, c, t.speed * 1.6f, kHull, dt)) m_gun.idles(r, dt);
    else if (r.m_mood == Mood::Hostile) fights(r, c, dt, seen > 0.0f);
    else if (m_tracks == 1) { // it cannot go its rounds: it looks to where it last knew something
        if (r.m_mood != Mood::Working) m_way.drive.turn(math::clamp(1.5f * wrap(yawTo(r.m_lastSeen - r.m_position) - r.m_yaw), -1.0f, 1.0f) * math::radians(t.turns) * t.onOne);
        else m_way.drive.stop();
        m_gun.idles(r, dt);
    } else {
        m_way.rounds(r, c, 0.7f * t.speed, t.speed, dt);
        m_gun.idles(r, dt);
    }
    if (m_tracks < 2 && m_way.drive.going()) m_way.drive.stop(); // round and round is all that one track gives
    if (r.stranded() || m_tracks == 0) m_way.drive.stop();
    lampFor(r, c);
    const float yaw = r.m_yaw;
    m_way.step(r, c, t.turns * (m_tracks == 2 ? 1.0f : t.onOne), 2.2f, dt);
    if (dt > 0.0f) {
        const float turned = wrap(r.m_yaw - yaw), gone = m_way.drive.speed() * dt;
        m_run[0] += gone - turned * kGauge;
        m_run[1] += gone + turned * kGauge;
        const float gains = (m_way.drive.speed() - m_fast) / dt;
        m_fast = m_way.drive.speed();
        // Heavy on its springs: it nods as it starts and stops, and each shot pushes it back.
        const float to = math::clamp(0.030f * gains, -0.05f, 0.05f);
        m_rocks += (90.0f * (to - m_rock) - 9.0f * m_rocks) * dt;
        m_rock += m_rocks * dt;
        if (m_gun.kick > 0.99f) m_rocks += 0.10f;
    }
    pose(r, c, dt);
}

void Mantlet::pose(Robot& r, RobotContext& c, float dt) {
    World& w = *c.world;
    const quat lean = m_way.drive.lean();
    const float hums = r.m_dead ? 0.0f : 0.0022f * std::sin(r.m_clock * 57.0f) * (0.4f + math::saturate(std::abs(m_fast)));
    Transform& body = w.get<Transform>(joint("body"));
    body.position = lean * (restOf("body") + vec3(0, hums - 0.06f * m_sag, 0));
    const float tips = m_tracks == 2 || r.m_dead ? 0.0f : 1.0f;
    const float side = r.lost(m_trackParts[0]) ? 1.0f : -1.0f;
    r.m_pitch = m_rock;
    r.m_roll = math::damp(r.m_roll, m_tracks == 1 ? 0.045f * side * tips : 0.0f, 6.0f, dt);
    body.rotation = lean * turnX(m_rock) * turnZ(r.m_roll);
    // The gun, then the slot: the shield follows the turret as one with it.
    m_gun.pose(r, w, restOf("gun"), 0.07f, dt);
    const float warns = r.m_warn > 0.0f || r.m_shotsLeft > 0 ? 1.0f : 0.0f;
    m_slot = math::damp(m_slot, warns, 9.0f, dt);
    // The visor nods down to the slot when it takes aim; on its round the wings are folded in.
    w.get<Transform>(joint("visor")).rotation = turnY(0.7f * r.m_turretYaw) * turnX(0.5f * r.m_gunPitch - 0.10f * m_slot);
    m_wings = math::damp(m_wings, r.m_dead ? 0.35f : r.m_mood == Mood::Hostile ? 0.0f : 1.0f, 2.6f, dt);
    for (size_t i = 0; i < 2; ++i) {
        w.get<Transform>(joint(std::string("wing") + kSides[i])).rotation = glm::angleAxis((i == 0 ? 1.0f : -1.0f) * 0.42f * m_wings, m_axis);
        if (!r.lost(m_trackParts[i])) runBelt(w, static_cast<int>(i), m_run[i]);
    }
    aimRams(w);
    if (!r.m_dead) glows(r, c, "weak_core", kAmber, 4.5f + 1.0f * std::sin(r.m_clock * 2.6f));
}

void Mantlet::loses(Robot& r, RobotContext& c, int part) {
    const vec3 back = -r.m_lastPush, up(0, 1.8f, 0), right = yawRight(r.m_yaw);
    const std::string name = r.m_body.parts[static_cast<size_t>(part)].name;
    const float side = name.find("_L") != std::string::npos ? -1.0f : 1.0f;
    Off off;
    off.meshes = {name};
    off.parts = {name};
    off.push = 1.8f * back + up + right * (0.8f * side);
    m_rocks -= 0.25f * glm::dot(r.m_lastPush, yawForward(r.m_yaw)) * -1.0f;
    if (part == m_gunPart) {
        off.on = m_gun.gun;
        off.how = Tear::Droop;
        off.push = yawForward(r.m_yaw) * 1.4f + right * 1.8f + vec3(0, 2.4f, 0); // clear of the plates, where you see it
        off.spin = {5.0f, 1.0f, -4.0f};
        m_gun.stops(r);
        r.m_disarmed = true;
    } else if (part == m_visor) {
        off.on = joint("visor");
        off.meshes = {"part_visor", "eye_lamp"};
        off.push = 1.5f * back + 1.6f * up;
    } else if (part == m_trackParts[0] || part == m_trackParts[1]) {
        --m_tracks;
        m_way.drive.stop();
        off.on = joint("body");
        off.push = right * (1.5f * side) + vec3(0, 0.9f, 0);
        off.spin = glm::cross(math::kUp, right * side) * 6.0f; // over on its side
        r.m_crippled = m_tracks == 0;
    } else {
        off.on = joint(name.starts_with("plate_wing") ? (side < 0.0f ? "wing_L" : "wing_R") : name.starts_with("plate_skirt") ? "body" : "shield");
        off.push += yawForward(r.m_yaw) * 0.8f;
        off.spin = {c.random(-3, 3), c.random(-2, 2), c.random(-3, 3)};
    }
    takeOff(r, c, off);
}

void Mantlet::dies(Robot& r, RobotContext& c) {
    m_way.drive.stop();
    m_gun.stops(r);
    m_rocks += r.m_burst ? 1.4f : 0.5f;
    if (r.m_burst) r.emit(c, Fx::PartBreak, place(*c.world, "core"), -yawForward(r.m_yaw));
}

void Mantlet::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.7f)) : 0.0f);
    glows(r, c, "weak_core", kAmber, std::max(7.0f - 4.0f * t, 0.0f));
    m_way.step(r, c, 0.0f, 3.0f, dt);
    m_fast = m_way.drive.speed();
    m_rocks += (70.0f * (-0.02f - m_rock) - 6.0f * m_rocks) * dt;
    m_rock += m_rocks * dt;
    m_sag = math::damp(m_sag, 1.0f, 3.0f, dt); // it settles on its tracks, and stays: something to stand behind
    r.m_gunPitch = math::damp(r.m_gunPitch, -0.24f, 2.5f, dt);
    if (r.m_landed == 0.0f && t > 0.35f) {
        r.m_landed = t;
        r.emit(c, Fx::RobotFall, r.m_position);
    }
    pose(r, c, dt);
    if (t > 2.0f) r.m_finished = true;
}

} // namespace wl
