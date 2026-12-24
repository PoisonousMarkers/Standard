// What a pulse does to every kind of machine: which stand still, which are only slower, and which mind none; how long,
// how often, and that a save in the middle of it goes on the same.
#include "Fight.h"
#include "Hearing.h"
#include "Machine.h"
#include "Rockets.h"
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
constexpr RobotKind kAll[] = {RobotKind::Drover, RobotKind::Lark, RobotKind::Picker, RobotKind::Bulwark, RobotKind::Locker, RobotKind::Gantry, RobotKind::Skua, RobotKind::Rookery,
                              RobotKind::Lurcher, RobotKind::Mantlet, RobotKind::Bailiff, RobotKind::Heron, RobotKind::Gannet, RobotKind::Urchin, RobotKind::Conger};

struct Pit : Fight {
    Rockets rockets;
    RobotKind kind;
    vec3 start{0.0f};
    Zone home;
    std::vector<vec3> route;

    explicit Pit(RobotKind k) : kind(k) {
        ctx.rockets = &rockets;
        assets::setRoot(std::string(WL_DATA_DIR) + "/../");
        switch (kind) {
        case RobotKind::Drover: home = yard.pen, route = yard.penRoute; break;
        case RobotKind::Bulwark: widen(), home = Zone{{-4, -49}, {59, -42}}, route = {{-1, 0, -46}}; break; // a clear view along it
        case RobotKind::Mantlet:
        case RobotKind::Bailiff: widen(), home = yard.heavy, route = yard.heavyRoute; break;
        case RobotKind::Locker: home = yard.locker, route = yard.lockerRoute; break;
        case RobotKind::Gantry: home = yard.heavy, route = {{18, 0, -66}, {32, 0, -66}, {32, 0, -60}}; break;
        case RobotKind::Picker: home = yard.arena, route = yard.pickerSpots; break;
        case RobotKind::Lark: home = yard.arena; break;
        default: home = yard.arena, route = yard.arenaRoute; break;
        }
        start = Automaton::airborne(kind) ? yard.arenaRoute[0] + vec3(0, 7.5f, 0) : kind == RobotKind::Lark ? vec3(42, 7.5f, -10) : route[0];
        build();
    }
    void build() {
        for (auto& r : robots) r->remove(ctx);
        robots.clear();
        rockets.clear();
        world.flushDestroyed();
        add(kind, start, kind == RobotKind::Bulwark ? kEast : 0.7f, home, route);
        physics.sync();
    }
    Robot& it() { return *robots[0]; }
    void step() {
        Fight::step();
        rockets.step(ctx, kDt);
        world.flushDestroyed();
    }
    void run(float seconds) {
        for (float s = 0.0f; s < seconds - 0.5f * kDt; s += kDt) step();
    }
    bool until(const std::function<bool()>& done, float limit) {
        for (float s = 0.0f; s < limit; s += kDt) {
            if (done()) return true;
            step();
        }
        return done();
    }
    float clock() { return it().save()["clock"].get<float>(); }
    float ticks(float seconds) { // its own time that passes in so much of ours
        const float before = clock();
        run(seconds);
        return (clock() - before) / seconds;
    }
    size_t fired() const { return shots.size() + pulses.size() + rails.size() + lobs.size(); }
    void comeNear() { me.feet = kind == RobotKind::Bulwark ? start + vec3(30, 0, 0) : vec3(home.centre().x, 0.0f, home.centre().z) + vec3(8, 0, 8); }
};
std::string name(RobotKind k) { return robotName(k); }
} // namespace

