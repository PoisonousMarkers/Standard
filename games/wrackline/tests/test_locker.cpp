// The Locker, from its first look at you to its wreck, on a bare floor far from the yard: a strip
// 12 m wide has no room between the yard's walls. Written from the design sheet, not from the code.
#include "Fight.h"
#include "Locker.h"
#include "Rockets.h"
#include "Sim.h"

using namespace wl;

namespace {
const Zone kFloor{{242, -28}, {358, 28}};

struct Floor : Fight {
    Rockets rockets;
    std::unique_ptr<Navigation> ground;

    Floor() {
        solid({240, -1, -30}, {360, 0, 30});
        ground = std::make_unique<Navigation>(world, physics);
        NavMeshSettings s = Yard::navigation();
        s.bounds.min = {239, -1, -31};
        s.bounds.max = {361, 4, 31};
        REQUIRE(ground->build(s));
        ctx.nav = ground.get();
        ctx.rockets = &rockets;
    }
    void solid(const vec3& min, const vec3& max) {
        const Entity e = world.create(Transform{0.5f * (min + max), quat(1, 0, 0, 0), max - min});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        physics.sync();
    }
    // Fight's own three, with rockets: they hide those.
    void step() {
        past.push_back(me);
        if (past.size() > 16) past.pop_front();
        ctx.player = me;
        ctx.playerThen = past.front();
        ctx.time = time;
        for (auto& r : robots) r->step(ctx, kDt);
        rockets.step(ctx, kDt);
        ctx.noises.clear();
        for (const FxEvent& e : fx) log.push_back({time, e.type});
        fx.clear();
        ground->step(kDt);
        physics.step(kDt);
        me.feet += me.velocity * kDt;
        time += kDt;
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) step();
    }
    float until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return t;
            step();
        }
        return -1.0f;
    }
    std::vector<float> when(Fx what) const {
        std::vector<float> at;
        for (const auto& [t, e] : log)
            if (e == what) at.push_back(t);
        return at;
    }
    std::vector<Rocket> marks() const { // whose rockets have not left
        std::vector<Rocket> out;
        for (const Rocket& r : rockets.all())
            if (r.state == Rocket::State::Marked) out.push_back(r);
        std::sort(out.begin(), out.end(), [](const Rocket& a, const Rocket& b) { return a.number < b.number; });
        return out;
    }
};

// The Locker looks along +X at you, who stand in the open.
struct LockerFight : Floor {
    Robot& it;
    explicit LockerFight(float away = 30.0f, const vec3& at = vec3(285, 0, 0), std::vector<vec3> route = {}) : it(add(RobotKind::Locker, at, kEast, kFloor, std::move(route))) { me.feet = at + vec3(away, 0, 0); }
    const Locker& gun() const { return *it.locker(); }
    float away() const { return flat(it.position(), me.feet); }
    bool warned(float limit = 15.0f) { // runs to the next warning
        const int before = count(Fx::PodUp);
        return until([&] { return count(Fx::PodUp) > before; }, limit) >= 0.0f;
    }
    bool reloads(float limit = 25.0f) {
        return until([&] { return gun().stage() == Locker::Stage::Reload; }, limit) >= 0.0f;
    }
    const char* podUp() const { return gun().pod() == 0 ? "part_pod_L" : "part_pod_R"; }
    const char* hull() const {
        for (const BodyPart& p : it.body().parts)
            if (p.kind == PartKind::Core) return p.name.c_str();
        FAIL("no core");
        return "";
    }
    vec3 core() const {
        const int part = it.body().find("weak_core");
        for (auto [e, hit] : world.registry().view<HitShape>().each())
            if (hit.robot == it.id() && hit.part == part) return vec3(world.worldMatrix(e)[3]);
        FAIL("nothing to hit for its core");
        return vec3(0.0f);
    }
    std::string struck(const vec3& from, const vec3& way) { // what a bullet hits first
        const RayHit h = physics.raycast(Ray{from, way}, 40.0f, kLayerRobotPart);
        const HitShape* s = h ? world.tryGet<HitShape>(h.entity) : nullptr;
        return s ? it.body().parts[static_cast<size_t>(s->part)].name : "nothing";
    }
};
float turned(float a, float b) { return std::abs(std::remainder(a - b, math::kTau)); }
float yawOf(const vec3& way) { return std::atan2(-way.x, -way.z); }
} // namespace

