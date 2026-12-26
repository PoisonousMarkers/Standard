#include <doctest/doctest.h>
#include "PlayerMotor.h"
#include "Footwork.h"
#include <functional>
#include <memory>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

// A flat floor and whatever a test puts on it.
struct Course {
    World world;
    PhysicsWorld physics{world};
    MovementTuning t;
    Entity player = world.create("Player");
    std::unique_ptr<PlayerMotor> motor;
    Footing footing;
    PlayerInput in;
    MotorEvents ev;
    float damage = 0.0f, noise = 0.0f;
    int jumps = 0, climbs = 0;

    Course() { box({0, -0.5f, 0}, {200, 1, 200}); }
    void box(const vec3& centre, const vec3& size, const quat& rotation = quat(1, 0, 0, 0)) {
        const Entity e = world.create(Transform{centre, rotation, size});
        world.add<RigidBody>(e, RigidBody::fixed());
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    }
    void start(const vec3& feet = vec3(0.0f)) {
        physics.sync();
        motor = std::make_unique<PlayerMotor>(physics, feet, player, t);
        run(20);
        damage = 0.0f;
    }
    void step() {
        ev = motor->step(in, footing, in.aim ? 1.0f : 0.0f, false, kDt);
        physics.step(kDt);
        in.jumpPressed = in.crouchPressed = in.rollPressed = false;
        damage += ev.fallDamage;
        noise = std::max(noise, ev.noise);
        jumps += ev.jumped;
        climbs += ev.climbStarted;
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) step();
    }
    void forward(bool sprint = false) {
        in.move = {0, 1};
        in.sprint = sprint;
    }
    float z() const { return motor->feet().z; } // forward is -Z
};
} // namespace

TEST_CASE("footwork: a raised edge under the toe or side supports the planted boot") {
    for (const bool toe : {true, false}) {
        Course c;
        // The front left boot rests at x -0.134, z -0.115. Its ball and heel miss the edge.
        if (toe) c.box({0, 0.06f, -0.37f}, {1, 0.12f, 0.20f});
        else c.box({-0.26f, 0.06f, 0}, {0.20f, 0.12f, 1});
        c.physics.sync();
        Footwork boots;
        Gait g;
        g.world = &c.physics;
        boots.step(g, MotionTuning{}, kDt);
        CHECK(boots.foot(0).at.y == doctest::Approx(0.12f).epsilon(0.01));
        CHECK(std::abs(boots.foot(1).at.y) < 0.002f);
    }
}

TEST_CASE("footwork: on a continuous slope each boot follows its own plane") {
    Course c;
    const quat tilt = glm::angleAxis(0.28f, vec3(0, 0, 1));
    const vec3 normal = tilt * math::kUp;
    Gait g;
    g.feet.y = 1.0f;
    c.box(g.feet - normal * 0.25f, {4, 0.5f, 4}, tilt);
    c.physics.sync();
    g.world = &c.physics;
    Footwork boots;
    boots.step(g, MotionTuning{}, kDt);
    for (int side : {0, 1}) {
        const Foothold& foot = boots.foot(side);
        CHECK(glm::dot(foot.up, normal) > 0.999f);
        CHECK(std::abs(glm::dot(foot.at - g.feet, normal)) < 0.002f);
    }
}

TEST_CASE("speeds match the design table") {
    Course c;
    c.start();
    c.forward();
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(4.4f).epsilon(0.02));
    c.in.move = {0, -1};
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(3.6f).epsilon(0.02));
    c.forward(true);
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(6.6f).epsilon(0.02));
    c.in.sprint = false;
    c.in.aim = true;
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(2.4f).epsilon(0.02));
    c.in.aim = false;
    c.in.crouchPressed = true;
    c.run(60);
    CHECK(c.motor->crouched());
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(2.0f).epsilon(0.02));
    // Sprinting only works forward.
    c.in.crouchPressed = true;
    c.in.move = {1, 0};
    c.in.sprint = true;
    c.run(60);
    CHECK_FALSE(c.motor->sprinting());
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(4.4f).epsilon(0.02));
}

