#include "YardWorld.h"

using namespace wl;

namespace {
float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

// The yard with robots in it and a player that stands wherever a test says.
struct Fight : YardWorld {
    RobotContext ctx;
    std::mt19937 rng{7};
    std::vector<FxEvent> fx;
    std::vector<std::unique_ptr<Robot>> robots;
    std::deque<PlayerView> past;
    PlayerView me;
    struct Shot { float time; vec3 from, direction; };
    std::vector<Shot> shots;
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
        ctx.shoot = [this](const vec3& from, const vec3& d) { shots.push_back({time, from, d}); };
        ctx.hurtPlayer = [this](float damage, const vec3&) { hurt += damage; };
        me.feet = {0, 0, 38}; // far away, behind walls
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
const Zone kOpen{{-50, -39}, {30, -31}};
const float kEast = -0.5f * math::kPi;
} // namespace

TEST_CASE("a Drover at work walks its round") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, f.yard.penRoute[0], 0.0f, f.yard.pen, f.yard.penRoute);
    std::vector<bool> visited(f.yard.penRoute.size());
    float fastest = 0.0f;
    vec3 before = d.position();
    for (float t = 0; t < 70.0f; t += kDt) {
        f.step();
        for (size_t i = 0; i < visited.size(); ++i)
            if (flat(d.position(), f.yard.penRoute[i]) < 1.0f) visited[i] = true;
        fastest = std::max(fastest, flat(before, d.position()) / kDt);
        before = d.position();
        CHECK_UNARY(f.yard.pen.contains(d.position()));
    }
    for (const bool v : visited) CHECK(v);
    CHECK(fastest < 1.8f);
    CHECK(d.mood() == Mood::Working);
    CHECK(f.shots.empty());
}

TEST_CASE("a Drover hears steps and gunfire") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    const vec3 noise{-27, 0, -18};
    f.step();
    f.ctx.noises.push_back({noise, 5.0f, false}); // too quiet to carry
    f.step();
    CHECK(d.mood() == Mood::Working);
    f.ctx.noises.push_back({noise, 18.0f, false});
    f.step();
    CHECK(d.mood() == Mood::Curious);
    CHECK(f.until([&] { return flat(d.position(), noise) < 1.5f; }, 7.9f) > 0.0f); // goes to look
    const float back = f.until([&] { return d.mood() == Mood::Working; }, 10.0f);
    CHECK(back >= 0.0f);
    CHECK(f.time == doctest::Approx(8.0f).epsilon(0.05));
    f.ctx.noises.push_back({noise, 180.0f, true});
    f.step();
    CHECK(d.mood() == Mood::Searching);
    const float gaveUp = f.until([&] { return d.mood() == Mood::Working; }, 30.0f);
    CHECK(gaveUp == doctest::Approx(20.0f).epsilon(0.03));
    CHECK(f.shots.empty());
}

TEST_CASE("a Drover notices sooner up close, later when you crouch") {
    auto notice = [](float metres, bool crouched) {
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-46, 0, -37}, kEast, kOpen); // past the plate rack
        f.me.feet = {-46 + metres, 0, -37};
        f.me.crouched = crouched;
        if (crouched) f.me.height = 1.2f;
        return f.until([&] { return d.mood() == Mood::Hostile; }, 12.0f);
    };
    const float near = notice(5, false), middle = notice(25, false), far = notice(44, false), low = notice(25, true);
    MESSAGE("5 m " << near << " s, 25 m " << middle << " s, 44 m " << far << " s, 25 m crouched " << low << " s");
    CHECK(near == doctest::Approx(0.4f).epsilon(0.1));
    CHECK(middle == doctest::Approx(1.45f).epsilon(0.1));
    CHECK(far == doctest::Approx(2.45f).epsilon(0.1));
    CHECK(low == doctest::Approx(2.0f * middle).epsilon(0.05));
    CHECK(notice(50, false) < 0.0f); // out of range
    CHECK(notice(-3, false) < 0.0f); // behind it
}

