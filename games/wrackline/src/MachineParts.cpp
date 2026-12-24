#include "MachineParts.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
constexpr float kSpares = 0.05f; // m the water stays under its hull
} // namespace

// --- MachineGun ------------------------------------------------------------------------------

void MachineGun::aims(Robot& r, RobotContext& c, const vec3& at, const Numbers& n, float share, float dt) {
    const World& w = *c.world;
    const mat4 ring = w.worldMatrix(w.parent(turret));
    const vec3 to = glm::transpose(mat3(ring)) * (at - vec3(w.worldMatrix(gun)[3])); // in the frame of what it stands on
    const float limit = math::radians(n.turns) * share * dt, round = math::radians(n.round);
    const bool all = n.round >= 180.0f;
    const float yaw = all ? yawTo(to) : math::clamp(yawTo(to), -round, round);
    const float off = all ? wrap(yaw - r.m_turretYaw) : yaw - r.m_turretYaw;
    r.m_turretYaw += math::clamp(off, -limit, limit);
    if (all) r.m_turretYaw = wrap(r.m_turretYaw);
    const float pitch = math::clamp(std::atan2(to.y, std::max(glm::length(flat(to)), 0.05f)), -math::radians(n.down), math::radians(n.up));
    r.m_gunPitch += math::clamp(pitch - r.m_gunPitch, -limit, limit);
}

void MachineGun::idles(Robot& r, float dt) {
    r.m_turretYaw = math::damp(r.m_turretYaw, 0.0f, 3.0f, dt);
    r.m_gunPitch = math::damp(r.m_gunPitch, 0.0f, 3.0f, dt);
}

bool MachineGun::busy(const Robot& r) const { return r.m_warn > 0.0f || r.m_shotsLeft > 0; }

void MachineGun::stops(Robot& r) {
    r.m_warn = r.m_charge = 0.0f;
    r.m_shotsLeft = 0;
}

void MachineGun::step(Robot& r, RobotContext& c, const Numbers& n, bool sees, bool may, float dt) {
    const World& w = *c.world;
    const vec3 chest = c.playerThen.feet + vec3(0.0f, 0.6f * c.playerThen.height, 0.0f);
    vec3 at = sees ? chest : r.m_lastSeen + vec3(0, 1, 0);
    if (n.walks > 0.0f && busy(r)) { // the rounds walk up to you over the ground
        const float share = r.m_warn > 0.0f ? 0.0f : 1.0f - static_cast<float>(r.m_shotsLeft) / static_cast<float>(std::max(n.shots, 1));
        const vec3 back = flat(r.m_position - at);
        const float away = glm::length(back), short_ = std::min(n.walks * std::max(1.0f - 1.8f * share, 0.0f), 0.6f * away);
        if (short_ > 0.05f) at += back / away * short_ - vec3(0.0f, 1.0f * std::max(1.0f - 1.8f * share, 0.0f), 0.0f);
    }
    rest -= dt;
    if (r.m_shotsLeft > 0) {
        aims(r, c, at, n, n.follows, dt); // it follows, but slower than you run past
        r.m_shotTimer -= dt;
        while (r.m_shotsLeft > 0 && r.m_shotTimer <= 1.0e-4f) {
            const mat4 m = w.worldMatrix(mouths[static_cast<size_t>(fired++) % mouths.size()]);
            const vec3 way = -glm::normalize(vec3(m[2]));
            const float off = math::radians(n.spread);
            c.shoot(vec3(m[3]), glm::normalize(way + yawRight(yawTo(way)) * c.random(-off, off) + vec3(0, c.random(-off, off), 0)), n.damage);
            if (c.fx) c.fx->push_back({Fx::RobotMuzzle, vec3(m[3]), way, static_cast<int>(r.m_kind), 0.4f});
            kick = std::min(kick + 0.45f, 1.0f);
            --r.m_shotsLeft;
            r.m_shotTimer += n.burstTime / static_cast<float>(std::max(n.shots, 1));
        }
        if (r.m_shotsLeft == 0) rest = n.every * c.random(0.85f, 1.2f);
        return;
    }
    aims(r, c, at, n, 1.0f, dt);
    if (r.m_warn > 0.0f) {
        r.m_warn -= dt;
        r.m_charge = 1.0f - math::saturate(r.m_warn / std::max(n.warning, 0.01f));
        if (r.m_unseen > n.holds) { // you are behind something: it saves its rounds
            r.m_warn = r.m_charge = 0.0f;
            rest = 0.6f;
        } else if (r.m_warn <= 0.0f) {
            r.m_warn = r.m_charge = 0.0f;
            r.m_shotsLeft = n.shots;
            r.m_shotTimer = 0.0f;
            ++r.m_bursts;
        }
        return;
    }
    if (!sees || !may || rest > 0.0f || glm::length(at - r.m_position) > n.far) return;
    // Only once it is all but on you.
    if (glm::dot(r.gunWay(w), glm::normalize(at - r.muzzle(w))) < std::cos(math::radians(n.before))) return;
    if (firesThrough(c.crew, r.m_id, r.muzzle(w), at)) { // not through one of its own
        r.m_wits.shut += dt;
        return;
    }
    r.m_wits.shut = 0.0f;
    if (!c.mayAttack(r.m_position)) return;
    r.m_warn = std::max(n.warning, 0.01f);
    r.emit(c, Fx::BarrelsSpin, r.muzzle(w));
}

