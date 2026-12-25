// The Gantry, from its first look at you to its wreck, on a bare floor far from the yard and on the
// raid's own ground. Written from the design sheet, not from the code.
#include "Fight.h"
#include "Gantry.h"
#include "GantryView.h"
#include "KillTimes.h"
#include "RaidGround.h"
#include "Rockets.h"
#include "Sim.h"
#include "Skeletons.h"
#include <chrono>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
const Zone kFloor{{242, -28}, {358, 28}};

struct Floor : Fight {
    Rockets rockets;
    Floor() {
        solid({240, -1, -30}, {360, 0, 30});
        ctx.rockets = &rockets;
    }
    void solid(const vec3& min, const vec3& max) {
        const Entity e = world.create(Transform{0.5f * (min + max), quat(1, 0, 0, 0), max - min});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        physics.sync();
    }
    void step() {
        if (motor && steered) stepPlayer(), me.feet = motor->feet(), me.velocity = vec3(0.0f);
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
        physics.step(kDt);
        world.flushDestroyed();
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
    bool steered = false; // a real body, with `in`
};

struct BossFight : Floor {
    Robot& it;
    explicit BossFight(const vec3& you = {330, 0, 0}, std::vector<vec3> route = {{300, 0, 0}}, float yaw = kEast) : it(add(RobotKind::Gantry, route[0], yaw, kFloor, route)) { me.feet = you; }
    const Gantry& g() const { return *it.gantry(); }
    const GantryTuning& t() const { return tuning.gantry; }
    float away() const { return flat(it.position(), me.feet); }
    bool gets(Gantry::Stage stage, float limit = 25.0f) {
        return until([&] { return g().stage() == stage; }, limit) >= 0.0f;
    }
    std::vector<Rocket> marked() const {
        std::vector<Rocket> out;
        for (const Rocket& r : rockets.all())
            if (r.state == Rocket::State::Marked) out.push_back(r);
        return out;
    }
    void breaks(const char* leg) { hit(it, leg, tuning.gantry.leg + 1.0f); }
    float belly() const { return g().muzzle(world).y - 0.35f; } // of its turret, over the floor
};
float yawOf(const vec3& way) { return std::atan2(-way.x, -way.z); }
float turned(float a, float b) { return std::abs(std::remainder(a - b, math::kTau)); }
constexpr const char* kLegNames[] = {"part_leg_FL", "part_leg_FR", "part_leg_RL", "part_leg_RR"};
} // namespace

TEST_CASE("the Gantry's numbers are the design sheet's") {
    const GantryTuning t;
    CHECK(t.core == 1500.0f);
    CHECK(t.leg == 900.0f);
    CHECK(t.speed == 2.0f);
    CHECK(t.turn == 15.0f);
    CHECK(t.ring == 5.0f);
    CHECK(t.ringWarning == 1.5f);
    CHECK(t.beamTime == 3.0f);
    CHECK(t.beamDamage == 50.0f);
    CHECK(t.ringSpeed == 2.0f);
    CHECK(t.circleFrom == 8.0f);
    CHECK(t.circleTo == 12.0f);
    CHECK(t.missileWarning == 1.5f);
    CHECK(t.missileDamage == 20.0f);
    CHECK(t.missileRadius == 1.5f);
    CHECK(t.farFrom == 15.0f);
    CHECK(t.farMissiles == 4);
    CHECK(t.kneel == 8.0f);
    CHECK(t.limps == 0.5f);
    CHECK(t.goesAt == 4.0f);
    CHECK(t.leavesAt == 20.0f);
    BossFight f;
    CHECK(f.it.body().maxCore == 1500.0f);
    CHECK(f.it.body().parts[static_cast<size_t>(f.part(f.it, "weak_core"))].kind == PartKind::Weak);
    for (const char* leg : kLegNames) CHECK(f.it.body().parts[static_cast<size_t>(f.part(f.it, leg))].health == 900.0f);
    CHECK(f.hit(f.it, "weak_core", 10.0f).damage == doctest::Approx(25.0f)); // 2.5 times
}

