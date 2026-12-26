// The line gun, through the whole simulation without a screen: a plate pulled off, a machine tripped, and a
// line across that you hang from. The raid's side of it is in test_raid_game.cpp and test_campaign.cpp.
#include "LineGun.h"
#include "Sim.h"
#include "YardWorld.h"
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
constexpr float kEast = -0.5f * math::kPi, kWest = 0.5f * math::kPi;

struct YardPlay {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    std::vector<FxEvent> fx;
    std::vector<std::string> notices;

    explicit YardPlay(wl::Area area = wl::Area::Range) {
        sim.tryGadgets();
        sim.start(area);
        step(20);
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
            if (!sim.notice.empty()) notices.push_back(std::exchange(sim.notice, {}));
            in.firePressed = in.jumpPressed = in.reloadPressed = in.rollPressed = in.healPressed = false;
            in.selectWeapon = -1;
        }
    }
    void run(float seconds) { step(static_cast<int>(std::lround(seconds / kDt))); }
    bool until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return true;
            step();
        }
        return done();
    }
    void place(const vec3& at, float yaw = 0.0f) {
        sim.motor().teleport(at);
        sim.setLook(yaw, 0.0f);
        step(15);
    }
    void aimAt(const vec3& p) {
        for (int i = 0; i < 6; ++i) {
            const vec3 d = glm::normalize(p - sim.camera(1.0f).eye);
            sim.setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
    }
    int count(Fx f) const {
        return static_cast<int>(std::count_if(fx.begin(), fx.end(), [&](const FxEvent& e) { return e.type == f; }));
    }
    bool said(const std::string& what) const {
        return std::any_of(notices.begin(), notices.end(), [&](const std::string& n) { return n.find(what) != std::string::npos; });
    }
    Robot& robot(RobotKind k) {
        for (const auto& r : sim.robots())
            if (r->kind() == k) return *r;
        FAIL("no such robot");
        return *sim.robots().front();
    }
    // Turns to a piece of that part which can be hit from here. False: none can.
    bool aimAtPart(const Robot& r, const std::string& part) {
        const int index = r.body().find(part.c_str());
        REQUIRE_MESSAGE(index >= 0, part);
        for (auto [e, shape] : world.registry().view<HitShape>().each()) {
            if (shape.robot != r.id() || shape.part != index) continue;
            const mat4 at = world.worldMatrix(e);
            for (const float y : {0.0f, 0.3f, -0.3f})
                for (const float x : {0.0f, 0.3f, -0.3f}) {
                    aimAt(vec3(at * vec4(x, y, x, 1.0f)));
                    const LineAim a = sim.lineAim();
                    if (a.robot == r.id() && a.part == index) return true;
                }
        }
        return false;
    }
    bool aimAtAny(const Robot& r, LineOn what) {
        for (const BodyPart& p : r.body().parts)
            if (!p.broken && r.body().find(p.name.c_str()) >= 0 && aimAtPart(r, p.name) && sim.lineAim().on == what) return true;
        return false;
    }
    void shoot() { // the key down for a moment and up again
        sim.lineInput.held = true;
        step(3);
        sim.lineInput.held = false;
        step();
    }
    bool shot() { // and the hook gets there
        shoot();
        return until([&] { return sim.line().state() != LineGun::State::Flying; }, 2.0f);
    }
    void use() { sim.gadgetInput.usePressed = true, step(); }
    vec3 feet() const { return sim.motor().feet(); }
    MoveState body() const { return sim.motor().state(); }
};

// Only this fixture can equip the retired tool, to keep the legacy physics covered.
struct Play : YardPlay {
    explicit Play(wl::Area area = wl::Area::Range) : YardPlay(area) {
        const_cast<LineGun&>(sim.line()).setHas(true);
    }
};

// The still Drover, with its side to you.
Robot& still(Play& p, float away = 6.0f) {
    Robot& d = p.robot(RobotKind::Dummy);
    d.hold(0.0f, 0.0f, false);
    p.place(d.position() + vec3(-away, 0, 0), kEast);
    return d;
}
int plates(const Robot& r) {
    return static_cast<int>(std::count_if(r.body().parts.begin(), r.body().parts.end(), [](const BodyPart& p) { return p.kind == PartKind::Plate && !p.broken; }));
}
float flatLength(const vec3& v) { return glm::length(vec2(v.x, v.z)); }
} // namespace