void MachineGun::pose(Robot& r, World& w, const vec3& gunRest, float back, float dt) {
    kick = math::damp(kick, 0.0f, 18.0f, dt);
    w.get<Transform>(turret).rotation = turnY(r.m_turretYaw);
    Transform& g = w.get<Transform>(gun);
    g.rotation = turnX(r.m_gunPitch);
    g.position = gunRest + g.rotation * vec3(0, 0, back * kick);
}

void MachineGun::keep(Keeper& k) {
    k("gunRest", rest);
    k("gunKick", kick);
    k("gunFired", fired, 0);
}

// --- Legs ------------------------------------------------------------------------------------

void Legs::build(const Automaton& m, std::vector<Part> parts) {
    const Blueprint& b = m.print();
    for (const Part& p : parts) {
        Rest r;
        const std::string* names[] = {&p.hip, &p.knee, &p.ankle, &p.toe, &p.foot};
        std::array<vec3, 5> at{};
        for (size_t i = 0; i < 5; ++i) {
            r.joints[i] = names[i]->empty() ? -1 : b.find(*names[i]);
            if (r.joints[i] >= 0) at[i] = b.nodes[static_cast<size_t>(r.joints[i])].at;
        }
        if (r.joints[3] < 0) at[3] = at[4];
        r.a = at[1] - at[0], r.b = at[2] - at[1], r.c = at[3] - at[2], r.d = at[4] - at[3];
        r.foot = at[4];
        r.turn = p.turn;
        m_rests.push_back(r);
    }
    m_feet.resize(m_rests.size());
}

vec3 Legs::place(RobotContext& c, size_t i, const vec3& at, float yaw, float spread) const {
    const vec3& f = m_rests[i].foot;
    vec3 p = at + turnY(yaw) * vec3(f.x * spread, 0.0f, f.z);
    const RayHit hit = c.physics->raycast(Ray{p + vec3(0, 0.9f, 0), vec3(0, -1, 0)}, 1.8f, kLayerWorld);
    p.y = hit && hit.distance > 0.01f ? hit.point.y : c.groundAt(p, at.y);
    if (std::abs(p.y - at.y) > 0.9f) p.y = at.y;
    return p;
}

void Legs::stand(RobotContext& c, const vec3& at, float yaw, float spread) {
    for (size_t i = 0; i < m_feet.size(); ++i) {
        Foot& f = m_feet[i];
        f.at = f.from = f.to = place(c, i, at, yaw, spread);
        f.t = 1.0f;
    }
}