TEST_CASE("a Gantry walks its round: every stop, no faster than it may, and its feet don't slide") {
    const std::vector<vec3> route{{280, 0, -8}, {300, 0, -8}, {300, 0, 8}, {280, 0, 8}};
    BossFight f({0, 0, 38}, route, 0.0f); // you are far away
    std::vector<bool> been(route.size(), false);
    std::array<vec3, 4> stood{};
    std::array<bool, 4> stands{};
    float fastest = 0.0f, spin = 0.0f, slid = 0.0f, lowest = 100.0f, off = 0.0f;
    int both = 0;
    vec3 before = f.it.position();
    float yaw = f.it.yaw();
    for (float t = 0.0f; t < 100.0f; t += kDt) {
        f.step();
        fastest = std::max(fastest, flat(before, f.it.position()) / kDt);
        spin = std::max(spin, turned(yaw, f.it.yaw()) / kDt);
        before = f.it.position(), yaw = f.it.yaw();
        for (size_t i = 0; i < been.size(); ++i) been[i] = been[i] || flat(f.it.position(), route[i]) < 0.6f;
        int up = 0;
        for (int i = 0; i < 4; ++i) {
            const auto n = static_cast<size_t>(i);
            const bool now = f.g().stands(i);
            if (now && stands[n]) slid = std::max(slid, glm::length(f.g().foot(i) - stood[n]));
            if (now) CHECK(std::abs(f.g().foot(i).y) < 0.01f);
            stands[n] = now, stood[n] = f.g().foot(i);
            up += !now;
        }
        CHECK(up <= 2);
        both += up > 0;
        lowest = std::min(lowest, f.belly());
        off = std::max(off, flat(f.g().muzzle(f.world), f.it.position()));
    }
    MESSAGE("fastest " << fastest << " m/s, turns " << math::degrees(spin) << " degrees/s, belly never under " << lowest << " m");
    for (const bool b : been) CHECK(b);
    CHECK(fastest < 2.05f);
    CHECK(fastest > 1.9f);
    CHECK(math::degrees(spin) < 15.2f);
    CHECK(slid < 1.0e-4f);
    CHECK(both > 0);
    CHECK(lowest > 4.5f); // you can walk under it all the time
    CHECK(off < 0.5f);
    CHECK(f.count(Fx::GantryStep) > 60);
    CHECK(f.count(Fx::GantryRing) == 0);
    CHECK(f.rockets.all().empty());
    CHECK(f.it.mood() == Mood::Working);
}

TEST_CASE("the ring: 5 m wide under it, 1.5 s of warning, then 3 s at 50 a second that creep after you at 2 m/s") {
    BossFight f({306, 0, 0});
    REQUIRE(f.gets(Gantry::Stage::Ring));
    const float lit = f.time;
    CHECK(flat(f.g().ring(), f.it.position()) < 0.05f);
    CHECK(f.g().ringLit());
    CHECK_FALSE(f.g().burns());
    CHECK(f.it.warning());
    f.me.feet = f.g().ring() + vec3(0.5f, 0, 0); // you stay in it
    const vec3 stood = f.it.position();
    const float yaw = f.it.yaw();
    f.hurt = 0.0f;
    while (!f.g().burns()) {
        REQUIRE(f.time - lit < 3.0f);
        CHECK(f.hurt == 0.0f); // nothing before the warning is over, and the circle does not reach in here
        f.step();
    }
    CHECK(f.time - lit == doctest::Approx(1.5f).epsilon(0.02));
    const float burns = f.time;
    while (f.g().burns()) {
        f.step();
        CHECK(glm::length(f.it.position() - stood) < 1.0e-3f);
        CHECK(turned(f.it.yaw(), yaw) < 1.0e-4f); // can't turn while it is on
        REQUIRE(f.time - burns < 5.0f);
    }
    CHECK(f.time - burns == doctest::Approx(3.0f).epsilon(0.02));
    CHECK(f.hurt == doctest::Approx(150.0f).epsilon(0.01));

    // The edge, and the way it creeps.
    REQUIRE(f.gets(Gantry::Stage::Ring));
    f.me.feet = f.it.position() + vec3(2.6f, 0, 0);
    REQUIRE(f.gets(Gantry::Stage::Beam));
    f.hurt = 0.0f;
    f.me.feet = f.it.position() + vec3(40.0f, 0, 0); // where it goes to
    f.past.clear();
    const vec3 from = f.g().ring();
    f.run(1.0f);
    CHECK(flat(from, f.g().ring()) == doctest::Approx(2.0f).epsilon(0.05));
    f.me.feet = f.g().ring() + vec3(0, 0, 2.7f);
    f.past.assign(16, f.me);
    f.run(0.05f);
    CHECK(f.hurt == 0.0f);
}