TEST_CASE("a Locker on patrol goes round its ground and leaves its pods down") {
    Floor f;
    f.ctx.nav = &f.nav; // in the yard, on its own ground
    f.me.feet = {0, 0, 38};
    const auto& route = f.yard.lockerRoute;
    REQUIRE(route.size() >= 3);
    Robot& l = f.add(RobotKind::Locker, route[0], kEast, f.yard.locker, route);
    std::vector<bool> been(route.size(), false);
    float fastest = 0.0f, lift = 0.0f;
    vec3 before = l.position();
    for (float t = 0; t < 120.0f; t += kDt) {
        f.step();
        fastest = std::max(fastest, flat(before, l.position()) / kDt);
        before = l.position();
        lift = std::max({lift, l.locker()->lift(0), l.locker()->lift(1)});
        for (size_t i = 0; i < been.size(); ++i) been[i] = been[i] || flat(l.position(), route[i]) < 1.0f;
        CHECK_UNARY(f.yard.locker.contains(l.position()));
    }
    MESSAGE("fastest " << fastest << " m/s");
    for (const bool b : been) CHECK(b);
    CHECK(fastest < 1.1f * f.tuning.locker.patrol);
    CHECK(fastest > 0.8f * f.tuning.locker.patrol);
    CHECK(lift < 0.05f);
    CHECK(l.mood() == Mood::Working);
    CHECK(f.count(Fx::PodUp) == 0);
    CHECK(f.count(Fx::Rocket) == 0);
    CHECK(f.rockets.all().empty());
}

TEST_CASE("a Locker notices you in front of it, not beyond its sight") {
    LockerFight f;
    const float noticed = f.until([&] { return f.it.mood() == Mood::Hostile; }, 10.0f);
    MESSAGE("30 m: hostile after " << noticed << " s");
    CHECK(noticed > 0.4f);
    CHECK(f.count(Fx::RobotHostile) == 1);
    CHECK(f.count(Fx::Rocket) == 0);
    LockerFight far(f.tuning.locker.sees + 5.0f);
    CHECK(far.until([&] { return far.it.mood() != Mood::Working; }, 10.0f) < 0.0f);
}

TEST_CASE("a Locker warns for a second: a pod up and nine marks across the line to you") {
    LockerFight f;
    REQUIRE(f.warned());
    const float start = f.when(Fx::PodUp)[0];
    const int pod = f.gun().pod();
    CHECK(f.gun().stage() == Locker::Stage::Warn);
    CHECK(f.count(Fx::Rocket) == 0);
    const std::vector<Rocket> marks = f.marks();
    REQUIRE(marks.size() == 9);
    const vec3 to = glm::normalize(f.me.feet - f.it.position()), right(-to.z, 0, to.x);
    for (size_t i = 0; i < 9; ++i) {
        CAPTURE(i);
        CHECK(marks[i].number == static_cast<int>(i));
        CHECK_FALSE(marks[i].stopped);
        if (i == 0) continue;
        const vec3 d = marks[i].mark() - marks[i - 1].mark();
        CHECK(flat(d, vec3(0.0f)) == doctest::Approx(1.5f).epsilon(0.03));
        CHECK(std::abs(glm::dot(d, to)) < 0.06f);         // square across
        CHECK((glm::dot(d, right) > 0.0f) == (pod == 0)); // the left pod from its left to its right
    }
    CHECK(flat(marks[0].mark(), marks[8].mark()) == doctest::Approx(12.0f).epsilon(0.01));
    CHECK(flat(marks[4].mark(), f.me.feet) < 0.1f); // you have not moved
    float up = 0.0f, moved = 0.0f;
    while (f.count(Fx::Rocket) == 0 && f.time < start + 2.0f) {
        up = f.gun().lift(pod);
        const auto now = f.marks();
        CHECK_UNARY(now.size() == 9);
        for (size_t i = 0; i < std::min(now.size(), marks.size()); ++i) moved = std::max(moved, glm::length(now[i].mark() - marks[i].mark()));
        f.step();
    }
    REQUIRE(f.count(Fx::Rocket) == 1);
    const float warning = f.when(Fx::Rocket)[0] - start;
    MESSAGE("the first rocket leaves " << warning << " s after the warning began, pod " << pod << " up " << up);
    CHECK(warning == doctest::Approx(1.0f).epsilon(0.035));
    CHECK(up > 0.95f);
    CHECK(moved < 0.01f);
}

TEST_CASE("a Locker's marks lie where you were a quarter of a second before") {
    LockerFight f;
    f.me.feet.z = -14.0f;
    f.me.velocity = {0, 0, 2.0f};
    REQUIRE(f.warned());
    const auto marks = f.marks();
    REQUIRE(marks.size() == 9);
    CHECK(flat(marks[4].mark(), f.ctx.playerThen.feet) < 0.1f);
    CHECK(flat(marks[4].mark(), f.me.feet) > 0.35f);
}

