#pragma once
// A pretend player for the real Sim, and ground to fight on. Everything that decides a fight is the game's
// own: guns, spread, recoil, bullets, bandages, rolls and the robots with their minds. Only the hands and the head of the
// player are made up here: where he looks, when he pulls the trigger, and where he goes. Used by
// fight_sim.cpp and by a test.
#include "Gantry.h"
#include "Sim.h"
#include <cstdarg>
#include <cstdio>
#include <map>
#include <optional>

namespace wl::fight {

inline constexpr float kStep = 1.0f / 60.0f;

// --- How good the pretend player is. GUESSES, all of them -----------------------------------------------
// They are set so that a rifle hits a Drover that drives about 25 m away with the share of its rounds that
// people reach in such games: about 40, 55 and 70 %.
struct Skill {
    const char* name = "";
    float reaction = 0.25f;  // s from seeing something to doing something about it
    // Aiming
    float error = 0.80f;     // degrees he is off once he has settled on something: half of the time less than about this
    float flick = 0.10f;     // share of a quick turn he is off by when it ends
    float settles = 0.30f;   // s that takes to go away
    float lag = 0.16f;       // s he follows behind something that moves
    float predicts = 0.7f;   // share of that he makes up by knowing where it is going
    float leads = 0.7f;      // share of the bullet's flight he aims ahead
    float hand = 11.0f;      // how quickly the view closes in on where he wants it, 1/s
    float recoil = 0.6f;     // share of the kick he pulls down at once; the rest after a moment
    float sure = 1.1f;      // shoots when he is at most this many times the size of the thing off it
    float click = 0.18f;     // s between two pulls of the trigger at best
    float holds = 1.5f;      // an automatic: lets go when the spread is this many times what he shoots at
    // Knowing
    bool weak = true;        // shoots at the weak point while it shows, and knows bare metal from plates
    bool flanks = false;     // goes round for it
    bool strips = false;     // shoots off guns, pods and emitters when that is quicker
    // Moving
    float strafes = 0.7f;    // share of the time he moves while he shoots
    float dodges = 0.6f;     // chance to do the right thing about an attack that is announced
    float cover = 7.0f;      // m he goes for cover to reload
    float hurtAt = 45.0f;    // health below which he looks for cover and a bandage
};

inline const std::array<Skill, 3>& skills() {
    static const std::array<Skill, 3> all = [] {
        Skill slow, usual, good;
        slow.name = "slow", usual.name = "usual", good.name = "good";
        slow.reaction = 0.35f, slow.error = 1.0f, slow.sure = 1.15f, slow.flick = 0.16f, slow.settles = 0.45f, slow.lag = 0.22f, slow.predicts = 0.5f, slow.leads = 0.3f, slow.hand = 8.0f;
        slow.recoil = 0.45f, slow.click = 0.25f, slow.holds = 2.2f, slow.weak = false, slow.strafes = 0.4f, slow.dodges = 0.3f, slow.cover = 3.0f, slow.hurtAt = 35.0f;
        good.reaction = 0.18f, good.error = 0.55f, good.sure = 0.9f, good.flick = 0.06f, good.settles = 0.20f, good.lag = 0.11f, good.predicts = 0.85f, good.leads = 0.95f, good.hand = 16.0f;
        good.recoil = 0.85f, good.click = 0.14f, good.holds = 1.1f, good.flanks = good.strips = true, good.strafes = 0.85f, good.dodges = 0.85f, good.cover = 9.0f, good.hurtAt = 50.0f;
        return std::array<Skill, 3>{slow, usual, good};
    }();
    return all;
}

// --- The ground --------------------------------------------------------------------------------------------

struct Box { vec3 lo, hi; };

// Flat and dry, with the kind of cover the sites have: containers, low walls, posts and a shed or two.
// The Gantry has its own, with nothing high within 9 m of its round, as in Outfall.
struct Ground {
    static constexpr float kX = 60.0f, kZ = 50.0f; // m from the middle to the walls
    std::vector<Box> boxes;
    std::vector<vec3> route; // of the machine that is fought
    bool gantry = false;

    explicit Ground(bool forGantry, bool open = false) : gantry(forGantry) {
        const auto add = [&](float x, float z, float wide, float deep, float high, float from = 0.0f) { boxes.push_back({{x - 0.5f * wide, from, z - 0.5f * deep}, {x + 0.5f * wide, high, z + 0.5f * deep}}); };
        const auto across = [&](float x, float z) { add(x, z, 6.1f, 2.4f, 2.6f); };
        const auto along = [&](float x, float z) { add(x, z, 2.4f, 6.1f, 2.6f); };
        const auto shed = [&](float x, float z) { // a roof on two walls
            add(x, z, 6.0f, 5.0f, 3.3f, 3.0f);
            add(x, z - 2.4f, 6.0f, 0.2f, 3.0f);
            add(x, z + 2.4f, 6.0f, 0.2f, 3.0f);
        };
        if (forGantry) route = {{0, 0, 0}, {0, 0, -26}, {0, 0, 26}};
        else route = {{-9, 0, -4}, {8, 0, -5}, {9, 0, 7}, {-8, 0, 8}};
        if (open) return;
        if (forGantry) {
            for (const float x : {-18.0f, 18.0f})
                for (const float z : {-34.0f, -12.0f, 10.0f, 32.0f}) (std::abs(z) > 11.0f ? across(x, z) : along(x, z));
            for (const float x : {-34.0f, 34.0f})
                for (const float z : {-24.0f, 0.0f, 24.0f}) along(x, z);
            shed(-25.0f, 21.0f), shed(26.0f, -22.0f);
            for (const float x : {-10.0f, 11.0f})
                for (const float z : {-21.0f, 3.0f, 18.0f}) add(x, z, 4.0f, 0.6f, 0.95f); // low enough for it to stand near
            return;
        }
        across(-38, -28), along(-15, -30), across(12, -27), along(36, -30);
        along(-46, -3), along(-22, -10), along(23, -8), across(46, -2);
        across(-34, 20), along(-14, 21), across(16, 21), along(38, 20);
        across(-48, 38), along(-20, 40), across(6, 38), across(31, 40);
        across(1, 1);
        shed(-32, 2), shed(33, 6);
        for (const vec2 p : {vec2(-6, -15), vec2(19, 4), vec2(-26, 30), vec2(28, -20), vec2(-30, -16), vec2(2, 28)}) add(p.x, p.y, 4.0f, 0.5f, 1.0f);
        for (const vec2 p : {vec2(-12, -17), vec2(16, -15), vec2(-18, 4), vec2(24, 28), vec2(-40, 10), vec2(44, 12)}) add(p.x, p.y, 1.2f, 1.2f, 4.0f);
    }

