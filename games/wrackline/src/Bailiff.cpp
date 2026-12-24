// The Bailiff: three metres of plate on two legs. Far off it plants its feet and fires its cannon; close to, it
// swings its other arm back and drives the pile into the ground where you are. Either arm shot off takes its attack
// with it. A broken knee brings it down on that knee: it stays there, turns, and fights on.
#include "MachineParts.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413);
constexpr float kHull = 0.95f;

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
} // namespace

class Bailiff : public MachineOf<Bailiff> {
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
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, 2.75f - 0.85f * m_kneel, 0); }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw + m_twist); }
    bool threatens(const Robot& r) const override { return r.m_warn > 0.0f || m_does == Does::Winds; }
    bool busy(const Robot& r) const override { return m_does != Does::Walks || r.m_warn > 0.0f; }
    void breaksOff(Robot& r, RobotContext&) override { r.m_warn = r.m_charge = 0.0f, m_does = Does::Walks, m_time = 0.0f; }
    float hull() const override { return kHull; }
    const char* doing() const override { return m_knee != 0 ? "on its knee" : m_does == Does::Aims ? "aims" : m_does == Does::Walks ? "walks" : "pile driver"; }

protected:
    bool rooted(const Robot& r) const override { return busy(r) || m_knee != 0; }
    Chassis* chassis() override { return &m_way.drive; }
    float health(const std::string& part, const Tuning& tuning) const override {
        const BailiffTuning& t = tuning.bailiff;
        if (part == "core") return t.core;
        if (part == "part_head") return t.head;
        if (part.starts_with("part_arm")) return t.arm;
        if (part == "part_cannon") return t.cannon;
        if (part == "part_driver" || part == "part_pile") return t.driver;
        return part.starts_with("plate_knee") ? t.knee : t.plate;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Does { Walks, Aims, Winds, Strikes };
    void does(Does d) { m_does = d, m_time = 0.0f; }
    bool cannon(const Robot& r) const { return !r.lost(m_armR) && !r.lost(m_cannon); }
    bool pile(const Robot& r) const { return !r.lost(m_armL) && !r.lost(m_driver) && !r.lost(m_pile); }
    void fights(Robot& r, RobotContext& c, float dt, bool sees);
    void fires(Robot& r, RobotContext& c);
    void strikes(Robot& r, RobotContext& c);
    void walks(Robot& r, RobotContext& c, float dt);
    void pose(Robot& r, RobotContext& c, float dt);
    void armOff(Robot& r, RobotContext& c, bool left);

    Driver m_way;
    Legs m_legs;
    Sheet m_stand, m_kneels[2]; // on its left knee, on its right
    int m_armL = -1, m_armR = -1, m_cannon = -1, m_driver = -1, m_pile = -1, m_head = -1;
    std::array<int, 2> m_knees{};
    vec3 m_slides{0, 0, -1};
    Does m_does = Does::Walks;
    int m_knee = 0; // 0 none, 1 left, 2 right
    float m_time = 0.0f, m_kneel = 0.0f, m_twist = 0.0f, m_cannonRest = 1.5f, m_pileRest = 0.0f, m_recoil = 0.0f, m_drives = 0.0f, m_back = 0.0f, m_blow = 0.0f;
    float m_aim = 0.0f, m_fast = 0.0f, m_dip = 0.0f, m_falls = 0.0f, m_side = 1.0f, m_hurtAt = 0.0f;
    vec3 m_target{0.0f};
};
std::shared_ptr<Automaton> makeBailiff() { return std::make_shared<Bailiff>(); }

void Bailiff::built(Robot& r, RobotContext& c) {
    m_armL = part(r, "part_arm_L"), m_armR = part(r, "part_arm_R");
    m_cannon = part(r, "part_cannon"), m_driver = part(r, "part_driver"), m_pile = part(r, "part_pile"), m_head = part(r, "part_head");
    m_knees = {part(r, "plate_knee_L"), part(r, "plate_knee_R")};
    if (const auto it = m_print->notes.find("poses"); it != m_print->notes.end()) {
        m_stand = Sheet::read(*m_print, it->at("stand"));
        m_kneels[1] = Sheet::read(*m_print, it->at("kneels_on_R"));
        m_kneels[0] = Sheet::read(*m_print, it->at("kneels_on_R"), true);
    }
    if (const auto it = m_print->notes.find("slides"); it != m_print->notes.end())
        for (const Json& s : *it)
            if (s.at("joint").get<std::string>() == "pile") m_slides = {s["along"][0].get<float>(), s["along"][1].get<float>(), s["along"][2].get<float>()};
    r.m_gun = joint("cannon");
    r.m_muzzle = joint("muzzle");
    m_legs.build(*this, {{"thigh_L", "shin_L", "hock_L", "toes_L", "foot_L", 0.0f}, {"thigh_R", "shin_R", "hock_R", "toes_R", "foot_R", 0.5f}});
    m_way.build(r, *c.world, 0.46f, 0.45f, 1.0f);
    block(r, c, {0.62f, 1.2f, 0.55f}, {0, 1.3f, 0});
    m_way.poseRoot(r, *c.world);
    m_legs.stand(c, r.m_position, r.m_yaw);
    pose(r, c, 0.0f);
}

