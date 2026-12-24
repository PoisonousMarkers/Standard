// Found things thrown as they are: the rocket motor, the pulse emitter and the tin. How they fly and go off, and what
// that does in the game to machines and to you.
#include "Fight.h"
#include "Hearing.h"
#include "Sim.h"
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
using E = GadgetEvent;

struct Bench : YardWorld {
    Gadgets gadgets{world, physics, tuning.gadgets};
    GadgetInput press;
    Hands hands;
    struct Line { float time; GadgetEvent event; };
    std::vector<Line> log;
    float time = 0.0f;
    std::function<float(const vec3&)> water = [this](const vec3& p) { return yard.tank.contains(p) ? Yard::kWater : -1.0e9f; };

    Bench() { stand({-20, 0, -35}, {1, 0, 0}); }
    void stand(const vec3& feet, const vec3& forward) {
        hands.chest = feet + vec3(0, 1.17f, 0);
        hands.grip = hands.eye = feet + vec3(0, 1.42f, 0);
        hands.forward = glm::normalize(forward);
    }
    void run(float seconds) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds / kDt)); ++i) {
            time += kDt;
            for (const GadgetEvent& e : gadgets.step(press, hands, water, kDt)) log.push_back({time, e});
            press.select = -1;
            press.cycle = press.cancel = false;
            physics.step(kDt);
        }
    }
    void use(Gadget g, int have = 1) {
        gadgets.setCount(g, have);
        press.select = static_cast<int>(g);
        press.held = true;
        run(kDt);
        press.held = false;
        run(kDt);
    }
    int count(E::What w) const {
        return static_cast<int>(std::count_if(log.begin(), log.end(), [&](const Line& l) { return l.event.what == w; }));
    }
    const Line& first(E::What w) const {
        for (const Line& l : log)
            if (l.event.what == w) return l;
        FAIL("no such event: " << w);
        return log.front();
    }
};

struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    std::vector<FxEvent> fx;

    explicit Play(wl::Area area) {
        sim.tryGadgets();
        sim.start(area);
        step(30);
    }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            sim.look(vec2(0.0f), in.fireHeld, kDt);
            sim.step(in, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
            fx.insert(fx.end(), sim.fx.begin(), sim.fx.end());
            sim.fx.clear();
        }
    }
    void run(float seconds) { step(static_cast<int>(std::lround(seconds / kDt))); }
    int count(Fx f) const {
        return static_cast<int>(std::count_if(fx.begin(), fx.end(), [&](const FxEvent& e) { return e.type == f; }));
    }
    const FxEvent& first(Fx f) const {
        for (const FxEvent& e : fx)
            if (e.type == f) return e;
        FAIL("no such effect");
        return fx.front();
    }
    const Robot& robot(RobotKind k) {
        for (const auto& r : sim.robots())
            if (r->kind() == k) return *r;
        FAIL("no such robot");
        return *sim.robots().front();
    }
    void lookAt(const vec3& p) {
        for (int i = 0; i < 6; ++i) {
            const vec3 d = glm::normalize(p - sim.camera(1.0f).eye);
            sim.setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
    }
    // As you would aim it: until the end of the drawn way lies on that spot.
    void aimThrow(Gadget g, const vec3& spot) {
        sim.gadgets().choose(g);
        const vec3 d = spot - sim.motor().feet();
        const float yaw = std::atan2(-d.x, -d.z);
        vec2 best(0.0f);
        float least = 1.0e9f;
        for (int i = 0; i < 21 * 60; ++i) { // it leaves the hand beside you, so a little to the side as well
            const float to = yaw + 0.03f * static_cast<float>(i % 21 - 10), up = -1.2f + 0.03f * static_cast<float>(i / 21);
            sim.setLook(to, up);
            const float off = glm::length(sim.gadgets().path(sim.hands(), [this](const vec3& p) { return sim.waterAt(p); }).back() - spot);
            if (off < least) least = off, best = {to, up};
        }
        CAPTURE(best.x - yaw);
        CAPTURE(best.y);
        REQUIRE(least < 0.6f);
        sim.setLook(best.x, best.y);
    }
    void use(Gadget g) {
        sim.gadgets().setCount(g, 1);
        sim.gadgetInput = {.select = static_cast<int>(g), .held = true};
        step(2);
        sim.gadgetInput.held = false;
        step(1);
    }
};
} // namespace

