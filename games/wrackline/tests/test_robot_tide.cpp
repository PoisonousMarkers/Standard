// Robots on a coast: they stand, shoot and fall on ground that slopes and is not at 0, leave before
// the tide, wait where it is dry and come back.
#include "Fight.h"
#include "Locker.h"
#include "Rockets.h"
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
using State = TideRetreat::State;

// From +8 m down to -8 m: level pieces with slopes of 17 and 20 degrees in between.
constexpr vec2 kWayDown[] = {{45, 8}, {20, 8}, {0, 2}, {-20, 2}, {-47.5f, -8}, {-80, -8}}; // z, height
constexpr float kWide = 35.0f;
const Zone kAll{{-kWide, -80}, {kWide, 45}}, kLow{{-kWide, -80}, {kWide, -47}};
float height(const vec3& p) {
    for (size_t i = 1; i < std::size(kWayDown); ++i)
        if (p.z >= kWayDown[i].x) return math::lerp(kWayDown[i].y, kWayDown[i - 1].y, math::saturate((p.z - kWayDown[i].x) / (kWayDown[i - 1].x - kWayDown[i].x)));
    return -8.0f;
}
vec3 on(float x, float z) { return {x, height({x, 0, z}), z}; }

struct Coast {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics}, wide{world, physics};
    Art art;
    Tuning tuning;
    Rockets rockets;
    TideClock clock;
    RobotContext ctx;
    std::mt19937 rng{7};
    std::vector<FxEvent> fx, seen;
    std::vector<std::unique_ptr<Robot>> robots;
    std::deque<PlayerView> past;
    PlayerView me;
    struct Shot { float time; vec3 from, way; float height; };
    std::vector<Shot> shots, pulses, rails, lobs;
    float time = 0.0f;

    Coast() {
        for (size_t i = 1; i < std::size(kWayDown); ++i) slab(kWayDown[i - 1], kWayDown[i]);
        physics.sync();
        NavMeshSettings s = Yard::navigation();
        s.bandHeight = 1.0f;
        s.bounds.min = {-kWide - 1, -10, -81};
        s.bounds.max = {kWide + 1, 12, 46};
        REQUIRE(nav.build(s));
        s.agentRadius = 1.5f, s.agentHeight = 2.7f, s.maxClimb = 0.5f; // as in Yard::wideNavigation
        REQUIRE(wide.build(s));
        ctx.world = &world, ctx.physics = &physics, ctx.nav = &nav, ctx.wideNav = &wide;
        ctx.art = &art, ctx.tuning = &tuning, ctx.fx = &fx, ctx.rng = &rng, ctx.rockets = &rockets;
        ctx.ground = [](const vec3& p) { return height(p); };
        ctx.tide = &clock;
        ctx.shoot = [this](const vec3& from, const vec3& d, float) { shots.push_back({time, from, d, 0}); };
        ctx.pulse = [this](const vec3& from, const vec3& d, float, float h) { pulses.push_back({time, from, d, h}); };
        ctx.rail = [this](const vec3& from, const vec3& d, float, float) { rails.push_back({time, from, d, 0}); };
        ctx.lob = [this](const vec3&, const vec3& to, float, float, float) { lobs.push_back({time, to, vec3(0, -1, 0), 0}); };
        ctx.hurtPlayer = [](float, const vec3&) {};
        me.feet = {500, 0, 500};
        low();
    }
    void slab(const vec2& a, const vec2& b) {
        const float run = a.x - b.x, rise = a.y - b.y, length = std::sqrt(run * run + rise * rise);
        const quat turn = glm::angleAxis(-std::atan2(rise, run), vec3(1, 0, 0));
        Transform t;
        t.rotation = turn;
        t.position = vec3(0.0f, 0.5f * (a.y + b.y), 0.5f * (a.x + b.x)) - turn * vec3(0.0f, 0.5f, 0.0f);
        const Entity e = world.create(t);
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box({kWide, 0.5f, 0.5f * length}));
    }
    void low() { clock.set(8.0 * 60.0); } // the water is out
    // Seconds before the flood is this high; and the same height on its way out.
    void before(float ground, double seconds) { clock.set(clock.chart().dry(ground)->to - seconds); }
    void ebb() {
        double t = 0.0;
        const float now = clock.water();
        while (clock.chart().height(t) > now && t < 240.0) t += 0.1;
        clock.set(t);
    }
    Robot& add(RobotKind kind, const vec3& at, float yaw, const Zone& home, std::vector<vec3> route = {}) {
        robots.push_back(std::make_unique<Robot>(ctx, static_cast<int>(robots.size()) + 1, kind, at, yaw, home, std::move(route)));
        return *robots.back();
    }
    Robot& it() { return *robots[0]; }
    void step() {
        clock.step(kDt);
        nav.setFloodLevel(floodLevelFor(clock.water(), kDroverHull));
        wide.setFloodLevel(floodLevelFor(clock.water(), kBulwarkHull));
        past.push_back(me);
        if (past.size() > 16) past.pop_front();
        ctx.player = me;
        ctx.playerThen = past.front();
        ctx.time = time;
        for (auto& r : robots) r->step(ctx, kDt);
        rockets.step(ctx, kDt);
        ctx.noises.clear();
        seen.insert(seen.end(), fx.begin(), fx.end());
        fx.clear();
        nav.step(kDt), wide.step(kDt);
        physics.step(kDt);
        world.flushDestroyed();
        time += kDt;
    }
    void run(float seconds, const std::function<void()>& each = {}) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) {
            step();
            if (each) each();
        }
    }
    float until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return t;
            step();
        }
        return -1.0f;
    }
    float deep(const Robot& r) const { return clock.water() - r.position().y; }
    int count(Fx what) const {
        return static_cast<int>(std::count_if(seen.begin(), seen.end(), [&](const FxEvent& e) { return e.type == what; }));
    }
    HitResult hit(Robot& r, int part, float damage) { return r.hit(ctx, kNullEntity, part, damage, 1.0f, r.position() + vec3(0, 0.6f, 0), {1, 0, 0}); }
    void kill(Robot& r) {
        for (int i = 0; i < 400 && !r.dead(); ++i) hit(r, 0, 1000.0f);
        REQUIRE(r.dead());
    }
};
struct Wheels { RobotKind kind; float hull; };
constexpr Wheels kWheels[] = {{RobotKind::Drover, kDroverHull}, {RobotKind::Picker, kPickerHull}, {RobotKind::Bulwark, kBulwarkHull}, {RobotKind::Locker, Locker::kHull}};
std::vector<vec3> lowRound() { return {on(-12, -58), on(12, -58), on(12, -70), on(-12, -70)}; }
std::string named(RobotKind k) { return robotName(k); }
} // namespace