void Bailiff::keep(Keeper& k) {
    m_way.keep(k);
    m_legs.keep(k);
    k.pick("does", m_does, 4);
    k("knee", m_knee, 0, 2);
    k("time", m_time);
    k("kneel", m_kneel);
    k("twist", m_twist);
    k("cannonRest", m_cannonRest);
    k("pileRest", m_pileRest);
    k("recoil", m_recoil);
    k("drives", m_drives);
    k("back", m_back);
    k("blow", m_blow);
    k("aim", m_aim);
    k("fast", m_fast);
    k("dip", m_dip);
    k("falls", m_falls);
    k("side", m_side);
    k("target", m_target);
}

void Bailiff::fires(Robot& r, RobotContext& c) {
    const BailiffTuning& t = c.tuning->bailiff;
    const mat4 m = c.world->worldMatrix(r.m_muzzle);
    const vec3 from(m[3]), way = -glm::normalize(vec3(m[2]));
    const float miss = r.lost(m_head) ? 2.6f : 0.35f;
    const vec3 to = onGround(c, m_target + vec3(c.random(-miss, miss), 0.0f, c.random(-miss, miss)), m_target);
    c.drop(from, to, std::max(glm::length(to - from) / std::max(t.shellSpeed, 1.0f), 0.25f), t.cannonDamage, t.cannonRadius);
    r.emit(c, Fx::Lob, from, way);
    m_recoil = 1.0f;
    m_dip = 1.0f;
    ++r.m_bursts;
    m_cannonRest = t.cannonEvery * c.random(0.85f, 1.2f);
}

void Bailiff::strikes(Robot& r, RobotContext& c) {
    const BailiffTuning& t = c.tuning->bailiff;
    const vec3 tip = place(*c.world, "pile_tip"), ahead = yawForward(r.m_yaw + m_twist);
    const vec3 hit = onGround(c, r.m_position + ahead * (0.72f * t.pileReach) + yawRight(r.m_yaw) * -0.35f, r.m_position);
    r.emit(c, Fx::PileDriver, hit);
    m_dip = 1.4f;
    // A blow in front of it, and the ground jumps round the place.
    const vec3 to = c.player.feet - r.m_position;
    const float away = glm::length(flat(to)), off = away > 0.05f ? glm::dot(glm::normalize(flat(to)), ahead) : 1.0f;
    const bool level = std::abs(to.y) < 1.6f;
    const float near = flatDistance(c.player.feet, hit);
    if (c.player.alive && level && ((away < t.pileReach && off > 0.75f) || near < 1.1f)) c.hurtPlayer(t.pileDamage, tip);
    else if (c.player.alive && level && near < 2.4f && c.player.feet.y < hit.y + 0.4f) c.hurtPlayer(0.3f * t.pileDamage, hit);
}

