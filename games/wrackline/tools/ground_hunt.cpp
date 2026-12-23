// Looks for places where the body falls through the ground, gets stuck, or stands in a wall, on the real Flats or on the
// grey ground, without a screen. By hand, not a test: it takes from minutes to hours.
//   wrackline_ground_hunt places [--grid M] [--land-grid M] [--site KEY] [--seconds S] [--part I/N] [--one "x y z seed water"]
//   wrackline_ground_hunt crowd  [--raids N] [--seed S] [--seconds S]     random play in whole raids, with machines and tide
//   wrackline_ground_hunt resume [--raids N] [--seed S]                   stops and goes on in the middle of moves
//   wrackline_ground_hunt things [--raids N] [--seed S]                   can every case, thing, lost pack and what you drop be taken
//   wrackline_ground_hunt exits  [--site KEY] [--part I/N]                from every site to every way out, at three hours
//   wrackline_ground_hunt long   [--raids N] [--seed S]                   whole raids in one process; what grows, what slows down
// Everywhere: --grey for the grey ground, --data DIR. Every finding has what it takes to see it again.
#include "FlatsLand.h"
#include "Breakup.h"
#include "Gantry.h"
#include "Marks.h"
#include "PlayerMotor.h"
#include "RaidGame.h"
#include "assets/Assets.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct Options {
    std::string what, site, one, data = WL_DATA_DIR;
    float grid = 1.5f, landGrid = 9.0f, seconds = 8.0f;
    int raids = 4, part = 0, parts = 1;
    unsigned seed = 1;
    bool grey = false, verbose = false;
};

