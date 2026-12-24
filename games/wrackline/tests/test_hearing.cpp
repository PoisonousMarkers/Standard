// What machines hear and what they do about it: the sounds of the yard, broken things, decoy bells
// and the fight that goes on too long.
#include "Fight.h"
#include "Sim.h"

namespace wl {

namespace {
// The yard with everything the robots hear going through Hearing, as in the game.
struct Loud : Fight {
    HearingTuning& t = tuning.hearing;
    Hearing hearing{tuning.hearing};
    std::function<bool(const Robot&)> awake = [](const Robot&) { return true; };
    std::vector<Noise> last; // what the first robot heard

    explicit Loud(bool rules = true) { hearing.setRules(rules); }
    void step() {
        past.push_back(me);
        if (past.size() > 16) past.pop_front();
        ctx.player = me;
        ctx.playerThen = past.front();
        ctx.time = time;
        hearing.step(ctx, robots, awake, kDt);
        for (size_t i = 0; i < robots.size(); ++i) {
            ctx.noises = hearing.heardBy(*robots[i]);
            if (i == 0) last = ctx.noises;
            robots[i]->step(ctx, kDt);
        }
        for (const FxEvent& e : fx) log.push_back({time, e.type});
        fx.clear();
        nav.step(kDt);
        physics.step(kDt);
        me.feet += me.velocity * kDt;
        time += kDt;
    }
    void run(float seconds) {
        for (float s = 0.0f; s < seconds - 0.5f * kDt; s += kDt) step();
    }
    float until(const std::function<bool()>& done, float limit) {
        for (float s = 0.0f; s < limit; s += kDt) {
            if (done()) return s;
            step();
        }
        return -1.0f;
    }
    Robot& drover(const vec3& at = {-33, 0, -13}) { return add(RobotKind::Drover, at, 0.0f, yard.pen, yard.penRoute); }
    void shot(const vec3& at, float metres = 180.0f) { hearing.make(Sound::Gunfire, at, metres); }
    // A shot every `every` seconds.
    void fight(const vec3& at, float seconds, float every = 1.0f, float metres = 180.0f) {
        for (float s = 0.0f; s < seconds - 0.5f * kDt; s += every) {
            shot(at, metres);
            run(every);
        }
    }
};

const vec3 kFar{0, 0, 60}; // of no interest to anyone

struct Game {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    int notices = 0;

    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            sim.look(vec2(0.0f), in.fireHeld, kDt);
            sim.step(in, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
            for (const FxEvent& e : sim.fx) notices += e.type == Fx::RobotNotice;
            sim.fx.clear();
            sim.marks.clear();
            in.firePressed = in.jumpPressed = false;
        }
    }
    const Robot& robot(RobotKind k) {
        for (const auto& r : sim.robots())
            if (r->kind() == k) return *r;
        FAIL("no such robot");
        return *sim.robots().front();
    }
};
} // namespace

// --- Without the rules ----------------------------------------------------------------------

TEST_CASE("hearing: without the rules it only passes your own noise on") {
    Loud f(false);
    Robot& d = f.drover();
    Robot& b = f.add(RobotKind::Board, {-30, 0, -10}, 0.0f, f.yard.pen);
    f.hearing.make(Sound::Body, {1, 0, 2}, 18.0f);
    f.hearing.make(Sound::Gunfire, {3, 0, 4}, 180.0f);
    CHECK(f.hearing.heardBy(d).empty()); // not before the next step
    f.hearing.step(f.ctx, f.robots, f.awake, kDt);
    for (const Robot* r : {&d, &b}) {
        const std::vector<Noise> heard = f.hearing.heardBy(*r);
        REQUIRE(heard.size() == 2);
        CHECK(heard[0].position == vec3(1, 0, 2));
        CHECK(heard[0].radius == 18.0f);
        CHECK_FALSE(heard[0].gunfire);
        CHECK(heard[1].position == vec3(3, 0, 4));
        CHECK(heard[1].radius == 180.0f);
        CHECK(heard[1].gunfire);
    }
    CHECK(f.hearing.loudest() == 180.0f);
    f.hearing.step(f.ctx, f.robots, f.awake, kDt);
    CHECK(f.hearing.heardBy(d).empty());
    CHECK(f.hearing.loudest() == 0.0f);
    // Nothing else reaches anyone.
    f.hearing.start(Sound::Winch, {-30, 0, -13});
    f.hearing.start(Sound::DecoyBell, {-30, 0, -13}, 5.0f);
    f.hearing.broke({-30, 0, -13});
    f.run(1.0f);
    CHECK(d.mood() == Mood::Working);
    CHECK(f.hearing.errands().empty());
    CHECK(f.hearing.loudest() == 0.0f);
    f.fight({-27, 0, -18}, 40.0f);
    CHECK(f.hearing.fightTime() == 0.0f);
}