TEST_CASE("a Locker fires nine and nine, reloads for six seconds and does it all again") {
    LockerFight f;
    float lo = 10.0f, hi = 0.0f;
    REQUIRE(f.until([&] {
        for (const Rocket& r : f.rockets.all())
            if (r.state == Rocket::State::Flying && r.flown > 5.0f && flat(r.position, r.lands) > 5.0f) lo = std::min(lo, r.position.y), hi = std::max(hi, r.position.y);
        return f.count(Fx::Rocket) >= 36;
    }, 60.0f) >= 0.0f);
    const auto shots = f.when(Fx::Rocket), warnings = f.when(Fx::PodUp);
    REQUIRE(shots.size() == 36);
    REQUIRE(warnings.size() == 4);
    for (size_t s = 0; s < 4; ++s) {
        CAPTURE(s);
        CHECK(shots[9 * s] - warnings[s] == doctest::Approx(1.0f).epsilon(0.035));
        CHECK(shots[9 * s + 8] - shots[9 * s] == doctest::Approx(1.0f).epsilon(0.035));
        for (size_t k = 1; k < 9; ++k) CHECK(std::abs(shots[9 * s + k] - shots[9 * s + k - 1] - 0.125f) < 0.02f);
    }
    MESSAGE("the other pod " << shots[9] - shots[0] << " s after the first, " << shots[18] - shots[17] << " s from its last rocket to the next; they fly between " << lo << " and " << hi << " m");
    CHECK(std::abs(shots[9] - shots[0] - 2.5f) < 0.1f);
    CHECK(std::abs(shots[27] - shots[18] - 2.5f) < 0.1f);
    CHECK(warnings[2] - shots[17] > 5.95f);
    CHECK(warnings[2] - shots[17] < 10.0f); // it may drive a little first
    CHECK(lo > 0.95f);
    CHECK(hi < 1.35f);
}

TEST_CASE("a reloading Locker stands still with its pods level, and its core shows to who goes round it") {
    LockerFight f;
    REQUIRE(f.reloads());
    const float start = f.time;
    const vec3 stood = f.me.feet;
    f.run(1.0f); // rolls to a stop, lowers its pods
    const vec3 at = f.it.position(), line = glm::normalize(stood - at);
    const float yaw = f.it.yaw(), turret = yawOf(f.it.facing());
    const int fired = f.count(Fx::Rocket);
    float moved = 0.0f, turns = 0.0f, lift = 0.0f, ends = -1.0f, shows = -1.0f;
    std::string behind = "never got there";
    while (f.time < start + 9.0f) {
        if (f.gun().stage() != Locker::Stage::Reload) {
            ends = f.time - start;
            break;
        }
        moved = std::max(moved, flat(at, f.it.position()));
        turns = std::max({turns, turned(yaw, f.it.yaw()), turned(turret, yawOf(f.it.facing()))});
        lift = std::max({lift, f.gun().lift(0), f.gun().lift(1)});
        const float round = std::min((f.time - start - 1.0f) / 3.5f, 1.0f);
        f.me.feet = at + yawForward(yawOf(line) + round * math::kPi) * 10.0f;
        if (round >= 1.0f && f.time < start + 5.0f) {
            const vec3 way = glm::normalize(f.me.feet - at);
            shows = glm::dot(-f.it.facing(), way);
            const vec3 from = f.me.chest();
            behind = f.struck(from, glm::normalize(f.core() - from));
        }
        f.step();
    }
    MESSAGE("reloads for " << ends << " s, moved " << moved << " m, turned " << glm::degrees(turns) << " degrees");
    CHECK(ends == doctest::Approx(6.0f).epsilon(0.02));
    CHECK(moved < 0.03f);
    CHECK(glm::degrees(turns) < 1.0f);
    CHECK(lift < 0.05f);
    CHECK(shows > 0.9f);
    CHECK(behind == "weak_core");
    CHECK(f.count(Fx::Rocket) == fired);
    CHECK(f.count(Fx::PodUp) == 2);
}

TEST_CASE("a Locker cannot fire at you within 8 m, and backs away until it can") {
    SUBCASE("you stand") {
        LockerFight f(5.0f);
        REQUIRE(f.warned(20.0f));
        MESSAGE("warns " << f.time << " s later, from " << f.away() << " m");
        CHECK(f.away() > 7.95f);
    }
    SUBCASE("you stay with it") {
        LockerFight f(6.0f);
        REQUIRE(f.until([&] { return f.it.mood() == Mood::Hostile; }, 5.0f) >= 0.0f);
        const vec3 from = f.it.position();
        for (float t = 0; t < 8.0f; t += kDt) {
            f.me.feet = f.it.position() + vec3(6, 0, 0);
            f.step();
        }
        MESSAGE("backed " << flat(from, f.it.position()) << " m in 8 s");
        CHECK(f.count(Fx::PodUp) == 0);
        CHECK(f.it.position().x < from.x - 5.0f);
    }
    SUBCASE("it would rather have 20") {
        LockerFight f(12.0f);
        const float took = f.until([&] { return f.away() > 19.5f; }, 60.0f);
        MESSAGE("20 m away after " << took << " s");
        CHECK(took >= 0.0f);
    }
}

