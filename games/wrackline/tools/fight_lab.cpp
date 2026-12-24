// Watches the machines without a screen: a raid's machines on the real Flats, a made-up player who follows a plan,
// and what came of it in numbers. For changes to how they behave: run it before and after.
//   wrackline_fight_lab <assets folder> --plan P [--site KEY] [--seed N] [--seconds S] [--runs N] [--minute M] [--trace FILE] [--map FILE] [--robots A,B]
// Plans: rounds (nobody there), noise (bells all over the site), stand (in the open, until shot down), fight (from cover
// to cover, shooting back), hide (is seen, then gets away and sits still, and again when found), vanish (the same,
// but is simply gone, 15 to 35 m off and out of sight), outside (shoots from beyond their ground),
// sneak (crouches through the site).
// The trace is one JSON object a line, ten a second, and the map the walls around the site: tools/fight_film.py makes
// a film of the two, seen from above.
#include "FlatsLand.h"
#include "Gantry.h"
#include "Machine.h"
#include "RaidSea.h"
#include "Roster.h"
#include "Sim.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kMost = 1.0e9f;

float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
bool drives(const Robot& r) { return r.drives() != nullptr; }
float halfOf(const Robot& r) { return r.kind() == RobotKind::Bulwark ? 1.6f : r.kind() == RobotKind::Drover ? 0.85f : r.kind() == RobotKind::Locker ? 0.65f : r.kind() == RobotKind::Picker ? 0.42f : 0.85f * r.mate().radius; } // m, as a circle

struct Options {
    std::vector<RobotKind> guests; // these of the second set, on the posts that suit them
    std::string assets, plan = "rounds", site = "keelyard", trace, map;
    u32 seed = 1;
    int runs = 1;
    float seconds = 60.0f, minute = 7.0f;
};

// What one machine did in one run.
struct Record {
    vec3 last{0.0f}, stalledAt{0.0f};
    float moved = 0.0f, stalled = 0.0f, longestStall = 0.0f, overlap = 0.0f, inWalls = 0.0f, hostile = 0.0f, sees = 0.0f, searching = 0.0f;
    float nearest = kMost;
    vec3 stallPlace{0.0f};
    std::string stallWith; // who else stood there
    float stallYaw = 0.0f; // turning on the spot is getting on
    int attacks = 0, moods = 0;
    Mood mood = Mood::Working;
    bool warned = false;
};

struct Totals {
    int machines = 0, stalls = 0, attacks = 0, killed = 0, runs = 0, downs = 0, noises = 0, came = 0, found = 0;
    float overlap = 0.0f, inAir = 0.0f, inWalls = 0.0f, hurt = 0.0f, seconds = 0.0f, comes = 0.0f, hostile = 0.0f, sees = 0.0f, moved = 0.0f, bearings = 0.0f, unseenHits = 0.0f;
    int bearingSamples = 0;
    std::vector<std::string> notes;
};

struct Lab {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    std::shared_ptr<const FlatsLand> land = FlatsLand::load();
    wl::Field field = land->field();
    std::unique_ptr<Sim> sim;
    TideClock tide;

    explicit Lab(const std::vector<RobotKind>& guests) {
        loadTuning(tuning);
        enlist(field.posts, guests);
        sim = std::make_unique<Sim>(world, physics, nav, tuning, art, field);
    }
    void begin(u32 seed, float minute) {
        sim->reseed(seed);
        sim->start(wl::Area::Raid);
        tide = TideClock();
        tide.set(60.0 * static_cast<double>(minute));
        sim->setTide(tide, true);
    }
};

// Goes where it is told along the ways, looks where it is told, and holds the trigger.
class Player {
public:
    Player(Lab& lab) : m_lab(lab) {}
    vec3 feet() const { return m_lab.sim->motor().feet(); }
    void put(const vec3& at) {
        m_lab.sim->motor().teleport(at);
        m_path.clear();
    }
    void go(const vec3& to) {
        m_path = m_lab.nav.findPath(feet(), to, true);
        m_at = 1;
    }
    bool going() const { return m_at < m_path.size(); }
    void aim(const vec3& at) { m_look = at; m_looks = true; }
    void ease() { m_looks = false; }
    bool sprint = false, fire = false, crouch = false;

