#include "Happenings.h"
#include "Sim.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
// PLACEHOLDERS, all to be turned by whoever plays it:
constexpr float kComes = 20.0f, kGoes = 30.0f; // s in which weather gets its strength and loses it
constexpr float kApart = 11.0f;               // m between two of a convoy
constexpr float kDrives = 1.9f, kHurries = 2.8f; // m/s, of a convoy; and of one that has fallen behind
constexpr float kSweeps = 6.0f, kAbreast = 20.0f; // m/s of Larks on a search; m between two
constexpr float kAhead = 6.0f;                // m: a machine is led to a place that far in front of it
constexpr double kLate = 150.0;               // s after its time a convoy that got stuck stays where it is
constexpr float kLoadHeard = 140.0f;          // m
constexpr float kClearOfYou = 3.0f;           // m: nothing falls on your head

float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

// How far along a way the nearest place of it is, not further off than `within` from `about`.
float nearestAlong(const std::vector<vec3>& way, const vec3& p, float about, float within) {
    float best = about, least = 1.0e9f, before = 0.0f;
    for (size_t i = 1; i < way.size(); ++i) {
        const vec2 a(way[i - 1].x, way[i - 1].z), d = vec2(way[i].x, way[i].z) - a;
        const float length = glm::length(d);
        if (length < 1.0e-3f) continue;
        const float lo = std::clamp(about - within - before, 0.0f, length), hi = std::clamp(about + within - before, 0.0f, length);
        if (hi > lo) {
            const float at = std::clamp(glm::dot(vec2(p.x, p.z) - a, d) / length, lo, hi);
            if (const float off = glm::length(a + d * (at / length) - vec2(p.x, p.z)); off < least) least = off, best = before + at;
        }
        before += length;
    }
    return best;
}

Json placesOf(const std::vector<vec3>& all) {
    Json out = Json::array();
    for (const vec3& p : all) out.push_back(toSave(p));
    return out;
}
bool placesFrom(const Json& j, const char* key, std::vector<vec3>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() > 1000) return false;
    out.clear();
    for (const Json& p : *it)
        if (!fromSave(p, out.emplace_back())) return false;
    return true;
}
bool postsFrom(const Json& j, const char* key, std::vector<Post>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() > 1000) return false;
    out.clear();
    for (const Json& p : *it)
        if (!fromSave(p, out.emplace_back())) return false;
    return true;
}
Json postsOf(const std::vector<Post>& all) {
    Json out = Json::array();
    for (const Post& p : all) out.push_back(toSave(p));
    return out;
}
} // namespace

const char* hapName(HapKind k) {
    static constexpr const char* names[] = {"Squall", "Fog bank", "Convoy", "Loose load", "Search flight", "Test car"};
    return names[static_cast<size_t>(k)];
}

float wayLength(const std::vector<vec3>& way) {
    float all = 0.0f;
    for (size_t i = 1; i < way.size(); ++i) all += flat(way[i - 1], way[i]);
    return all;
}

vec3 alongWay(const std::vector<vec3>& way, float metres, vec3* ahead) {
    if (ahead) *ahead = {0, 0, -1};
    if (way.empty()) return vec3(0.0f);
    float left = std::max(metres, 0.0f);
    for (size_t i = 1; i < way.size(); ++i) {
        const float length = flat(way[i - 1], way[i]);
        if (length < 1.0e-3f) continue;
        const vec3 d = way[i] - way[i - 1];
        if (ahead) *ahead = glm::normalize(vec3(d.x, 0.0f, d.z));
        if (left <= length) return way[i - 1] + d * (left / length);
        left -= length;
    }
    return way.back();
}

// --- As data ----------------------------------------------------------------------------------

Json toSave(const Post& p) {
    return {{"id", p.id}, {"kind", static_cast<int>(p.kind)}, {"at", toSave(p.at.position)}, {"yaw", p.at.yaw}, {"home", {p.home.min.x, p.home.min.y, p.home.max.x, p.home.max.y}}, {"route", placesOf(p.route)}};
}