TEST_CASE("the beam is seen when it burns, and nothing before that shows where it will") {
    BossFight f({306, 0, 0});
    Art art;
    art.cylinder = MeshRef(std::make_shared<int>(), reinterpret_cast<Mesh*>(&art)); // something to show; nobody looks into it
    art.make = [&](const MeshData&) { return art.cylinder; };
    GantryView view;
    view.build(f.world, art);
    const auto seen = [&] {
        view.draw(&f.g(), f.ctx, kDt);
        int n = 0;
        for (auto [e, r] : f.world.view<MeshRenderer>().each()) n += r.visible && r.mesh == art.cylinder;
        for (auto [e, l] : f.world.view<PointLightComponent>().each()) n += l.enabled;
        return n;
    };
    const int before = seen(); // the mouth of the beam, which is a part of it
    CHECK(before == 1);
    REQUIRE(f.gets(Gantry::Stage::Ring));
    while (!f.g().burns()) {
        REQUIRE(f.g().ringLit());
        REQUIRE(seen() == before);
        f.step();
    }
    CHECK(seen() >= before + 5); // floor, core, sheath, haze and their light
    REQUIRE(f.until([&] { return !f.g().burns(); }, 6.0f) >= 0.0f);
    CHECK(seen() == before + 1); // the ground is still hot
    f.run(1.0f);
    for (int i = 0; i < 300; ++i) view.draw(nullptr, f.ctx, kDt);
    CHECK(seen() == before);
}

TEST_CASE("walking off at a jog is enough to get out of the ring, and the beam does not catch up") {
    BossFight f({301, 0, 0});
    REQUIRE(f.gets(Gantry::Stage::Ring));
    f.me.feet = f.it.position() + vec3(0.2f, 0, 0);
    f.run(0.5f); // you look up first
    f.hurt = 0.0f;
    f.me.velocity = {f.tuning.move.jogSpeed, 0, 0};
    f.run(1.0f);
    f.me.velocity = {0, 0, f.tuning.move.jogSpeed}; // 4.6 m out: round it
    while (f.g().ringLit()) f.step();
    CHECK(f.hurt == 0.0f);
}

TEST_CASE("the circle: eighteen marks 8 to 12 m out that land 1.5 s later, with two gaps you can use") {
    for (const vec3& you : {vec3(306, 0, 3), vec3(295, 0, -9), vec3(308, 0, 9)}) {
        BossFight f(you);
        REQUIRE(f.gets(Gantry::Stage::Ring));
        const auto marks = f.marked();
        REQUIRE(marks.size() == 18);
        CHECK(f.count(Fx::GantryRing) == 1);
        CHECK(f.count(Fx::GantryMissiles) == 1);
        const vec3 middle = f.it.position();
        float inner = 100.0f, outer = 0.0f;
        std::vector<float> yaws;
        for (const Rocket& r : marks) {
            CHECK(r.due - r.age == doctest::Approx(1.5f).epsilon(0.02));
            CHECK_FALSE(r.stopped);
            inner = std::min(inner, flat(r.mark(), middle) - r.kind.radius);
            outer = std::max(outer, flat(r.mark(), middle) + r.kind.radius);
            yaws.push_back(yawOf(r.mark() - middle));
        }
        CHECK(inner == doctest::Approx(8.0f).epsilon(0.01));
        CHECK(outer == doctest::Approx(12.0f).epsilon(0.01));
        // How wide a way is there out of the middle? Walk every degree of it.
        std::vector<int> open;
        for (int a = 0; a < 360; ++a) {
            const vec3 way = yawForward(math::radians(static_cast<float>(a)));
            bool safe = true;
            for (float d = 7.0f; d < 13.0f; d += 0.1f)
                for (const Rocket& r : marks) safe = safe && flat(middle + way * d, r.mark()) > r.kind.radius;
            if (safe) open.push_back(a);
        }
        std::vector<int> width{open.empty() ? 0 : 1};
        for (size_t i = 1; i < open.size(); ++i)
            if (open[i] == open[i - 1] + 1) ++width.back();
            else width.push_back(1);
        if (width.size() > 1 && open.front() == 0 && open.back() == 359) width.front() += width.back(), width.pop_back();
        REQUIRE(width.size() == 2);
        for (const int w : width) CHECK(2.0f * math::kPi * 10.0f * static_cast<float>(w) / 360.0f > 2.5f); // m, for a body 0.6 m wide
        // One of them on your side.
        float nearest = 10.0f;
        for (const int a : open) nearest = std::min(nearest, turned(math::radians(static_cast<float>(a)), yawOf(you - middle)));
        CHECK(math::degrees(nearest) < 31.0f);

        // Someone who runs out through it is not hurt; someone on a mark is, once for each that reaches them.
        const vec3 out = yawForward(math::radians(static_cast<float>(open[open.size() / 2 < static_cast<size_t>(width[0]) ? static_cast<size_t>(width[0]) / 2 : static_cast<size_t>(width[0]) + static_cast<size_t>(width[1]) / 2])));
        f.hurt = 0.0f;
        f.me.feet = middle + out * 5.0f;
        f.me.velocity = out * f.tuning.move.jogSpeed;
        f.run(1.0f);
        f.me.velocity = vec3(0.0f); // right in the gap as they land
        CHECK(flat(f.me.feet, middle) == doctest::Approx(9.4f).epsilon(0.03));
        f.run(0.6f);
        CHECK(f.count(Fx::RocketBurst) == 18);
        CHECK(f.hurt == 0.0f);
        REQUIRE(f.gets(Gantry::Stage::Ring));
        const auto again = f.marked();
        REQUIRE(again.size() == 18);
        f.me.feet = again[4].mark();
        f.hurt = 0.0f;
        f.run(1.6f);
        CHECK(f.hurt >= 20.0f);
        CHECK(f.hurt <= 40.0f);
    }
}