TEST_CASE("a Drover warns, fires four, and moves after two bursts") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-46, 0, -33}, kEast, kOpen);
    f.me.feet = {-28, 0, -34};
    f.run(30.0f);
    REQUIRE(d.mood() == Mood::Hostile);
    REQUIRE(f.shots.size() >= 24);
    // Warnings and the first shot of each burst.
    std::vector<float> warnings, bursts;
    for (const auto& [t, e] : f.log)
        if (e == Fx::RobotWarning) warnings.push_back(t);
    for (size_t i = 0; i < f.shots.size(); ++i)
        if (i == 0 || f.shots[i].time - f.shots[i - 1].time > 0.5f) bursts.push_back(f.shots[i].time);
    REQUIRE(warnings.size() >= bursts.size());
    for (size_t i = 0; i < bursts.size(); ++i) CHECK(bursts[i] - warnings[i] == doctest::Approx(0.6f).epsilon(0.06));
    CHECK(bursts[1] - bursts[0] == doctest::Approx(1.6f).epsilon(0.15));
    // Shots go close to a player who stands still.
    for (const Fight::Shot& s : f.shots) {
        const vec3 to = f.me.chest() - s.from;
        const float along = glm::dot(to, s.direction);
        CHECK(glm::length(to - s.direction * along) < 0.4f);
    }
    MESSAGE(bursts.size() << " bursts, " << f.shots.size() << " shots in 30 s");
}

TEST_CASE("a fighting Drover keeps its distance and stays home") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, kEast, f.yard.pen, f.yard.penRoute);
    f.me.feet = {-24, 0, -13};
    REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f) >= 0.0f);
    f.run(5.0f);
    int moves = 0, steps = 0, good = 0;
    bool moving = false;
    vec3 before = d.position();
    for (float t = 0; t < 40.0f; t += kDt) {
        f.step();
        const float speed = flat(before, d.position()) / kDt;
        before = d.position();
        if (speed > 1.5f && !moving) ++moves;
        moving = moving ? speed > 0.3f : speed > 1.5f;
        const float gap = flat(d.position(), f.me.feet);
        ++steps;
        good += gap > 10.5f && gap < 27.0f;
        CHECK_UNARY(f.yard.pen.contains(d.position()));
    }
    MESSAGE(moves << " moves, " << d.bursts() << " bursts, right distance " << 100 * good / steps << "%");
    CHECK(moves >= 4);
    CHECK(d.bursts() >= 6);
    CHECK(good > steps * 7 / 10);
}

TEST_CASE("a Drover loses you after six seconds and gives up after twenty") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, kEast, f.yard.pen, f.yard.penRoute);
    f.me.feet = {-24, 0, -13};
    REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f) >= 0.0f);
    f.me.feet = {0, 0, 38};
    const float lost = f.until([&] { return d.mood() != Mood::Hostile; }, 10.0f);
    CHECK(d.mood() == Mood::Searching);
    CHECK(lost == doctest::Approx(6.0f).epsilon(0.03));
    CHECK(f.until([&] { return flat(d.position(), {-24, 0, -13}) < 2.0f; }, 19.0f) >= 0.0f); // looks where it last saw you
    CHECK(f.until([&] { return d.mood() == Mood::Working; }, 25.0f) >= 0.0f);
    CHECK(f.time > 26.0f);
}

TEST_CASE("plates come off as real objects") {
    Fight f;
    Robot& d = f.add(RobotKind::Dummy, {-30, 0, -13}, 0.0f, f.yard.pen);
    f.step();
    CHECK(f.hit(d, "chest plate", 80).kind == PartKind::Plate);
    CHECK(f.debris() == 0);
    CHECK(d.body().core == doctest::Approx(240.0f));
    CHECK(f.hit(d, "chest plate", 20).plateBroke);
    f.step();
    CHECK(f.debris() == 1);
    CHECK(f.count(Fx::PlateBreak) == 1);
    CHECK(f.hit(d, "chest plate", 20).damage == doctest::Approx(20.0f)); // bare now
    f.run(2.0f);
    for (auto e : f.world.registry().view<Debris, Transform>()) {
        const vec3 p = f.world.get<Transform>(e).position;
        CHECK(p.y > -0.1f);
        CHECK(p.y < 0.6f); // it fell to the floor
    }
}

