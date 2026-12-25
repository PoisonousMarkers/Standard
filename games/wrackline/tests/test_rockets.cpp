// The Locker's rockets on their own: how they fly, what stops them and whom they hurt. No robot:
// a tube a metre above bare ground, and marks along +X.
#include "Fight.h"
#include "Rockets.h"

using namespace wl;

namespace {
struct Tube {
    World world;
    PhysicsWorld physics{world};
    Art art;
    Tuning tuning;
    RobotContext ctx;
    std::mt19937 rng{7};
    std::vector<FxEvent> fx;
    Rockets rockets;
    PlayerView me;
    struct Burst { float time; vec3 at; };
    std::vector<Burst> bursts;
    float time = 0.0f, hurt = 0.0f;
    const vec3 mouth{0, 1.0f, 0};

    Tube() {
        ctx.world = &world;
        ctx.physics = &physics;
        ctx.art = &art;
        ctx.tuning = &tuning;
        ctx.fx = &fx;
        ctx.rng = &rng;
        ctx.rockets = &rockets;
        ctx.hurtPlayer = [this](float damage, const vec3&) { hurt += damage; };
        solid({-10, -1, -30}, {70, 0, 30});
        me.feet = {-8, 0, 25}; // out of the way
        view();
    }
    void solid(const vec3& min, const vec3& max) {
        const Entity e = world.create(Transform{0.5f * (min + max), quat(1, 0, 0, 0), max - min});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        physics.sync();
    }
    void view() {
        ctx.player = ctx.playerThen = me;
        ctx.time = time;
    }
    void step() {
        view();
        rockets.step(ctx, kDt);
        for (const FxEvent& e : fx)
            if (e.type == Fx::RocketBurst) bursts.push_back({time, e.position});
        fx.clear();
        me.feet += me.velocity * kDt;
        time += kDt;
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) step();
    }
    void mark(int salvo, int number, const vec3& to, float due) {
        view();
        rockets.mark(ctx, salvo, number, mouth, to, 0.0f, due);
    }
    void launch(int salvo, int number) {
        view();
        rockets.launch(ctx, salvo, number, mouth);
    }
    // One rocket: marked, half a second later on its way. What was foretold of it, before it left.
    Rocket one(const vec3& to) {
        const int salvo = rockets.salvo();
        mark(salvo, 0, to, 0.5f);
        run(0.5f);
        REQUIRE(rockets.all().size() == 1);
        const Rocket told = rockets.all().front();
        launch(salvo, 0);
        return told;
    }
    void land(float limit = 3.0f) {
        for (float t = 0.0f; t < limit && !rockets.all().empty(); t += kDt) step();
        CHECK(rockets.all().empty());
    }
    // Nine across the line, 1.5 m apart, one every eighth of a second after a second's warning.
    // `each`: before every step, with the seconds since they were marked and until the first lands. What it cost you.
    float nine(const vec3& middle, const std::function<void(float, float)>& each = {}) {
        const float before = hurt;
        const int salvo = rockets.salvo();
        const auto due = [](int k) { return 1.0f + static_cast<float>(k) / 8.0f; };
        for (int k = 0; k < 9; ++k) mark(salvo, k, middle + vec3(0, 0, -6.0f + 1.5f * static_cast<float>(k)), due(k));
        const float first = rockets.all().front().due;
        int left = 0;
        for (float t = 0.0f; t < 5.0f && (left < 9 || !rockets.all().empty()); t += kDt) {
            if (each) each(t, first);
            while (left < 9 && t > due(left) - 0.5f * kDt) launch(salvo, left++);
            step();
        }
        CHECK(rockets.all().empty());
        return hurt - before;
    }
};
} // namespace

