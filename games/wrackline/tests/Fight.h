#pragma once
// The yard with robots in it, for tests: a player that stands wherever a test says, and a list
// of everything the robots did.
#include "YardWorld.h"
#include <algorithm>

namespace wl {

inline float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

// The yard with robots in it and a player that stands wherever a test says.
struct Fight : YardWorld {
    RobotContext ctx;
    std::mt19937 rng{7};
    std::vector<FxEvent> fx;
    std::vector<std::unique_ptr<Robot>> robots;
    std::deque<PlayerView> past;
    PlayerView me;
    struct Shot { float time; vec3 from, direction; float damage, height = 0.0f; };
    std::vector<Shot> shots, pulses, rails, lobs; // lobs: `from` is where it lands
    std::unique_ptr<Navigation> wide; // only for tests that need the Bulwark's ways
    // pulses: `height` is what they fly at
    std::vector<std::pair<float, Fx>> log;
    float time = 0.0f, hurt = 0.0f;

    Fight() : YardWorld(true) {
        ctx.world = &world;
        ctx.physics = &physics;
        ctx.nav = &nav;
        ctx.art = &art;
        ctx.tuning = &tuning;
        ctx.fx = &fx;
        ctx.rng = &rng;
        ctx.shoot = [this](const vec3& from, const vec3& d, float damage) { shots.push_back({time, from, d, damage}); };
        ctx.pulse = [this](const vec3& from, const vec3& d, float damage, float height) { pulses.push_back({time, from, d, damage, height}); };
        ctx.rail = [this](const vec3& from, const vec3& d, float damage, float) { rails.push_back({time, from, d, damage}); };
        ctx.lob = [this](const vec3&, const vec3& to, float flight, float damage, float) { lobs.push_back({time, to, vec3(0, -1, 0), damage, flight}); };
        ctx.drop = ctx.lob;
        ctx.hurtPlayer = [this](float damage, const vec3&) { hurt += damage; };
        me.feet = {0, 0, 38}; // far away, behind walls
    }
    void widen() {
        wide = std::make_unique<Navigation>(world, physics);
        REQUIRE(wide->build(yard.wideNavigation()));
        ctx.wideNav = wide.get();
    }
    Robot& add(RobotKind kind, const vec3& at, float yaw, const Zone& home, std::vector<vec3> route = {}) {
        robots.push_back(std::make_unique<Robot>(ctx, static_cast<int>(robots.size()) + 1, kind, at, yaw, home, std::move(route)));
        return *robots.back();
    }
    void step() {
        past.push_back(me);
        if (past.size() > 16) past.pop_front();
        ctx.player = me;
        ctx.playerThen = past.front();
        ctx.time = time;
        for (auto& r : robots) r->step(ctx, kDt);
        ctx.noises.clear();
        for (const FxEvent& e : fx) log.push_back({time, e.type});
        fx.clear();
        nav.step(kDt);
        physics.step(kDt);
        me.feet += me.velocity * kDt;
        time += kDt;
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) step();
    }
    // Seconds until something is true, or -1.
    float until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return t;
            step();
        }
        return -1.0f;
    }
    int count(Fx what) const {
        return static_cast<int>(std::count_if(log.begin(), log.end(), [&](const auto& e) { return e.second == what; }));
    }
    int debris() {
        int n = 0;
        for ([[maybe_unused]] auto e : world.registry().view<Debris>()) ++n;
        return n;
    }
    int part(const Robot& r, const char* name) const {
        for (size_t i = 0; i < r.body().parts.size(); ++i)
            if (r.body().parts[i].name == name) return static_cast<int>(i);
        FAIL("no part " << name);
        return -1;
    }
    HitResult hit(Robot& r, const char* name, float damage, float plateShare = 1.0f) {
        return r.hit(ctx, kNullEntity, part(r, name), damage, plateShare, r.position() + vec3(0, 1.2f, 0), {1, 0, 0});
    }
};
// An empty stretch of the range, for clean lines of sight.
inline const Zone kOpen{{-50, -39}, {30, -31}};
inline const float kEast = -0.5f * math::kPi;

} // namespace wl