TEST_CASE("jump height, time and distance") {
    for (const bool sprint : {false, true}) {
        Course c;
        c.start();
        c.forward(sprint);
        c.run(60);
        const float z0 = c.z();
        c.in.jumpPressed = true;
        c.in.jumpHeld = true;
        float top = 0.0f;
        int steps = 0;
        do {
            c.step();
            top = std::max(top, c.motor->feet().y);
            ++steps;
        } while (c.motor->airborne() && steps < 200);
        CHECK(top == doctest::Approx(1.27f).epsilon(0.03));
        CHECK(static_cast<float>(steps) * kDt == doctest::Approx(0.82f).epsilon(0.04));
        CHECK(z0 - c.z() == doctest::Approx(sprint ? 5.4f : 3.6f).epsilon(0.05));
        CHECK(c.damage == 0.0f);
    }
}

TEST_CASE("a jump pressed just late or just early still happens") {
    Course c;
    c.box({0, 1.0f, 0}, {6, 2, 6}); // a 2 m platform, edge at z = -3
    c.start({0, 2.0f, 0});
    c.forward();
    int guard = 0;
    while (!c.motor->airborne() && ++guard < 200) c.step();
    c.run(4); // 0.07 s off the ledge
    c.in.jumpPressed = true;
    c.step();
    CHECK(c.jumps == 1);
    // Early: pressed 0.1 s before landing.
    guard = 0;
    while (c.motor->feet().y > 0.45f && ++guard < 200) c.step();
    c.in.jumpPressed = true;
    c.run(12);
    CHECK(c.jumps == 2);
    // Far too late: nothing.
    Course d;
    d.box({0, 1.0f, 0}, {6, 2, 6});
    d.start({0, 2.0f, 0});
    d.forward();
    guard = 0;
    while (!d.motor->airborne() && ++guard < 200) d.step();
    d.run(12);
    d.in.jumpPressed = true;
    d.step();
    CHECK(d.jumps == 0);
}

TEST_CASE("slide: speeds, length, and slopes") {
    Course c;
    c.start();
    c.forward(true);
    c.run(60);
    c.in.crouchPressed = true;
    c.step();
    CHECK(c.motor->state() == MoveState::Slide);
    c.run(2);
    CHECK(c.motor->horizontalSpeed() > 7.5f);
    const float stamina = c.motor->stamina();
    int steps = 3;
    while (c.motor->state() == MoveState::Slide && steps < 200) {
        c.step();
        ++steps;
    }
    CHECK(static_cast<float>(steps) * kDt == doctest::Approx(0.9f).epsilon(0.06));
    CHECK(stamina < 100.0f);

    // Down a 15 degree ramp it keeps going.
    Course d;
    const quat tilt = glm::angleAxis(math::radians(-15.0f), vec3(1, 0, 0)); // down toward -Z
    d.box({0, 6.0f, -20.0f}, {10, 1, 40}, tilt);
    d.start({0, 13.0f, -5.0f});
    d.run(60);
    REQUIRE(d.motor->grounded());
    d.forward(true);
    d.run(30);
    d.in.crouchPressed = true;
    d.run(90); // 1.5 s
    CHECK(d.motor->state() == MoveState::Slide);
    CHECK(d.motor->horizontalSpeed() > 6.0f);
}

TEST_CASE("jumping out of a slide keeps its speed") {
    Course c;
    c.start();
    c.forward(true);
    c.run(60);
    c.in.crouchPressed = true;
    c.run(6);
    c.in.jumpPressed = true;
    c.run(3);
    CHECK(c.motor->airborne());
    CHECK(c.motor->horizontalSpeed() > 6.8f);
}

TEST_CASE("walls: which can be climbed, and how") {
    struct Case { float height; bool climbs; float time; };
    for (const Case& k : {Case{0.5f, true, 0.45f}, Case{1.0f, true, 0.45f}, Case{1.2f, true, 0.45f}, Case{2.0f, true, 0.95f},
                          Case{2.2f, true, 0.95f}, Case{2.4f, false, 0.0f}}) {
        CAPTURE(k.height);
        Course c;
        c.box({0, 0.5f * k.height, -8.0f}, {8, k.height, 6}); // face at z = -5
        c.start();
        c.forward();
        int guard = 0;
        while (c.z() > -4.3f && ++guard < 300) c.step(); // against the wall, or just about
        c.in.jumpPressed = true;
        c.in.jumpHeld = true;
        int climbing = 0;
        float top = 0.0f;
        for (int i = 0; i < 120; ++i) {
            c.step();
            if (c.motor->grounded()) top = std::max(top, c.motor->feet().y);
            climbing += c.motor->state() == MoveState::Climb;
        }
        CHECK((top > k.height - 0.1f) == k.climbs);
        if (k.climbs) {
            CHECK(c.climbs == 1);
            CHECK(c.jumps == 0);
            CHECK(static_cast<float>(climbing + 1) * kDt == doctest::Approx(k.time).epsilon(0.08));
        } else {
            CHECK(c.climbs == 0);
        }
    }
}