    void build(World& world) const {
        const auto solid = [&](const vec3& lo, const vec3& hi) {
            const Entity e = world.create(Transform{0.5f * (lo + hi), quat(1, 0, 0, 0), hi - lo});
            world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
            world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        };
        solid({-kX - 1, -1, -kZ - 1}, {kX + 1, 0, kZ + 1});
        solid({-kX - 1, 0, -kZ - 1}, {kX + 1, 5, -kZ}), solid({-kX - 1, 0, kZ}, {kX + 1, 5, kZ + 1});
        solid({-kX - 1, 0, -kZ}, {-kX, 5, kZ}), solid({kX, 0, -kZ}, {kX + 1, 5, kZ});
        for (const Box& b : boxes) solid(b.lo, b.hi);
    }
    bool free(const vec3& p, float room) const {
        if (std::abs(p.x) > kX - room || std::abs(p.z) > kZ - room) return false;
        return std::none_of(boxes.begin(), boxes.end(), [&](const Box& b) { return p.x > b.lo.x - room && p.x < b.hi.x + room && p.z > b.lo.z - room && p.z < b.hi.z + room; });
    }
    bool sees(const vec3& a, const vec3& b) const {
        return std::none_of(boxes.begin(), boxes.end(), [&](const Box& box) {
            float from = 0.0f, to = 1.0f;
            for (int i = 0; i < 3; ++i) {
                const float d = b[i] - a[i];
                if (std::abs(d) < 1.0e-6f) {
                    if (a[i] < box.lo[i] || a[i] > box.hi[i]) return false;
                    continue;
                }
                const float u = (box.lo[i] - a[i]) / d, v = (box.hi[i] - a[i]) / d;
                from = std::max(from, std::min(u, v));
                to = std::min(to, std::max(u, v));
            }
            return from < to;
        });
    }
    // Places against the high boxes, a step away from them.
    std::vector<vec3> shelters() const {
        std::vector<vec3> out;
        constexpr float kOff = 0.95f;
        for (const Box& b : boxes) {
            if (b.lo.y > 0.1f || b.hi.y < 1.9f) continue;
            for (const float u : {0.15f, 0.5f, 0.85f})
                for (const vec3& p : {vec3(math::lerp(b.lo.x, b.hi.x, u), 0, b.lo.z - kOff), vec3(math::lerp(b.lo.x, b.hi.x, u), 0, b.hi.z + kOff), vec3(b.lo.x - kOff, 0, math::lerp(b.lo.z, b.hi.z, u)),
                                      vec3(b.hi.x + kOff, 0, math::lerp(b.lo.z, b.hi.z, u))})
                    if (free(p, 0.5f)) out.push_back(p);
        }
        return out;
    }
};

// Files with the ways of the machines, so that they are worked out once and not for every fight.
struct Ways {
    std::array<std::string, 3> files; // the Drover's, the Bulwark's, the Picker's
    static std::array<NavMeshSettings, 3> settings() { // as on the Flats
        NavMeshSettings n = Yard::navigation();
        n.cellSize = 0.3f;
        n.bandHeight = 1.0f;
        n.trackStatics = false;
        n.bounds = {{-Ground::kX, -1.0f, -Ground::kZ}, {Ground::kX, 6.0f, Ground::kZ}};
        NavMeshSettings wide = n, small = n;
        wide.agentRadius = 1.5f, wide.agentHeight = 2.7f, wide.maxClimb = 0.5f;
        small.agentRadius = 0.6f, small.agentHeight = 0.8f;
        return {n, wide, small};
    }
    // False: they could not be worked out or written.
    static bool make(const Ground& ground, const std::string& start, Ways& out) {
        World world;
        PhysicsWorld physics{world};
        ground.build(world);
        physics.sync();
        const auto all = settings();
        for (size_t i = 0; i < 3; ++i) {
            Navigation nav{world, physics};
            out.files[i] = start + std::to_string(i) + ".navmesh";
            if (!nav.build(all[i]) || !nav.save(out.files[i])) return false;
        }
        return true;
    }
    void remove() const {
        for (const std::string& f : files) std::remove(f.c_str());
    }
};

// --- One fight ----------------------------------------------------------------------------------------------

// Still: stands there and looks. Walks: goes from side to side as one does while aiming, and minds no warning.
// Evades: moves and dodges as he does in a fight. Only who Fights shoots, takes cover and uses bandages.
enum class Way { Fights, Still, Walks, Evades };

struct Setup {
    std::vector<RobotKind> robots{RobotKind::Drover}; // the first is the one that is met
    int gun = kHalyard, level = 1;
    Skill skill = skills()[1];
    float distance = 25.0f; // m to the first at the start
    int rounds = 120;       // all of them, those in the gun included
    int bandages = 2;
    float vest = 0.0f, health = 0.0f; // health 0: a whole one
    float limit = 120.0f;   // s, then it is broken off
    Way way = Way::Fights;
    bool ambush = false;    // else they hear of him as he sees them
    u32 seed = 1;
    bool trace = false;
};

enum class End { Won, Died, Dry, Time }; // Dry: no rounds left
struct Result {
    End end = End::Time;
    float seconds = 0.0f;     // from the first shot, or from when a machine was first after him, to the end
    float opened = 0.0f;      // s from the start until then
    int shots = 0, bullets = 0, hits = 0, weak = 0, plates = 0, parts = 0; // bullets: pellets too. hits: all; parts and plates and weak points are among them
    float magazines = 0.0f;
    float hurt = 0.0f;        // before vest and bandages
    float left = 0.0f;        // health
    int bandages = 0, rolls = 0;
    float reloading = 0.0f, covered = 0.0f; // s: reloading; out of everyone's sight
    float metres = 0.0f;      // mean distance of the shots
};

inline float flatLength(const vec3& v) { return glm::length(vec2(v.x, v.z)); }
inline vec3 flatWay(const vec3& v) { return glm::normalize(vec3(v.x, 0.0f, v.z) + vec3(0, 0, 1.0e-5f)); }
inline float wrapAngle(float a) { return std::remainder(a, math::kTau); }

inline const char* shown(const Robot& r, const vec3& to) { // which side of its hull one sees from there
    const float c = glm::dot(yawForward(r.yaw()), flatWay(to - r.position()));
    return c > 0.7f ? "front" : c < -0.7f ? "rear" : "side";
}

// As far as a gun is good for: where half of its damage still lands on something 0.8 m across.
inline float goodRange(const WeaponTuning& w) {
    float best = 5.0f;
    for (float d = 5.0f; d <= 60.0f; d += 1.0f) {
        const float cone = d * std::tan(math::radians(w.aimSpread + 0.15f));
        if (damageAt(w, d) / std::max(w.damage, 0.01f) * std::min(0.4f / std::max(cone, 0.01f), 1.0f) >= 0.5f) best = d;
    }
    return best;
}

class Player {
public:
    Player(Sim& sim, World& world, Navigation& nav, const Ground& ground, const Setup& setup, const Zone& home)
        : m_home(home), m_sim(sim), m_world(world), m_nav(nav), m_ground(ground), m_setup(setup), m_skill(setup.skill), m_shelters(ground.shelters()), m_rng(setup.seed * 7919u + 17u) {
        const float reach = goodRange(sim.guns().weapon(setup.gun));
        m_far = math::clamp(reach, 6.0f, 32.0f);
        m_near = math::clamp(0.45f * m_far, 4.5f, 13.0f);
        m_goal = sim.motor().feet();
        m_acts = m_skill.reaction + random(0.0f, 0.15f);
    }

    // Before every step of the game: turns the view and says what he presses.
    PlayerInput think() {
        m_time += kStep;
        PlayerInput in;
        if (!m_sim.alive()) return in;
        remember();
        if (m_time < m_acts) {
            m_sim.look(vec2(0.0f), false, kStep);
            return in;
        }
        chooseTarget();
        warnings();
        moves(in);
        aims(in);
        if (m_setup.way == Way::Fights) hands(in);
        m_fired = in.fireHeld;
        return in;
    }
    void saw(const FxEvent& e) { // after the step
        if (e.type == Fx::PlayerHit) m_extra += random(0.3f, 0.6f) * std::min(m_skill.error * 2.0f, 1.2f); // he flinches
    }

    bool covered() const { return m_covered; }
    const char* doing() const { return m_doing; }
    const char* idle() const { return m_idle; } // why he does not shoot; null: he does
    float off() const { return m_off; } // degrees from what he shoots at
    const Robot* target() const { return m_target; }

private:
    struct Seen { vec3 at[40]; int n = 0; }; // where a machine was in the last steps
    struct Threat {
        bool on = false, dodges = false, done = false;
        float since = 0.0f;
        float frozen = -1.0f; // s since its rail gun stands still
    };
    struct Spot { // what he shoots at: a place on a shape of the machine
        Entity shape = kNullEntity;
        vec3 at{0.0f};        // in the shape's own space
        float radius = 0.3f;  // m, of what he sees of it
        float worth = 0.0f;
        int part = -1;
    };