TEST_CASE("hearing: without the rules every robot does exactly what it did before") {
    const auto play = [](bool through) {
        Loud f(false);
        for (const vec3& at : {vec3(-33, 0, -13), vec3(-44, 0, -5)}) f.drover(at);
        f.add(RobotKind::Lark, {-40, 7.5f, -10}, 0.0f, f.yard.pen);
        f.add(RobotKind::Picker, {-45, 0, -18}, 0.0f, f.yard.pen, f.yard.penRoute);
        std::vector<vec3> places;
        for (int i = 0; i < 900; ++i) {
            const Noise n{{-27, 0, -18}, i % 200 == 150 ? 180.0f : 18.0f, i % 200 == 150, i % 200 == 150 ? Sound::Gunfire : Sound::Body};
            const bool now = i % 200 == 150 || i % 30 == 7;
            if (through) {
                if (now) f.hearing.make(n.kind, n.position, n.radius);
                f.step();
            } else {
                if (now) f.ctx.noises.push_back(n);
                f.Fight::step();
            }
            for (const auto& r : f.robots) places.push_back(r->position());
        }
        return places;
    };
    CHECK(play(true) == play(false));
}

// --- Sounds ---------------------------------------------------------------------------------

TEST_CASE("hearing: every sound has its distance, length and name") {
    HearingTuning t;
    Hearing h(t);
    CHECK(h.distance(Sound::Winch) == 120.0f);
    CHECK(h.distance(Sound::SupplyCase) == 15.0f);
    CHECK(h.distance(Sound::BellBuoy) == 200.0f);
    CHECK(h.distance(Sound::DecoyBell) == t.decoyBell);
    CHECK(h.distance(Sound::Breakage) == t.breakage);
    CHECK(h.distance(Sound::Blast) == t.blast);
    CHECK(h.distance(Sound::Tin) == t.tin);
    CHECK(h.distance(Sound::Body) == 0.0f);
    CHECK(h.distance(Sound::Gunfire) == 0.0f);
    CHECK(h.length(Sound::Winch) == 40.0f);
    CHECK(h.length(Sound::SupplyCase) == 3.0f);
    CHECK(h.length(Sound::BellBuoy) == 45.0f);
    for (const Sound s : {Sound::Body, Sound::Gunfire, Sound::DecoyBell, Sound::Breakage, Sound::Blast, Sound::Tin}) CHECK(h.length(s) == 0.0f);
    const char* names[] = {"Steps", "Gunfire", "Winch", "Supply case", "Bell buoy", "Decoy bell", "Broken thing", "Blast", "Tin"};
    for (int i = 0; i < static_cast<int>(Sound::Count); ++i) CHECK(std::string(soundName(static_cast<Sound>(i))) == names[i]);
}

TEST_CASE("hearing: a long sound ends by itself, or when it is stopped") {
    Loud f;
    const int crate = f.hearing.start(Sound::SupplyCase, kFar), winch = f.hearing.start(Sound::Winch, kFar), bell = f.hearing.start(Sound::DecoyBell, kFar, 1.0f);
    CHECK(crate != winch);
    CHECK(f.hearing.sources().size() == 3);
    f.run(0.9f);
    CHECK(f.hearing.sounding(bell));
    f.run(0.2f);
    CHECK_FALSE(f.hearing.sounding(bell));
    f.run(1.8f);
    CHECK(f.hearing.sounding(crate));
    f.run(0.2f);
    CHECK_FALSE(f.hearing.sounding(crate));
    CHECK(f.hearing.sounding(winch));
    f.hearing.stop(winch);
    CHECK_FALSE(f.hearing.sounding(winch));
    CHECK(f.hearing.sources().empty());
}

TEST_CASE("hearing: only your own sounds count for the screen") {
    Loud f;
    f.hearing.start(Sound::BellBuoy, kFar);
    f.hearing.make(Sound::Body, kFar, 18.0f);
    f.step();
    CHECK(f.hearing.loudest() == 18.0f);
    f.step();
    CHECK(f.hearing.loudest() == 0.0f);
    f.hearing.make(Sound::Blast, kFar);
    f.step();
    CHECK(f.hearing.loudest() == f.t.blast);
}

TEST_CASE("hearing: a winch carries as far as it should and not a metre more") {
    for (const float share : {119.0f / 120.0f, 121.0f / 120.0f}) {
        CAPTURE(share);
        Loud f;
        f.t.winch = 60.0f; // the range is not long enough for all of it
        Robot& d = f.add(RobotKind::Drover, {-45, 0, -35}, kEast, kOpen);
        f.hearing.start(Sound::Winch, {-45.0f + 60.0f * share, 0, -35});
        f.run(0.5f);
        CHECK(d.mood() == (share < 1.0f ? Mood::Curious : Mood::Working));
    }
}

