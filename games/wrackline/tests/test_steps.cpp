// Walking in the mud: which sound a step takes, when the boot comes out again, and what else is felt at the listener.
#include "PlayerMotor.h"
#include "Recordings.h"
#include "SoundBank.h"
#include "Sim.h"
#include "Steps.h"
#include <doctest/doctest.h>
#include <set>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct Walk {
    int steps = 0, lifts = 0;
    float after = 0.0f; // s from a step to the lift that follows, on average
};

Walk walkFor(float seconds, bool sprint, bool crouch) {
    World world;
    PhysicsWorld physics{world};
    MovementTuning tuning;
    const Entity floor = world.create(Transform{{0, -0.5f, 0}, quat(1, 0, 0, 0), {200, 1, 200}});
    world.add<RigidBody>(floor, RigidBody::fixed());
    world.add<CollisionShape>(floor, CollisionShape::box(vec3(0.5f)));
    physics.sync();
    PlayerMotor motor(physics, vec3(0.0f), world.create("Player"), tuning);
    PlayerInput in;
    in.move = {0, 1};
    in.sprint = sprint;
    in.crouchPressed = crouch;
    Walk w;
    float stepped = 0.0f;
    bool out = true; // has the boot come out since the last step?
    for (float t = 0.0f; t < seconds; t += kDt) {
        const MotorEvents ev = motor.step(in, Footing{}, 0.0f, false, kDt);
        physics.step(kDt);
        in.crouchPressed = false;
        if (ev.footLift) {
            CHECK_FALSE(out); // once for each step
            out = true, ++w.lifts, w.after += t - stepped;
        }
        if (ev.footstep) out = false, ++w.steps, stepped = t;
    }
    w.after /= static_cast<float>(std::max(w.lifts, 1));
    return w;
}
} // namespace

TEST_CASE("steps: a boot comes out of the mud once for every step, soon at a walk and late at a run") {
    const Walk slow = walkFor(6.0f, false, true), run = walkFor(4.0f, true, false);
    for (const Walk& w : {slow, run}) {
        CHECK(w.steps > 8);
        CHECK(std::abs(w.steps - w.lifts) <= 1);
    }
    CHECK(slow.after == doctest::Approx(0.11f).epsilon(0.35));
    CHECK(run.after == doctest::Approx(0.24f).epsilon(0.25));
}

TEST_CASE("steps: standing water lets go of a boot, and long walking wears on nobody") {
    CHECK(steps::suction(1.0f) == 1.0f);
    CHECK(steps::suction(0.0f) < 0.5f);
    CHECK(steps::pullChance(0.6f) > steps::pullChance(1.0f));
    CHECK(steps::worn(5.0f) == 1.0f);
    CHECK(steps::worn(60.0f) == doctest::Approx(0.67f));
    CHECK(steps::worn(12.0f) < 1.0f);
}

TEST_CASE("steps: in silt you run, land, slide and roll with another sound than on concrete" * needsRecordings()) {
    Sounds sounds;
    sounds.setSurface([](const FxEvent& e) { return e.position.x > 0.0f ? Sounds::Silt : Sounds::Concrete; });
    const vec3 mud(1, 0, 0), hard(-1, 0, 0);
    CHECK(sounds.heardAs({.type = Fx::Footstep, .position = mud, .strength = 0.6f}) == Sounds::Silt);
    CHECK(sounds.heardAs({.type = Fx::Footstep, .position = mud, .strength = 1.0f}) == Sounds::SiltRun);
    CHECK(sounds.heardAs({.type = Fx::Footstep, .position = hard, .strength = 1.0f}) == Sounds::Concrete);
    for (const Fx fx : {Fx::Land, Fx::Slide, Fx::Roll, Fx::FootLift}) {
        CHECK(sounds.heardAs({.type = fx, .position = mud}) == Sounds::Silt);
        CHECK(sounds.heardAs({.type = fx, .position = hard}) == Sounds::Concrete);
    }

    SoundBank bank;
    REQUIRE(bank.load(std::string(WL_DATA_DIR) + "/../audio"));
    sounds.build();
    sounds.use(bank);
    for (const Fx fx : {Fx::Land, Fx::Slide, Fx::Roll}) CHECK(sounds.sounds(fx, Sounds::Silt).variants[0] != sounds.sounds(fx, Sounds::Concrete).variants[0]);
    std::set<SoundRef> takes;
    for (const int on : {Sounds::Silt, Sounds::SiltRun})
        for (const SoundRef& s : sounds.sounds(Fx::Footstep, on).variants) takes.insert(s);
    CHECK(takes.size() >= 16);
    CHECK(sounds.sounds(Fx::FootLift, Sounds::Silt).variants.size() >= 6);
}

TEST_CASE("steps: only mud pulls at a boot") {
    Sounds sounds;
    Audio audio(AudioConfig{.device = false});
    sounds.build();
    for (int i = 0; i < 20; ++i) sounds.play(audio, {.type = Fx::FootLift, .value = Sounds::Concrete}, vec3(0.0f));
    CHECK(audio.activeVoices() == 0);
    for (int i = 0; i < 20; ++i) sounds.play(audio, {.type = Fx::FootLift, .value = Sounds::Silt}, vec3(0.0f));
    CHECK(audio.activeVoices() > 4);
    CHECK(audio.activeVoices() < 20);
}

TEST_CASE("a hit on you is heard however far off the shooter stands, and from that side") {
    const FxEvent hit{.type = Fx::PlayerHit, .position = {90, 0, 0}, .strength = 20.0f};
    const vec3 at = Sounds::feltAt(hit, vec3(10, 0, 0));
    CHECK(at.x == doctest::Approx(11.0f));
    Sounds sounds;
    Audio audio(AudioConfig{.device = false});
    sounds.build();
    sounds.play(audio, hit, vec3(10, 0, 0));
    CHECK(audio.activeVoices() == 1);
}

TEST_CASE("steps: out on the Flats steel rings, bare ground is silt and the rest is concrete") {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    wl::Field field;
    field.build = [](World& w, const Art&) {
        const Entity floor = w.create(Transform{{0, -0.5f, 0}, quat(1, 0, 0, 0), {60, 1, 60}});
        w.add<RigidBody>(floor, RigidBody::fixed());
        w.add<CollisionShape>(floor, CollisionShape::box(vec3(0.5f)));
    };
    field.ground = [](const vec3&) { return 0.0f; };
    field.hard = [](const vec3& p) { return p.x > 10.0f; };
    field.steel = [](const vec3& p) { return p.y > 1.0f && p.x < 0.0f; };
    const Sim sim(world, physics, nav, Tuning{}, Art{}, field, 1);
    CHECK(surfaceAt(sim, {0, 0, 0}) == Sounds::Silt);
    CHECK(surfaceAt(sim, {12, 0, 0}) == Sounds::Concrete); // a road
    CHECK(surfaceAt(sim, {-3, 2, 0}) == Sounds::Metal);    // a deck
    CHECK(surfaceAt(sim, {3, 2, 0}) == Sounds::Concrete);  // a wall's top
}