    float random(float lo, float hi) { return lo + (hi - lo) * static_cast<float>(m_rng() % 100003u) / 100003.0f; }
    bool chance(float p) { return random(0.0f, 1.0f) < p; }
    vec3 feet() const { return m_sim.motor().feet(); }
    vec3 eye() const { return feet() + vec3(0, 1.5f, 0); }
    static vec3 middle(const Robot& r) { // of its body, as someone sees it who does not know it
        switch (r.kind()) {
        case RobotKind::Drover: return r.position() + vec3(0, 0.98f, 0);
        case RobotKind::Bulwark: return r.position() + vec3(0, 1.4f, 0);
        case RobotKind::Picker: return r.position() + vec3(0, 0.33f, 0);
        case RobotKind::Locker: return r.position() + vec3(0, 0.55f, 0);
        case RobotKind::Gantry: return r.position() + vec3(0, 9.0f, 0);
        default: return r.position();
        }
    }
    static float bulk(const Robot& r) { // m, half of what one sees of it, across and up
        switch (r.kind()) {
        case RobotKind::Lark: return 0.25f;
        case RobotKind::Picker: return 0.32f;
        case RobotKind::Bulwark: return 1.1f;
        case RobotKind::Gantry: return 2.5f;
        default: return 0.5f;
        }
    }
    bool clear(const vec3& a, const vec3& b) const {
        const float d = glm::length(b - a);
        return d < 0.1f || !m_sim.physics().raycast(Ray{a, (b - a) / d}, d - 0.05f, kLayerWorld);
    }
    // Something of it can be seen from there.
    bool shows(const vec3& from, const Robot& r) const { return clear(from, middle(r)) || clear(from, r.eye()); }
    bool exposed(const vec3& at) const { // to any machine that is after him, or may be soon
        for (const auto& r : m_sim.robots())
            if (!r->dead() && (clear(r->eye(), at + vec3(0, 1.1f, 0)) || clear(r->eye(), at + vec3(0, 1.6f, 0)))) return true;
        return false;
    }
    // Who does not shoot would only have to walk out of the machine's home to be left alone, so he stays in it.
    bool allowed(const vec3& at) const { return m_setup.way == Way::Fights || (at.x > m_home.min.x + 3.0f && at.x < m_home.max.x - 3.0f && at.z > m_home.min.y + 3.0f && at.z < m_home.max.y - 3.0f); }
    bool open(const vec3& way, float metres) const { return !m_nav.raycast(feet(), feet() + way * metres) && (allowed(feet() + way * metres) || !allowed(feet())); }

    void remember() {
        for (const auto& r : m_sim.robots()) {
            Seen& s = m_seen[r->id()];
            const vec3 now = r->position();
            if (s.n == 0) std::fill(std::begin(s.at), std::end(s.at), now);
            s.at[static_cast<size_t>(s.n++) % std::size(s.at)] = now;
        }
    }
    vec3 before(const Robot& r, float seconds) const {
        const Seen& s = m_seen.at(r.id());
        const int back = std::clamp(static_cast<int>(std::lround(seconds / kStep)), 0, std::min(s.n, static_cast<int>(std::size(s.at))) - 1);
        return s.at[static_cast<size_t>(s.n - 1 - back) % std::size(s.at)];
    }

    // --- What he shoots at ---

    void chooseTarget() {
        const Robot* old = m_target;
        if (m_target && m_target->dead()) m_target = nullptr;
        if (m_target && m_time < m_nextTarget) return;
        m_nextTarget = m_time + 0.25f;
        const Robot* best = nullptr;
        float most = -1.0e9f;
        m_visible = false;
        for (const auto& r : m_sim.robots()) {
            if (r->dead()) continue;
            const float d = flatLength(r->position() - feet());
            const bool seen = shows(eye(), *r);
            float score = -d;
            if (seen) score += 25.0f;
            if (r.get() == old) score += 8.0f;
            if (r->kind() == RobotKind::Picker && d < 12.0f) score += 14.0f; // it is on him, and quickly dealt with
            if (r->kind() == RobotKind::Lark && r->mood() == Mood::Hostile) score += r->diving() || r->climbing() ? 12.0f : -4.0f;
            if (score > most) most = score, best = r.get(), m_visible = seen;
        }
        m_target = best;
        if (best != old) {
            m_spot = {};
            m_nextSpot = m_time + (old ? m_skill.reaction : 0.0f);
            m_goalUntil = 0.0f;
        }
        if (m_visible) m_lastSeen = m_time;
    }

    // How much good a hit there does, against one on the bare body.
    float worth(const Robot& r, const HitShape& s) const {
        const BodyPart& p = r.body().parts[static_cast<size_t>(s.part)];
        const Tuning& t = m_sim.tuning();
        if (p.broken || p.kind == PartKind::Core) return 1.0f;
        if (p.kind == PartKind::Weak) return t.shooting.weakPoint;
        if (p.kind == PartKind::Plate) return 0.4f * std::min(m_sim.guns().weapon().plateDamage, 1.0f); // it is in the way, and gives in the end
        if (r.kind() == RobotKind::Lark) return std::max(r.body().core / std::max(p.health, 1.0f), 0.5f); // without a fan it falls
        float w = t.shooting.partToCore;
        if (m_skill.strips && !p.name.starts_with("part_wheel") && !r.disarmed()) {
            // Worth it when it goes well before the machine does.
            const float share = p.health / std::max(r.body().core, 1.0f);
            if (share < 0.6f) w += 0.9f * (1.0f - share);
        }
        return w;
    }

    void chooseSpot() {
        const vec3 from = m_sim.gun(1.0f).muzzle;
        const Robot& r = *m_target;
        const float metres = std::max(glm::length(middle(r) - from), 1.0f);
        const auto look = [&](const vec3& at) { // what is hit on the way there
            const vec3 d = at - from;
            const float length = glm::length(d);
            return m_sim.physics().raycast(Ray{from, d / std::max(length, 0.01f)}, length + 3.0f, kLayerWorld | kLayerRobotPart);
        };
        const auto shapeOf = [&](const RayHit& hit) -> const HitShape* {
            const HitShape* s = hit ? m_world.tryGet<HitShape>(hit.entity) : nullptr;
            return s && s->robot == r.id() ? s : nullptr;
        };
        Spot best;
        const auto offer = [&](const RayHit& hit) {
            const HitShape* s = shapeOf(hit);
            if (!s) return;
            const mat4 m = m_world.worldMatrix(hit.entity);
            const vec3 way = glm::normalize(hit.point - from);
            // As large as the box looks from here.
            const vec3 x(m[0]), y(m[1]), z(m[2]);
            const float a = glm::length(x), b = glm::length(y), c = glm::length(z);
            const float area = b * c * std::abs(glm::dot(way, x / a)) + a * c * std::abs(glm::dot(way, y / b)) + a * b * std::abs(glm::dot(way, z / c));
            const float radius = std::sqrt(area / math::kPi), angle = math::degrees(radius / metres);
            const float off = std::sqrt(m_skill.error * m_skill.error * 1.6f + 0.25f * m_sim.guns().weapon().aimSpread * m_sim.guns().weapon().aimSpread);
            const float hits = 1.0f - std::exp(-0.5f * angle * angle / (off * off));
            // What misses a small part of the machine still finds the rest of it.
            const float value = (worth(r, *s) * hits + 0.35f * (1.0f - hits)) * (hit.entity == m_spot.shape ? 1.2f : 1.0f);
            if (value > best.worth) best = {hit.entity, vec3(glm::inverse(m) * vec4(hit.point, 1.0f)), radius, value, s->part};
        };
        if (m_skill.weak) {
            for (const auto [e, s] : m_world.registry().view<HitShape>().each())
                if (s.robot == r.id()) offer(look(vec3(m_world.worldMatrix(e)[3])));
        }
        if (best.shape == kNullEntity) offer(look(middle(r)));
        if (best.shape == kNullEntity) // only a bit of it shows
            for (const auto [e, s] : m_world.registry().view<HitShape>().each())
                if (s.robot == r.id()) offer(look(vec3(m_world.worldMatrix(e)[3])));
        if (!m_skill.weak && best.shape != kNullEntity) best.radius = std::max(best.radius, r.kind() == RobotKind::Lark ? 0.25f : 0.35f); // he shoots at all of it
        if (best.shape != kNullEntity && best.shape != m_spot.shape && m_spot.shape != kNullEntity) m_extra += 0.4f * m_skill.error;
        m_spot = best;
    }

