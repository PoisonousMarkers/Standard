// The Heron: a rail gun with wings. It comes down somewhere high, folds its wings, and its rail lights up from the
// back to the front: when the last light is on it fires, all along the line you can see. After a few shots, or when
// it is hit hard, it flies to the next place; that is when its cells are bare. Without a leg its shots go wide,
// without a wing it cannot leave.
#include "MachineParts.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413), kCold = color::hex(0x9fd8ff);
constexpr std::array<const char*, 2> kSides{"_L", "_R"};
constexpr int kCoils = 9, kVanes = 7;
constexpr float kMiddle = 1.30f; // m from its feet to its middle

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
vec3 triple(const Json& j) { return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()}; }
} // namespace

class Heron : public MachineOf<Heron>, Flyer {
public:
    void step(Robot& r, RobotContext& c, float dt) override;
    void loses(Robot& r, RobotContext& c, int part) override;
    void dies(Robot& r, RobotContext& c) override;
    void shutsDown(Robot& r, RobotContext& c, float dt) override;
    void poseNow(Robot& r, RobotContext& c) override { pose(r, c, 0.0f); }
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, 1.6f - 0.9f * m_low, 0); }
    vec3 facing(const Robot& r) const override { return yawForward(r.m_yaw); }
    bool busy(const Robot& r) const override { return r.m_warn > 0.0f; }
    void breaksOff(Robot& r, RobotContext&) override { r.m_warn = r.m_charge = 0.0f, r.m_railLocked = false; }
    bool hears(const Robot& r) const override { return !r.m_dead; }
    const char* doing() const override { constexpr const char* names[] = {"stands", "gets up", "flies", "comes down", "falls"}; return names[static_cast<int>(m_does)]; }

protected:
    float health(const std::string& part, const Tuning& tuning) const override {
        const HeronTuning& t = tuning.heron;
        return part == "core" ? t.core : part == "part_head" ? t.head : part == "part_rail" ? t.rail : part.starts_with("part_wing") ? t.wing : t.leg;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Does { Stands, Rises, Flies, Lands, Falls };
    void does(Does d) { m_does = d, m_time = 0.0f; }
    bool canFly(const Robot& r) const { return !r.lost(m_wings[0]) && !r.lost(m_wings[1]); }
    int legs(const Robot& r) const { return (r.lost(m_legParts[0]) ? 0 : 1) + (r.lost(m_legParts[1]) ? 0 : 1); }
    void fights(Robot& r, RobotContext& c, float dt, bool sees);
    void leaves(Robot& r, RobotContext& c, const vec3& from, float away);
    bool plunges(const Robot&) const override { return m_does == Does::Falls; }
    bool aloft(const Robot&) const override { return m_does == Does::Flies || m_does == Does::Lands || m_does == Does::Falls; }
    vec3 roost(Robot& r, RobotContext& c, const vec3& you, float away) const;
    void pose(Robot& r, RobotContext& c, float dt);

    Legs m_legs;
    std::array<int, 2> m_wings{}, m_legParts{};
    std::array<vec3, 2> m_axis{vec3(0, 1, 0), vec3(0, -1, 0)};
    vec3 m_fanAxis{0, 1, 0};
    float m_folds = math::radians(96.35f), m_shut = math::radians(5.5f), m_opens = math::radians(52.0f);
    int m_rail = -1, m_head = -1, m_shots = 0;
    Does m_does = Does::Stands;
    float m_time = 0.0f, m_fold = 1.0f, m_rest = 1.5f, m_kick = 0.0f, m_took = 0.0f, m_core = 0.0f, m_low = 0.0f, m_spin = 0.0f, m_sink = 0.0f, m_wait = 6.0f, m_tilt = 0.0f, m_drop = 0.0f;
    vec3 m_goal{0.0f}, m_tumble{0.0f};
};
std::shared_ptr<Automaton> makeHeron() { return std::make_shared<Heron>(); }