    PlayerInput input() {
        Sim& sim = *m_lab.sim;
        PlayerInput in;
        in.sprint = sprint;
        in.holdToCrouch = true;
        in.crouchHeld = crouch;
        if (m_looks) {
            const vec3 d = m_look - sim.camera(1.0f).eye;
            sim.setLook(yawTo(d), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
        }
        while (going() && flat(feet(), m_path[m_at]) < 0.4f) ++m_at;
        if (going()) {
            const vec3 d = m_path[m_at] - feet();
            if (!m_looks) sim.setLook(yawTo(d), 0.0f);
            const float turn = yawTo(d) - sim.yaw();
            in.move = {-std::sin(turn), std::cos(turn)};
            // Something knee-high on the way.
            m_still = flat(feet(), m_before) < 0.01f ? m_still + kDt : 0.0f;
            in.jumpPressed = m_still > 0.4f;
            in.jumpHeld = m_still > 0.3f;
            if (m_still > 2.0f) m_path.clear(), m_still = 0.0f;
        }
        m_before = feet();
        in.aim = fire;
        in.fireHeld = in.firePressed = fire;
        const GunRack& guns = sim.guns();
        in.reloadPressed = !fire && guns.ammo() * 2 < guns.weapon().magazine;
        return in;
    }

private:
    Lab& m_lab;
    std::vector<vec3> m_path;
    size_t m_at = 0;
    vec3 m_look{0.0f}, m_before{0.0f};
    bool m_looks = false;
    float m_still = 0.0f;
};

class Run {
public:
    Run(Lab& lab, const Options& o, u32 seed, Totals& totals, std::ofstream* trace) : m_lab(lab), m_o(o), m_all(totals), m_trace(trace), m_player(lab), m_rng(seed) {
        lab.begin(seed, o.minute);
        const SiteFile* s = lab.land->site(o.site);
        SD_ASSERT(s != nullptr);
        m_site = s->bounds;
        for (size_t i = 0; i < sim().robots().size(); ++i) {
            const Robot& r = *sim().robots()[i];
            m_records[r.id()].last = m_records[r.id()].stalledAt = r.position();
        }
    }

    void play() {
        if (m_o.plan == "rounds") {
            m_player.put(far());
            while (m_time < m_o.seconds) step();
        } else if (m_o.plan == "noise") noise();
        else if (m_o.plan == "stand") stand();
        else if (m_o.plan == "fight") fight();
        else if (m_o.plan == "hide") hide(false);
        else if (m_o.plan == "vanish") hide(true);
        else if (m_o.plan == "outside") outside();
        else if (m_o.plan == "sneak") sneak();
        finish();
    }

private:
    Sim& sim() { return *m_lab.sim; }
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }
    vec3 far() const { return m_lab.field.start.position; }
    bool here(const Robot& r) const { return m_site.contains(r.position()); }

    // Somewhere you can stand in the site.
    vec3 place(float inside = 6.0f) {
        for (int i = 0; i < 200; ++i) {
            const vec3 p(random(m_site.min.x + inside, m_site.max.x - inside), 0.0f, random(m_site.min.y + inside, m_site.max.y - inside));
            const float y = m_lab.land->height(p.x, p.z);
            const auto on = m_lab.nav.nearestPoint({p.x, y, p.z}, vec3(1.5f, 1.0f, 1.5f));
            if (on && m_lab.nav.findPath(*on, m_lab.field.start.position).size() > 1) return *on;
        }
        return m_lab.land->site(m_o.site)->at;
    }
    bool open(const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.1f || !m_lab.physics.raycast(Ray{a, (b - a) / length}, length - 0.05f, kLayerWorld);
    }
    const Robot* target(float within) {
        const Robot* best = nullptr;
        float least = within;
        const vec3 eye = m_player.feet() + vec3(0, 1.6f, 0);
        for (const auto& r : sim().robots()) {
            if (r->dead()) continue;
            const float d = glm::length(r->position() - eye) - (r->mood() == Mood::Hostile ? 15.0f : 0.0f);
            if (d < least && open(eye, bodyOf(*r))) best = r.get(), least = d;
        }
        return best;
    }
    static vec3 bodyOf(const Robot& r) {
        const float up = r.kind() == RobotKind::Lark ? 0.0f : r.kind() == RobotKind::Picker ? 0.3f : r.kind() == RobotKind::Locker ? 0.6f : r.kind() == RobotKind::Bulwark ? 1.3f : r.kind() == RobotKind::Gantry ? 8.0f : 0.95f;
        return r.position() + vec3(0.0f, up, 0.0f);
    }
    int hostiles() {
        int n = 0;
        for (const auto& r : sim().robots()) n += !r->dead() && r->mood() == Mood::Hostile;
        return n;
    }