// --- The tide -------------------------------------------------------------------------------

TEST_CASE("robots and the tide: each leaves in time, waits where it is dry and comes back") {
    for (const Wheels& w : kWheels) {
        CAPTURE(named(w.kind));
        Coast c;
        Robot& r = c.add(w.kind, on(-12, -58), 0.0f, kLow, lowRound());
        c.before(-8.0f + w.hull, 12.0);
        c.run(10.0f);
        CHECK(r.tideState() == State::Working);
        CHECK(flat(r.position(), on(-12, -58)) > 3.0f); // on its round
        REQUIRE(c.until([&] { return r.tideState() == State::Leaving; }, 5.0f) >= 0.0f);
        CHECK(c.deep(r) == doctest::Approx(w.hull).epsilon(0.1));
        float deepest = 0.0f;
        const float took = c.until([&] { deepest = std::max(deepest, c.deep(r)); return r.tideState() == State::Waiting; }, 60.0f);
        MESSAGE(named(w.kind) << " takes " << took << " s, hull at most " << deepest - w.hull << " m under");
        CHECK(took > 0.0f);
        CHECK(deepest < w.hull + 0.5f);
        CHECK(c.deep(r) < w.hull);
        CHECK(height(r.position()) == doctest::Approx(r.position().y).epsilon(0.05));
        const vec3 stood = r.position();
        c.run(60.0f, [&] { deepest = std::max(c.deep(r), 0.0f); });
        CHECK(deepest < w.hull);
        CHECK(flat(stood, r.position()) < 2.0f);
        c.ebb();
        REQUIRE(c.until([&] { return r.tideState() == State::Working; }, 240.0f) >= 0.0f);
        CHECK(c.until([&] { return flat(r.position(), on(12, -58)) < 3.0f || flat(r.position(), on(-12, -70)) < 3.0f; }, 90.0f) >= 0.0f);
        CHECK(r.position().y == doctest::Approx(-8.0f).epsilon(0.02));
        CHECK(c.ctx.taken.size() == 1);
    }
}