TEST_CASE("a Locker shot from behind comes round and fires") {
    for (const float side : {-1.0f, 1.0f}) {
        LockerFight f(-25.0f, {300, 0, 0});
        f.me.feet.z = 4.0f * side;
        f.run(0.5f);
        CHECK(f.it.mood() == Mood::Working); // it has not seen you
        f.hit(f.it, f.it.body().parts.front().name.c_str(), 5);
        const float took = f.until([&] { return f.count(Fx::PodUp) > 0; }, 20.0f);
        MESSAGE("its first warning " << took << " s after the shot");
        CHECK(took >= 0.0f);
        CHECK(took < 8.0f);
    }
}

TEST_CASE("a Locker closes in on you beyond 45 m before it fires") {
    LockerFight f(48.0f, {260, 0, 0});
    REQUIRE(f.until([&] { return f.it.mood() == Mood::Hostile; }, 20.0f) >= 0.0f);
    const float from = f.away();
    REQUIRE(f.warned(20.0f));
    MESSAGE("hostile at " << from << " m, warns at " << f.away() << " m");
    CHECK(f.away() < 45.05f);
    CHECK(f.count(Fx::PodUp) == 1);
}

TEST_CASE("standing still costs you 14 or 28 a salvo") {
    LockerFight f;
    float before = 0.0f;
    for (int salvo = 1; salvo <= 4; ++salvo) {
        CAPTURE(salvo);
        REQUIRE(f.until([&] { return f.count(Fx::RocketBurst) >= 9 * salvo; }, 25.0f) >= 0.0f);
        const float cost = f.hurt - before;
        before = f.hurt;
        MESSAGE("salvo " << salvo << " costs " << cost);
        CHECK((cost == doctest::Approx(14.0f) || cost == doctest::Approx(28.0f)));
    }
}

TEST_CASE("walking off the marks during the warning costs nothing") {
    // A third of a second to see them, then 1.3 s at the pace of a jog, 4.4 m/s.
    const auto walk = [](const vec3& way) {
        LockerFight f;
        REQUIRE(f.warned());
        f.run(0.3f);
        f.me.velocity = 4.4f * way;
        f.run(1.3f);
        f.me.velocity = vec3(0.0f);
        REQUIRE(f.until([&] { return f.count(Fx::RocketBurst) >= 9; }, 3.0f) >= 0.0f);
        CHECK(f.count(Fx::PodUp) <= 2);
        return f.hurt;
    };
    CHECK(walk({1, 0, 0}) == 0.0f);
    CHECK(walk({-0.994f, 0, 0.107f}) == 0.0f); // toward it, between the ways of two rockets
    // Straight toward it keeps you in the way of the middle one, which flies at your chest.
    const float straight = walk({-1, 0, 0});
    MESSAGE("straight toward it costs " << straight);
    CHECK(straight <= 14.0f);
}

TEST_CASE("solid cover of 1.2 m keeps a Locker's rockets off you") {
    for (const bool crouched : {false, true}) {
        CAPTURE(crouched);
        LockerFight f;
        f.solid({313.4f, 0, -4}, {314.4f, 1.2f, 4}); // you are 0.6 m behind it; your head shows
        REQUIRE(f.warned(20.0f));
        int stopped = 0;
        for (const Rocket& r : f.marks()) stopped += r.stopped;
        CHECK(stopped >= 4);
        CHECK(stopped < 9); // its ends don't cover the whole strip
        if (crouched) f.me.crouched = true, f.me.height = 1.2f;
        REQUIRE(f.until([&] { return f.count(Fx::RocketBurst) >= 18; }, 8.0f) >= 0.0f);
        CHECK(f.hurt == 0.0f);
    }
}

TEST_CASE("a Locker keeps to its speeds, and its pods within 60 degrees of its wheels") {
    LockerFight f(25.0f, {275, 0, 0});
    float angle = 0.0f, turns = 0.0f, fastest = 0.0f;
    vec3 before = f.it.position();
    float yaw = f.it.yaw();
    for (float t = 0; t < 60.0f; t += kDt) {
        const float a = 0.2f * t; // 5 m/s round the middle of the floor
        f.me.feet = vec3(300, 0, 0) + vec3(std::cos(a), 0, std::sin(a)) * 25.0f;
        f.step();
        angle = std::max(angle, turned(yawOf(f.it.facing()), f.it.yaw()));
        turns = std::max(turns, turned(yaw, f.it.yaw()) / kDt);
        fastest = std::max(fastest, flat(before, f.it.position()) / kDt);
        yaw = f.it.yaw();
        before = f.it.position();
    }
    MESSAGE("pods up to " << glm::degrees(angle) << " degrees from the hull, which turns at " << glm::degrees(turns) << " a second and drives at " << fastest << " m/s; " << f.count(Fx::Rocket) << " rockets");
    CHECK(f.count(Fx::Rocket) >= 18);
    CHECK(glm::degrees(angle) < 60.5f);
    CHECK(glm::degrees(turns) < 46.0f);
    CHECK(fastest < 2.6f);
}

