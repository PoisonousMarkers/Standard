// The Rookery: a ring with six drones on its arms. They are its lift and its weapon both. A drone flares up, lets
// go of its arm, climbs out and dives at you; what it misses it comes round for again, and then flies home. While
// one is out the ring hangs lower and leans to where it is missing. Every drone that bursts or is shot down is lift
// it does not get back. With three left it comes for you with the last of them; with two it falls.
#include "Machine.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kRed = color::hex(0xff2413), kLamp = color::hex(0xeaf1ff);
constexpr size_t kDrones = 6;
constexpr const char* kNames[kDrones] = {"_A", "_B", "_C", "_D", "_E", "_F"};
constexpr float kBelly = 0.37f;     // m from its middle to its underside
constexpr float kGrown = 34.0f;     // radians/s a fan turns that carries it
constexpr float kLastWarning = 1.1f; // s

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
quat turnZ(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
} // namespace

class Rookery : public MachineOf<Rookery>, Flyer {
public:
    void step(Robot& r, RobotContext& c, float dt) override;
    void loses(Robot& r, RobotContext& c, int part) override;
    void dies(Robot& r, RobotContext& c) override;
    void shutsDown(Robot& r, RobotContext& c, float dt) override;
    void poseNow(Robot& r, RobotContext& c) override { pose(r, c, 0.0f); }
    vec3 eye(const Robot& r) const override { return r.m_position + vec3(0, 0.1f, 0); }
    bool threatens(const Robot&) const override {
        return std::any_of(m_drones.begin(), m_drones.end(), [](const Drone& d) { return d.is == Is::Warns || d.is == Is::Dives; });
    }
    bool busy(const Robot& r) const override { return threatens(r); }
    void breaksOff(Robot& r, RobotContext& c) override;
    bool hears(const Robot& r) const override { return !r.m_crippled; }
    const char* doing() const override { return m_last > 0.0f ? "its last" : left() < static_cast<int>(kDrones) ? "drones lost" : "flies"; }

protected:
    float health(const std::string& part, const Tuning& tuning) const override {
        const RookeryTuning& t = tuning.rookery;
        return part == "core" ? t.core : part == "part_sensor" ? t.sensor : t.drone;
    }
    void built(Robot& r, RobotContext& c) override;
    void keep(Keeper& k) override;

private:
    enum class Is { Home, Warns, Dives, Returns, Gone };
    struct Drone {
        Is is = Is::Home;
        float time = 0.0f;   // since it became that
        float out = 0.0f;    // since it let go
        float fresh = 0.0f;  // until it goes again, s
        float blind = 0.0f;
        vec3 at{0.0f}, speed{0.0f};
        float yaw = 0.0f, pitch = 0.0f, roll = 0.0f, fan = 0.0f;
        bool climbs = true;  // out of its arm, or round for another pass
    };
    int left() const { return static_cast<int>(std::count_if(m_drones.begin(), m_drones.end(), [](const Drone& d) { return d.is != Is::Gone; })); }
    int carrying() const { return static_cast<int>(std::count_if(m_drones.begin(), m_drones.end(), [](const Drone& d) { return d.is == Is::Home || d.is == Is::Warns; })); }
    void does(Drone& d, Is what) const { d.is = what, d.time = 0.0f; }
    void throws(Robot& r, RobotContext& c, size_t i) ;
    void goes(Robot& r, RobotContext& c, float dt, bool sees);
    void picks(Robot& r, RobotContext& c, float dt, bool sees);
    void lasts(Robot& r, RobotContext& c, float dt);
    void droneFlies(Robot& r, RobotContext& c, size_t i, float dt);
    void bursts(Robot& r, RobotContext& c, size_t i, const vec3& at, const vec3& n, bool harm);
    void gone(Robot& r, RobotContext& c, size_t i, bool asPieces);
    void falls(Robot& r, RobotContext& c);
    void lands(Robot& r, RobotContext& c);
    void pose(Robot& r, RobotContext& c, float dt);
    vec3 arm(const Robot& r, size_t i) const { return turnY(r.m_yaw) * glm::normalize(flat(m_arms[i])); }