TEST_CASE("robots and the tide: they leave a fight for it") {
    for (const Wheels& w : kWheels) {
        CAPTURE(named(w.kind));
        Coast c;
        Robot& r = c.add(w.kind, on(0, -60), kEast, kLow, lowRound());
        c.me.feet = on(22, -60);
        REQUIRE(c.until([&] { return r.mood() == Mood::Hostile; }, 15.0f) >= 0.0f);
        c.run(4.0f);
        c.before(-8.0f + w.hull, 3.0);
        REQUIRE(c.until([&] { return r.tideState() == State::Leaving; }, 6.0f) >= 0.0f);
        const vec3 goal = r.tide().goal();
        float last = flat(r.position(), goal), back = 0.0f;
        bool rams = false;
        REQUIRE(c.until([&] {
            const float left = flat(r.position(), r.tide().goal());
            back = std::max(back, left - last), last = std::min(last, left);
            rams = rams || r.rushes() || r.leaving();
            return r.tideState() == State::Waiting;
        }, 60.0f) >= 0.0f);
        CHECK(back < 3.0f); // straight there but for turning round
        CHECK_FALSE(rams);
        CHECK(c.deep(r) < w.hull);
        // You come after it: it fights from there, and stays out of the water.
        const vec3 you = r.position() + (w.kind == RobotKind::Picker ? 7.0f : 14.0f) * r.facing(); // a Picker has to be near
        c.me.feet = on(you.x, you.z);
        c.shots.clear(), c.pulses.clear(), c.rails.clear(), c.lobs.clear();
        const size_t bursts = static_cast<size_t>(c.count(Fx::Rocket));
        float deepest = -100.0f, furthest = 0.0f;
        c.run(25.0f, [&] { deepest = std::max(deepest, c.deep(r)), furthest = std::max(furthest, flat(r.position(), r.tide().goal())); });
        CHECK(c.shots.size() + c.pulses.size() + c.rails.size() + c.lobs.size() + static_cast<size_t>(c.count(Fx::Rocket)) - bursts > 0);
        CHECK(deepest < w.hull);
        CHECK(furthest < 12.0f);
    }
}