// --- Hands -----------------------------------------------------------------------------------

TEST_CASE("found: nobody starts with one, and the pad's next one leaves out those you have none of") {
    Bench b;
    for (const Gadget g : {Gadget::RocketMotor, Gadget::PulseEmitter, Gadget::Tin}) CHECK(b.gadgets.count(g) == 0);
    const auto next = [&] {
        b.press.cycle = true;
        b.run(kDt);
        return b.gadgets.chosen();
    };
    b.gadgets.setCount(Gadget::PulseEmitter, 1);
    CHECK(next() == Gadget::FogPot);
    CHECK(next() == Gadget::LimpetCharge);
    CHECK(next() == Gadget::PulseEmitter);
    CHECK(next() == Gadget::DecoyBell);
    b.press.select = static_cast<int>(Gadget::Tin); // chosen all the same with its key; the hand stays empty
    b.press.held = true;
    b.run(0.2f);
    CHECK(b.gadgets.chosen() == Gadget::Tin);
    CHECK(b.count(E::None) == 1);
    CHECK_FALSE(b.gadgets.aiming());
}

// --- The motor --------------------------------------------------------------------------------

TEST_CASE("found: a motor catches at the first touch, skids and bursts once") {
    Bench b;
    b.use(Gadget::RocketMotor);
    CHECK(b.gadgets.count(Gadget::RocketMotor) == 0);
    b.run(4.0f);
    REQUIRE(b.count(E::Lit) == 1);
    REQUIRE(b.count(E::Bursts) == 1);
    CHECK(b.first(E::Lit).time == b.first(E::Bounced).time);
    CHECK(b.first(E::Bursts).time - b.first(E::Lit).time == doctest::Approx(b.tuning.gadgets.motorBurns).epsilon(0.05));
    CHECK(b.count(E::Skids) >= 4);
    const vec3 skid = b.first(E::Bursts).event.thing.position - b.first(E::Lit).event.thing.position;
    CHECK(glm::length(skid) > 3.0f);
    CHECK(glm::length(skid) < b.tuning.gadgets.motorBurns * b.tuning.gadgets.motorSpeed + 1.0f);
    CHECK(b.gadgets.things().empty());
}

TEST_CASE("found: whatever way a motor skids, it stays out of the walls") {
    Bench b;
    int bursts = 0, inside = 0;
    for (const vec3& at : {vec3(-51.4f, 0, 1.4f), vec3(-32, 0, -10), vec3(39, 0, -12), vec3(24, 0, 24), vec3(8, 2.2f, 29)})
        for (int i = 0; i < 16; ++i) {
            const float yaw = math::kTau * static_cast<float>(i) / 16.0f;
            b.stand(at, {std::sin(yaw), -0.3f, std::cos(yaw)});
            b.log.clear();
            b.use(Gadget::RocketMotor);
            b.run(4.0f);
            bursts += b.count(E::Bursts);
            if (b.count(E::Bursts)) inside += !b.physics.overlapSphere(b.first(E::Bursts).event.thing.position, 0.05f, kLayerWorld, false).empty() && b.first(E::Bursts).event.thing.position.y > Yard::kWater + 0.01f;
        }
    CHECK(bursts == 5 * 16);
    CHECK(inside == 0);
}

TEST_CASE("found: in the water a motor only burns, and bursts there") {
    Bench b;
    b.stand({26, 0, 20}, {1, -0.1f, 0});
    b.use(Gadget::RocketMotor);
    b.run(4.0f);
    REQUIRE(b.count(E::Bursts) == 1);
    CHECK(b.first(E::Bursts).event.thing.position == b.first(E::Lit).event.thing.position);
}