    // Where he believes the spot is, the lead he gives it included.
    std::optional<vec3> aimPoint() {
        if (m_spot.shape == kNullEntity || !m_world.valid(m_spot.shape) || !m_world.tryGet<HitShape>(m_spot.shape)) return {};
        const vec3 now = vec3(m_world.worldMatrix(m_spot.shape) * vec4(m_spot.at, 1.0f));
        const Robot& r = *m_target;
        const vec3 then = before(r, m_skill.lag), speed = (then - before(r, m_skill.lag + 0.12f)) / 0.12f;
        const float flight = glm::length(now - eye()) / std::max(m_sim.guns().weapon().bulletSpeed, 1.0f);
        const vec3 drop(0.0f, 0.5f * 9.81f * m_sim.guns().weapon().bulletDrop * flight * flight * m_skill.leads, 0.0f);
        return now - (r.position() - then) + speed * (m_skill.lag * m_skill.predicts + flight * m_skill.leads) + drop;
    }

    // --- Turning the view ---

    void aims(PlayerInput& in) {
        const bool wants = m_target && !m_away;
        if (wants && m_time >= m_nextSpot) {
            m_nextSpot = m_time + 0.15f;
            chooseSpot();
        }
        std::optional<vec3> at = wants ? aimPoint() : std::nullopt;
        m_onSpot = at.has_value();
        if (m_setup.way == Way::Walks) in.aim = true;
        if (m_setup.way == Way::Fights && m_onSpot && m_sim.motor().state() != MoveState::Roll) in.aim = true;
        const CameraPose c = m_sim.camera(1.0f);
        vec3 look = c.forward();
        if (at) look = glm::normalize(*at - c.eye);
        else if (m_away && glm::length(m_run) > 0.1f) look = m_run; // sprinting: looks where he goes
        else if (m_target) look = glm::normalize(middle(*m_target) - c.eye);
        const float yaw = std::atan2(-look.x, -look.z), pitch = std::asin(math::clamp(look.y, -1.0f, 1.0f));

        // The hand is never still and never quite right: more so after a quick turn.
        const vec2 to(-math::degrees(wrapAngle(yaw - m_sim.yaw())), math::degrees(pitch - m_sim.pitch()));
        const float turn = glm::length(to);
        if (turn > m_lastTurn + 3.0f) m_extra = std::max(m_extra, std::min(m_skill.flick * turn, 6.0f));
        m_lastTurn = turn;
        m_extra *= std::exp(-kStep / m_skill.settles);
        constexpr float kWanders = 0.30f; // s
        const float keep = std::exp(-kStep / kWanders), push = std::sqrt(1.0f - keep * keep);
        const float moving = 1.0f + 0.25f * math::saturate(m_sim.motor().horizontalSpeed() / 4.4f), sight = in.aim ? 1.0f : 1.3f;
        for (int i = 0; i < 2; ++i) m_wander[i] = m_wander[i] * keep + push * normal();
        const vec2 error = m_wander * (m_skill.error * 0.85f * moving * sight + 0.7f * m_extra);

        // What the kick did that he has not made up for yet.
        m_kicked *= std::exp(-kStep / 0.22f);
        const vec2 goal = to + error + m_kicked;
        const vec2 step = goal * (1.0f - std::exp(-m_skill.hand * kStep));
        const float most = 420.0f * kStep, length = glm::length(step);
        const vec2 turns = length > most ? step * (most / length) : step;
        const float yawBefore = m_sim.yaw(), pitchBefore = m_sim.pitch();
        m_sim.look(turns, m_fired, kStep);
        const vec2 kick(-math::degrees(wrapAngle(m_sim.yaw() - yawBefore)) - turns.x, math::degrees(m_sim.pitch() - pitchBefore) - turns.y);
        m_kicked += kick * (1.0f - m_skill.recoil);

        if (at) {
            const CameraPose now = m_sim.camera(1.0f);
            m_off = math::degrees(std::acos(math::clamp(glm::dot(now.forward(), glm::normalize(*at - now.eye)), -1.0f, 1.0f)));
            m_metres = glm::length(*at - now.eye);
        } else {
            m_off = 180.0f;
        }
    }
    float normal() { return std::sqrt(-2.0f * std::log(random(1.0e-5f, 1.0f))) * std::cos(random(0.0f, math::kTau)); }

    // --- Trigger, reload, bandage ---

    void hands(PlayerInput& in) {
        const GunRack& g = m_sim.guns();
        const WeaponTuning& w = g.weapon();
        m_sinceClick += kStep;
        if (m_sim.bandaging()) {
            in.aim = false;
            m_idle = "bandages";
            return;
        }
        const bool rolls = m_sim.motor().state() == MoveState::Roll;
        // --- Bandage: out of sight, or when nothing else is left ---
        const float health = m_sim.health();
        const bool need = m_sim.bandages() > 0 && health < (m_healing ? 0.72f * m_sim.tuning().health.health : m_skill.hurtAt);
        m_healing = need;
        if (need) {
            m_hurtFor += kStep;
            const bool quiet = m_covered && m_coveredFor > 0.15f;
            const bool must = m_hurtFor > 6.0f && !m_warned && nearest() > 9.0f;
            if ((quiet || must) && !rolls && !m_sim.motor().airborne()) {
                in.healPressed = true;
                in.aim = false;
                return;
            }
        } else {
            m_hurtFor = 0.0f;
        }
        // --- Reload: when empty by itself, else when there is a moment for it ---
        const float full = static_cast<float>(std::max(w.magazine, 1)), share = static_cast<float>(g.ammo()) / full;
        if (!g.reloading() && g.reserve(g.current()) > 0 && ((m_covered && share < 0.6f) || (!m_visible && m_time - m_lastSeen > 0.5f && share < 0.75f))) in.reloadPressed = true;
        // --- Trigger ---
        m_idle = g.reloading() ? "reloads" : rolls ? "rolls" : m_away ? "runs" : !m_visible ? "sees nothing" : !m_onSpot ? "finds nothing to hit" : nullptr;
        if (m_idle || !m_onSpot || g.ammo() == 0) return;
        // He shoots when he is on the machine, though he means a certain spot of it; a weak point he wants to hit.
        const bool fine = m_target && m_spot.part >= 0 && m_target->body().parts[static_cast<size_t>(m_spot.part)].kind == PartKind::Weak;
        const float size = math::degrees(std::atan((fine ? 1.5f * m_spot.radius : std::max(m_spot.radius, bulk(*m_target))) / std::max(m_metres, 0.5f)));
        const float cone = m_sim.spread();
        const bool shot = w.pellets > 1;
        if (m_metres > (shot ? 1.7f * std::max(goodRange(w), 6.0f) : 90.0f)) return m_idle = "is too far off", void(); // no use from here
        const float near = std::max(size, 0.35f * m_skill.error) + (shot ? 0.35f * w.aimSpread : 0.0f);
        const bool settled = g.aimBlend() > (m_metres < 7.0f ? 0.3f : 0.95f);
        // Lets go when the spread has grown too wide for what he shoots at, and waits until it is back.
        if (cone > std::max(m_skill.holds * size, w.aimSpread + 0.25f) && !shot) m_waits = true;
        else if (cone < std::max(0.7f * m_skill.holds * size, w.aimSpread + 0.12f) || shot) m_waits = false;
        const bool on = m_off < near * m_skill.sure * (g.sinceShot() < 0.4f ? 1.6f : 1.0f);
        m_idle = !settled ? "raises the gun" : m_waits ? "lets the spread settle" : !on ? "is off the target" : nullptr;
        if (m_idle) return;
        if (m_checked + 0.1f < m_time) { // the dot is on something in front of it, or the barrel is
            m_checked = m_time;
            m_blocked = m_sim.aim(1.0f).blocked;
            m_blockedFor = m_blocked ? m_blockedFor + 0.1f : 0.0f;
        }
        if (m_blocked) return m_idle = "has something in the way", void();
        if (w.automatic) {
            in.fireHeld = true;
            in.firePressed = !m_fired;
        } else if (m_sinceClick >= m_skill.click && g.sinceShot() >= static_cast<float>(w.stepsBetweenShots - 5) * kStep) {
            in.firePressed = in.fireHeld = true;
            m_sinceClick = 0.0f;
        }
    }
    float nearest() const {
        float d = 1.0e9f;
        for (const auto& r : m_sim.robots())
            if (!r->dead()) d = std::min(d, flatLength(r->position() - feet()));
        return d;
    }