TEST_CASE("all eighteen land when their marks said, and each leaves from a tube of its own") {
    BossFight f({306, 0, 0});
    REQUIRE(f.gets(Gantry::Stage::Ring));
    const float lit = f.time;
    int left = 0, landed = 0;
    std::vector<vec3> from;
    float first = 0.0f, last = 0.0f;
    while (f.time - lit < 1.7f) {
        const int before = f.count(Fx::RocketBurst);
        f.step();
        const int now = f.count(Fx::RocketBurst);
        if (now > before && landed == 0) first = f.time - lit;
        if (now > before) last = f.time - lit;
        landed = now;
    }
    left = f.count(Fx::Rocket);
    CHECK(left == 18);
    CHECK(landed == 18);
    CHECK(first == doctest::Approx(1.5f).epsilon(0.03));
    CHECK(last == doctest::Approx(1.5f).epsilon(0.03));
}

TEST_CASE("further than 15 m away it only fires missiles, four at a time, with their warning") {
    BossFight f({320, 0, 0});
    f.run(20.0f);
    CHECK(f.away() > 15.0f);
    CHECK(f.count(Fx::GantryRing) == 0);
    const int volleys = f.count(Fx::GantryMissiles);
    CHECK(volleys >= 3);
    CHECK(f.count(Fx::Rocket) / volleys == 4);
    REQUIRE(f.until([&] { return f.marked().size() == 4; }, 10.0f) >= 0.0f);
    const auto marks = f.marked();
    float nearest = 100.0f;
    for (const Rocket& r : marks) {
        nearest = std::min(nearest, flat(r.mark(), f.me.feet));
        CHECK(r.due - r.age == doctest::Approx(1.5f).epsilon(0.02));
    }
    CHECK(nearest < 0.1f); // the first one is for you
    f.hurt = 0.0f;
    f.run(1.6f);
    CHECK(f.hurt == 20.0f);
    REQUIRE(f.until([&] { return f.marked().size() == 4; }, 10.0f) >= 0.0f);
    f.hurt = 0.0f;
    f.me.velocity = {0, 0, 4.4f};
    f.run(1.6f); // walk on
    f.me.velocity = vec3(0.0f);
    CHECK(f.hurt <= 20.0f);
}

TEST_CASE("a roof stops the beam and the missiles, and what is solid between you and a blast helps") {
    BossFight f({303, 0, 0});
    REQUIRE(f.gets(Gantry::Stage::Ring));
    f.solid({301, 2.5f, -4}, {309, 2.8f, 4}); // a shed's roof, half way under it
    f.me.feet = {302.3f, 0, 0};
    f.hurt = 0.0f;
    f.run(1.5f);
    REQUIRE(f.gets(Gantry::Stage::Beam, 1.0f));
    f.run(1.0f);
    CHECK(flat(f.g().ring(), f.me.feet) < 2.5f);
    CHECK(f.g().beamEnd().y > 2.0f); // it ends up there
    f.run(1.9f);
    CHECK(f.hurt == 0.0f);

    // Rockets by themselves: onto the roof, and behind a wall.
    Floor g;
    g.solid({300, 2.5f, -3}, {306, 2.8f, 3});
    g.solid({319.8f, 0, -3}, {320.0f, 3, 3});
    RocketKind kind;
    kind.damage = 20.0f, kind.radius = 1.5f, kind.mostHits = 0, kind.arc = 7.0f;
    g.me.feet = {303, 0, 0};
    g.step();
    g.rockets.markArc(g.ctx, 1, 0, kind, {290, 11, 0}, {303, 0, 0}, 0.1f, 1.4f);
    CHECK(g.rockets.all()[0].stopped);
    CHECK(g.rockets.all()[0].mark().y > 2.4f);
    g.run(0.1f);
    g.rockets.launch(g.ctx, 1, 0, {290, 11, 0});
    g.run(1.6f);
    CHECK(g.count(Fx::RocketBurst) == 1);
    CHECK(g.hurt == 0.0f);
    g.me.feet = {320.6f, 0, 0};
    g.step();
    g.rockets.markArc(g.ctx, 2, 0, kind, {305, 11, 0}, {319.3f, 0, 0}, 0.1f, 1.4f); // 1.3 m away, the wall between
    g.run(0.1f);
    g.rockets.launch(g.ctx, 2, 0, {305, 11, 0});
    g.run(1.6f);
    CHECK(g.count(Fx::RocketBurst) == 2);
    CHECK(g.hurt == 0.0f);
}

