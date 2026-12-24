#include "Chassis.h"
#include "Machine.h"
#include "Flight.h"
#include "Crew.h"
#include "SaveFields.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
const vec3 kLamp = color::hex(0xeaf1ff), kRed = color::hex(0xff2413), kAmber = color::hex(0xff8a14);
const vec3 kShell = color::hex(0xd9d5c8), kDark = color::hex(0x2c2f31);

struct Entry { RobotKind kind; const char* file; bool flies; std::shared_ptr<Automaton> (*make)(); };
const Entry kAll[] = {
    {RobotKind::Skua, "skua", true, makeSkua},
    {RobotKind::Rookery, "rookery", true, makeRookery},
    {RobotKind::Lurcher, "lurcher", false, makeLurcher},
    {RobotKind::Mantlet, "mantlet", false, makeMantlet},
    {RobotKind::Bailiff, "bailiff", false, makeBailiff},
    {RobotKind::Heron, "heron", true, makeHeron},
    {RobotKind::Gannet, "gannet", true, makeGannet},
    {RobotKind::Urchin, "urchin", false, makeUrchin},
    {RobotKind::Conger, "conger", false, makeConger},
};
const Entry* entryOf(RobotKind k) {
    const auto it = std::find_if(std::begin(kAll), std::end(kAll), [&](const Entry& e) { return e.kind == k; });
    return it == std::end(kAll) ? nullptr : it;
}

vec3 triple(const Json& j) { return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()}; }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

Blueprint read(const Json& j) {
    Blueprint b;
    for (const Json& n : j.at("joints")) {
        Blueprint::Node node{n.at("name").get<std::string>(), -1, triple(n.at("at"))};
        if (n.at("parent").is_string()) node.parent = b.find(n["parent"].get<std::string>());
        b.nodes.push_back(std::move(node));
    }
    const auto joint = [&](const Json& name) {
        const int i = b.find(name.get<std::string>());
        if (i < 0) throw std::runtime_error("there is no joint " + name.get<std::string>());
        return i;
    };
    for (const Json& m : j.at("meshes")) {
        const Json& on = m.at("joint"); // a belt has many
        b.meshes.push_back({m.at("name").get<std::string>(), joint(on.is_array() ? on.at(0) : on), triple(m.at("box_min")), triple(m.at("box_max"))});
    }
    for (const Json& h : j.at("hits")) {
        Blueprint::Hit hit;
        hit.part = h.at("part").get<std::string>();
        hit.joint = joint(h.at("joint"));
        const std::string shape = h.at("shape").get<std::string>();
        hit.shape = shape == "ball" ? Blueprint::Shape::Ball : shape == "wheel" ? Blueprint::Shape::Wheel : shape == "disc" ? Blueprint::Shape::Disc : Blueprint::Shape::Box;
        hit.at = triple(h.at("at"));
        hit.size = triple(h.at("size"));
        if (h.contains("turn")) {
            const vec3 t = glm::radians(triple(h["turn"]));
            hit.turn = glm::angleAxis(t.y, vec3(0, 1, 0)) * glm::angleAxis(t.x, vec3(1, 0, 0)) * glm::angleAxis(t.z, vec3(0, 0, 1));
        }
        b.hits.push_back(std::move(hit));
    }
    if (j.contains("aim"))
        for (const Json& pair : j["aim"]) b.rams.push_back({joint(pair.at(0)), joint(pair.at(1))});
    if (j.contains("tracks"))
        for (size_t side = 0; side < 2; ++side) {
            const Json& belt = j["tracks"].at(side == 0 ? "L" : "R");
            const float pitch = belt.at("pitch").get<float>();
            for (const char* key : {"runs", "wheels"})
                for (const Json& one : belt.at(key)) {
                    Blueprint::Run run;
                    run.joint = joint(one.at("joint"));
                    if (one.contains("slides")) run.slides = triple(one["slides"]);
                    else run.radius = one.at("radius").get<float>();
                    run.pitch = std::string_view(key) == "runs" ? pitch : 0.0f;
                    b.belts[side].push_back(run);
                }
        }
    b.notes = j;
    return b;
}

