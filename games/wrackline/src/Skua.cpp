// The Skua: four motors, a gun on a ring under its nose and four small missiles on each side. It hangs in the
// air at a place it can see you from, winds its barrels up, fires, and moves on; when you have held still for a
// while it drops its missiles on you instead. With a motor gone it hangs from that corner, sinks and gets slow,
// but goes on firing. With two gone it comes down.
#include "Machine.h"
#include "Rockets.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413);
constexpr std::array<const char*, 4> kEnds{"FL", "FR", "RL", "RR"};
constexpr std::array<vec2, 4> kCorners{vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(1, 1)}; // right, back
constexpr int kMissiles = 8;
constexpr float kGap = 0.09f;     // s between one missile and the next
constexpr float kBelly = 0.34f;   // m from its middle to its underside
constexpr float kGunDown = 78.0f, kGunUp = 22.0f, kGunRound = 115.0f; // degrees its gun turns from straight ahead
constexpr float kFarthest = 42.0f; // m: from further away it does not fire

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
} // namespace

class Skua : public MachineOf<Skua>, Flyer {
public:
    void step(Robot& r, RobotContext& c, float dt) override;
    void loses(Robot& r, RobotContext& c, int part) override;
    void dies(Robot& r, RobotContext& c) override;
    void shutsDown(Robot& r, RobotContext& c, float dt) override;
    void poseNow(Robot& r, RobotContext& c) override { pose(r, c, 0.0f); }
    bool struck(const Robot& r, const RobotContext& c, int& part, float& damage) const override;
    bool weak(int part) const override { return std::find(m_motors.begin(), m_motors.end(), part) != m_motors.end(); }
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, -0.25f, 0); }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw + r.m_turretYaw); }
    bool threatens(const Robot&) const override { return m_left < kMissiles; }
    bool busy(const Robot& r) const override { return r.m_warn > 0.0f || r.m_shotsLeft > 0 || m_left < kMissiles; }
    void breaksOff(Robot& r, RobotContext& c) override;
    bool hears(const Robot& r) const override { return !r.m_crippled; }
    const char* doing() const override { return m_left < kMissiles ? "missiles" : m_lost >= 2 ? "falls" : m_lost == 1 ? "on three motors" : "flies"; }

protected:
    float health(const std::string& part, const Tuning& tuning) const override {
        const SkuaTuning& t = tuning.skua;
        return part == "core" ? t.core : part.starts_with("part_duct") ? t.duct : part == "part_gun" ? t.gun : t.missiles;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    void goes(Robot& r, RobotContext& c, float dt, bool sees);
    void shoots(Robot& r, RobotContext& c, float dt, bool sees);
    void missiles(Robot& r, RobotContext& c, float dt, bool sees);
    void aims(Robot& r, RobotContext& c, const vec3& at, float share, float dt);
    void pose(Robot& r, RobotContext& c, float dt);
    void ductOff(Robot& r, RobotContext& c, size_t i, const vec3& push, bool now);
    void lands(Robot& r, RobotContext& c);
    bool hasPod(const Robot& r, int side) const { return !r.lost(m_pods[static_cast<size_t>(side)]); }
    vec3 tube(const World& w, int number) const { return vec3(w.worldMatrix(m_tubes[static_cast<size_t>(number)])[3]); }

    std::array<int, 4> m_ducts{}, m_motors{};
    std::array<int, 2> m_pods{};
    std::array<Entity, kMissiles> m_tubes{};
    std::array<Entity, 2> m_mouths{};
    int m_gun = -1;

    vec3 m_goal{0.0f};
    float m_goalFor = 0.0f, m_rest = 0.0f, m_missileRest = 0.0f, m_kick = 0.0f, m_spin = 0.0f, m_swing = 0.0f;
    float m_blind = 0.0f;                // s it has not been able to shoot at you from where it is
    int m_lost = 0, m_salvo = 0, m_left = kMissiles, m_shots = 0;
    float m_since = 0.0f;
    std::array<vec3, kMissiles> m_marks{};
    vec3 m_tumble{0.0f};
    vec2 m_lies{0.0f};                   // how it comes to rest: pitch and roll
    bool m_down = false;
};
std::shared_ptr<Automaton> makeSkua() { return std::make_shared<Skua>(); }