TEST_CASE("break a leg and it kneels for 8 s with its core low, then goes on at half its speed") {
    BossFight f({306, 0, 0});
    REQUIRE(f.gets(Gantry::Stage::Ring));
    const float high = f.g().core(f.world).y;
    CHECK(high > 10.0f);
    f.run(0.1f);
    f.breaks("part_leg_FR");
    CHECK(f.it.body().parts[static_cast<size_t>(f.part(f.it, "part_leg_FR"))].broken);
    CHECK(f.it.body().core == doctest::Approx(1500.0f - 0.5f * 900.0f).epsilon(0.01)); // half goes on to the core
    CHECK(f.g().stage() == Gantry::Stage::Kneels);
    CHECK_FALSE(f.g().ringLit()); // it stops what it was doing
    CHECK(f.marked().empty());
    CHECK(f.count(Fx::GantryKneel) == 0); // comes with the next step
    f.hurt = 0.0f;
    const float began = f.time;
    f.run(1.0f);
    CHECK(f.count(Fx::GantryKneel) == 1);
    const int attacks = f.count(Fx::GantryMissiles);
    CHECK(f.g().core(f.world).y < high - 3.8f);
    CHECK(f.belly() > 2.0f); // and there is still room for you
    f.run(5.0f);
    CHECK(f.g().core(f.world).y < high - 3.8f);
    REQUIRE(f.until([&] { return f.g().stage() != Gantry::Stage::Kneels; }, 5.0f) >= 0.0f);
    CHECK(f.time - began == doctest::Approx(8.0f).epsilon(0.01));
    CHECK(f.g().core(f.world).y > high - 1.2f);
    CHECK(f.count(Fx::GantryMissiles) == attacks);
    CHECK(f.g().pace(f.t()) == 1.0f);

    // It can still fight; another leg brings it down again but makes it no slower.
    REQUIRE(f.gets(Gantry::Stage::Ring));
    f.breaks("part_leg_RL");
    CHECK(f.g().legsLost() == 2);
    CHECK(f.gets(Gantry::Stage::Kneels));
    f.run(9.0f);
    CHECK(f.g().pace(f.t()) == 1.0f);
}

TEST_CASE("half its speed, measured on its round, whichever leg is gone") {
    for (const char* leg : kLegNames) {
        const std::vector<vec3> route{{270, 0, 0}, {330, 0, 0}};
        BossFight f({0, 0, 38}, route);
        f.breaks(leg);
        f.run(12.0f + f.tuning.robots.searchTime);
        REQUIRE(f.until([&] { return glm::length(f.g().speed()) > 0.9f; }, 40.0f) >= 0.0f);
        const vec3 from = f.it.position();
        f.run(5.0f);
        CHECK(flat(from, f.it.position()) == doctest::Approx(5.0f).epsilon(0.05));
        for (int i = 0; i < 4; ++i) CHECK((!f.g().stands(i) || std::abs(f.g().foot(i).y) < 0.01f));
    }
}

TEST_CASE("never two attacks more than allowed in a second, with others around it") {
    BossFight f({312, 0, 0});
    f.ctx.nav = nullptr;
    // Three more of them, all with you close by: nobody would build this, but it is the most there can be.
    f.add(RobotKind::Gantry, {312, 0, 14}, 0.0f, kFloor, {{312, 0, 14}});
    f.add(RobotKind::Gantry, {324, 0, 0}, -kEast, kFloor, {{324, 0, 0}});
    f.add(RobotKind::Gantry, {312, 0, -14}, math::kPi, kFloor, {{312, 0, -14}});
    f.run(40.0f);
    std::vector<float> at;
    for (const auto& [t, e] : f.log)
        if (e == Fx::GantryMissiles) at.push_back(t);
    REQUIRE(at.size() > 12);
    for (size_t i = 2; i < at.size(); ++i) CHECK(at[i] - at[i - 2] > 1.0f);
}