bool fromSave(const Json& j, Post& out) {
    Post p;
    int kind = -1;
    if (!j.is_object() || !fromSave(j, "id", p.id) || !fromSave(j, "kind", kind) || !fromSave(j, "at", p.at.position) || !fromSave(j, "yaw", p.at.yaw) || !placesFrom(j, "route", p.route)) return false;
    if (kind < 0 || *robotName(static_cast<RobotKind>(kind)) == '\0') return false;
    const auto home = j.find("home");
    if (home == j.end() || !home->is_array() || home->size() != 4) return false;
    std::array<float, 4> z{};
    for (size_t i = 0; i < 4; ++i) {
        if (!(*home)[i].is_number()) return false;
        z[i] = (*home)[i].get<float>();
    }
    p.kind = static_cast<RobotKind>(kind);
    p.home = {{z[0], z[1]}, {z[2], z[3]}};
    out = std::move(p);
    return true;
}

Json Happening::save() const {
    return {{"kind", static_cast<int>(kind)}, {"told", told}, {"from", from}, {"to", to}, {"site", site}, {"goal", goal}, {"way", placesOf(way)}, {"yaw", yaw}, {"file", postsOf(file)}};
}

bool Happening::load(const Json& j, Happening& out) {
    Happening h;
    int kind = -1;
    if (!j.is_object() || !fromSave(j, "kind", kind) || kind < 0 || kind >= kHapKinds || !fromSave(j, "told", h.told) || !fromSave(j, "from", h.from) || !fromSave(j, "to", h.to) || !fromSave(j, "site", h.site) ||
        !fromSave(j, "goal", h.goal) || !fromSave(j, "yaw", h.yaw) || !placesFrom(j, "way", h.way) || !postsFrom(j, "file", h.file))
        return false;
    h.kind = static_cast<HapKind>(kind);
    const bool moves = h.kind == HapKind::Convoy || h.kind == HapKind::Flight;
    if ((moves && h.file.empty()) || ((moves || h.kind == HapKind::Load) && h.way.size() < 2)) return false;
    out = std::move(h);
    return true;
}

// --- Weather ----------------------------------------------------------------------------------

float Happenings::strength(HapKind k, double seconds) const {
    float most = 0.0f;
    for (const Happening& h : m_all) {
        if (h.kind != k || seconds <= h.from || seconds >= h.to) continue;
        const float in = math::saturate(static_cast<float>(seconds - h.from) / kComes), out = math::saturate(static_cast<float>(h.to - seconds) / kGoes);
        most = std::max(most, glm::smoothstep(0.0f, 1.0f, in) * glm::smoothstep(0.0f, 1.0f, out));
    }
    return most;
}

float Happenings::soaked(double t) const { return std::max({squall(t), 0.9f * squall(t - 42.0), 0.75f * squall(t - 90.0), 0.5f * squall(t - 180.0)}); }

// --- The raid goes on -------------------------------------------------------------------------

void Happenings::start(std::vector<Happening> all) {
    m_all = std::move(all);
    m_now.assign(m_all.size(), {});
    events.clear();
}

namespace {
// The one in the middle has the load on its back.
size_t haulerOf(const Happening& h) { return h.file.size() / 2; }
Loot::Site::Place goodCase(const vec3& at, float yaw) { // PLACEHOLDER: as good as the best that lies in a site
    Loot::Site::Place p;
    p.spot = {at, yaw};
    p.piece = "cargo_box";
    p.label = "gun coils, power cells";
    p.tier = 4;
    p.supply = true;
    return p;
}

std::string whereOf(const Happening& h) { return h.site.empty() ? "out on the flats" : "near " + h.site; }

// The panel counts the time, so a line that stays for a moment does not say a wrong one.
std::string warning(const Happening& h) {
    switch (h.kind) {
    case HapKind::Squall: return "Squall coming: the machines will see and hear less";
    case HapKind::FogBank: return "Fog bank coming: nobody will see far";
    case HapKind::Convoy: return "Convoy with cargo, " + h.site + " to " + h.goal + ": it is on a sled behind the second machine";
    case HapKind::Load: return "A load is loose on the ropeway, " + whereOf(h) + ": keep from under it";
    case HapKind::Flight: return "Larks will search the flats, on to " + h.goal + ": find a roof";
    case HapKind::TestCar: return "Company test: a car will stop at " + h.site + ". You can leave with it";
    }
    return {};
}
std::string beginning(const Happening& h) {
    switch (h.kind) {
    case HapKind::Squall: return "The squall is here";
    case HapKind::FogBank: return "The fog bank is here";
    case HapKind::Convoy: return "The convoy has left " + h.site;
    case HapKind::Load: return ""; // when it is down
    case HapKind::Flight: return "The search flight is in the air";
    case HapKind::TestCar: return ""; // the skip says so itself
    }
    return {};
}
} // namespace