TEST_CASE("stun: small machines stop, bigger ones are slow, and the Gantry minds none") {
    int stopped = 0, slowed = 0, immune = 0;
    for (const RobotKind kind : kAll) {
        CAPTURE(name(kind));
        Pit p(kind);
        const GadgetTuning& t = p.tuning.gadgets;
        p.run(1.5f);
        CHECK(p.ticks(0.5f) == doctest::Approx(1.0f).epsilon(0.03));
        const bool stuns = p.it().stun(p.ctx);
        CHECK(stuns == Robot::minds(kind));
        if (!stuns) {
            ++immune;
            CHECK(kind == RobotKind::Gantry);
            CHECK(p.it().stunned() == 0.0f);
            CHECK(p.ticks(1.0f) == doctest::Approx(1.0f).epsilon(0.03));
            continue;
        }
        p.run(0.4f); // it runs down
        const vec3 at = p.it().position();
        const float pace = p.ticks(1.0f);
        if (Robot::stops(kind)) {
            ++stopped;
            CHECK(pace == 0.0f);
            CHECK(flat(p.it().position(), at) < 0.05f);
            CHECK(p.it().position().y <= at.y + 1.0e-3f);
            CHECK(p.it().position().y > at.y - 0.6f); // a Lark sinks a little
        } else {
            ++slowed;
            CHECK(pace == doctest::Approx(t.stunPace).epsilon(0.05));
        }
        CHECK(p.count(Fx::StunSpark) >= 3);
        p.run((Robot::stops(kind) ? t.stunStops : t.stunSlows) - 1.4f + 0.3f);
        CHECK(p.it().stunned() == 0.0f);
        CHECK(p.ticks(0.5f) == doctest::Approx(1.0f).epsilon(0.03));
    }
    CHECK(stopped == 4);
    CHECK(slowed == 10);
    CHECK(immune == 1);
}

TEST_CASE("stun: a bigger one gets less far while it is slow") {
    for (const RobotKind kind : {RobotKind::Drover, RobotKind::Skua, RobotKind::Bailiff}) {
        CAPTURE(name(kind));
        const auto way = [&](bool stunned) { // the same machine at the same moment, with and without
            Pit p(kind);
            p.run(3.0f);
            if (stunned) REQUIRE(p.it().stun(p.ctx));
            float metres = 0.0f;
            for (int i = 0; i < 180; ++i) {
                const vec3 at = p.it().position();
                p.step();
                metres += flat(p.it().position(), at);
            }
            return metres;
        };
        const float usual = way(false);
        REQUIRE(usual > 1.0f);
        CHECK(way(true) < 0.6f * usual);
    }
}

TEST_CASE("stun: what is no machine with a mind of its own minds none") {
    for (const RobotKind kind : {RobotKind::Board, RobotKind::RackPlate, RobotKind::Dummy}) {
        CAPTURE(name(kind));
        Fight f;
        CHECK_FALSE(f.add(kind, {-20, 0, -35}, 0.0f, f.yard.range).stun(f.ctx));
    }
}

TEST_CASE("stun: once in twenty seconds, however many pulses there are") {
    Pit p(RobotKind::Drover);
    p.run(0.5f);
    const float rest = p.tuning.gadgets.stunRest;
    CHECK(p.it().stun(p.ctx));
    CHECK_FALSE(p.it().stun(p.ctx));
    p.run(rest - 0.2f);
    CHECK_FALSE(p.it().stun(p.ctx));
    p.run(0.3f);
    CHECK(p.it().stun(p.ctx));
}

TEST_CASE("stun: it breaks off an attack, and comes back to itself afterwards") {
    for (const RobotKind kind : kAll) {
        if (!Robot::minds(kind)) continue;
        CAPTURE(name(kind));
        Pit p(kind);
        p.comeNear();
        REQUIRE(p.until([&] { return p.it().threatens() || p.it().warning() || p.it().gunCharge() > 0.0f; }, 60.0f));
        REQUIRE(p.it().stun(p.ctx));
        CHECK_FALSE(p.it().warning());
        CHECK_FALSE(p.it().threatens());
        CHECK_FALSE(p.it().rams());
        CHECK(p.it().gunCharge() == 0.0f);
        if (Robot::stops(kind)) {
            p.run(0.35f);
            const size_t before = p.fired();
            const float hurt = p.hurt;
            p.run(p.tuning.gadgets.stunStops - 0.4f);
            CHECK(p.fired() == before);
            CHECK(p.hurt == hurt);
        }
        // Then it fights on.
        p.run(p.tuning.gadgets.stunSlows + 0.5f);
        const size_t shots = p.fired();
        const float hurt = p.hurt;
        CHECK(p.until([&] { return p.fired() > shots || p.hurt > hurt || p.it().threatens() || p.it().warning() || !p.rockets.all().empty(); }, 60.0f));
        CHECK_FALSE(p.it().dead());
    }
}