TEST_CASE("the core: in the open from behind, and dead about as fast as the sheet says") {
    BossFight f({0, 0, 38});
    for (const bool kneels : {false, true}) {
        if (kneels) f.breaks("part_leg_FL"), f.run(2.0f);
        const vec3 core = f.g().core(f.world), back = -yawForward(f.it.yaw()), side = yawRight(f.it.yaw());
        for (const float far : {8.0f, 15.0f, 30.0f})
            for (const float across : {-4.0f, 0.0f, 4.0f}) {
                vec3 from = f.it.position() + back * far + side * across;
                from.y = 1.5f;
                const RayHit h = f.physics.raycast(Ray{from, glm::normalize(core - from)}, 60.0f, kLayerRobotPart);
                const HitShape* s = h ? f.world.tryGet<HitShape>(h.entity) : nullptr;
                REQUIRE(s);
                CHECK(f.it.body().parts[static_cast<size_t>(s->part)].name == "weak_core");
            }
    }
    const Tuning t;
    const std::array<float, 3> sheet{6.4f, 7.8f, 8.4f};
    const std::array<int, 3> shots{34, 8, 30};
    for (int gun = 0; gun < 3; ++gun) {
        const KillTime k = tableKill(t, gun, GunNumbers{t.weapons[static_cast<size_t>(gun)], t.camera.aimFov, 1.0f}, {"Gantry, core", t.gantry.core, 0.0f, true});
        MESSAGE(weaponName(gun) << ": " << k.seconds << " s, " << k.shots << " shots; the sheet says " << sheet[static_cast<size_t>(gun)] << " s, " << shots[static_cast<size_t>(gun)]);
        CHECK(k.killed);
        CHECK(k.seconds == doctest::Approx(sheet[static_cast<size_t>(gun)]).epsilon(0.05));
        CHECK(std::abs(k.shots - shots[static_cast<size_t>(gun)]) <= 1);
    }
}

TEST_CASE("you can walk under a Gantry and through its legs, and a foot never holds you") {
    // It walks up and down over you while you walk about under it with a real body.
    BossFight f({0, 0, 38}, {{285, 0, 0}, {315, 0, 0}});
    f.place({300, 0, 0});
    f.steered = true;
    f.ctx.hurtPlayer = [](float, const vec3&) {};
    std::mt19937 rng{11};
    const auto random = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    int stuck = 0, worst = 0;
    float under = 0.0f;
    for (int leg = 0; leg < 140; ++leg) {
        // Mostly to where its feet are.
        const vec3 to = leg % 3 ? f.g().foot(leg % 4) + vec3(random(-2, 2), 0, random(-2, 2)) : f.it.position() + vec3(random(-6, 6), 0, random(-6, 6));
        f.in.yaw = yawOf(to - f.me.feet);
        f.in.move = {0, 1};
        const vec3 from = f.me.feet;
        for (int i = 0; i < 40; ++i) {
            f.step();
            under += std::abs(f.me.feet.x - f.it.position().x) < 5.0f && std::abs(f.me.feet.z - f.it.position().z) < 5.0f ? kDt : 0.0f;
        }
        CHECK(f.me.feet.y < 0.3f); // nor does it lift you up
        // Against a foot you stand still; round it you always get.
        if (flat(from, f.me.feet) < 0.3f) {
            bool away = false;
            for (int k = 0; k < 8 && !away; ++k) {
                const vec3 at = f.me.feet;
                f.in.yaw = math::kTau * static_cast<float>(k) / 8.0f;
                for (int i = 0; i < 40; ++i) f.step();
                away = flat(at, f.me.feet) > 1.0f;
            }
            CHECK(away);
            stuck = away ? 0 : stuck + 1;
            worst = std::max(worst, stuck);
        }
    }
    MESSAGE("under it for " << under << " s");
    CHECK(under > 30.0f);
    CHECK(worst == 0);
}

TEST_CASE("a Gantry's feet are solid while they stand, and you go through nothing of them") {
    BossFight f({0, 0, 38});
    f.tuning.gantry.sees = f.tuning.gantry.senses = 0.0f; // it would turn to you, and take the foot away
    // Straight at the side of one, and at its front end.
    const vec3 foot = f.g().foot(1), side = yawRight(f.it.yaw()), front = yawForward(f.it.yaw());
    for (const vec3& way : {side, -side, front, -front}) {
        f.place(foot - way * 3.5f);
        f.steered = true;
        f.in.yaw = yawOf(way);
        f.in.move = {0, 1};
        f.run(2.0f); // 9 m, if nothing were there
        CHECK(flat(f.me.feet, foot) > 0.9f);
        CHECK(flat(f.me.feet, foot) < 2.6f);
        CHECK(glm::dot(f.me.feet - foot, way) < 0.0f);
    }
}