TEST_CASE("no climb without holding toward the ledge, or under a low roof") {
    Course c;
    c.box({0, 0.5f, -8.0f}, {8, 1, 6});
    c.start({0, 0, -4.4f});
    c.in.move = {1, 0}; // along the wall
    c.in.jumpPressed = c.in.jumpHeld = true;
    c.run(40);
    CHECK(c.climbs == 0);
    CHECK(c.jumps == 1);
    // A roof 0.6 m above the ledge leaves no room even crouched.
    Course d;
    d.box({0, 0.5f, -8.0f}, {8, 1, 6});
    d.box({0, 2.1f, -8.0f}, {8, 1, 6});
    d.start({0, 0, -4.4f});
    d.forward();
    d.in.jumpPressed = d.in.jumpHeld = true;
    d.run(60);
    CHECK(d.climbs == 0);
}

TEST_CASE("a low climb keeps most of the speed") {
    Course c;
    c.box({0, 0.5f, -14.0f}, {8, 1, 18}); // face at z = -5
    c.start();
    c.forward(true);
    int guard = 0;
    while (c.z() > -4.35f && ++guard < 300) c.step();
    const float before = c.motor->horizontalSpeed();
    c.in.jumpPressed = c.in.jumpHeld = true;
    c.step();
    REQUIRE(c.motor->state() == MoveState::Climb);
    while (c.motor->state() == MoveState::Climb) c.step();
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(before * 0.7f).epsilon(0.05));
}

TEST_CASE("a roll covers four metres in 0.6 s, any way you are moving") {
    for (const vec2 move : {vec2(1, 0), vec2(0, 1), vec2(-1, 0), vec2(0, -1), vec2(0, 0)}) {
        CAPTURE(move.x);
        CAPTURE(move.y);
        Course c;
        c.start();
        c.in.move = move;
        c.run(1);
        const vec3 from = c.motor->feet();
        c.in.rollPressed = true;
        int steps = 0;
        float heard = 0.0f;
        do {
            c.step();
            heard = std::max(heard, c.ev.noise);
            if (steps == 15) CHECK(c.motor->rollProgress() == doctest::Approx(16.0f / 36.0f).epsilon(0.02));
            ++steps;
        } while (c.motor->state() == MoveState::Roll && steps < 100);
        const vec3 d = c.motor->feet() - from;
        CHECK(glm::length(vec2(d.x, d.z)) == doctest::Approx(4.0f).epsilon(0.05));
        const vec2 way = glm::length(move) > 0.0f ? move : vec2(0, -1); // standing still: backwards
        CHECK(d.x * way.x - d.z * way.y > 3.8f);
        CHECK(static_cast<float>(steps) * kDt == doctest::Approx(0.60f).epsilon(0.04));
        CHECK(c.motor->stamina() == doctest::Approx(75.0f).epsilon(0.02));
        CHECK(heard == doctest::Approx(20.0f));
        CHECK(c.motor->rollProgress() == 0.0f);
        c.run(20);
        CHECK_FALSE(c.motor->crouched()); // up again by itself
    }
}

TEST_CASE("a roll fits under a low roof, and stays down there") {
    Course c;
    c.box({0, 1.8f, -6.0f}, {6, 1, 6}); // roof at 1.3 m from z = -3 to -9
    c.start();
    c.forward();
    c.run(90);
    const float outside = c.z();
    CHECK(outside > -3.0f);
    c.in.rollPressed = true;
    c.run(40);
    CHECK(c.z() < outside - 3.0f);
    CHECK(c.motor->state() == MoveState::Ground);
    CHECK(c.motor->crouched());
}