TEST_CASE("what is drawn is what a bullet hits") {
    Fight f;
    Robot& d = f.add(RobotKind::Dummy, {-30, 0, -34}, kEast, kOpen); // facing +X
    f.tuning.robots.droverCore = 240;
    f.physics.step(kDt);
    auto look = [&](const vec3& from, const vec3& to) -> std::string {
        const vec3 v = to - from;
        const RayHit h = f.physics.raycast(Ray{from, glm::normalize(v)}, glm::length(v) + 1.0f, kLayerRobotPart);
        const HitShape* s = h ? f.world.tryGet<HitShape>(h.entity) : nullptr;
        return s ? d.body().parts[static_cast<size_t>(s->part)].name : "nothing";
    };
    CHECK(look({-24, 1.45f, -34}, {-30, 1.45f, -34}) == "chest plate");
    CHECK(look({-36, 1.48f, -34}, {-30, 1.48f, -34}) == "vent");
    // The eye looks out through the chest plate, which still stops a bullet there.
    const vec3 eye(-30, 1.70f, -34.17f), before = eye + vec3(6, 0, 0);
    CHECK(look(before, eye) == "chest plate");
    f.hit(d, "chest plate", 100);
    f.physics.step(kDt);
    CHECK(look(before, eye) == "body");
    CHECK(look({-24, 1.95f, -34.21f}, {-30, 1.95f, -34.21f}) == "body"); // the frame on top
    CHECK(look({-24, 0.48f, -34.21f}, {-30, 0.48f, -34.21f}) == "left knee");
    CHECK(look({-24, 2.6f, -34}, {-30, 2.6f, -34}) == "nothing");
}

TEST_CASE("a searching Drover goes to each new shot it hears") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, f.yard.penRoute[3], 0.0f, f.yard.pen, f.yard.penRoute);
    f.run(0.5f);
    for (const vec3& shot : {vec3(-48, 0, -24), vec3(-26, 0, -4), vec3(-48, 0, -2)}) {
        // Long enough to have finished looking round the last place.
        f.ctx.noises.push_back({shot, 180.0f, true});
        f.step();
        CHECK(d.mood() == Mood::Searching);
        INFO("shot at ", shot.x, ", ", shot.z);
        CHECK(f.until([&] { return flat(d.position(), shot) < 2.0f; }, 19.0f) >= 0.0f);
        f.run(1.0f);
    }
}

TEST_CASE("a Drover without its gun arm charges") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-46, 0, -33}, kEast, kOpen);
    f.me.feet = {-30, 0, -34};
    REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f) >= 0.0f);
    CHECK(f.hit(d, "gun arm", 120).partBroke);
    CHECK(d.disarmed());
    const size_t fired = f.shots.size();
    const float reached = f.until([&] { return f.hurt > 0.0f; }, 10.0f);
    MESSAGE("struck after " << reached << " s");
    CHECK(reached > 2.0f);
    CHECK(f.hurt == doctest::Approx(25.0f));
    CHECK(f.shots.size() == fired);
}

TEST_CASE("a Drover with a broken knee is slow") {
    auto walk = [](bool broken) {
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-46, 0, -33}, kEast, kOpen);
        f.me.feet = {24, 0, -34};
        f.hit(d, "gun arm", 120); // so that it simply comes
        if (broken) f.hit(d, "left knee", 140);
        d.alert(f.ctx, f.me.feet);
        f.run(3.0f);
        const vec3 a = d.position();
        f.run(3.0f);
        return flat(a, d.position()) / 3.0f;
    };
    const float whole = walk(false), lame = walk(true);
    MESSAGE("whole " << whole << " m/s, lame " << lame << " m/s");
    CHECK(whole > 2.0f);
    CHECK(lame == doctest::Approx(0.4f * whole).epsilon(0.1));
}

TEST_CASE("a dead Drover falls apart and goes away") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    f.step();
    CHECK(f.hit(d, "vent", 50).damage == doctest::Approx(125.0f)); // 2.5 times
    CHECK(f.hit(d, "vent", 50).killed);
    CHECK(d.dead());
    CHECK_FALSE(d.finished());
    f.run(0.6f);
    CHECK(d.finished());
    CHECK(f.debris() > 15);
    CHECK(f.count(Fx::RobotDown) == 1);
    CHECK(f.count(Fx::RobotFall) == 1);
    f.run(1.0f);
    CHECK(d.finishedFor() > 0.8f);
    CHECK(f.nav.agentCount() == 0);
    d.remove(f.ctx);
}