    // --- Plans ---
    void noise() {
        m_player.put(far());
        for (int i = 0; m_time < m_o.seconds; ++i) {
            const vec3 at = place();
            sim().hearing().start(wl::Sound::DecoyBell, at, 12.0f);
            float came = -1.0f;
            for (float t = 0.0f; t < 25.0f; t += kDt) {
                step();
                for (const auto& r : sim().robots())
                    if (came < 0.0f && !r->dead() && flat(r->position(), at) < 6.0f) came = t;
            }
            ++m_all.noises;
            if (came >= 0.0f) ++m_all.came, m_all.comes += came;
        }
    }
    void stand() {
        m_player.put(place());
        while (m_time < m_o.seconds) step();
    }
    // A place near that hides you from most of those that are after you.
    vec3 cover() {
        vec3 best = m_player.feet();
        float most = -kMost;
        for (int i = 0; i < 40; ++i) {
            const float a = random(0.0f, math::kTau), d = random(2.0f, 14.0f);
            const vec3 p = m_player.feet() + vec3(std::cos(a) * d, 0.0f, std::sin(a) * d);
            const auto on = m_lab.nav.nearestPoint(p, vec3(1.0f, 1.5f, 1.0f));
            if (!on) continue;
            float score = -0.25f * d;
            for (const auto& r : sim().robots())
                if (!r->dead() && r->mood() == Mood::Hostile && !open(r->eye(), *on + vec3(0, 1.1f, 0))) score += 4.0f;
            if (score > most) most = score, best = *on;
        }
        return best;
    }
    void fight() {
        m_player.put(place(12.0f));
        float next = 0.0f;
        bool out = false;
        vec3 hid = m_player.feet();
        while (m_time < m_o.seconds) {
            next -= kDt;
            if (next <= 0.0f && !m_player.going()) {
                out = !out;
                if (out) {
                    const vec3 p = hid + vec3(random(-4.0f, 4.0f), 0.0f, random(-4.0f, 4.0f));
                    m_player.go(p);
                    next = random(2.0f, 4.0f);
                } else {
                    m_player.go(hid = cover());
                    next = random(1.5f, 3.0f);
                }
            }
            const Robot* r = target(60.0f);
            m_player.fire = r && out && std::fmod(m_time, 0.9f) < 0.5f;
            if (r) m_player.aim(bodyOf(*r));
            else m_player.ease();
            m_player.sprint = !out;
            step();
        }
    }
    bool seenAt(const vec3& p) {
        return std::any_of(sim().robots().begin(), sim().robots().end(), [&](const auto& r) { return !r->dead() && r->mood() != Mood::Working ? open(r->eye(), p + vec3(0, 1.0f, 0)) && flat(r->position(), p) < 45.0f : false; });
    }
    // Writes down who found you, how, and how long after.
    bool finder(float since, const char* what) {
        for (const auto& r : sim().robots())
            if (!r->dead() && r->mood() == Mood::Hostile && open(r->eye(), m_player.feet() + vec3(0, 0.8f, 0))) {
                char line[140];
                std::snprintf(line, sizeof(line), "%s after %.1f s by %s %d from %.0f m, %.0f m from its area", what, static_cast<double>(since), robotName(r->kind()), r->id(), static_cast<double>(flat(r->position(), m_player.feet())), static_cast<double>(flat(r->home().clamp(m_player.feet(), 0.0f), m_player.feet())));
                m_all.notes.push_back(line);
                return true;
            }
        return false;
    }
    void hide(bool vanish) {
        m_player.put(place(12.0f));
        const float limit = m_o.seconds;
        while (m_time < 30.0f && hostiles() == 0) {
            const Robot* r = target(45.0f);
            m_player.fire = r != nullptr && std::fmod(m_time, 0.5f) < 0.2f;
            if (r) m_player.aim(bodyOf(*r));
            if (!m_player.going() && !r) m_player.go(place());
            step();
        }
        if (hostiles() == 0) {
            m_all.notes.push_back("hide: nobody noticed");
            return;
        }
        for (float t = 0.0f; t < 3.0f; t += kDt) step();
        m_player.fire = false;
        m_player.ease();
        const float from = m_time;
        float calm = -1.0f, sat = m_time;
        int found = 0;
        const auto away = [&] {
            vec3 best = m_player.feet();
            float most = -kMost;
            for (int k = 0; k < 120; ++k) {
                const vec3 p = place(2.0f);
                const float d = flat(p, m_player.feet());
                if (d > 40.0f || d < 12.0f) continue;
                float score = seenAt(p) ? -60.0f : 0.0f;
                for (const auto& r : sim().robots())
                    if (!r->dead()) score += std::min(flat(r->position(), p), 25.0f) * 0.3f;
                if (score > most) most = score, best = p;
            }
            return best;
        };
        if (vanish) m_player.put(away());
        while (m_time < limit && calm < 0.0f) {
            if (!vanish && !m_player.going() && (m_time - sat < 0.1f || hostiles() > 0) && std::any_of(sim().robots().begin(), sim().robots().end(), [&](const auto& r) { return !r->dead() && r->mood() == Mood::Hostile && open(r->eye(), m_player.feet() + vec3(0, 0.8f, 0)); })) {
                if (m_time - sat > 2.0f) ++found, finder(m_time - sat, "found again");
                m_player.crouch = false;
                m_player.sprint = true;
                m_player.go(away());
            }
            if (!m_player.going()) m_player.crouch = true;
            else sat = m_time;
            step();
            if (vanish && m_time > from + 7.0f && found == 0) found = finder(m_time - from, "found");
            const bool all = std::all_of(sim().robots().begin(), sim().robots().end(), [&](const auto& r) { return r->dead() || r->mood() == Mood::Working || flat(r->position(), m_player.feet()) > 90.0f; });
            if (all) calm = m_time - from;
        }
        ++m_all.noises;
        m_all.found += vanish ? found > 0 : found;
        if (calm >= 0.0f) ++m_all.came, m_all.comes += calm;
    }
    void outside() {
        // Out on the sand, from where one of them can be seen.
        vec3 at = far();
        for (int i = 0; i < 4000; ++i) {
            const float a = random(0.0f, math::kTau);
            const vec3 c = m_site.centre();
            const vec3 p(c.x + std::cos(a) * random(70.0f, 100.0f), 0.0f, c.z + std::sin(a) * random(65.0f, 90.0f));
            if (m_site.contains(p)) continue;
            const auto on = m_lab.nav.nearestPoint({p.x, m_lab.land->height(p.x, p.z), p.z}, vec3(1.5f, 1.0f, 1.5f));
            if (!on) continue;
            const bool sees = std::any_of(sim().robots().begin(), sim().robots().end(), [&](const auto& r) { return drives(*r) && here(*r) && flat(r->position(), *on) < 70.0f && open(*on + vec3(0, 1.6f, 0), bodyOf(*r)); });
            if (sees) {
                at = *on;
                break;
            }
        }
        m_player.put(at);
        while (m_time < m_o.seconds) {
            const Robot* r = target(120.0f);
            m_player.fire = r && std::fmod(m_time, 0.9f) < 0.5f;
            if (r) m_player.aim(bodyOf(*r));
            step();
        }
    }
    void sneak() {
        m_player.put(place());
        m_player.crouch = true;
        while (m_time < m_o.seconds) {
            if (!m_player.going()) m_player.go(place());
            step();
        }
    }