void Happenings::step(Sim& sim, Raid& raid, Loot& loot, float dt) {
    const double t = raid.seconds();
    for (size_t i = 0; i < m_all.size(); ++i) {
        const Happening& h = m_all[i];
        Now& n = m_now[i];
        if (n.stage == Stage::Waiting && t >= h.told) {
            n.stage = Stage::Told;
            if (t < h.from) say(warning(h));
        }
        if (n.stage == Stage::Told && t >= h.from) {
            n.stage = Stage::On;
            begin(i, sim, raid);
            if (std::string line = beginning(h); !line.empty()) say(std::move(line));
        }
        if (h.kind == HapKind::Convoy) unload(i, sim, loot), tow(i, sim);
        if (h.kind == HapKind::Load) n.soon = math::saturate(1.0f - static_cast<float>(h.from - t) / 12.0f);
        if (!n.taken && (n.dropped || n.fallen >= kFall)) {
            const vec3 at = h.kind == HapKind::Convoy ? n.sled.at : h.way.front();
            for (const Loot::Case& c : loot.cases()) n.taken |= c.site == kLoadSite && !c.sealed && flat(c.spot.position, at) < 1.0f;
        }
        if (n.dropped || n.fallen >= kFall) solid(i, sim);
        if (n.stage != Stage::On) continue;
        switch (h.kind) {
        case HapKind::Squall:
        case HapKind::FogBank:
            if (t < h.to) break;
            say(h.kind == HapKind::Squall ? "The squall is over" : "The fog lifts");
            n.stage = Stage::Over;
            break;
        case HapKind::TestCar:
            if (t >= h.to) n.stage = Stage::Over;
            break;
        case HapKind::Load:
            if (n.fallen < 0.0f) {
                if (flat(sim.motor().feet(), h.way.front()) < kClearOfYou) break; // it holds a little longer
                n.fallen = 0.0f;
            }
            if (n.fallen < kFall) {
                n.fallen += dt;
                if (n.fallen < kFall) break;
                loot.add(kLoadSite, goodCase(h.way.front(), h.yaw), "load " + std::to_string(i));
                say("The load is down, " + whereOf(h), h.way.front(), kLoadHeard);
                sim.fx.push_back({Fx::RobotFall, h.way.front()}); // as heavy as one of them, and into the wet
                sim.fx.push_back({.type = Fx::Splash, .position = h.way.front() + vec3(0.0f, 0.05f, 0.0f), .strength = 1.0f});
            }
            if (t >= h.to) n.stage = Stage::Over;
            break;
        case HapKind::Convoy:
        case HapKind::Flight:
            go(i, sim, dt);
            if (!n.settled && (n.gone >= wayLength(h.way) || t >= h.to + kLate)) settle(i, sim);
            if (n.settled) n.stage = Stage::Over;
            break;
        }
    }
    const float wind = squall(t), white = fog(t);
    sim.context().clear = (1.0f - 0.35f * wind) * (1.0f - 0.5f * white);
    sim.hearing().muffle(1.0f - 0.45f * wind);
}

void Happenings::begin(size_t i, Sim& sim, Raid& raid) {
    const Happening& h = m_all[i];
    Now& n = m_now[i];
    if (h.kind == HapKind::TestCar) {
        for (size_t e = 0; e < raid.exits(); ++e)
            if (raid.place(e).name == h.site) raid.sendCar(e, static_cast<float>(h.to - raid.seconds()) - 3.0f); // it needs that to come down
    }
    if (h.kind != HapKind::Convoy && h.kind != HapKind::Flight) return;
    n.file = h.file;
    for (const Post& p : n.file) n.ids.push_back(sim.arrive(p));
}