TEST_CASE("hearing: a Drover looks at a supply case, gives up and goes back to its route") {
    Loud f;
    Robot& d = f.drover();
    const vec3 at{-27, 0, -18};
    f.hearing.start(Sound::SupplyCase, at);
    f.step();
    CHECK(d.mood() == Mood::Curious);
    CHECK(f.until([&] { return flat(d.position(), at) < 2.0f; }, 8.0f) > 0.0f);
    const float back = f.until([&] { return d.mood() == Mood::Working; }, 15.0f);
    REQUIRE(back >= 0.0f);
    MESSAGE("back at work " << f.time - 3.0f << " s after it fell silent");
    CHECK(f.time - 3.0f > 6.0f);
    CHECK(f.time - 3.0f < 8.2f);
    CHECK(f.count(Fx::RobotNotice) == 1);
    CHECK(f.until([&] {
              return std::any_of(f.yard.penRoute.begin(), f.yard.penRoute.end(), [&](const vec3& p) { return flat(p, d.position()) < 0.95f; });
          }, 20.0f) >= 0.0f);
}

TEST_CASE("hearing: it stays with a sound for as long as that goes on") {
    for (const RobotKind kind : {RobotKind::Drover, RobotKind::Picker, RobotKind::Lark}) {
        Loud f;
        const bool flies = kind == RobotKind::Lark;
        Robot& r = f.add(kind, {-33, flies ? 7.5f : 0.0f, -13}, 0.0f, f.yard.pen, flies ? std::vector<vec3>{} : f.yard.penRoute);
        INFO(std::string(robotName(kind)));
        const vec3 at{-27, 0, -18};
        const int winch = f.hearing.start(Sound::Winch, at);
        const float came = f.until([&] { return flat(r.position(), at) < (flies ? 12.0f : 2.0f); }, 10.0f);
        CHECK(came >= 0.0f);
        MESSAGE(std::string(robotName(kind)) << " came after " << came << " s");
        f.run(3.0f);
        float furthest = 0.0f;
        while (f.hearing.sounding(winch)) {
            f.step();
            furthest = std::max(furthest, flat(r.position(), at));
            CHECK_UNARY(r.mood() == Mood::Curious);
        }
        CHECK(furthest < (flies ? 13.0f : 2.0f));
        CHECK(f.count(Fx::RobotNotice) == 1);
        CHECK(f.until([&] { return r.mood() == Mood::Working; }, 10.0f) >= 0.0f);
    }
}

TEST_CASE("hearing: a blast draws the calm ones and a fighting one stays") {
    Loud f;
    Robot& calm = f.drover();
    Robot& fights = f.add(RobotKind::Drover, {-45, 0, -35}, kEast, kOpen);
    f.me.feet = {-28, 0, -35};
    REQUIRE(f.until([&] { return fights.mood() == Mood::Hostile; }, 5.0f) >= 0.0f);
    f.me.feet = {0, 0, 38};
    f.run(2.0f);
    REQUIRE(calm.mood() == Mood::Working);
    f.hearing.make(Sound::Blast, {-30, 0, -20});
    f.hearing.start(Sound::Winch, {-30, 0, -20}, 1.0f);
    f.run(0.5f);
    CHECK(calm.mood() == Mood::Curious);
    CHECK(fights.mood() == Mood::Hostile);
}

TEST_CASE("hearing: steps and gunfire do what they always did") {
    Loud f;
    Robot& d = f.drover();
    f.hearing.make(Sound::Body, {-27, 0, -18}, 5.0f);
    f.step();
    CHECK(d.mood() == Mood::Working);
    f.hearing.make(Sound::Body, {-27, 0, -18}, 18.0f);
    f.step();
    CHECK(d.mood() == Mood::Curious);
    f.shot({-27, 0, -18});
    f.step();
    CHECK(d.mood() == Mood::Searching);
}

TEST_CASE("hearing: a Lark flies to where a shot was") {
    for (const bool rules : {true, false}) {
        CAPTURE(rules);
        Loud f(rules);
        Robot& l = f.add(RobotKind::Lark, {22, 7.5f, 6}, 0.0f, f.yard.arena);
        const vec3 at{54, 0, -26};
        f.run(8.0f); // it has seen nobody for longer than it remembers
        f.shot(at);
        f.step();
        f.step();
        CHECK(l.mood() == Mood::Curious);
        const float away = flat(l.position(), at);
        f.run(5.0f);
        CHECK(flat(l.position(), at) < away - 8.0f);
        CHECK(f.until([&] { return l.mood() == Mood::Working; }, 10.0f) >= 0.0f);
        CHECK(f.count(Fx::RobotNotice) == 1);
    }
}

TEST_CASE("hearing: a Drover without its mast is deaf") {
    Loud f;
    Robot& d = f.drover();
    CHECK(d.hears());
    CHECK(f.hit(d, "part_mast", 45).partBroke);
    CHECK_FALSE(d.hears());
    REQUIRE(f.until([&] { return d.mood() == Mood::Working; }, 30.0f) >= 0.0f);
    const vec3 at{-27, 0, -18};
    f.hearing.start(Sound::Winch, at);
    f.hearing.start(Sound::DecoyBell, at, 5.0f);
    f.hearing.broke(at);
    f.shot(at);
    f.run(1.0f);
    CHECK(d.mood() == Mood::Working);
    CHECK(f.hearing.errands().empty());
    CHECK_FALSE(d.attend(f.ctx, at));
}