TEST_CASE("found: a motor that runs into a machine bursts there: far from a limpet on its plates") {
    int plates = 0, hits = 0;
    for (int i = 0; i < 6; ++i) {
        CAPTURE(i);
        const vec3 side(i % 2 == 0 ? 1 : -1, 0, 0);
        Play g(wl::Area::Range);
        const Robot& d = g.robot(RobotKind::Dummy);
        if (i >= 2) // it turns: until one of its armoured sides looks this way
            for (int k = 0; k < 3600 && std::abs(yawRight(d.yaw()).x) < 0.97f; ++k) g.step();
        const vec3 foot(d.position().x, 0, d.position().z);
        g.sim.motor().teleport(foot + side * 6.0f);
        g.step(20);
        vec3 spot = foot + side * 3.0f; // short of it: it skids the rest, and not straight
        if (i >= 4) { // right at the plate on that side
            float nearest = 1.0e9f;
            for (auto [e, shape] : g.world.registry().view<HitShape>().each()) {
                if (shape.robot != d.id() || shape.part < 0 || d.body().parts[static_cast<size_t>(shape.part)].name.rfind("plate_hull", 0) != 0) continue;
                const vec3 at(g.world.worldMatrix(e)[3]);
                if (const float off = glm::length(at - g.sim.motor().feet()); off < nearest) nearest = off, spot = at;
            }
        }
        g.aimThrow(Gadget::RocketMotor, spot);
        const float core = d.body().core, most = g.tuning.gadgets.motorDamage;
        std::vector<float> before;
        for (const BodyPart& p : d.body().parts) before.push_back(p.health);
        g.use(Gadget::RocketMotor);
        g.run(3.0f);
        REQUIRE(g.count(Fx::RocketBurst) == 1);
        int touched = 0;
        for (size_t i = 0; i < before.size(); ++i) {
            const BodyPart& p = d.body().parts[i];
            const float took = before[i] - p.health;
            if (took <= 0.0f) continue;
            ++touched;
            CHECK(took <= most + 0.01f);
            if (p.kind != PartKind::Plate) continue;
            ++plates;
            CHECK(took <= g.tuning.gadgets.motorPlates * most + 0.01f);
            CHECK(took < 0.2f * g.tuning.gadgets.limpetDamage);
            CHECK(d.body().core == core); // a plate that holds keeps all of it off
        }
        CHECK(touched <= 1); // the first thing it meets
        hits += touched == 1 || d.body().core < core;
        CHECK(g.sim.health() == doctest::Approx(g.tuning.health.health)); // you stood well off
    }
    CHECK(hits == 6);
    CHECK(plates > 0);
}

TEST_CASE("found: the burst of a motor hurts you too, and is heard like a limpet") {
    Play g(wl::Area::Range);
    g.sim.setLook(0.0f, -1.2f); // at your own feet
    g.tuning.gadgets.motorSpeed = 0.0f;
    g.use(Gadget::RocketMotor);
    g.run(0.6f);
    float loud = 0.0f;
    for (int i = 0; i < 90; ++i) {
        g.step();
        loud = std::max(loud, g.sim.hearing().loudest());
    }
    REQUIRE(g.count(Fx::RocketBurst) == 1);
    CHECK(g.sim.health() < g.tuning.health.health);
    CHECK(g.sim.health() >= g.tuning.health.health - g.tuning.gadgets.motorHurts);
    CHECK(loud == doctest::Approx(g.tuning.hearing.blast));
}

// --- The emitter ------------------------------------------------------------------------------

TEST_CASE("found: an emitter pulses once, a moment after it touches something") {
    Bench b;
    b.use(Gadget::PulseEmitter);
    b.run(6.0f);
    REQUIRE(b.count(E::Pulse) == 1);
    CHECK(b.first(E::Pulse).time - b.first(E::Bounced).time == doctest::Approx(b.tuning.gadgets.pulseDelay).epsilon(0.05));
    CHECK(b.gadgets.things().empty());
}