// Saving, checking and loading with one list of members.
struct Writing : Keeper {
    FieldWriter w;
    explicit Writing(Json& to) : w{to} {}
    void operator()(const char* key, float& v, double) override { w(key, v); }
    void operator()(const char* key, bool& v) override { w(key, v); }
    void operator()(const char* key, int& v, int, int) override { w(key, v); }
    void operator()(const char* key, vec3& v) override { w(key, v); }
};
struct Reading : Keeper {
    FieldReader r;
    explicit Reading(const Json& from) : r{from, true} {}
    void operator()(const char* key, float& v, double most) override { r(key, v, most); }
    void operator()(const char* key, bool& v) override { r(key, v); }
    void operator()(const char* key, int& v, int least, int most) override { r(key, v, least, most); }
    void operator()(const char* key, vec3& v) override { r(key, v); }
};
} // namespace

// --- Blueprint -------------------------------------------------------------------------------

int Blueprint::find(std::string_view joint) const {
    for (size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].name == joint) return static_cast<int>(i);
    return -1;
}

std::shared_ptr<const Blueprint> Blueprint::of(const std::string& name) {
    static std::map<std::string, std::shared_ptr<const Blueprint>> known;
    if (const auto it = known.find(name); it != known.end()) return it->second;
    const std::string file = "models/stage-03/" + name + ".json";
    const auto text = assets::readText(file);
    if (!text) {
        SD_WARN("{} is missing, so there is no {}", file, name);
        return nullptr; // asked again next time
    }
    try {
        return known[name] = std::make_shared<const Blueprint>(read(Json::parse(*text)));
    } catch (const std::exception& e) {
        SD_WARN("{} does not describe a machine: {}", file, e.what());
        return nullptr;
    }
}

// --- Building --------------------------------------------------------------------------------

const char* Automaton::fileOf(RobotKind k) {
    const Entry* e = entryOf(k);
    return e ? e->file : nullptr;
}
bool Automaton::airborne(RobotKind k) {
    const Entry* e = entryOf(k);
    return e && e->flies;
}
std::shared_ptr<Automaton> Automaton::make(RobotKind k) { return entryOf(k)->make(); }

void Automaton::build(Robot& r, RobotContext& c) {
    World& w = *c.world;
    r.m_machine = make(r.m_kind);
    Automaton& me = *r.m_machine;
    me.m_print = Blueprint::of(fileOf(r.m_kind));
    r.m_body.core = r.m_body.maxCore = me.health("core", *c.tuning);
    if (!me.m_print) { // nothing to see or hit, but nothing falls over either
        me.m_print = std::make_shared<const Blueprint>();
        r.m_body.add("body", PartKind::Core);
        return;
    }
    const Blueprint& b = *me.m_print;
    if (const auto it = c.art->machines.find(fileOf(r.m_kind)); it != c.art->machines.end() && it->second) w.add<RobotModel>(r.m_root).set(it->second);
    for (const Blueprint::Node& n : b.nodes) {
        const vec3 at = n.parent < 0 ? n.at : n.at - b.nodes[static_cast<size_t>(n.parent)].at;
        me.m_rest.push_back(at);
        me.m_nodes.push_back(n.parent < 0 ? r.m_root : r.node(c, me.m_nodes[static_cast<size_t>(n.parent)], at, n.name.c_str()));
    }
    for (const Blueprint::Hit& h : b.hits) {
        int part = r.m_body.find(h.part);
        if (part < 0) {
            const PartKind usual = h.part.starts_with("plate_") ? PartKind::Plate : h.part.starts_with("part_") ? PartKind::Part : h.part.starts_with("weak_") ? PartKind::Weak : PartKind::Core;
            const PartKind kind = me.kindOf(h.part, usual);
            part = r.m_body.add(h.part, kind, kind == PartKind::Plate || kind == PartKind::Part ? me.health(h.part, *c.tuning) : 0.0f);
        }
        const Robot::Shape shape = h.shape == Blueprint::Shape::Ball ? Robot::Shape::Ball : h.shape == Blueprint::Shape::Wheel ? Robot::Shape::Wheel : h.shape == Blueprint::Shape::Disc ? Robot::Shape::Disc : Robot::Shape::Box;
        const bool weak = h.part.starts_with("weak_");
        r.piece(c, me.m_nodes[static_cast<size_t>(h.joint)], part, shape, h.at, h.size, weak ? kAmber : h.part == "body" ? kDark : kShell, h.turn);
    }
    if (auto* model = w.tryGet<RobotModel>(r.m_root))
        for (size_t i = 0; i < b.nodes.size(); ++i) model->bind(b.nodes[i].name, me.m_nodes[i]);
    r.m_eye = me.joint("lamp");
    r.m_torso = me.joint("body");
    me.built(r, c);
}