    std::array<Drone, kDrones> m_drones;
    std::array<int, kDrones> m_parts{};
    std::array<Entity, kDrones> m_nodesOf{}, m_fansOf{};
    std::array<vec3, kDrones> m_arms{};
    int m_sensor = -1;
    vec3 m_goal{0.0f}, m_tumble{0.0f};
    vec2 m_lies{0.0f};
    float m_goalFor = 0.0f, m_next = 2.0f, m_spin = 0.0f, m_blind = 0.0f, m_last = 0.0f, m_swing = 0.0f;
    bool m_down = false;
};
std::shared_ptr<Automaton> makeRookery() { return std::make_shared<Rookery>(); }

void Rookery::built(Robot& r, RobotContext& c) {
    for (size_t i = 0; i < kDrones; ++i) {
        m_parts[i] = part(r, std::string("part_drone") + kNames[i]);
        m_nodesOf[i] = joint(std::string("drone") + kNames[i]);
        m_fansOf[i] = joint(std::string("fan") + kNames[i]);
        m_arms[i] = restOf(std::string("drone") + kNames[i]);
        m_drones[i].fan = static_cast<float>(i);
    }
    m_sensor = part(r, "part_sensor");
    m_goal = r.m_position;
    pose(r, c, 0.0f);
}

void Rookery::keep(Keeper& k) {
    for (size_t i = 0; i < kDrones; ++i) {
        const std::string n = std::string("drone") + kNames[i];
        Drone& d = m_drones[i];
        k.pick((n + "Is").c_str(), d.is, 5);
        k((n + "Time").c_str(), d.time);
        k((n + "Out").c_str(), d.out);
        k((n + "Fresh").c_str(), d.fresh);
        k((n + "Blind").c_str(), d.blind);
        k((n + "At").c_str(), d.at);
        k((n + "Speed").c_str(), d.speed);
        k((n + "Yaw").c_str(), d.yaw);
        k((n + "Pitch").c_str(), d.pitch);
        k((n + "Roll").c_str(), d.roll);
        k((n + "Fan").c_str(), d.fan);
        k((n + "Climbs").c_str(), d.climbs);
    }
    k("goal", m_goal);
    k("tumble", m_tumble);
    k("liesPitch", m_lies.x);
    k("liesRoll", m_lies.y);
    k("goalFor", m_goalFor);
    k("next", m_next);
    k("spin", m_spin);
    k("blind", m_blind);
    k("last", m_last);
    k("swing", m_swing);
    k("down", m_down);
}

// --- The ring --------------------------------------------------------------------------------