TEST_CASE("a crouch pressed during a roll waits for its end") {
    Course c;
    c.start();
    c.forward();
    c.in.rollPressed = true;
    c.run(32);
    REQUIRE(c.motor->state() == MoveState::Roll);
    c.in.crouchPressed = true;
    c.in.move = {0, 0};
    c.run(20);
    CHECK(c.motor->state() == MoveState::Ground);
    CHECK(c.motor->crouched());
}

TEST_CASE("crouching: under a low roof you stay down") {
    Course c;
    c.box({0, 1.8f, -6.0f}, {6, 1, 6}); // roof at 1.3 m from z = -3 to -9
    c.start();
    c.forward();
    c.run(90);
    CHECK(c.z() > -3.0f); // too tall to walk in
    c.in.crouchPressed = true;
    c.run(120);
    CHECK(c.z() < -4.0f);
    c.in.move = {0, 0};
    c.in.crouchPressed = true;
    c.run(20);
    CHECK(c.motor->crouched());
    c.forward();
    c.run(260);
    CHECK(c.z() < -9.0f);
    CHECK_FALSE(c.motor->crouched()); // up again by itself once there is room
}

TEST_CASE("crouch as a held key: letting go stands up, wherever it happens") {
    Course c;
    c.start();
    c.in.holdToCrouch = c.in.crouchHeld = c.in.crouchPressed = true;
    c.run(20);
    CHECK(c.motor->crouched());
    c.in.crouchHeld = false;
    c.run(20);
    CHECK_FALSE(c.motor->crouched());
    // Let go in the air.
    c.in.crouchHeld = c.in.crouchPressed = true;
    c.run(20);
    c.motor->teleport({0, 1.5f, 0});
    c.in.crouchHeld = c.in.crouchPressed = true;
    c.run(5);
    c.in.crouchHeld = false;
    c.run(60);
    CHECK_FALSE(c.motor->crouched());
    // Let go in a slide: it finishes, then you stand.
    c.forward(true);
    c.run(40);
    c.in.crouchHeld = c.in.crouchPressed = true;
    c.run(3);
    CHECK(c.motor->state() == MoveState::Slide);
    c.in.crouchHeld = false;
    c.in.sprint = false;
    c.run(90);
    CHECK(c.motor->state() == MoveState::Ground);
    CHECK_FALSE(c.motor->crouched());
}

TEST_CASE("stamina runs out, blocks sprinting, and comes back") {
    Course c;
    c.start();
    c.forward(true);
    c.run(60 * 10 + 10);
    CHECK(c.motor->exhausted());
    CHECK_FALSE(c.motor->sprinting());
    c.run(60); // 0.8 s wait, then 20 a second
    CHECK_FALSE(c.motor->sprinting());
    c.run(80);
    CHECK(c.motor->sprinting());
}

TEST_CASE("falling damage starts past four metres") {
    struct Case { float height, damage; };
    for (const Case& k : {Case{3.0f, 0.0f}, Case{5.0f, 12.0f}, Case{8.0f, 48.0f}}) {
        CAPTURE(k.height);
        Course c;
        c.box({0, 0.5f * k.height, 0}, {4, k.height, 4});
        c.start({0, k.height, 0});
        c.forward();
        c.run(200);
        CHECK(c.motor->feet().y < 0.1f);
        CHECK(c.damage == doctest::Approx(k.damage).epsilon(0.05));
    }
}

TEST_CASE("weight slows you down") {
    Course c;
    c.t.carried = 30.0f;
    c.start();
    c.forward();
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(4.4f * 0.88f).epsilon(0.02));
    c.t.carried = 40.0f;
    c.in.sprint = true;
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(5.4f * 0.88f).epsilon(0.02));
    c.in.crouchPressed = true;
    c.run(3);
    CHECK(c.motor->state() != MoveState::Slide);
    c.t.carried = 50.0f;
    c.in.crouchPressed = true;
    c.run(60);
    CHECK_FALSE(c.motor->sprinting());
}