TEST_CASE("robots and the tide: several on one hill keep apart") {
    Coast c;
    const RobotKind kinds[] = {RobotKind::Drover, RobotKind::Picker, RobotKind::Bulwark, RobotKind::Locker, RobotKind::Drover, RobotKind::Picker};
    int i = 0;
    for (const RobotKind k : kinds) {
        const float x = -20.0f + 8.0f * static_cast<float>(i++);
        c.add(k, on(x, -60), 0.0f, kLow, {on(x, -60), on(x, -56)});
    }
    c.before(-8.0f, 3.0);
    const auto all = [&](State s) { return std::all_of(c.robots.begin(), c.robots.end(), [&](const auto& r) { return r->tideState() == s; }); };
    REQUIRE(c.until([&] { return all(State::Waiting); }, 120.0f) >= 0.0f);
    c.run(20.0f);
    for (size_t a = 0; a < c.robots.size(); ++a)
        for (size_t b = 0; b < a; ++b) {
            CAPTURE(named(kinds[a]) + " and " + named(kinds[b]));
            CHECK(flat(c.robots[a]->tide().goal(), c.robots[b]->tide().goal()) >= 4.0f);
            CHECK(flat(c.robots[a]->position(), c.robots[b]->position()) > 2.0f);
        }
    CHECK(c.ctx.taken.size() == 6);
    // One that is gone needs no place.
    c.kill(*c.robots[2]);
    CHECK(c.ctx.taken.size() == 5);
    c.robots[0]->remove(c.ctx);
    CHECK(c.ctx.taken.size() == 4);
}

TEST_CASE("robots and the tide: cut off, one stands still and still fights") {
    for (const Wheels& w : kWheels) {
        CAPTURE(named(w.kind));
        Coast c;
        Robot& r = c.add(w.kind, on(0, -62), kEast, kLow, lowRound());
        c.me.feet = on(w.kind == RobotKind::Picker ? 5.0f : 17.0f, -62); // a Picker has to be near
        c.run(0.2f);
        c.before(4.0f, 0.0); // all at once
        c.run(1.0f);
        CHECK(r.tideState() == State::Stranded);
        c.run(1.0f);
        const vec3 at = r.position();
        c.run(20.0f);
        CHECK(r.mood() == Mood::Hostile);
        CHECK(flat(r.position(), at) < 0.3f);
        CHECK(c.shots.size() + c.pulses.size() + c.rails.size() + c.lobs.size() + static_cast<size_t>(c.count(Fx::Rocket)) > 0);
        // And once it can, it goes on.
        c.low();
        CHECK(c.until([&] { return r.tideState() == State::Working; }, 5.0f) >= 0.0f);
    }
}

TEST_CASE("robots and the tide: no way leads into the water in a fight") {
    // Their home reaches down the slope into the sea; you stand at the water's edge.
    for (const Wheels& w : kWheels) {
        CAPTURE(named(w.kind));
        Coast c;
        Robot& r = c.add(w.kind, on(0, -6), 0.0f, kAll, {on(0, -6), on(-10, -16), on(0, -40), on(10, -16)});
        const float level = -1.0f;
        c.clock.set(c.clock.chart().dry(level)->from); // on its way out, slowly enough to hold it there
        float deepest = -100.0f;
        const auto look = [&] { c.clock.set(c.clock.chart().dry(level)->from), deepest = std::max(deepest, c.deep(r)); };
        c.run(40.0f, look); // on its round, with one stop under water
        CHECK(deepest < w.hull);
        for (const vec3& you : {on(0, -27), on(14, -29), on(-14, -24), on(0, -36)}) {
            c.me.feet = you;
            c.run(15.0f, look);
        }
        CHECK(r.tideState() == State::Working);
        CHECK(deepest < w.hull);
    }
}

TEST_CASE("robots and the tide: a raid that starts with their posts under water") {
    Coast c;
    for (int i = 0; i < 4; ++i) c.add(kWheels[i].kind, on(-15.0f + 10.0f * static_cast<float>(i), -60), 0.0f, kLow, lowRound());
    c.clock.set(0.0); // the water is at +2
    for (auto& r : c.robots) r->startWithTide(c.ctx);
    c.run(1.0f);
    for (auto& r : c.robots) {
        CAPTURE(named(r->kind()));
        CHECK(r->tideState() == State::Waiting);
        CHECK(c.deep(*r) < r->tide().numbers().hull);
        CHECK(r->position().y == doctest::Approx(height(r->position())).epsilon(0.05));
        for (auto& s : c.robots)
            if (s != r) CHECK(flat(s->position(), r->position()) >= 4.0f);
    }
    REQUIRE(c.until([&] { return std::all_of(c.robots.begin(), c.robots.end(), [](const auto& r) { return r->tideState() == State::Working; }); }, 240.0f) >= 0.0f);
    c.run(60.0f);
    for (auto& r : c.robots) CHECK(r->position().y == doctest::Approx(-8.0f).epsilon(0.05));
    // Dry posts: nothing happens.
    const vec3 at = c.robots[0]->position();
    c.robots[0]->startWithTide(c.ctx);
    CHECK(c.robots[0]->position() == at);
}