void Heron::built(Robot& r, RobotContext& c) {
    for (size_t i = 0; i < 2; ++i) {
        m_wings[i] = part(r, std::string("part_wing") + kSides[i]);
        m_legParts[i] = part(r, std::string("part_leg") + kSides[i]);
    }
    m_rail = part(r, "part_rail"), m_head = part(r, "part_head");
    if (const auto it = m_print->notes.find("folds"); it != m_print->notes.end()) {
        m_axis = {triple(it->at("wing_L").at("axis")), triple(it->at("wing_R").at("axis"))};
        m_folds = math::radians(it->at("wing_L").at("degrees").get<float>());
        m_fanAxis = triple(m_print->notes.at("fan_axis"));
    }
    r.m_gun = joint("rail");
    r.m_muzzle = joint("muzzle");
    m_legs.build(*this, {{"thigh_L", "shin_L", "shank_L", "toes_L", "foot_L", 0.0f}, {"thigh_R", "shin_R", "shank_R", "toes_R", "foot_R", 0.5f}});
    m_core = r.m_body.core;
    if (const float ground = over(c, r.m_position + vec3(0, 0.6f, 0)); r.m_position.y > ground + 0.5f) m_does = Does::Flies, m_fold = 0.0f;
    m_goal = roost(r, c, r.m_position, 6.0f);
    m_legs.stand(c, r.m_position, r.m_yaw);
    pose(r, c, 0.0f);
}

void Heron::keep(Keeper& k) {
    m_legs.keep(k);
    k.pick("does", m_does, 5);
    k("shots", m_shots, 0);
    k("time", m_time);
    k("fold", m_fold);
    k("rest", m_rest);
    k("kick", m_kick);
    k("took", m_took);
    k("core", m_core);
    k("low", m_low);
    k("spin", m_spin);
    k("sink", m_sink);
    k("wait", m_wait);
    k("tilt", m_tilt);
    k("drop", m_drop);
    k("goal", m_goal);
    k("tumble", m_tumble);
}

// Somewhere to stand, the higher the better, from where it sees `you`.
vec3 Heron::roost(Robot& r, RobotContext& c, const vec3& you, float away) const {
    vec3 best = vec3(r.m_position.x, over(c, r.m_position + vec3(0, 0.8f, 0)), r.m_position.z);
    float least = 60.0f;
    const float now = std::atan2(r.m_position.z - you.z, r.m_position.x - you.x);
    for (int i = 0; i < 32; ++i) {
        const float a = now + c.random(-2.6f, 2.6f), far = away * c.random(0.5f, 1.25f);
        const vec3 p = r.range(c).clamp(you + vec3(std::cos(a), 0.0f, std::sin(a)) * far, 1.6f);
        const RayHit hit = c.physics->raycast(Ray{vec3(p.x, you.y + 45.0f, p.z), vec3(0, -1, 0)}, 90.0f, kLayerWorld);
        vec3 at(p.x, hit ? hit.point.y : c.groundAt(p, you.y), p.z);
        if (hit && hit.normal.y < 0.94f) continue;
        if (at.y < c.water() + 0.3f) continue;
        // Room for both feet, all on one level.
        bool level = true;
        for (const vec3& o : {vec3(0.35f, 0, 0.35f), vec3(-0.35f, 0, 0.35f), vec3(0.35f, 0, -0.35f), vec3(-0.35f, 0, -0.35f)})
            if (hit) {
                const RayHit foot = c.physics->raycast(Ray{at + o + vec3(0, 0.5f, 0), vec3(0, -1, 0)}, 0.65f, kLayerWorld);
                level = level && foot && std::abs(foot.point.y - at.y) < 0.12f;
            }
        if (!level) continue;
        // And for its body, and for its wings on the way down.
        float tight = 0.0f;
        for (int k = 0; k < 8; ++k) {
            const vec3 side = yawForward(0.25f * math::kPi * static_cast<float>(k));
            if (const RayHit wall = c.physics->raycast(Ray{at + vec3(0, 1.2f, 0), side}, 2.4f, kLayerWorld)) tight = std::max(tight, 2.4f - wall.distance);
        }
        if (tight > 1.3f) continue;
        const vec3 from = at + vec3(0, 1.3f, 0), to = you + vec3(0, 1.2f, 0) - from;
        const float length = std::max(glm::length(to), 0.01f);
        float cost = 0.5f * std::abs(flatDistance(at, you) - away) - 2.2f * std::min(at.y - you.y, 14.0f) + 12.0f * tight + c.random(0.0f, 4.0f);
        if (flatDistance(at, r.m_position) < 6.0f) cost += 14.0f;
        if (c.physics->raycast(Ray{from, to / length}, length - 0.3f, kLayerWorld)) cost += 45.0f;
        cost += crowded(c.crew, r.m_id, at, from, you, false);
        if (cost < least) least = cost, best = at;
    }
    return best;
}