TEST_CASE("its wreck: comes down on its turret, loses pieces, and lets you out from under it") {
    for (const bool core : {false, true}) {
        CAPTURE(core);
        BossFight f({0, 0, 38});
        f.place(f.it.position() + vec3(0.4f, 0, 0.2f)); // right under its turret
        f.steered = true;
        f.ctx.hurtPlayer = [](float, const vec3&) {};
        f.step();
        f.hit(f.it, core ? "weak_core" : "body", 2000.0f);
        CHECK(f.it.dead());
        const float before = f.time;
        REQUIRE(f.until([&] { return f.count(Fx::RobotFall) > 0; }, 5.0f) >= 0.0f);
        CHECK(f.time - before > 0.8f); // time to see it come
        CHECK(f.count(Fx::RobotDown) == 1);
        CHECK(f.belly() < 0.4f);
        CHECK(f.belly() > -0.5f);
        CHECK(f.debris() + static_cast<int>(f.count(Fx::Tear)) > 3);
        REQUIRE(f.until([&] { return f.it.finished(); }, 4.0f) >= 0.0f);
        f.run(0.5f);
        CHECK(f.debris() >= (core ? 4 : 3));
        // Out from in it, whichever way.
        CHECK(flat(f.me.feet, f.it.position()) < 1.5f);
        f.in.move = {0, 1};
        f.in.yaw = core ? 0.9f : 2.5f;
        f.run(1.6f);
        CHECK(flat(f.me.feet, f.it.position()) > 4.0f);
        f.in.yaw += math::kPi;
        f.run(2.0f); // and now it is as solid as it looks
        CHECK(flat(f.me.feet, f.it.position()) > 1.6f);
        CHECK(f.rockets.all().empty());
    }
}

// --- On the raid's own ground -----------------------------------------------------------------

namespace {
struct RaidWorld {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Tuning tuning;
    Art art;
    RaidGround ground;
    std::unique_ptr<Sim> sim;
    TideClock tide{RaidLength::FairTide};

    explicit RaidWorld(bool gantry = true, bool others = false, RaidLength length = RaidLength::FairTide) : tide(length) {
        art.gantry = bonesOf(modelFile("gantry"), "gantry");
        wl::Field f = ground.field();
        std::erase_if(f.posts, [&](const Post& p) { return p.kind == RobotKind::Gantry ? !gantry : !others; });
        sim = std::make_unique<Sim>(world, physics, nav, tuning, art, f);
        at(6.0f);
    }
    void at(float minutes, bool jump = true) {
        tide.set(tide.chart().at(minutes));
        sim->setTide(tide, jump);
        if (jump) sim->start(wl::Area::Raid);
    }
    Robot& it() {
        for (const auto& r : sim->robots())
            if (r->kind() == RobotKind::Gantry) return *r;
        FAIL("no Gantry in the raid");
        return *sim->robots()[0];
    }
    void step(const PlayerInput& in = {}) {
        world.snapshotTransforms();
        tide.step(kDt);
        sim->setTide(tide);
        sim->step(in, kDt);
        nav.step(kDt);
        physics.step(kDt);
        world.flushDestroyed();
        sim->fx.clear();
        sim->marks.clear();
    }
};
} // namespace

TEST_CASE("the raid's Gantry goes round over the real ground: feet on it, belly over it, nothing in its way") {
    RaidWorld w;
    Robot& it = w.it();
    const Gantry& g = *it.gantry();
    const auto route = [&] {
        for (const Post& p : w.ground.field().posts)
            if (p.kind == RobotKind::Gantry) return p.route;
        return std::vector<vec3>{};
    }();
    std::vector<bool> been(route.size(), false);
    float worst = 0.0f, lowest = 100.0f, highest = 0.0f;
    for (float t = 0.0f; t < 170.0f; t += kDt) {
        w.step();
        for (size_t i = 0; i < been.size(); ++i) been[i] = been[i] || flat(it.position(), route[i]) < 0.6f;
        for (int i = 0; i < 4; ++i) {
            if (!g.stands(i)) continue;
            const vec3 at = g.foot(i);
            const RayHit under = w.physics.raycast(Ray{at + vec3(0, 1.0f, 0), vec3(0, -1, 0)}, 3.0f, kLayerWorld);
            if (under && under.distance > 0.01f && std::abs(under.point.y - at.y) < 0.6f) worst = std::max(worst, std::abs(under.point.y - at.y));
            // Every upper leg clear of what is solid.
            const vec3 hip = at + vec3(0, 6.0f, 0);
            CHECK_FALSE(w.physics.raycast(Ray{hip, glm::normalize(it.position() + vec3(0, 6, 0) - hip)}, 4.0f, kLayerWorld));
        }
        const float clear = g.muzzle(w.world).y - 0.35f - it.position().y;
        lowest = std::min(lowest, clear), highest = std::max(highest, clear);
    }
    MESSAGE("feet at most " << worst << " m off the ground, belly " << lowest << " to " << highest << " m over it");
    for (const bool b : been) CHECK(b);
    CHECK(worst < 0.35f); // the ends of a foot 1.9 m long, on the edge of a slope
    CHECK(lowest > 4.5f);
    CHECK(highest < 7.2f);
    CHECK(it.mood() == Mood::Working);
}