TEST_CASE("robots and the tide: how early they leave is a number to try") {
    Coast c;
    Robot& r = c.add(RobotKind::Bulwark, on(-12, -58), 0.0f, kLow, lowRound());
    c.before(-8.0f + kBulwarkHull, 40.0);
    c.run(5.0f);
    CHECK(r.tideState() == State::Working);
    c.tuning.robots.leavesEarly = 30.0f; // turned while it runs
    const float when = c.until([&] { return r.tideState() == State::Leaving; }, 40.0f);
    CHECK(when == doctest::Approx(5.0f).epsilon(0.1));
}

TEST_CASE("robots and the tide: a sea that stays far away changes nothing") {
    for (const Wheels& w : kWheels) {
        CAPTURE(named(w.kind));
        std::array<vec3, 2> ends;
        for (const bool sea : {false, true}) {
            Coast c;
            if (!sea) c.ctx.tide = nullptr;
            Robot& r = c.add(w.kind, on(0, -10), 0.0f, {{-30, -19}, {30, 2}}, {on(0, -10), on(-12, -15), on(12, -5)});
            c.run(6.0f);
            c.me.feet = on(14, -14);
            c.run(20.0f);
            ends[sea] = r.position();
            CHECK(r.tideState() == State::Working);
        }
        CHECK(ends[0] == ends[1]);
    }
}

TEST_CASE("robots and the tide: saved on the way out, while waiting and while stranded") {
    for (const Wheels& w : kWheels) {
        CAPTURE(named(w.kind));
        Coast one, two;
        Robot& r = one.add(w.kind, on(-12, -58), 0.0f, kLow, lowRound());
        two.add(w.kind, on(-12, -58), 0.0f, kLow, lowRound());
        const auto alike = [&](State state, float seconds) {
            CAPTURE(std::string(retreatName(state)));
            const Json j = Json::parse(r.save().dump());
            two.robots.back()->remove(two.ctx);
            two.robots.clear();
            two.world.flushDestroyed();
            two.add(w.kind, on(-12, -58), 0.0f, kLow, lowRound());
            two.clock = one.clock, two.time = one.time;
            REQUIRE(two.it().load(two.ctx, j));
            two.rng = one.rng;
            CHECK(two.it().save() == j);
            CHECK(two.it().tideState() == state);
            CHECK(r.tideState() == state);
            for (float t = 0.0f; t < seconds; t += kDt) one.step(), two.step();
            CHECK(two.it().save() == r.save());
        };
        one.before(-8.0f + w.hull, 2.0);
        REQUIRE(one.until([&] { return r.tideState() == State::Leaving; }, 4.0f) >= 0.0f);
        one.run(2.0f);
        alike(State::Leaving, 3.0f);
        REQUIRE(one.until([&] { return r.tideState() == State::Waiting; }, 60.0f) >= 0.0f);
        one.run(1.0f);
        alike(State::Waiting, 5.0f);
        one.before(6.5f, 0.0);
        one.run(1.0f);
        alike(State::Stranded, 5.0f);
    }
}

// --- On a slope -----------------------------------------------------------------------------