double d(float v) { return static_cast<double>(v); }
float across(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

std::string text(const std::string& file) {
    std::ifstream in(file);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

LootData shipped(const std::string& dir) {
    LootData data;
    std::string error;
    if (!data.parseItems(text(dir + "/items.json"), &error) || !data.parseLoot(text(dir + "/loot.json"), &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        std::exit(2);
    }
    return data;
}

struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    RaidRules rules;
    const LootData& data;
    LandRef land;
    RaidGame game;
    Play(LandRef l, const LootData& loot, const Tuning& t = {}) : tuning(t), data(loot), land(l), game(world, physics, nav, tuning, rules, data, art, l) {}
    void step(const PlayerInput& in, const RaidUse& use = {}) {
        game.step(in, use, kDt);
        physics.step(kDt);
        world.flushDestroyed();
    }
    void forget() {
        game.sim().fx.clear();
        game.sim().marks.clear();
        game.events.clear();
        game.loot().events.clear();
    }
};

// What stands at a place, for a report.
std::string where(const RaidLand& land, const vec3& p) {
    char line[160];
    std::string name = land.siteAt(p);
    vec3 o(0.0f);
    if (const auto* flats = dynamic_cast<const FlatsLand*>(&land))
        for (const SiteFile& s : flats->files())
            if (!s.land() && s.bounds.contains(p)) name = s.key, o = s.at;
    const vec3 q = p - o;
    std::snprintf(line, sizeof line, "%s (%.2f %.2f %.2f), world (%.2f %.2f %.2f)", name.empty() ? "between" : name.c_str(), d(q.x), d(q.y), d(q.z), d(p.x), d(p.y), d(p.z));
    return line;
}

// Somebody impatient: does one thing for a moment, then another.
class Impatient {
public:
    explicit Impatient(u32 seed) : m_rng(seed) {}
    PlayerInput next(const PlayerMotor& m) {
        if (m_left-- <= 0) choose(m);
        PlayerInput in;
        in.move = m_move;
        in.yaw = m_yaw;
        in.sprint = m_sprint;
        in.jumpHeld = m_hold;
        in.jumpPressed = m_hold ? m_left % 20 == 0 : chance(m_jumpy);
        in.crouchPressed = chance(m_crouchy);
        in.rollPressed = chance(m_rolly);
        in.aim = m_aim;
        return in;
    }
    float share() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }
    bool chance(float p) { return share() < p; }

private:
    void choose(const PlayerMotor& m) {
        m_left = 10 + static_cast<int>(share() * 80.0f);
        const float what = share();
        // On in much the same way more often than not, so that corners get pushed into.
        m_yaw = chance(0.6f) ? m_yaw + (share() - 0.5f) * 1.2f : share() * math::kTau;
        if (m_yaw > math::kPi) m_yaw -= math::kTau;
        const float side = chance(0.25f) ? (share() - 0.5f) * math::kTau : 0.0f;
        m_move = what < 0.05f ? vec2(0.0f) : vec2(std::sin(side), std::cos(side));
        m_sprint = chance(0.6f);
        m_hold = chance(0.35f);
        m_aim = chance(0.1f);
        m_jumpy = chance(0.4f) ? 0.05f : 0.003f;
        m_crouchy = chance(0.3f) ? 0.04f : m.crouched() ? 0.02f : 0.002f;
        m_rolly = chance(0.3f) ? 0.03f : 0.001f;
    }
    std::mt19937 m_rng;
    int m_left = 0;
    float m_yaw = 0.0f, m_jumpy = 0.0f, m_crouchy = 0.0f, m_rolly = 0.0f;
    vec2 m_move{0.0f};
    bool m_sprint = false, m_hold = false, m_aim = false;
};

// Watches one body from step to step and says what is wrong with it.
class Watch {
public:
    Watch(Play& play) : m_play(play) {}
    void start(const vec3& feet) { m_last = feet, m_in = m_under = 0, m_air = 0.0f, m_airY = feet.y, m_said.clear(); }

    // "" or what is wrong; every kind once.
    std::string step(const PlayerMotor& m) {
        const vec3 p = m.feet(), was = std::exchange(m_last, p);
        if (!std::isfinite(p.x + p.y + p.z) || !std::isfinite(glm::length(m.velocity())) || !std::isfinite(m.stamina())) return say("NAN");
        if (m_play.land->ownObstacles() && (std::abs(p.x) > FlatsLand::kSize * 0.5f || std::abs(p.z) > FlatsLand::kSize * 0.5f)) return say("OFF THE MAP");
        const float tall = m.crouched() ? m_play.tuning.move.crouchHeight : m_play.tuning.move.standHeight;
        const bool climbing = m.state() == MoveState::Climb;
        // Through something thin in one step.
        const vec3 way = p - was;
        if (const float length = glm::length(way); length > 0.02f && length < 3.0f) {
            const vec3 middle = was + vec3(0.0f, 0.5f * tall, 0.0f);
            if (const RayHit hit = m_play.physics.raycast(Ray{middle, way / length}, length, kLayerWorld); hit && hit.distance > 0.0f) return say(climbing ? "CLIMBS THROUGH" : "THROUGH A WALL");
        }
        const vec3 half(0.1f, 0.5f * tall - 0.15f, 0.1f);
        const bool in = !climbing && !m_play.physics.overlapBox(p + vec3(0.0f, 0.5f * tall, 0.0f), half, quat(1, 0, 0, 0), kLayerWorld, false).empty();
        m_in = in ? m_in + 1 : 0;
        if (m_in == 12) return say("IN A WALL");
        // Nothing under you any more, or only what lies under a site's own floor.
        if (const RayHit floor = m_play.physics.raycast(Ray{p + vec3(0.0f, 0.4f, 0.0f), {0.0f, -1.0f, 0.0f}}, 80.0f, kLayerWorld); !floor) {
            if (++m_under == 3) return say("NO GROUND");
        } else if (under(p, floor)) {
            if (++m_under == 3) return say("UNDER THE FLOOR");
        } else m_under = 0;
        // Hanging there without falling.
        if (m.state() != MoveState::Air) m_air = 0.0f, m_airY = p.y;
        else if (m_air += kDt; std::abs(p.y - m_airY) > 0.3f) m_air = 0.0f, m_airY = p.y;
        if (m_air > 1.5f) return m_air = -1.0e9f, say("HANGS IN THE AIR");
        return {};
    }

    bool under(const vec3& p, const RayHit& floor) const {
        const auto* flats = dynamic_cast<const FlatsLand*>(m_play.land.get());
        if (!flats || !m_play.world.has<Terrain>(floor.entity)) return false;
        for (const SiteFile& s : flats->files())
            if (s.ownGround && p.x > s.bounds.min.x + 2.9f && p.x < s.bounds.max.x - 2.9f && p.z > s.bounds.min.y + 2.9f && p.z < s.bounds.max.y - 2.9f) return p.y < s.at.y - 1.0f;
        return false;
    }

private:
    std::string say(const char* what) { return m_said.insert(what).second ? what : std::string(); }
    Play& m_play;
    vec3 m_last{0.0f};
    int m_in = 0, m_under = 0;
    float m_air = 0.0f, m_airY = 0.0f;
    std::set<std::string> m_said;
};

// --- Places -----------------------------------------------------------------------------------

// Is there a way from here to where the raid starts? Tries everything there is from every place it gets to.
class Escape {
public:
    Escape(Play& play, Entity body) : m_play(play), m_body(body), m_start(near(play.land->start().position)) {}

    // On the narrowest machine's way, and that hangs together with the start.
    bool home(const vec3& p) const {
        const std::optional<vec3> at = near(p);
        return at && m_start && mesh().isReachable(*m_start, *at);
    }
    bool sky(const vec3& p) const { return !m_play.physics.raycast(Ray{p + vec3(0.0f, 0.5f, 0.0f), {0.0f, 1.0f, 0.0f}}, 60.0f, kLayerWorld); }
    // Out of anything: on the ways, or afloat with the sky over you.
    bool free(const PlayerMotor& m) const { return home(m.feet()) || (m.state() == MoveState::Swim && sky(m.feet())); }
    // True: out. `reached`: how many places it could get to.
    bool out(const vec3& from, float water, int most, int* reached = nullptr) {
        std::vector<vec3> open{from};
        std::set<std::array<int, 3>> seen{cell(from)};
        int tried = 0;
        while (!open.empty() && tried < most) {
            // The one farthest off first; every fourth time the first there was, for the way round.
            const auto pick = tried % 4 == 3 ? open.begin() : std::max_element(open.begin(), open.end(), [&](const vec3& a, const vec3& b) { return glm::length(a - from) < glm::length(b - from); });
            const vec3 at = *pick;
            open.erase(pick);
            ++tried;
            for (int way = 0; way < 12; ++way)
                for (int how = 0; how < 3; ++how) {
                    PlayerMotor m(m_play.physics, at, m_body, m_play.tuning.move);
                    PlayerInput in;
                    in.move = {0, 1};
                    in.yaw = static_cast<float>(way) * math::kTau / 12.0f;
                    in.holdToCrouch = true;
                    in.crouchHeld = how == 1;
                    for (int i = 0; i < 75; ++i) {
                        in.crouchPressed = how == 1 && i == 2;
                        in.jumpPressed = how == 0 && i % 25 == 6;
                        in.jumpHeld = how == 0 && i > 5;
                        in.sprint = how == 2;
                        in.rollPressed = how == 2 && i == 40;
                        if (i > 60) in.move = vec2(0.0f), in.jumpPressed = in.jumpHeld = in.sprint = false;
                        m.step(in, Footing{water, false}, 0.0f, false, kDt);
                    }
                    if (m.state() == MoveState::Air || m.state() == MoveState::Climb) { // still falling: further down it is
                        for (int i = 0; i < 180 && m.state() != MoveState::Ground && m.state() != MoveState::Swim; ++i) m.step({}, Footing{water, false}, 0.0f, false, kDt);
                    }
                    if (free(m)) return true;
                    if (m.state() != MoveState::Air && seen.insert(cell(m.feet())).second) open.push_back(m.feet());
                }
        }
        if (reached) *reached = static_cast<int>(seen.size());
        return false;
    }

private:
    static std::array<int, 3> cell(const vec3& p) { return {static_cast<int>(std::floor(p.x / 0.5f)), static_cast<int>(std::floor(p.y / 0.5f)), static_cast<int>(std::floor(p.z / 0.5f))}; }
    const Navigation& mesh() const {
        const Navigation* small = m_play.game.sim().context().smallNav;
        return small ? *small : m_play.nav;
    }
    std::optional<vec3> near(const vec3& p) const { return mesh().nearestPoint(p, vec3(0.7f, 0.7f, 0.7f)); }
    Play& m_play;
    Entity m_body;
    std::optional<vec3> m_start;
};

struct Start {
    vec3 at;
    u32 seed;
    float water; // over its floor at the start; far below 0: none
};

int places(const Options& o, Play& play) {
    RaidProfile p;
    play.game.begin(p, RaidGame::Kit::Free, 1);
    play.game.skipAhead(600.0f); // the sea is out, for the machines' ways
    play.world.flushDestroyed();
    play.physics.sync();
    const auto* flats = dynamic_cast<const FlatsLand*>(play.land.get());
    const Entity body = play.world.create("Walker");
    Escape escape(play, body);
    Watch watch(play);
    std::vector<Start> starts;
    std::mt19937 rng(o.seed);
    const auto column = [&](float x, float z) {
        const float jitterX = std::uniform_real_distribution<float>(-0.3f, 0.3f)(rng), jitterZ = std::uniform_real_distribution<float>(-0.3f, 0.3f)(rng);
        x += jitterX, z += jitterZ;
        float from = 45.0f;
        for (int level = 0; level < 8; ++level) {
            const RayHit hit = play.physics.raycast(Ray{{x, from, z}, {0, -1, 0}}, from + 20.0f, kLayerWorld);
            if (!hit) break;
            from = hit.point.y - 0.25f;
            if (hit.normal.y < 0.6f || hit.distance <= 0.0f) continue;
            const float tall = play.tuning.move.crouchHeight - 0.05f;
            if (!play.physics.overlapBox(hit.point + vec3(0, 0.08f + 0.5f * tall, 0), {0.22f, 0.5f * tall - 0.05f, 0.22f}, quat(1, 0, 0, 0), kLayerWorld, false).empty()) continue;
            // Not a hollow that nobody gets into: walked to, or under the open sky.
            if (!escape.home(hit.point) && (!escape.sky(hit.point) || watch.under(hit.point, hit))) continue;
            const u32 seed = rng();
            const float waters[] = {-1.0e9f, -1.0e9f, 0.3f, 1.0f, 1.25f, 2.5f, 5.0f};
            const float water = waters[seed % 7];
            starts.push_back({hit.point, seed, water < 0.0f || hit.point.y + water > 7.0f ? -1.0e9f : water});
        }
    };
    if (!o.one.empty()) {
        Start s{};
        std::istringstream in(o.one);
        in >> s.at.x >> s.at.y >> s.at.z >> s.seed >> s.water;
        starts.push_back(s);
    } else if (flats) {
        for (const SiteFile& s : flats->files())
            if (!s.land() && (o.site.empty() || o.site == s.key))
                for (float x = s.bounds.min.x - 2.0f; x < s.bounds.max.x + 2.0f; x += o.grid)
                    for (float z = s.bounds.min.y - 2.0f; z < s.bounds.max.y + 2.0f; z += o.grid) column(x, z);
        if (o.site.empty() || o.site == "flats") {
            for (float x = -448.5f; x < 449.0f; x += o.landGrid)
                for (float z = -448.5f; z < 449.0f; z += o.landGrid)
                    if (play.land->siteAt({x, 0, z}).empty() || play.land->siteAt({x, 0, z}) == "Shore") column(x, z);
            // Where something stands: round every solid thing.
            const SiteFile& land = *flats->site("flats");
            for (const SiteFile::Box& b : land.solids)
                for (float x = b.lo.x - 0.6f; x < b.hi.x + 1.0f; x += std::max(o.grid, 1.0f))
                    for (float z = b.lo.z - 0.6f; z < b.hi.z + 1.0f; z += std::max(o.grid, 1.0f)) column(x, z);
            for (const SiteFile::Turned& t : land.turned) {
                const float r = 0.5f * glm::length(vec2(t.size.x, t.size.z)) + 0.5f;
                for (float a = 0.0f; a < math::kTau; a += math::kTau / 4.0f) column(t.at.x + r * std::sin(a), t.at.z + r * std::cos(a));
                column(t.at.x, t.at.z);
            }
        }
    } else {
        for (float x = -RaidGround::kHalfWidth + 0.5f; x < RaidGround::kHalfWidth; x += o.grid)
            for (float z = RaidGround::kBarrage + 0.5f; z < RaidGround::kShore; z += o.grid) column(x, z);
    }
    std::printf("%zu places to start from\n", starts.size());

    std::map<std::string, int> found;
    std::map<std::string, std::set<std::array<int, 3>>> spots;
    std::vector<vec3> traps;
    long long steps = 0;
    const auto report = [&](const std::string& what, const Start& s, const vec3& at, float when, const std::string& more = {}) {
        ++found[what];
        // One line for each place of about 2 m.
        if (!spots[what].insert({static_cast<int>(std::floor(at.x / 2.0f)), static_cast<int>(std::floor(at.y / 2.0f)), static_cast<int>(std::floor(at.z / 2.0f))}).second) return;
        std::printf("%s at %s after %.2f s%s   --one \"%.9g %.9g %.9g %u %g\"\n", what.c_str(), where(*play.land, at).c_str(), d(when), more.c_str(), d(s.at.x), d(s.at.y), d(s.at.z), s.seed, d(s.water));
        std::fflush(stdout);
    };
    for (size_t n = static_cast<size_t>(o.part); n < starts.size(); n += static_cast<size_t>(o.parts)) {
        const Start& s = starts[n];
        Impatient hands(s.seed);
        PlayerMotor m(play.physics, play.land->start().position, body, play.tuning.move);
        if (play.physics.overlapBox(s.at + vec3(0, 0.95f, 0), {0.3f, 0.8f, 0.3f}, quat(1, 0, 0, 0), kLayerWorld, false).empty()) m.teleport(s.at + vec3(0, 0.05f, 0));
        else { // only room for somebody who crouches
            PlayerInput down;
            for (int i = 0; i < 20; ++i) down.crouchPressed = i == 10, m.step(down, {}, 0.0f, false, kDt);
            m.body().setFeet(s.at + vec3(0, 0.02f, 0));
        }
        m.setLoad(hands.chance(0.3f) ? 25.0f * hands.share() : 0.0f);
        watch.start(m.feet());
        const float moves = hands.chance(0.5f) ? 0.035f : -0.035f; // the tide, m/s
        float t = 0.0f;
        bool wrong = false;
        MoveState was = m.state();
        for (; t < o.seconds; t += kDt, ++steps) {
            const PlayerInput in = hands.next(m);
            const vec3 before = m.feet();
            const float water = s.water < -1000.0f ? -1.0e9f : s.at.y + s.water + moves * t;
            m.step(in, Footing{water, false}, in.aim ? 1.0f : 0.0f, false, kDt);
            const std::string what = watch.step(m);
            if (!o.one.empty() && (m.state() != was || !what.empty()))
                std::printf("  %.2f s %s -> %s at %.2f %.2f %.2f (from %.2f %.2f %.2f) %s\n", d(t), moveStateName(was), moveStateName(m.state()), d(m.feet().x), d(m.feet().y), d(m.feet().z), d(before.x), d(before.y), d(before.z), what.c_str());
            was = m.state();
            if (what.empty()) continue;
            wrong = true;
            report(what, s, m.feet(), t, std::string(", ") + moveStateName(m.state()));
            if (what == "NAN" || what == "OFF THE MAP" || what == "NO GROUND" || what == "UNDER THE FLOOR") break;
        }
        (void)wrong;
        const float water = s.water < -1000.0f ? -1.0e9f : s.at.y + s.water + moves * t;
        // And from where that has led: out again?
        for (int i = 0; i < 120 && m.state() != MoveState::Ground && m.state() != MoveState::Swim; ++i) m.step({}, Footing{water, false}, 0.0f, false, kDt);
        int reached = 0;
        const auto near = [&](const vec3& trap) { return glm::length(trap - m.feet()) < 4.0f; };
        if (std::any_of(traps.begin(), traps.end(), near)) ++found["NO WAY OUT"];
        else if (std::isfinite(m.feet().x) && !escape.free(m) && !escape.out(m.feet(), water, 60, &reached))
            traps.push_back(m.feet()), report("NO WAY OUT", s, m.feet(), t, ", " + std::to_string(reached) + " places reached, " + std::to_string(water - m.feet().y) + " m of water");
        if (n % 5000 < static_cast<size_t>(o.parts)) std::fprintf(stderr, "%zu of %zu\n", n, starts.size());
    }
    std::printf("%lld steps\n", steps);
    for (const auto& [what, count] : found) std::printf("%s: %d times, %zu places\n", what.c_str(), count, spots[what].size());
    return found.empty() ? 0 : 1;
}

// --- Random play in whole raids ---------------------------------------------------------------

struct Finds {
    std::map<std::string, int> counts;
    std::map<std::string, std::set<std::array<int, 3>>> spots;
    void add(const std::string& what, const RaidLand& land, const vec3& at, const std::string& more) {
        ++counts[what];
        if (!spots[what].insert({static_cast<int>(std::floor(at.x / 2.0f)), static_cast<int>(std::floor(at.y / 2.0f)), static_cast<int>(std::floor(at.z / 2.0f))}).second) return;
        std::printf("%s at %s, %s\n", what.c_str(), where(land, at).c_str(), more.c_str());
        std::fflush(stdout);
    }
    int close() const {
        for (const auto& [what, count] : counts) std::printf("%s: %d times, %zu places\n", what.c_str(), count, spots.at(what).size());
        return counts.empty() ? 0 : 1;
    }
};

// A place to stand, near a machine or anywhere in a site.
vec3 somewhere(Play& play, std::mt19937& rng) {
    const auto share = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); };
    const auto* flats = dynamic_cast<const FlatsLand*>(play.land.get());
    for (int tries = 0; tries < 200; ++tries) {
        vec3 at(0.0f);
        const auto& robots = play.game.sim().robots();
        if (share() < 0.6f) {
            const Robot& r = *robots[rng() % robots.size()];
            if (r.kind() == RobotKind::Lark && share() < 0.7f) continue;
            const float a = share() * math::kTau, far = 1.0f + 7.0f * share();
            at = r.position() + vec3(far * std::sin(a), 0.0f, far * std::cos(a));
        } else if (flats) {
            const SiteFile& s = flats->files()[rng() % flats->files().size()];
            at = {math::lerp(s.bounds.min.x, s.bounds.max.x, share()), 0.0f, math::lerp(s.bounds.min.y, s.bounds.max.y, share())};
        } else at = {math::lerp(-44.0f, 44.0f, share()), 0.0f, math::lerp(-412.0f, 26.0f, share())};
        if (flats && (std::abs(at.x) > 448.0f || std::abs(at.z) > 448.0f)) continue;
        // One of the floors there.
        std::vector<vec3> floors;
        float from = 45.0f;
        for (int level = 0; level < 8; ++level) {
            const RayHit hit = play.physics.raycast(Ray{{at.x, from, at.z}, {0, -1, 0}}, from + 20.0f, kLayerWorld);
            if (!hit) break;
            from = hit.point.y - 0.25f;
            if (hit.normal.y > 0.7f && play.physics.overlapBox(hit.point + vec3(0, 0.95f, 0), {0.25f, 0.8f, 0.25f}, quat(1, 0, 0, 0), kLayerWorld | kLayerRobotHull, false).empty()) floors.push_back(hit.point);
        }
        if (!floors.empty()) return floors[rng() % floors.size()];
    }
    return play.land->start().position;
}

