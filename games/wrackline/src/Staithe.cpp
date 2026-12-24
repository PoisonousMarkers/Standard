#include "Staithe.h"
#include "Town.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wl {

namespace {
// PLACEHOLDERS, all of them by feel.
constexpr float kWalk = 2.6f, kHurry = 4.6f; // m/s; the hall is 48 m long
constexpr float kReach = 1.7f;               // m from the place in front of a stall
constexpr float kAway = 0.35f;               // cosine: further round than this and you are not looking at it
constexpr float kDistance = 2.3f;            // m behind you; the deck above is low

vec3 triple(const Json& j) {
    if (!j.is_array() || j.size() != 3) throw std::runtime_error("a place needs three numbers");
    const vec3 v{j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
    if (glm::any(glm::isnan(v)) || glm::any(glm::greaterThan(glm::abs(v), vec3(1000.0f)))) throw std::runtime_error("a place is off the map");
    return v;
}

StaitheFile::Since since(const Json& j) {
    const std::string s = j.value("since", "");
    if (s.empty()) return {};
    const size_t gap = s.rfind(' ');
    if (gap == std::string::npos || gap + 1 >= s.size() || s.find_first_not_of("0123456789", gap + 1) != std::string::npos) throw std::runtime_error("\"since\" should be like \"gun_bench 2\", not \"" + s + "\"");
    return {s.substr(0, gap), std::stoi(s.substr(gap + 1))};
}

const Json& list(const Json& j, const char* name) {
    static const Json none = Json::array();
    const auto it = j.find(name);
    return it == j.end() ? none : *it;
}
} // namespace

StaitheNow staitheNow(const Town& town) {
    return {[&town](const std::string& workshop) { return town.level(workshop); }, town.morale(), town.act()};
}

bool StaitheFile::Since::operator()(const StaitheNow& now) const {
    if (of.empty()) return true;
    return (of == "morale" ? now.morale : of == "act" ? now.act : now.level ? now.level(of) : 0) >= least;
}

void StaitheFile::Since::grow(Json& town, const TownData& data) const {
    if (of.empty()) return;
    if (of == "morale") {
        town["morale"] = std::max(town.value("morale", 0), least);
    } else if (of == "act") {
        Json& done = town["done"];
        for (const Contract& c : data.contracts)
            if (c.opens > 1 && c.opens <= least && std::find(done.begin(), done.end(), Json(c.id)) == done.end()) done.push_back(c.id);
    } else {
        Json& level = town["levels"][of];
        level = std::max(level.is_number() ? level.get<int>() : 0, least);
    }
}

std::optional<StaitheFile> readStaithe(const std::string& text, std::string* error) {
    try {
        const Json j = Json::parse(text);
        StaitheFile f;
        f.name = j.value("name", "");
        for (const Json& e : list(j, "solids")) {
            f.solids.push_back({triple(e.at("lo")), triple(e.at("hi")), since(e)});
            if (glm::any(glm::lessThanEqual(f.solids.back().hi, f.solids.back().lo))) throw std::runtime_error("a solid is inside out");
        }
        for (const Json& e : list(j, "models")) f.models.push_back({.file = e.at("model").get<std::string>(), .since = since(e)});
        for (const Json& e : list(j, "props")) {
            StaitheFile::Model m{.file = e.at("model").get<std::string>(), .since = since(e), .prop = true};
            m.at.position = triple(e.at("at"));
            m.at.rotation = glm::angleAxis(math::radians(e.value("yaw", 0.0f)), math::kUp);
            if (const auto tilt = e.find("tilt"); tilt != e.end())
                m.at.rotation = m.at.rotation * glm::angleAxis(math::radians(tilt->at(0).get<float>()), vec3(1, 0, 0)) * glm::angleAxis(math::radians(tilt->at(1).get<float>()), vec3(0, 0, 1));
            m.at.scale = vec3(e.value("scale", 1.0f));
            f.models.push_back(std::move(m));
        }
        for (const Json& e : list(j, "lamps")) f.lamps.push_back({triple(e.at("at")), e.value("power", 6.0f), e.value("radius", 8.0f), e.value("kind", "") == "stove", since(e)});
        for (const Json& e : list(j, "places"))
            f.places.push_back({e.at("key").get<std::string>(), e.at("name").get<std::string>(), e.at("page").get<std::string>(), e.value("detail", ""), triple(e.at("at")), triple(e.at("eye")), triple(e.at("look")), e.value("wide", 3.0f)});
        for (const Json& e : list(j, "folk")) {
            StaitheFile::Person p{.who = e.at("who").get<std::string>(), .does = e.at("does").get<std::string>(), .role = e.value("role", ""), .at = triple(e.at("at")), .yaw = math::radians(e.value("yaw", 0.0f)), .since = since(e)};
            for (const Json& r : list(e, "route")) p.route.push_back(triple(r));
            f.folk.push_back(std::move(p));
        }
        f.hall = {triple(j.at("hall").at("lo")), triple(j.at("hall").at("hi"))};
        f.start = triple(j.at("start").at("at")), f.startYaw = math::radians(j.at("start").value("yaw", 0.0f));
        f.back = triple(j.at("back").at("at")), f.backYaw = math::radians(j.at("back").value("yaw", 0.0f));
        return f;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return std::nullopt;
    }
}

const StaitheFile::Place* StaitheFile::place(const std::string& page, const std::string& detail) const {
    const Place* first = nullptr;
    for (const Place& p : places) {
        if (p.page != page) continue;
        if (p.detail == detail) return &p;
        if (!first) first = &p;
    }
    if (first && !detail.empty()) // what is built in the Net loft is built there, though the page belongs to the gun bench
        for (const Place& p : places)
            if (p.detail == detail) return &p;
    return first;
}

const StaitheFile::Place* StaitheFile::reach(const vec3& feet, float yaw) const {
    const Place* best = nullptr;
    float least = 1.0e9f;
    const vec3 ahead = yawForward(yaw);
    for (const Place& p : places) {
        const vec3 to = (p.look - p.at) * vec3(1, 0, 1);
        const vec3 front = glm::normalize(to), along(front.z, 0.0f, -front.x);
        const vec3 from = (feet - p.at) * vec3(1, 0, 1);
        // Anywhere along its front, and a step or two away from it.
        const float beside = std::max(std::abs(glm::dot(from, along)) - 0.5f * p.wide, 0.0f), off = std::abs(glm::dot(from, front));
        const float far = std::sqrt(beside * beside + off * off);
        if (far > kReach) continue;
        const vec3 way = (p.look - feet) * vec3(1, 0, 1);
        const float facing = glm::length(way) > 0.01f ? glm::dot(glm::normalize(way), ahead) : 1.0f;
        if (facing < kAway) continue;
        if (const float cost = far - 1.5f * facing; cost < least) least = cost, best = &p;
    }
    return best;
}

bool StaitheFile::sees(const vec3& a, const vec3& b, const StaitheNow& now) const {
    constexpr float kEyes = 1.45f;
    const vec3 from = a + vec3(0.0f, kEyes, 0.0f), way = b - a;
    for (const Solid& s : solids) {
        if (!s.since(now) || from.y < s.lo.y || from.y > s.hi.y) continue;
        float in = 0.0f, out = 1.0f;
        for (const int k : {0, 2}) {
            if (std::abs(way[k]) < 1.0e-5f) {
                if (from[k] < s.lo[k] || from[k] > s.hi[k]) out = -1.0f;
                continue;
            }
            const float p = (s.lo[k] - from[k]) / way[k], q = (s.hi[k] - from[k]) / way[k];
            in = std::max(in, std::min(p, q)), out = std::min(out, std::max(p, q));
        }
        if (in <= out) return false;
    }
    return true;
}

bool StaitheFile::room(const vec3& at, float by, const StaitheNow& now) const {
    for (const Solid& s : solids)
        if (s.since(now) && s.hi.y > 0.3f && s.lo.y < 1.7f && at.x > s.lo.x - by && at.x < s.hi.x + by && at.z > s.lo.z - by && at.z < s.hi.z + by) return false;
    return at.x > hall.min.x && at.x < hall.max.x && at.z > hall.min.z && at.z < hall.max.z;
}

StaitheFile::Spot StaitheFile::before(size_t person, const StaitheNow& now) const {
    const Person& p = folk[person];
    const auto towards = [](const vec3& from, const vec3& to) { return std::atan2(from.x - to.x, from.z - to.z); };
    if (!p.role.empty())
        for (const Place& q : places)
            if (q.detail == p.role) return {q.at, towards(q.at, p.at)};
    const auto free = [&](const vec3& at) {
        if (!room(at, 0.45f, now)) return false;
        for (const Person& q : folk)
            if (&q != &p && glm::length((q.at - at) * vec3(1, 0, 1)) < 0.8f) return false;
        return true;
    };
    for (const float round : {0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f, 120.0f, -120.0f, 160.0f, -160.0f})
        for (const float off : {1.9f, 1.5f, 2.3f}) {
            const float a = p.yaw + math::radians(round); // they face +z
            const vec3 at = vec3(p.at.x, 0.0f, p.at.z) + off * vec3(std::sin(a), 0.0f, std::cos(a));
            if (free(at) && sees(at, p.at, now)) return {at, towards(at, p.at)};
        }
    return {p.at, p.yaw};
}

// --- People ----------------------------------------------------------------------------------

bool Stroller::step(const StaitheFile& file, size_t who, const StaitheNow& now, const std::optional<vec3>& you, bool speaks, float dt) {
    const std::vector<vec3>& route = file.folk[who].route;
    if (route.size() < 2) return false;
    const vec3 flat(1, 0, 1);
    const auto towards = [&](const vec3& goal) {
        const vec3 to = (goal - at) * flat;
        const float far = glm::length(to);
        return far > 0.01f ? to / far : vec3(0, 0, 1);
    };
    const auto turn = [&](const vec3& way) {
        const float off = std::remainder(std::atan2(way.x, way.z) - yaw, math::kTau);
        yaw += math::clamp(off, -2.6f * dt, 2.6f * dt);
        return off;
    };
    m_stops = speaks ? m_stops - dt : kStops;
    const bool talking = you && speaks && m_stops > 0.0f;
    if (talking) m_waits = std::max(m_waits, 0.3f);

    const vec3 way = towards(m_round.value_or(route[m_next]));
    bool blocked = false;
    if (you) {
        const vec3 gap = (*you - at) * flat;
        const float ahead = glm::dot(gap, way), beside = glm::length(gap - ahead * way);
        // On the way round you they may brush past.
        blocked = glm::length(gap) < kPassBy && (m_round ? ahead > 0.15f && beside < 0.3f : ahead > 0.0f && beside < kBeside);
    }
    if (blocked && !talking) m_held += dt;
    else if (!blocked) m_held = std::max(m_held - dt, 0.0f);
    if (blocked && m_held < kPatience) {
        m_waits = std::max(m_waits, 0.5f);
    } else if (blocked && !talking) {
        m_held = m_waits = 0.0f;
        m_round.reset();
        if (glm::length((route[m_next] - *you) * flat) < 0.9f) arrived(route.size()); // you stand just where they want to go
        else if (!goRound(file, who, now, *you, way)) turnBack(route.size());
    }
    m_waits -= dt;
    if (talking) turn(towards(*you));
    if (m_waits > 0.0f) return false;

    const vec3 goal = m_round.value_or(route[m_next]);
    const float off = turn(towards(goal));
    at += vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * (kStroll * dt * std::max(std::cos(off), 0.15f));
    if (glm::length((goal - at) * flat) > (m_round ? 0.12f : 0.25f)) return true;
    if (m_round) m_round.reset();
    else arrived(route.size());
    return true;
}

void Stroller::arrived(size_t points) {
    if (m_next == 0) m_back = false;
    else if (m_next + 1 >= points) m_back = true;
    m_next = m_back ? m_next - 1 : m_next + 1;
    m_waits = m_next == 0 || m_next + 1 == points ? 0.0f : 3.5f;
}

void Stroller::turnBack(size_t points) {
    m_back = m_next != 0 && (m_next + 1 >= points || !m_back);
    m_next = m_back ? m_next - 1 : m_next + 1;
}

bool Stroller::goRound(const StaitheFile& file, size_t who, const StaitheNow& now, const vec3& you, const vec3& way) {
    constexpr float kOff = 0.95f, kStep = 0.2f;
    const vec3 flat(1, 0, 1), across(way.z, 0.0f, -way.x), next = file.folk[who].route[m_next];
    const auto clear = [&](const vec3& from, const vec3& to, float by, bool people) {
        const int steps = static_cast<int>(glm::length((to - from) * flat) / kStep) + 1;
        for (int i = 1; i <= steps; ++i) {
            const vec3 p = math::lerp(from, to, static_cast<float>(i) / static_cast<float>(steps));
            if (!file.room(p, by, now)) return false;
            for (const StaitheFile::Person& q : file.folk)
                if (people && q.route.empty() && q.since(now) && glm::length((q.at - p) * flat) < 0.55f) return false;
        }
        return true;
    };
    // The side they are on already comes first.
    const float side = glm::dot(at - you, across) < 0.0f ? -1.0f : 1.0f;
    for (const float s : {side, -side}) {
        const vec3 by = vec3(you.x, at.y, you.z) + across * (s * kOff);
        if (!clear(at, by, 0.25f, true) || !clear(by, by + way * 0.8f, 0.25f, true) || !clear(by, next, 0.2f, false)) continue;
        m_round = by;
        return true;
    }
    return false;
}

vec3 crownOf(const Skeleton& skeleton, const AABB& bounds, const mat4& head) {
    const int j = skeleton.find("head");
    if (j < 0) return {0.0f, bounds.max.y, 0.0f};
    const mat4& in = skeleton.joints[static_cast<size_t>(j)].inverseBind;
    const vec3 rest = vec3(glm::inverse(in)[3]);
    return vec3(head * in * vec4(rest.x, bounds.max.y, rest.z, 1.0f));
}

// --- Walking ---------------------------------------------------------------------------------

StaitheWalk::StaitheWalk(World& world, PhysicsWorld& physics, const StaitheFile& file, const StaitheNow& now, const Tuning& tuning)
    : m_world(world), m_physics(physics), m_file(file), m_t(tuning), m_solids(file.solids.size(), kNullEntity) {
    m_t.move.jogSpeed = kWalk;
    m_t.move.sprintSpeed = kHurry;
    m_t.move.staminaMax = 1.0e6f; // nobody gets out of breath between two stalls
    m_t.camera.distance = std::min(m_t.camera.distance, kDistance);
    change(now);
    m_body = world.create(Transform{file.start}, "You");
    m_motor.emplace(physics, file.start, m_body, m_t.move);
    put(file.start, file.startYaw);
}

StaitheWalk::~StaitheWalk() {
    m_motor.reset();
    for (const Entity e : m_solids)
        if (e != kNullEntity) m_world.destroy(e);
    if (m_body != kNullEntity) m_world.destroy(m_body);
}

void StaitheWalk::change(const StaitheNow& now) {
    for (size_t i = 0; i < m_solids.size(); ++i) {
        const StaitheFile::Solid& s = m_file.solids[i];
        if (m_solids[i] != kNullEntity || !s.since(now)) continue;
        const Entity e = m_world.create(Transform{0.5f * (s.lo + s.hi)});
        m_world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        m_world.add<CollisionShape>(e, CollisionShape::box(0.5f * (s.hi - s.lo)));
        m_solids[i] = e;
    }
}

void StaitheWalk::put(const vec3& feet, float yaw) {
    m_motor->teleport(feet);
    m_yaw = yaw;
    m_pitch = math::radians(-4.0f);
    m_rig.snap();
}

void StaitheWalk::face(const StaitheFile::Place& p) {
    const vec3 to = p.look - p.at;
    put(p.at, std::atan2(-to.x, -to.z));
}

void StaitheWalk::look(vec2 degrees) {
    m_yaw = std::remainder(m_yaw - math::radians(degrees.x), math::kTau);
    m_pitch = math::clamp(m_pitch + math::radians(degrees.y), math::radians(-55.0f), math::radians(45.0f));
}

MotorEvents StaitheWalk::step(vec2 move, bool fast, float dt) {
    PlayerInput in;
    in.move = move;
    in.yaw = m_yaw, in.pitch = m_pitch;
    in.sprint = fast;
    const MotorEvents ev = m_motor->step(in, {}, 0.0f, false, dt);
    if (ev.landed) m_rig.landed(ev.landSpeed, m_t.camera);
    m_rig.step(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_t, dt);
    return ev;
}

CameraPose StaitheWalk::camera(float alpha) const { return m_rig.pose(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_t.camera, alpha); }

} // namespace wl