void Skua::built(Robot& r, RobotContext& c) {
    for (size_t i = 0; i < 4; ++i) {
        m_ducts[i] = part(r, std::string("part_duct_") + kEnds[i]);
        m_motors[i] = part(r, std::string("weak_motor_") + kEnds[i]);
    }
    m_pods = {part(r, "part_missiles_L"), part(r, "part_missiles_R")};
    m_gun = part(r, "part_gun");
    for (int k = 0; k < kMissiles; ++k) m_tubes[static_cast<size_t>(k)] = joint((k % 2 == 0 ? "muzzle_L_" : "muzzle_R_") + std::to_string(k / 2 + 1)); // the sides take turns
    m_mouths = {joint("muzzle_L"), joint("muzzle_R")};
    r.m_gun = joint("gun");
    r.m_barrel = joint("barrel");
    r.m_muzzle = m_mouths[0];
    m_goal = r.m_position;
    m_missileRest = 4.0f;
    r.m_fanSpeed = 34.0f;
    pose(r, c, 0.0f);
}

void Skua::keep(Keeper& k) {
    k("goal", m_goal);
    k("goalFor", m_goalFor);
    k("rest", m_rest);
    k("missileRest", m_missileRest);
    k("kick", m_kick);
    k("spin", m_spin);
    k("swing", m_swing);
    k("blind", m_blind);
    k("lost", m_lost, 0, 4);
    k("salvo", m_salvo, 0);
    k("left", m_left, 0, kMissiles);
    k("shots", m_shots, 0);
    k("since", m_since);
    for (size_t i = 0; i < kMissiles; ++i) k(("mark" + std::to_string(i)).c_str(), m_marks[i]);
    k("tumble", m_tumble);
    k("liesPitch", m_lies.x, 7.0);
    k("liesRoll", m_lies.y, 7.0);
    k("down", m_down);
}

// Its motors are the soft spot of its ducts: a hit there is a hit on that duct, and a hard one.
bool Skua::struck(const Robot&, const RobotContext& c, int& part, float& damage) const {
    for (size_t i = 0; i < 4; ++i)
        if (part == m_motors[i]) part = m_ducts[i], damage *= c.tuning->shooting.weakPoint;
    return true;
}

// --- What it does with itself ----------------------------------------------------------------