void Rookery::goes(Robot& r, RobotContext& c, float dt, bool sees) {
    const RookeryTuning& t = c.tuning->rookery;
    const int carry = carrying(), all = left();
    // What does not carry it lets it hang lower and makes it slow.
    const float share = static_cast<float>(carry) / static_cast<float>(kDrones), low = 0.55f * static_cast<float>(static_cast<int>(kDrones) - carry);
    m_goalFor -= dt;
    float speed = t.speed * math::lerp(0.4f, 1.0f, share);
    const float there = glm::length(flat(m_goal - r.m_position));
    if (m_last > 0.0f) { // straight at you
        m_goal = r.m_lastSeen + vec3(0.0f, 5.2f + low, 0.0f);
        const float ground = over(c, r.m_position + vec3(0, 0.5f, 0));
        m_goal.y = std::max(m_goal.y, ground + 3.0f + low);
        speed = 1.25f * t.speed;
    } else switch (r.m_mood) {
    case Mood::Working:
        speed = t.patrol;
        if (!r.m_route.empty()) {
            const vec3& stop = r.m_route[r.m_leg];
            m_goal = {stop.x, over(c, vec3(stop.x, r.m_position.y + 30.0f, stop.z)) + t.high, stop.z};
            if (there < 2.0f && m_goalFor <= 0.0f) r.m_leg = (r.m_leg + 1) % r.m_route.size(), m_goalFor = 5.0f;
        } else if (m_goalFor <= 0.0f) {
            const vec3 at{c.random(r.m_home.min.x + 3.0f, r.m_home.max.x - 3.0f), 0.0f, c.random(r.m_home.min.y + 3.0f, r.m_home.max.y - 3.0f)};
            m_goal = {at.x, over(c, vec3(at.x, r.m_position.y + 30.0f, at.z)) + c.random(t.low, t.high), at.z};
            m_goalFor = glm::length(m_goal - r.m_position) / t.patrol + 5.0f;
        }
        break;
    case Mood::Curious:
    case Mood::Searching:
        speed *= 0.8f;
        if (r.m_mood == Mood::Searching) {
            const vec3 place = looksForYou(r, c, 9.0f, dt);
            if (m_goalFor <= 0.0f || glm::length(flat(m_goal - place)) > 13.0f) m_goal = perch(r, c, place, 9.0f, t.low, t.high), m_goalFor = 4.5f;
        } else if (m_goalFor <= 0.0f) {
            m_goal = perch(r, c, r.m_lastSeen, 11.0f, t.low, t.high), m_goalFor = 4.5f;
        }
        break;
    case Mood::Hostile: {
        const float away = glm::length(flat(r.m_position - r.m_lastSeen));
        m_blind = sees ? 0.0f : m_blind + dt;
        if (m_goalFor <= 0.0f || m_blind > 1.2f || away < 0.4f * t.keeps) {
            m_goal = perch(r, c, r.m_lastSeen, t.keeps, t.low, t.high);
            m_goalFor = c.random(5.0f, 7.5f);
            m_blind = 0.0f;
        }
        break;
    }
    }
    vec3 want = m_goal - vec3(0, low, 0) - r.m_position;
    if (const float far = glm::length(want); far > 0.01f) want *= std::min(speed, 0.9f * far) / far;
    const float a = r.m_clock + static_cast<float>(r.m_id);
    want += vec3(0.18f * std::sin(0.7f * a), 0.16f * std::sin(1.3f * a), 0.18f * std::cos(0.9f * a));
    Flight f;
    f.push = 4.5f; // heavy: it leans slowly and little
    f.radius = 1.8f;
    f.clear = 2.6f;
    f.quick = 2.6f;
    vec3 missing(0.0f);
    for (size_t i = 0; i < kDrones; ++i)
        if (m_drones[i].is != Is::Home && m_drones[i].is != Is::Warns) missing += glm::normalize(flat(m_arms[i]));
    const float struggles = all < static_cast<int>(kDrones) ? 0.03f * std::sin(r.m_clock * 6.1f) : 0.0f;
    f.hangs = {(0.12f + struggles) * missing.z, (-0.12f + struggles) * missing.x};
    flies(r, c, want, f, dt);
    // The ring turns on slowly all the time, and brings one drone after the other round to you.
    m_spin = math::damp(m_spin, r.m_mood == Mood::Hostile ? 0.55f : 0.16f, 1.5f, dt);
    r.m_yaw = wrap(r.m_yaw + m_spin * dt);
}

void Rookery::picks(Robot& r, RobotContext& c, float dt, bool sees) {
    const RookeryTuning& t = c.tuning->rookery;
    m_next -= dt;
    const int out = static_cast<int>(kDrones) - carrying() - (static_cast<int>(kDrones) - left());
    if (!sees || m_next > 0.0f || out >= t.atOnce || carrying() - 1 <= t.comesDown) return;
    if (std::any_of(m_drones.begin(), m_drones.end(), [](const Drone& d) { return d.is == Is::Warns; })) return;
    const vec3 to = c.playerThen.feet - r.m_position;
    if (glm::length(flat(to)) > 34.0f) return;
    const vec3 way = glm::normalize(flat(to) + vec3(0, 0, 1.0e-4f));
    size_t best = kDrones;
    float most = 0.2f; // on your side of it, so that you see it let go
    for (size_t i = 0; i < kDrones; ++i)
        if (m_drones[i].is == Is::Home && m_drones[i].fresh <= 0.0f && glm::dot(arm(r, i), way) > most) most = glm::dot(arm(r, i), way), best = i;
    if (best == kDrones || !c.mayAttack(r.m_position)) return;
    throws(r, c, best);
    m_next = t.every * c.random(0.85f, 1.25f);
}

void Rookery::throws(Robot& r, RobotContext& c, size_t i) {
    does(m_drones[i], Is::Warns);
    r.emit(c, Fx::LarkWarning, c.world->worldMatrix(m_nodesOf[i])[3]);
}