int Legs::step(RobotContext& c, const vec3& at, float yaw, const vec3& speed, float turning, const Numbers& n, float dt) {
    if (dt <= 0.0f) return 0;
    float reach = 0.3f;
    for (const Rest& r : m_rests) reach = std::max(reach, glm::length(vec2(r.foot.x, r.foot.z)));
    const float pace = glm::length(flat(speed)) + 0.8f * std::abs(turning) * reach, share = math::saturate(pace / n.full);
    const bool walks = pace > 0.12f;
    const float stride = math::lerp(n.stride, n.longest, share), air = math::lerp(n.air, n.fastAir, share);
    const float period = stride / std::max(pace, 0.35f);
    const float before = m_cycle;
    if (walks) m_cycle = std::fmod(m_cycle + dt / period, 1.0f);
    int down = 0, up = 0;
    for (const Foot& f : m_feet) up += f.t < 1.0f;
    for (size_t i = 0; i < m_feet.size(); ++i) {
        Foot& f = m_feet[i];
        const vec3 home = place(c, i, at, yaw, n.spread);
        if (glm::length(f.at - home) > 1.6f * std::max(n.longest, 0.8f)) { // it was put somewhere else
            f.at = f.from = f.to = home;
            f.t = 1.0f;
        }
        const auto phase = [&](float cycle) { return std::fmod(cycle + 1.0f - m_rests[i].turn, 1.0f); };
        if (f.t >= 1.0f) {
            const bool turn = walks && phase(m_cycle) < phase(before); // its turn came round
            const bool late = walks && phase(m_cycle) < 0.6f * air && glm::length(flat(f.at - home)) > 0.45f * stride;
            const bool off = !walks && up == 0 && glm::length(flat(f.at - home)) > n.still;
            if (turn || late || off) {
                f.from = f.at;
                f.t = 0.0f;
                f.time = walks ? std::max(air * period, 0.09f) : n.quick;
                ++up;
            }
        }
        if (f.t >= 1.0f) continue;
        // Down ahead of its place by half of what the body will pass over it.
        const float stands = walks ? 0.5f * (1.0f - air) * period : 0.0f, left = (1.0f - f.t) * f.time;
        const float later = yaw + turning * (left + stands);
        f.to = place(c, i, at + flat(speed) * (left + stands), later, n.spread);
        f.t = std::min(f.t + dt / f.time, 1.0f);
        const float s = smooth(f.t);
        const float high = n.lift * (walks ? 1.0f : 0.6f) + std::max(f.to.y - f.from.y, 0.0f);
        f.at = math::lerp(f.from, f.to, s) + vec3(0.0f, high * std::sin(math::kPi * std::pow(f.t, 0.85f)) * (f.to.y > f.from.y + 0.1f ? 1.0f : 1.0f), 0.0f);
        if (f.t >= 1.0f) f.at = f.to, down += f.lost ? 0 : 1;
    }
    return down;
}

void Legs::bend(const Automaton& m, World& w, float yaw, float curl, float trails) const {
    const Blueprint& b = m.print();
    const auto entity = [&](int joint) { return m.joint(b.nodes[static_cast<size_t>(joint)].name); };
    for (size_t i = 0; i < m_rests.size(); ++i) {
        const Rest& r = m_rests[i];
        const Foot& f = m_feet[i];
        const Entity hip = entity(r.joints[0]), knee = entity(r.joints[1]), ankle = entity(r.joints[2]);
        const mat4 on = w.worldMatrix(w.parent(hip));
        const mat3 way = mat3(on);
        const vec3 at = vec3(w.worldMatrix(hip)[3]);
        // The paw folds back while it goes forward, and rolls off its toe behind the body.
        const vec3 behind = glm::inverse(turnY(yaw)) * (f.at - at);
        const float back = math::clamp((behind.z - r.foot.z + b.nodes[static_cast<size_t>(r.joints[0])].at.z) * 0.8f, -0.25f, 0.55f);
        const float fold = f.t < 1.0f ? curl * std::sin(math::kPi * std::min(f.t * 1.25f, 1.0f)) : 0.0f;
        const quat paw = turnY(yaw) * turnX(-back * 0.7f - fold - trails), toe = turnY(yaw) * turnX(-0.6f * fold - 1.1f * trails);
        const vec3 goal = glm::transpose(way) * (f.at - toe * r.d - paw * r.c - at); // the ankle, from the hip, on what the hip is on
        const float la = glm::length(r.a), lb = glm::length(r.b), rest = glm::length(r.a + r.b);
        const float d = math::clamp(glm::length(goal), std::abs(la - lb) + 0.02f, la + lb - 0.002f);
        const auto angle = [](float x) { return std::acos(math::clamp(x, -1.0f, 1.0f)); };
        const float hipWas = angle((la * la + rest * rest - lb * lb) / (2.0f * la * rest)), hipIs = angle((la * la + d * d - lb * lb) / (2.0f * la * d));
        const float kneeWas = math::kPi - angle((la * la + lb * lb - rest * rest) / (2.0f * la * lb)), kneeIs = math::kPi - angle((la * la + lb * lb - d * d) / (2.0f * la * lb));
        const vec3 axis = glm::normalize(glm::cross(r.a, r.b));
        const quat swing = glm::rotation(glm::normalize(r.a + r.b), glm::normalize(goal + vec3(0, -1.0e-5f, 0)));
        const quat upper = swing * glm::angleAxis(hipWas - hipIs, axis), lower = glm::angleAxis(kneeIs - kneeWas, axis);
        w.get<Transform>(hip).rotation = upper;
        w.get<Transform>(knee).rotation = lower;
        const quat below = glm::normalize(glm::quat_cast(way)) * upper * lower;
        w.get<Transform>(ankle).rotation = glm::inverse(below) * paw;
        if (r.joints[3] >= 0) w.get<Transform>(entity(r.joints[3])).rotation = glm::inverse(paw) * toe;
    }
}