TEST_CASE("a Locker fires nine rockets a cycle with one pod") {
    LockerFight f;
    f.step();
    CHECK_FALSE(f.hit(f.it, "part_pod_L", 60).partBroke);
    CHECK(f.hit(f.it, "part_pod_L", 10).partBroke);
    CHECK_FALSE(f.it.disarmed());
    REQUIRE(f.until([&] { return f.count(Fx::Rocket) >= 18; }, 60.0f) >= 0.0f);
    const auto shots = f.when(Fx::Rocket), warnings = f.when(Fx::PodUp);
    REQUIRE(warnings.size() == 2);
    CHECK(shots[8] - shots[0] == doctest::Approx(1.0f).epsilon(0.035));
    CHECK(warnings[1] - shots[8] > 5.95f); // it reloads after these nine
    CHECK(f.gun().pod() == 1);
}

TEST_CASE("a pod shot off in the middle of its salvo takes its marks with it") {
    for (const int left : {0, 4}) { // rockets already gone: in the warning, in the sweep
        CAPTURE(left);
        LockerFight f;
        REQUIRE(f.warned());
        if (left == 0) f.run(0.5f);
        else REQUIRE(f.until([&] { return f.count(Fx::Rocket) >= left; }, 3.0f) >= 0.0f);
        REQUIRE(f.count(Fx::Rocket) == left);
        CHECK(f.marks().size() == static_cast<size_t>(9 - left));
        const int salvo = f.gun().salvo();
        CHECK(f.hit(f.it, f.podUp(), 70).partBroke);
        f.step();
        for (const Rocket& r : f.marks()) CHECK(r.salvo != salvo);
        REQUIRE(f.until([&] { return f.count(Fx::PodUp) >= 2; }, 10.0f) >= 0.0f); // the other one
        CHECK(f.count(Fx::Rocket) == left);
        REQUIRE(f.reloads(10.0f));
        f.run(1.5f);
        CHECK(f.count(Fx::Rocket) == left + 9);
        CHECK(f.count(Fx::RocketBurst) == left + 9);
    }
}

TEST_CASE("the pod that waits its turn, shot off between the salvos, fires nothing") {
    LockerFight f;
    REQUIRE(f.until([&] { return f.gun().stage() == Locker::Stage::Between; }, 20.0f) >= 0.0f);
    REQUIRE(f.count(Fx::Rocket) == 9);
    CHECK(f.hit(f.it, f.gun().pod() == 0 ? "part_pod_R" : "part_pod_L", 70).partBroke);
    f.run(4.0f);
    CHECK(f.count(Fx::PodUp) == 1);
    CHECK(f.count(Fx::Rocket) == 9);
    CHECK(f.marks().empty());
    CHECK(f.gun().stage() == Locker::Stage::Reload);
    REQUIRE(f.warned(10.0f)); // and the other one goes on
    CHECK((f.gun().pod() == 0 || f.gun().pod() == 1));
}

TEST_CASE("a Locker's second pod fires no farther than 45 m either") {
    LockerFight f(43.0f, {250, 0, 0});
    REQUIRE(f.until([&] { return f.count(Fx::Rocket) >= 1; }, 20.0f) >= 0.0f);
    f.me.feet = f.it.position() + vec3(45.6f, 0, 0);
    REQUIRE(f.warned(20.0f));
    MESSAGE("the second warning from " << f.away() << " m");
    CHECK(f.away() < 45.1f);
}

TEST_CASE("a Locker without pods rams for 20, once") {
    LockerFight f(12.0f);
    f.step();
    f.hit(f.it, "part_pod_L", 70);
    CHECK(f.hit(f.it, "part_pod_R", 70).partBroke);
    CHECK(f.it.disarmed());
    CHECK_FALSE(f.it.dead());
    const float took = f.until([&] { return f.hurt > 0.0f; }, 25.0f);
    MESSAGE("rams you after " << took << " s");
    REQUIRE(took >= 0.0f);
    CHECK(f.hurt == doctest::Approx(20.0f));
    CHECK(f.count(Fx::RobotWarning) == 1);
    f.run(0.5f);
    CHECK(f.hurt == doctest::Approx(20.0f));
    CHECK(f.count(Fx::PodUp) == 0);
    CHECK(f.count(Fx::Rocket) == 0);
}