Entity Automaton::joint(std::string_view name) const {
    const int i = m_print ? m_print->find(name) : -1;
    return i < 0 || i >= static_cast<int>(m_nodes.size()) ? kNullEntity : m_nodes[static_cast<size_t>(i)];
}

vec3 Automaton::place(const World& w, std::string_view name) const {
    const Entity e = joint(name);
    return e == kNullEntity || !w.valid(e) ? vec3(0.0f) : vec3(w.worldMatrix(e)[3]);
}

vec3 Automaton::restOf(std::string_view name) const {
    const int i = m_print->find(name);
    return i < 0 ? vec3(0.0f) : m_rest[static_cast<size_t>(i)];
}

Entity Automaton::block(Robot& r, RobotContext& c, const vec3& half, const vec3& at) const {
    const Entity e = r.node(c, r.m_root, at, "Collision");
    RigidBody rb = RigidBody::kinematic();
    rb.layer = kLayerRobotHull;
    rb.collidesWith = kLayerPlayer;
    c.world->add<RigidBody>(e, rb);
    c.world->add<CollisionShape>(e, CollisionShape::box(half));
    return e;
}

// --- Senses and moods ------------------------------------------------------------------------

bool Automaton::aloft(const Robot& r) const { return airborne(r.m_kind); }
vec3 Automaton::eye(const Robot& r) const { return r.m_position; }
vec3 Automaton::facing(const Robot& r) const { return yawForward(r.m_yaw); }

float Automaton::senses(Robot& r, RobotContext& c, const Sight& s, float dt) const {
    const RobotTuning& t = c.tuning->robots;
    r.m_clock += dt;
    r.m_moodTime += dt;
    const bool hostile = r.m_mood == Mood::Hostile;
    float seen = r.exposure(c, hostile ? 360.0f : s.cone, s.range);
    if (seen <= 0.0f && !c.player.crouched) seen = r.exposure(c, 360.0f, s.close);
    if (seen > 0.0f) {
        const float away = glm::length(c.player.chest() - eye(r));
        float time = math::lerp(t.noticeNear, t.noticeFar, math::saturate((away - 5.0f) / std::max(s.range - 5.0f, 1.0f)));
        if (c.player.crouched) time *= 2.0f;
        if (seen < 1.0f) time *= 1.5f;
        if (r.wary()) time *= 0.65f;
        r.m_notice = std::min(r.m_notice + dt / std::max(time, 0.01f), 1.0f);
        r.saw(c);
        if (r.m_mood == Mood::Working && r.m_notice > 0.35f) r.setMood(c, Mood::Curious);
        if (r.m_notice >= 1.0f && r.m_mood != Mood::Hostile) r.setMood(c, Mood::Hostile);
    } else {
        r.m_unseen += dt;
        if (!hostile) r.m_notice = std::max(r.m_notice - 0.5f * dt, 0.0f);
    }
    if (r.m_mood != Mood::Hostile && hears(r))
        for (const Noise& n : c.noises) {
            if (glm::length(n.position - r.m_position) > n.radius) continue;
            r.m_lastSeen = n.position;
            const bool calm = r.m_mood == Mood::Working || r.m_mood == Mood::Curious;
            r.setMood(c, n.gunfire || !calm ? Mood::Searching : Mood::Curious);
        }
    return seen;
}