TEST_CASE("found: on dry ground a pulse stops what is near, nothing further off, and not you") {
    Play g(wl::Area::Pen);
    const Robot& d = g.robot(RobotKind::Drover);
    g.sim.motor().teleport(vec3(d.position().x, 0, d.position().z) + vec3(3.5f, 0, 0));
    g.step(5);
    g.lookAt(d.position() + vec3(1.0f, 0, 0));
    g.use(Gadget::PulseEmitter);
    float health = g.sim.health();
    for (int i = 0; i < 240 && g.count(Fx::EmitterPulse) == 0; ++i) health = g.sim.health(), g.step();
    REQUIRE(g.count(Fx::EmitterPulse) == 1);
    CHECK(g.first(Fx::EmitterPulse).value == 0);
    CHECK(g.first(Fx::EmitterPulse).strength == g.tuning.gadgets.pulseReach);
    CHECK(d.stunned() > 0.0f);
    CHECK(g.sim.health() == health);
    for (const auto& r : g.sim.robots())
        if (glm::length(r->position() - d.position()) > 15.0f) CHECK(r->stunned() == 0.0f);
}

TEST_CASE("found: shallow water carries a pulse further, and to you") {
    const float shallow = [] { // the first step of the tank
        Play g(wl::Area::Water);
        for (float x = 28.5f; x < 56.0f; x += 0.5f)
            if (const RayHit f = g.physics.raycast(Ray{{x, -0.02f, 20}, -math::kUp}, 5.0f, kLayerWorld); f && Yard::kWater - f.point.y > 0.3f && Yard::kWater - f.point.y < 1.3f) return x;
        return 0.0f;
    }();
    REQUIRE(shallow > 0.0f);
    for (const bool wet : {true, false}) {
        CAPTURE(wet);
        Play g(wl::Area::Water);
        const vec3 lies = wet ? vec3(shallow + 0.3f, -0.05f, 24.0f) : vec3(26.5f, 0.0f, 21.0f);
        g.sim.motor().teleport({shallow + 0.3f, -0.8f, 14.5f}); // 9.5 m off: only the water reaches that far
        g.run(1.0f);
        REQUIRE(g.sim.motor().waterDepth() > 0.1f);
        REQUIRE(g.sim.motor().waterDepth() < g.tuning.gadgets.pulseWetDepth);
        const float health = g.sim.health();
        g.aimThrow(Gadget::PulseEmitter, lies);
        g.use(Gadget::PulseEmitter);
        g.run(4.0f);
        REQUIRE(g.count(Fx::EmitterPulse) == 1);
        const FxEvent& e = g.first(Fx::EmitterPulse);
        const float far = flat(e.position, g.sim.motor().feet());
        CAPTURE(e.position.x);
        CAPTURE(e.position.z);
        CHECK(far > g.tuning.gadgets.pulseReach - 2.0f);
        CHECK(e.value == (wet ? 1 : 0));
        CHECK(g.sim.health() == doctest::Approx(health - (wet && far < g.tuning.gadgets.pulseWetReach ? g.tuning.gadgets.pulseHurts : 0.0f)));
    }
}

// --- The tin ----------------------------------------------------------------------------------

TEST_CASE("found: a tin clatters once where it first touches, lies there for a while, and is gone") {
    Bench b;
    b.use(Gadget::Tin);
    b.run(10.0f);
    CHECK(b.count(E::Clatter) == 1);
    CHECK(b.first(E::Clatter).time == b.first(E::Bounced).time);
    CHECK(b.gadgets.things().size() == 1);
    b.run(b.tuning.gadgets.tinLies);
    CHECK(b.gadgets.things().empty());
    Bench w; // in the water nobody hears it
    w.stand({26, 0, 20}, {1, -0.1f, 0});
    w.use(Gadget::Tin);
    w.run(3.0f);
    CHECK(w.count(E::Landed) == 1);
    CHECK(w.count(E::Clatter) == 0);
}