TEST_CASE("yard: stale line input neither equips a tool nor interferes with firing or gadgets") {
    YardPlay p;
    REQUIRE_FALSE(p.sim.line().has());
    p.sim.lineInput.held = true;
    p.step(5);
    CHECK_FALSE(p.sim.line().busy());
    CHECK_FALSE(p.sim.stance().gunLowered);
    CHECK_FALSE(p.said("line gun"));
    p.in.firePressed = true;
    p.step(10);
    CHECK(p.count(Fx::MuzzleFlash) == 1);
    CHECK(p.count(Fx::LineFire) == 0);

    p.sim.restart();
    p.step(30);
    p.sim.gadgetInput = {.select = 0, .held = true};
    p.sim.lineInput.held = true;
    p.step(3);
    CHECK(p.sim.gadgets().aiming());
    CHECK_FALSE(p.sim.line().has());
    CHECK_FALSE(p.sim.save().contains("line"));
}

// --- In the hand ------------------------------------------------------------------------------

TEST_CASE("line gun: held it is aimed with the gun down, R puts it away, and letting go shoots it") {
    Play p;
    p.sim.setLook(kEast, 0.3f);
    p.sim.lineInput.held = true;
    p.step(3);
    CHECK(p.sim.line().aiming());
    CHECK(p.sim.stance().gunLowered);
    p.in.firePressed = p.in.fireHeld = true;
    p.step(20);
    p.in.fireHeld = false;
    CHECK(p.count(Fx::MuzzleFlash) == 0);
    p.in.reloadPressed = true;
    p.step(2);
    CHECK_FALSE(p.sim.line().aiming());
    CHECK_FALSE(p.sim.guns().reloading());
    p.step(30); // the key is still down: it stays away
    CHECK_FALSE(p.sim.line().busy());
    p.sim.lineInput.held = false;
    p.step(5);
    CHECK(p.count(Fx::LineFire) == 0);

    p.shoot();
    CHECK(p.count(Fx::LineFire) == 1);
    // It has no ammunition, only a moment to wind in: a key held meanwhile takes it out as soon as it can.
    p.sim.lineInput.held = true;
    p.step(3);
    CHECK_FALSE(p.sim.line().aiming());
    REQUIRE(p.until([&] { return p.sim.line().state() == LineGun::State::Reeling; }, 2.0f));
    CHECK(p.until([&] { return p.sim.line().aiming(); }, p.tuning.lineGun.reelIn + 0.1f));
}

TEST_CASE("line gun: it is heard from less far than the quietest gun, and it is no gunfight") {
    Play p(wl::Area::Pen); // shots in the firing lane are no fight either
    for (const WeaponTuning& w : p.tuning.weapons) CHECK(p.tuning.lineGun.noise < w.noise);
    p.sim.setHealth(1.0e6f);
    p.sim.setLook(kEast, 0.3f);
    p.shoot();
    CHECK(p.sim.lastNoise() == doctest::Approx(p.tuning.lineGun.noise).epsilon(0.1));
    p.run(3.0f);
    p.shoot();
    p.run(0.5f);
    CHECK(p.count(Fx::LineFire) == 2);
    CHECK(p.sim.hearing().fightTime() == 0.0f);
}

TEST_CASE("line gun: not with a gadget in the hand, nor the other way round") {
    Play p;
    p.sim.gadgetInput = {.select = 0, .held = true};
    p.step(3);
    REQUIRE(p.sim.gadgets().aiming());
    p.sim.lineInput.held = true;
    p.step(3);
    CHECK_FALSE(p.sim.line().aiming());
    CHECK(p.sim.gadgets().aiming());
    p.sim.lineInput.held = p.sim.gadgetInput.held = false;
    p.run(1.0f);
    p.sim.lineInput.held = true;
    p.step(3);
    REQUIRE(p.sim.line().aiming());
    p.sim.gadgetInput = {.select = 0, .held = true};
    p.step(3);
    CHECK(p.sim.line().aiming());
    CHECK_FALSE(p.sim.gadgets().aiming());
}

