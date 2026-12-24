#include "Gantry.h"
#include "Hearing.h"
#include "Machine.h"
#include "SaveFields.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
// Placeholders, like closeTo(): the design has no numbers for these.
constexpr float kStill = 3.0f; // s without getting on, after which it is as close as it can come
constexpr float kNever = 1.0e9f;

float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
bool reaches(const Noise& n, const Robot& r) { return glm::length(n.position - r.position()) < n.radius; }
bool heavy(const Robot& r) { return r.kind() == RobotKind::Bulwark || Automaton::heavy(r.kind()); }
bool calm(const Robot& r) { return r.mood() == Mood::Working || r.mood() == Mood::Curious; }
bool yours(Sound s) { return s == Sound::Body || s == Sound::Gunfire || s == Sound::Blast || s == Sound::SupplyCase; }
bool byItself(Sound s) { return s == Sound::Body || s == Sound::Gunfire; } // the robots' own code minds these
bool holds(const std::vector<int>& ids, int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

// Metres from a broken thing where it has seen enough. A Lark circles it at 10 m.
float closeTo(RobotKind k) { return k == RobotKind::Lark || Automaton::airborne(k) ? 12.0f : k == RobotKind::Bulwark ? 5.0f : 3.0f; }
} // namespace

const char* soundName(Sound s) {
    switch (s) {
    case Sound::Body: return "Steps";
    case Sound::Gunfire: return "Gunfire";
    case Sound::Winch: return "Winch";
    case Sound::SupplyCase: return "Supply case";
    case Sound::BellBuoy: return "Bell buoy";
    case Sound::DecoyBell: return "Decoy bell";
    case Sound::Breakage: return "Broken thing";
    case Sound::Blast: return "Blast";
    case Sound::Tin: return "Tin";
    case Sound::Count: break;
    }
    return "";
}

void Hearing::clear() {
    m_next.clear();
    m_now.clear();
    m_sources.clear();
    m_broken.clear();
    m_errands.clear();
    m_fooled.clear();
    m_called.clear();
    m_brought.clear();
    m_fight = 0.0f;
    m_sinceShot = kNever;
    m_long = false;
}

// --- Making noise ----------------------------------------------------------------------

float Hearing::distance(Sound kind) const {
    switch (kind) {
    case Sound::Winch: return m_t->winch;
    case Sound::SupplyCase: return m_t->supplyCase;
    case Sound::BellBuoy: return m_t->bellBuoy;
    case Sound::DecoyBell: return m_t->decoyBell;
    case Sound::Breakage: return m_t->breakage;
    case Sound::Blast: return m_t->blast;
    case Sound::Tin: return m_t->tin;
    default: return 0.0f;
    }
}

float Hearing::length(Sound kind) const {
    switch (kind) {
    case Sound::Winch: return m_t->winchTime;
    case Sound::SupplyCase: return m_t->supplyCaseTime;
    case Sound::BellBuoy: return m_t->bellBuoyTime;
    default: return 0.0f; // the decoy bell's is a gadget's number: whoever starts it says so
    }
}

void Hearing::make(Sound kind, const vec3& at, float metres, int robot) {
    if (kind == Sound::Breakage) broke(at); // that one draws only the nearest
    else m_next.push_back({at, metres * m_muffled, kind == Sound::Gunfire, kind, robot});
}

int Hearing::start(Sound kind, const vec3& at, float seconds) {
    const float left = seconds < 0.0f ? length(kind) : seconds;
    if (left <= 0.0f) { // over at once
        make(kind, at);
        return 0;
    }
    m_sources.push_back({m_nextId, kind, at, left});
    return m_nextId++;
}

void Hearing::stop(int id) {
    std::erase_if(m_sources, [&](const Source& s) { return s.id == id; });
}

bool Hearing::sounding(int id) const {
    return std::any_of(m_sources.begin(), m_sources.end(), [&](const Source& s) { return s.id == id; });
}