int crowd(const Options& o, Play& play, bool stops) {
    Finds finds;
    const Entity walker = play.world.create("Walker");
    Escape escape(play, walker);
    long long steps = 0;
    int resumes = 0;
    std::map<std::string, int> states;
    for (int raid = 0; raid < o.raids; ++raid) {
        const u32 seed = o.seed + static_cast<u32>(raid);
        std::mt19937 rng(seed);
        const auto share = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); };
        RaidProfile p;
        p.home = RaidGame::firstHome(play.data);
        p.ground = play.land->key();
        play.game.begin(p, RaidGame::Kit::Own, seed);
        play.game.skipAhead(share() * 1380.0f);
        const float began = static_cast<float>(play.game.raid()->seconds());
        Sim& sim = play.game.sim();
        Impatient hands(rng());
        Watch watch(play);
        const auto put = [&] {
            const vec3 at = somewhere(play, rng);
            sim.motor().teleport(at + vec3(0, 0.05f, 0));
            watch.start(sim.motor().feet());
        };
        put();
        float since = 0.0f, still = 0.0f, pushed = 0.0f;
        vec3 stood = sim.motor().feet();
        int n = 0;
        for (float t = 0.0f; t < o.seconds && play.game.running(); t += kDt, ++steps, ++n) {
            sim.setHealth(100.0f);
            PlayerInput in = hands.next(sim.motor());
            sim.setLook(in.yaw, (hands.share() - 0.5f) * 0.02f + sim.pitch() * 0.99f);
            in.fireHeld = in.firePressed = hands.chance(0.02f);
            in.reloadPressed = hands.chance(0.003f);
            in.healPressed = hands.chance(0.001f);
            in.selectWeapon = hands.chance(0.002f) ? static_cast<int>(hands.share() * 2.0f) : -1;
            const vec3 before = sim.motor().feet();
            const MoveState was = sim.motor().state();
            play.step(in);
            play.forget();
            if (!play.game.running()) break;
            const vec3 now = sim.motor().feet();
            const auto tell = [&](const std::string& what, const std::string& more = {}) {
                float nearest = 1.0e9f;
                const Robot* by = nullptr;
                for (const auto& r : sim.robots())
                    if (const float far = across(r->position(), now); far < nearest) nearest = far, by = r.get();
                char line[260];
                std::snprintf(line, sizeof line, "seed %u, step %d (%.1f s), %s -> %s, clock %.0f, water %.2f, %s %.1f m off%s%s", seed, n, d(t), moveStateName(was), moveStateName(sim.motor().state()), play.game.raid()->seconds(), d(play.game.water()),
                              by ? robotName(by->kind()) : "nobody", d(nearest), by && by->dead() ? " (dead)" : "", more.c_str());
                finds.add(what, *play.land, now, line);
            };
            if (const std::string what = watch.step(sim.motor()); !what.empty()) {
                tell(what, " from " + where(*play.land, before));
                if (what != "HANGS IN THE AIR" && what != "CLIMBS THROUGH") put();
            }
            // Thrown about: more than anything of your own could do.
            if (glm::length(now - before) > 0.6f && was != MoveState::Air && sim.motor().state() != MoveState::Air) tell("THROWN", ", " + std::to_string(glm::length(now - before)) + " m in a step");
            // Held in one place whatever you do.
            still += kDt;
            if (glm::length(now - stood) > 0.7f) stood = now, still = 0.0f;
            if (still > 9.0f) {
                still = 0.0f;
                if (!escape.free(sim.motor()) && !escape.out(now, play.game.water(), 60)) tell("HELD");
            }
            pushed = 0.0f;
            since += kDt;
            const bool elsewhere = since > 25.0f;
            if (stops && since > 0.5f && hands.chance(0.02f)) {
                // Stopped here, and gone on with.
                const PlayerMotor& m = sim.motor();
                const MoveState state = m.state();
                const vec3 feet = m.feet();
                const bool low = m.crouched();
                const bool reloading = sim.guns().reloading();
                p.raid = play.game.checkpoint();
                std::string error;
                ++resumes;
                ++states[moveStateName(state)];
                if (!play.game.resume(p, &error)) {
                    tell("NOT RESUMED", ", " + error);
                    break;
                }
                if (const Json again = play.game.checkpoint(); again != p.raid) tell("ANOTHER SAVE", ", " + Json::diff(p.raid, again).dump().substr(0, 200));
                const vec3 saved = sim.motor().feet();
                watch.start(saved);
                const std::string how = std::string(", stopped ") + moveStateName(state) + (low ? ", low" : "") + (reloading ? ", reloading" : "");
                if (across(saved, feet) > 6.0f || std::abs(saved.y - feet.y) > 4.0f) tell("PUT FAR AWAY", how + " at " + where(*play.land, feet));
                bool bad = false;
                for (int i = 0; i < 60 && play.game.running(); ++i) {
                    sim.setHealth(100.0f);
                    play.step({});
                    play.forget();
                    if (const std::string what = watch.step(sim.motor()); !what.empty()) tell("RESUMED " + what, how), bad = true;
                }
                const vec3 later = sim.motor().feet();
                if (!bad && state != MoveState::Air && (across(later, saved) > 0.25f || std::abs(later.y - saved.y) > 0.4f)) tell("MOVED BY RESUMING", how + ", from " + where(*play.land, saved) + (low && !sim.motor().crouched() ? ", got up" : ""));
                if (low && state == MoveState::Ground && !sim.motor().crouched()) tell("GOT UP BY RESUMING", how);
                stood = sim.motor().feet();
                watch.start(stood);
                since = 0.0f;
                if (hands.chance(0.5f)) put();
            } else if (elsewhere) {
                since = 0.0f;
                put();
                stood = sim.motor().feet();
            }
        }
        (void)pushed;
        std::printf("raid %d, seed %u: from %.0f s, %d steps\n", raid, seed, d(began), n);
        std::fflush(stdout);
    }
    std::printf("%lld steps, %d stops:", steps, resumes);
    for (const auto& [s, c] : states) std::printf(" %s %d", s.c_str(), c);
    std::printf("\n");
    return finds.close();
}