void Automaton::minds(Robot& r, RobotContext& c) const {
    const RobotTuning& t = c.tuning->robots;
    if (r.m_mood == Mood::Curious && r.m_moodTime > t.curiousTime) r.setMood(c, Mood::Working);
    else if (r.m_mood == Mood::Searching && r.m_moodTime > t.searchTime) r.givesUp(c);
    else if (r.m_mood == Mood::Hostile && !c.player.alive) r.setMood(c, Mood::Working);
    else if (r.m_mood == Mood::Hostile && r.m_unseen > t.loseSightTime) r.setMood(c, Mood::Searching);
}

void Automaton::lampFor(Robot& r, RobotContext& c) const {
    const bool hostile = r.m_mood == Mood::Hostile;
    r.status(c, hostile ? kRed : kLamp, r.m_warn > 0.0f || threatens(r) ? 10.0f : hostile ? 3.6f : r.m_mood == Mood::Working ? 2.6f + 1.8f * std::sin(r.m_clock * 1.6f) : 4.0f + 3.0f * std::sin(r.m_clock * 6.0f));
}

void Automaton::glows(Robot& r, RobotContext& c, std::string_view piece, const vec3& colour, float power) const {
    if (auto* model = c.world->tryGet<RobotModel>(r.m_root)) model->glow(piece, colour, power);
}

// --- Moving parts ----------------------------------------------------------------------------

void Automaton::aimRams(World& w) const {
    for (const Blueprint::Ram& ram : m_print->rams) {
        const Entity a = m_nodes[static_cast<size_t>(ram.a)], b = m_nodes[static_cast<size_t>(ram.b)];
        const vec3 rest = glm::normalize(m_print->nodes[static_cast<size_t>(ram.b)].at - m_print->nodes[static_cast<size_t>(ram.a)].at);
        const vec3 now = vec3(w.worldMatrix(b)[3]) - vec3(w.worldMatrix(a)[3]);
        if (glm::length(now) < 1.0e-4f) continue;
        for (const Entity e : {a, b}) w.get<Transform>(e).rotation = glm::rotation(rest, glm::normalize(glm::transpose(mat3(w.worldMatrix(w.parent(e)))) * now));
    }
}

void Automaton::runBelt(World& w, int side, float metres) const {
    for (const Blueprint::Run& run : m_print->belts[static_cast<size_t>(side)]) {
        const float by = run.pitch > 0.0f ? std::fmod(metres, run.pitch) : metres;
        Transform& t = w.get<Transform>(m_nodes[static_cast<size_t>(run.joint)]);
        if (run.radius > 0.0f) t.rotation = glm::angleAxis(std::fmod(-by / run.radius, math::kTau), math::kRight);
        else t.position = m_rest[static_cast<size_t>(run.joint)] + run.slides * by;
    }
}

// --- Coming apart ----------------------------------------------------------------------------

int Automaton::part(const Robot& r, std::string_view name) const { return r.m_body.find(name); }
bool Automaton::broken(const Robot& r, std::string_view name) const { return r.lost(part(r, name)); }
bool Automaton::isOff(std::string_view mesh) const { return std::find(m_off.begin(), m_off.end(), mesh) != m_off.end(); }