void Skua::goes(Robot& r, RobotContext& c, float dt, bool sees) {
    const SkuaTuning& t = c.tuning->skua;
    const float limps = m_lost == 0 ? 1.0f : t.onThree, low = m_lost == 0 ? 0.0f : 2.2f;
    m_goalFor -= dt;
    const float there = glm::length(m_goal - r.m_position);
    float speed = t.speed * limps, yaw = r.m_yaw;
    const auto to = [&](const vec3& at) { return std::atan2(at.x - r.m_position.x, at.z - r.m_position.z) + math::kPi; };
    switch (r.m_mood) {
    case Mood::Working:
        speed = t.patrol;
        if (!r.m_route.empty()) {
            const vec3& stop = r.m_route[r.m_leg];
            m_goal = {stop.x, over(c, vec3(stop.x, r.m_position.y + 30.0f, stop.z)) + t.high, stop.z};
            if (glm::length(flat(m_goal - r.m_position)) < 2.0f && m_goalFor <= 0.0f) r.m_leg = (r.m_leg + 1) % r.m_route.size(), m_goalFor = 3.0f;
        } else if (m_goalFor <= 0.0f || there < 1.2f) {
            if (m_goalFor > 0.0f && there < 1.2f) { // hangs there and looks round
                m_goalFor = std::min(m_goalFor, 3.0f);
            } else {
                const vec3 at{c.random(r.m_home.min.x + 3.0f, r.m_home.max.x - 3.0f), 0.0f, c.random(r.m_home.min.y + 3.0f, r.m_home.max.y - 3.0f)};
                m_goal = {at.x, over(c, vec3(at.x, r.m_position.y + 30.0f, at.z)) + c.random(t.low, t.high), at.z};
                m_goalFor = glm::length(m_goal - r.m_position) / t.patrol + 6.0f;
            }
        }
        if (glm::length(flat(r.m_velocity)) > 0.8f) yaw = yawTo(r.m_velocity);
        break;
    case Mood::Curious:
    case Mood::Searching:
        speed = 0.7f * t.speed * limps;
        if (r.m_mood == Mood::Searching) {
            const vec3 place = looksForYou(r, c, 8.0f, dt);
            if (m_goalFor <= 0.0f || glm::length(flat(m_goal - place)) > 12.0f) m_goal = perch(r, c, place, 8.0f, t.low, t.high), m_goalFor = 3.5f;
            yaw = to(place);
            break;
        }
        if (m_goalFor <= 0.0f) m_goal = perch(r, c, r.m_lastSeen, 13.0f, t.low, t.high), m_goalFor = 5.0f;
        yaw = to(r.m_lastSeen);
        break;
    case Mood::Hostile: {
        const float away = glm::length(flat(r.m_position - r.m_lastSeen));
        const bool fires = busy(r);
        m_blind = sees ? 0.0f : m_blind + dt;
        if (!fires && (m_goalFor <= 0.0f || m_blind > 0.9f || away < 0.45f * t.keeps)) {
            m_goal = perch(r, c, r.m_lastSeen, t.keeps, t.low, t.high);
            m_goalFor = c.random(3.5f, 5.0f);
            m_blind = 0.0f;
        }
        if (fires) speed *= 0.35f; // it drifts on while it fires
        yaw = to(r.m_lastSeen);
        break;
    }
    }
    vec3 want = m_goal - vec3(0, low, 0) - r.m_position;
    if (const float far = glm::length(want); far > 0.01f) want *= std::min(speed, 1.1f * far) / far;
    if (r.m_mood != Mood::Working || there < 1.5f) { // never quite still
        const float a = r.m_clock + static_cast<float>(r.m_id);
        want += vec3(0.30f * std::sin(0.9f * a), 0.22f * std::sin(1.7f * a), 0.30f * std::cos(1.1f * a));
    }
    Flight f;
    f.push = 8.0f * limps;
    f.radius = 1.55f;
    if (m_lost > 0) {
        // It hangs from the corner that has nothing under it, and fights that.
        vec2 corner(0.0f);
        for (size_t i = 0; i < 4; ++i)
            if (r.lost(m_ducts[i])) corner += kCorners[i];
        const float struggles = 0.035f * std::sin(r.m_clock * 7.3f) + 0.025f * std::sin(r.m_clock * 11.9f);
        f.hangs = {(0.17f + struggles) * corner.y, (-0.19f + struggles) * corner.x};
        f.quick = 4.0f;
        want.y += 0.5f * std::sin(r.m_clock * 2.6f);
        yaw += 0.30f * std::sin(r.m_clock * 1.3f);
    }
    flies(r, c, want, f, dt);
    const float off = wrap(yaw - r.m_yaw), most = math::radians(m_lost > 0 ? 55.0f : 130.0f);
    m_spin = math::damp(m_spin, math::clamp(off * 3.0f, -most, most), 5.0f, dt);
    r.m_yaw = wrap(r.m_yaw + m_spin * dt);
}

void Skua::aims(Robot& r, RobotContext& c, const vec3& at, float share, float dt) {
    const World& w = *c.world;
    const float limit = math::radians(c.tuning->skua.gunTurns * (m_lost > 0 ? 0.7f : 1.0f)) * share * dt;
    // In the frame of its body as it leans now.
    const quat body = turnY(r.m_yaw) * turnX(r.m_pitch) * turnZ(r.m_roll);
    const vec3 to = glm::inverse(body) * (at - vec3(w.worldMatrix(r.m_gun)[3]));
    const float yaw = math::clamp(yawTo(to), -math::radians(kGunRound), math::radians(kGunRound));
    const float pitch = math::clamp(std::atan2(to.y, std::max(glm::length(flat(to)), 0.05f)), -math::radians(kGunDown), math::radians(kGunUp));
    r.m_turretYaw += math::clamp(yaw - r.m_turretYaw, -limit, limit);
    r.m_gunPitch += math::clamp(pitch - r.m_gunPitch, -limit, limit);
}