TEST_CASE("a Locker gets slower with every wheel it loses") {
    const auto pace = [](int gone) {
        LockerFight f(0.0f, {250, 0, 0}, {{350, 0, 0}});
        f.me.alive = false; // nobody to fight
        const char* wheels[] = {"part_wheel_FL", "part_wheel_RR"};
        f.step();
        for (int i = 0; i < gone; ++i) {
            CHECK_FALSE(f.hit(f.it, wheels[i], 30).partBroke);
            CHECK(f.hit(f.it, wheels[i], 10).partBroke);
        }
        f.run(2.0f);
        REQUIRE(f.until([&] { return f.it.mood() == Mood::Working; }, 40.0f) >= 0.0f); // being hit made it look
        CHECK(f.it.chassis()->lost() == gone);
        f.run(8.0f);
        const vec3 from = f.it.position();
        f.run(3.0f);
        return flat(from, f.it.position()) / 3.0f;
    };
    const float whole = pace(0), one = pace(1), two = pace(2);
    MESSAGE("whole " << whole << " m/s, one gone " << one << ", two gone " << two);
    CHECK(whole > 1.0f);
    CHECK(one < 0.95f * whole);
    CHECK(two < 0.95f * one);
    CHECK(two > 0.0f);
}

TEST_CASE("a Locker's core takes two and a half times as much") {
    LockerFight f;
    f.step();
    CHECK(f.it.body().core == doctest::Approx(180.0f));
    CHECK(f.hit(f.it, "weak_core", 40).damage == doctest::Approx(100.0f));
    CHECK(f.hit(f.it, "weak_core", 40).killed); // 200 of 180
    LockerFight body;
    body.step();
    CHECK_FALSE(body.hit(body.it, body.hull(), 170).killed);
    CHECK(body.hit(body.it, body.hull(), 10).killed);
}

TEST_CASE("a Locker's core can be hit from behind, never from the front or the sides") {
    LockerFight f;
    REQUIRE(f.reloads());
    f.run(1.2f); // pods level
    f.physics.sync();
    const vec3 middle = f.it.position(), core = f.core();
    const float faces = yawOf(f.it.facing());
    for (const float metres : {4.0f, 8.0f, 15.0f})
        for (const float side : {-15.0f, 0.0f, 15.0f}) {
            CAPTURE(metres);
            CAPTURE(side);
            const vec3 from = middle - yawForward(faces + math::radians(side)) * metres + vec3(0, 1.17f, 0); // your chest
            CHECK(f.struck(from, glm::normalize(core - from)) == "weak_core");
        }
    const int weak = f.it.body().find("weak_core");
    int hits = 0, bare = 0;
    for (int turn = -6; turn <= 6; ++turn) // from its left through the front to its right
        for (const float down : {0.0f, 0.1f})
            for (float y = 0.4f; y < 1.01f; y += 0.02f)
                for (float x = -0.8f; x < 0.81f; x += 0.05f) {
                    const float a = faces + math::kPi + math::radians(15.0f * static_cast<float>(turn));
                    const vec3 way = glm::normalize(yawForward(a) - vec3(0, down, 0));
                    const RayHit hit = f.physics.raycast(Ray{middle + vec3(0, y, 0) + yawRight(a) * x - way * 6.0f, way}, 12.0f, kLayerRobotPart);
                    const auto* shape = hit ? f.world.tryGet<HitShape>(hit.entity) : nullptr;
                    if (!shape) continue;
                    ++hits;
                    bare += shape->part == weak;
                }
    CHECK(hits > 5000);
    CHECK(bare == 0);
}

TEST_CASE("a Locker comes down and leaves a wreck in its own pieces") {
    for (const bool burst : {false, true}) { // through the hull, or through the core
        CAPTURE(burst);
        LockerFight f;
        f.run(1.0f);
        CHECK(f.hit(f.it, burst ? "weak_core" : f.hull(), 200).killed);
        const float down = f.until([&] { return f.it.finished(); }, 6.0f);
        MESSAGE("a wreck after " << down << " s, " << f.debris() << " loose pieces");
        CHECK(down > 0.5f);
        CHECK(down < 3.6f);
        CHECK(f.debris() >= 2);
        CHECK(f.count(Fx::RobotDown) == 1);
        const vec3 there = f.it.position();
        f.run(2.0f);
        for (auto e : f.world.registry().view<Debris, Transform>()) {
            const vec3 p = f.world.get<Transform>(e).position;
            CHECK(p.y > -0.1f); // on the floor, not in it
            CHECK(p.y < 1.0f);
        }
        CHECK(flat(there, f.it.position()) < 0.01f);
    }
}