// The place of each moves along the way, and each is led to its own. Whoever finds you leaves the file and fights; a convoy
// waits for him, a flight does not.
void Happenings::go(size_t i, Sim& sim, float dt) {
    const Happening& h = m_all[i];
    Now& n = m_now[i];
    const bool flies = h.kind == HapKind::Flight;
    const float length = wayLength(h.way), pace = flies ? kSweeps : kDrives;
    bool held = false, any = false;
    float slowest = 1.0e9f;
    std::optional<vec3> before; // the one in front of it
    for (size_t k = 0; k < n.ids.size(); ++k) {
        Robot* r = sim.robot(n.ids[k]);
        if (!r || r->dead()) continue;
        any = true;
        const float back = flies ? 0.0f : kApart * static_cast<float>(k);
        const float place = n.gone - back;
        vec3 ahead, to;
        float speed = pace;
        if (flies) {
            to = alongWay(h.way, place + 2.0f * kAhead, &ahead);
            to += glm::cross(ahead, math::kUp) * (kAbreast * (static_cast<float>(k) - 0.5f * static_cast<float>(n.ids.size() - 1)));
        } else {
            const float is = nearestAlong(h.way, r->position(), place, 40.0f);
            speed = std::clamp(pace + 0.35f * (place - is), 0.0f, kHurries);
            slowest = std::min(slowest, is + back);
            // Corners bunch them up: whoever comes close to the one in front waits.
            if (before) speed *= math::saturate((flat(r->position(), *before) - 5.5f) / 2.5f);
            before = n.sled.parked || k != haulerOf(h) ? r->position() : n.sled.at; // behind him there is his sled
            // In steps of a few metres, so that it does not look for a new way all the time.
            to = alongWay(h.way, std::min((std::floor(is / kAhead) + 2.0f) * kAhead, length), &ahead);
            // Where that was left behind they drive round it, and round the wreck in front of it.
            const vec3 off = (n.sled.at - r->position()) * vec3(1, 0, 1);
            if (n.sled.parked && glm::length(off) < 14.0f && glm::dot(off, ahead) > -3.0f) to += glm::cross(ahead, math::kUp) * 4.5f;
        }
        const bool busy = r->mood() != Mood::Working;
        held |= busy && !flies;
        // It may fight around where it is; what it leaves, it does not go back to.
        constexpr float kRound = 24.0f, kSky = 40.0f;
        const vec2 at(r->position().x, r->position().z), half(flies ? kSky : kRound);
        if (!busy) n.file[k].home = {at - half, at + half};
        r->march(to, speed, n.file[k].home);
    }
    if (!any) {
        n.settled = true;
        return;
    }
    if (!held && (flies || slowest > n.gone - 8.0f)) n.gone += pace * dt;
}

int Happenings::hauler() const {
    for (size_t i = 0; i < m_all.size(); ++i)
        if (m_all[i].kind == HapKind::Convoy && !m_now[i].dropped && haulerOf(m_all[i]) < m_now[i].ids.size()) return m_now[i].ids[haulerOf(m_all[i])];
    return -1;
}

std::optional<Happenings::Sled> Happenings::sled() const {
    for (size_t i = 0; i < m_all.size(); ++i)
        if (m_all[i].kind == HapKind::Convoy && haulerOf(m_all[i]) < m_now[i].ids.size()) return m_now[i].sled;
    return {};
}

// As any trailer does: its nose is held, and it turns to where that goes.
void Happenings::tow(size_t i, Sim& sim) {
    Now& n = m_now[i];
    const size_t k = haulerOf(m_all[i]);
    if (n.dropped || k >= n.ids.size()) return;
    const Robot* r = sim.robot(n.ids[k]);
    if (!r || r->dead()) return;
    constexpr float kLong = 2.9f; // m from the hook to the middle of the sled
    Sled& s = n.sled;
    s.hitch = r->position() - yawForward(r->yaw()) * (r->kind() == RobotKind::Bulwark ? 1.9f : 1.0f);
    vec3 to = (s.hitch - s.at) * vec3(1, 0, 1);
    if (const float far = glm::length(to); far < 0.3f || far > 2.0f * kLong) to = yawForward(r->yaw()); // it has only just come
    to = glm::normalize(to);
    s.at = s.hitch - to * kLong;
    s.yaw = std::atan2(-to.x, -to.z);
}