TEST_CASE("hearing: what does not move or is dead minds nothing") {
    Loud f;
    for (const RobotKind k : {RobotKind::Board, RobotKind::RackPlate, RobotKind::Dummy}) CHECK_FALSE(f.add(k, {-40, 0, -35}, 0.0f, kOpen).attend(f.ctx, {-30, 0, -35}));
    Robot& d = f.drover();
    f.hit(d, "weak_vent", 1000);
    REQUIRE(d.dead());
    CHECK_FALSE(d.hears());
    CHECK_FALSE(d.attend(f.ctx, {-30, 0, -35}));
    Robot& l = f.add(RobotKind::Lark, {-40, 7.5f, -10}, 0.0f, f.yard.pen);
    CHECK(l.hears());
    f.hit(l, "part_fan_L", 40);
    CHECK_FALSE(l.hears());
}

// --- The decoy bell --------------------------------------------------------------------------

TEST_CASE("hearing: a bell comes before steps, gunfire and everything else") {
    Loud f;
    Robot& d = f.drover();
    const vec3 bell{-44, 0, -20}, me{-27, 0, -5};
    f.hearing.start(Sound::DecoyBell, bell, 12.0f);
    f.hearing.start(Sound::Winch, me);
    for (float t = 0.0f; t < 11.5f; t += kDt) {
        f.hearing.make(Sound::Body, me, 30.0f);
        if (std::fmod(t, 1.0f) < kDt) f.shot(me);
        f.step();
        CHECK_UNARY(f.last.empty());
        CHECK_UNARY(d.mood() == Mood::Curious);
    }
    CHECK(flat(d.position(), bell) < 2.0f);
    CHECK(f.count(Fx::RobotNotice) == 1);
    CHECK(f.hearing.errands().empty());
    f.run(1.0f);
    f.hearing.make(Sound::Body, me, 30.0f); // it is over: the rest counts again
    f.step();
    CHECK(f.last.size() == 1);
}

TEST_CASE("hearing: the nearest bell wins, and one out of earshot changes nothing") {
    Loud f;
    Robot& d = f.drover();
    const vec3 close{-28, 0, -20}, other{-48, 0, -4};
    f.hearing.start(Sound::DecoyBell, other, 12.0f);
    f.hearing.start(Sound::DecoyBell, close, 12.0f);
    f.run(8.0f);
    CHECK(flat(d.position(), close) < 2.0f);
    f.hearing.clear();
    f.t.decoyBell = 5.0f;
    f.hearing.start(Sound::DecoyBell, other, 12.0f);
    f.shot(close);
    f.step();
    CHECK(f.last.size() == 1);
    CHECK(d.mood() == Mood::Searching);
}

TEST_CASE("hearing: a bell takes a hostile Drover that lost you, not one that sees you") {
    for (const float takes : {1.0f, 101.0f}) {
        CAPTURE(takes);
        Loud f;
        f.t.bellTakesAfter = takes;
        Robot& d = f.add(RobotKind::Drover, {-20, 0, -35}, kEast, kOpen);
        f.me.feet = {-4, 0, -35};
        REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 5.0f) >= 0.0f);
        const vec3 at{-45, 0, -35};
        f.hearing.start(Sound::DecoyBell, at, 30.0f);
        for (float t = 0.0f; t < 6.0f; t += kDt) {
            f.step();
            CHECK_UNARY(d.mood() == Mood::Hostile);
        }
        CHECK(d.bursts() >= 2);
        f.me.feet = {0, 0, 38};
        f.run(0.8f);
        CHECK(d.mood() == Mood::Hostile);
        const float left = f.until([&] { return d.mood() == Mood::Searching; }, 10.0f);
        MESSAGE("left you " << left + 0.8f << " s after it lost you");
        REQUIRE(left >= 0.0f);
        if (takes > 100.0f) {
            CHECK(left + 0.8f == doctest::Approx(6.0f).epsilon(0.03)); // when it would have given up anyway
            continue;
        }
        CHECK(left < 2.5f); // a burst it has begun it finishes
        const size_t shots = f.shots.size();
        CHECK(f.until([&] { return flat(d.position(), at) < 3.0f; }, 15.0f) >= 0.0f);
        CHECK(f.shots.size() == shots);
        // And it still sees.
        f.me.feet = {-32, 0, -35};
        CHECK(f.until([&] { return d.mood() == Mood::Hostile; }, 8.0f) >= 0.0f);
    }
}