// --- Things to take ---------------------------------------------------------------------------

// Can what lies there be the target of the use key from some place that you can walk to?
bool inReach(Play& play, const Escape& escape, Loot::Target::Type type, int index, const vec3& at, float water = -1.0e9f) {
    Loot& loot = play.game.loot();
    for (const float far : {1.0f, 1.5f, 0.6f, 1.8f, 0.3f})
        for (int k = 0; k < 16; ++k) {
            const float a = static_cast<float>(k) * math::kTau / 16.0f;
            const vec3 over = at + vec3(far * std::sin(a), 1.2f, far * std::cos(a));
            const RayHit floor = play.physics.raycast(Ray{over, {0, -1, 0}}, 3.5f, kLayerWorld);
            if (!floor || floor.distance <= 0.0f || floor.normal.y < 0.6f) continue;
            const float tall = 1.15f;
            if (!play.physics.overlapBox(floor.point + vec3(0, 0.1f + 0.5f * tall, 0), {0.2f, 0.5f * tall - 0.05f, 0.2f}, quat(1, 0, 0, 0), kLayerWorld, false).empty()) continue;
            if (!escape.home(floor.point)) continue;
            LootInput in;
            in.feet = floor.point;
            in.eye = floor.point + vec3(0, 1.6f, 0) - 0.5f * glm::normalize(vec3(at.x - over.x, 0.001f, at.z - over.z));
            in.forward = glm::normalize(at + vec3(0, 0.1f, 0) - in.eye);
            in.afloat = water > in.feet.y + 1.2f;
            loot.step(in, kDt);
            const Loot::Target t = loot.target();
            loot.events.clear();
            if (t.type == type && t.index == index) return true;
        }
    return false;
}