void Automaton::takeOff(Robot& r, RobotContext& c, const Off& off) {
    World& w = *c.world;
    TearOff t;
    t.root = r.m_root;
    t.node = off.on;
    for (const std::string& mesh : off.meshes)
        if (!isOff(mesh)) t.meshes.push_back(mesh);
    if (t.meshes.empty() || off.on == kNullEntity) return;
    t.sizedBy = off.sizedBy;
    t.how = off.how;
    t.push = off.push;
    t.spin = off.spin;
    t.wait = off.wait;
    t.life = c.random(14.0f, 20.0f);
    // The size of its box, for when there is no model to ask.
    vec3 lo(1.0e9f), hi(-1.0e9f);
    for (size_t k = 0; k < std::min(off.sizedBy, t.meshes.size()); ++k)
        for (const Blueprint::Mesh& m : m_print->meshes)
            if (m.name == t.meshes[k]) lo = glm::min(lo, m.lo), hi = glm::max(hi, m.hi);
    const auto on = std::find(m_nodes.begin(), m_nodes.end(), off.on);
    const vec3 pivot = on == m_nodes.end() ? vec3(0.0f) : m_print->nodes[static_cast<size_t>(on - m_nodes.begin())].at;
    if (lo.x <= hi.x) t.at = 0.5f * (lo + hi) - pivot, t.size = glm::max(hi - lo, vec3(0.02f));
    const auto going = [&](const Robot::Piece& p) { return among(r, w, p, off.parts); };
    for (const Robot::Piece& p : r.m_pieces)
        if (going(p) && !t.look) t.look = w.tryGet<MeshRenderer>(p.entity);
    if (off.now) dropNow(c, t);
    else if (const Entity e = comeLoose(c, t); e != kNullEntity) r.m_hanging.push_back(e);
    m_off.insert(m_off.end(), t.meshes.begin(), t.meshes.end());
    forget(r, c, off.parts);
}

bool Automaton::among(const Robot& r, const World& w, const Robot::Piece& p, const std::vector<std::string>& parts) const {
    if (p.part < 0 || !w.valid(p.entity)) return false;
    const auto named = [&](const std::string& n) { return std::find(parts.begin(), parts.end(), n) != parts.end(); };
    if (named(r.m_body.parts[static_cast<size_t>(p.part)].name)) return true;
    const auto on = std::find(m_nodes.begin(), m_nodes.end(), w.parent(p.entity));
    return on != m_nodes.end() && named("@" + m_print->nodes[static_cast<size_t>(on - m_nodes.begin())].name);
}

void Automaton::forget(Robot& r, RobotContext& c, const std::vector<std::string>& parts) {
    for (const std::string& name : parts)
        if (std::find(m_gone.begin(), m_gone.end(), name) == m_gone.end()) m_gone.push_back(name);
    r.takeOff(c, [&](const Robot::Piece& p) { return among(r, *c.world, p, parts); });
}

vec3 Automaton::onGround(RobotContext& c, const vec3& p, const vec3& from) {
    const vec3 q = c.onSlope({p.x, from.y, p.z}, from);
    const RayHit hit = c.physics->raycast(Ray{{q.x, from.y + 1.2f, q.z}, vec3(0, -1, 0)}, 8.0f, kLayerWorld);
    return hit && hit.distance > 0.01f ? hit.point : q;
}

// --- Saving ----------------------------------------------------------------------------------

Json Automaton::save() const {
    Json j = Json::object();
    Writing w(j);
    const std::shared_ptr<Automaton> it = copy(); // keep() may write to what it names, so not on this one
    it->keep(w);
    if (const Chassis* on = it->chassis()) j["drive"] = on->save();
    j["off"] = m_off;
    j["gone"] = m_gone;
    return j;
}

bool Automaton::load(const Json& j) {
    if (!j.is_object()) return false;
    std::vector<std::string> off, gone;
    const auto names = [&](const char* key, std::vector<std::string>& to, const auto& known) {
        const auto it = j.find(key);
        if (it == j.end() || !it->is_array() || it->size() > 200) return false;
        for (const Json& n : *it)
            if (!n.is_string() || !known(to.emplace_back(n.get<std::string>()))) return false;
        return true;
    };
    if (!names("off", off, [&](const std::string& n) { return std::any_of(m_print->meshes.begin(), m_print->meshes.end(), [&](const Blueprint::Mesh& m) { return m.name == n; }); })) return false;
    if (!names("gone", gone, [&](const std::string& n) { return (n.starts_with("@") && m_print->find(n.substr(1)) >= 0) || std::any_of(m_print->hits.begin(), m_print->hits.end(), [&](const Blueprint::Hit& h) { return h.part == n; }); })) return false;
    const std::shared_ptr<Automaton> look = copy();
    Reading first(j);
    look->keep(first);
    if (!first.r.ok) return false;
    Reading take(j);
    keep(take);
    if (Chassis* on = chassis()) {
        const auto it = j.find("drive");
        if (it == j.end() || !on->load(*it)) return false;
    }
    m_off = std::move(off);
    m_gone = std::move(gone);
    return true;
}