// Three left: it has nothing more to lose. It comes right over you, and lets go of two at once.
void Rookery::lasts(Robot& r, RobotContext& c, float dt) {
    const RookeryTuning& t = c.tuning->rookery;
    if (carrying() != t.comesDown + 1 || left() != carrying()) return;
    if (m_last <= 0.0f && (r.m_unseen > 0.5f || r.m_moodTime < 2.0f)) return;
    m_last += dt;
    const bool near = glm::length(flat(r.m_lastSeen - r.m_position)) < 9.0f;
    if (m_last < 1.5f || (!near && m_last < 9.0f)) return;
    int go = 2;
    for (size_t i = 0; i < kDrones && go > 0; ++i)
        if (m_drones[i].is == Is::Home) throws(r, c, i), m_drones[i].time = std::min(t.warning - kLastWarning, 0.0f), --go;
}

// --- Its drones ------------------------------------------------------------------------------

void Rookery::droneFlies(Robot& r, RobotContext& c, size_t i, float dt) {
    const RookeryTuning& t = c.tuning->rookery;
    Drone& d = m_drones[i];
    World& w = *c.world;
    d.time += dt;
    const mat4 body = w.worldMatrix(m_nodes[static_cast<size_t>(m_print->find("body"))]);
    const vec3 home = vec3(body * vec4(m_arms[i], 1.0f));
    switch (d.is) {
    case Is::Home: d.fresh = std::max(d.fresh - dt, 0.0f); return;
    case Is::Gone: return;
    case Is::Warns:
        if (d.time < t.warning) return;
        does(d, Is::Dives);
        d.out = d.blind = 0.0f;
        d.climbs = true;
        d.at = vec3(w.worldMatrix(m_nodesOf[i])[3]);
        d.speed = r.m_velocity + 4.5f * arm(r, i) + vec3(0, 3.0f, 0);
        d.yaw = yawTo(arm(r, i));
        d.pitch = d.roll = 0.0f;
        r.m_velocity -= 0.8f * arm(r, i) + vec3(0, 0.9f, 0); // the ring drops away from under it
        r.emit(c, Fx::Lob, d.at, arm(r, i));
        return;
    default: break;
    }
    d.out += dt;
    const bool orphan = r.m_crippled || r.m_dead;
    const vec3 chest = c.playerThen.feet + vec3(0, 0.55f * c.playerThen.height, 0), to = chest - d.at;
    const float away = std::max(glm::length(to), 0.01f);
    vec3 want(0.0f);
    float gains = 14.0f;
    if (d.is == Is::Dives) {
        const bool sees = c.player.alive && !c.physics->raycast(Ray{d.at, to / away}, away - 0.3f, kLayerWorld) && !c.inSmoke(d.at, chest);
        d.blind = sees ? 0.0f : d.blind + dt;
        if (!orphan && (d.blind > 1.3f || d.out > t.droneTime)) does(d, Is::Returns);
        else if (d.climbs) { // up and out first: there it can be shot
            const vec3 up = flat(d.at - chest) / std::max(glm::length(flat(d.at - chest)), 0.5f) * 1.5f + vec3(0, 4.0f, 0);
            want = d.speed * 0.5f + up;
            if (d.time > 0.65f && (d.at.y > chest.y + 3.0f || d.time > 1.3f) && (glm::dot(d.speed, to) > 0.15f * glm::length(d.speed) * away || d.time > 1.8f)) d.climbs = false, d.time = 0.0f;
            else if (d.time > 0.4f) want = glm::normalize(flat(to) + vec3(0, 0, 1.0e-4f)) * 5.0f + vec3(0, d.at.y < chest.y + 4.0f ? 3.0f : 0.0f, 0);
        } else {
            // Straight at you, but it can only turn so fast.
            const float speed = std::min(glm::length(d.speed) + 17.0f * dt, t.droneSpeed);
            const vec3 now = glm::normalize(d.speed + to * 1.0e-3f), at = to / away;
            const float off = std::acos(math::clamp(glm::dot(now, at), -1.0f, 1.0f)), most = math::radians(t.droneTurns) * dt;
            vec3 way = at;
            if (off > most) {
                const vec3 axis = glm::cross(now, at);
                way = glm::length(axis) > 1.0e-4f ? glm::angleAxis(most, glm::normalize(axis)) * now : now;
            }
            d.speed = way * speed;
            if (glm::dot(now, at) < 0.1f && away > 1.6f && away < 8.0f && d.time > 0.5f) d.climbs = true, d.time = 0.0f; // past you: round again
        }
        if (away < 0.85f || (away < 1.35f && glm::dot(d.speed, to) < 0.0f)) return bursts(r, c, i, d.at, math::kUp, true);
    }
    if (d.is == Is::Returns) {
        const vec3 over_ = home + arm(r, i) * 0.6f + vec3(0, 0.8f, 0), near = d.at - home;
        const bool docks = glm::length(near) < 1.4f;
        const vec3 goal = docks ? home : over_;
        const vec3 back = goal - d.at;
        want = r.m_velocity + back * std::min(3.2f, (docks ? 2.4f : 8.0f) / std::max(glm::length(back), 0.05f));
        if (glm::length(near) < 0.16f || (docks && d.time > 12.0f)) {
            does(d, Is::Home);
            d.fresh = 3.5f;
            r.m_velocity.y -= 0.35f; // you see it take the weight
            r.emit(c, Fx::BoltHome, home);
            return;
        }
        if (orphan) does(d, Is::Dives), d.climbs = false;
    }
    if (d.is == Is::Returns || d.climbs) {
        // It keeps off walls and the ground on its way.
        if (d.is == Is::Returns && glm::length(d.at - home) > 2.0f) {
            const float speed = std::max(glm::length(want), 0.5f);
            if (c.physics->raycast(Ray{d.at, want / speed}, 2.5f + 0.4f * speed, kLayerWorld)) want = vec3(0.2f * want.x, 6.0f, 0.2f * want.z);
        }
        const vec3 pull = (want - d.speed) * 5.0f;
        const float hard = glm::length(pull);
        d.speed += (hard > gains ? pull * (gains / hard) : pull) * dt;
    }
    const vec3 step = d.speed * dt;
    const float length = std::max(glm::length(step), 1.0e-5f);
    if (const RayHit hit = c.physics->raycast(Ray{d.at, step / length}, length + 0.22f, kLayerWorld)) {
        if (d.is == Is::Dives && !d.climbs) return bursts(r, c, i, d.at + step / length * std::max(hit.distance - 0.1f, 0.0f), hit.normal, true);
        d.speed -= hit.normal * std::min(glm::dot(d.speed, hit.normal), 0.0f) * 1.3f;
    } else {
        d.at += step;
    }
    const float ground = c.groundAt(d.at, -1.0e9f), sea = c.water();
    if (d.at.y < std::max(ground, sea) + 0.12f) return bursts(r, c, i, vec3(d.at.x, std::max(ground, sea) + 0.05f, d.at.z), math::kUp, true);
    if (orphan && d.out > t.droneTime + 3.0f) return bursts(r, c, i, d.at, math::kUp, false);
    // It leans into its way and stands almost on edge in a dive.
    const vec3 level = flat(d.speed);
    if (d.is == Is::Dives && glm::length(level) > 0.8f) {
        const float yaw = yawTo(level), off = wrap(yaw - d.yaw);
        d.yaw = wrap(d.yaw + off * (1.0f - std::exp(-9.0f * dt)));
        d.roll = math::damp(d.roll, math::clamp(-2.2f * off, -0.8f, 0.8f), 8.0f, dt);
        d.pitch = math::damp(d.pitch, d.climbs ? -0.35f : -0.35f - 0.75f * math::saturate(glm::length(d.speed) / t.droneSpeed), 7.0f, dt);
    } else if (d.is == Is::Returns) {
        const float near = 1.0f - math::saturate(glm::length(d.at - home) / 4.0f);
        const float yaw = math::lerp(0.0f, wrap(yawTo(arm(r, i)) - d.yaw), 0.3f + 0.7f * near);
        d.yaw = wrap(d.yaw + yaw * (1.0f - std::exp(-5.0f * dt)));
        const float ahead = glm::dot(d.speed, yawForward(d.yaw)), right = glm::dot(d.speed, yawRight(d.yaw));
        d.pitch = math::damp(d.pitch, math::clamp(-0.07f * ahead, -0.5f, 0.5f) * (1.0f - near), 7.0f, dt);
        d.roll = math::damp(d.roll, math::clamp(-0.07f * right, -0.5f, 0.5f) * (1.0f - near), 7.0f, dt);
    }
}