    // --- One step, and what is looked at in it ---
    void step() {
        Sim& s = sim();
        const float before = s.health();
        m_lab.tide.step(static_cast<double>(kDt));
        s.setTide(m_lab.tide);
        s.step(m_player.input(), kDt);
        m_lab.physics.step(kDt);
        m_time += kDt;
        ++m_steps;
        m_hurt += std::max(before - s.health(), 0.0f);
        if (s.health() < 50.0f) { // goes on: a dead one shows nothing
            m_downs += s.health() <= 0.0f;
            s.setHealth(s.health() + 50.0f);
        }
        const auto& robots = s.robots();
        for (const auto& up : robots) {
            const Robot& r = *up;
            if (r.dead()) continue;
            Record& q = m_records[r.id()];
            const vec3 at = r.position();
            q.moved += flat(at, q.last);
            if (r.mate().flies) {
                const vec3 way = at - q.last;
                if (const float d = glm::length(way); d > 1.0e-3f && d < 2.0f)
                    if (const RayHit hit = m_lab.physics.raycast(Ray{q.last, way / d}, d + 0.3f, kLayerWorld); hit && hit.distance > 0.01f && hit.normal.y < 0.5f) q.inWalls += kDt; // a Heron takes off from a roof and lands on it
            }
            q.last = at;
            const bool wants = r.drives() && r.drives()->going();
            if (wants && flat(at, q.stalledAt) < 0.25f && std::abs(std::remainder(r.yaw() - q.stallYaw, math::kTau)) < 0.25f) {
                q.stalled += kDt;
                if (q.stalled > q.longestStall) {
                    q.longestStall = q.stalled, q.stallPlace = at;
                    q.stallWith = std::string(moodName(r.mood())) + " at " + std::to_string(static_cast<int>(m_time)) + " s, " + std::to_string(static_cast<int>(flat(r.drives()->target(), at))) + " m to go;";
                    for (const auto& other : robots)
                        if (other->id() != r.id() && flat(other->position(), at) < 4.0f && !other->mate().flies)
                            q.stallWith += std::string(other->dead() ? " wreck of " : " ") + robotName(other->kind()) + " " + std::to_string(other->id()) + " " + std::to_string(flat(other->position(), at)).substr(0, 4) + " m";
                }
            } else {
                q.stalled = 0.0f;
                q.stalledAt = at;
                q.stallYaw = r.yaw();
            }
            if (drives(r))
                for (const auto& other : robots)
                    if (other->id() > r.id() && !other->dead() && drives(*other) && std::abs(other->position().y - at.y) < 1.5f && flat(other->position(), at) < 0.8f * (halfOf(r) + halfOf(*other))) q.overlap += kDt;
            if (const Mate me = r.mate(); me.flies)
                for (const auto& other : robots)
                    if (const Mate you = other->mate(); you.id > me.id && you.flies && glm::length(you.at - me.at) < 0.8f * (me.radius + you.radius)) m_all.inAir += kDt;
            q.moods += r.mood() != q.mood;
            q.mood = r.mood();
            if (r.mood() == Mood::Hostile) {
                q.hostile += kDt;
                q.sees += open(r.eye(), m_player.feet() + vec3(0, 1.2f, 0)) ? kDt : 0.0f;
            }
            q.searching += r.mood() == Mood::Searching ? kDt : 0.0f;
            q.nearest = std::min(q.nearest, flat(at, m_player.feet()));
            const bool warns = r.threatens();
            q.attacks += warns && !q.warned;
            q.warned = warns;
        }
        if (m_steps % 30 == 0) bearings();
        for (const FxEvent& e : s.fx) m_events.push_back({e.type, e.position});
        if (m_trace && m_steps % 6 == 0) write();
        s.fx.clear();
        s.marks.clear();
        s.notice.clear();
    }
    // How far round you those stand that are after you: 0 all on one side, 1 on all.
    void bearings() {
        vec2 sum(0.0f);
        int n = 0;
        for (const auto& r : sim().robots()) {
            if (r->dead() || r->mood() != Mood::Hostile || flat(r->position(), m_player.feet()) > 60.0f) continue;
            const vec3 d = r->position() - m_player.feet();
            sum += glm::normalize(vec2(d.x, d.z) + vec2(1.0e-4f, 0.0f));
            ++n;
        }
        if (n < 2) return;
        m_all.bearings += 1.0f - glm::length(sum) / static_cast<float>(n);
        ++m_all.bearingSamples;
    }
    static nlohmann::json at(const vec3& p) { return {std::round(p.x * 100.0f) / 100.0f, std::round(p.y * 100.0f) / 100.0f, std::round(p.z * 100.0f) / 100.0f}; }
    void write() {
        nlohmann::json j;
        j["t"] = m_time;
        j["player"] = {{"at", at(m_player.feet())}, {"yaw", sim().yaw()}, {"hurt", m_hurt}, {"crouch", m_player.crouch}, {"fire", m_player.fire}};
        for (const auto& r : sim().robots()) {
            if (!here(*r) && flat(r->position(), m_player.feet()) > 90.0f) continue;
            j["robots"].push_back({{"id", r->id()}, {"kind", robotName(r->kind())}, {"at", at(r->position())}, {"yaw", r->yaw()}, {"look", yawTo(r->facing())}, {"mood", static_cast<int>(r->mood())}, {"dead", r->dead()},
                                   {"warns", r->threatens()}, {"core", r->body().core / std::max(r->body().maxCore, 1.0f)}});
            if (r->drives() && r->drives()->going()) j["robots"].back()["to"] = at(r->drives()->target());
        }
        for (const Bullet& b : sim().bullets()) j["bullets"].push_back({at(b.previous), at(b.position), b.robot});
        for (const Hearing::Source& s : sim().hearing().sources()) j["sounds"].push_back(at(s.at));
        for (const auto& [fx, p] : m_events)
            if (fx == Fx::PlayerHit || fx == Fx::Shell || fx == Fx::RocketBurst || fx == Fx::Melee || fx == Fx::RobotDown) j["events"].push_back({static_cast<int>(fx), at(p)});
        m_events.clear();
        *m_trace << j.dump() << '\n';
    }