void Hearing::broke(const vec3& at) {
    if (m_rules) m_broken.push_back(at);
}

// --- Hearing it ------------------------------------------------------------------------

const Noise* Hearing::bellFor(const Robot& r) const {
    const Noise* best = nullptr;
    float least = 0.0f;
    for (const Noise& n : m_now) {
        if (n.kind != Sound::DecoyBell || !reaches(n, r)) continue;
        const float d = glm::length(n.position - r.position());
        if (!best || d < least) best = &n, least = d;
    }
    return best && r.hears() ? best : nullptr;
}

bool Hearing::knowsTins(int robot) const {
    return std::any_of(m_fooled.begin(), m_fooled.end(), [&](const Fooled& f) { return f.robot == robot; });
}

bool Hearing::called(const Robot& r) const { return holds(m_called, r.id()); }

bool Hearing::hearsShot(const Robot& r, const Noise& shot) const {
    if (!reaches(shot, r)) return false;
    return heavy(r) ? called(r) : m_t->shotBrings <= 0 || holds(m_brought, r.id());
}

std::vector<Noise> Hearing::heardBy(const Robot& r) const {
    std::vector<Noise> heard;
    if (!m_rules) {
        for (const Noise& n : m_now)
            if (yours(n.kind)) heard.push_back(n);
        return heard;
    }
    if (bellFor(r)) return heard;
    const bool errand = std::any_of(m_errands.begin(), m_errands.end(), [&](const Errand& e) { return e.robot == r.id(); });
    for (const Noise& n : m_now) {
        if (!byItself(n.kind) || !reaches(n, r)) continue;
        if (n.kind == Sound::Gunfire && hearsShot(r, n)) {
            heard.push_back(n);
        } else if (!errand && (n.kind == Sound::Body || (heavy(r) && glm::length(n.position - r.position()) < m_t->heavyHears))) {
            heard.push_back(n);
            heard.back().gunfire = false; // close by, a shot is a sound like any other to a heavy one
        }
    }
    return heard;
}

float Hearing::loudest() const {
    float most = 0.0f;
    for (const Noise& n : m_now)
        if (yours(n.kind)) most = std::max(most, n.radius);
    return most;
}

void Hearing::step(RobotContext& c, const Robots& robots, const std::function<bool(const Robot&)>& awake, float dt) {
    m_now.swap(m_next);
    m_next.clear();
    for (Source& s : m_sources) {
        m_now.push_back({s.at, distance(s.kind) * m_muffled, false, s.kind});
        s.left -= dt;
    }
    std::erase_if(m_sources, [](const Source& s) { return s.left <= 1.0e-4f; });
    for (Fooled& f : m_fooled) f.left -= dt;
    std::erase_if(m_fooled, [](const Fooled& f) { return f.left <= 0.0f; });
    if (!m_rules) return;

    const Noise* shot = nullptr; // the last one
    bool others = false;
    for (const Noise& n : m_now) {
        if (n.kind == Sound::Gunfire) shot = &n;
        others = others || !byItself(n.kind);
    }
    stepFight(robots, m_practice ? nullptr : shot, awake, dt);

    const float bellTakes = m_t->bellTakesAfter > 100.0f ? kNever : m_t->bellTakesAfter;
    if (shot || others)
        for (const auto& r : robots) {
            if (!r->hears()) continue;
            const Errand* errand = errandOf(r->id());
            if (!errand && !awake(*r)) continue;
            const auto leaveIt = [&] { std::erase_if(m_errands, [&](const Errand& e) { return e.robot == r->id(); }); };
            if (const Noise* bell = bellFor(*r)) {
                leaveIt();
                r->attend(c, bell->position, bellTakes);
                continue;
            }
            if (shot && hearsShot(*r, *shot)) {
                if (errand && !errand->fight) leaveIt();
                // Its own code only minds the first shot, while it is at work.
                if (r->kind() == RobotKind::Lark && calm(*r)) r->attend(c, shot->position);
                continue;
            }
            if (errand) continue;
            const Noise* nearest = nullptr;
            float least = 0.0f;
            const bool searching = r->mood() == Mood::Searching;
            for (const Noise& n : m_now) {
                if (n.robot == r->id() || (searching && n.kind != Sound::Blast)) continue; // a winch that runs on is no cover for your shots
                const float d = glm::length(n.position - r->position());
                if (byItself(n.kind) || d >= n.radius || (nearest && d >= least) || (n.kind == Sound::Tin && knowsTins(r->id()))) continue;
                nearest = &n;
                least = d;
            }
            if (nearest && r->attend(c, nearest->position) && nearest->kind == Sound::Tin) m_fooled.push_back({r->id(), m_t->tinForgets});
        }

    // --- Broken things: each draws one, if there is one to draw ---
    for (const vec3& at : m_broken) {
        const Robot* best = nullptr;
        float least = m_t->breakage;
        for (const auto& r : robots) {
            const float d = glm::length(at - r->position());
            if (d >= least || r->kind() == RobotKind::Gantry || !r->hears() || !calm(*r) || !awake(*r) || errandOf(r->id()) || bellFor(*r) || (shot && hearsShot(*r, *shot))) continue;
            best = r.get();
            least = d;
        }
        if (best) send(best->id(), at, false);
    }
    m_broken.clear();
    std::erase_if(m_errands, [&](Errand& e) { return !goesOn(c, robots, e, dt); });
}