int things(const Options& o, Play& play) {
    Finds finds;
    const Entity walker = play.world.create("Walker");
    Escape escape(play, walker);
    const auto look = [&](const char* when, u32 seed) {
        const Loot& loot = play.game.loot();
        for (size_t i = 0; i < loot.cases().size(); ++i) {
            const Loot::Case& c = loot.cases()[i];
            if (!inReach(play, escape, Loot::Target::Type::Case, static_cast<int>(i), c.spot.position)) finds.add("CASE OUT OF REACH", *play.land, c.spot.position, c.name + ", " + when + ", seed " + std::to_string(seed));
        }
        for (size_t i = 0; i < loot.ground().size(); ++i) {
            const Loot::Item& it = loot.ground()[i];
            const vec3 at = loot.position(it);
            if (!inReach(play, escape, Loot::Target::Type::Item, static_cast<int>(i), at)) finds.add("THING OUT OF REACH", *play.land, at, it.stack.item + ", " + when + ", seed " + std::to_string(seed) + ", let go at " + where(*play.land, it.from));
        }
    };
    int packs = 0, dropped = 0;
    for (int raid = 0; raid < o.raids; ++raid) {
        const u32 seed = o.seed + static_cast<u32>(raid);
        std::mt19937 rng(seed);
        const auto share = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); };
        RaidProfile p;
        p.home = RaidGame::firstHome(play.data);
        p.ground = play.land->key();
        play.game.begin(p, RaidGame::Kit::Own, seed);
        play.game.skipAhead(600.0f);
        for (int i = 0; i < 240; ++i) play.step({}), play.forget();
        look("as it lies", seed);
        // The pack you lost, wherever you fell.
        for (int i = 0; i < 400; ++i, ++packs) {
            const vec3 fell = dynamic_cast<const FlatsLand*>(play.land.get()) ? vec3(math::lerp(-449.0f, 449.0f, share()), 0.0f, math::lerp(-449.0f, 449.0f, share())) : vec3(math::lerp(-44.0f, 44.0f, share()), 0.0f, math::lerp(-413.0f, 27.0f, share()));
            const vec3 at = play.game.map().wrack(fell, play.rules.times.wrackLine);
            const RayHit floor = play.physics.raycast(Ray{at + vec3(0, 0.5f, 0), {0, -1, 0}}, 3.0f, kLayerWorld);
            if (!floor || std::abs(floor.point.y - at.y) > 0.3f) finds.add("LOST PACK NOT ON THE GROUND", *play.land, at, "fell at " + where(*play.land, fell));
            bool can = false;
            for (int k = 0; k < 16 && !can; ++k)
                for (const float far : {0.0f, 1.0f, 2.2f}) can |= escape.home(at + vec3(far * std::sin(static_cast<float>(k) * 0.3927f), 0.0f, far * std::cos(static_cast<float>(k) * 0.3927f)));
            if (!can) finds.add("LOST PACK OUT OF REACH", *play.land, at, "fell at " + where(*play.land, fell));
        }
        // What you let go of.
        const std::vector<std::string> items{"bandage", "halyard", "bodkin_round", "limpet_charge", "ledger_page", "hatch_key"};
        for (int i = 0; i < 200; ++i, ++dropped) {
            const vec3 at = somewhere(play, rng);
            play.game.sim().motor().teleport(at + vec3(0, 0.05f, 0));
            play.game.sim().setLook(share() * math::kTau - math::kPi, 0.0f);
            play.step({});
            Store& bag = play.game.loot().pack.bag;
            for (Stack& s : bag.slots) s = {};
            Stack one{items[rng() % items.size()], 1};
            if (bag.add(play.data, one) == 0) continue;
            int slot = 0;
            while (bag.slots[static_cast<size_t>(slot)].empty()) ++slot;
            play.game.loot().drop({Where::Pack, slot}, 1, -1);
            const vec3 feet = play.game.sim().motor().feet();
            const bool home = escape.home(feet);
            for (int k = 0; k < 150; ++k) play.game.sim().setHealth(100.0f), play.step({}), play.forget();
            const auto& ground = play.game.loot().ground();
            if (ground.empty()) continue;
            const vec3 lies = play.game.loot().position(ground.back());
            if (lies.y < feet.y - 3.0f && across(lies, feet) < 3.0f && !play.physics.raycast(Ray{lies + vec3(0, 0.3f, 0), {0, -1, 0}}, 5.0f, kLayerWorld)) finds.add("DROPPED THROUGH THE GROUND", *play.land, lies, "from " + where(*play.land, feet));
            if (home && !inReach(play, escape, Loot::Target::Type::Item, static_cast<int>(ground.size()) - 1, lies))
                finds.add("DROPPED OUT OF REACH", *play.land, lies, ground.back().stack.item + " from " + where(*play.land, feet) + ", yaw " + std::to_string(play.game.sim().yaw()) + ", seed " + std::to_string(seed) + " number " + std::to_string(i));
        }
        std::printf("seed %u: %zu cases, %zu things\n", seed, play.game.loot().cases().size(), play.game.loot().ground().size());
    }
    std::printf("%d lost packs, %d things dropped\n", packs, dropped);
    return finds.close();
}