void Skua::shoots(Robot& r, RobotContext& c, float dt, bool sees) {
    const SkuaTuning& t = c.tuning->skua;
    const World& w = *c.world;
    if (r.lost(m_gun)) return;
    const vec3 chest = c.playerThen.feet + vec3(0.0f, 0.6f * c.playerThen.height, 0.0f);
    const vec3 at = sees ? chest : r.m_lastSeen + vec3(0, 1, 0);
    m_rest -= dt;
    if (r.m_shotsLeft > 0) {
        aims(r, c, at, 0.45f, dt); // it follows, but slower than you run past
        r.m_shotTimer -= dt;
        while (r.m_shotsLeft > 0 && r.m_shotTimer <= 1.0e-4f) {
            const Entity mouth = m_mouths[static_cast<size_t>(m_shots++ % 2)];
            const mat4 m = w.worldMatrix(mouth);
            const vec3 way = -glm::normalize(vec3(m[2]));
            const float off = math::radians(t.spread);
            c.shoot(vec3(m[3]), glm::normalize(way + yawRight(yawTo(way)) * c.random(-off, off) + vec3(0, c.random(-off, off), 0)), t.damage);
            if (c.fx) c.fx->push_back({Fx::RobotMuzzle, vec3(m[3]), way, static_cast<int>(r.m_kind), 0.4f});
            m_kick = std::min(m_kick + 0.45f, 1.0f);
            --r.m_shotsLeft;
            r.m_shotTimer += t.burstTime / static_cast<float>(std::max(t.shots, 1));
        }
        if (r.m_shotsLeft == 0) m_rest = t.burstEvery * c.random(0.85f, 1.2f);
        return;
    }
    aims(r, c, at, 1.0f, dt);
    if (r.m_warn > 0.0f) {
        r.m_warn -= dt;
        r.m_charge = 1.0f - math::saturate(r.m_warn / std::max(t.warning, 0.01f));
        if (r.m_unseen > 0.5f) { // you are behind something: it saves its rounds
            r.m_warn = r.m_charge = 0.0f;
            m_rest = 0.6f;
        } else if (r.m_warn <= 0.0f) {
            r.m_warn = r.m_charge = 0.0f;
            r.m_shotsLeft = t.shots;
            r.m_shotTimer = 0.0f;
            ++r.m_bursts;
        }
        return;
    }
    if (!sees || m_rest > 0.0f || m_left < kMissiles || glm::length(at - r.m_position) > kFarthest) return;
    // Only once its gun is all but on you.
    const vec3 way = r.gunWay(w), to = glm::normalize(at - r.muzzle(w));
    if (glm::dot(way, to) < std::cos(math::radians(14.0f)) || firesThrough(c.crew, r.m_id, r.muzzle(w), at) || !c.mayAttack(r.m_position)) return;
    r.m_warn = std::max(t.warning, 0.01f);
    r.emit(c, Fx::BarrelsSpin, r.muzzle(w));
}

void Skua::missiles(Robot& r, RobotContext& c, float dt, bool sees) {
    const SkuaTuning& t = c.tuning->skua;
    const World& w = *c.world;
    if (m_left < kMissiles) {
        m_since += dt;
        for (; m_left < kMissiles && m_since >= 0.30f + kGap * static_cast<float>(m_left); ++m_left)
            if (hasPod(r, m_left % 2)) {
                if (c.rockets) c.rockets->launch(c, m_salvo, m_left, tube(w, m_left));
                r.m_pitch += 0.012f;
            }
        return;
    }
    m_missileRest -= dt * (r.lost(m_gun) ? 1.8f : 1.0f); // it has nothing else to do then
    const float away = glm::length(flat(c.playerThen.feet - r.m_position));
    if (!sees || !c.rockets || m_missileRest > 0.0f || r.m_warn > 0.0f || r.m_shotsLeft > 0 || away < 8.0f || away > 34.0f) return;
    if ((!hasPod(r, 0) && !hasPod(r, 1)) || !c.mayAttack(r.m_position)) return;
    // A crooked line of them across the way you are going: along it is no way out, aside is.
    m_salvo = c.rockets->salvo();
    m_since = 0.0f;
    m_left = 0;
    m_missileRest = t.missileEvery * c.random(0.85f, 1.2f);
    const vec3 going = flat(c.playerThen.velocity), from = c.playerThen.feet;
    const vec3 along = glm::length(going) > 1.0f ? glm::normalize(going) : yawForward(c.random(0.0f, math::kTau));
    const vec3 aside(-along.z, 0.0f, along.x);
    RocketKind kind;
    kind.damage = t.missileDamage;
    kind.radius = t.missileRadius;
    kind.mostHits = 2;
    kind.arc = 2.5f;
    kind.light = true;
    for (int k = 0; k < kMissiles; ++k) {
        const float n = static_cast<float>(k);
        const vec3 at = from + along * (t.missileSpread * 0.62f * (n - 2.5f)) + aside * (t.missileSpread * (k % 2 ? 0.45f : -0.45f) + c.random(-0.3f, 0.3f));
        m_marks[static_cast<size_t>(k)] = onGround(c, at, from);
        const float leaves = 0.30f + kGap * n;
        if (hasPod(r, k % 2)) c.rockets->markArc(c, m_salvo, k, kind, tube(w, k), m_marks[static_cast<size_t>(k)], leaves, std::max(t.missileWarning - leaves, 0.4f));
    }
    r.emit(c, Fx::PodUp, r.m_position);
}