void Bailiff::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const BailiffTuning& t = c.tuning->bailiff;
    const vec3 you = sees ? c.playerThen.feet : r.m_lastSeen;
    const float away = flatDistance(r.m_position, you), off = wrap(yawTo(you - r.m_position) - r.m_yaw);
    const bool shoots = cannon(r), drives = pile(r), kneels = m_knee != 0;
    const float turns = math::radians(t.turns) * (kneels ? 0.30f : 1.0f);
    m_cannonRest -= dt;
    m_pileRest -= dt;
    m_time += dt;
    // Its chest turns to you, further than its legs do.
    const float limit = math::radians(t.gunTurns) * dt * (m_does == Does::Walks ? 1.0f : 0.5f);
    m_twist += math::clamp(math::clamp(off, -0.85f, 0.85f) - m_twist, -limit, limit);
    const auto turns_ = [&](float share) { m_way.drive.turn(math::clamp(off * 3.0f, -turns, turns) * share); };
    switch (m_does) {
    case Does::Walks: {
        const bool onYou = std::abs(wrap(off - m_twist)) < 0.15f;
        if (drives && sees && m_pileRest <= 0.0f && away < t.pileReach * 0.95f && std::abs(off) < 0.6f && c.mayAttack(r.m_position)) {
            does(Does::Winds);
            r.emit(c, Fx::PulseCharge, place(*c.world, "pile_tip"));
            return m_way.drive.stop();
        }
        if (shoots && sees && m_cannonRest <= 0.0f && away > 5.0f && away < 40.0f && onYou && c.mayAttack(r.m_position)) {
            does(Does::Aims);
            r.m_warn = std::max(t.warning, 0.01f);
            m_target = you;
            r.emit(c, Fx::RobotWarning, r.muzzle(*c.world));
            return m_way.drive.stop();
        }
        // With both arms it comes on; with only the cannon it keeps off; with none it walks into you.
        const float stops = drives ? (m_pileRest > 0.9f ? 5.6f : 2.4f) : shoots ? 13.0f : 1.6f;
        if (!kneels && drives && sees && away < (m_pileRest > 0.9f ? 5.2f : 1.9f) && std::abs(off) < 1.0f) { // it gives its arm room, and comes again when that is ready
            m_way.go(r, c, r.m_position - yawForward(r.m_yaw) * 2.0f, 0.6f * t.speed, true);
        } else if (kneels || away < stops || std::abs(off) > 1.0f) {
            m_way.drive.stop();
            turns_(1.0f);
        } else {
            m_way.go(r, c, sees ? you : r.guess(c), t.speed);
        }
        break;
    }
    case Does::Aims: {
        m_way.drive.stop();
        turns_(0.5f);
        r.m_warn -= dt;
        r.m_charge = 1.0f - math::saturate(r.m_warn / std::max(t.warning, 0.01f));
        // Ahead of the way you go, until just before it fires: then it stays there.
        if (r.m_warn > 0.25f && sees) m_target = you + flat(c.playerThen.velocity) * std::min(away / std::max(t.shellSpeed, 1.0f) + 0.25f, 0.9f);
        if (!shoots || r.m_unseen > 0.8f) {
            r.m_warn = r.m_charge = 0.0f;
            m_cannonRest = 0.8f;
            does(Does::Walks);
        } else if (r.m_warn <= 0.0f) {
            r.m_warn = r.m_charge = 0.0f;
            fires(r, c);
            does(Does::Walks);
        }
        break;
    }
    case Does::Winds:
        m_way.drive.stop();
        if (m_time < 0.7f * t.pileWarning) turns_(1.0f); // then it is committed
        if (!drives) does(Does::Walks);
        else if (m_time >= t.pileWarning) does(Does::Strikes), m_hurtAt = 0.0f;
        break;
    case Does::Strikes:
        m_way.drive.stop();
        if (m_time >= 0.09f && m_time - dt < 0.09f) strikes(r, c);
        if (m_time >= 0.75f || !drives) does(Does::Walks), m_pileRest = t.pileEvery * c.random(0.85f, 1.2f);
        break;
    }
}

