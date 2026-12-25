// The Urchin: a ball that rolls up to you, stops, stands up on three legs and opens like a flower. In it are six
// guns that fire all round while they turn; they stand at the height of your chest, so you can duck under them.
// Shut, nothing hurts it. A blade that breaks off stays off, and leaves a gap to shoot through when it is shut again.
#include "MachineParts.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413);
constexpr float kRadius = 0.512f, kStandsAt = 0.685f; // m its middle is over the ground, shut and standing
constexpr float kOpening = 0.98f;                   // s its notes are written in
constexpr float kShuts = 0.65f;                     // s
constexpr int kBlades = 6;

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float between(float t, float from, float to) {
    const float s = math::saturate((t - from) / (to - from));
    return s * s * (3.0f - 2.0f * s);
}
// Goes a little past its end and comes back: a spring opens them.
float springs(float t, float from, float to) {
    const float s = math::saturate((t - from) / (to - from));
    return s >= 1.0f ? 1.0f : 1.0f - std::pow(1.0f - s, 3.0f) * std::cos(4.2f * s);
}
} // namespace

class Urchin : public MachineOf<Urchin> {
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
    bool struck(const Robot& r, const RobotContext& c, int& part, float& damage) const override;
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, 0.55f + 0.6f * m_open, 0); }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw); }
    bool threatens(const Robot&) const override { return m_does == Does::Opens || m_does == Does::Fires; }
    bool busy(const Robot& r) const override { return threatens(r); }
    void breaksOff(Robot& r, RobotContext&) override {
        r.m_charge = 0.0f;
        if (m_does == Does::Opens || m_does == Does::Fires || m_does == Does::Stands) does(Does::Shuts);
    }
    float hull() const override { return 0.30f; }
    const char* doing() const override { constexpr const char* names[] = {"rolls", "opens", "fires", "stands open", "shuts"}; return names[static_cast<int>(m_does)]; }

protected:
    bool rooted(const Robot& r) const override { return m_does != Does::Rolls || blades(r) < 3; }
    Chassis* chassis() override { return &m_way.drive; }
    float health(const std::string& part, const Tuning& tuning) const override {
        const UrchinTuning& t = tuning.urchin;
        return part == "core" ? t.core : part.starts_with("part_blade") ? t.blade : part == "part_guns" ? t.guns : part == "part_head" ? t.head : part.starts_with("part_barrel") ? t.barrel : t.leg;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Does { Rolls, Opens, Fires, Stands, Shuts };
    void does(Does d) { m_does = d, m_time = 0.0f; }
    int blades(const Robot& r) const { return static_cast<int>(std::count_if(m_blades.begin(), m_blades.end(), [&](int p) { return !r.lost(p); })); }
    void fights(Robot& r, RobotContext& c, float dt, bool sees);
    void volley(Robot& r, RobotContext& c);
    void pose(Robot& r, RobotContext& c, float dt);

    Driver m_way;
    Sheet m_sheet; // open
    std::array<int, kBlades> m_blades{}, m_barrels{};
    std::array<int, 3> m_legs{};
    int m_guns = -1, m_head = -1;
    Does m_does = Does::Rolls;
    float m_time = 0.0f, m_open = 0.0f, m_spin = 0.0f, m_spins = 0.0f, m_next = 0.0f, m_kick = 0.0f, m_ram = 0.0f, m_high = kRadius, m_blind = 0.0f, m_lies = 0.0f;
    vec3 m_goal{0.0f};
    quat m_ball{1, 0, 0, 0}; // how it has rolled
};
std::shared_ptr<Automaton> makeUrchin() { return std::make_shared<Urchin>(); }