// --- Out by every way -------------------------------------------------------------------------

// Goes somewhere as anybody would: by the way there is at low water, on foot or swimming, and round what is in the way.
class Walker {
public:
    Walker(Play& play, Navigation& ways) : m_play(play), m_ways(ways) {}
    void to(const vec3& p) { m_to = p, m_path.clear(), m_still = 0.0f, m_since = 1.0e9f, m_dodge = 0; }
    PlayerInput next() {
        const PlayerMotor& m = m_play.game.sim().motor();
        const vec3 feet = m.feet();
        const bool swims = m.state() == MoveState::Swim;
        m_since += kDt;
        if (m_path.empty() || m_since > 6.0f) {
            m_since = 0.0f, m_next = 0;
            const auto a = m_ways.nearestPoint(feet, vec3(4.0f, swims ? 14.0f : 2.0f, 4.0f)), b = m_ways.nearestPoint(m_to, vec3(2.5f, 3.0f, 2.5f));
            m_path = a && b ? m_ways.findPath(*a, *b) : std::vector<vec3>{};
            m_path.push_back(m_to);
        }
        while (m_next + 1 < m_path.size() && across(feet, m_path[m_next]) < 0.6f) ++m_next;
        vec3 at = m_path[m_next];
        if (swims && m_dodge % 4 < 2) at = m_to; // over everything that is under water
        m_still += kDt;
        if (glm::length(feet - m_was) > 0.8f) m_was = feet, m_still = 0.0f;
        if (m_still > 1.2f) m_still = 0.0f, ++m_dodge, m_turn = 0.9f, m_since = 1.0e9f;
        PlayerInput in;
        in.move = {0, 1};
        in.yaw = std::atan2(feet.x - at.x, feet.z - at.z);
        if (m_turn > 0.0f) {
            m_turn -= kDt;
            const float off[] = {0.0f, 0.9f, -0.9f, 1.6f, -1.6f, 2.4f};
            in.yaw += off[m_dodge % 6];
            in.jumpHeld = true;
            in.jumpPressed = static_cast<int>(m_turn * 60.0f) % 20 == 0;
        } else in.sprint = across(feet, at) > 3.0f || m_next + 1 < m_path.size();
        if (across(feet, m_to) < 0.4f) in.move = vec2(0.0f), in.jumpHeld = in.sprint = false;
        // Low ceilings.
        in.holdToCrouch = true;
        in.crouchHeld = !swims && m_dodge > 0 && m_dodge % 3 == 2;
        in.crouchPressed = in.crouchHeld && !m_low;
        m_low = in.crouchHeld;
        return in;
    }
    int dodged() const { return m_dodge; }

private:
    Play& m_play;
    Navigation& m_ways;
    vec3 m_to{0.0f}, m_was{0.0f};
    std::vector<vec3> m_path;
    size_t m_next = 0;
    float m_since = 0.0f, m_still = 0.0f, m_turn = 0.0f;
    int m_dodge = 0;
    bool m_low = false;
};

int exits(const Options& o, Play& play) {
    Navigation drove(play.world, play.physics), wide(play.world, play.physics), small(play.world, play.physics); // without the sea in them
    if (!play.land->field().navigate || !play.land->field().navigate(play.world, play.physics, drove, wide, small)) {
        std::fprintf(stderr, "only for the Flats\n");
        return 2;
    }
    Navigation& ways = small;
    const auto* flats = dynamic_cast<const FlatsLand*>(play.land.get());
    std::vector<std::pair<std::string, vec3>> from{{"start", play.land->start().position}};
    for (const SiteFile& s : flats->files())
        if (!s.land() && !s.loot.empty()) from.push_back({s.key, s.loot[s.loot.size() / 2].at.position});
    int runs = 0, failed = 0;
    for (size_t e = 0; e < play.game.map().exits.size(); ++e) {
        const ExitPlace place = play.game.map().exits[e];
        for (const auto& [name, at] : from) {
            if (!o.site.empty() && o.site != name) continue;
            for (int late = 0; late < 3; ++late) { // soon after it opens, in the middle, and shortly before it closes
                if (static_cast<int>(runs) % o.parts != o.part) {
                    ++runs;
                    continue;
                }
                ++runs;
                RaidProfile p;
                p.home = RaidGame::firstHome(play.data);
                p.ground = play.land->key();
                play.game.begin(p, RaidGame::Kit::Own, 5);
                if (place.kind == ExitKind::Hatch) {
                    Stack key{kHatchKey, 1};
                    play.game.loot().pack.bag.add(play.data, key);
                }
                const float way = glm::length(vec2(place.at.x - at.x, place.at.z - at.z));
                const Raid::Window w = play.game.raid()->window(e);
                const double soon = std::max(w.from - static_cast<double>(way) / 4.0, 1.0), last = std::max(w.to - static_cast<double>(way) / 1.6 - 60.0, soon);
                play.game.skipAhead(static_cast<float>(late == 0 ? soon : late == 1 ? 0.5 * (soon + last) : last));
                Sim& sim = play.game.sim();
                const double begins = play.game.raid()->seconds();
                sim.motor().teleport(at + vec3(0.0f, 0.4f, 0.0f)); // on top of the case there
                const auto high = play.physics.raycast(Ray{at + vec3(0, 2.2f, 0), {0, -1, 0}}, 3.0f, kLayerWorld);
                if (high) sim.motor().teleport(high.point + vec3(0, 0.05f, 0));
                if (play.game.water() > sim.motor().feet().y + 1.3f) sim.motor().teleport({at.x, play.game.water() - 1.3f, at.z});
                Walker walker(play, ways);
                walker.to(place.kind == ExitKind::Gate ? place.at : place.at + vec3(1.2f, 0.0f, 0.0f));
                bool called = false;
                double calledAt = 0.0;
                std::string says;
                while (play.game.running()) {
                    sim.setHealth(100.0f);
                    PlayerInput in = walker.next();
                    sim.setLook(in.yaw, 0.0f);
                    RaidUse use;
                    const std::string prompt = play.game.prompt();
                    if (place.kind != ExitKind::Gate && !called && across(sim.motor().feet(), place.at) < 2.4f && play.game.raid()->open(e)) use.pressed = true;
                    play.step(in, use);
                    for (const RaidEvent& ev : play.game.events) {
                        if (!ev.text.empty()) says += (says.empty() ? "" : " / ") + ev.text;
                        if (ev.type == RaidFx::SkipCalled || ev.type == RaidFx::BellRung) called = true, calledAt = play.game.raid()->seconds(), walker.to(place.board);
                        if (ev.type == RaidFx::CarGone || ev.type == RaidFx::BoatGone) called = false, walker.to(place.at + vec3(1.2f, 0.0f, 0.0f));
                    }
                    play.forget();
                    if (play.game.running() && play.game.raid()->seconds() - begins > static_cast<double>(way) * 1.5 + 200.0) break;
                }
                const vec3 end = sim.motor().feet();
                const bool out = !play.game.running() && play.game.raid()->result().how == RaidEnd::Left;
                if (!out) ++failed;
                std::printf("%s %s from %s at %.0f s (open %.0f to %.0f): %s after %.0f s, %d times round something%s%s\n", out ? "ok  " : "FAIL", place.name.c_str(), name.c_str(), begins, w.from, w.to,
                            out ? play.game.raid()->result().exit.c_str() : play.game.running() ? ("still at " + where(*play.land, end)).c_str() : "the sea", play.game.raid()->seconds() - begins, walker.dodged(),
                            called ? (", called at " + std::to_string(static_cast<int>(calledAt))).c_str() : "", says.empty() || out ? "" : (" [" + says + "]").c_str());
                std::fflush(stdout);
            }
        }
    }
    std::printf("%d of %d not out\n", failed, runs);
    return failed ? 1 : 0;
}