// --- Escalate --------------------------------------------------------------------------

void Hearing::stepFight(const Robots& robots, const Noise* shot, const std::function<bool(const Robot&)>& awake, float dt) {
    m_brought.clear();
    m_sinceShot = std::min(m_sinceShot + dt, kNever);
    if (m_sinceShot > m_t->fightGap + 1.0e-3f) { // it is over
        m_fight = 0.0f;
        m_long = false;
        m_called.clear();
    } else if (shot) {
        m_fight += m_sinceShot;
    }
    if (!shot) return;
    m_sinceShot = 0.0f;
    m_long = m_fight >= m_t->fightLong - 1.0e-3f;

    // The nearest ones, when a shot does not bring all of them.
    for (int i = 0; i < m_t->shotBrings; ++i) {
        const Robot* best = nullptr;
        float least = shot->radius;
        for (const auto& r : robots) {
            const float d = glm::length(shot->position - r->position());
            if (d >= least || heavy(*r) || r->kind() == RobotKind::Gantry || r->mood() == Mood::Hostile || !r->hears() || holds(m_brought, r->id()) || !awake(*r) || bellFor(*r)) continue;
            best = r.get();
            least = d;
        }
        if (!best) break;
        m_brought.push_back(best->id());
    }
    if (!m_long) return;

    // Those that are on their way follow the shots. Where only the machines around you are awake,
    // the others hear nothing of their own: they are sent again.
    for (const auto& r : robots) {
        if (!called(*r) || r->mood() == Mood::Hostile || !r->hears() || !reaches(*shot, *r)) continue;
        if (Errand* e = errandOf(r->id())) e->at = shot->position, e->time = 0.0f;
        else if (!awake(*r)) send(r->id(), shot->position, true);
    }
    while (static_cast<int>(m_called.size()) < m_t->heavies) {
        const Robot* best = nullptr;
        float least = shot->radius;
        for (const auto& r : robots) {
            const float d = glm::length(shot->position - r->position());
            if (d >= least || !heavy(*r) || !r->hears() || called(*r)) continue;
            best = r.get();
            least = d;
        }
        if (!best) break;
        m_called.push_back(best->id()); // one that fights you already has come
        if (best->mood() != Mood::Hostile) send(best->id(), shot->position, true);
    }
}

// --- Errands ---------------------------------------------------------------------------