    // --- Attacks that are announced ---

    void jumpAside(const vec3& way, float seconds, bool roll) {
        m_dodge = way;
        m_dodgeUntil = m_time + seconds;
        m_dodgeRoll = roll;
    }
    // Across the line between them, to the side that has room and that he is going to anyway.
    vec3 aside(const vec3& from) {
        const vec3 to = flatWay(feet() - from), side(-to.z, 0.0f, to.x), v = m_sim.motor().velocity();
        const float s = glm::dot(v, side) >= 0.0f ? 1.0f : -1.0f;
        if (open(side * s, 3.5f)) return side * s;
        if (open(side * -s, 3.5f)) return side * -s;
        return open(to, 3.0f) ? to : side * s;
    }

    void warnings() {
        m_warned = false;
        const bool still = m_setup.way == Way::Still || m_setup.way == Way::Walks;
        const RobotTuning& t = m_sim.tuning().robots;
        for (const auto& r : m_sim.robots()) {
            Threat& now = m_threats[r->id()];
            const bool on = !r->dead() && r->threatens();
            if (!on) {
                now = {};
                continue;
            }
            if (!now.on) now = {true, chance(m_skill.dodges), false, -random(0.0f, 0.08f), -1.0f};
            now.since += kStep;
            m_warned = true;
            if (still || now.done || !now.dodges || m_time < m_dodgeUntil) continue;
            const float late = now.since - m_skill.reaction, away = flatLength(r->position() - feet());
            if (late < 0.0f) continue;
            const vec3 from = r->position();
            if (r->rams() || r->disarmed()) { // it comes straight on
                if (!r->rams() || away > 6.0f) continue;
                jumpAside(aside(from), 0.6f, true);
                now.done = true;
                continue;
            }
            switch (r->kind()) {
            case RobotKind::Drover: // it aims where he was: anything quick across will do
                if (now.since < t.burstWarning - 0.2f) break;
                jumpAside(aside(from), 0.65f, chance(0.35f));
                now.done = true;
                break;
            case RobotKind::Bulwark: {
                vec3 at, way;
                bool frozen = false;
                if (!r->railLine(at, way, frozen, m_world) || !frozen) break;
                now.frozen = std::max(now.frozen, 0.0f) + kStep;
                if (now.frozen < m_skill.reaction) break;
                jumpAside(aside(at), 0.6f, true);
                now.done = true;
                break;
            }
            case RobotKind::Lark:
                if (now.since < t.larkWarning - 0.1f) break;
                jumpAside(aside(from), 1.3f, chance(0.3f));
                now.done = true;
                break;
            case RobotKind::Picker:
                if (now.since < t.pickerWarning - 0.10f) break;
                if (away < t.pulseReach + 0.5f) {
                    if (chance(0.6f)) m_jump = true; // over it
                    else jumpAside(aside(from), 0.6f, true);
                }
                now.done = true;
                break;
            default: break; // marks on the ground: below
            }
        }
        if (!still) marks();
    }

    // How bad it is to be there, by the marks on the ground that he has had time to see.
    float danger(const vec3& at) const {
        float worst = 0.0f;
        const auto near = [&](const vec3& mark, float radius) { worst = std::max(worst, math::saturate((radius + 0.7f - flatLength(at - mark)) / 0.7f)); };
        for (const Rocket& r : m_sim.rockets().all()) {
            if (r.age < m_skill.reaction && r.state == Rocket::State::Marked) continue;
            near(r.mark(), r.kind.radius);
            if (r.kind.arc >= 0.0f) continue; // the flat ones burst on whoever stands in their way
            const vec2 a(r.from.x, r.from.z), d = vec2(r.lands.x, r.lands.z) - a, p = vec2(at.x, at.z) - a;
            const float u = math::saturate(glm::dot(p, d) / std::max(glm::dot(d, d), 1.0e-4f));
            if (glm::length(p - d * u) < 0.6f) worst = std::max(worst, 0.8f);
        }
        for (const Shell& s : m_sim.shells())
            if (s.time > m_skill.reaction) near(s.to, s.radius);
        for (const auto& r : m_sim.robots())
            if (r->gantry() && !r->dead() && r->gantry()->ringLit()) near(r->gantry()->ring(), 0.5f * m_sim.tuning().gantry.ring + 0.8f);
        return worst;
    }
    void marks() {
        if (m_time < m_nextMarks) return;
        m_nextMarks = m_time + 0.1f;
        const bool any = !m_sim.rockets().all().empty() || !m_sim.shells().empty() || std::any_of(m_sim.robots().begin(), m_sim.robots().end(), [](const auto& r) { return r->gantry() && !r->dead() && r->gantry()->ringLit(); });
        if (!any) {
            m_marked = false;
            return;
        }
        if (!m_marked) m_marked = true, m_minds = chance(m_skill.dodges); // once for each salvo, or for those that come together
        m_warned = true;
        if (!m_minds || m_time < m_dodgeUntil) return;
        const float here = danger(feet());
        if (here <= 0.0f) return;
        vec3 best(0.0f);
        float least = here - 0.05f;
        bool far = false;
        for (int i = 0; i < 12; ++i)
            for (const float metres : {2.4f, 4.2f}) {
                const float a = math::kTau * static_cast<float>(i) / 12.0f;
                const vec3 way(std::cos(a), 0.0f, std::sin(a));
                if (!open(way, metres + 0.3f)) continue;
                const float score = danger(feet() + way * metres) + 0.02f * metres + 0.15f * danger(feet() + way * (0.5f * metres));
                if (score < least) least = score, best = way, far = metres > 3.0f;
            }
        if (glm::length(best) > 0.5f) jumpAside(best, far ? 0.6f : 0.5f, far);
    }

    // --- Where he goes ---

    void go(PlayerInput& in, const vec3& way) const { in.move = {glm::dot(way, yawRight(m_sim.yaw())), glm::dot(way, yawForward(m_sim.yaw()))}; }

    void setGoal(const vec3& to, float seconds) {
        m_goal = to;
        m_goalUntil = m_time + seconds;
        m_path = m_nav.findPath(feet(), to, true);
        m_corner = 1;
    }
    vec3 along() { // which way now; zero: there
        while (m_corner < m_path.size() && flatLength(m_path[m_corner] - feet()) < 0.35f) ++m_corner;
        return m_corner < m_path.size() ? flatWay(m_path[m_corner] - feet()) : vec3(0.0f);
    }

    std::optional<vec3> shelter(float within) {
        std::optional<vec3> best;
        float least = within;
        for (const vec3& p : m_shelters) {
            const float d = flatLength(p - feet());
            if (d >= least || exposed(p)) continue;
            bool past = false; // not by way of a machine
            for (const auto& r : m_sim.robots())
                if (!r->dead() && r->kind() != RobotKind::Lark && flatLength(r->position() - p) < 4.0f) past = true;
            if (past) continue;
            least = d;
            best = p;
        }
        return best;
    }

    // Which side of it the weak point is on; none: it has none that one can walk to.
    std::optional<vec3> back(const Robot& r) const {
        switch (r.kind()) {
        case RobotKind::Drover:
        case RobotKind::Bulwark:
        case RobotKind::Gantry: return -yawForward(r.yaw());
        case RobotKind::Locker: return -r.facing();
        default: return {};
        }
    }