TEST_CASE("a Locker's pod comes off as the box it was, not as a bigger one that stands level") {
    LockerFight f;
    f.run(1.0f);
    const int pod = f.part(f.it, "part_pod_L");
    mat4 was(0.0f);
    for (auto [e, h] : f.world.registry().view<HitShape>().each())
        if (h.part == pod) was = f.world.worldMatrix(e);
    REQUIRE(was[3].w == 1.0f);
    f.hit(f.it, "part_pod_L", f.tuning.locker.pod + 5.0f); // no more: it lives on
    int loose = 0;
    for (auto [e, h] : f.world.registry().view<Hanging>().each()) {
        const mat4 now = f.world.worldMatrix(e);
        for (int i = 0; i < 4; ++i) CHECK(glm::length(now[i] - was[i]) < 0.01f);
        ++loose;
    }
    CHECK(loose == 1);
    f.run(4.0f);
    int lying = 0;
    for (auto e : f.world.registry().view<Debris, Transform>()) { // on one of its sides, not on an edge
        const mat3 turn = glm::mat3_cast(f.world.get<Transform>(e).rotation);
        if (std::max({std::abs(turn[0].y), std::abs(turn[1].y), std::abs(turn[2].y)}) > 0.98f) ++lying;
    }
    CHECK(f.debris() == 1);
    CHECK(lying == 1);
}

TEST_CASE("a dead Locker fires nothing more") {
    for (const int left : {0, 3}) { // in the warning, in the sweep
        CAPTURE(left);
        LockerFight f;
        REQUIRE(f.warned());
        if (left == 0) f.run(0.5f);
        else REQUIRE(f.until([&] { return f.count(Fx::Rocket) >= left; }, 3.0f) >= 0.0f);
        CHECK(f.hit(f.it, f.hull(), 200).killed);
        f.step();
        CHECK(f.marks().empty());
        f.run(5.0f);
        CHECK(f.count(Fx::Rocket) == left);
        CHECK(f.count(Fx::RocketBurst) == left); // those on their way go on
        CHECK(f.count(Fx::PodUp) == 1);
        CHECK(f.rockets.all().empty());
    }
}

TEST_CASE("a Locker that has lost you goes to look, then gives up") {
    LockerFight f(22.0f);
    const vec3 seen = f.me.feet;
    REQUIRE(f.until([&] { return f.it.mood() == Mood::Hostile; }, 10.0f) >= 0.0f);
    f.me.feet = {0, 0, 38};
    const float lost = f.until([&] { return f.it.mood() == Mood::Searching; }, 25.0f);
    MESSAGE("lost you after " << lost << " s, " << f.count(Fx::PodUp) << " warnings");
    // A salvo that had begun goes on, with the other pod's and the reload.
    CHECK(lost > f.tuning.robots.loseSightTime - 0.2f);
    CHECK(lost < f.tuning.robots.loseSightTime + (f.count(Fx::PodUp) > 0 ? 11.0f : 0.2f));
    CHECK(f.count(Fx::PodUp) <= 2);
    const int fired = f.count(Fx::Rocket);
    f.run(1.0f); // brakes
    float fastest = 0.0f;
    vec3 before = f.it.position();
    CHECK(f.until([&] {
        fastest = std::max(fastest, flat(before, f.it.position()) / kDt);
        before = f.it.position();
        return flat(f.it.position(), seen) < 2.5f;
    }, 19.0f) >= 0.0f);
    MESSAGE("searches at " << fastest << " m/s");
    CHECK(fastest < 2.3f); // not as fast as it fights
    CHECK(f.until([&] { return f.it.mood() == Mood::Working; }, 25.0f) >= 0.0f);
    CHECK(f.count(Fx::Rocket) == fired);
}

TEST_CASE("a Locker goes to where it hears gunfire") {
    LockerFight f;
    f.me.feet = {0, 0, 38};
    f.run(0.5f);
    CHECK(f.it.mood() == Mood::Working);
    const vec3 shot{297, 0, 8};
    f.ctx.noises.push_back({shot, 180.0f, true});
    f.step();
    CHECK(f.it.mood() == Mood::Searching);
    CHECK(f.until([&] { return flat(f.it.position(), shot) < 2.5f; }, 19.0f) >= 0.0f);
    CHECK(f.until([&] { return f.it.mood() == Mood::Working; }, 25.0f) >= 0.0f);
    CHECK(f.count(Fx::PodUp) == 0);
}

TEST_CASE("a Locker stops firing when you are dead") {
    LockerFight f;
    REQUIRE(f.until([&] { return f.count(Fx::Rocket) >= 3; }, 25.0f) >= 0.0f);
    f.me.alive = false; // in the middle of its salvo
    const int warnings = f.count(Fx::PodUp);
    const float cost = f.hurt;
    const int fired = f.count(Fx::Rocket);
    CHECK(fired < 9 * warnings); // some have not left yet, and now they won't
    f.step();
    for (const Rocket& r : f.marks()) CHECK(r.state == Rocket::State::Flying);
    f.run(13.5f);
    CHECK(f.count(Fx::PodUp) == warnings);
    CHECK(f.count(Fx::Rocket) == fired);
    CHECK(f.hurt == cost);
    CHECK(f.it.mood() != Mood::Hostile);
}