TEST_CASE("hearing: a Picker and a Lark that lost you go to a bell too") {
    for (const RobotKind kind : {RobotKind::Picker, RobotKind::Lark}) {
        INFO(std::string(robotName(kind)));
        Loud f;
        const bool flies = kind == RobotKind::Lark;
        Robot& r = f.add(kind, {-15, flies ? 7.5f : 0.0f, -35}, kEast, Zone{{-60, -45}, {40, -25}});
        f.me.feet = {2, 0, -35};
        REQUIRE(f.until([&] { return r.mood() == Mood::Hostile; }, 5.0f) >= 0.0f);
        const vec3 at{-40, 0, -35};
        f.hearing.start(Sound::DecoyBell, at, 30.0f);
        for (float t = 0.0f; t < 4.0f; t += kDt) {
            f.step();
            CHECK_UNARY(r.mood() == Mood::Hostile);
        }
        f.me.feet = {0, 0, 38};
        const float left = f.until([&] { return r.mood() == Mood::Curious; }, 12.0f);
        MESSAGE(std::string(robotName(kind)) << " left you after " << left << " s");
        REQUIRE(left >= 0.0f);
        CHECK(f.until([&] { return flat(r.position(), at) < (flies ? 12.0f : 1.5f); }, 18.0f) >= 0.0f);
        CHECK(r.mood() == Mood::Curious);
    }
}

// --- Distract --------------------------------------------------------------------------------

TEST_CASE("hearing: only the nearest machine leaves its route for a broken thing") {
    Loud f;
    Robot& near = f.drover({-34.3f, 0, -21.7f});
    Robot& far = f.drover({-44, 0, -5});
    const vec3 at{-26, 0, -25};
    f.hearing.broke(at);
    f.step();
    REQUIRE(f.hearing.errands().size() == 1);
    CHECK(f.hearing.errands()[0].robot == near.id());
    CHECK(near.mood() == Mood::Curious);
    // Steps elsewhere do not turn it round.
    float left = 0.0f;
    while (!f.hearing.errands().empty() && left < 20.0f) {
        f.hearing.make(Sound::Body, near.position() + vec3(0, 0, 12), 18.0f);
        f.step();
        left += kDt;
    }
    MESSAGE("there after " << left << " s");
    CHECK(flat(near.position(), at) < 3.1f);
    CHECK(f.count(Fx::RobotNotice) <= 2); // the other one may have heard the steps
    CHECK(f.until([&] { return near.mood() == Mood::Working && far.mood() == Mood::Working; }, 10.0f) >= 0.0f);
}

TEST_CASE("hearing: it goes on for longer than it would for a sound") {
    Loud f;
    Robot& d = f.drover({-49.5f, 0, -4});
    const vec3 at{-24, 0, -26};
    f.hearing.broke(at);
    const float there = f.until([&] { return f.hearing.errands().empty() && f.time > 0.1f; }, 45.0f);
    const float worst = flat(d.position(), at);
    MESSAGE("there after " << there << " s, " << worst << " m away");
    CHECK(there > 10.0f);
    CHECK(worst < 3.1f);
    CHECK(f.until([&] { return d.mood() == Mood::Working; }, 10.0f) == doctest::Approx(7.0f).epsilon(0.05));
}

TEST_CASE("hearing: a broken thing it can't get to does not hold it for ever") {
    SUBCASE("outside its ground") {
        Loud f;
        Robot& d = f.drover();
        f.hearing.broke({-10, 0, -13});
        const float gaveUp = f.until([&] { return f.hearing.errands().empty() && f.time > 0.1f; }, 45.0f);
        MESSAGE("gave up after " << gaveUp << " s at x " << d.position().x);
        CHECK(gaveUp > 3.0f);
        CHECK(gaveUp < 15.0f);
        CHECK(d.position().x > -27.0f);
        CHECK(f.until([&] { return d.mood() == Mood::Working; }, 10.0f) >= 0.0f);
    }
    SUBCASE("or when its time is up") {
        Loud f;
        f.t.errandLimit = 2.0f;
        f.drover();
        f.hearing.broke({-48, 0, -24});
        f.run(1.9f);
        CHECK(f.hearing.errands().size() == 1);
        f.run(0.2f);
        CHECK(f.hearing.errands().empty());
    }
}

TEST_CASE("hearing: a Picker and a Lark run the same errand") {
    for (const RobotKind kind : {RobotKind::Picker, RobotKind::Lark}) {
        INFO(std::string(robotName(kind)));
        Loud f;
        const bool flies = kind == RobotKind::Lark;
        Robot& r = f.add(kind, {24, flies ? 7.5f : 0.0f, -10}, 0.0f, f.yard.arena);
        const vec3 at{52, 0, 7};
        f.hearing.broke(at);
        const float there = f.until([&] { return f.hearing.errands().empty() && f.time > 0.1f; }, 40.0f);
        MESSAGE(std::string(robotName(kind)) << " there after " << there << " s");
        CHECK(there > 0.0f);
        CHECK(flat(r.position(), at) < (flies ? 12.1f : 3.1f));
        CHECK(f.count(Fx::RobotNotice) == 1);
        CHECK(f.until([&] { return r.mood() == Mood::Working; }, 10.0f) >= 0.0f);
    }
}