namespace {
struct Loud : Fight {
    Hearing hearing{tuning.hearing};
    std::function<bool(const Robot&)> awake = [](const Robot&) { return true; };
    Loud() { hearing.setRules(true); }
    void step() {
        hearing.step(ctx, robots, awake, kDt);
        Fight::step();
    }
    void run(float seconds) {
        for (float s = 0.0f; s < seconds - 0.5f * kDt; s += kDt) step();
    }
};
} // namespace

TEST_CASE("found: a machine goes to look at a tin, and minds no other for a minute") {
    Loud f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    f.run(1.0f);
    REQUIRE(d.mood() == Mood::Working);
    const vec3 at = d.position() + vec3(9, 0, 0);
    f.hearing.make(wl::Sound::Tin, at);
    f.run(0.2f);
    CHECK(d.mood() == Mood::Curious);
    CHECK(f.hearing.knowsTins(d.id()));
    float nearest = flat(d.position(), at);
    for (int i = 0; i < 600; ++i) f.step(), nearest = std::min(nearest, flat(d.position(), at));
    CHECK(nearest < 7.0f);
    f.run(30.0f);
    REQUIRE(d.mood() == Mood::Working);
    f.hearing.make(wl::Sound::Tin, d.position() + vec3(5, 0, 0));
    f.run(0.2f);
    CHECK(d.mood() == Mood::Working); // not again
    f.hearing.start(wl::Sound::SupplyCase, d.position() + vec3(5, 0, 0)); // other sounds as ever
    f.run(0.2f);
    CHECK(d.mood() == Mood::Curious);
    f.run(30.0f);
    CHECK_FALSE(f.hearing.knowsTins(d.id()));
    REQUIRE(d.mood() == Mood::Working);
    f.hearing.make(wl::Sound::Tin, d.position() + vec3(5, 0, 0));
    f.run(0.2f);
    CHECK(d.mood() == Mood::Curious);
}

TEST_CASE("found: a tin out of earshot, or thrown at one that fights you, does nothing") {
    Loud f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    f.run(0.5f);
    f.hearing.make(wl::Sound::Tin, d.position() + vec3(f.tuning.hearing.tin + 0.5f, 0, 0));
    f.run(0.1f);
    CHECK(d.mood() == Mood::Working);
    CHECK_FALSE(f.hearing.knowsTins(d.id()));
    f.me.feet = d.position() + d.facing() * 8.0f;
    f.me.feet.y = 0.0f;
    for (int i = 0; i < 600 && d.mood() != Mood::Hostile; ++i) f.step();
    REQUIRE(d.mood() == Mood::Hostile);
    f.hearing.make(wl::Sound::Tin, d.position() + vec3(3, 0, 0));
    f.run(0.1f);
    CHECK(d.mood() == Mood::Hostile);
    CHECK_FALSE(f.hearing.knowsTins(d.id()));
}

TEST_CASE("found: who has heard a tin is saved; an older save has nobody, and a damaged list loses only what is damaged") {
    Loud f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    f.hearing.make(wl::Sound::Tin, d.position() + vec3(5, 0, 0));
    f.run(3.0f);
    REQUIRE(f.hearing.knowsTins(d.id()));
    const Json was = Json::parse(f.hearing.save().dump());
    Hearing h(f.tuning.hearing);
    REQUIRE(h.load(was));
    CHECK(h.knowsTins(d.id()));
    CHECK(h.save() == was);
    Json old = was;
    old.erase("tins");
    REQUIRE(h.load(old));
    CHECK_FALSE(h.knowsTins(d.id()));
    Json bad = was;
    bad["tins"] = Json::array({3, {{"robot", "x"}, {"left", 4}}, {{"robot", 9}, {"left", 1.0e6}}});
    REQUIRE(h.load(bad));
    CHECK(h.knowsTins(9));
    CHECK(h.save()["tins"].size() == 1);
    CHECK(h.save()["tins"][0]["left"].get<float>() == f.tuning.hearing.tinForgets);
    bad["tins"] = "x";
    REQUIRE(h.load(bad));
}