// What is left of it comes off the robot for good.
void Rookery::gone(Robot& r, RobotContext& c, size_t i, bool asPieces) {
    Drone& d = m_drones[i];
    const std::string n = kNames[i];
    does(d, Is::Gone);
    r.m_body.parts[static_cast<size_t>(m_parts[i])].broken = true;
    r.m_body.parts[static_cast<size_t>(m_parts[i])].health = 0.0f;
    Off off;
    off.on = m_nodesOf[i];
    off.meshes = {"part_drone" + n, "part_fan" + n, "eye_seeker" + n};
    off.parts = {"part_drone" + n};
    off.push = 0.35f * d.speed + vec3(c.random(-1.5f, 1.5f), c.random(1.5f, 3.0f), c.random(-1.5f, 1.5f));
    off.spin = vec3(c.random(-9, 9), c.random(-9, 9), c.random(-9, 9));
    off.now = true;
    if (asPieces) off.how = Tear::Twist;
    takeOff(r, c, off);
}

void Rookery::bursts(Robot& r, RobotContext& c, size_t i, const vec3& at, const vec3& n, bool harm) {
    const RookeryTuning& t = c.tuning->rookery;
    const vec3 to = c.player.chest() - at;
    const float away = glm::length(to);
    const bool hits = harm && c.player.alive && away < t.droneRadius + 0.35f && !c.physics->raycast(Ray{at + n * 0.1f, to / std::max(away, 0.01f)}, std::max(away - 0.35f, 0.0f), kLayerWorld);
    if (c.fx) c.fx->push_back({at.y < c.water() + 0.3f ? Fx::Splash : Fx::RocketBurst, at, n, hits ? 1 : 0, t.droneRadius});
    if (hits) c.hurtPlayer(t.droneDamage, at);
    gone(r, c, i, false);
}