TEST_CASE("hearing: gunfire, a bell or the sight of you ends an errand") {
    const vec3 at{-48, 0, -24};
    Loud f;
    Robot& d = f.drover();
    f.hearing.broke(at);
    f.run(1.0f);
    REQUIRE(f.hearing.errands().size() == 1);
    SUBCASE("gunfire") {
        const vec3 shot{-26, 0, -4};
        f.shot(shot);
        f.step();
        CHECK(f.hearing.errands().empty());
        CHECK(d.mood() == Mood::Searching);
        f.run(5.0f);
        CHECK(flat(d.position(), shot) < 4.0f);
    }
    SUBCASE("a shot it does not hear") {
        f.shot({-26, 0, -4}, 3.0f);
        f.step();
        CHECK(f.hearing.errands().size() == 1);
    }
    SUBCASE("a bell") {
        f.hearing.start(Sound::DecoyBell, {-26, 0, -4}, 5.0f);
        f.step();
        CHECK(f.hearing.errands().empty());
        CHECK(d.mood() == Mood::Curious);
    }
    SUBCASE("not a winch, a blast or steps") {
        const vec3 other{-26, 0, -4};
        f.hearing.start(Sound::Winch, other);
        f.hearing.make(Sound::Blast, other);
        f.hearing.make(Sound::Body, other, 30.0f);
        f.step();
        CHECK(f.hearing.errands().size() == 1);
        CHECK(f.last.empty());
        CHECK(f.until([&] { return flat(d.position(), at) < 3.1f; }, 20.0f) >= 0.0f);
        CHECK(f.until([&] { return flat(d.position(), other) < 2.5f; }, 25.0f) >= 0.0f); // then the winch
    }
    SUBCASE("you") {
        f.me.feet = d.position() + vec3(4, 0, 0);
        CHECK(f.until([&] { return d.mood() == Mood::Hostile; }, 5.0f) >= 0.0f);
        f.step();
        CHECK(f.hearing.errands().empty());
    }
}

TEST_CASE("hearing: nobody comes for a broken thing out of reach, or when they are after you") {
    Loud f;
    Robot& d = f.drover();
    SUBCASE("too far") {
        f.t.breakage = 10.0f;
        f.hearing.broke({-46, 0, -13});
        f.step();
        CHECK(f.hearing.errands().empty());
        f.t.breakage = 60.0f; // and it is forgotten, not kept
        f.step();
        CHECK(f.hearing.errands().empty());
    }
    SUBCASE("asleep") {
        f.awake = [](const Robot&) { return false; };
        f.hearing.broke({-40, 0, -13});
        f.step();
        CHECK(d.mood() == Mood::Working);
    }
    SUBCASE("searching") {
        d.alert(f.ctx, {-30, 0, -20});
        f.hearing.broke({-40, 0, -13});
        f.step();
        CHECK(f.hearing.errands().empty());
    }
    SUBCASE("one is on its way already") {
        f.hearing.broke({-46, 0, -20});
        f.step();
        f.hearing.broke({-30, 0, -20});
        f.step();
        REQUIRE(f.hearing.errands().size() == 1);
        CHECK(f.hearing.errands()[0].at.x == -46.0f);
    }
}

TEST_CASE("hearing: a robot that is gone while on an errand is no trouble") {
    Loud f;
    Robot& d = f.drover();
    f.drover({-44, 0, -5});
    f.hearing.broke({-26, 0, -25});
    f.step();
    REQUIRE(f.hearing.errands().size() == 1);
    REQUIRE(f.hearing.errands()[0].robot == d.id());
    SUBCASE("shot") {
        f.hit(d, "weak_vent", 1000);
        REQUIRE(d.dead());
    }
    SUBCASE("taken away") {
        f.robots.front()->remove(f.ctx);
        f.robots.erase(f.robots.begin());
    }
    f.run(1.0f);
    CHECK(f.hearing.errands().empty());
}

// --- Escalate --------------------------------------------------------------------------------

TEST_CASE("hearing: a fight lasts from its first shot to its last") {
    Loud f;
    CHECK(f.hearing.fightTime() == 0.0f);
    f.shot(kFar);
    f.run(9.9f);
    f.shot(kFar);
    f.run(5.0f);
    f.shot(kFar);
    f.run(9.9f);
    CHECK(f.hearing.fightTime() == doctest::Approx(14.9f).epsilon(0.01));
    CHECK_FALSE(f.hearing.longFight());
    f.run(0.3f);
    CHECK(f.hearing.fightTime() == 0.0f);
    f.fight(kFar, 30.0f, 5.0f);
    CHECK_FALSE(f.hearing.longFight()); // 25 s so far
    f.shot(kFar);
    f.step();
    CHECK(f.hearing.longFight());
    f.run(10.2f);
    CHECK_FALSE(f.hearing.longFight());
}