void Happenings::unload(size_t i, Sim& sim, Loot& loot) {
    Now& n = m_now[i];
    const size_t k = haulerOf(m_all[i]);
    if (n.dropped || k >= n.ids.size()) return;
    const Robot* r = sim.robot(n.ids[k]);
    if (!r || !r->dead()) return;
    n.dropped = n.sled.parked = true;
    if (const Navigation* nav = sim.context().nav)
        if (const auto on = nav->nearestPoint(n.sled.at, vec3(1.5f, 2.0f, 1.5f))) n.sled.at = *on;
    // Its long side lies along the sled, and its door is to the right.
    loot.add(kLoadSite, goodCase(n.sled.at, n.sled.yaw - 0.5f * math::kPi), "convoy " + std::to_string(i));
    say("The convoy's load is on its sled, behind the wreck", n.sled.at, 60.0f);
}

// What came down in the middle of a raid is in no navmesh: the machines are kept out of it here.
void Happenings::solid(size_t i, Sim& sim) const {
    const Now& n = m_now[i];
    const bool sled = m_all[i].kind == HapKind::Convoy;
    const vec3 middle = sled ? n.sled.at : m_all[i].way.front(), along = yawForward(sled ? n.sled.yaw : 0.0f);
    for (const auto& r : sim.robots()) {
        vec3 off = (r->position() - middle) * vec3(1, 0, 1);
        if (std::abs(r->position().y - middle.y) > 2.0f) continue;
        if (sled) off -= along * std::clamp(glm::dot(off, along), -1.0f, 1.0f); // it is longer than wide
        const float round = (sled ? 1.9f : 1.7f) + (r->kind() == RobotKind::Bulwark ? 0.7f : 0.0f), far = glm::length(off);
        if (far >= round) continue;
        const vec3 way = far > 0.05f ? off / far : glm::cross(along, math::kUp);
        r->shove(sim.context(), way * std::min(round - far, 0.1f)); // one that stood under it is moved out, not thrown
    }
}

// They are there: each gets a round of its own at the end of the way.
void Happenings::settle(size_t i, Sim& sim) {
    const Happening& h = m_all[i];
    Now& n = m_now[i];
    n.settled = true;
    for (size_t k = 0; k < n.ids.size(); ++k) {
        Robot* r = sim.robot(n.ids[k]);
        if (!r || r->dead()) continue;
        Post& p = n.file[k];
        const vec3 here = r->position();
        if (h.kind == HapKind::Flight) {
            const vec2 at(h.way.back().x + 26.0f * (static_cast<float>(k) - 0.5f * static_cast<float>(n.ids.size() - 1)), h.way.back().z);
            p.home = {at - vec2(20.0f), at + vec2(20.0f)};
            p.route.clear();
        } else {
            const float end = nearestAlong(h.way, here, n.gone, 80.0f), from = std::max(end - 9.0f, 0.0f);
            p.route = {alongWay(h.way, from + 4.0f * static_cast<float>(k) * 0.5f), alongWay(h.way, end)};
            const vec2 at(here.x, here.z);
            p.home = {at - vec2(24.0f), at + vec2(24.0f)};
        }
        r->reassign(p.home, p.route);
    }
    if (h.kind == HapKind::Convoy) say(n.gone >= wayLength(h.way) - 1.0f ? "The convoy has reached " + h.goal : "The convoy has stopped");
}

// --- What is told of it -----------------------------------------------------------------------