void Skua::breaksOff(Robot& r, RobotContext& c) {
    r.m_warn = r.m_charge = 0.0f;
    r.m_shotsLeft = 0;
    if (m_left < kMissiles && c.rockets) c.rockets->drop(m_salvo);
    m_left = kMissiles;
}

void Skua::step(Robot& r, RobotContext& c, float dt) {
    const SkuaTuning& t = c.tuning->skua;
    if (r.m_crippled) {
        r.m_fanSpeed = std::max(r.m_fanSpeed - 12.0f * dt, 0.0f);
        r.m_clock += dt;
        if (falls(r, c, m_tumble, kBelly, dt)) lands(r, c);
        pose(r, c, dt);
        return;
    }
    const float seen = senses(r, c, {t.sees, 200.0f, 12.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    if (r.m_moodTime <= dt) m_goalFor = 0.0f, m_rest = std::max(m_rest, 0.4f), m_missileRest = std::max(m_missileRest, 3.0f); // it has just changed its mind
    if (r.m_mood == Mood::Hostile) {
        shoots(r, c, dt, seen > 0.0f);
        missiles(r, c, dt, seen > 0.0f);
    } else if (r.m_mood == Mood::Working) { // looks round, along the ground
        const vec3 at = r.m_position + yawForward(r.m_yaw + 0.8f * std::sin(0.7f * r.m_clock)) * 14.0f - vec3(0, 7, 0);
        aims(r, c, at, 0.4f, dt);
    } else {
        aims(r, c, r.m_lastSeen + vec3(3.0f * std::sin(1.4f * r.m_clock), 1.0f, 3.0f * std::cos(1.1f * r.m_clock)), 0.7f, dt);
    }
    goes(r, c, dt, seen > 0.0f);
    lampFor(r, c);
    r.m_fanSpeed = math::damp(r.m_fanSpeed, 34.0f + 1.3f * glm::length(r.m_velocity) + 9.0f * static_cast<float>(m_lost), 3.0f, dt);
    pose(r, c, dt);
}

void Skua::pose(Robot& r, RobotContext& c, float dt) {
    World& w = *c.world;
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
    const float shiver = r.m_dead || r.m_crippled ? 0.0f : 0.004f * std::sin(r.m_clock * 61.0f) * (1.0f + 3.0f * static_cast<float>(m_lost));
    w.get<Transform>(joint("body")).rotation = turnX(r.m_pitch + shiver) * turnZ(r.m_roll - shiver);
    w.get<Transform>(joint("turret")).rotation = turnY(r.m_turretYaw);
    m_kick = math::damp(m_kick, 0.0f, 18.0f, dt);
    Transform& gun = w.get<Transform>(r.m_gun);
    gun.rotation = turnX(r.m_gunPitch);
    gun.position = restOf("gun") + gun.rotation * vec3(0, 0, 0.045f * m_kick);
    r.m_fanTurn = wrap(r.m_fanTurn + r.m_fanSpeed * dt);
    for (size_t i = 0; i < 4; ++i) {
        const float way = i == 0 || i == 3 ? 1.0f : -1.0f; // across the corners they turn alike
        w.get<Transform>(joint(std::string("fan_") + kEnds[i])).rotation = turnY(way * r.m_fanTurn + static_cast<float>(i));
    }
    if (!r.m_dead)
        for (size_t i = 0; i < 4; ++i)
            if (!r.lost(m_ducts[i])) glows(r, c, std::string("weak_motor_") + kEnds[i], kAmber, 4.5f + 1.2f * std::sin(r.m_clock * 5.0f + static_cast<float>(i)));
}

// --- Coming apart ----------------------------------------------------------------------------

void Skua::ductOff(Robot& r, RobotContext& c, size_t i, const vec3& push, bool now) {
    const std::string end = kEnds[i];
    Off off;
    off.on = joint("duct_" + end);
    off.meshes = {"part_duct_" + end, "part_motor_" + end, "weak_motor_" + end, "part_fan_" + end};
    off.parts = {"part_duct_" + end, "weak_motor_" + end};
    off.how = Tear::Twist;
    off.push = push + 0.6f * r.m_velocity;
    off.spin = {c.random(-2, 2), i % 2 ? 9.0f : -9.0f, c.random(-2, 2)}; // its fan still turns
    off.now = now;
    takeOff(r, c, off);
}

void Skua::loses(Robot& r, RobotContext& c, int part) {
    const vec3 back = -r.m_lastPush;
    for (size_t i = 0; i < 4; ++i) {
        if (part != m_ducts[i]) continue;
        const vec3 out = turnY(r.m_yaw) * glm::normalize(vec3(kCorners[i].x, 0.0f, kCorners[i].y));
        ductOff(r, c, i, out * 2.2f + 0.5f * back + vec3(0, 1.8f, 0), false);
        ++m_lost;
        // The corner drops away from under it.
        r.m_velocity.y -= 1.6f;
        r.m_pitch += 0.22f * kCorners[i].y;
        r.m_roll -= 0.25f * kCorners[i].x;
        m_spin += (i == 0 || i == 3 ? 2.2f : -2.2f);
        if (m_lost < 2 || r.m_crippled || r.m_dead) return;
        breaksOff(r, c);
        r.m_crippled = true;
        vec2 lost(0.0f);
        for (size_t k = 0; k < 4; ++k)
            if (r.lost(m_ducts[k])) lost += kCorners[k];
        // Two on one side: it rolls over that side. Across the corners: it goes down flat, turning like a leaf.
        const bool across = glm::length(lost) < 0.5f;
        m_tumble = {0.55f * lost.y, across ? 6.5f : 2.4f, -0.65f * lost.x};
        m_lies = {across ? 0.10f : 0.09f * lost.y, across ? -0.08f : -0.10f * lost.x};
        return;
    }
    if (part == m_gun) {
        r.m_warn = r.m_charge = 0.0f;
        r.m_shotsLeft = 0;
        r.m_disarmed = !hasPod(r, 0) && !hasPod(r, 1);
        Off off;
        off.on = r.m_gun;
        off.meshes = {"part_gun", "eye_lamp"};
        off.parts = {"part_gun"};
        off.how = Tear::Droop;
        off.push = back + 0.7f * r.m_velocity;
        takeOff(r, c, off);
        return;
    }
    for (int side = 0; side < 2; ++side) {
        if (part != m_pods[static_cast<size_t>(side)]) continue;
        const std::string end = side == 0 ? "_L" : "_R";
        r.m_disarmed = r.lost(m_gun) && !hasPod(r, 1 - side);
        r.emit(c, Fx::PartBreak, vec3(c.world->worldMatrix(joint("missiles" + end))[3]), yawRight(r.m_yaw) * (side == 0 ? -1.0f : 1.0f));
        r.m_roll += side == 0 ? -0.3f : 0.3f; // they went off in their pod
        Off off;
        off.on = joint("missiles" + end);
        off.meshes = {"part_missiles" + end};
        off.parts = {"part_missiles" + end};
        off.push = yawRight(r.m_yaw) * (side == 0 ? -2.0f : 2.0f) + 0.6f * r.m_velocity + vec3(0, 0.8f, 0);
        takeOff(r, c, off);
        if (c.rockets && m_left < kMissiles && r.m_disarmed) breaksOff(r, c);
    }
}

void Skua::dies(Robot& r, RobotContext& c) {
    breaksOff(r, c);
    if (r.m_crippled) return; // it is falling already
    r.m_crippled = true;
    m_tumble = {c.random(-0.5f, -0.2f), c.random(-2.0f, 2.0f), c.random(0.3f, 0.7f) * (r.m_id % 2 ? 1.0f : -1.0f)};
    m_lies = {-0.07f, 0.12f * (r.m_id % 2 ? 1.0f : -1.0f)};
}

void Skua::lands(Robot& r, RobotContext& c) {
    if (m_down) return;
    m_down = true;
    if (!r.m_dead) {
        r.m_body.core = 0.0f;
        r.die(c);
    }
    r.m_landed = std::max(r.m_deadTime, 0.01f);
    r.m_warn = 0.0f;
    r.emit(c, r.m_position.y < c.water() + 0.3f ? Fx::Splash : Fx::RobotFall, r.m_position);
    // Rolled over in the air it lies on its back; else it settles on its belly.
    const auto near = [](float now, float rest) { return rest + math::kTau * std::round((now - rest) / math::kTau); };
    const float pitch = r.m_pitch, roll = r.m_roll;
    const bool back = std::cos(pitch) * std::cos(roll) < -0.2f;
    m_lies = {near(pitch, m_lies.x), near(roll, m_lies.y + (back ? math::kPi : 0.0f))};
    // What hit first comes off.
    int gone = 0;
    for (size_t i = 0; i < 4; ++i) {
        const Entity duct = joint(std::string("duct_") + kEnds[i]);
        if (isOff(std::string("part_duct_") + kEnds[i])) continue;
        const float low = c.world->worldMatrix(duct)[3].y;
        if (gone >= 2 || (low > r.m_position.y + 0.1f && gone > 0)) continue;
        const vec3 out = turnY(r.m_yaw) * glm::normalize(vec3(kCorners[i].x, 0.0f, kCorners[i].y));
        r.m_body.parts[static_cast<size_t>(m_ducts[i])].broken = true;
        ductOff(r, c, i, out * c.random(1.5f, 3.0f) + vec3(0, c.random(1.5f, 2.6f), 0), true);
        ++gone;
    }
    if (!isOff("part_gun")) {
        r.m_body.parts[static_cast<size_t>(m_gun)].broken = true;
        Off off;
        off.on = r.m_gun;
        off.meshes = {"part_gun", "eye_lamp"};
        off.parts = {"part_gun"};
        off.push = flat(r.m_velocity) * 0.5f + vec3(0, 1.6f, 0);
        off.now = true;
        takeOff(r, c, off);
    }
    r.m_velocity = flat(r.m_velocity) * 0.35f;
}

void Skua::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    r.m_fanSpeed = std::max(r.m_fanSpeed - 20.0f * dt, 0.0f);
    const float power = 6.0f * (1.0f - math::saturate(r.m_deadTime / 0.7f));
    r.status(c, kRed, std::fmod(r.m_deadTime, 0.13f) < 0.07f ? power : 0.0f);
    for (size_t i = 0; i < 4; ++i) glows(r, c, std::string("weak_motor_") + kEnds[i], kAmber, std::max(4.0f - 3.0f * r.m_deadTime, 0.0f));
    if (!m_down) {
        if (falls(r, c, m_tumble, kBelly, dt)) lands(r, c);
    } else {
        // It slides out and rocks to a stop.
        const vec3 next = r.m_position + r.m_velocity * dt;
        const float ground = c.groundAt(next, next.y - kBelly);
        r.m_position = {next.x, c.water() > ground + 0.4f ? r.m_position.y : std::max(ground, over(c, next + vec3(0, 0.3f, 0))) + kBelly, next.z};
        r.m_velocity = flat(r.m_velocity) * std::max(1.0f - 5.0f * dt, 0.0f);
        const float since = r.m_deadTime - r.m_landed;
        m_swing = 0.10f * std::exp(-4.0f * since) * std::sin(17.0f * since);
        r.m_pitch = math::damp(r.m_pitch, m_lies.x + m_swing, 11.0f, dt);
        r.m_roll = math::damp(r.m_roll, m_lies.y - m_swing, 11.0f, dt);
        r.m_gunPitch = math::damp(r.m_gunPitch, -0.3f, 6.0f, dt);
        if (since > 1.6f) r.m_finished = true;
    }
    pose(r, c, dt);
}

} // namespace wl