TEST_CASE("robots on a slope: every wheel on the ground, the hull square to it") {
    for (const Wheels& w : kWheels) {
        for (const float z : {10.0f, -33.0f, -64.0f}) { // 17 degrees, 20 degrees, level at -8 m
            CAPTURE(named(w.kind));
            CAPTURE(z);
            Coast c;
            c.ctx.tide = nullptr;
            const Zone home{{-15, z - 6}, {15, z + 6}};
            Robot& r = c.add(w.kind, on(0, z), 0.4f, home, {on(0, z), on(-10, z - 4), on(10, z + 4), on(10, z - 4), on(-10, z + 4)});
            float off = 0.0f, hub = 0.0f, tilt = 0.0f, went = 0.0f;
            const vec3 up = glm::normalize(vec3(0.0f, 1.0f, -(height({0, 0, z + 1}) - height({0, 0, z - 1})) * 0.5f));
            int n = 0;
            vec3 before = r.position();
            c.run(30.0f, [&] {
                went += flat(before, r.position()), before = r.position();
                if (++n < 60) return;
                off = std::max(off, std::abs(r.position().y - height(r.position())));
                for (const Chassis::Leg& l : r.chassis()->legs()) {
                    const vec3 at = vec3(c.world.worldMatrix(l.hub)[3]);
                    hub = std::max(hub, std::abs(glm::dot(at - on(at.x, at.z), up) - r.chassis()->radius()));
                }
                const vec3 hull = glm::normalize(vec3(c.world.worldMatrix(r.chassis()->hull())[1]));
                tilt = std::max(tilt, math::degrees(std::acos(math::clamp(glm::dot(hull, up), -1.0f, 1.0f))));
            });
            CHECK(went > 15.0f);
            CHECK(off < 0.06f);
            CHECK(hub < 0.09f);
            CHECK(tilt < 9.0f);
        }
    }
}

TEST_CASE("robots on a slope: they aim at you all the same") {
    for (const float z : {10.0f, -33.0f}) {
        for (const vec3& way : {vec3(1, 0, 0), vec3(-0.8f, 0, 0.4f), vec3(0.7f, 0, -0.5f)}) {
            CAPTURE(z);
            CAPTURE(way.x);
            for (const RobotKind kind : {RobotKind::Drover, RobotKind::Bulwark}) {
                CAPTURE(named(kind));
                Coast c;
                c.ctx.tide = nullptr;
                c.tuning.robots.robotSpread = 0.0f;
                Robot& r = c.add(kind, on(0, z), std::atan2(-way.x, -way.z), {{-34, z - 10}, {34, z + 10}});
                const vec3 to = 18.0f * glm::normalize(way);
                c.me.feet = on(to.x, z + to.z);
                auto& fired = kind == RobotKind::Drover ? c.shots : c.rails;
                REQUIRE(c.until([&] { return fired.size() >= (kind == RobotKind::Drover ? 8u : 1u); }, 30.0f) >= 0.0f);
                for (const Coast::Shot& s : fired) {
                    // How far past you it goes.
                    const vec3 d = c.me.chest() - s.from;
                    CHECK(glm::length(d - glm::dot(d, s.way) * s.way) < 0.6f);
                }
                (void)r;
            }
        }
    }
}

TEST_CASE("robots on a slope: a Picker's pulses follow the ground, up and down") {
    for (const float z : {10.0f, -33.0f})
        for (const float up : {1.0f, -1.0f}) {
            CAPTURE(z);
            CAPTURE(up);
            Coast c;
            c.ctx.tide = nullptr;
            c.add(RobotKind::Picker, on(0, z - up * 4.0f), up > 0 ? math::kPi : 0.0f, {{-20, z - 12}, {20, z + 12}});
            c.me.feet = on(0, z + up * 4.0f);
            REQUIRE(c.until([&] { return c.pulses.size() >= 2; }, 15.0f) >= 0.0f);
            const float over = c.tuning.robots.pulseHeight;
            for (const Coast::Shot& p : c.pulses)
                for (const float s : {1.0f, 3.0f, 5.0f}) {
                    const vec3 at = p.from + p.way * (s / glm::length(vec2(p.way.x, p.way.z)));
                    CHECK(p.height + (at.y - p.from.y) - height(at) == doctest::Approx(over).epsilon(0.35));
                }
        }
}