TEST_CASE("line gun: the dot says what it would do there") {
    Play p;
    const float length = p.tuning.lineGun.length;
    const Robot& d = still(p);
    REQUIRE(p.aimAtAny(d, LineOn::Plate));
    CHECK(lineSays(p.sim.lineAim(), length) == "Strip the plate");
    REQUIRE(p.aimAtAny(d, LineOn::Wheel));
    CHECK(lineSays(p.sim.lineAim(), length) == "Trip it");
    p.place({-40, 0, -35}, kEast);
    p.aimAt({31, 2.0f, -35}); // the wall behind the targets, 71 m off
    CHECK(p.sim.lineAim().on == LineOn::TooFar);
    CHECK(lineSays(p.sim.lineAim(), length) == "Too far, 25 m");
    p.place({15, 0, -32}, kEast);
    p.aimAt({31, 3.0f, -32});
    REQUIRE(p.sim.lineAim().on == LineOn::Wall);
    CHECK(lineSays(p.sim.lineAim(), length) == "Fix a line, 16 m");
}

// --- Plates -------------------------------------------------------------------------------------

TEST_CASE("line gun: the winch takes a plate off a machine, once the winch time is up and not before") {
    for (const float winch : {2.5f, 1.8f}) { // as it comes, and with the winch room's second level
        CAPTURE(winch);
        Play p;
        p.tuning.lineGun.winchTime = winch;
        Robot& d = still(p);
        const int before = plates(d);
        const float core = d.body().core;
        REQUIRE(p.aimAtAny(d, LineOn::Plate));
        const int part = p.sim.lineAim().part;
        REQUIRE(p.shot());
        REQUIRE(p.sim.line().pulling());
        CHECK(p.count(Fx::LineHit) == 1);
        p.run(winch - 0.15f);
        CHECK(plates(d) == before);
        CHECK(p.sim.line().pulled() > 0.9f);
        p.run(0.3f);
        CHECK(plates(d) == before - 1);
        CHECK(d.body().parts[static_cast<size_t>(part)].broken);
        CHECK(p.count(Fx::LineTear) == 1);
        CHECK(p.count(Fx::PlateBreak) == 1); // as if it had been shot off
        CHECK(d.body().core == core);
        CHECK(p.sim.line().state() == LineGun::State::Reeling);
        CHECK(p.count(Fx::MuzzleFlash) == 0);
    }
}

TEST_CASE("line gun: while it pulls you walk, but don't run and don't shoot") {
    Play p;
    Robot& d = still(p, 8.0f);
    REQUIRE(p.aimAtAny(d, LineOn::Plate));
    REQUIRE(p.shot());
    REQUIRE(p.sim.line().pulling());
    const vec3 from = p.feet();
    p.in.move = {1, 0};
    p.in.sprint = p.in.fireHeld = p.in.firePressed = true;
    float fastest = 0.0f;
    for (int i = 0; i < 90; ++i) {
        p.step();
        fastest = std::max(fastest, p.sim.motor().horizontalSpeed());
    }
    CHECK(p.sim.line().pulling());
    CHECK(flatLength(p.feet() - from) > 1.5f);
    CHECK(fastest < p.tuning.move.aimSpeed + 0.2f);
    CHECK_FALSE(p.sim.motor().sprinting());
    CHECK(p.count(Fx::MuzzleFlash) == 0);
}

TEST_CASE("line gun: the hook lets go when you roll, are hit hard, go too far or lose sight of the plate") {
    Play p;
    Robot& d = still(p);
    const int before = plates(d);
    REQUIRE(p.aimAtAny(d, LineOn::Plate));
    REQUIRE(p.shot());
    REQUIRE(p.sim.line().pulling());
    bool lets = true;
    SUBCASE("a roll") { p.in.rollPressed = true; }
    SUBCASE("a hard hit") { p.sim.context().hurtPlayer(p.tuning.lineGun.hardHit, p.feet() + vec3(-1, 1, 0)); }
    SUBCASE("a scratch") { p.sim.context().hurtPlayer(p.tuning.lineGun.hardHit - 1.0f, p.feet() + vec3(-1, 1, 0)), lets = false; }
    SUBCASE("R") { p.in.reloadPressed = true; }
    SUBCASE("another gun") { p.in.selectWeapon = kScupper; }
    SUBCASE("too far") { p.sim.motor().teleport({-50, 0, -34}); }
    SUBCASE("a wall between") { p.sim.motor().teleport(d.position() + vec3(-1, 0, 7.5f)); } // behind the lane's wall
    SUBCASE("shot off before") {
        const int part = d.body().find(d.body().parts[static_cast<size_t>(p.sim.lineAim().part)].name.c_str());
        d.hit(p.sim.context(), kNullEntity, part, 1000.0f, 1.0f, d.position(), {1, 0, 0});
    }
    p.run(1.0f);
    CHECK(p.sim.line().pulling() == !lets);
    p.run(3.0f);
    if (!lets) CHECK(plates(d) == before - 1);
    else CHECK(p.count(Fx::LineTear) == 0);
    CHECK((p.count(Fx::LineLoose) == 1) == lets);
}