    void chooseGoal() {
        const Robot& r = *m_target;
        const vec3 there = r.position();
        const float d = flatLength(there - feet());
        float nearest = m_near, farthest = m_far;
        if (r.kind() == RobotKind::Gantry) nearest = std::max(nearest, 13.0f), farthest = std::max(farthest, nearest + 6.0f); // not under it
        const std::optional<vec3> rear = m_skill.flanks ? back(r) : std::nullopt;
        const bool behind = rear && glm::dot(flatWay(feet() - there), *rear) > 0.6f;
        if (m_visible && allowed(feet()) && m_blockedFor < 0.3f && d > nearest && d < farthest && (!rear || behind || chance(0.35f))) {
            if (!chance(m_skill.strafes) || r.mood() != Mood::Hostile) { // stands and shoots
                m_path.clear();
                m_goalUntil = m_time + random(0.5f, 1.3f);
                return;
            }
            const vec3 to = flatWay(there - feet()), side(-to.z, 0.0f, to.x);
            m_side = chance(0.7f) ? -m_side : m_side;
            for (const float s : {m_side, -m_side}) {
                const vec3 p = feet() + side * (s * random(1.8f, 4.5f)) + to * random(-0.8f, 0.8f);
                if (m_nav.raycast(feet(), p) || !allowed(p) || !shows(p + vec3(0, 1.5f, 0), r)) continue;
                m_side = s;
                setGoal(p, 2.5f);
                return;
            }
        }
        // Somewhere he can shoot from.
        vec3 best = there;
        float least = 1.0e9f;
        const vec3 mine = flatWay(feet() - there);
        const float now = std::atan2(mine.z, mine.x);
        for (int i = 0; i < 18; ++i) {
            const float a = now + random(-1.0f, 1.0f) * (i < 9 ? 0.7f : 2.4f), far = random(nearest + 0.5f, std::max(farthest - 1.0f, nearest + 1.5f));
            const vec3 way(std::cos(a), 0.0f, std::sin(a)), p = there + way * far;
            if (!m_ground.free(p, 1.0f) || !allowed(p) || !m_nav.nearestPoint(p, vec3(0.6f, 2.0f, 0.6f)) || !shows(p + vec3(0, 1.5f, 0), r)) continue;
            float cost = flatLength(p - feet());
            if (rear) cost -= 14.0f * glm::dot(way, *rear);
            if (cost < least) least = cost, best = p;
        }
        setGoal(best, m_visible ? 1.6f : 2.5f);
    }

    void moves(PlayerInput& in) {
        const MoveState body = m_sim.motor().state();
        if (m_time >= m_nextCovered) {
            m_nextCovered = m_time + 0.1f;
            m_covered = !exposed(feet());
        }
        m_coveredFor = m_covered ? m_coveredFor + kStep : 0.0f;
        m_away = false;
        m_doing = "stands";
        if (m_setup.way == Way::Still || !m_target) return;
        if (m_setup.way == Way::Walks) {
            const vec3 to = flatWay(m_target->position() - feet()), side(-to.z, 0.0f, to.x);
            if (m_time >= m_goalUntil) m_side = -m_side, m_goalUntil = m_time + random(1.0f, 3.0f);
            if (!open(side * m_side, 1.0f)) m_side = -m_side;
            m_doing = "walks";
            go(in, side * m_side);
            return;
        }
        // --- Out of the way first ---
        if (m_jump) {
            m_jump = false;
            m_doing = "jumps";
            in.jumpPressed = in.jumpHeld = true;
        }
        if (m_time < m_dodgeUntil) {
            m_doing = "dodges";
            go(in, m_dodge);
            // A roll would throw away the reload he is in: then he only steps aside.
            if (m_dodgeRoll && !m_sim.guns().reloading() && m_sim.motor().stamina() > m_sim.tuning().move.rollCost && !m_sim.bandaging()) in.rollPressed = true;
            m_dodgeRoll = false;
            m_goalUntil = 0.0f;
            return;
        }
        const bool fights = m_setup.way == Way::Fights;
        // --- Cover: hurt, or with an empty gun ---
        const GunRack& g = m_sim.guns();
        const bool hurt = fights && (m_healing || m_sim.bandaging()), empty = fights && g.reloading() && g.reloadProgress() < 0.75f && !m_covered;
        if (hurt || (empty && m_time - m_coverTried > 2.0f) || (m_toCover && g.reloading())) {
            if (m_covered) {
                m_doing = hurt ? "hides" : "reloads in cover";
                if (m_sim.bandaging() || hurt || g.reloading()) return; // stays
            } else if (!m_toCover || m_time >= m_goalUntil) {
                m_coverTried = m_time;
                if (const auto at = shelter(hurt ? 26.0f : m_skill.cover)) {
                    setGoal(*at, 1.5f);
                    m_toCover = true;
                } else {
                    m_toCover = false;
                }
            }
            if (m_toCover) {
                const vec3 way = along();
                m_doing = "runs for cover";
                if (glm::length(way) > 0.1f) {
                    if (hurt && flatLength(m_goal - feet()) > 4.0f && !m_sim.motor().exhausted() && !m_sim.bandaging()) in.sprint = m_away = true, m_run = way;
                    go(in, way);
                    return;
                }
                m_goalUntil = 0.0f; // he is there, and it is none any more
            }
        } else {
            m_toCover = false;
        }
        // --- The fight ---
        if (m_time >= m_goalUntil) chooseGoal();
        const float d = flatLength(m_target->position() - feet());
        const float tooNear = m_target->kind() == RobotKind::Gantry ? 9.0f : 0.6f * m_near;
        if (d < tooNear && m_target->kind() != RobotKind::Lark) { // backs off, still shooting
            const vec3 from = flatWay(feet() - m_target->position());
            for (const float turn : {0.0f, 0.7f, -0.7f, 1.3f, -1.3f}) {
                const vec3 way = glm::angleAxis(turn, math::kUp) * from;
                if (!open(way, 2.0f)) continue;
                m_doing = "backs off";
                go(in, way);
                return;
            }
        }
        const vec3 way = along();
        if (glm::length(way) < 0.1f) {
            if (!m_path.empty()) m_path.clear(), m_goalUntil = std::min(m_goalUntil, m_time + random(0.1f, 0.5f));
            m_doing = "stands";
        } else {
            const float left = flatLength(m_goal - feet());
            m_doing = m_visible ? "strafes" : "looks for a line";
            if (left > 7.0f && (!m_visible || d > 1.7f * m_far) && !m_sim.motor().exhausted() && body == MoveState::Ground) {
                in.sprint = m_away = true;
                m_run = way;
                m_doing = "runs";
            }
            go(in, way);
        }
        // Pushing against something.
        m_stuck = glm::length(way) > 0.1f && m_sim.motor().horizontalSpeed() < 0.3f && body == MoveState::Ground ? m_stuck + kStep : 0.0f;
        if (m_stuck > 0.6f) m_stuck = 0.0f, m_goalUntil = 0.0f, m_side = -m_side;
    }