void Automaton::loaded(Robot& r, RobotContext& c) {
    if (auto* model = c.world->tryGet<RobotModel>(r.m_root))
        for (const std::string& mesh : m_off) model->hide(mesh);
    r.takeOff(c, [&](const Robot::Piece& p) { return among(r, *c.world, p, m_gone); });
}

// --- Flying ----------------------------------------------------------------------------------

float Flyer::over(RobotContext& c, const vec3& p) {
    const RayHit below = c.physics->raycast(Ray{p, vec3(0, -1, 0)}, 80.0f, kLayerWorld);
    return std::max({c.groundAt(p, below ? below.point.y : 0.0f), c.water(), below ? below.point.y : -1.0e9f});
}

void Flyer::flies(Robot& r, RobotContext& c, vec3 want, const Flight& f, float dt) {
    const vec3 p = r.m_position;
    const auto look = [&](const vec3& from, const vec3& way, float far) {
        const RayHit hit = c.physics->raycast(Ray{from, way}, far, kLayerWorld);
        return hit ? hit.distance : far;
    };
    // What stands in its way it slows down for, and goes over.
    if (const float speed = glm::length(flat(want)); speed > 0.3f) {
        const vec3 way = flat(want) / speed, across = glm::cross(way, math::kUp) * (0.8f * f.radius);
        const float far = f.radius + 0.6f + 0.8f * speed;
        float room = far;
        for (const float side : {-1.0f, 0.0f, 1.0f}) room = std::min(room, look(p + across * side, way, far));
        if (room < far) {
            const float share = math::saturate((room - f.radius) / (far - f.radius));
            want = flat(want) * share + vec3(0.0f, std::max(want.y, 4.0f * (1.0f - share) + 1.0f), 0.0f);
        }
    }
    want += 1.7f * offOthers(c.crew, r.m_id, p, r.m_velocity, f.radius, 0.7f);
    const float gap = p.y - over(c, p);
    if (gap < f.clear) want.y = std::max(want.y, 2.5f * (f.clear - gap));
    if (want.y > 0.0f && look(p, math::kUp, 1.6f) < 1.6f) want.y = std::min(want.y, 0.0f);

    vec3 pull = (want - r.m_velocity) * 2.4f;
    if (const float hard = glm::length(flat(pull)); hard > f.push) pull = flat(pull) * (f.push / hard) + vec3(0.0f, pull.y, 0.0f);
    pull.y = math::clamp(pull.y, -6.0f, 7.0f);
    r.m_velocity += pull * dt;
    vec3 next = p + r.m_velocity * dt;
    // A wall is a wall, whatever it wanted.
    if (const float step = glm::length(next - p); step > 1.0e-5f) {
        const vec3 way = (next - p) / step;
        if (const RayHit hit = c.physics->raycast(Ray{p, way}, step + 0.6f * f.radius, kLayerWorld); hit && glm::dot(r.m_velocity, hit.normal) < 0.0f) {
            r.m_velocity -= hit.normal * glm::dot(r.m_velocity, hit.normal);
            next = p + r.m_velocity * dt;
        }
    }
    Zone zone = r.range(c); // from beyond it, after a chase, it comes back by itself
    zone.min = glm::min(zone.min, vec2(p.x, p.z) - vec2(1.0f));
    zone.max = glm::max(zone.max, vec2(p.x, p.z) + vec2(1.0f));
    const vec3 kept = zone.clamp(next, 1.0f);
    if (kept.x != next.x) r.m_velocity.x = 0.0f;
    if (kept.z != next.z) r.m_velocity.z = 0.0f;
    r.m_position = vec3(kept.x, next.y, kept.z);

    // Its lean is what pushes it: into the way it speeds up, and a little into the wind of its own speed.
    const vec3 lean = flat(pull) + 0.55f * flat(r.m_velocity);
    const float ahead = glm::dot(lean, yawForward(r.m_yaw)), right = glm::dot(lean, yawRight(r.m_yaw));
    r.m_pitch = math::damp(r.m_pitch, -std::atan(ahead / 9.81f) + f.hangs.x, f.quick, dt);
    r.m_roll = math::damp(r.m_roll, -std::atan(right / 9.81f) + f.hangs.y, f.quick, dt);
}