TEST_CASE("line gun: on a Bulwark one plate of a side comes off at a time, it turns on you and pulls you") {
    Play p(wl::Area::Heavy);
    Robot& b = p.robot(RobotKind::Bulwark);
    p.place(b.position() + b.facing() * 14.0f, 0.0f);
    p.sim.setHealth(1.0e6f);
    p.tuning.lineGun.hardHit = 1.0e6f;
    REQUIRE(p.aimAtAny(b, LineOn::Plate));
    const size_t tiles = b.tilesLeft();
    REQUIRE(p.shot());
    REQUIRE(p.sim.line().pulling());
    CHECK(b.mood() == Mood::Hostile);
    const float away = flatLength(b.position() - p.feet());
    p.run(1.0f);
    CHECK(p.sim.line().pulling());
    CHECK(flatLength(b.position() - p.feet()) < away - 0.4f);
    p.run(1.8f);
    CHECK(b.tilesLeft() == tiles - 1);
    CHECK(p.count(Fx::PlateBreak) == 1);
    p.run(1.5f);
    // Its wheels are too big to fall over a line.
    if (p.aimAtAny(b, LineOn::HeavyWheel)) CHECK(lineSays(p.sim.lineAim(), 25.0f) == "Too heavy to trip");
    CHECK_FALSE(b.trip(p.sim.context(), 3.0f, 8.0f));
}

TEST_CASE("line gun: nothing on a Gantry holds a hook") {
    YardWorld y;
    std::vector<FxEvent> fx;
    std::mt19937 rng(1);
    RobotContext c;
    c.world = &y.world, c.physics = &y.physics, c.nav = &y.nav, c.art = &y.art, c.tuning = &y.tuning, c.fx = &fx, c.rng = &rng;
    Robot g(c, 1, RobotKind::Gantry, {18, 0, -66}, 0.0f, y.yard.heavy, {{18, 0, -66}});
    for (int i = 0; i < static_cast<int>(g.body().parts.size()); ++i) CHECK(g.holds(i) == Robot::Hold::Nothing);
    CHECK_FALSE(g.trip(c, 3.0f, 8.0f));
}

// --- Wheels -------------------------------------------------------------------------------------

TEST_CASE("line gun: a Drover trips over a line, lies for three seconds with its radiator open, and not again at once") {
    Play p(wl::Area::Pen);
    p.sim.setHealth(1.0e6f);
    Robot& d = p.robot(RobotKind::Drover);
    p.place(d.position() - d.facing() * 6.0f + vec3(1.5f, 0, 0));
    REQUIRE(p.until([&] { return p.aimAtAny(d, LineOn::Wheel); }, 3.0f));
    REQUIRE(p.shot());
    REQUIRE(d.lies());
    CHECK(d.mood() != Mood::Working);
    p.run(0.6f);
    const vec3 at = d.position();
    CHECK(d.louvre() > 0.99f); // the weak point is bare
    CHECK(d.chassis()->sunk() > 0.8f);
    p.fx.clear();
    p.run(1.5f);
    CHECK(d.lies());
    CHECK(flatLength(d.position() - at) < 0.01f);
    CHECK(p.count(Fx::RobotMuzzle) == 0);
    CHECK_FALSE(d.tripsAgain());
    CHECK_FALSE(d.trip(p.sim.context(), 3.0f, 8.0f));
    p.run(1.2f);
    CHECK_FALSE(d.lies());
    CHECK(d.chassis()->sunk() == 0.0f);
    if (p.aimAtAny(d, LineOn::Resting)) CHECK(lineSays(p.sim.lineAim(), 25.0f) == "It won't trip again yet");
    p.run(p.tuning.lineGun.tripRest - 1.0f);
    CHECK_FALSE(d.tripsAgain());
    p.run(1.2f);
    CHECK(d.tripsAgain());
}