void Legs::keep(Keeper& k) {
    k("legsCycle", m_cycle);
    for (size_t i = 0; i < m_feet.size(); ++i) {
        const std::string n = "foot" + std::to_string(i);
        Foot& f = m_feet[i];
        k((n + "At").c_str(), f.at);
        k((n + "From").c_str(), f.from);
        k((n + "To").c_str(), f.to);
        k((n + "T").c_str(), f.t);
        k((n + "Time").c_str(), f.time);
        k((n + "Lost").c_str(), f.lost);
    }
}

// --- Sheet -----------------------------------------------------------------------------------

Sheet Sheet::read(const Blueprint& b, const Json& pose, bool mirrored) {
    Sheet out;
    for (const auto& [name, how] : pose.items()) {
        std::string at = name;
        if (mirrored && at.size() > 2 && at[at.size() - 2] == '_') at.back() = at.back() == 'L' ? 'R' : at.back() == 'R' ? 'L' : at.back();
        One one;
        one.joint = b.find(at);
        if (one.joint < 0) continue;
        if (how.contains("turn"))
            for (const Json& t : how["turn"]) {
                const std::string axis = t.at(0).get<std::string>();
                const int k = axis == "x" ? 0 : axis == "y" ? 1 : 2;
                one.turns.push_back({k, math::radians(t.at(1).get<float>()) * (mirrored && k > 0 ? -1.0f : 1.0f)});
            }
        if (how.contains("move")) one.move = {how["move"].at(0).get<float>() * (mirrored ? -1.0f : 1.0f), how["move"].at(1).get<float>(), how["move"].at(2).get<float>()};
        out.all.push_back(std::move(one));
    }
    return out;
}

const Sheet::One* Sheet::of(const Blueprint& b, std::string_view joint) const {
    const int j = b.find(joint);
    for (const One& o : all)
        if (o.joint == j) return &o;
    return nullptr;
}

quat Sheet::turn(const One& o, float share) {
    const bool hinge = o.turns.size() == 3 && o.turns[0].first == o.turns[2].first && std::abs(o.turns[0].second + o.turns[2].second) < 1.0e-3f;
    quat q(1, 0, 0, 0);
    for (size_t i = 0; i < o.turns.size(); ++i) {
        vec3 axis(0.0f);
        axis[o.turns[i].first] = 1.0f;
        q = q * glm::angleAxis(o.turns[i].second * (hinge && i != 1 ? 1.0f : share), axis);
    }
    return q;
}

// --- Driver ----------------------------------------------------------------------------------

void Driver::build(Robot& r, World& w, float x, float z, float hull) {
    ChassisSpec s;
    s.hull = {0.0f, hull, 0.0f};
    s.wheelRadius = 0.12f;
    s.travelUp = 0.25f;
    s.travelDown = 0.25f;
    s.steering = 14.0f;
    struct End { const char* name; float x, z; };
    for (const End& e : {End{"FL", -1, -1}, End{"FR", 1, -1}, End{"RL", -1, 1}, End{"RR", 1, 1}})
        s.wheels.push_back({e.name, {0.8f * x * e.x, hull, 0.8f * z * e.z}, {0.9f * x * e.x, 0.5f * hull, 0.9f * z * e.z}, {x * e.x, 0.12f, z * e.z}});
    drive.build(w, r.m_root, s);
}

void Driver::go(Robot& r, RobotContext& c, const vec3& to, float speed, bool reverse) { drive.go(*c.nav, r.m_position, to, speed, reverse); }