void Rookery::breaksOff(Robot&, RobotContext&) {
    for (Drone& d : m_drones) {
        if (d.is == Is::Warns) does(d, Is::Home);
        if (d.is == Is::Dives) does(d, Is::Returns);
    }
    m_last = 0.0f;
}

// --- All of it -------------------------------------------------------------------------------

void Rookery::step(Robot& r, RobotContext& c, float dt) {
    const RookeryTuning& t = c.tuning->rookery;
    if (r.m_crippled) {
        r.m_clock += dt;
        for (size_t i = 0; i < kDrones; ++i) droneFlies(r, c, i, dt);
        if (Flyer::falls(r, c, m_tumble, kBelly, dt)) lands(r, c);
        pose(r, c, dt);
        return;
    }
    const float seen = senses(r, c, {t.sees * (r.lost(m_sensor) ? 0.5f : 1.0f), 360.0f, 12.0f}, dt);
    const Mood was = r.m_mood;
    minds(r, c);
    if (was == Mood::Hostile && r.m_mood != was) breaksOff(r, c);
    if (r.m_moodTime <= dt) m_goalFor = 0.0f, m_next = std::max(m_next, 0.8f);
    if (r.m_mood == Mood::Hostile) picks(r, c, dt, seen > 0.0f), lasts(r, c, dt);
    for (size_t i = 0; i < kDrones; ++i) droneFlies(r, c, i, dt);
    if (carrying() <= t.comesDown) falls(r, c);
    else goes(r, c, dt, seen > 0.0f);
    lampFor(r, c);
    pose(r, c, dt);
}