void Urchin::built(Robot& r, RobotContext& c) {
    for (int i = 0; i < kBlades; ++i) {
        m_blades[static_cast<size_t>(i)] = part(r, "part_blade_" + std::to_string(i));
        m_barrels[static_cast<size_t>(i)] = part(r, "part_barrel_" + std::to_string(i));
    }
    for (int i = 0; i < 3; ++i) m_legs[static_cast<size_t>(i)] = part(r, "part_leg_" + std::to_string(i));
    m_guns = part(r, "part_guns");
    m_head = part(r, "part_head");
    if (const auto it = m_print->notes.find("poses"); it != m_print->notes.end()) m_sheet = Sheet::read(*m_print, it->at("open"));
    r.m_muzzle = joint("muzzle_0");
    r.m_gun = joint("turret");
    m_goal = r.m_position;
    m_way.build(r, *c.world, 0.26f, 0.26f, 0.5f);
    block(r, c, {0.40f, 0.45f, 0.40f}, {0, 0.52f, 0});
    m_way.poseRoot(r, *c.world);
    pose(r, c, 0.0f);
}

void Urchin::keep(Keeper& k) {
    m_way.keep(k);
    k.pick("does", m_does, 5);
    k("time", m_time);
    k("open", m_open);
    k("spin", m_spin);
    k("spins", m_spins);
    k("next", m_next);
    k("kick", m_kick);
    k("ram", m_ram);
    k("high", m_high);
    k("blind", m_blind);
    k("lies", m_lies);
    k("goal", m_goal);
    k("ballW", m_ball.w);
    k("ballX", m_ball.x);
    k("ballY", m_ball.y);
    k("ballZ", m_ball.z);
}

bool Urchin::struck(const Robot& r, const RobotContext& c, int& part, float& damage) const {
    (void)c;
    if (m_open > 0.3f) return true;
    if (blades(r) == kBlades) return false;
    // Through the gaps: the more of them there are, the more of it gets in.
    const std::string& name = r.m_body.parts[static_cast<size_t>(part)].name;
    if (name.starts_with("part_blade") || name.starts_with("part_leg")) return false;
    damage *= 0.25f + 0.12f * static_cast<float>(kBlades - blades(r));
    return true;
}

void Urchin::volley(Robot& r, RobotContext& c) {
    const UrchinTuning& t = c.tuning->urchin;
    for (int i = 0; i < kBlades; ++i) {
        if (r.lost(m_barrels[static_cast<size_t>(i)])) continue;
        const vec3 at = place(*c.world, "muzzle_" + std::to_string(i)), from = place(*c.world, "barrel_" + std::to_string(i));
        vec3 way = glm::normalize(flat(at - from) + vec3(0, 0, 1.0e-5f));
        way = glm::normalize(way + vec3(c.random(-0.012f, 0.012f), c.random(-0.012f, 0.012f), c.random(-0.012f, 0.012f)));
        c.shoot(at, way, t.damage);
        if (c.fx && (r.m_bursts + i) % 2 == 0) c.fx->push_back({Fx::RobotMuzzle, at, way, static_cast<int>(r.m_kind), 0.4f});
    }
    ++r.m_bursts;
    m_kick = 1.0f;
}