TEST_CASE("a Lark circles, then calls the others") {
    Fight f;
    Robot& l = f.add(RobotKind::Lark, {39, 7.5f, 5}, 0.0f, f.yard.arena);
    f.run(10.0f);
    CHECK(f.count(Fx::LarkCall) == 0);
    CHECK(l.position().y > 5.5f);
    CHECK(l.position().y < 9.5f);
    f.me.feet = {21, 0, -10.5f};
    const float seen = f.until([&] { return l.mood() == Mood::Hostile; }, 10.0f);
    REQUIRE(seen >= 0.0f);
    const float called = f.until([&] { return f.count(Fx::LarkCall) > 0; }, 10.0f);
    MESSAGE("saw after " << seen << " s, called after " << called << " s");
    CHECK(called >= 2.9f);
    CHECK(called < 5.0f);
    for (float t = 0; t < 10.0f; t += kDt) {
        f.step();
        CHECK_UNARY(f.yard.arena.contains(l.position()));
        CHECK_UNARY(l.position().y > 5.0f);
    }
}

TEST_CASE("a Lark without its fan falls") {
    Fight f;
    Robot& l = f.add(RobotKind::Lark, {30, 7.5f, 5}, 0.0f, f.yard.arena);
    f.run(1.0f);
    CHECK(f.hit(l, "fan ring", 35).partBroke);
    CHECK_FALSE(l.dead()); // 17 of its 45
    const float fell = f.until([&] { return l.finished(); }, 5.0f);
    MESSAGE("down after " << fell << " s");
    CHECK(fell > 0.8f);
    CHECK(fell < 3.0f);
    f.run(1.5f);
    for (auto e : f.world.registry().view<Debris, Transform>()) CHECK(f.world.get<Transform>(e).position.y > -0.2f);
}

TEST_CASE("a Picker runs, drops its load and crawls") {
    Fight f;
    Robot& p = f.add(RobotKind::Picker, {33, 0, -24}, 0.0f, f.yard.arena, f.yard.pickerSpots);
    f.run(4.0f);
    CHECK(p.mood() == Mood::Working);
    f.me.feet = p.position() + vec3(-5, 0, 0);
    f.run(0.5f);
    float travelled = 0.0f, fastest = 0.0f, turns = 0.0f;
    vec3 before = p.position(), way(0.0f);
    for (float t = 0; t < 8.0f; t += kDt) {
        f.step();
        f.me.feet = p.position() + glm::normalize(vec3(f.me.feet.x - p.position().x, 0, f.me.feet.z - p.position().z)) * 7.0f; // chased
        const vec3 d = p.position() - before;
        before = p.position();
        const float step = glm::length(vec2(d.x, d.z));
        travelled += step;
        fastest = std::max(fastest, step / kDt);
        if (step > 0.03f) {
            const vec3 now = d / step;
            if (glm::length(way) > 0.5f) turns += std::acos(math::clamp(glm::dot(now, way), -1.0f, 1.0f));
            way = now;
        }
        CHECK_UNARY(f.yard.arena.contains(p.position()));
    }
    MESSAGE("average " << travelled / 8.0f << " m/s, fastest " << fastest << ", turned " << glm::degrees(turns) << " degrees");
    CHECK(travelled / 8.0f > 3.5f);
    CHECK(fastest < 6.6f);
    CHECK(turns > 3.0f);
    const int before2 = f.debris();
    f.hit(p, "body", 5);
    CHECK(f.debris() == before2 + 1); // its load
    f.hit(p, "body", 5);
    CHECK(f.debris() == before2 + 1); // only once
    CHECK(f.hit(p, "leg", 30).partBroke);
    f.run(1.0f);
    before = p.position();
    f.run(2.0f);
    CHECK(flat(before, p.position()) / 2.0f < 1.3f);
    CHECK(f.hit(p, "hip joint", 30).killed);
}

TEST_CASE("a target board falls and stands up again") {
    Fight f;
    Robot& b = f.add(RobotKind::Board, f.yard.targetSpots[0], 0.5f * math::kPi, f.yard.range);
    f.step();
    f.hit(b, "board", 200);
    CHECK_FALSE(b.dead());
    CHECK(f.hit(b, "board", 50).killed);
    f.run(1.0f);
    CHECK(b.dead());
    f.run(2.0f);
    CHECK_FALSE(b.dead());
    CHECK_FALSE(b.finished());
    CHECK(b.body().core == doctest::Approx(240.0f));
    CHECK(f.count(Fx::BoardDown) == 1);
    CHECK(f.count(Fx::BoardUp) == 1);
    CHECK(f.hit(b, "bullseye", 10).damage == doctest::Approx(25.0f));
}