    void finish() {
        ++m_all.runs;
        m_all.seconds += m_time;
        m_all.hurt += m_hurt;
        m_all.downs += m_downs;
        for (const auto& up : sim().robots()) {
            const Robot& r = *up;
            const Record& q = m_records[r.id()];
            m_all.killed += r.dead();
            if (!here(r) && m_o.plan == "rounds" && m_lab.land->site(m_o.site)->land() == false) continue;
            ++m_all.machines;
            m_all.attacks += q.attacks;
            m_all.overlap += q.overlap;
            m_all.inWalls += q.inWalls;
            m_all.hostile += q.hostile;
            m_all.sees += q.sees;
            m_all.moved += q.moved;
            if (q.longestStall > 2.5f) {
                ++m_all.stalls;
                char line[160];
                std::snprintf(line, sizeof(line), "%s %d stands still for %.1f s on its way at %.1f %.1f %.1f", robotName(r.kind()), r.id(), static_cast<double>(q.longestStall), static_cast<double>(q.stallPlace.x), static_cast<double>(q.stallPlace.y), static_cast<double>(q.stallPlace.z));
                m_all.notes.push_back(line + std::string(", ") + q.stallWith);
            }
        }
    }

    Lab& m_lab;
    const Options& m_o;
    Totals& m_all;
    std::ofstream* m_trace;
    Player m_player;
    std::mt19937 m_rng;
    Zone m_site;
    std::map<int, Record> m_records;
    std::vector<std::pair<Fx, vec3>> m_events;
    float m_time = 0.0f, m_hurt = 0.0f;
    u32 m_steps = 0;
    int m_downs = 0;
};