void Heron::leaves(Robot& r, RobotContext& c, const vec3& from, float away) {
    if (!canFly(r) || m_does != Does::Stands) return;
    breaksOff(r, c);
    m_goal = roost(r, c, from, away);
    if (flatDistance(m_goal, r.m_position) < 2.0f) return;
    does(Does::Rises);
    m_shots = 0;
    m_took = 0.0f;
    r.emit(c, Fx::RobotNotice, r.m_position + vec3(0, 1.4f, 0));
}

void Heron::fights(Robot& r, RobotContext& c, float dt, bool sees) {
    const HeronTuning& t = c.tuning->heron;
    const vec3 chest = sees ? c.playerThen.feet + vec3(0, 0.6f * c.playerThen.height, 0) : r.m_lastSeen + vec3(0, 1.1f, 0);
    m_rest -= dt;
    // Its whole body turns, its rail goes up and down.
    const vec3 pivot = vec3(c.world->worldMatrix(r.m_gun)[3]), to = chest - pivot;
    const float limit = math::radians(t.gunTurns) * dt * (r.m_warn > 0.0f ? 0.45f : 1.0f);
    if (!r.m_railLocked) {
        r.m_yaw = wrap(r.m_yaw + math::clamp(wrap(yawTo(to) - r.m_yaw), -limit, limit));
        // The barrel hangs under its joint and points a little down of itself.
        const float pitch = math::clamp(std::atan2(to.y + 0.13f, glm::length(flat(to))), -math::radians(62.0f), math::radians(28.0f));
        r.m_gunPitch += math::clamp(pitch - r.m_gunPitch, -limit, limit);
    }
    const bool armed = !r.lost(m_rail);
    if (r.m_warn > 0.0f) {
        r.m_warn -= dt;
        r.m_charge = 1.0f - math::saturate(r.m_warn / std::max(t.warning, 0.01f));
        if (!armed || (!r.m_railLocked && r.m_unseen > 0.7f)) {
            breaksOff(r, c);
            m_rest = 1.0f;
            return;
        }
        if (!r.m_railLocked && r.m_warn <= t.freezes) {
            r.m_railLocked = true;
            r.m_railFrom = r.muzzle(*c.world);
            r.m_railWay = r.gunWay(*c.world);
            r.emit(c, Fx::RailLocked, r.m_railFrom);
        }
        if (r.m_warn <= 0.0f) {
            c.rail(r.m_railFrom, r.m_railWay, t.damage, 160.0f);
            breaksOff(r, c);
            ++r.m_bursts;
            ++m_shots;
            m_kick = 1.0f;
            m_rest = t.every * c.random(0.85f, 1.2f);
        }
        return;
    }
    // Time to go: too many shots from here, too much of it back, or you are under it.
    const bool close = flatDistance(r.m_position, c.player.feet) < 8.0f && sees;
    if (m_shots >= t.stays || m_took > t.leaves || (close && m_time > 2.0f) || (r.m_unseen > 2.0f && m_time > 1.6f) || (!armed && m_time > 5.0f)) {
        if (canFly(r)) return leaves(r, c, r.m_lastSeen, armed ? t.keeps : 1.6f * t.keeps);
        m_shots = 0;
    }
    if (!armed || !sees || m_rest > 0.0f || m_fold < 0.98f || glm::dot(r.gunWay(*c.world), glm::normalize(chest - r.muzzle(*c.world))) < std::cos(math::radians(2.5f)) || firesThrough(c.crew, r.m_id, r.muzzle(*c.world), chest) || !c.mayAttack(r.m_position)) return;
    r.m_warn = std::max(t.warning, 0.01f);
    r.emit(c, Fx::RailCharge, r.muzzle(*c.world));
}