bool Driver::leaves(Robot& r, RobotContext& c, float run, float hull, float dt) {
    const TideRetreat::State now = r.stepTide(c, dt);
    drive.wade(!c.tide || now == TideRetreat::State::Leaving ? -1.0e9f : r.m_wet - hull + kSpares);
    if (now != TideRetreat::State::Leaving) return false;
    go(r, c, r.m_tide.goal(), run);
    return true;
}

void Driver::rounds(Robot& r, RobotContext& c, float patrol, float look, float dt) {
    if (r.stranded()) return drive.stop();
    if (r.m_mood == Mood::Working) {
        if (r.waits()) { // for the ebb
            if (flatDistance(r.m_position, r.m_tide.goal()) > 2.0f) go(r, c, r.m_tide.goal(), patrol);
            return;
        }
        if (r.m_route.empty()) return drive.stop();
        m_lost += dt;
        if (m_wait > 0.0f) {
            m_wait -= dt;
            if (m_wait <= 0.0f) {
                r.m_leg = (r.m_leg + 1) % r.m_route.size();
                if (c.tide && !r.dry(r.m_route[r.m_leg])) r.nextStop(c);
                m_lost = 0.0f;
            }
        } else if (flatDistance(r.m_position, r.m_route[r.m_leg]) < 1.1f || m_lost > 40.0f || drive.atWater()) {
            m_wait = c.random(1.5f, 3.5f);
            drive.stop();
        } else {
            go(r, c, r.m_route[r.m_leg], patrol);
        }
        return;
    }
    // Has heard or seen something: goes to look, and looks about when it is there.
    m_wait = 0.0f;
    if (r.m_mood == Mood::Searching) { // one place after the other, and a look round at each
        if (!r.looksForYou(c, dt, look, 4)) r.givesUp(c);
        else if (!r.m_moving) drive.turn(1.6f * std::sin(2.4f * r.m_moodTime));
        return;
    }
    if (flatDistance(r.m_position, r.m_lastSeen) > 2.2f && r.m_moodTime < 9.0f) go(r, c, r.within(c, r.m_lastSeen, 1.0f), look);
    else {
        drive.stop();
        drive.turn(1.3f * std::sin(0.9f * r.m_moodTime));
    }
}

void Driver::step(Robot& r, RobotContext& c, float turns, float gains, float dt) {
    const vec3 before = r.m_position;
    const float was = r.m_yaw;
    drive.step(*c.world, *c.physics, *c.nav, r.m_position, r.m_yaw, math::radians(turns), gains, dt);
    if (dt > 0.0f) {
        m_moved = flat(r.m_position - before) / dt;
        if (glm::length(m_moved) > 30.0f) m_moved = vec3(0.0f);
        m_turned = wrap(r.m_yaw - was) / dt;
        r.m_velocity = m_moved;
    }
    poseRoot(r, *c.world);
}

void Driver::poseRoot(Robot& r, World& w) const {
    Transform& root = w.get<Transform>(r.m_root);
    root.position = r.m_position;
    root.rotation = turnY(r.m_yaw);
}

vec3 Driver::spot(Robot& r, RobotContext& c, const vec3& you, float away, float aside) {
    const float now = std::atan2(r.m_position.z - you.z, r.m_position.x - you.x);
    vec3 best = r.m_position;
    float least = 1.0e9f;
    for (int i = 0; i < 9; ++i) {
        const float a = now + c.random(-aside, aside), far = away * c.random(0.85f, 1.15f);
        const auto on = c.nav->nearestPoint(r.within(c, you + vec3(std::cos(a), 0.0f, std::sin(a)) * far, 1.0f));
        if (!on || (c.tide && !r.dry(*on))) continue;
        const vec3 from = *on + vec3(0, 1.1f, 0), to = you + vec3(0, 1.2f, 0) - from;
        const float length = std::max(glm::length(to), 0.01f);
        float cost = std::abs(flatDistance(*on, you) - away) + 0.25f * flatDistance(*on, r.m_position) + c.random(0.0f, 3.0f);
        if (c.physics->raycast(Ray{from, to / length}, length - 0.3f, kLayerWorld)) cost += 25.0f;
        cost += crowded(c.crew, r.m_id, *on, from, you, false);
        if (cost < least) least = cost, best = *on;
    }
    return best;
}

void Driver::keep(Keeper& k) {
    k("driveMoved", m_moved);
    k("driveTurned", m_turned);
    k("driveWait", m_wait);
    k("driveLost", m_lost);
}

} // namespace wl