TEST_CASE("Lockers take turns with the others: no more than two attacks start in a second") {
    Floor f;
    f.me.feet = {300, 0, 0};
    f.add(RobotKind::Locker, {272, 0, -8}, kEast, kFloor);
    f.add(RobotKind::Locker, {274, 0, 10}, kEast, kFloor);
    f.add(RobotKind::Drover, {318, 0, 6}, -kEast, kFloor);
    for (const float z : {-12.0f, -8.0f}) f.add(RobotKind::Picker, {312, 0, z}, -kEast, kFloor);
    f.run(25.0f);
    std::vector<float> starts;
    for (const auto& [t, e] : f.log)
        if (e == Fx::PodUp || e == Fx::PulseCharge || e == Fx::BarrelsSpin || e == Fx::LarkWarning) starts.push_back(t);
    MESSAGE(starts.size() << " attacks in 25 s, " << f.count(Fx::PodUp) << " of them the Lockers'");
    CHECK(f.count(Fx::PodUp) >= 4);
    CHECK(starts.size() > 12);
    for (size_t i = 2; i < starts.size(); ++i) CHECK(starts[i] - starts[i - 2] > 0.99f);
}

// --- In the game itself -----------------------------------------------------------------------

namespace {
struct Whole {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    std::vector<FxEvent> fx;

    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            sim.look(vec2(0.0f), false, kDt);
            sim.step({}, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
            fx.insert(fx.end(), sim.fx.begin(), sim.fx.end());
            sim.fx.clear();
            sim.marks.clear();
        }
    }
    Robot* locker() const {
        for (const auto& r : sim.robots())
            if (r->kind() == RobotKind::Locker) return r.get();
        return nullptr;
    }
    int count(Fx f) const {
        return static_cast<int>(std::count_if(fx.begin(), fx.end(), [&](const FxEvent& e) { return e.type == f; }));
    }
    // Steps until something is true, or -1.
    int until(const std::function<bool()>& done, int limit) {
        for (int i = 0; i < limit; ++i) {
            if (done()) return i;
            step();
        }
        return -1;
    }
};
} // namespace

TEST_CASE("sim: the Locker fires at you, comes back after its wreck, and starting over takes its rockets away") {
    Whole g;
    g.sim.start(wl::Area::Locker);
    const vec3 lane{-30, 0, -66}; // down the middle of it, where the Locker looks
    g.sim.motor().teleport(lane);
    REQUIRE(g.locker());
    REQUIRE(g.until([&] { return g.count(Fx::PodUp) > 0; }, 60 * 30) >= 0);
    CHECK(g.sim.rockets().all().size() == 9);
    g.sim.restart();
    CHECK(g.sim.rockets().all().empty());
    g.fx.clear();
    g.step(60);
    CHECK(g.count(Fx::Rocket) == 0); // nor does the old one fire on
    CHECK(g.sim.health() == doctest::Approx(100.0f));

    g.sim.motor().teleport(lane);
    REQUIRE(g.until([&] { return g.sim.health() < 100.0f; }, 60 * 40) >= 0);
    MESSAGE("first hurt for " << 100.0f - g.sim.health());
    CHECK((100.0f - g.sim.health() == doctest::Approx(14.0f) || 100.0f - g.sim.health() == doctest::Approx(28.0f)));
    CHECK(g.count(Fx::PodUp) >= 1);
    CHECK(g.count(Fx::Rocket) >= 1);
    CHECK(g.count(Fx::RocketBurst) >= 1);
    CHECK(g.count(Fx::PlayerHit) >= 1);

    g.sim.motor().teleport({-54, 0, 17}); // out of all this
    Robot* old = g.locker();
    REQUIRE(old);
    const int id = old->id(), core = old->body().find("weak_core");
    REQUIRE(core >= 0);
    CHECK(old->hit(g.sim.context(), kNullEntity, core, 100, 1.0f, old->position() + vec3(0, 0.6f, 0), {1, 0, 0}).killed);
    REQUIRE(g.until([&] { return g.locker() && g.locker()->finished(); }, 60 * 5) >= 0);
    CHECK(g.locker()->id() == id);
    const int back = g.until([&] { return g.locker() && g.locker()->id() != id; }, 60 * 15);
    MESSAGE("back " << static_cast<float>(back) * kDt << " s after it lay still");
    CHECK(static_cast<float>(back) * kDt == doctest::Approx(10.0f).epsilon(0.02));
    CHECK_FALSE(g.locker()->dead());
    CHECK(g.locker()->mood() == Mood::Working);
    CHECK(g.sim.rockets().all().empty());
}