bool Flyer::falls(Robot& r, RobotContext& c, const vec3& tumble, float belly, float dt) {
    r.m_velocity.y -= 8.6f * dt;
    r.m_velocity.x *= 1.0f - 0.4f * dt;
    r.m_velocity.z *= 1.0f - 0.4f * dt;
    r.m_pitch += tumble.x * dt;
    r.m_yaw = std::remainder(r.m_yaw + tumble.y * dt, math::kTau);
    r.m_roll += tumble.z * dt;
    const vec3 before = r.m_position, step = r.m_velocity * dt;
    r.m_position += step;
    const float length = std::max(glm::length(step), 1.0e-4f);
    const RayHit hit = c.physics->raycast(Ray{before, step / length}, length + belly, kLayerWorld);
    if (hit && hit.normal.y < 0.5f) { // a wall: it slides down that
        r.m_velocity -= hit.normal * glm::dot(r.m_velocity, hit.normal);
        r.m_position = before + vec3(0.0f, step.y, 0.0f);
        return false;
    }
    const float ground = c.groundAt(r.m_position, -1.0e9f);
    if (r.m_position.y < c.water()) {
        r.m_position.y = std::max(ground + belly, c.water() - 0.2f);
        return true;
    }
    if (hit || r.m_position.y < ground + belly) {
        r.m_position.y = std::max(hit ? hit.point.y : -1.0e9f, ground) + belly;
        return true;
    }
    return false;
}

vec3 Flyer::perch(Robot& r, RobotContext& c, const vec3& you, float away, float low, float high) {
    vec3 best = r.m_position;
    float least = 1.0e9f;
    const float now = std::atan2(r.m_position.z - you.z, r.m_position.x - you.x);
    for (int i = 0; i < 9; ++i) {
        const float a = now + c.random(-1.9f, 1.9f), far = away * c.random(0.8f, 1.2f);
        vec3 at = r.range(c).clamp(you + vec3(std::cos(a), 0.0f, std::sin(a)) * far, 2.0f);
        at.y = over(c, vec3(at.x, you.y + 40.0f, at.z)) + c.random(low, high); // over roofs too
        const vec3 to = you + vec3(0, 1.2f, 0) - at;
        const float length = std::max(glm::length(to), 0.01f);
        float cost = 0.35f * std::abs(flatDistance(at, r.m_position) - 0.7f * away) + std::abs(flatDistance(at, you) - away) + c.random(0.0f, 4.0f);
        if (c.physics->raycast(Ray{at, to / length}, length - 0.3f, kLayerWorld)) cost += 30.0f;
        if (at.y > you.y + high + 3.0f) cost += 6.0f; // up on a tower it looks down on nothing
        cost += crowded(c.crew, r.m_id, at, at, you, true);
        if (cost < least) least = cost, best = at;
    }
    return best;
}

vec3 Flyer::looksForYou(Robot& r, RobotContext& c, float near, float dt) {
    Robot::Wits& w = r.m_wits;
    if (!w.began) r.beginSearch(c, 4);
    const Search::Spot* s = w.search.next(r.m_position);
    if (!s) {
        r.givesUp(c);
        return r.m_lastSeen;
    }
    const vec3 place = s->at, to = place + vec3(0.0f, 0.9f, 0.0f) - r.m_position;
    if (flatDistance(place, r.m_position) < near + 2.5f) {
        const float length = std::max(glm::length(to), 0.01f);
        w.stop += dt;
        // A look is enough where it can see down to it; behind a wall it tries for longer.
        if (w.stop > (c.physics->raycast(Ray{r.m_position, to / length}, length, kLayerWorld) ? 5.0f : 1.6f)) w.search.done(), w.stop = 0.0f;
    }
    return place;
}

} // namespace wl