void Rookery::pose(Robot& r, RobotContext& c, float dt) {
    const RookeryTuning& t = c.tuning->rookery;
    World& w = *c.world;
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
    const Entity bodyNode = joint("body");
    w.get<Transform>(bodyNode).rotation = turnX(r.m_pitch) * turnZ(r.m_roll);
    const mat4 body = w.worldMatrix(bodyNode);
    const quat upright = glm::inverse(glm::normalize(glm::quat_cast(mat3(body))));
    const bool alive = !r.m_dead && !r.m_crippled;
    const float hard = static_cast<float>(kDrones) / static_cast<float>(std::max(carrying(), 1)); // fewer have to turn faster
    for (size_t i = 0; i < kDrones; ++i) {
        Drone& d = m_drones[i];
        Transform& node = w.get<Transform>(m_nodesOf[i]);
        if (d.is == Is::Gone) { // nothing of it shows, but its joint is not to lie about somewhere
            node.position = m_arms[i], node.rotation = quat(1, 0, 0, 0);
            w.get<Transform>(m_fansOf[i]).rotation = quat(1, 0, 0, 0);
            continue;
        }
        const bool held = d.is == Is::Home || d.is == Is::Warns;
        const float turns = held ? (alive ? kGrown * math::lerp(1.0f, hard, 0.35f) * (d.is == Is::Warns ? 1.0f + d.time : 1.0f) : 0.0f) : 52.0f;
        d.fan = wrap(d.fan + turns * dt * (i % 2 ? 1.0f : -1.0f));
        w.get<Transform>(m_fansOf[i]).rotation = turnY(d.fan);
        if (held) {
            // Unlocked, it trembles a hand's breadth over its arm before it goes.
            const float up = d.is == Is::Warns ? smooth(math::saturate(d.time / std::max(t.warning, 0.1f))) : 0.0f;
            const float shakes = up * 0.012f;
            node.position = m_arms[i] + vec3(shakes * std::sin(r.m_clock * 71.0f), 0.13f * up, shakes * std::cos(r.m_clock * 83.0f)) + glm::normalize(m_arms[i]) * (0.10f * up);
            node.rotation = quat(1, 0, 0, 0);
        } else {
            node.position = vec3(glm::inverse(body) * vec4(d.at, 1.0f));
            // Its lamp is on the outside of the arm: that end goes first.
            const float out = yawTo(glm::normalize(flat(m_arms[i])));
            node.rotation = upright * turnY(d.yaw) * turnX(d.pitch) * turnZ(d.roll) * turnY(-out);
        }
        const bool angry = d.is == Is::Warns || d.is == Is::Dives;
        const float flash = d.is == Is::Warns ? 16.0f + 10.0f * std::sin(d.time * 40.0f) : 14.0f;
        glows(r, c, std::string("eye_seeker") + kNames[i], angry ? kRed : kLamp, angry ? flash : d.is == Is::Returns ? 3.0f : alive ? (d.fresh > 0.0f ? 0.6f : 2.0f) : 0.0f);
    }
    if (alive) glows(r, c, "weak_core", kAmber, 4.5f + 1.0f * std::sin(r.m_clock * 3.0f));
}

void Rookery::loses(Robot& r, RobotContext& c, int part) {
    if (part == m_sensor) {
        Off off;
        off.on = joint("sensor");
        off.meshes = {"part_sensor"};
        off.parts = {"part_sensor"};
        off.push = -r.m_lastPush * 2.0f + vec3(0, 2.0f, 0) + 0.6f * r.m_velocity;
        takeOff(r, c, off);
        return;
    }
    for (size_t i = 0; i < kDrones; ++i) {
        if (part != m_parts[i] || m_drones[i].is == Is::Gone) continue;
        Drone& d = m_drones[i];
        const bool held = d.is == Is::Home || d.is == Is::Warns;
        const vec3 at = vec3(c.world->worldMatrix(m_nodesOf[i])[3]);
        if (held) {
            d.at = at;
            d.speed = r.m_velocity + 3.0f * arm(r, i);
            r.m_velocity.y -= 0.9f;
            const vec3 out = glm::normalize(flat(m_arms[i]));
            r.m_pitch += 0.10f * out.z;
            r.m_roll -= 0.10f * out.x;
        }
        // Shot down it goes off where it is. Close to you that still counts.
        if (c.fx) c.fx->push_back({Fx::RocketBurst, at, -r.m_lastPush, 0, 0.8f});
        const float away = glm::length(c.player.chest() - at);
        if (!held && c.player.alive && away < 1.2f) c.hurtPlayer(0.4f * c.tuning->rookery.droneDamage, at);
        gone(r, c, i, true);
    }
}