TEST_CASE("water: wading slows, deep water swims, and you can get out") {
    Course c;
    c.box({0, 1.5f, -20.0f}, {10, 3, 10}); // a bank at z = -15, its top 3 m up
    c.footing.waterSurface = 0.5f;
    c.start();
    c.forward(true);
    c.run(60);
    CHECK_FALSE(c.motor->sprinting());
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(4.4f * 0.75f).epsilon(0.03));
    c.footing.waterSurface = 1.0f;
    c.run(60);
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(2.2f).epsilon(0.03));
    c.footing.waterSurface = 2.5f;
    c.run(200);
    CHECK(c.motor->state() == MoveState::Swim);
    CHECK(c.motor->gunLowered());
    CHECK(c.motor->horizontalSpeed() == doctest::Approx(1.8f).epsilon(0.05));
    CHECK(c.motor->feet().y == doctest::Approx(1.2f).epsilon(0.08));
    c.run(400); // to the bank
    c.in.jumpPressed = c.in.jumpHeld = true;
    c.run(90);
    CHECK(c.motor->feet().y > 2.9f);
    CHECK(c.motor->state() == MoveState::Ground);
}

TEST_CASE("how far away you are heard") {
    Course c;
    c.start();
    auto loudest = [&](int steps) {
        c.noise = 0.0f;
        c.run(steps);
        return c.noise;
    };
    CHECK(loudest(30) == 0.0f);
    c.forward();
    c.run(30);
    CHECK(loudest(60) == doctest::Approx(18.0f));
    c.in.sprint = true;
    c.run(30);
    CHECK(loudest(60) == doctest::Approx(30.0f));
    c.in.sprint = false;
    c.run(30);
    c.in.crouchPressed = true;
    c.run(10);
    CHECK(loudest(60) == doctest::Approx(4.0f));
}

TEST_CASE("quiet boots: steps, landings and slides are heard from less far, water and the rest are not") {
    struct Heard { float jog, sprint, aimed, crouched, slide, landing, jump, roll, wade, swim; };
    const auto listen = [](bool boots) {
        const auto loudest = [boots](const std::function<void(Course&)>& go, float water, int before) {
            Course c;
            c.footing.waterSurface = water;
            c.start();
            c.motor->setQuiet(boots);
            go(c);
            c.run(before);
            c.noise = 0.0f;
            c.run(60);
            return c.noise;
        };
        constexpr float kDry = -1.0e9f;
        Heard h;
        h.jog = loudest([](Course& c) { c.forward(); }, kDry, 30);
        h.sprint = loudest([](Course& c) { c.forward(true); }, kDry, 60);
        h.aimed = loudest([](Course& c) { c.forward(), c.in.aim = true; }, kDry, 30);
        h.crouched = loudest([](Course& c) { c.forward(), c.in.crouchPressed = true; }, kDry, 60);
        h.wade = loudest([](Course& c) { c.forward(); }, 0.6f, 30);
        h.swim = loudest([](Course& c) { c.forward(); }, 2.0f, 120);
        h.roll = loudest([](Course& c) { c.in.rollPressed = true; }, kDry, 0);
        Course c;
        c.start();
        c.motor->setQuiet(boots);
        c.forward(true);
        c.run(60);
        c.in.crouchPressed = true;
        c.run(3);
        REQUIRE(c.motor->state() == MoveState::Slide);
        c.noise = 0.0f;
        c.run(5);
        h.slide = c.noise;
        c.start();
        c.motor->setQuiet(boots);
        c.in = {};
        c.in.jumpPressed = true;
        c.step();
        h.jump = c.ev.noise;
        c.noise = 0.0f;
        c.run(90);
        REQUIRE(c.motor->state() == MoveState::Ground);
        h.landing = c.noise;
        return h;
    };
    const Heard bare = listen(false), quiet = listen(true);
    CHECK(bare.sprint == doctest::Approx(30.0f));
    CHECK(bare.landing > 5.0f);
    for (const auto what : {&Heard::jog, &Heard::sprint, &Heard::aimed, &Heard::crouched, &Heard::slide, &Heard::landing}) {
        REQUIRE(bare.*what > 0.0f);
        CHECK(quiet.*what == doctest::Approx(0.6f * bare.*what));
    }
    for (const auto what : {&Heard::jump, &Heard::roll, &Heard::wade, &Heard::swim}) {
        REQUIRE(bare.*what > 0.0f);
        CHECK(quiet.*what == bare.*what);
    }
}