TEST_CASE("line gun: a Picker trips too, and one that is broken where it lies stays down") {
    Play p(wl::Area::Arena);
    Robot& r = p.robot(RobotKind::Picker);
    REQUIRE(r.trip(p.sim.context(), 3.0f, 8.0f));
    p.run(0.5f);
    CHECK(r.lies());
    const float sunk = r.chassis()->sunk();
    CHECK(sunk > 0.8f);
    for (int i = 0; i < 50 && !r.dead(); ++i) r.hit(p.sim.context(), kNullEntity, 0, 1000.0f, 1.0f, r.position(), {1, 0, 0});
    REQUIRE(r.dead());
    CHECK_FALSE(r.lies());
    for (int i = 0; i < 60; ++i) {
        p.step();
        CHECK(r.chassis()->sunk() >= sunk - 1.0e-3f);
    }
}

// --- Lines that hang -----------------------------------------------------------------------------

namespace {
// The yard's three blocks, 3 m high: over the gap of 6 m between the last two.
constexpr vec3 kBlock{-10.4f, 3.0f, 29.0f};
void across(Play& p) {
    p.place(kBlock, kWest);
    p.aimAt({-17.0f, 2.7f, 29.0f});
    REQUIRE(p.sim.lineAim().on == LineOn::Wall);
    REQUIRE(p.shot());
    REQUIRE(p.sim.line().lines().size() == 1);
    p.run(1.5f);
}
} // namespace

TEST_CASE("line gun: a line to a roof edge takes you across, and hand over hand back up it") {
    Play p(wl::Area::Course);
    across(p);
    REQUIRE(p.sim.line().endInReach(p.sim.lineHands()));
    p.use();
    REQUIRE(p.sim.line().riding());
    p.step(2);
    CHECK(p.body() == MoveState::Hang);
    CHECK(p.sim.stance().gunLowered);
    float lowest = 10.0f, fastest = 0.0f;
    for (float t = 0.0f; t < 12.0f && p.sim.line().riding(); t += kDt) {
        p.step();
        fastest = std::max(fastest, p.sim.line().riding() ? p.sim.line().riding()->speed : 0.0f);
        lowest = std::min(lowest, p.feet().y);
    }
    CHECK(fastest > 1.5f * p.tuning.lineGun.handOverHand); // it starts over your head and ends at an edge as high as your feet: down
    CHECK(lowest < 2.6f);
    CHECK(lowest > 0.5f); // never down on the ground between them
    REQUIRE(p.until([&] { return p.body() == MoveState::Ground; }, 2.0f));
    CHECK(p.feet().x < -17.0f);
    CHECK(p.feet().y == doctest::Approx(3.0f).epsilon(0.02));
    CHECK(p.sim.health() == 100.0f);

    // From there back: the same line, from its other end.
    p.run(0.3f);
    REQUIRE(p.sim.line().endInReach(p.sim.lineHands()));
    CHECK(p.sim.line().endInReach(p.sim.lineHands())->hook);
    p.use();
    fastest = 0.0f;
    REQUIRE(p.until([&] {
        fastest = std::max(fastest, p.sim.line().riding() ? p.sim.line().riding()->speed : 0.0f);
        return !p.sim.line().riding() && p.body() == MoveState::Ground;
    }, 12.0f));
    CHECK(fastest == doctest::Approx(p.tuning.lineGun.handOverHand).epsilon(0.1));
    CHECK(p.feet().x > -11.0f);
    CHECK(p.feet().y == doctest::Approx(3.0f).epsilon(0.02));
}