// --- Long sessions ----------------------------------------------------------------------------

double megabytes() { // this process, now
    std::ifstream in("/proc/self/statm");
    double all = 0.0, resident = 0.0;
    in >> all >> resident;
    return resident * 4096.0 / 1.0e6;
}

int sessions(const Options& o, Play& play) {
    Finds finds;
    Navigation drove(play.world, play.physics), wide(play.world, play.physics), small(play.world, play.physics);
    const wl::Field field = play.land->field();
    const bool own = field.navigate && field.navigate(play.world, play.physics, drove, wide, small);
    if (!own) small.build(field.nav);
    Marks marks;
    marks.begin(play.world);
    std::map<std::string, int> ends;
    for (int raid = 0; raid < o.raids; ++raid) {
        const u32 seed = o.seed + static_cast<u32>(raid);
        std::mt19937 rng(seed);
        const auto share = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); };
        RaidProfile p;
        p.home = RaidGame::firstHome(play.data);
        p.ground = play.land->key();
        play.game.begin(p, RaidGame::Kit::Own, seed);
        marks.clear();
        Sim& sim = play.game.sim();
        Walker walker(play, small);
        int goal = -1, opened = 0, saves = 0;
        float atGoal = 0.0f, goalFor = 0.0f, worst = 0.0f;
        size_t mostFx = 0, mostBullets = 0;
        struct Seen { vec3 at{0.0f}, stuckAt{0.0f}; float still = 0.0f, wall = 0.0f; };
        std::map<int, Seen> robots;
        const auto choose = [&] {
            const auto& cases = play.game.loot().cases();
            goal = cases.empty() ? -1 : static_cast<int>(rng() % cases.size());
            for (int i = 0; i < 12 && goal >= 0; ++i) { // rather a near one that is shut and dry
                const int other = static_cast<int>(rng() % cases.size());
                const auto cost = [&](int c) {
                    const Loot::Case& k = cases[static_cast<size_t>(c)];
                    return across(k.spot.position, sim.motor().feet()) + (k.sealed ? 0.0f : 600.0f) + (k.spot.position.y < play.game.water() - 0.5f ? 900.0f : 0.0f);
                };
                if (cost(other) < cost(goal)) goal = other;
            }
            if (goal >= 0) walker.to(cases[static_cast<size_t>(goal)].spot.position);
            atGoal = goalFor = 0.0f;
        };
        choose();
        const auto told = [&](const char* when) {
            size_t debris = 0;
            for ([[maybe_unused]] const auto e : play.world.view<Debris>()) ++debris;
            const Marks::Count m = marks.count();
            int broken = 0;
            for (const auto& r : sim.robots()) broken += r->dead();
            std::printf("  %s %5.0f s: %zu entities, %zu bodies, %zu loose pieces, %zu cases, %zu things, %zu bullets, %zu shells, %zu sounds, %zu errands, marks %zu/%zu/%zu/%zu, broken %d, save %zu kB, %.0f MB, worst step %.0f ms\n", when, play.game.raid()->seconds(), play.world.size(), play.physics.bodyCount(),
                        debris, play.game.loot().cases().size(), play.game.loot().ground().size(), mostBullets, sim.shells().size(), sim.hearing().sources().size(), sim.hearing().errands().size(), m.surfaces, m.machines, m.feet, m.tracks, broken,
                        play.game.checkpoint().dump().size() / 1000, megabytes(), d(worst));
        };
        told("starts");
        auto clock = std::chrono::steady_clock::now();
        int n = 0;
        double spent = 0.0;
        for (; play.game.running(); ++n) {
            if (sim.health() < 60.0f) sim.setHealth(100.0f);
            PlayerInput in = walker.next();
            RaidUse use;
            goalFor += kDt;
            const PlayerMotor& body = sim.motor();
            // The nearest machine that is after you and in sight gets shot at.
            const Robot* target = nullptr;
            float nearest = 45.0f;
            if (n % 4 == 0 || true)
                for (const auto& r : sim.robots())
                    if (!r->dead() && r->mood() == Mood::Hostile && glm::length(r->position() - body.feet()) < nearest) target = r.get(), nearest = glm::length(r->position() - body.feet());
            float yaw = in.yaw, pitch = 0.0f;
            const bool fights = target && (n / 600) % 3 != 2;
            if (fights) {
                const vec3 to = target->position() + vec3(0, target->kind() == RobotKind::Lark ? 0.0f : 0.8f, 0) - (body.feet() + vec3(0, 1.5f, 0));
                yaw = std::atan2(-to.x, -to.z);
                pitch = std::atan2(to.y, glm::length(vec2(to.x, to.z)));
                in.move = {(n / 90) % 2 ? 0.8f : -0.8f, 0.3f};
                in.aim = true;
                in.sprint = false;
                in.fireHeld = in.firePressed = n % 12 < 6;
                if (n % 700 == 0) in.selectWeapon = (n / 700) % 2;
                sim.gadgetInput.held = n % 900 < 25;
                if (n % 900 == 0) sim.gadgetInput.select = (n / 900) % 3;
            } else if (goal >= 0) {
                const Loot::Case& c = play.game.loot().cases()[static_cast<size_t>(goal)];
                if (play.game.loot().nearCase(goal)) {
                    in.move = vec2(0.0f), in.jumpHeld = in.jumpPressed = in.sprint = false;
                    const vec3 to = c.spot.position + vec3(0, 0.4f, 0) - (body.feet() + vec3(0, 1.5f, 0));
                    yaw = std::atan2(-to.x, -to.z);
                    pitch = std::atan2(to.y, glm::length(vec2(to.x, to.z)));
                    use.pressed = c.sealed && n % 90 == 0;
                    use.looking = c.sealed ? -1 : goal;
                    atGoal += kDt;
                    if (!c.sealed && !play.game.loot().searching(c)) {
                        ++opened;
                        for (int k = 0; k < static_cast<int>(c.holds.slots.size()); ++k) play.game.loot().moveAny({Where::Case, k}, Where::Pack, 999, goal);
                        while (play.game.loot().pack.bag.weight(play.data) > 25.0f || play.game.loot().pack.bag.slots.size() < 4) { // and throws out what is too much
                            size_t k = rng() % play.game.loot().pack.bag.slots.size();
                            if (!play.game.loot().pack.bag.slots[k].empty()) play.game.loot().drop({Where::Pack, static_cast<int>(k)}, 999, goal);
                        }
                        // Rounds never run out.
                        for (const char* r : {"halyard_round", "scupper_round", "bandage", "decoy_bell", "fog_pot", "limpet_charge"})
                            if (play.game.loot().pack.count(r) < 20) play.game.loot().pack.bag.add(play.data, r, 60);
                        choose();
                    }
                }
                if (atGoal > 15.0f || goalFor > 150.0f) choose();
            }
            sim.setLook(yaw, pitch);
            const auto before = std::chrono::steady_clock::now();
            play.step(in, use);
            const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - before).count();
            spent += static_cast<double>(ms);
            worst = std::max(worst, ms);
            mostFx = std::max(mostFx, sim.fx.size());
            mostBullets = std::max(mostBullets, sim.bullets().size());
            for (const FxEvent& e : sim.fx)
                if (e.type == Fx::WallHit) marks.bullet(e.position, e.normal, Ground::Concrete, 0.05f);
            marks.follow(sim, play.game.water(), kDt);
            marks.feet(sim, nullptr, play.game.water());
            marks.update(kDt);
            play.forget();
            if (n % 30 == 0)
                for (const auto& r : sim.robots()) {
                    Seen& s = robots[r->id()];
                    const vec3 at = r->position();
                    char line[200];
                    std::snprintf(line, sizeof line, "%s %d (%s), %s, %s, seed %u, clock %.0f, water %.2f", robotName(r->kind()), r->id(), field.posts[static_cast<size_t>(r->id() - 1)].id.c_str(), r->dead() ? "dead" : moodName(r->mood()), retreatName(r->tideState()), seed, play.game.raid()->seconds(), d(play.game.water()));
                    if (!std::isfinite(at.x + at.y + at.z + r->yaw())) finds.add("ROBOT NAN", *play.land, vec3(0.0f), line);
                    if (play.land->ownObstacles() && (std::abs(at.x) > 451.0f || std::abs(at.z) > 451.0f)) finds.add("ROBOT OFF THE MAP", *play.land, at, line);
                    if (r->kind() == RobotKind::Lark || r->kind() == RobotKind::Gantry) {
                        s.at = at;
                        continue;
                    }
                    const RayHit floor = play.physics.raycast(Ray{at + vec3(0, 0.9f, 0), {0, -1, 0}}, 60.0f, kLayerWorld);
                    if (!floor || floor.distance < 0.4f) finds.add("ROBOT UNDER THE GROUND", *play.land, at, line);
                    else if (floor.distance > 1.9f && !r->dead()) finds.add("ROBOT IN THE AIR", *play.land, at, std::string(line) + ", " + std::to_string(floor.distance - 0.9f) + " m up");
                    if (!r->dead() && play.physics.overlapBox(at + vec3(0, 0.9f, 0), vec3(0.12f), quat(1, 0, 0, 0), kLayerWorld, false).size() > 0) finds.add("ROBOT IN A WALL", *play.land, at, line);
                    // It wants to get somewhere and does not.
                    const float speed = across(at, s.at) * 2.0f;
                    s.at = at;
                    if (across(at, s.stuckAt) > 0.8f) s.stuckAt = at, s.still = 0.0f;
                    else s.still += 0.5f;
                    const bool wants = !r->dead() && (r->tideState() == TideRetreat::State::Leaving || r->mood() == Mood::Curious);
                    if (wants && s.still > 25.0f && speed < 0.1f) finds.add("ROBOT STUCK", *play.land, at, line), s.still = 0.0f;
                }
            if (n % (60 * 60 * 5) == 0 && n > 0) {
                const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - clock).count();
                (void)took;
                told("      ");
                std::printf("         %.3f ms a step on average, %d cases opened, %zu events in the fullest step\n", spent / static_cast<double>(60 * 60 * 5), opened, mostFx);
                std::fflush(stdout);
                spent = 0.0, worst = 0.0f, mostFx = mostBullets = 0;
            }
            if (n % (60 * 97) == 60 * 96) { // the game's own save, and now and then gone on with
                p.raid = play.game.checkpoint();
                std::string error;
                if (++saves % 5 == 0 && !play.game.resume(p, &error)) {
                    finds.add("NOT RESUMED", *play.land, sim.motor().feet(), error + ", seed " + std::to_string(seed));
                    break;
                }
            }
        }
        const std::string how = play.game.raid() && play.game.raid()->ended() ? (play.game.raid()->result().how == RaidEnd::Left ? "left by " + play.game.raid()->result().exit : play.game.raid()->result().how == RaidEnd::Down ? "down" : "the sea") : "broken off";
        ++ends[how];
        std::printf("raid %d, seed %u: %s after %d steps, %d cases\n", raid, seed, how.c_str(), n, opened);
        if (play.game.raid() && play.game.raid()->ended()) p.finish(play.game.raid()->result());
        std::fflush(stdout);
    }
    std::printf("after all: %zu entities, %zu bodies, %.0f MB\n", play.world.size(), play.physics.bodyCount(), megabytes());
    return finds.close();
}
} // namespace