std::vector<Happenings::News> Happenings::news(const Sim& sim, double t) const {
    std::vector<News> out;
    for (size_t i = 0; i < m_all.size(); ++i) {
        const Happening& h = m_all[i];
        const Now& n = m_now[i];
        const bool on = n.stage == Stage::On, down = n.dropped || n.fallen >= kFall;
        // A load on the ground is news until somebody has opened it, or for three minutes.
        if (down ? n.taken || t > h.to + (n.dropped ? 120.0 : 0.0) : n.stage != Stage::Told && !on) continue;
        News w;
        w.kind = h.kind;
        w.head = hapName(h.kind);
        w.on = on || down;
        w.where = h.site;
        const std::string left = clockText(std::ceil(std::max((on ? h.to : h.from) - t, 0.0)));
        w.when = "in " + left;
        switch (h.kind) {
        case HapKind::Squall:
        case HapKind::FogBank:
            w.line = h.kind == HapKind::Squall ? "Machines see and hear less" : "Nobody sees far";
            if (on) w.when = "ends in " + left;
            break;
        case HapKind::Convoy:
            w.where += " to " + h.goal;
            w.way = h.way;
            w.line = "Break its second machine for the load";
            if (on) w.when = "there in " + left;
            break;
        case HapKind::Flight:
            w.where = "on to " + h.goal;
            w.way = h.way;
            w.line = "Get under a roof";
            w.danger = true;
            if (on) w.when = "past in " + left;
            break;
        case HapKind::TestCar:
            w.line = on ? "At " + h.site + ": step in to leave" : "Comes to " + h.site;
            if (on) w.when = "leaves in " + left;
            break;
        case HapKind::Load:
            w.where = h.site.empty() ? "on the flats" : "near " + h.site;
            w.line = "Keep from under it";
            w.danger = true;
            w.at = h.way.front();
            if (on) w.when = "now"; // while you stand there it holds a little longer
            break;
        }
        for (const int id : n.ids)
            if (const Robot* r = sim.robot(id); r && !r->dead()) {
                w.at = r->position();
                break;
            }
        if (down) {
            w.head = n.dropped ? "Convoy's load" : "Fallen load";
            w.line = n.dropped ? "On its sled: open it" : "Open it";
            w.at = n.dropped ? n.sled.at : h.way.front();
            w.when.clear();
            w.way.clear();
            w.danger = false;
        }
        out.push_back(std::move(w));
    }
    return out;
}

std::optional<Happenings::Falling> Happenings::falling() const {
    for (size_t i = 0; i < m_all.size(); ++i)
        if (m_all[i].kind == HapKind::Load && m_now[i].stage != Stage::Waiting && m_now[i].stage != Stage::Over && m_now[i].fallen < kFall) {
            const float s = std::max(m_now[i].fallen, 0.0f) / kFall;
            return Falling{m_all[i].way.front(), m_all[i].way.back(), m_all[i].yaw, s * s, m_now[i].soon};
        }
    return {};
}

// --- Stopping and going on --------------------------------------------------------------------

std::vector<Post> Happenings::arrived() const {
    std::vector<std::pair<int, const Post*>> all;
    for (const Now& n : m_now)
        for (size_t k = 0; k < n.ids.size(); ++k) all.push_back({n.ids[k], &n.file[k]});
    std::sort(all.begin(), all.end());
    std::vector<Post> out;
    for (const auto& [id, p] : all) out.push_back(*p);
    return out;
}

Json Happenings::save() const {
    Json out = Json::array();
    for (const Now& n : m_now)
        out.push_back({{"stage", static_cast<int>(n.stage)}, {"file", postsOf(n.file)}, {"ids", n.ids}, {"gone", n.gone}, {"fallen", n.fallen}, {"dropped", n.dropped}, {"taken", n.taken}, {"sled", toSave(n.sled.at)}, {"sled yaw", n.sled.yaw}, {"settled", n.settled}});
    return out;
}

bool Happenings::load(const Json& j) {
    if (!j.is_array() || j.size() != m_all.size()) return false;
    std::vector<Now> now(j.size());
    for (size_t i = 0; i < now.size(); ++i) {
        const Json& e = j[i];
        Now& n = now[i];
        int stage = -1;
        if (!e.is_object() || !fromSave(e, "stage", stage) || stage < 0 || stage > static_cast<int>(Stage::Over) || !postsFrom(e, "file", n.file) || !fromSave(e, "gone", n.gone) || !fromSave(e, "fallen", n.fallen) ||
            !fromSave(e, "settled", n.settled) || !fromSave(e, "dropped", n.dropped) || !fromSave(e, "taken", n.taken) || !fromSave(e, "sled yaw", n.sled.yaw) || !e.contains("sled") || !fromSave(e["sled"], n.sled.at) || !e.contains("ids") || !e["ids"].is_array() || e["ids"].size() != n.file.size())
            return false;
        n.stage = static_cast<Stage>(stage);
        n.sled.parked = n.dropped;
        for (const Json& id : e["ids"]) {
            if (!id.is_number_integer()) return false;
            n.ids.push_back(id.get<int>());
        }
    }
    m_now = std::move(now);
    return true;
}

} // namespace wl