TEST_CASE("line gun: on a line you can let go, turn round and be shot") {
    Play p(wl::Area::Course);
    across(p);
    p.use();
    p.run(2.0f);
    REQUIRE(p.body() == MoveState::Hang);
    SUBCASE("jump lets go") {
        p.in.jumpPressed = true;
        p.step();
        CHECK_FALSE(p.sim.line().riding());
        CHECK(p.body() == MoveState::Air);
        REQUIRE(p.until([&] { return p.body() == MoveState::Ground; }, 2.0f));
        CHECK(p.feet().y < 0.1f);
        CHECK(p.sim.line().lines().size() == 1); // the line stays
    }
    SUBCASE("use turns you round") {
        const float x = p.feet().x;
        p.run(0.3f);
        CHECK(p.feet().x < x);
        p.use();
        REQUIRE(p.until([&] { return p.body() == MoveState::Ground; }, 8.0f));
        CHECK(p.feet().x > -11.0f);
    }
    SUBCASE("a hit hurts and does not throw you off") {
        p.sim.context().hurtPlayer(30.0f, p.feet() + vec3(0, 1, 5));
        p.step();
        CHECK(p.sim.health() == doctest::Approx(70.0f));
        CHECK(p.body() == MoveState::Hang);
    }
    SUBCASE("one that takes you down does") {
        p.sim.context().hurtPlayer(300.0f, p.feet() + vec3(0, 1, 5));
        p.step(2);
        CHECK_FALSE(p.sim.line().riding());
        CHECK(p.body() != MoveState::Hang);
    }
    SUBCASE("no gun, no gadget and no second line from there") {
        p.fx.clear();
        p.in.fireHeld = p.in.firePressed = true;
        p.sim.lineInput.held = true;
        p.sim.gadgetInput.held = true;
        p.step(10);
        CHECK(p.count(Fx::MuzzleFlash) == 0);
        CHECK_FALSE(p.sim.line().aiming());
        CHECK_FALSE(p.sim.gadgets().aiming());
    }
}

TEST_CASE("line gun: down a line you slide, faster than hand over hand, and arrive on your feet") {
    Play p(wl::Area::Water);
    p.place({43.5f, 5.72f, 34.15f}, 0.0f); // the drop tower, at its open edge
    p.aimAt({43.5f, 0.02f, 29.0f});
    CAPTURE(p.feet().y);
    CAPTURE(p.sim.lineAim().at.z);
    REQUIRE(p.sim.lineAim().on == LineOn::Wall);
    REQUIRE(p.shot());
    REQUIRE(p.sim.line().lines().size() == 1);
    p.run(1.0f);
    p.use();
    REQUIRE(p.sim.line().riding());
    float fastest = 0.0f, loudest = 0.0f;
    REQUIRE(p.until([&] {
        fastest = std::max(fastest, glm::length(p.sim.motor().velocity()));
        loudest = std::max(loudest, p.sim.lastNoise());
        return !p.sim.line().riding();
    }, 10.0f));
    CHECK(fastest > 2.5f * p.tuning.lineGun.handOverHand);
    CHECK(fastest < p.tuning.lineGun.slideSpeed + 2.6f);
    CHECK(loudest > 3.0f);
    REQUIRE(p.until([&] { return p.body() == MoveState::Ground; }, 1.0f));
    CHECK(p.feet().y < 0.1f);
    CHECK(p.sim.health() == 100.0f);
}

TEST_CASE("line gun: the oldest line goes when there is one too many") {
    for (const int most : {1, 2}) {
        CAPTURE(most);
        Play p(wl::Area::Course);
        p.tuning.lineGun.lines = most;
        across(p);
        const vec3 first = p.sim.line().lines()[0].to;
        p.aimAt({-17.0f, 2.7f, 27.5f});
        REQUIRE(p.shot());
        REQUIRE(static_cast<int>(p.sim.line().lines().size()) == most);
        const vec3 second = p.sim.line().lines().back().to;
        CHECK((p.sim.line().lines()[0].to == first) == (most == 2));
        p.run(1.5f);
        p.aimAt({-17.0f, 2.7f, 30.5f});
        REQUIRE(p.shot());
        REQUIRE(static_cast<int>(p.sim.line().lines().size()) == most);
        if (most == 2) CHECK(p.sim.line().lines()[0].to == second);
        CHECK(p.sim.line().lines().back().to != second);
    }
}

TEST_CASE("line gun: no line where nobody could hang from it, none from the air and none on a machine's wreck") {
    Play p;
    p.place({-20, 0, -33}, kEast);
    p.aimAt({-12, 0.02f, -33}); // the floor in front of you
    CHECK(p.sim.lineAim().on == LineOn::NoWay);
    p.shot();
    CHECK(p.sim.line().lines().empty());
    CHECK(p.said("No way along a line"));
    p.place({15, 0, -32}, kEast);
    p.aimAt({31, 3.0f, -32});
    REQUIRE(p.sim.lineAim().on == LineOn::Wall);
    p.in.jumpPressed = true;
    p.step(6);
    REQUIRE(p.body() == MoveState::Air);
    CHECK(p.sim.lineAim().on == LineOn::NoWay);
}