int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string("0"); };
        if (a == "--grid") o.grid = std::stof(value());
        else if (a == "--land-grid") o.landGrid = std::stof(value());
        else if (a == "--seconds") o.seconds = std::stof(value());
        else if (a == "--site") o.site = value();
        else if (a == "--one") o.one = value();
        else if (a == "--data") o.data = value();
        else if (a == "--raids") o.raids = std::stoi(value());
        else if (a == "--seed") o.seed = static_cast<unsigned>(std::stoul(value()));
        else if (a == "--part") std::sscanf(value().c_str(), "%d/%d", &o.part, &o.parts);
        else if (a == "--grey") o.grey = true;
        else if (a == "--verbose") o.verbose = true;
        else o.what = a;
    }
    assets::setRoot(o.data + "/../");
    const LootData data = shipped(o.data);
    const LandRef land = o.grey ? greyLand() : LandRef(FlatsLand::load());
    if (o.what == "places") {
        Play play(land, data);
        return places(o, play);
    }
    if (o.what == "crowd" || o.what == "resume") {
        Play play(land, data);
        return crowd(o, play, o.what == "resume");
    }
    if (o.what == "things") {
        Play play(land, data);
        return things(o, play);
    }
    if (o.what == "exits") {
        Play play(land, data);
        return exits(o, play);
    }
    if (o.what == "long") {
        Play play(land, data);
        return sessions(o, play);
    }
    std::fprintf(stderr, "places, crowd, resume or long\n");
    return 2;
}