// What stands around the site, a byte for every quarter of a metre: 0 open, 1 knee-high, 2 higher than your head.
void writeMap(Lab& lab, const Options& o) {
    constexpr float kCell = 0.25f, kAround = 45.0f;
    const Zone& b = lab.land->site(o.site)->bounds;
    const vec2 lo = b.min - vec2(kAround);
    const int w = static_cast<int>((b.max.x - b.min.x + 2.0f * kAround) / kCell), h = static_cast<int>((b.max.y - b.min.y + 2.0f * kAround) / kCell);
    std::ofstream out(o.map, std::ios::binary);
    out << w << ' ' << h << ' ' << lo.x << ' ' << lo.y << ' ' << kCell << ' ' << b.min.x << ' ' << b.min.y << ' ' << b.max.x << ' ' << b.max.y << '\n';
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const float x = lo.x + (static_cast<float>(i) + 0.5f) * kCell, z = lo.y + (static_cast<float>(j) + 0.5f) * kCell, y = lab.land->height(x, z);
            const auto wall = [&](float up) {
                return lab.physics.raycast(Ray{{x - 0.5f * kCell, y + up, z}, vec3(1, 0, 0)}, kCell, kLayerWorld) || lab.physics.raycast(Ray{{x, y + up, z - 0.5f * kCell}, vec3(0, 0, 1)}, kCell, kLayerWorld);
            };
            out.put(wall(1.5f) ? 2 : wall(0.7f) ? 1 : 0);
        }
}