TEST_CASE("hearing: a Bulwark ignores a shot and comes when the fight goes on") {
    Loud f;
    f.widen();
    Robot& near = f.add(RobotKind::Bulwark, f.yard.heavyRoute[0], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
    Robot& far = f.add(RobotKind::Bulwark, f.yard.heavyRoute[2], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
    const vec3 here{45, 0, -10};
    f.shot(here);
    f.run(1.0f);
    CHECK(near.mood() == Mood::Working);
    f.fight(here, 28.0f);
    CHECK(near.mood() == Mood::Working);
    CHECK(far.mood() == Mood::Working);
    f.fight(here, 3.0f);
    CHECK(f.hearing.longFight());
    CHECK((near.mood() == Mood::Working) != (far.mood() == Mood::Working)); // one of them
    Robot& comes = near.mood() == Mood::Working ? far : near;
    Robot& stays = &comes == &near ? far : near;
    const float before = flat(comes.position(), here);
    f.fight(here, 25.0f);
    MESSAGE("came from " << before << " to " << flat(comes.position(), here) << " m");
    CHECK(flat(comes.position(), here) < before - 10.0f);
    CHECK(comes.mood() == Mood::Searching); // it hears the shots now
    CHECK(stays.mood() == Mood::Working);
    f.run(10.2f);
    CHECK_FALSE(f.hearing.longFight());
    CHECK(f.until([&] { return comes.mood() == Mood::Working; }, 60.0f) >= 0.0f);
    f.shot(here); // a new fight: one shot is nothing again
    f.run(1.0f);
    CHECK(comes.mood() == Mood::Working);
}

TEST_CASE("hearing: how many heavy machines come, and how far they hear") {
    for (const int heavies : {0, 2}) {
        CAPTURE(heavies);
        Loud f;
        f.widen();
        f.t.heavies = heavies;
        f.t.fightLong = 2.0f;
        for (size_t i = 0; i < 3; ++i) f.add(RobotKind::Bulwark, f.yard.heavyRoute[i], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
        f.fight({45, 0, -10}, 4.0f);
        const auto called = std::count_if(f.robots.begin(), f.robots.end(), [](const auto& r) { return r->mood() != Mood::Working; });
        CHECK(called == heavies);
    }
    Loud f;
    f.widen();
    f.t.fightLong = 2.0f;
    Robot& b = f.add(RobotKind::Bulwark, f.yard.heavyRoute[0], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
    f.fight({45, 0, -10}, 4.0f, 1.0f, 40.0f); // out of earshot
    CHECK(f.hearing.longFight());
    CHECK(b.mood() == Mood::Working);
}

TEST_CASE("hearing: close by, a Bulwark minds a shot like any other sound") {
    Loud f;
    f.widen();
    Robot& b = f.add(RobotKind::Bulwark, f.yard.heavyRoute[0], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
    f.shot(b.position() + vec3(-29, 0, 0));
    f.step();
    REQUIRE(f.last.size() == 1);
    CHECK_FALSE(f.last[0].gunfire);
    CHECK(b.mood() == Mood::Curious);
    f.shot(b.position() + vec3(-31, 0, 0));
    f.step();
    CHECK(f.last.empty());
}

TEST_CASE("hearing: a Bulwark that sleeps in the next area comes too") {
    Loud f;
    f.widen();
    f.awake = [](const Robot&) { return false; };
    f.t.fightLong = 2.0f;
    Robot& b = f.add(RobotKind::Bulwark, f.yard.heavyRoute[0], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
    f.fight({45, 0, -10}, 4.0f);
    CHECK(b.mood() != Mood::Working);
    REQUIRE(f.hearing.errands().size() == 1);
    f.shot({20, 0, -10}); // follows the fight
    f.step();
    CHECK(f.hearing.errands()[0].at.x == 20.0f);
}

TEST_CASE("hearing: one shot can bring only the nearest") {
    for (const int brings : {0, 1, 2}) {
        CAPTURE(brings);
        Loud f;
        f.t.shotBrings = brings;
        f.drover({-49.5f, 0, -13});
        f.add(RobotKind::Lark, {-40, 7.5f, -13}, 0.0f, f.yard.pen);
        f.add(RobotKind::Picker, {-34, 0, -13}, 0.0f, f.yard.pen);
        f.shot({-26, 0, -13});
        f.step();
        CHECK(f.robots[2]->mood() == Mood::Curious);
        CHECK(f.robots[1]->mood() == (brings == 1 ? Mood::Working : Mood::Curious));
        CHECK(f.robots[0]->mood() == (brings == 0 ? Mood::Searching : Mood::Working));
    }
}

TEST_CASE("hearing: clear forgets everything") {
    Loud f;
    f.t.fightLong = 1.0f;
    f.drover();
    f.hearing.start(Sound::Winch, kFar);
    f.hearing.broke({-26, 0, -25});
    f.step();
    REQUIRE(f.hearing.errands().size() == 1);
    f.fight(kFar, 3.0f, 0.5f, 5.0f);
    REQUIRE(f.hearing.longFight());
    f.hearing.make(Sound::Body, {-30, 0, -13}, 30.0f);
    f.hearing.broke({-26, 0, -25});
    f.hearing.clear();
    CHECK(f.hearing.rules());
    CHECK(f.hearing.sources().empty());
    CHECK(f.hearing.errands().empty());
    CHECK(f.hearing.fightTime() == 0.0f);
    CHECK_FALSE(f.hearing.longFight());
    f.step();
    CHECK(f.last.empty());
    CHECK(f.hearing.errands().empty());
}

// --- In the game -----------------------------------------------------------------------------

TEST_CASE("hearing: in the game a bell draws the Drover of the pen and nobody next door") {
    Game g;
    g.sim.tryGadgets();
    g.tuning.hearing.decoyBell = 300.0f; // all of the yard: but only the area you are in is awake
    g.sim.start(Area::Pen);
    g.sim.motor().teleport({-17, 0, 5}); // behind its wall
    g.step(5);
    const vec3 at{-44, 0, -20.5f};
    g.sim.hearing().start(Sound::DecoyBell, at, 12.0f);
    g.step(60);
    int drawn = 0;
    for (const auto& r : g.sim.robots()) drawn += r->mood() == Mood::Curious;
    CHECK(drawn == 1);
    float nearest = 1.0e9f;
    for (int i = 0; i < 600; ++i) {
        g.step();
        for (const auto& r : g.sim.robots())
            if (r->kind() == RobotKind::Drover) nearest = std::min(nearest, flat(r->position(), at));
    }
    CHECK(nearest < 2.0f);
    CHECK(g.notices == 1);
}

TEST_CASE("hearing: in the game a long fight in the arena wakes the Bulwark, and starting over forgets it") {
    Game g;
    g.tuning.hearing.fightLong = 5.0f;
    g.tuning.robots.attacksPerSecond = 1;
    g.sim.tryGadgets();
    g.sim.start(Area::Arena);
    g.sim.setLook(0.0f, 1.2f); // at the sky
    const Robot& b = g.robot(RobotKind::Bulwark);
    const auto shoot = [&] {
        g.in.firePressed = g.in.fireHeld = true;
        g.step();
        g.in.fireHeld = false;
        g.step(59);
        g.sim.setHealth(100.0f);
    };
    shoot();
    CHECK(g.sim.hearing().fightTime() == 0.0f);
    CHECK(b.mood() == Mood::Working);
    const vec3 before = b.position();
    for (int i = 0; i < 7; ++i) shoot();
    CHECK(g.sim.hearing().longFight());
    CHECK(b.mood() == Mood::Searching); // on its way, it hears the shots like any other
    CHECK(g.sim.hearing().errands().size() == 1);
    g.step(300);
    CHECK(flat(b.position(), before) > 2.0f);
    g.sim.restart();
    CHECK(g.sim.hearing().errands().empty());
    CHECK(g.sim.hearing().fightTime() == 0.0f);
}

TEST_CASE("hearing: in the game a bell also works on a Drover that has followed you out of its area") {
    Game g;
    g.sim.tryGadgets();
    g.sim.start(Area::Pen);
    const Robot* found = nullptr;
    for (const auto& r : g.sim.robots())
        if (r->kind() == RobotKind::Drover && r->position().x < 0.0f) found = r.get();
    REQUIRE(found);
    const Robot& d = *found;
    for (int i = 0; i < 1800 && d.mood() != Mood::Hostile; ++i) {
        if (i % 60 == 0) g.sim.motor().teleport(d.position() + yawForward(d.yaw()) * 5.0f);
        g.sim.setHealth(100.0f);
        g.step();
    }
    REQUIRE(d.mood() == Mood::Hostile);
    g.sim.motor().teleport({-12, 0, 5}); // the course is nearer than the pen
    g.step(3);
    CHECK(g.sim.area() != Area::Pen);
    const vec3 at{-46, 0, -20.5f};
    g.sim.hearing().start(Sound::DecoyBell, at, 12.0f);
    float nearest = 1.0e9f;
    for (int i = 0; i < 720; ++i) {
        g.step();
        nearest = std::min(nearest, flat(d.position(), at));
    }
    CHECK(nearest < 3.0f);
}

TEST_CASE("hearing: in the game shooting at targets is no fight") {
    Game g;
    g.tuning.hearing.fightLong = 3.0f;
    g.sim.tryGadgets();
    g.sim.start(Area::Range);
    for (int i = 0; i < 8; ++i) {
        g.in.firePressed = g.in.fireHeld = true;
        g.step();
        g.in.fireHeld = false;
        g.step(59);
    }
    CHECK(g.sim.hearing().fightTime() == 0.0f);
    CHECK(g.robot(RobotKind::Bulwark).mood() == Mood::Working);
}

TEST_CASE("hearing: a machine does not go to look at the charge that went off on it, and a winch does not cover your shots") {
    Loud f;
    Robot& d = f.add(RobotKind::Drover, {-20, 0, -35}, kEast, kOpen);
    f.hearing.make(Sound::Blast, d.position(), 100.0f, d.id());
    f.step();
    CHECK(d.mood() == Mood::Working);
    f.hearing.make(Sound::Gunfire, {0, 0, -35}, 100.0f);
    f.step();
    REQUIRE(d.mood() == Mood::Searching);
    f.hearing.start(Sound::Winch, {-45, 0, -35});
    f.run(4.0f);
    CHECK(d.position().x > -14.0f); // toward the shot
}

} // namespace wl