void Rookery::falls(Robot& r, RobotContext& c) {
    if (r.m_crippled) return;
    r.m_crippled = r.m_disarmed = true;
    vec3 missing(0.0f);
    for (size_t i = 0; i < kDrones; ++i) {
        if (m_drones[i].is != Is::Home && m_drones[i].is != Is::Warns) missing += glm::normalize(flat(m_arms[i]));
        if (m_drones[i].is == Is::Warns) does(m_drones[i], Is::Home);
    }
    const float n = std::max(glm::length(missing), 0.5f);
    m_tumble = {0.38f * missing.z / n, 1.5f, -0.38f * missing.x / n};
    m_lies = {0.06f * missing.z / n, -0.08f * missing.x / n};
    r.emit(c, Fx::PartBreak, r.m_position);
}

void Rookery::dies(Robot& r, RobotContext& c) { falls(r, c); }

void Rookery::lands(Robot& r, RobotContext& c) {
    if (m_down) return;
    m_down = true;
    if (!r.m_dead) {
        r.m_body.core = 0.0f;
        r.die(c);
    }
    r.m_landed = std::max(r.m_deadTime, 0.01f);
    r.emit(c, r.m_position.y < c.water() + 0.3f ? Fx::Splash : Fx::RobotFall, r.m_position);
    const auto near = [](float now, float rest) { return rest + math::kTau * std::round((now - rest) / math::kTau); };
    m_lies = {near(r.m_pitch, m_lies.x), near(r.m_roll, m_lies.y)};
    // The drones it still has go off one after the other; the arms that hit first break.
    int broke = 0;
    for (size_t i = 0; i < kDrones; ++i) {
        Drone& d = m_drones[i];
        if (d.is == Is::Home) {
            d.at = vec3(c.world->worldMatrix(m_nodesOf[i])[3]);
            d.speed = 3.0f * arm(r, i);
            bursts(r, c, i, d.at, math::kUp, true);
        }
        const std::string clamp = std::string("part_clamp") + kNames[i];
        if (broke >= 2 || c.random(0.0f, 1.0f) < 0.45f || isOff(clamp)) continue;
        Off off;
        off.on = joint(std::string("clamp") + kNames[i]);
        off.meshes = {clamp};
        off.push = arm(r, i) * c.random(1.5f, 3.0f) + vec3(0, 2.2f, 0);
        off.now = true;
        takeOff(r, c, off);
        ++broke;
    }
    r.m_velocity = flat(r.m_velocity) * 0.3f;
}

void Rookery::shutsDown(Robot& r, RobotContext& c, float dt) {
    if (r.m_finished) return;
    r.m_clock += dt;
    const float power = 6.0f * (1.0f - math::saturate(r.m_deadTime / 0.7f));
    r.status(c, kRed, std::fmod(r.m_deadTime, 0.13f) < 0.07f ? power : 0.0f);
    glows(r, c, "weak_core", kAmber, std::max(5.0f - 3.0f * r.m_deadTime, 0.0f));
    bool flying = false;
    for (size_t i = 0; i < kDrones; ++i) {
        droneFlies(r, c, i, dt);
        flying = flying || m_drones[i].is == Is::Dives || m_drones[i].is == Is::Returns;
    }
    if (!m_down) {
        if (Flyer::falls(r, c, m_tumble, kBelly, dt)) lands(r, c);
    } else {
        const vec3 next = r.m_position + r.m_velocity * dt;
        const float ground = over(c, next + vec3(0, 0.3f, 0));
        r.m_position = {next.x, c.water() > ground - 0.01f ? r.m_position.y : ground + kBelly, next.z};
        r.m_velocity = flat(r.m_velocity) * std::max(1.0f - 5.0f * dt, 0.0f);
        const float since = r.m_deadTime - r.m_landed;
        m_swing = 0.07f * std::exp(-3.5f * since) * std::sin(13.0f * since);
        r.m_pitch = math::damp(r.m_pitch, m_lies.x + m_swing, 10.0f, dt);
        r.m_roll = math::damp(r.m_roll, m_lies.y - m_swing, 10.0f, dt);
        if (since > 1.6f && !flying) r.m_finished = true;
    }
    pose(r, c, dt);
}

} // namespace wl