TEST_CASE("its day: still until 4:00, its round until 20:00, then to the deepest place it knows, in every length of raid") {
    for (const RaidLength length : kRaidLengths) {
        RaidWorld w(true, false, length);
        w.at(3.5f);
        Robot& it = w.it();
        const Gantry& g = *it.gantry();
        const vec3 start = it.position();
        w.step();
        CHECK(g.day() == Gantry::Day::Early);
        const float opens = w.tide.chart().at(4.0f), leaves = w.tide.chart().at(20.0f);
        while (w.tide.time() < opens - 0.1) w.step();
        CHECK(flat(it.position(), start) < 0.05f);
        for (float t = 0.0f; t < 20.0f; t += kDt) w.step();
        CHECK(g.day() == Gantry::Day::Rounds);
        CHECK(flat(it.position(), start) > 5.0f);

        // All the way through is too long: on to a minute before it goes.
        w.tide.set(leaves - 25.0);
        while (w.tide.time() < leaves - 0.1) w.step();
        CHECK(g.day() == Gantry::Day::Rounds);
        for (int i = 0; i < 20; ++i) w.step();
        CHECK((g.day() == Gantry::Day::Leaves || g.day() == Gantry::Day::Gone));
        for (float t = 0.0f; t < 100.0f && g.day() != Gantry::Day::Gone; t += kDt) w.step();
        CHECK(g.day() == Gantry::Day::Gone);
        const vec3 deep = it.position();
        for (const Post& p : w.ground.field().posts)
            if (p.kind == RobotKind::Gantry)
                for (const vec3& stop : p.route) CHECK(deep.y <= stop.y + 0.01f);
        CHECK(w.tide.water() > deep.y + 2.0f); // the others would be drowned here
        for (float t = 0.0f; t < 10.0f; t += kDt) w.step();
        CHECK(flat(it.position(), deep) < 0.3f);

        // A raid that is joined later finds it where it would be.
        RaidWorld late(true, false, length);
        late.at(22.0f);
        late.sim->setTide(late.tide, true);
        CHECK(late.it().gantry()->day() == Gantry::Day::Gone);
        CHECK(flat(late.it().position(), deep) < 0.5f);
    }
}

TEST_CASE("what a step costs with the Gantry on the raid ground") {
    const auto cost = [](bool gantry) {
        RaidWorld w(gantry, true);
        w.sim->motor().teleport(RaidGround::sites().back().middle() < 0 ? vec3(0, RaidGround::height(0, -388), -388) : vec3(0.0f));
        for (int i = 0; i < 600; ++i) w.step();
        w.sim->setHealth(100000.0f);
        std::vector<double> took;
        for (int i = 0; i < 1800; ++i) {
            w.sim->setHealth(w.tuning.health.health);
            w.world.snapshotTransforms();
            w.tide.step(kDt);
            w.sim->setTide(w.tide);
            const auto from = std::chrono::steady_clock::now();
            w.sim->step({}, kDt);
            took.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
            w.nav.step(kDt);
            w.physics.step(kDt);
            w.world.flushDestroyed();
            w.sim->fx.clear();
        }
        std::sort(took.begin(), took.end());
        return std::pair{took[took.size() / 2], took[took.size() * 99 / 100]};
    };
    const auto without = cost(false), with = cost(true);
    MESSAGE("a step of the raid, ms: without " << without.first << " (99%: " << without.second << "), with " << with.first << " (99%: " << with.second << ")");
#ifdef NDEBUG
    CHECK(with.first - without.first < 1.0); // a step may take 16.7
#else
    CHECK(with.first < without.first * 3.0 + 1.0); // a build without optimizing says nothing about the game's speed, only about a mistake
#endif
}