TEST_CASE("stun: one that falls or is dead already goes on with that") {
    Pit p(RobotKind::Lark);
    p.run(0.5f);
    REQUIRE(p.it().stun(p.ctx));
    p.run(1.0f);
    for (int i = 0; i < 40 && !p.it().crippled() && !p.it().dead(); ++i) // shot down in the middle of it
        for (size_t k = 0; k < p.it().body().parts.size() && !p.it().dead(); ++k) p.it().hit(p.ctx, kNullEntity, static_cast<int>(k), 30.0f, 1.0f, p.it().position(), {1, 0, 0});
    const float high = p.it().position().y;
    CHECK(p.until([&] { return p.it().finished() || p.it().position().y < high - 2.0f; }, 5.0f));
    Pit q(RobotKind::Drover);
    for (int i = 0; i < 400 && !q.it().dead(); ++i) q.it().hit(q.ctx, kNullEntity, 0, 1000.0f, 1.0f, q.it().position() + vec3(0, 0.6f, 0), {1, 0, 0});
    REQUIRE(q.it().dead());
    CHECK_FALSE(q.it().stun(q.ctx));
}

TEST_CASE("stun: dead in the middle of it, every kind still comes apart") {
    for (const RobotKind kind : kAll) {
        if (!Robot::minds(kind)) continue;
        CAPTURE(name(kind));
        Pit p(kind);
        p.comeNear(); // shut, nothing hurts an Urchin
        if (kind == RobotKind::Urchin) REQUIRE(p.until([&] { return std::string(p.it().machine()->doing()) == "fires"; }, 40.0f));
        else p.run(1.0f);
        REQUIRE(p.it().stun(p.ctx));
        p.run(0.8f);
        for (int i = 0; i < 400 && !p.it().dead() && !p.it().crippled(); ++i) p.it().hit(p.ctx, kNullEntity, 0, 1000.0f, 1.0f, p.it().position() + vec3(0, 0.6f, 0), {1, 0, 0});
        CHECK(p.until([&] { return p.it().finished(); }, 30.0f));
    }
}

TEST_CASE("stun: saved in the middle, it goes on with it; what can't be read of it is over") {
    for (const RobotKind kind : kAll) {
        CAPTURE(name(kind));
        Pit one(kind), two(kind);
        one.run(1.0f);
        one.it().stun(one.ctx);
        one.run(1.3f);
        const Json was = Json::parse(one.it().save().dump());
        CHECK(was.contains("stun") == Robot::minds(kind));
        REQUIRE(two.it().load(two.ctx, was));
        CHECK(two.it().save() == was);
        CHECK(two.it().stunned() == one.it().stunned());
        CHECK_FALSE(two.it().stun(two.ctx));
        Json old = was; // a save from before there was any
        old.erase("stun");
        two.build();
        REQUIRE(two.it().load(two.ctx, old));
        CHECK(two.it().stunned() == 0.0f);
        for (const Json& bad : {Json(3), Json("x"), Json::array(), Json{{"left", "x"}, {"rest", 1}, {"pace", 1}, {"spark", 0}}, Json{{"left", -4}, {"rest", 1}, {"pace", 1}, {"spark", 0}}, Json{{"left", 1}}}) {
            Json j = was;
            j["stun"] = bad;
            two.build();
            REQUIRE(two.it().load(two.ctx, j));
            CHECK(two.it().stunned() == 0.0f);
        }
    }
}