Hearing::Errand* Hearing::errandOf(int robot) {
    for (Errand& e : m_errands)
        if (e.robot == robot) return &e;
    return nullptr;
}

void Hearing::send(int robot, const vec3& at, bool fight) {
    Errand e;
    e.robot = robot;
    e.at = at;
    e.fight = fight;
    if (Errand* old = errandOf(robot)) *old = e;
    else m_errands.push_back(e);
}

bool Hearing::goesOn(RobotContext& c, const Robots& robots, Errand& e, float dt) const {
    const auto it = std::find_if(robots.begin(), robots.end(), [&](const auto& r) { return r->id() == e.robot; });
    if (it == robots.end() || !(*it)->attend(c, e.at)) return false; // gone, or it has found you
    const Robot& r = **it;
    const float d = flatDistance(r.position(), e.at);
    e.time += dt;
    e.still += dt;
    // A Lark never stands still, so it has to get nearer. One on wheels turns first and may have to
    // drive round something, so for that one any move counts.
    const bool gotOn = r.kind() == RobotKind::Lark || Automaton::airborne(r.kind()) ? d < e.nearest - 0.5f : flatDistance(r.position(), e.mark) > 0.5f || std::abs(std::remainder(r.yaw() - e.markYaw, math::kTau)) > 0.3f;
    if (gotOn) {
        e.mark = r.position();
        e.markYaw = r.yaw();
        e.nearest = d;
        e.still = 0.0f;
    }
    return d > closeTo(r.kind()) && e.still < kStill && e.time < m_t->errandLimit; // then its own patience does the rest
}

// --- Saving ------------------------------------------------------------------------------

namespace {
constexpr size_t kMostSaved = 1000; // of anything
constexpr double kFar = 1.0e9;      // an errand that has just begun has been nowhere yet

template <class T, class Visitor> void visitNoise(T& n, Visitor& v) {
    v("at", n.position);
    v("radius", n.radius);
    v("gunfire", n.gunfire);
    v.pick("kind", n.kind, static_cast<int>(Sound::Count));
    v("robot", n.robot, -1);
}
template <class T, class Visitor> void visitSource(T& s, Visitor& v) {
    v("id", s.id, 0);
    v.pick("kind", s.kind, static_cast<int>(Sound::Count));
    v("at", s.at);
    v("left", s.left);
}
template <class T, class Visitor> void visitErrand(T& e, Visitor& v) {
    v("robot", e.robot);
    v("at", e.at);
    v("time", e.time);
    v("fight", e.fight);
    v("markX", e.mark.x, kFar);
    v("markY", e.mark.y, kFar);
    v("markZ", e.mark.z, kFar);
    v("markYaw", e.markYaw);
    v("nearest", e.nearest, kFar);
    v("still", e.still);
}
template <class T, class Visit> Json writeAll(const std::vector<T>& all, Visit visit) {
    Json out = Json::array();
    for (const T& t : all) {
        Json one = Json::object();
        FieldWriter w{one};
        visit(t, w);
        out.push_back(std::move(one));
    }
    return out;
}
template <class T, class Visit> bool readAll(const Json& j, const char* key, std::vector<T>& all, Visit visit) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() > kMostSaved) return false;
    all.clear();
    for (const Json& one : *it) {
        FieldReader r{one, true};
        visit(all.emplace_back(), r);
        if (!r.ok) return false;
    }
    return true;
}
bool readIds(const Json& j, const char* key, std::vector<int>& ids) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() > kMostSaved) return false;
    ids.clear();
    for (const Json& id : *it) {
        if (!id.is_number_integer()) return false;
        ids.push_back(id.get<int>());
    }
    return true;
}
} // namespace