TEST_CASE("robots on a slope: a Locker's rockets come down where you stood") {
    for (const float z : {10.0f, -33.0f}) {
        CAPTURE(z);
        Coast c;
        c.ctx.tide = nullptr;
        c.add(RobotKind::Locker, on(-14, z), kEast, {{-34, z - 9}, {34, z + 9}});
        c.me.feet = on(12, z + 3);
        REQUIRE(c.until([&] { return c.rockets.all().size() == 9; }, 30.0f) >= 0.0f);
        float nearest = 100.0f;
        for (const Rocket& r : c.rockets.all()) {
            CHECK(r.mark().y == doctest::Approx(height(r.mark())).epsilon(0.03));
            nearest = std::min(nearest, flat(r.mark(), c.me.feet));
        }
        CHECK(nearest < 1.5f);
        REQUIRE(c.until([&] { return c.count(Fx::RocketBurst) >= 9; }, 15.0f) >= 0.0f);
        for (const FxEvent& e : c.seen)
            if (e.type == Fx::RocketBurst) CHECK(std::abs(e.position.y - height(e.position)) < 0.4f);
    }
}

TEST_CASE("robots on a slope: they lie as the ground does when they are dead") {
    for (const Wheels& w : kWheels)
        for (const float z : {10.0f, -33.0f, -64.0f}) {
            CAPTURE(named(w.kind));
            CAPTURE(z);
            Coast c;
            Robot& r = c.add(w.kind, on(0, z), 0.9f, {{-15, z - 6}, {15, z + 6}});
            c.run(1.0f);
            c.kill(r);
            REQUIRE(c.until([&] { return r.finished(); }, 10.0f) >= 0.0f);
            CHECK(r.position().y == doctest::Approx(height(r.position())).epsilon(0.05));
            const vec3 up = glm::normalize(vec3(0.0f, 1.0f, -(height({0, 0, z + 1}) - height({0, 0, z - 1})) * 0.5f));
            const vec3 hull = glm::normalize(vec3(c.world.worldMatrix(r.chassis()->hull())[1]));
            CHECK(math::degrees(std::acos(math::clamp(glm::dot(hull, up), -1.0f, 1.0f))) < 14.0f);
            // What came off lies on the ground, not in it.
            c.run(3.0f);
            for (const auto e : c.world.registry().view<Debris>()) {
                const vec3 at = vec3(c.world.worldMatrix(e)[3]);
                if (kAll.contains(at)) CHECK(at.y > height(at) - 0.3f);
            }
            // And saved, it comes back like that.
            const Json j = Json::parse(r.save().dump());
            Robot& s = c.add(w.kind, on(0, z), 0.9f, {{-15, z - 6}, {15, z + 6}});
            REQUIRE(s.load(c.ctx, j));
            CHECK(s.save() == j);
            const vec3 again = glm::normalize(vec3(c.world.worldMatrix(s.chassis()->hull())[1]));
            CHECK(glm::length(again - hull) < 0.02f);
        }
}

TEST_CASE("robots on a slope: without a function for the ground they feel for it") {
    Coast c;
    c.ctx.ground = {};
    for (float z = -79.0f; z < 44.0f; z += 1.7f) CHECK(c.ctx.groundAt({3, 50, z}, 99.0f) == doctest::Approx(height({3, 0, z})).epsilon(0.01));
    CHECK(c.ctx.groundAt({200, 0, 0}, 99.0f) == 99.0f); // nothing there
    CHECK(c.ctx.onSlope(on(0, 10) + vec3(0, 1, 0), on(0, 10)).y == on(0, 10).y + 1.0f);
    CHECK(c.ctx.onSlope({5, height({0, 0, 10}) + 1.0f, 14}, on(0, 10)).y == doctest::Approx(height({5, 0, 14}) + 1.0f).epsilon(0.01));
    // The yard asks nobody.
    c.ctx.tide = nullptr;
    CHECK(c.ctx.groundAt(on(0, -60), 0.0f) == 0.0f);
    CHECK(c.ctx.onSlope(on(0, -60), on(0, 30)) == on(0, -60));
}