TEST_CASE("a rocket lands on its mark, when it said it would, flying flat at 45 m/s") {
    for (const float metres : {20.0f, 30.0f, 45.0f}) {
        CAPTURE(metres);
        Tube f;
        const vec3 to(metres, 0, 0);
        const float marked = f.time;
        const Rocket told = f.one(to);
        CHECK_FALSE(told.stopped);
        CHECK(glm::length(told.lands - to) < 0.05f);
        CHECK(flat(told.mark(), to) < 0.05f);
        CHECK(told.state == Rocket::State::Marked);
        CHECK(f.rockets.all().front().state == Rocket::State::Flying);
        const float left = f.time;
        float highest = 0.0f, lo = 10.0f, hi = 0.0f, nearly = 1.0f;
        while (!f.rockets.all().empty() && f.time < left + 3.0f) {
            const Rocket& r = f.rockets.all().front();
            highest = std::max(highest, r.position.y);
            nearly = r.left();
            if (r.flown > 3.0f && r.flown < metres - 5.0f) lo = std::min(lo, r.position.y), hi = std::max(hi, r.position.y);
            f.step();
        }
        REQUIRE(f.bursts.size() == 1);
        const float flight = f.bursts[0].time + kDt - left, all = f.bursts[0].time + kDt - marked;
        MESSAGE(metres << " m: lands " << glm::length(f.bursts[0].at - to) << " m off after " << flight << " s, due " << told.due << " s, was " << all << " s; level between " << lo << " and " << hi << " m, highest " << highest << " m");
        CHECK(flat(f.bursts[0].at, to) < 0.05f);
        CHECK(std::abs(f.bursts[0].at.y) < 0.15f);
        CHECK(std::abs(flight - metres / 45.0f) < 0.06f);
        CHECK(std::abs(told.due - all) < 0.05f);
        CHECK(nearly < 0.08f); // its mark has run down
        CHECK(lo > 0.98f);
        CHECK(hi < 1.32f);
        CHECK(highest < 1.32f);
    }
}

TEST_CASE("cover of 1.2 m stops a rocket wherever it stands, and the mark says so before") {
    for (const float before : {1.0f, 3.0f, 10.0f})
        for (const bool behind : {false, true}) {
            CAPTURE(before);
            CAPTURE(behind);
            Tube f;
            const vec3 to(30, 0, 0);
            const float face = to.x - before - 0.15f; // the side toward the tube; 0.3 m thick
            f.solid({face, 0, -2}, {face + 0.3f, 1.2f, 2});
            if (behind) f.me.feet = {face + 0.8f, 0, 0}; // half a metre behind it, standing
            const Rocket told = f.one(to);
            CHECK(told.stopped);
            CHECK(std::abs(told.lands.x - face) < 0.15f);
            CHECK(told.lands.y < 1.2f);
            CHECK(std::abs(told.mark().x - face) < 0.3f); // at the foot of it
            CHECK(std::abs(told.mark().y) < 0.05f);
            f.land();
            REQUIRE(f.bursts.size() == 1);
            CHECK(glm::length(f.bursts[0].at - told.lands) < 0.1f);
            CHECK(f.hurt == 0.0f);
        }
}

TEST_CASE("a rocket clears cover of a metre and doesn't mind a roof") {
    Tube f;
    const vec3 to(30, 0, 0);
    SUBCASE("1.0 m high, five metres before the mark") { f.solid({24.85f, 0, -2}, {25.15f, 1.0f, 2}); }
    SUBCASE("a roof 3 m up over all of it") { f.solid({-3, 3.0f, -5}, {35, 3.2f, 5}); }
    const Rocket told = f.one(to);
    CHECK_FALSE(told.stopped);
    f.land();
    REQUIRE(f.bursts.size() == 1);
    CHECK(flat(f.bursts[0].at, to) < 0.05f);
}

TEST_CASE("a rocket hurts for 14 within 1.2 m and not beyond") {
    for (const float off : {0.0f, 0.6f, 1.1f, 1.3f, 2.0f}) {
        CAPTURE(off);
        Tube f;
        f.me.feet = {30, 0, off};
        f.one({30, 0, 0});
        f.land();
        CHECK(f.bursts.size() == 1);
        CHECK(f.hurt == doctest::Approx(off < 1.2f ? 14.0f : 0.0f));
    }
}

TEST_CASE("a wall between the blast and you saves you") {
    for (const bool wall : {false, true}) {
        CAPTURE(wall);
        Tube f;
        f.me.feet = {30, 0, 1.1f};
        if (wall) f.solid({29, 0, 0.5f}, {31, 2.0f, 0.6f}); // beside its way, not across it
        CHECK_FALSE(f.one({30, 0, 0}).stopped);
        f.land();
        CHECK(f.hurt == doctest::Approx(wall ? 0.0f : 14.0f));
    }
}