void Urchin::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const UrchinTuning& t = c.tuning->urchin;
    const bool shuts = blades(r) >= 3, armed = !r.lost(m_guns);
    const float away = flatDistance(r.m_position, r.m_lastSeen);
    m_blind = sees ? 0.0f : m_blind + dt;
    m_ram -= dt;
    switch (m_does) {
    case Does::Rolls: {
        const bool there = flatDistance(r.m_position, m_goal) < 1.2f || !m_way.drive.going();
        if (armed && sees && m_time > 0.5f && (away < t.stops + 1.0f || (there && away < 2.2f * t.stops))) {
            m_way.drive.stop();
            if (std::abs(m_way.drive.speed()) < 0.6f && c.mayAttack(r.m_position)) {
                does(Does::Opens);
                r.emit(c, Fx::Unfolds, r.m_position + vec3(0, 0.6f, 0));
            }
            break;
        }
        if (!armed && there && m_time > 1.0f) { // it has run hot, and has to open though it has nothing to fire
            does(Does::Opens);
            r.emit(c, Fx::Unfolds, r.m_position + vec3(0, 0.6f, 0));
            break;
        }
        if (there || m_time > 5.0f) {
            // Without its guns it has only its weight: through you, and back again.
            const vec3 to = glm::normalize(flat(r.m_lastSeen - r.m_position) + vec3(0, 0, 1.0e-4f));
            m_goal = armed ? Driver::spot(r, c, r.m_lastSeen, t.stops, 1.6f) : r.within(c, r.m_lastSeen + to * 5.0f, 1.0f);
            m_time = std::max(m_time - 5.0f, 0.0f);
        }
        m_way.go(r, c, m_goal, t.speed);
        // In its way you are run over.
        if (m_ram <= 0.0f && c.player.alive && std::abs(m_way.drive.speed()) > 4.0f && flatDistance(r.m_position, c.player.feet) < 0.95f && std::abs(c.player.feet.y - r.m_position.y) < 0.8f) {
            c.hurtPlayer(t.ram, r.m_position);
            r.emit(c, Fx::Melee, r.m_position + vec3(0, 0.6f, 0));
            m_ram = 1.6f;
            // Off you it goes the way it came, and comes again from there.
            m_goal = r.within(c, r.m_position - 4.0f * glm::normalize(flat(c.player.feet - r.m_position) + vec3(0, 0, 1.0e-4f)), 1.0f);
            m_way.drive.stop();
        }
        break;
    }
    case Does::Opens:
        m_way.drive.stop();
        r.m_charge = math::saturate(m_time / t.warning);
        if (m_time >= t.warning) does(armed ? Does::Fires : Does::Stands), m_next = 0.0f, r.m_charge = 0.0f;
        break;
    case Does::Fires:
        m_way.drive.stop();
        if (!armed) does(Does::Stands);
        for (m_next -= dt; m_next <= 0.0f && armed; m_next += 1.0f / std::max(t.rate, 0.5f)) volley(r, c);
        if (m_time >= t.fires) does(Does::Stands);
        break;
    case Does::Stands: // the time to shoot into it
        m_way.drive.stop();
        if (m_time < t.stays) break;
        if (shuts) does(Does::Shuts);
        else if (armed && sees && c.mayAttack(r.m_position)) does(Does::Fires), m_next = 0.6f; // it can't shut any more: it stands there and fires
        break;
    case Does::Shuts:
        m_way.drive.stop();
        if (m_time >= kShuts) does(Does::Rolls), m_goal = Driver::spot(r, c, r.m_lastSeen, 1.2f * t.stops, 2.6f);
        break;
    }
}