    Zone m_home; // the first machine's: it does not go out of it
    Sim& m_sim;
    World& m_world;
    Navigation& m_nav;
    const Ground& m_ground;
    const Setup& m_setup;
    Skill m_skill;
    std::vector<vec3> m_shelters;
    std::mt19937 m_rng;
    std::unordered_map<int, Seen> m_seen;
    std::unordered_map<int, Threat> m_threats;
    float m_time = 0.0f, m_acts = 0.0f;
    float m_near = 8.0f, m_far = 25.0f; // m, where his gun is good
    // Target
    const Robot* m_target = nullptr;
    Spot m_spot;
    bool m_visible = false, m_onSpot = false;
    float m_nextTarget = 0.0f, m_nextSpot = 0.0f, m_lastSeen = 0.0f;
    // View
    vec2 m_wander{0.0f}, m_kicked{0.0f};
    float m_extra = 0.0f, m_lastTurn = 0.0f, m_off = 180.0f, m_metres = 1.0f;
    // Hands
    bool m_fired = false, m_waits = false, m_blocked = false, m_healing = false;
    float m_sinceClick = 1.0f, m_checked = -1.0f, m_blockedFor = 0.0f, m_hurtFor = 0.0f;
    // Legs
    vec3 m_goal{0.0f}, m_run{0.0f}, m_dodge{0.0f};
    std::vector<vec3> m_path;
    size_t m_corner = 0;
    float m_goalUntil = 0.0f, m_side = 1.0f, m_stuck = 0.0f, m_dodgeUntil = 0.0f, m_nextMarks = 0.0f, m_nextCovered = 0.0f, m_coveredFor = 0.0f, m_coverTried = -10.0f;
    bool m_away = false, m_dodgeRoll = false, m_jump = false, m_warned = false, m_marked = false, m_minds = false, m_covered = false, m_toCover = false;
    const char* m_doing = "stands";
    const char* m_idle = "reacts";
};

// What all fights of a run share; nothing in it changes.
struct Data {
    Tuning tuning;
    GunModCatalog mods;
    GunLevels levels;
    Ground yard{false}, wide{true};       // `wide`: the Gantry's
    Ways yardWays, wideWays;
};

// Where they stand: the machines about the middle, he at the right distance with a clear line to the first.
inline Field place(const Ground& g, const Ways& ways, const Setup& s, std::mt19937& rng) {
    const auto random = [&](float lo, float hi) { return lo + (hi - lo) * static_cast<float>(rng() % 100003u) / 100003.0f; };
    Field f;
    f.build = [&g](World& world, const Art&) { g.build(world); };
    const auto all = Ways::settings();
    f.nav = all[0], f.wideNav = all[1], f.smallNav = all[2];
    f.navigate = [&ways](World&, PhysicsWorld&, Navigation& nav, Navigation& wide, Navigation& small) { return nav.load(ways.files[0]) && wide.load(ways.files[1]) && small.load(ways.files[2]); };
    f.ground = [](const vec3&) { return 0.0f; };
    f.place = [](const vec3&) { return ""; };

    const float turn = random(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f; // the round, either way about
    for (size_t i = 0; i < s.robots.size(); ++i) {
        const RobotKind kind = s.robots[i];
        std::vector<vec3> route = g.route;
        if (turn < 0.0f) std::reverse(route.begin(), route.end());
        const size_t first = rng() % route.size();
        std::rotate(route.begin(), route.begin() + static_cast<std::ptrdiff_t>(first), route.end());
        vec3 at = route[0];
        if (i > 0) { // the others 8 to 16 m from it, as they stand in the sites
            for (int k = 0; k < 60; ++k) {
                const float a = random(0.0f, math::kTau), d = random(8.0f, 16.0f);
                at = f.posts[0].at.position + vec3(std::cos(a) * d, 0.0f, std::sin(a) * d);
                if (g.free(at, 1.6f)) break;
            }
            route.insert(route.begin(), at);
        }
        Zone home{vec2(1.0e9f), vec2(-1.0e9f)}; // as FlatsLand does it
        for (const vec3& p : route) home = {glm::min(home.min, vec2(p.x, p.z)), glm::max(home.max, vec2(p.x, p.z))};
        home = {glm::max(home.min - vec2(18.0f), vec2(1.0f - Ground::kX, 1.0f - Ground::kZ)), glm::min(home.max + vec2(18.0f), vec2(Ground::kX - 1.0f, Ground::kZ - 1.0f))};
        if (kind == RobotKind::Lark) {
            at.y = 9.0f;
            home = {{-30.0f, -30.0f}, {30.0f, 30.0f}};
            route.clear();
        }
        f.posts.push_back({std::string(robotName(kind)) + " " + std::to_string(i + 1), kind, {at, random(-math::kPi, math::kPi)}, home, route});
    }
    const vec3 it = f.posts[0].at.position;
    f.start = {{-Ground::kX + 4.0f, 0.0f, 0.0f}, 0.0f};
    float distance = s.distance;
    for (int k = 0; k < 400; ++k) {
        if (k % 100 == 99) distance *= 0.9f; // no such place
        const float a = random(0.0f, math::kTau);
        const vec3 p = vec3(it.x, 0.0f, it.z) + vec3(std::cos(a) * distance, 0.0f, std::sin(a) * distance);
        if (!g.free(p, 1.2f) || !g.sees(p + vec3(0, 1.5f, 0), {it.x, std::max(it.y, 1.0f), it.z})) continue;
        const vec3 to = it - p;
        f.start = {p, std::atan2(-to.x, -to.z) + random(-0.35f, 0.35f)};
        break;
    }
    return f;
}

// What the bullets of someone who shoots all over it would land on, as shares: once from each side, all as it
// stands there new. Straight lines 5 cm apart.
inline std::vector<std::pair<std::string, std::unordered_map<std::string, float>>> sides(const Data& data, RobotKind kind) {
    Setup s;
    s.robots = {kind};
    s.distance = 40.0f;
    const bool gantry = kind == RobotKind::Gantry;
    std::mt19937 dice(1);
    const Ground bare(gantry, true);
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    const Art art;
    Sim sim(world, physics, nav, data.tuning, art, place(bare, gantry ? data.wideWays : data.yardWays, s, dice), 1);
    for (int i = 0; i < 3; ++i) {
        sim.step({}, kStep);
        physics.step(kStep);
    }
    const Robot& r = *sim.robots().front();
    const vec3 middle = r.position() + vec3(0, gantry ? 6.0f : kind == RobotKind::Lark ? 0.0f : 1.0f, 0), ahead = yawForward(r.yaw()), right = yawRight(r.yaw());
    const float half = gantry ? 9.0f : 3.0f;
    std::vector<std::pair<std::string, std::unordered_map<std::string, float>>> out;
    const vec3 up = math::kUp;
    for (const auto& [name, from] : {std::pair<const char*, vec3>{"front", ahead}, {"front corner", ahead + right}, {"side", right}, {"rear corner", right - ahead}, {"rear", -ahead}, {"front, 30 up", ahead * 0.866f + up * 0.5f}, {"below, 45", ahead - up}}) {
        const vec3 way = -glm::normalize(from), across = glm::normalize(glm::cross(way, up)), over = glm::cross(across, way);
        std::unordered_map<std::string, float> hits;
        float all = 0.0f;
        for (float x = -half; x <= half; x += 0.05f)
            for (float y = -half; y <= half; y += 0.05f) {
                const RayHit hit = physics.raycast(Ray{middle - way * 15.0f + across * x + over * y, way}, 30.0f, kLayerRobotPart);
                const HitShape* h = hit ? world.tryGet<HitShape>(hit.entity) : nullptr;
                if (!h || h->robot != r.id()) continue;
                hits[r.body().parts[static_cast<size_t>(h->part)].name] += 1.0f;
                all += 1.0f;
            }
        for (auto& [part, n] : hits) n /= all;
        hits["m2"] = all * 0.0025f;
        out.push_back({name, hits});
    }
    return out;
}

inline Result play(const Data& data, const Setup& s) {
    const bool gantry = std::find(s.robots.begin(), s.robots.end(), RobotKind::Gantry) != s.robots.end();
    const Ground& ground = gantry ? data.wide : data.yard;
    std::mt19937 dice(s.seed * 104729u + 7u);
    for (int i = 0; i < 8; ++i) (void)dice();

    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    const Art art; // nothing is drawn
    const Tuning& t = data.tuning;
    const Field field = place(ground, gantry ? data.wideWays : data.yardWays, s, dice);
    Sim sim(world, physics, nav, t, art, field, s.seed);
    TideClock tide;
    tide.set(600.0); // low water, and the Gantry on its round
    sim.setTide(tide, true);
    sim.setGunMods(data.mods);
    sim.setGunLevels(data.levels);
    sim.setLevel(s.gun, s.level);
    Sim::Supplies carries;
    carries.guns.guns[static_cast<size_t>(s.gun)] = true;
    carries.guns.rounds[static_cast<size_t>(s.gun)] = s.rounds;
    carries.guns.keys = {s.gun, -1};
    carries.bandages = s.bandages;
    carries.vest = carries.vestMost = s.vest;
    sim.supply(carries);
    sim.takeGun(s.gun);
    if (s.health > 0.0f) sim.setHealth(s.health);
    // The pack and what else he wears, the gun, the rounds and the vest.
    sim.motor().setLoad(4.0f + data.mods.weight[static_cast<size_t>(s.gun)] + 0.02f * static_cast<float>(s.rounds) + (s.vest > 0.0f ? 3.5f : 0.0f) - t.move.carried);
    sim.fx.clear();

    Player player(sim, world, nav, ground, s, field.posts[0].home);
    Result r;
    r.left = sim.health();
    float time = 0.0f, begun = -1.0f, metres = 0.0f;
    const auto say = [&](const char* what, const char* format = "", auto... values) {
        if (!s.trace) return;
        char text[256];
        if constexpr (sizeof...(values) == 0) std::snprintf(text, sizeof(text), "%s", format);
        else std::snprintf(text, sizeof(text), format, values...);
        std::printf("%7.2f  %-14s %s\n", static_cast<double>(time), what, text);
    };
    std::unordered_map<int, Mood> moods;
    for (const auto& robot : sim.robots()) {
        moods[robot->id()] = robot->mood();
        const vec3 p = robot->position();
        say("starts", "%s %d at %.0f, %.0f with %.0f health; you at %.0f, %.0f, %.1f m away", robotName(robot->kind()), robot->id(), static_cast<double>(p.x), static_cast<double>(p.z),
            static_cast<double>(robot->body().core), static_cast<double>(sim.motor().feet().x), static_cast<double>(sim.motor().feet().z), static_cast<double>(flatLength(p - sim.motor().feet())));
    }
    if (!s.ambush) sim.makeNoise({sim.motor().feet(), 200.0f, true, Sound::Gunfire});
    const char* doing = "";
    bool reloading = false, covered = false, bandaging = false;
    std::map<std::string, int> idle; // steps, by why he did not shoot
    float dry = 0.0f;
    const WeaponTuning& gun = sim.guns().weapon(s.gun);
    int bandages = sim.bandages();
    std::unordered_map<int, float> health;
    while (time < s.limit + std::max(begun, 0.0f)) {
        const PlayerInput in = player.think();
        sim.step(in, kStep);
        nav.step(kStep);
        physics.step(kStep);
        world.flushDestroyed();
        time += kStep;

        for (const FxEvent& e : sim.fx) {
            player.saw(e);
            switch (e.type) {
            case Fx::MuzzleFlash:
                if (begun < 0.0f) begun = time;
                ++r.shots;
                r.bullets += std::max(gun.pellets, 1);
                if (player.target()) metres += glm::length(player.target()->position() - sim.motor().feet());
                say("shot", "%d left, off by %.2f degrees, spread %.2f, %.1f m, %s", sim.guns().ammo(), static_cast<double>(player.off()), static_cast<double>(sim.spread()),
                    static_cast<double>(player.target() ? glm::length(player.target()->position() - sim.motor().feet()) : 0.0f), player.doing());
                break;
            case Fx::PlayerHit:
                r.hurt += e.strength;
                say("HURT", "%.0f, health %.0f, vest %.0f, while he %s", static_cast<double>(e.strength), static_cast<double>(sim.health()), static_cast<double>(sim.vest()), player.doing());
                break;
            case Fx::Roll: ++r.rolls, say("roll"); break;
            case Fx::Jump: say("jump"); break;
            case Fx::BarrelsSpin:
            case Fx::RailCharge:
            case Fx::LarkWarning:
            case Fx::PulseCharge:
            case Fx::PodUp:
            case Fx::GantryRing:
            case Fx::RobotWarning: say("warning", "%s", robotName(static_cast<RobotKind>(e.value))); break;
            case Fx::RailLocked: say("line stands", "%s", robotName(static_cast<RobotKind>(e.value))); break;
            case Fx::GantryMissiles: say("missiles"); break;
            case Fx::GantryKneel: say("kneels"); break;
            case Fx::Lob: say("lobs a shell"); break;
            case Fx::PlateBreak: say("plate gone"); break;
            case Fx::PartBreak: say("part gone"); break;
            case Fx::RobotDown: say("KILLED", "%s", robotName(static_cast<RobotKind>(e.value))); break;
            case Fx::BandageDone: say("bandaged", "health %.0f", static_cast<double>(sim.health())); break;
            case Fx::PlayerDown: say("DIES"); break;
            default: break;
            }
        }
        sim.fx.clear();
        for (const Mark m : sim.marks) {
            ++r.hits;
            const bool weak = m == Mark::Weak || (m == Mark::Kill && sim.board().part.starts_with("weak"));
            r.weak += weak;
            r.plates += m == Mark::Plate || m == Mark::PlateBreak;
            r.parts += m == Mark::PartBreak || ((m == Mark::Hit || m == Mark::Kill) && sim.board().part.starts_with("part"));
        }
        if (!sim.marks.empty() && s.trace)
            for (const auto& robot : sim.robots()) {
                float& was = health.try_emplace(robot->id(), robot->body().maxCore).first->second;
                const float now = robot->body().core;
                if (sim.robots().size() > 1 && now >= was) continue; // of several only the one that lost health; a hit on its plates is not told then
                say("hit", "%zu on %s %d (last: %s), its health %.0f -> %.0f", sim.marks.size(), robotName(robot->kind()), robot->id(), sim.board().part.c_str(), static_cast<double>(was), static_cast<double>(now));
                was = now;
            }
        sim.marks.clear();
        sim.notice.clear();
        if (s.trace && std::floor(time) > std::floor(time - kStep)) // where they are, every second
            for (const auto& robot : sim.robots()) {
                if (robot->dead()) continue;
                const vec3 p = robot->position(), me = sim.motor().feet();
                say("  ..", "%s %d at %.0f, %.0f with its %s to you, %.1f m from you at %.0f, %.0f with %.0f health and %d rounds", robotName(robot->kind()), robot->id(), static_cast<double>(p.x), static_cast<double>(p.z),
                    shown(*robot, me), static_cast<double>(flatLength(p - me)),
                    static_cast<double>(me.x), static_cast<double>(me.z), static_cast<double>(sim.health()), sim.guns().ammo());
            }

        bool alive = false;
        for (const auto& robot : sim.robots()) {
            alive = alive || !robot->dead();
            if (Mood& was = moods[robot->id()]; was != robot->mood()) {
                was = robot->mood();
                if (was == Mood::Hostile && begun < 0.0f) begun = time;
                if (!robot->dead()) say(was == Mood::Hostile ? "SEEN" : "mood", "%s %d: %s, %.1f m away", robotName(robot->kind()), robot->id(), moodName(was), static_cast<double>(flatLength(robot->position() - sim.motor().feet())));
            }
        }
        if (bandages != sim.bandages()) ++r.bandages, bandages = sim.bandages();
        if (bandaging != sim.bandaging()) {
            bandaging = sim.bandaging();
            if (bandaging) say("bandages", "health %.0f, %s", static_cast<double>(sim.health()), player.covered() ? "in cover" : "in the open");
        }
        if (reloading != sim.guns().reloading()) {
            reloading = sim.guns().reloading();
            say(reloading ? "reloads" : "reload over", "%d in it, %d left", sim.guns().ammo(), sim.guns().reserve(s.gun));
        }
        if (s.trace && (std::string_view(doing) != player.doing() || covered != player.covered())) {
            doing = player.doing(), covered = player.covered();
            say("he", "%s%s", doing, covered ? ", out of sight" : "");
        }
        if (begun >= 0.0f) {
            if (s.trace) ++idle[player.idle() ? player.idle() : "shoots"];
            r.reloading += sim.guns().reloading() ? kStep : 0.0f;
            r.covered += player.covered() ? kStep : 0.0f;
        }
        if (!alive) {
            r.end = End::Won;
            break;
        }
        if (!sim.alive()) {
            r.end = End::Died;
            break;
        }
        if (s.way == Way::Fights && sim.guns().ammo() == 0 && sim.guns().reserve(s.gun) == 0 && (dry += kStep) > 1.0f) {
            r.end = End::Dry;
            break;
        }
    }
    r.opened = std::max(begun, 0.0f);
    r.seconds = time - r.opened;
    r.magazines = static_cast<float>(r.shots) / static_cast<float>(std::max(gun.magazine, 1));
    r.metres = r.shots > 0 ? metres / static_cast<float>(r.shots) : 0.0f;
    r.left = sim.health();
    static constexpr const char* kEnds[] = {"won", "died", "out of rounds", "time is up"};
    for (const auto& [why, steps] : idle) say("he", "%s for %.1f s", why.c_str(), static_cast<double>(static_cast<float>(steps) * kStep));
    say("END", "%s after %.1f s: %d shots, %d of %d bullets hit, %.0f damage taken, %d bandages", kEnds[static_cast<size_t>(r.end)], static_cast<double>(r.seconds), r.shots, r.hits, r.bullets, static_cast<double>(r.hurt), r.bandages);
    return r;
}

} // namespace wl::fight