void Heron::step(Robot& r, RobotContext& c, float dt) {
    const HeronTuning& t = c.tuning->heron;
    m_time += dt;
    m_took += std::max(m_core - r.m_body.core, 0.0f);
    m_core = r.m_body.core;
    const float seen = senses(r, c, {t.sees * (r.lost(m_head) ? 0.5f : 1.0f), 200.0f, 10.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    const vec3 before = r.m_position;
    const float yaw = r.m_yaw;
    switch (m_does) {
    case Does::Stands:
        r.m_velocity = vec3(0.0f);
        if (r.m_mood == Mood::Hostile) fights(r, c, dt, seen > 0.0f);
        else {
            m_wait -= dt;
            // From up there it looks at one place after the other where you could be; then it goes to look from elsewhere.
            const Search::Spot* place = nullptr;
            if (r.m_mood == Mood::Searching) {
                if (!r.m_wits.began) r.beginSearch(c, 4);
                place = r.m_wits.search.next(r.m_position);
            }
            const vec3 to = (place ? place->at : r.m_lastSeen) - r.m_position;
            if (place && std::abs(wrap(yawTo(to) - r.m_yaw)) < 0.15f && (r.m_wits.stop += dt) > 1.3f) r.m_wits.search.done(), r.m_wits.stop = 0.0f;
            const float want = r.m_mood == Mood::Working ? r.m_yaw + 0.5f * std::sin(0.4f * r.m_clock) * dt : yawTo(to);
            r.m_yaw = wrap(r.m_yaw + math::clamp(wrap(want - r.m_yaw), -0.8f * dt, 0.8f * dt));
            r.m_gunPitch = math::damp(r.m_gunPitch, -0.12f, 2.0f, dt);
            if (m_wait <= 0.0f && r.m_mood == Mood::Working) {
                m_wait = c.random(9.0f, 16.0f);
                const vec3 mid = r.m_route.empty() ? vec3(r.m_home.centre().x, r.m_position.y, r.m_home.centre().z) : r.m_route[static_cast<size_t>(c.random(0.0f, static_cast<float>(r.m_route.size()) - 0.01f))];
                leaves(r, c, mid, 9.0f);
            } else if (r.m_mood == Mood::Searching && !place && m_time > 3.0f) r.m_wits.began = false, leaves(r, c, r.m_lastSeen, 0.6f * t.keeps);
        }
        break;
    case Does::Rises: // crouches, opens its wings, jumps
        r.m_gunPitch = math::damp(r.m_gunPitch, 0.0f, 4.0f, dt);
        if (m_time < 0.75f) break;
        if (r.m_velocity.y < 0.1f) {
            r.m_velocity = vec3(0, 4.6f, 0);
            if (c.fx) c.fx->push_back({Fx::RobotStep, r.m_position, math::kUp, static_cast<int>(r.m_kind), 0.8f});
        }
        if (!canFly(r)) does(Does::Stands);
        else if (m_time > 0.80f) does(Does::Flies);
        break;
    case Does::Flies:
    case Does::Lands: {
        const float away = flatDistance(r.m_position, m_goal), up = r.m_position.y - m_goal.y;
        const float ground = over(c, r.m_position + vec3(0, 0.6f, 0));
        vec3 want;
        if (m_does == Does::Flies) {
            const float cruise = m_goal.y + math::clamp(0.22f * away, 1.6f, 6.0f);
            want = flat(m_goal - r.m_position);
            const float speed = std::min(t.speed, 1.1f * away + 0.4f);
            want = away > 0.05f ? want / away * speed : vec3(0.0f);
            want.y = math::clamp(1.6f * (std::max(cruise, ground + 2.0f) - r.m_position.y), -4.0f, 5.5f);
            if (away < 1.0f && glm::length(flat(r.m_velocity)) < 1.6f) does(Does::Lands);
            if (m_time > 14.0f) m_goal = roost(r, c, r.m_position, 5.0f), m_time = 0.0f;
        } else { // straight down on its legs, slower and slower
            want = 1.8f * flat(m_goal - r.m_position);
            want.y = -math::clamp(1.3f * up, 0.7f, 3.2f);
            if (r.m_position.y - ground < 0.10f || up < 0.03f) {
                r.m_position.y = ground;
                m_drop = math::clamp(-0.35f * r.m_velocity.y, 0.3f, 1.0f);
                r.m_velocity = vec3(0.0f);
                m_legs.stand(c, r.m_position, r.m_yaw);
                does(Does::Stands);
                m_rest = std::max(m_rest, 0.9f);
                if (c.fx) c.fx->push_back({Fx::RobotStep, r.m_position, math::kUp, static_cast<int>(r.m_kind), 0.8f});
                break;
            }
        }
        Flight f;
        f.push = 9.0f;
        f.radius = m_does == Does::Lands ? 0.05f : 1.6f; // where it comes down there is room for its feet, and no more
        f.clear = m_does == Does::Lands ? -1.0f : 1.4f + kMiddle;
        f.quick = 5.0f;
        r.m_position.y += kMiddle; // it flies with its middle, not with its feet
        flies(r, c, want, f, dt);
        r.m_position.y -= kMiddle;
        const vec3 look = r.m_mood == Mood::Working && glm::length(flat(r.m_velocity)) > 1.0f ? r.m_velocity : r.m_mood == Mood::Working ? yawForward(r.m_yaw) : r.m_lastSeen - r.m_position;
        r.m_yaw = wrap(r.m_yaw + math::clamp(wrap(yawTo(look) - r.m_yaw), -2.4f * dt, 2.4f * dt));
        break;
    }
    case Does::Falls:
        if (falls(r, c, m_tumble, 0.55f, dt)) {
            r.emit(c, Fx::RobotFall, r.m_position);
            r.m_position.y -= 0.55f;
            r.m_body.core -= 90.0f; // it is a long way down
            m_low = 1.0f;
            m_tilt = 0.0f;
            r.m_velocity = vec3(0.0f);
            if (r.m_body.core <= 0.0f) {
                r.m_body.core = 0.0f;
                r.m_landed = 0.01f;
                r.die(c);
                return pose(r, c, dt);
            }
            r.m_pitch = r.m_roll = 0.0f;
            m_legs.stand(c, r.m_position, r.m_yaw);
            does(Does::Stands);
        }
        break;
    }
    const bool out = m_does == Does::Flies || m_does == Does::Lands || m_does == Does::Falls || (m_does == Does::Rises && m_time > 0.15f);
    m_fold = math::saturate(m_fold + (out ? -dt / 0.55f : dt / 0.8f));
    if (m_does == Does::Stands) {
        Legs::Numbers n;
        n.lift = 0.14f, n.quick = 0.24f, n.still = 0.10f, n.curl = 0.6f;
        m_legs.step(c, r.m_position, r.m_yaw, (r.m_position - before) / std::max(dt, 1.0e-4f), wrap(r.m_yaw - yaw) / std::max(dt, 1.0e-4f) * 0.5f, n, dt);
        r.m_pitch = math::damp(r.m_pitch, 0.0f, 7.0f, dt);
        r.m_roll = math::damp(r.m_roll, 0.0f, 7.0f, dt);
    }
    const float low = m_does == Does::Falls ? 0.0f : legs(r) == 0 ? 1.0f : m_does == Does::Rises ? 0.45f * std::sin(math::kPi * std::min(m_time / 0.75f, 1.0f)) : legs(r) == 1 ? 0.10f : 0.0f;
    m_low = math::damp(m_low, low, 6.0f, dt);
    lampFor(r, c);
    pose(r, c, dt);
}

void Heron::pose(Robot& r, RobotContext& c, float dt) {
    const HeronTuning& t = c.tuning->heron;
    World& w = *c.world;
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
    const bool airborne = m_does == Does::Flies || m_does == Does::Lands || m_does == Does::Falls;
    m_kick = math::damp(m_kick, 0.0f, 6.0f, dt);
    m_drop = math::damp(m_drop, 0.0f, 7.0f, dt);
    const bool one = legs(r) == 1 && !airborne && !r.m_dead;
    // On one leg it never stands quite still, and neither does its rail.
    const float wob = one ? math::radians(t.wobble) : 0.0f;
    const float wobX = wob * (std::sin(2.9f * r.m_clock) + 0.6f * std::sin(5.3f * r.m_clock)), wobZ = wob * (std::sin(2.3f * r.m_clock + 1.0f) + 0.6f * std::sin(4.1f * r.m_clock));
    const float breath = r.m_dead ? 0.0f : 0.006f * std::sin(1.6f * r.m_clock);
    Transform& body = w.get<Transform>(joint("body"));
    // In the air it turns about its middle, not about its feet.
    const quat lean = turnX(r.m_pitch + wobX + 0.05f * m_kick + m_tilt) * turnZ(r.m_roll + wobZ);
    const vec3 rest = restOf("body"), pivot = airborne ? vec3(0, kMiddle, 0) : vec3(0.0f);
    const vec3 falls_ = m_does == Does::Falls ? vec3(0, -kMiddle, 0) : vec3(0.0f);
    body.position = pivot + lean * (rest - pivot) + falls_ + vec3(one ? (r.lost(m_legParts[0]) ? 0.10f : -0.10f) : 0.0f, breath - 0.95f * m_low - 0.16f * m_drop, 0.07f * m_kick);
    body.rotation = lean;
    Transform& rail = w.get<Transform>(r.m_gun);
    rail.rotation = turnX(r.m_gunPitch - (airborne ? r.m_pitch : 0.0f));
    rail.position = restOf("rail") + rail.rotation * vec3(0, 0, 0.10f * m_kick);
    w.get<Transform>(joint("head")).rotation = turnX(math::clamp(0.7f * r.m_gunPitch - r.m_pitch, -0.7f, 0.4f)) * turnY(r.m_mood == Mood::Working && !r.m_dead ? 0.6f * std::sin(0.6f * r.m_clock) : 0.0f);
    m_spin = wrap(m_spin + (m_fold < 0.6f && !r.m_dead ? 58.0f : 0.0f) * dt);
    const float fold = smooth(m_fold), beats = airborne ? 0.02f * std::sin(9.0f * r.m_clock) : 0.0f;
    for (size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0f : -1.0f;
        w.get<Transform>(joint(std::string("wing") + kSides[i])).rotation = turnZ(side * beats) * glm::angleAxis(m_folds * fold, glm::normalize(m_axis[i]));
        const float roll = airborne ? 0.18f * side * math::clamp(r.m_roll * 3.0f, -1.0f, 1.0f) : 0.0f;
        for (int v = 1; v <= kVanes; ++v) w.get<Transform>(joint(std::string("vane") + kSides[i] + "_" + std::to_string(v))).rotation = turnX(math::lerp(m_opens, m_shut, fold) + roll);
        for (const char* end : {"F", "B"}) w.get<Transform>(joint(std::string("fan_") + kSides[i][1] + end)).rotation = glm::angleAxis(m_spin * side * (*end == 'F' ? 1.0f : -1.0f), m_fanAxis);
    }
    if (airborne && dt > 0.0f) { // its legs trail behind it, and reach for the ground when it lands
        const bool lands = m_does == Does::Lands;
        m_sink = math::damp(m_sink, lands ? 1.0f : 0.0f, 4.0f, dt);
        const mat4 on = w.worldMatrix(joint("body"));
        for (size_t i = 0; i < 2; ++i) {
            const vec3 foot = m_print->nodes[static_cast<size_t>(m_print->find(std::string("foot") + kSides[i]))].at - rest;
            Legs::Foot& f = m_legs.feet()[i];
            f.at = vec3(on * vec4(foot + math::lerp(vec3(0, 0.96f, 1.16f), vec3(0, 0.05f, -0.03f), m_sink), 1.0f));
            f.from = f.to = f.at;
            f.t = 1.0f;
        }
    }
    m_legs.bend(*this, w, r.m_yaw, 0.6f, airborne ? 0.85f * (1.0f - m_sink) : 0.0f);
    aimRams(w);
    // The rail lights up from the body to the muzzle; the last one is the shot.
    const float lit = r.m_warn > 0.0f ? (1.0f - math::saturate((r.m_warn - 0.05f) / std::max(t.warning - 0.05f, 0.01f))) * static_cast<float>(kCoils) : 0.0f;
    for (int i = 0; i < kCoils; ++i) {
        const float on = r.lost(m_rail) || r.m_dead ? 0.0f : math::saturate(lit - static_cast<float>(i));
        glows(r, c, "part_coil_" + std::to_string(i + 1), r.m_railLocked ? kRed : kCold, 0.5f + 18.0f * on + 12.0f * m_kick);
    }
    if (!r.m_dead) glows(r, c, "weak_core", kAmber, 4.5f + 1.2f * std::sin(r.m_clock * 3.1f));
}

void Heron::loses(Robot& r, RobotContext& c, int part) {
    const vec3 back = -r.m_lastPush;
    Off off;
    for (size_t i = 0; i < 2; ++i) {
        const std::string s = kSides[i], side = i == 0 ? "L" : "R";
        const vec3 out = yawRight(r.m_yaw) * (i == 0 ? -1.0f : 1.0f);
        if (part == m_wings[i]) {
            off.on = joint("wing" + s);
            off.meshes = {"part_wing" + s, "part_vanes" + s, "part_fan_" + side + "F", "part_fan_" + side + "B"};
            off.parts = {"part_wing" + s};
            off.how = m_fold > 0.5f ? Tear::Droop : Tear::Twist;
            off.push = 1.6f * out + 0.5f * r.m_velocity + back + vec3(0, 1.2f, 0);
            takeOff(r, c, off);
            if (m_does == Does::Flies || m_does == Does::Lands) { // out of the air
                does(Does::Falls);
                r.m_position.y += kMiddle;
                m_tumble = {0.25f, i == 0 ? -4.5f : 4.5f, i == 0 ? 0.35f : -0.35f};
            } else if (m_does == Does::Rises) does(Does::Stands);
            return;
        }
        if (part == m_legParts[i]) {
            off.on = joint("shin" + s);
            off.meshes = {"part_leg" + s, "part_shank" + s, "part_toes" + s};
            off.parts = {"part_leg" + s};
            off.sizedBy = 3;
            off.push = 1.5f * back + 0.8f * out + vec3(0, 1.0f, 0);
            off.now = true;
            takeOff(r, c, off);
            m_legs.feet()[i].lost = true;
            m_drop = 1.0f;
            r.m_roll += i == 0 ? 0.25f : -0.25f;
            return;
        }
    }
    off.push = 1.8f * back + vec3(0, 1.4f, 0);
    if (part == m_rail) {
        off.on = r.m_gun;
        off.meshes = {"part_rail"};
        for (int i = 1; i <= kCoils; ++i) off.meshes.push_back("part_coil_" + std::to_string(i));
        off.parts = {"part_rail"};
        off.how = Tear::Droop;
        breaksOff(r, c);
        r.m_disarmed = true;
    } else {
        off.on = joint("head");
        off.meshes = {"part_head", "eye_lamp"};
        off.parts = {"part_head"};
    }
    takeOff(r, c, off);
}

void Heron::dies(Robot& r, RobotContext& c) {
    breaksOff(r, c);
    if (r.m_burst) r.emit(c, Fx::PartBreak, place(*c.world, "core"));
    if (m_does == Does::Flies || m_does == Does::Lands) {
        does(Does::Falls);
        r.m_position.y += kMiddle;
        m_tumble = {c.random(-0.5f, 0.5f), c.random(-2.5f, 2.5f), c.random(-0.6f, 0.6f)};
    }
    m_time = 0.0f;
}

void Heron::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    m_time += dt;
    const float t = r.m_deadTime;
    r.status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 6.0f * (1.0f - math::saturate(t / 0.7f)) : 0.0f);
    glows(r, c, "weak_core", kAmber, std::max(6.0f - 4.0f * t, 0.0f));
    r.m_gunPitch = math::damp(r.m_gunPitch, -0.35f, 3.0f, dt);
    if (m_does == Does::Falls) {
        if (r.m_landed == 0.0f && falls(r, c, m_tumble, 0.55f, dt)) {
            r.m_landed = std::max(t, 0.01f);
            r.emit(c, r.m_position.y < c.water() + 0.8f ? Fx::Splash : Fx::RobotFall, r.m_position);
            r.m_position.y -= 0.55f;
            r.m_pitch = wrap(r.m_pitch), r.m_roll = wrap(r.m_roll);
            does(Does::Stands);
            m_low = 1.0f;
            m_legs.stand(c, r.m_position, r.m_yaw, 1.6f);
        }
    } else {
        // Its knees fold; it sits down, then falls forward over its rail.
        m_low = std::min(m_low + dt * (0.4f + 2.6f * m_low), 1.0f);
        m_tilt = math::damp(m_tilt, -0.16f * m_low, 6.0f, dt);
        r.m_pitch = math::damp(r.m_pitch, 0.0f, 6.0f, dt);
        r.m_roll = math::damp(r.m_roll, (r.m_id % 2 ? 0.14f : -0.14f) * m_low, 6.0f, dt);
        if (r.m_landed == 0.0f && m_low >= 1.0f) r.m_landed = t, r.emit(c, Fx::RobotFall, r.m_position);
    }
    m_fold = math::damp(m_fold, 0.72f, 1.5f, dt);
    pose(r, c, dt);
    if (r.m_landed > 0.0f && t > r.m_landed + 1.5f) r.m_finished = true;
}

} // namespace wl