// --- The Lark -------------------------------------------------------------------------------

TEST_CASE("a Lark over the coast keeps over the ground and the water, at work and in a fight") {
    for (const double at : {480.0, 1080.0, 1400.0}) { // low water, and two moments of the flood
        CAPTURE(at);
        Coast c;
        c.clock.set(at);
        Robot& r = c.add(RobotKind::Lark, on(0, -30) + vec3(0, 14, 0), 0.0f, kAll);
        float lowest = 100.0f, highest = 0.0f;
        const auto look = [&] {
            c.clock.set(at);
            const float under = std::max(height(r.position()), c.clock.water());
            lowest = std::min(lowest, r.position().y - under), highest = std::max(highest, r.position().y - under);
        };
        c.run(10.0f, look);
        highest = 0.0f;
        c.run(20.0f, look);
        CHECK(lowest > 2.0f);
        CHECK(highest < 16.0f);
        for (const vec3& you : {on(5, -30), on(-10, 10), on(0, -60), on(8, 18)}) {
            c.me.feet = you;
            c.me.feet.y = std::max(you.y, c.clock.water() - 1.2f);
            c.run(25.0f, look);
        }
        CHECK(r.tideState() == State::Working);
        CHECK(lowest >= 0.99f);
        CHECK(c.shots.size() > 0);
        CHECK_FALSE(r.dead());
    }
}

TEST_CASE("a Lark comes down on the ground there is, or in the sea") {
    for (const float z : {-64.0f, -33.0f, 30.0f}) // at -8 m, on the slope, at +8 m
        for (const bool sea : {false, true}) {
            CAPTURE(z);
            CAPTURE(sea);
            Coast c;
            const float ground = height({0, 0, z}), water = sea ? ground + 2.0f : -9.0f;
            if (water > TideChart::kHigh) continue;
            const auto hold = [&] { if (sea) c.before(water, 0.0); };
            hold();
            Robot& r = c.add(RobotKind::Lark, on(0, z) + vec3(0, 9, 0), 0.0f, {{-30, z - 10}, {30, z + 10}});
            c.run(0.5f, hold);
            CHECK_FALSE(r.dead());
            c.kill(r);
            vec3 last = r.position();
            REQUIRE(c.until([&] { hold(); if (!r.finished()) last = r.position(); return r.finished(); }, 10.0f) >= 0.0f);
            CHECK((c.count(Fx::Splash) > 0) == sea);
            for (const FxEvent& e : c.seen)
                if (e.type == Fx::RobotFall) CHECK(e.position.y == doctest::Approx(sea ? water : height(e.position)).epsilon(0.12));
        }
}

TEST_CASE("a Lark that hears a shot goes to look, also without the rules of hearing") {
    Coast c;
    c.ctx.tide = nullptr;
    Robot& r = c.add(RobotKind::Lark, on(0, -64) + vec3(0, 8, 0), 0.0f, kLow);
    c.run(5.0f);
    const vec3 shot = on(20, -70);
    c.ctx.noises.push_back({shot, 180.0f, true, wl::Sound::Gunfire});
    c.step();
    CHECK(r.mood() == Mood::Curious);
    c.run(0.5f);
    CHECK(r.mood() == Mood::Curious); // still
    CHECK(c.until([&] { return flat(r.position(), shot) < 14.0f; }, 12.0f) >= 0.0f);
    CHECK(c.until([&] { return r.mood() == Mood::Working; }, 60.0f) >= 0.0f);
}