void Bailiff::step(Robot& r, RobotContext& c, float dt) {
    const BailiffTuning& t = c.tuning->bailiff;
    const float seen = senses(r, c, {t.sees * (r.lost(m_head) ? 0.5f : 1.0f), 140.0f, 7.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    const float limps = m_knee != 0 ? 0.0f : 1.0f;
    if (m_way.leaves(r, c, t.speed * 1.3f, kHull, dt)) breaksOff(r, c);
    else if (r.m_mood == Mood::Hostile) fights(r, c, dt, seen > 0.0f);
    else {
        m_way.rounds(r, c, 0.55f * t.speed, 0.8f * t.speed, dt);
        m_twist = math::damp(m_twist, 0.35f * std::sin(0.5f * r.m_clock), 1.5f, dt);
    }
    if (limps == 0.0f && m_way.drive.going()) m_way.drive.stop();
    if (r.stranded()) m_way.drive.stop();
    lampFor(r, c);
    m_way.step(r, c, t.turns * (m_knee ? 0.30f : 1.0f), 3.5f, dt);
    walks(r, c, dt);
    pose(r, c, dt);
}

void Bailiff::walks(Robot& r, RobotContext& c, float dt) {
    const BailiffTuning& t = c.tuning->bailiff;
    m_fast = math::damp(m_fast, m_way.drive.speed(), 6.0f, dt);
    m_kneel = math::saturate(m_kneel + (m_knee ? dt / 0.55f : -dt));
    if (m_knee) {
        m_legs.stand(c, r.m_position, r.m_yaw);
    } else {
        Legs::Numbers n;
        n.stride = 1.5f, n.longest = 2.3f, n.full = t.speed;
        n.air = 0.34f, n.fastAir = 0.42f;
        n.lift = 0.26f, n.quick = 0.38f, n.still = 0.16f, n.curl = 0.45f;
        if (m_legs.step(c, r.m_position, r.m_yaw, m_way.moved(), m_way.turned(), n, dt) > 0) {
            m_dip = std::min(m_dip + 0.6f, 1.2f);
            if (c.fx) c.fx->push_back({Fx::RobotStep, r.m_position, math::kUp, static_cast<int>(r.m_kind), 1.0f});
        }
    }
    const bool aims = m_does == Does::Aims || m_recoil > 0.3f;
    m_aim = math::damp(m_aim, r.m_mood == Mood::Hostile ? (aims ? 1.0f : 0.75f) : 0.0f, aims ? 9.0f : 3.0f, dt);
    m_recoil = math::damp(m_recoil, 0.0f, 4.5f, dt);
    m_dip = math::damp(m_dip, 0.0f, 6.0f, dt);
    // Back in one slow swing, down in a tenth of a second, and up again.
    const float winds = m_does == Does::Winds ? smooth(math::saturate(m_time / (0.75f * t.pileWarning))) : m_does == Does::Strikes ? 1.0f - math::saturate(m_time / 0.08f) : 0.0f;
    m_back = m_does == Does::Strikes ? winds : math::damp(m_back, winds, 14.0f, dt);
    m_blow = m_does == Does::Strikes ? (m_time < 0.09f ? m_time / 0.09f : 1.0f - smooth(math::saturate((m_time - 0.30f) / 0.45f))) : math::damp(m_blow, 0.0f, 8.0f, dt);
    m_drives = m_does == Does::Strikes ? (m_time < 0.09f ? 0.0f : 1.0f - math::saturate((m_time - 0.25f) / 0.4f)) : 0.0f;
}

void Bailiff::pose(Robot& r, RobotContext& c, float dt) {
    (void)dt;
    World& w = *c.world;
    const Blueprint& b = *m_print;
    const float a = math::kTau * m_legs.cycle(), run = math::saturate(std::abs(m_fast) / std::max(c.tuning->bailiff.speed, 0.1f)), up = 1.0f - m_kneel;
    const quat ground = m_way.drive.lean();
    // Over the foot that stands, down when one comes down, and into the way it goes.
    const float sways = std::sin(a + 0.9f) * run * up, breath = r.m_dead ? 0.0f : std::sin(1.3f * r.m_clock);
    vec3 at = restOf("body") + vec3(0.075f * sways, -0.10f - 0.035f * run * (0.5f + 0.5f * std::cos(2.0f * a)) - 0.05f * m_dip * up + 0.007f * breath, 0.0f);
    quat turn = turnX(-0.035f * run - 0.05f * m_blow + 0.03f * m_back) * turnZ(0.035f * sways) * turnY(0.07f * std::sin(a) * run);
    const Sheet& knee = m_kneels[m_knee == 1 ? 0 : 1];
    const float k = smooth(m_kneel);
    if (k > 0.0f)
        if (const Sheet::One* o = knee.of(b, "body")) at = math::lerp(at, restOf("body") + o->move + vec3(0, 0.006f * breath - 0.03f * m_dip, 0), k);
    // Falls on its face, or on its side from a knee.
    if (m_falls > 0.0f) {
        const float f = m_falls;
        at += vec3(0.25f * m_side * f, -(at.y - 0.62f) * f, -0.55f * f);
        turn = turnX(-1.05f * f) * turnZ(-0.28f * m_side * f) * turn;
    }
    Transform& body = w.get<Transform>(joint("body"));
    body.position = ground * at;
    body.rotation = ground * turn;
    const auto posed = [&](std::string_view name) {
        const Sheet::One* s = m_stand.of(b, name);
        quat q = s ? Sheet::turn(*s) : quat(1, 0, 0, 0);
        if (k > 0.0f)
            if (const Sheet::One* o = knee.of(b, name)) q = glm::slerp(q, Sheet::turn(*o), k);
        return q;
    };
    const float fights = m_aim, calm = 1.0f - 0.8f * fights;
    w.get<Transform>(joint("torso")).rotation = turnY(m_twist - 0.06f * std::sin(a) * run) * turnX(0.02f * breath + 0.05f * m_recoil - 0.24f * m_blow + 0.20f * m_back) * glm::slerp(quat(1, 0, 0, 0), posed("torso"), calm);
    const vec3 look = glm::transpose(mat3(w.worldMatrix(joint("torso")))) * (r.m_lastSeen + vec3(0, 1.2f, 0) - vec3(w.worldMatrix(joint("head"))[3]));
    const quat eyes = r.m_dead ? turnX(-0.35f) : r.m_mood == Mood::Working ? turnY(0.45f * std::sin(0.8f * r.m_clock)) : turnY(math::clamp(yawTo(look), -0.9f, 0.9f)) * turnX(math::clamp(std::atan2(look.y, glm::length(flat(look))), -0.6f, 0.3f));
    w.get<Transform>(joint("head")).rotation = eyes;
    // The cannon arm hangs, swings against the legs, and comes up to point at what it aims at.
    const float swing = 0.16f * std::sin(a) * run;
    w.get<Transform>(joint("arm_R")).rotation = turnX(swing + 0.10f * m_recoil) * posed("arm_R");
    Transform& cannon = w.get<Transform>(r.m_gun);
    cannon.rotation = posed("cannon");
    if (fights > 0.01f && !r.m_dead) {
        const mat3 on = mat3(w.worldMatrix(w.parent(r.m_gun)));
        const vec3 from(w.worldMatrix(r.m_gun)[3]);
        const vec3 goal = (m_does == Does::Aims ? m_target : r.m_lastSeen) + vec3(0, 0.9f, 0);
        vec3 way = glm::normalize(goal - from);
        way = glm::normalize(way + vec3(0, 0.05f + 0.10f * m_recoil, 0));
        const vec3 ahead = yawForward(r.m_yaw + m_twist); // not further round than its shoulder lets it
        if (glm::dot(glm::normalize(flat(way)), ahead) < 0.8f) way = glm::normalize(ahead * glm::length(flat(way)) + vec3(0, way.y, 0));
        const vec3 local = glm::transpose(on) * way;
        const quat aims = glm::rotation(vec3(0, 0, -1), glm::normalize(local));
        cannon.rotation = glm::slerp(cannon.rotation, aims, smooth(math::saturate(fights)));
    }
    w.get<Transform>(joint("recoil")).position = restOf("recoil") + vec3(0, 0, 0.16f * m_recoil * m_recoil);
    // The other goes back over its shoulder, and down.
    w.get<Transform>(joint("arm_L")).rotation = turnX(-swing - 1.25f * m_back + 0.75f * m_blow) * posed("arm_L");
    w.get<Transform>(joint("driver")).rotation = turnX(0.65f * m_back - 0.75f * m_blow) * posed("driver");
    w.get<Transform>(joint("pile")).position = restOf("pile") + m_slides * (0.26f * m_drives - 0.10f * m_back);
    if (k < 1.0f || m_falls > 0.0f) m_legs.bend(*this, w, r.m_yaw, 0.45f);
    if (k > 0.0f)
        for (const char* name : {"thigh_L", "shin_L", "hock_L", "toes_L", "thigh_R", "shin_R", "hock_R", "toes_R"}) {
            Transform& t = w.get<Transform>(joint(name));
            t.rotation = glm::slerp(t.rotation, posed(name), k * (1.0f - 0.6f * m_falls));
        }
    aimRams(w);
    if (!r.m_dead) {
        glows(r, c, "weak_core", kAmber, 4.5f + 1.2f * std::sin(r.m_clock * 2.2f));
        glows(r, c, "part_pile", kRed, m_does == Does::Winds ? 5.0f * m_back : 0.0f);
    }
}

void Bailiff::armOff(Robot& r, RobotContext& c, bool left) {
    Off off;
    off.on = joint(left ? "arm_L" : "arm_R");
    off.meshes = left ? std::vector<std::string>{"part_arm_L", "part_driver", "part_pile", "part_ram_elbow_L_b"} : std::vector<std::string>{"part_arm_R", "part_cannon", "part_cannon_barrel", "part_ram_elbow_R_b"};
    off.parts = left ? std::vector<std::string>{"part_arm_L", "part_driver", "part_pile"} : std::vector<std::string>{"part_arm_R", "part_cannon"};
    for (const std::string& p : off.parts) r.m_body.parts[static_cast<size_t>(part(r, p))].broken = true;
    off.sizedBy = 3;
    off.how = Tear::Droop;
    off.push = yawRight(r.m_yaw) * (left ? -1.2f : 1.2f) - 0.6f * r.m_lastPush + vec3(0, 0.6f, 0);
    takeOff(r, c, off);
}

void Bailiff::loses(Robot& r, RobotContext& c, int part) {
    const std::string name = r.m_body.parts[static_cast<size_t>(part)].name;
    const vec3 back = -r.m_lastPush;
    if (part == m_armL || part == m_armR) {
        armOff(r, c, part == m_armL);
    } else if (part == m_cannon || part == m_driver || part == m_pile) {
        Off off;
        off.on = joint(part == m_cannon ? "cannon" : "driver");
        off.meshes = part == m_cannon ? std::vector<std::string>{"part_cannon", "part_cannon_barrel"} : std::vector<std::string>{"part_driver", "part_pile"};
        off.parts = part == m_cannon ? std::vector<std::string>{"part_cannon"} : std::vector<std::string>{"part_driver", "part_pile"};
        for (const std::string& p : off.parts) r.m_body.parts[static_cast<size_t>(Automaton::part(r, p))].broken = true;
        off.sizedBy = 2;
        off.how = Tear::Droop;
        off.push = back + vec3(0, 0.8f, 0);
        takeOff(r, c, off);
    } else {
        Off off;
        off.on = joint(part == m_head ? "head" : name.starts_with("plate_pauldron") ? (name.ends_with("L") ? "shoulder_L" : "shoulder_R") : name.starts_with("plate_thigh") ? (name.ends_with("L") ? "thigh_L" : "thigh_R") : name.starts_with("plate_knee") ? (name.ends_with("L") ? "shin_L" : "shin_R") : "torso");
        off.meshes = {name};
        if (part == m_head) off.meshes.push_back("eye_lamp");
        off.parts = {name};
        off.push = 2.0f * back + vec3(0, 1.8f, 0);
        off.spin = {c.random(-4, 4), c.random(-3, 3), c.random(-4, 4)};
        takeOff(r, c, off);
        for (int i = 0; i < 2; ++i)
            if (part == m_knees[static_cast<size_t>(i)] && m_knee == 0) { // down on it
                m_knee = i + 1;
                breaksOff(r, c);
                m_way.drive.stop();
                r.m_crippled = true;
                r.emit(c, Fx::GantryKneel, r.m_position);
            }
    }
    r.m_disarmed = !cannon(r) && !pile(r);
    if (m_does == Does::Aims && !cannon(r)) breaksOff(r, c);
    if ((m_does == Does::Winds || m_does == Does::Strikes) && !pile(r)) does(Does::Walks);
}

void Bailiff::dies(Robot& r, RobotContext& c) {
    m_way.drive.stop();
    breaksOff(r, c);
    m_side = m_knee == 1 ? -1.0f : m_knee == 2 ? 1.0f : r.m_id % 2 ? 1.0f : -1.0f;
    m_falls = 0.001f;
    m_fast = 0.0f;
    m_time = 0.0f;
    if (r.m_burst) r.emit(c, Fx::PartBreak, place(*c.world, "core"), -yawForward(r.m_yaw));
}

void Bailiff::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.9f)) : 0.0f);
    glows(r, c, "weak_core", kAmber, std::max(6.0f - 3.0f * t, 0.0f));
    m_way.step(r, c, 0.0f, 3.0f, dt);
    m_aim = math::damp(m_aim, 0.0f, 3.0f, dt);
    m_back = math::damp(m_back, 0.0f, 4.0f, dt), m_blow = math::damp(m_blow, 0.0f, 4.0f, dt), m_dip = math::damp(m_dip, 0.0f, 4.0f, dt);
    // Stands for a moment, sways, and goes over: slowly first, then all at once.
    if (t > 0.35f && m_falls < 1.0f) {
        m_time += dt * (0.35f + 9.0f * m_falls);
        m_falls = std::min(m_falls + m_time * 1.6f * dt + 0.10f * dt, 1.0f);
        if (m_falls >= 1.0f) {
            r.m_landed = t;
            r.emit(c, Fx::RobotFall, r.m_position + yawForward(r.m_yaw) * 0.9f);
            r.emit(c, Fx::GantryKneel, r.m_position);
        }
    }
    pose(r, c, dt);
    if (r.m_landed > 0.0f && t > r.m_landed + 1.5f) r.m_finished = true;
}

} // namespace wl