TEST_CASE("nine rockets cost 14 on a mark, 28 between two and never more") {
    const vec3 middle(30, 0, 0);
    Tube f;
    f.me.feet = middle;
    CHECK(f.nine(middle) == doctest::Approx(14.0f));
    f.me.feet = middle + vec3(0, 0, 0.75f);
    CHECK(f.nine(middle) == doctest::Approx(28.0f));
    CHECK(f.nine(middle) == doctest::Approx(28.0f)); // the next nine count anew
    f.me.feet = middle + vec3(0, 0, 7.5f); // past the end
    CHECK(f.nine(middle) == 0.0f);
    CHECK(f.bursts.size() == 36);
    // Running along with the sweep, which goes 12 m a second: on the first mark as the first one lands.
    for (const float speed : {4.4f, 6.6f, 12.0f}) {
        const float cost = f.nine(middle, [&](float t, float first) { f.me.feet = middle + vec3(0, 0, -6.0f + speed * (t - first)); });
        MESSAGE("running along at " << speed << " m/s costs " << cost);
        CHECK(cost >= 14.0f);
        CHECK(cost <= 28.0f);
        if (speed > 11.0f) CHECK(cost == doctest::Approx(28.0f)); // all nine come down on you
    }
}

TEST_CASE("a rocket that flies into you bursts on you, one that passes does not") {
    for (const float x : {10.0f, 10.2f, 10.4f, 10.6f}) { // it goes 0.75 m in a step
        CAPTURE(x);
        Tube f;
        f.me.feet = {x, 0, 0};
        const Rocket told = f.one({30, 0, 0});
        CHECK_FALSE(told.stopped); // you are no cover
        f.land();
        REQUIRE(f.bursts.size() == 1);
        CHECK(flat(f.bursts[0].at, f.me.feet) < 0.7f);
        CHECK(f.hurt == doctest::Approx(14.0f));
    }
    Tube f;
    f.me.feet = {10, 0, 0.9f};
    f.one({30, 0, 0});
    f.land();
    REQUIRE(f.bursts.size() == 1);
    CHECK(flat(f.bursts[0].at, {30, 0, 0}) < 0.05f);
    CHECK(f.hurt == 0.0f);
}

TEST_CASE("dropping a salvo takes the rockets that have not left, and only those") {
    Tube f;
    const int mine = f.rockets.salvo(), other = f.rockets.salvo();
    CHECK(mine != other);
    for (int k = 0; k < 9; ++k) f.mark(mine, k, {30, 0, -6.0f + 1.5f * static_cast<float>(k)}, 1.0f);
    f.mark(other, 0, {20, 0, 10}, 3.0f);
    f.run(0.2f);
    for (int k = 0; k < 3; ++k) f.launch(mine, k);
    f.run(0.1f);
    CHECK(f.rockets.all().size() == 10);
    f.rockets.drop(mine);
    REQUIRE(f.rockets.all().size() == 4);
    for (const Rocket& r : f.rockets.all()) CHECK((r.state == Rocket::State::Flying) == (r.salvo == mine));
    f.run(1.5f);
    CHECK(f.bursts.size() == 3);
    REQUIRE(f.rockets.all().size() == 1);
    CHECK(f.rockets.all().front().salvo == other);
    CHECK(f.rockets.all().front().state == Rocket::State::Marked);
}

TEST_CASE("rockets don't hurt the dead, and clear takes them all") {
    Tube f;
    f.me.feet = {30, 0, 0.75f};
    f.me.alive = false;
    CHECK(f.nine({30, 0, 0}) == 0.0f);
    CHECK(f.bursts.size() == 9);
    f.me.alive = true;
    f.bursts.clear();
    const int salvo = f.rockets.salvo();
    f.mark(salvo, 0, {30, 0, 0}, 0.0f);
    f.mark(salvo, 1, {30, 0, 1.5f}, 1.0f);
    f.launch(salvo, 0);
    f.run(0.2f);
    CHECK(f.rockets.all().size() == 2);
    f.rockets.clear();
    CHECK(f.rockets.all().empty());
    f.run(2.0f);
    CHECK(f.bursts.empty());
    CHECK(f.hurt == 0.0f);
}