Json Hearing::save() const {
    Json j = Json::object();
    FieldWriter w{j};
    w("nextId", m_nextId);
    w("fight", m_fight);
    w("sinceShot", m_sinceShot);
    w("long", m_long);
    j["called"] = m_called;
    j["next"] = writeAll(m_next, [](const auto& n, auto& v) { visitNoise(n, v); });
    j["sources"] = writeAll(m_sources, [](const auto& s, auto& v) { visitSource(s, v); });
    j["errands"] = writeAll(m_errands, [](const auto& e, auto& v) { visitErrand(e, v); });
    j["broken"] = Json::array();
    for (const vec3& at : m_broken) j["broken"].push_back(writePlace(at));
    j["tins"] = Json::array();
    for (const Fooled& f : m_fooled) j["tins"].push_back({{"robot", f.robot}, {"left", f.left}});
    return j;
}

bool Hearing::load(const Json& j) {
    if (!j.is_object()) return false;
    Hearing n = *this;
    n.clear();
    FieldReader r{j, true};
    r("nextId", n.m_nextId, 1);
    r("fight", n.m_fight);
    r("sinceShot", n.m_sinceShot, kFar);
    r("long", n.m_long);
    if (!r.ok || !readIds(j, "called", n.m_called)) return false;
    if (!readAll(j, "next", n.m_next, [](auto& x, auto& v) { visitNoise(x, v); }) || !readAll(j, "sources", n.m_sources, [](auto& x, auto& v) { visitSource(x, v); }) ||
        !readAll(j, "errands", n.m_errands, [](auto& x, auto& v) { visitErrand(x, v); }))
        return false;
    const auto broken = j.find("broken");
    if (broken == j.end() || !broken->is_array() || broken->size() > kMostSaved) return false;
    for (const Json& at : *broken)
        if (!readPlace(at, n.m_broken.emplace_back())) return false;
    if (const auto tins = j.find("tins"); tins != j.end() && tins->is_array() && tins->size() <= kMostSaved) // came later: what can't be read is left out
        for (const Json& one : *tins) {
            Fooled f;
            FieldReader read{one, true};
            read("robot", f.robot);
            read("left", f.left);
            if (read.ok) n.m_fooled.push_back({f.robot, std::min(f.left, n.m_t->tinForgets)});
        }
    *this = std::move(n);
    return true;
}

// --- What the robot does about it --------------------------------------------------------

bool Robot::hears() const {
    if (m_dead) return false;
    switch (m_kind) {
    case RobotKind::Drover: return !lost(m_mastPart);
    case RobotKind::Bulwark: return !lost(m_mastPart) && bulwarkDrives();
    case RobotKind::Lark: return !m_crippled;
    case RobotKind::Picker: return true;
    case RobotKind::Gantry: return m_gantry->hears(*this);
    default: return m_machine && m_machine->hears(*this);
    }
}

bool Robot::attend(RobotContext& c, const vec3& where, float unseen) {
    if (!hears()) return false;
    const bool tank = m_kind == RobotKind::Drover || m_kind == RobotKind::Bulwark;
    Mood mood = m_mood == Mood::Searching ? Mood::Searching : Mood::Curious;
    if (m_mood == Mood::Hostile) {
        const bool busy = m_warn > 0.0f || m_shotsLeft > 0 || m_ramWarn > 0.0f || m_ramming || (m_kind == RobotKind::Lark && m_pass != Pass::Circle) ||
                          (m_gantry && m_gantry->stage() != Gantry::Stage::Walks) || (m_kind == RobotKind::Picker && (m_rush == Rush::Warn || m_rush == Rush::Ram)) ||
                          (m_machine && m_machine->busy(*this));
        if (busy || m_unseen < unseen) return false;
        // As when it loses you.
        m_warn = m_ramWarn = 0.0f;
        m_shotsLeft = 0;
        m_dashing = m_ramming = false;
        if (tank) mood = Mood::Searching;
    }
    m_lastSeen = where;
    m_unseen = 0.0f; // so that a Lark keeps looking, and a Bulwark does not shell the place
    m_attends = true;
    setMood(c, mood); // the same again only winds its patience back to where it sets off
    return true;
}

} // namespace wl