void Urchin::step(Robot& r, RobotContext& c, float dt) {
    const UrchinTuning& t = c.tuning->urchin;
    m_time += dt;
    const float seen = senses(r, c, {t.sees * (r.lost(m_head) ? 0.5f : 1.0f), 360.0f, 8.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    if (was != Mood::Hostile && r.m_mood == Mood::Hostile) m_goal = r.m_position;
    const bool rolls = blades(r) >= 3;
    if (m_way.leaves(r, c, t.speed, hull(), dt)) {
        if (m_does != Does::Rolls && m_does != Does::Shuts) does(Does::Shuts);
        if (m_does == Does::Shuts && m_time >= kShuts) does(Does::Rolls);
    } else if (r.m_mood == Mood::Hostile) {
        fights(r, c, dt, seen > 0.0f);
    } else {
        if (m_does == Does::Shuts && m_time >= kShuts) does(Does::Rolls);
        if (m_does == Does::Rolls) m_way.rounds(r, c, t.patrol, 0.6f * t.speed, dt);
        else if (m_does != Does::Shuts && rolls) does(Does::Shuts);
    }
    if (m_open > 0.05f || !rolls || r.stranded()) m_way.drive.stop();
    lampFor(r, c);
    m_way.step(r, c, 260.0f, 11.0f, dt);
    const bool open = m_does == Does::Opens || m_does == Does::Fires || m_does == Does::Stands || !rolls;
    m_open = math::saturate(m_open + (open ? dt / std::max(t.warning, 0.1f) : -dt / kShuts));
    // The guns come round to you: the nearest of them goes first.
    const float to = yawTo(r.m_lastSeen - r.m_position) - r.m_yaw, step = math::kTau / static_cast<float>(kBlades);
    if (m_does == Does::Fires) m_spins = math::damp(m_spins, 0.62f * (r.m_id % 2 ? 1.0f : -1.0f), 6.0f, dt);
    else if (m_does == Does::Opens) m_spins = math::clamp(4.0f * std::remainder(to - m_spin - 0.35f * step * (r.m_id % 2 ? 1.0f : -1.0f), step), -1.5f, 1.5f);
    else m_spins = math::damp(m_spins, 0.0f, 3.0f, dt);
    m_spin = wrap(m_spin + m_spins * dt);
    // It rolls over the ground exactly as far as it goes.
    if (dt > 0.0f && m_open <= 0.02f) {
        const vec3 go = m_way.moved() * dt;
        if (const float far = glm::length(go); far > 1.0e-5f) m_ball = glm::normalize(glm::angleAxis(far / kRadius, glm::normalize(glm::cross(math::kUp, go))) * m_ball);
    }
    pose(r, c, dt);
}

void Urchin::pose(Robot& r, RobotContext& c, float dt) {
    World& w = *c.world;
    const float s = m_open * kOpening;
    int stands = 0;
    vec3 missing(0.0f);
    for (int i = 0; i < 3; ++i) {
        const vec3 out = flat(m_print->nodes[static_cast<size_t>(m_print->find("ram_leg_" + std::to_string(i) + "_a"))].at);
        if (r.lost(m_legs[static_cast<size_t>(i)])) missing += glm::normalize(out);
        else ++stands;
    }
    const float up = between(s, 0.02f, 0.55f), lift = stands >= 2 ? 1.0f : stands == 1 ? 0.25f : 0.0f;
    const float hop = m_does == Does::Rolls ? 0.012f * std::sin(0.5f * r.m_clock) : 0.0f;
    m_high = math::lerp(kRadius, stands >= 2 && !r.m_dead ? kStandsAt : math::lerp(kRadius - 0.09f, kStandsAt, lift), up);
    // Upright before it opens: whichever way it lay, it turns that way up as it rises.
    const quat yaw = turnY(r.m_yaw), world = glm::slerp(m_ball, yaw, between(s, 0.0f, 0.34f));
    if (m_open >= 1.0f) m_ball = yaw;
    const quat tip = turnX(up * (0.26f * missing.z + m_lies)) * turnZ(up * -0.26f * missing.x);
    Transform& body = w.get<Transform>(joint("body"));
    m_kick = math::damp(m_kick, 0.0f, 20.0f, dt);
    body.position = m_way.drive.lean() * vec3(0, m_high + hop * 0.2f - 0.006f * m_kick, 0);
    body.rotation = glm::normalize(glm::inverse(yaw) * tip * world);
    const auto set = [&](const std::string& name, float share, bool turns) {
        const Sheet::One* o = m_sheet.of(*m_print, name);
        if (!o) return;
        Transform& t = w.get<Transform>(joint(name));
        t.position = restOf(name) + o->move * share;
        if (turns) t.rotation = Sheet::turn(*o, share);
    };
    for (int i = 0; i < 3; ++i) {
        set("leg_" + std::to_string(i), up, true);
        set("claw_" + std::to_string(i), between(s, 0.1f, 0.5f), true);
    }
    set("deck", between(s, 0.1f, 0.4f), false);
    const bool opening = m_does == Does::Opens || m_does == Does::Fires;
    for (int i = 0; i < kBlades; ++i) {
        const float later = 0.035f * static_cast<float>(i);
        set("blade_" + std::to_string(i), opening ? springs(s, 0.16f + later, 0.6f + later) : between(s, 0.16f + later, 0.6f + later), true);
        set("barrel_" + std::to_string(i), between(s, 0.72f, 0.98f) - 0.18f * m_kick * (m_open >= 1.0f ? 1.0f : 0.0f), false);
    }
    set("turret", between(s, 0.45f, 0.85f), false);
    w.get<Transform>(joint("turret")).rotation = turnY(m_spin * between(s, 0.5f, 0.9f));
    aimRams(w);
    if (!r.m_dead) glows(r, c, "weak_core", kAmber, m_open * (5.0f + 1.5f * std::sin(r.m_clock * 5.0f)));
}

void Urchin::loses(Robot& r, RobotContext& c, int part) {
    const std::string name = r.m_body.parts[static_cast<size_t>(part)].name;
    const vec3 back = -r.m_lastPush, up(0, 2.2f, 0);
    Off off;
    off.meshes = {name};
    off.parts = {name};
    off.push = 2.0f * back + up;
    off.spin = {c.random(-6, 6), c.random(-6, 6), c.random(-6, 6)};
    const std::string number = name.substr(name.size() - 1);
    if (part == m_guns) {
        off.on = joint("turret");
        off.meshes = {"part_guns", "part_head", "eye_lamp"};
        off.parts = {"part_guns", "part_head"};
        for (int i = 0; i < kBlades; ++i) {
            const std::string barrel = "part_barrel_" + std::to_string(i);
            r.m_body.parts[static_cast<size_t>(m_barrels[static_cast<size_t>(i)])].broken = true;
            off.meshes.push_back(barrel);
            off.parts.push_back(barrel);
        }
        r.m_body.parts[static_cast<size_t>(m_head)].broken = true;
        off.now = true;
        r.m_disarmed = true;
    } else if (part == m_head) {
        off.on = joint("head");
        off.meshes = {"part_head", "eye_lamp"};
    } else if (name.starts_with("part_barrel")) {
        off.on = joint("barrel_" + number);
        if (std::all_of(m_barrels.begin(), m_barrels.end(), [&](int b) { return r.lost(b); })) r.m_disarmed = true;
    } else if (name.starts_with("part_blade")) {
        off.on = joint("blade_" + number);
        off.how = Tear::Droop;
    } else {
        off.on = joint("leg_" + number);
        off.meshes = {name, "part_claw_" + number};
        off.now = true;
        if (std::all_of(m_legs.begin(), m_legs.end(), [&](int b) { return r.lost(b); })) r.m_crippled = true;
    }
    takeOff(r, c, off);
}

void Urchin::dies(Robot& r, RobotContext& c) {
    m_way.drive.stop();
    r.emit(c, Fx::PartBreak, r.m_position + vec3(0, 0.8f, 0));
    m_time = 0.0f;
}

void Urchin::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    m_time += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.7f)) : 0.0f);
    glows(r, c, "weak_core", kAmber, std::max(6.0f - 4.0f * t, 0.0f));
    m_way.step(r, c, 0.0f, 4.0f, dt);
    m_spins = math::damp(m_spins, 0.0f, 2.0f, dt);
    m_spin = wrap(m_spin + m_spins * dt);
    // Half shut: the blades fall in as far as nothing holds them, and it sinks onto its rim.
    m_open = m_open > 0.62f ? std::max(m_open - 0.55f * dt, 0.62f) : m_open;
    m_lies = math::damp(m_lies, 0.14f, 4.0f, dt);
    if (r.m_landed == 0.0f && t > 0.4f) r.m_landed = t, r.emit(c, Fx::RobotFall, r.m_position);
    pose(r, c, dt);
    if (t > 2.0f) r.m_finished = true;
}

} // namespace wl