TEST_CASE("line gun: a line in a crate comes down with it") {
    Play p;
    // The crate by the pen's wall at (-31, 0, -27.2): from the west along that wall.
    p.place({-39.0f, 0, -27.2f}, kEast);
    p.aimAt({-31.4f, 1.3f, -27.2f});
    if (p.sim.lineAim().on != LineOn::Wall) p.aimAt({-31.4f, 1.3f, -27.0f});
    REQUIRE(p.sim.lineAim().on == LineOn::Wall);
    REQUIRE(p.shot());
    REQUIRE(p.sim.line().lines().size() == 1);
    p.place({-31.0f, 0, -26.2f}, math::kPi);
    for (const float yaw : {0.0f, math::kPi, kEast, kWest}) {
        if (p.sim.line().lines().empty()) break;
        for (const vec3& at : {vec3(-31.0f, 0, -26.1f), vec3(-31.0f, 0, -28.3f)}) {
            p.place(at, yaw);
            if (p.sim.distractions().inReach(p.feet(), yawForward(yaw))) p.use();
            p.step(3);
        }
    }
    CHECK(p.count(Fx::CrateTip) == 1);
    CHECK(p.sim.line().lines().empty());
    CHECK(p.count(Fx::LineLoose) == 1);
}

TEST_CASE("line gun: a line does not get you onto the wall round everything") {
    Play p;
    p.place({-46.0f, 0, 4.0f}, kWest); // towards the yard's outer wall, 4.5 m high
    p.aimAt({-60.0f, 4.3f, 4.0f});
    if (p.sim.lineAim().on != LineOn::Wall) return;
    REQUIRE(p.shot());
    p.run(1.5f);
    p.use();
    REQUIRE(p.sim.line().riding());
    p.run(15.0f);
    CHECK(p.body() == MoveState::Hang); // it ends there: you can only let go or turn round
    CHECK(p.sim.line().riding()->waits);
    p.in.jumpPressed = true;
    REQUIRE(p.until([&] { return p.body() == MoveState::Ground; }, 2.0f));
    CHECK(p.feet().x > -60.0f);
}

TEST_CASE("line gun: lines and where you hang are saved, and damaged ones refused") {
    Play p(wl::Area::Course);
    p.tuning.lineGun.lines = 2;
    across(p);
    p.aimAt({-17.0f, 2.7f, 27.5f});
    REQUIRE(p.shot());
    p.run(1.5f);
    p.use();
    p.run(1.5f);
    REQUIRE(p.sim.line().riding());
    const Json good = Json::parse(p.sim.line().save().dump());
    LineGun again(p.world, p.physics, p.tuning.lineGun);
    REQUIRE(again.load(good));
    CHECK(again.save() == good);
    REQUIRE(again.lines().size() == 2);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(again.lines()[i].last == p.sim.line().lines()[i].last);
        CHECK(again.lines()[i].ledge);
    }
    CHECK(again.grip() == p.sim.line().grip());

    const auto refused = [&](Json j) { return !again.load(j) && again.save() == good; };
    for (const Json& bad : {Json(), Json(3), Json::object(), Json::array(), Json{{"lines", 3}}}) CHECK(refused(bad));
    for (const char* key : {"from", "to", "normal", "stood"}) {
        Json j = good;
        j["lines"][0].erase(key);
        CHECK(refused(j));
        j["lines"][0][key] = Json::array({1.0, "x", 2.0});
        CHECK(refused(j));
    }
    for (const char* key : {"line", "out", "at", "speed", "hang", "slides"}) {
        Json j = good;
        j["ride"].erase(key);
        CHECK(refused(j));
        j["ride"][key] = "x";
        CHECK(refused(j));
    }
    Json j = good;
    j["ride"]["line"] = 2;
    CHECK(refused(j));
    j = good, j["ride"]["hang"] = 50.0;
    CHECK(refused(j));
    // One whose wall is no longer there is gone, with whoever hung from it.
    j = good, j["lines"][0]["to"][1] = 9.0, j["lines"][1]["to"][1] = 9.0;
    REQUIRE(again.load(j));
    CHECK(again.lines().empty());
    CHECK_FALSE(again.riding());
}