bool parse(int argc, char** argv, Options& o) {
    if (argc < 2) return false;
    o.assets = argv[1];
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (i + 1 >= argc) return false;
        const char* v = argv[++i];
        if (a == "--plan") o.plan = v;
        else if (a == "--site") o.site = v;
        else if (a == "--seed") o.seed = static_cast<u32>(std::atoi(v));
        else if (a == "--runs") o.runs = std::atoi(v);
        else if (a == "--seconds") o.seconds = static_cast<float>(std::atof(v));
        else if (a == "--minute") o.minute = static_cast<float>(std::atof(v));
        else if (a == "--trace") o.trace = v;
        else if (a == "--map") o.map = v;
        else if (a == "--robots") o.guests = guestsIn(v);
        else return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parse(argc, argv, o)) {
        std::puts("wrackline_fight_lab <assets folder> --plan rounds|noise|stand|fight|hide|vanish|outside|sneak [--site KEY] [--seed N] [--seconds S] [--runs N] [--minute M] [--trace FILE] [--map FILE] [--robots skua,lurcher]");
        return 2;
    }
    assets::setRoot(o.assets);
    Lab lab(o.guests);
    if (!lab.land->site(o.site)) {
        std::printf("no site %s\n", o.site.c_str());
        return 2;
    }
    if (!o.map.empty()) writeMap(lab, o);
    std::ofstream trace;
    if (!o.trace.empty()) trace.open(o.trace);
    Totals all;
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < o.runs; ++i) Run(lab, o, o.seed + static_cast<u32>(i), all, o.trace.empty() ? nullptr : &trace).play();
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    const auto d = [](float v) { return static_cast<double>(v); };
    const double minutes = d(all.seconds) / 60.0;
    std::printf("%s %s: %d runs, %.1f min, %.2f ms a step\n", o.site.c_str(), o.plan.c_str(), all.runs, minutes, 1000.0 * took / (d(all.seconds) * 60.0));
    std::printf("  stalls %d, in each other %.1f s (%.1f s in the air), fliers through things %.1f s, driven %.0f m\n", all.stalls, d(all.overlap), d(all.inAir), d(all.inWalls), d(all.moved));
    std::printf("  attacks %.1f a minute, damage %.0f a minute, down %d times, machines broken %d\n", all.attacks / minutes, d(all.hurt) / minutes, all.downs, all.killed);
    std::printf("  hostile %.0f s, seeing you %.0f %% of it, round you %.2f\n", d(all.hostile), all.hostile > 0.0f ? 100.0 * d(all.sees / all.hostile) : 0.0, all.bearingSamples > 0 ? d(all.bearings) / all.bearingSamples : 0.0);
    if (all.noises > 0) std::printf("  %s %d of %d, after %.1f s%s\n", o.plan == "hide" || o.plan == "vanish" ? "gave up" : "came", all.came, all.noises, all.came > 0 ? d(all.comes) / all.came : 0.0, o.plan == "hide" || o.plan == "vanish" ? (", found again " + std::to_string(all.found)).c_str() : "");
    for (const std::string& n : all.notes) std::printf("  - %s\n", n.c_str());
    return 0;
}
