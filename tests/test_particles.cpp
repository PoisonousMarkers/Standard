#include <doctest/doctest.h>
#include "particles/Particles.h"
#include "physics/PhysicsWorld.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>

using namespace sd;

namespace {
constexpr float kDt = 1.0f / 60.0f;
const mat4 kIdentity{1.0f};

// An emitter whose particles live long enough to be counted.
ParticleEmitter counting(float rate) {
    ParticleEmitter e;
    e.rate = rate;
    e.lifetime = {100.0f, 100.0f};
    e.duration = 1000.0f;
    e.seed = 7;
    return e;
}

void run(ParticleEmitter& e, float seconds, float dt = kDt, const mat4& m = kIdentity) {
    const int steps = static_cast<int>(seconds / dt + 0.5f);
    for (int i = 0; i < steps; ++i) e.update(m, dt);
}
} // namespace

TEST_CASE("particles: rate emits rate * time particles") {
    ParticleEmitter e = counting(30.0f);
    run(e, 1.0f);
    CHECK(e.particleCount() == 30);
    run(e, 1.0f);
    CHECK(e.particleCount() == 60);

    // Fractional rates accumulate across frames: 0.5 / s gives one particle every 2 s.
    ParticleEmitter slow = counting(0.5f);
    run(slow, 1.0f);
    CHECK(slow.particleCount() == 0);
    run(slow, 1.1f);
    CHECK(slow.particleCount() == 1);
}

TEST_CASE("particles: bursts fire once per cycle, emit(n) adds at the next update") {
    ParticleEmitter e = counting(0.0f);
    e.duration = 1.0f;
    e.burstCount = 2;
    e.bursts[0] = {0.0f, 10};
    e.bursts[1] = {0.5f, 5};
    e.update(kIdentity, kDt);
    CHECK(e.particleCount() == 10);
    run(e, 0.5f);
    CHECK(e.particleCount() == 15);
    run(e, 0.5f); // wraps into the second cycle: the burst at 0 fires again
    CHECK(e.particleCount() == 25);

    // Not looping: one cycle, then it stops by itself.
    ParticleEmitter once = counting(0.0f);
    once.looping = false;
    once.duration = 1.0f;
    once.burstCount = 1;
    once.bursts[0] = {0.0f, 4};
    run(once, 3.0f);
    CHECK(once.particleCount() == 4);
    CHECK_FALSE(once.playing());

    once.emit(6);
    CHECK(once.particleCount() == 4);
    once.update(kIdentity, kDt);
    CHECK(once.particleCount() == 10);
}

TEST_CASE("particles: particles expire after their lifetime") {
    ParticleEmitter e = counting(0.0f);
    e.lifetime = {0.5f, 0.5f};
    e.emit(20);
    e.update(kIdentity, kDt);
    CHECK(e.particleCount() == 20);
    run(e, 0.4f);
    CHECK(e.particleCount() == 20);
    run(e, 0.2f);
    CHECK(e.particleCount() == 0);
    CHECK(e.alive()); // still playing (rate 0)
    e.stop();
    CHECK_FALSE(e.alive());
}

TEST_CASE("particles: max particles caps emission") {
    ParticleEmitter e = counting(1000.0f);
    e.maxParticles = 50;
    run(e, 1.0f);
    CHECK(e.particleCount() == 50);
    e.emit(100);
    e.update(kIdentity, kDt);
    CHECK(e.particleCount() == 50);
}

TEST_CASE("particles: the same seed gives the same particles") {
    auto simulate = [](int seed) {
        ParticleEmitter e = ParticleEmitter::preset("sparks");
        e.seed = seed;
        run(e, 1.0f);
        return e;
    };
    const ParticleEmitter a = simulate(3), b = simulate(3), c = simulate(4);
    REQUIRE(a.particleCount() == b.particleCount());
    REQUIRE(a.particleCount() > 0);
    bool same = true;
    for (size_t i = 0; i < a.particleCount(); ++i) {
        same = same && a.particles().position[i] == b.particles().position[i];
        same = same && a.particles().velocity[i] == b.particles().velocity[i];
        same = same && a.particles().size[i] == b.particles().size[i];
    }
    CHECK(same);
    CHECK(a.particles().position[0] != c.particles().position[0]);

    // Seed 0 takes the seed it is given (the entity id in a World).
    ParticleEmitter d = ParticleEmitter::preset("sparks"), e2 = ParticleEmitter::preset("sparks");
    d.update(kIdentity, kDt, nullptr, nullptr, 11);
    e2.update(kIdentity, kDt, nullptr, nullptr, 12);
    REQUIRE(d.particleCount() > 0);
    CHECK(d.particles().velocity[0] != e2.particles().velocity[0]);
}

TEST_CASE("particles: gradient and curve evaluation") {
    ColorGradient g{{0.0f, vec4(1, 0, 0, 1)}, {0.5f, vec4(0, 1, 0, 1)}, {1.0f, vec4(0, 0, 1, 0)}};
    CHECK(g.count == 3);
    CHECK(g.evaluate(0.0f) == vec4(1, 0, 0, 1));
    CHECK(g.evaluate(-1.0f) == vec4(1, 0, 0, 1));
    CHECK(g.evaluate(0.25f).r == doctest::Approx(0.5f));
    CHECK(g.evaluate(0.25f).g == doctest::Approx(0.5f));
    CHECK(g.evaluate(0.5f) == vec4(0, 1, 0, 1));
    CHECK(g.evaluate(0.75f).a == doctest::Approx(0.5f));
    CHECK(g.evaluate(2.0f) == vec4(0, 0, 1, 0));

    // Keys beyond count are ignored.
    g.count = 2;
    CHECK(g.evaluate(1.0f) == vec4(0, 1, 0, 1));

    FloatCurve c{{0.2f, 1.0f}, {0.6f, 3.0f}};
    CHECK(c.evaluate(0.0f) == doctest::Approx(1.0f)); // constant before the first key
    CHECK(c.evaluate(0.4f) == doctest::Approx(2.0f));
    CHECK(c.evaluate(1.0f) == doctest::Approx(3.0f)); // and after the last
    CHECK(FloatCurve{}.evaluate(0.7f) == doctest::Approx(1.0f));
}

TEST_CASE("particles: local space follows the entity, world space stays behind") {
    auto make = [](ParticleSpace space) {
        ParticleEmitter e = counting(0.0f);
        e.space = space;
        e.speed = {0.0f, 0.0f};
        e.shape = EmitterShape::Point;
        e.emit(1);
        e.update(kIdentity, kDt);
        return e;
    };
    ParticleEmitter world = make(ParticleSpace::World);
    ParticleEmitter local = make(ParticleSpace::Local);
    const mat4 moved = glm::translate(mat4(1.0f), vec3(5.0f, 0.0f, 0.0f));
    world.update(moved, kDt);
    local.update(moved, kDt);

    std::vector<ParticleInstance> out;
    buildParticleInstances(world, moved, vec3(0, 0, 10), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].positionSize.x == doctest::Approx(0.0f));
    buildParticleInstances(local, moved, vec3(0, 0, 10), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].positionSize.x == doctest::Approx(5.0f));
}

TEST_CASE("particles: velocity inheritance and gravity") {
    ParticleEmitter e = counting(0.0f);
    e.speed = {0.0f, 0.0f};
    e.shape = EmitterShape::Point;
    e.inheritVelocity = 1.0f;
    e.update(kIdentity, kDt);
    e.emit(1);
    // The entity moves 1 m in one step: 60 m/s.
    e.update(glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f)), kDt);
    REQUIRE(e.particleCount() == 1);
    CHECK(e.particles().velocity[0].x == doctest::Approx(60.0f));

    ParticleEmitter g = counting(0.0f);
    g.speed = {0.0f, 0.0f};
    g.gravity = 1.0f;
    g.emit(1);
    g.update(kIdentity, kDt);
    run(g, 1.0f);
    CHECK(g.particles().velocity[0].y == doctest::Approx(-9.81f).epsilon(0.02));
}

TEST_CASE("particles: alpha particles are sorted back to front, additive ones are not") {
    ParticleEmitter e = counting(0.0f);
    e.shape = EmitterShape::Box;
    e.boxSize = {0.0f, 0.0f, 20.0f};
    e.speed = {0.0f, 0.0f};
    e.blend = ParticleBlend::Alpha;
    e.emit(64);
    e.update(kIdentity, kDt);
    std::vector<ParticleInstance> out;
    const vec3 cam{0.0f, 0.0f, 30.0f}, forward{0.0f, 0.0f, -1.0f};
    buildParticleInstances(e, kIdentity, cam, forward, out);
    REQUIRE(out.size() == 64);
    bool sorted = true;
    for (size_t i = 1; i < out.size(); ++i) {
        const float prev = glm::dot(vec3(out[i - 1].positionSize) - cam, forward);
        const float cur = glm::dot(vec3(out[i].positionSize) - cam, forward);
        sorted = sorted && prev >= cur;
    }
    CHECK(sorted);

    e.blend = ParticleBlend::Additive; // same order as simulated
    buildParticleInstances(e, kIdentity, cam, forward, out);
    bool inOrder = true;
    for (size_t i = 0; i < out.size(); ++i) inOrder = inOrder && vec3(out[i].positionSize) == e.particles().position[i];
    CHECK(inOrder);
}

TEST_CASE("particles: colour over life reaches the GPU in linear HDR") {
    ParticleEmitter e = counting(0.0f);
    e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f, 0.5f, 0.0f, 1.0f)}, {1.0f, vec4(1.0f, 0.5f, 0.0f, 1.0f)}};
    e.intensity = 4.0f;
    e.size = {2.0f, 2.0f};
    e.sizeOverLife = FloatCurve{{0.0f, 0.5f}, {1.0f, 0.5f}};
    e.emit(1);
    e.update(kIdentity, kDt);
    std::vector<ParticleInstance> out;
    buildParticleInstances(e, kIdentity, vec3(0), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].color.r == doctest::Approx(4.0f));
    CHECK(out[0].color.g == doctest::Approx(0.214f * 4.0f).epsilon(0.01)); // sRGB 0.5 -> linear 0.214
    CHECK(out[0].positionSize.w == doctest::Approx(1.0f));
}

TEST_CASE("particles: prewarm starts with a full cycle of particles") {
    ParticleEmitter e = counting(20.0f);
    e.duration = 2.0f;
    e.lifetime = {10.0f, 10.0f};
    e.prewarm = true;
    e.update(kIdentity, kDt);
    CHECK(e.particleCount() >= 39);
    CHECK(e.particleCount() <= 41);

    ParticleEmitter cold = counting(20.0f);
    cold.update(kIdentity, kDt);
    CHECK(cold.particleCount() <= 1);
}

TEST_CASE("particles: ground collision keeps particles above y = 0") {
    ParticleEmitter e = counting(0.0f);
    e.shape = EmitterShape::Point;
    e.direction = {0.0f, -1.0f, 0.0f};
    e.angle = 0.0f;
    e.speed = {5.0f, 5.0f};
    e.collision = ParticleCollision::Ground;
    e.emit(10);
    e.update(glm::translate(mat4(1.0f), vec3(0, 1, 0)), kDt);
    run(e, 2.0f, kDt, glm::translate(mat4(1.0f), vec3(0, 1, 0)));
    for (size_t i = 0; i < e.particleCount(); ++i) CHECK(e.particles().position[i].y >= 0.0f);
}

TEST_CASE("particles: stop, play and clear") {
    ParticleEmitter e = counting(60.0f);
    e.autoPlay = false;
    run(e, 0.5f);
    CHECK(e.particleCount() == 0);
    e.play();
    run(e, 0.5f);
    CHECK(e.particleCount() == 30);
    e.stop();
    run(e, 0.5f);
    CHECK(e.particleCount() == 30);
    e.stop(true);
    CHECK(e.particleCount() == 0);
}

TEST_CASE("particles: presets exist and updateParticles drives emitters in a World") {
    for (const char* name : ParticleEmitter::presetNames()) {
        INFO(name);
        ParticleEmitter e = ParticleEmitter::preset(name);
        e.update(kIdentity, 0.5f);
        e.update(kIdentity, 0.5f);
        CHECK(e.particleCount() > 0);
        CHECK(e.particleCount() <= static_cast<size_t>(e.maxParticles));
    }

    World world;
    Entity torch = world.create(Transform{{3.0f, 0.0f, 0.0f}}, "Torch");
    world.add<ParticleEmitter>(torch, ParticleEmitter::preset("fire"));
    for (int i = 0; i < 30; ++i) updateParticles(world, kDt);
    const ParticleEmitter& fx = world.get<ParticleEmitter>(torch);
    CHECK(fx.particleCount() > 0);
    // World space, around the entity.
    CHECK(fx.bounds().min.x < 3.0f);
    CHECK(fx.bounds().max.x > 3.0f);
}

TEST_CASE("particles: the component round-trips through reflection and scene files") {
    const ComponentInfo* info = components().find("ParticleEmitter");
    REQUIRE(info != nullptr);
    CHECK(info->category == "Rendering");
    CHECK(info->findField("Color 3") != nullptr);
    CHECK(info->findField("Burst 2 Count") != nullptr);

    World world;
    Entity e = world.create("Fx");
    ParticleEmitter fx = ParticleEmitter::preset("sparks");
    fx.seed = 42;
    fx.texture = "textures/spark.png";
    fx.blend = ParticleBlend::Premultiplied;
    fx.space = ParticleSpace::Local;
    fx.colorOverLife.colors[1] = vec4(0.25f, 0.5f, 0.75f, 0.5f);
    fx.sizeOverLife.keys[1] = vec2(0.5f, 3.0f);
    fx.bursts[0] = {0.25f, 17};
    world.add<ParticleEmitter>(e, fx);

    const std::string text = sceneToString(world);
    CHECK(text.find("\"ParticleEmitter\"") != std::string::npos);
    CHECK(text.find("\"Premultiplied\"") != std::string::npos);

    World loaded;
    REQUIRE(sceneFromString(text, loaded).ok());
    Entity le = loaded.findByName("Fx");
    REQUIRE(loaded.valid(le));
    REQUIRE(loaded.has<ParticleEmitter>(le));
    const ParticleEmitter& back = loaded.get<ParticleEmitter>(le);
    CHECK(back.seed == 42);
    CHECK(back.texture == "textures/spark.png");
    CHECK(back.blend == ParticleBlend::Premultiplied);
    CHECK(back.space == ParticleSpace::Local);
    CHECK(back.renderMode == ParticleRenderMode::Stretched);
    CHECK(back.collision == ParticleCollision::Ground);
    CHECK(back.colorOverLife.count == fx.colorOverLife.count);
    CHECK(back.colorOverLife.colors[1] == vec4(0.25f, 0.5f, 0.75f, 0.5f));
    CHECK(back.sizeOverLife.keys[1] == vec2(0.5f, 3.0f));
    CHECK(back.burstCount == 1);
    CHECK(back.bursts[0].time == doctest::Approx(0.25f));
    CHECK(back.bursts[0].count == 17);
    CHECK(back.rate == doctest::Approx(fx.rate));
    CHECK(back.lifetime == fx.lifetime);
}

TEST_CASE("particles: script bindings") {
    World world;
    PhysicsWorld physics{world};
    ScriptEngine scripts{world, physics};
    Entity e = world.create("Torch");

    CHECK(scripts.run("world.find('Torch'):addParticles('fire')"));
    REQUIRE(world.has<ParticleEmitter>(e));
    CHECK(world.get<ParticleEmitter>(e).intensity == doctest::Approx(ParticleEmitter::preset("fire").intensity));

    CHECK(scripts.run("local t = world.find('Torch'); particles.stop(t); particles.emit(t, 12)"));
    ParticleEmitter& fx = world.get<ParticleEmitter>(e);
    fx.update(kIdentity, kDt);
    CHECK_FALSE(fx.playing());
    CHECK(fx.particleCount() == 12);
    CHECK(scripts.run("assert(particles.count(world.find('Torch')) == 12)"));
    CHECK(scripts.run("particles.play(world.find('Torch')); assert(particles.playing(world.find('Torch')))"));

    const size_t errors = scripts.errorCount();
    CHECK_FALSE(scripts.run("world.find('Torch'):addParticles('lava')"));
    CHECK(scripts.errorCount() == errors + 1);
    CHECK(scripts.lastError().find("unknown particle preset") != std::string::npos);
    world.create("Plain");
    CHECK_FALSE(scripts.run("particles.emit(world.find('Plain'), 3)"));
    CHECK(scripts.run("world.find('Plain'):addParticles()"));
}

// --- Pictures: versions, fading frames, quads that stand -------------------------------------

TEST_CASE("particles: versions, fading frames and pivots change nothing until they are asked for") {
    ParticleEmitter plain = counting(0.0f), rich = plain;
    rich.mirror = false;
    plain.flipbookColumns = plain.flipbookRows = rich.flipbookColumns = rich.flipbookRows = 4;
    plain.lifetime = rich.lifetime = {1.0f, 1.0f};
    CHECK_FALSE(plain.blendFrames);
    CHECK_FALSE(plain.randomFrame);
    CHECK_FALSE(plain.mirror);
    CHECK(plain.pivot == vec2(0.0f));
    CHECK(plain.roundness == 0.0f);
    plain.emit(5);
    run(plain, 0.55f);
    std::vector<ParticleInstance> out;
    buildParticleInstances(plain, kIdentity, vec3(0, 0, 5), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 5);
    for (const ParticleInstance& p : out) CHECK(p.frame == vec4(std::floor(0.55f * 16.0f), 0.0f, 0.0f, 0.0f));
}

TEST_CASE("particles: fading frames end on the last one") {
    ParticleEmitter e = counting(0.0f);
    e.flipbookColumns = e.flipbookRows = 4;
    e.blendFrames = true;
    e.lifetime = {1.0f, 1.0f};
    e.emit(1);
    float before = -1.0f;
    std::vector<ParticleInstance> out;
    for (int i = 0; i < 59; ++i) {
        e.update(kIdentity, kDt);
        buildParticleInstances(e, kIdentity, vec3(0, 0, 5), vec3(0, 0, -1), out);
        REQUIRE(out.size() == 1);
        const vec4 f = out[0].frame;
        CHECK(f.y == std::min(f.x + 1.0f, 15.0f));
        CHECK(f.z >= 0.0f);
        CHECK(f.z < 1.0f);
        const float at = f.x + f.z;
        if (before >= 0.0f) CHECK(at - before == doctest::Approx(15.0f / 60.0f).epsilon(0.01));
        before = at;
    }
    CHECK(before > 14.4f);
    CHECK(before <= 15.0f);
}

TEST_CASE("particles: a random version stays with its particle, also when others die") {
    ParticleEmitter e = counting(0.0f);
    e.flipbookColumns = e.flipbookRows = 2;
    e.randomFrame = e.mirror = true;
    e.lifetime = {0.2f, 2.0f};
    e.speed = {0.0f, 0.0f};
    e.shape = EmitterShape::Box;
    e.boxSize = vec3(10.0f);
    e.blend = ParticleBlend::Additive; // not sorted
    e.emit(200);
    e.update(kIdentity, kDt);
    std::vector<ParticleInstance> first, later;
    buildParticleInstances(e, kIdentity, vec3(0, 0, 5), vec3(0, 0, -1), first);
    std::array<int, 4> of{};
    int flipped = 0;
    for (const ParticleInstance& p : first) {
        REQUIRE(p.frame.x >= 0.0f);
        REQUIRE(p.frame.x < 4.0f);
        ++of[static_cast<size_t>(p.frame.x)];
        flipped += p.frame.w > 0.5f;
        CHECK(p.frame.z == 0.0f);
    }
    for (const int n : of) CHECK(n > 25);
    CHECK(flipped > 60);
    CHECK(flipped < 140);
    run(e, 1.0f);
    buildParticleInstances(e, kIdentity, vec3(0, 0, 5), vec3(0, 0, -1), later);
    CHECK(later.size() < first.size());
    CHECK(later.size() > 20);
    for (const ParticleInstance& p : later) {
        const auto same = std::find_if(first.begin(), first.end(), [&](const ParticleInstance& q) { return vec3(q.positionSize) == vec3(p.positionSize); });
        REQUIRE(same != first.end());
        CHECK(same->frame == p.frame);
    }
}

TEST_CASE("particles: picking pictures leaves the rest of an emitter's random sequence alone") {
    ParticleEmitter a = counting(0.0f), b = a;
    a.emit(1);
    b.emit(1);
    b.flipbookColumns = 2;
    b.randomFrame = true;
    a.update(kIdentity, kDt);
    b.update(kIdentity, kDt);
    CHECK(a.particles().position[0] == b.particles().position[0]);
    CHECK(a.particles().size[0] == b.particles().size[0]);
}

TEST_CASE("particles: bounds hold a quad that stands on its bottom edge") {
    ParticleEmitter e = counting(0.0f);
    e.shape = EmitterShape::Point;
    e.speed = {0.0f, 0.0f};
    e.size = {1.0f, 1.0f};
    e.pivot = {0.0f, -1.0f};
    e.renderMode = ParticleRenderMode::Upright;
    e.emit(1);
    e.update(kIdentity, kDt);
    CHECK(e.bounds().max.y >= 1.0f);
}

// --- One emitter for a whole scene ------------------------------------------------------------

TEST_CASE("particles: a spray starts where it says, whichever way it points") {
    ParticleEmitter e = counting(0.0f);
    e.shape = EmitterShape::Point;
    e.angle = 0.0f;
    e.speed = {2.0f, 2.0f};
    e.size = {0.5f, 0.5f};
    e.lifetime = {4.0f, 4.0f};
    ParticleSpray s;
    s.from = s.to = {10, 1, -3};
    s.up = {5, 0, 0};
    s.count = 3;
    s.size = 2.0f;
    s.speed = 1.5f;
    s.life = 0.5f;
    s.velocity = {0, 1, 0};
    s.tint = {0.5f, 0.25f, 1.0f, 0.5f};
    e.emit(s);
    CHECK(e.pending());
    CHECK(e.alive());
    e.update(kIdentity, 0.0f); // also with no time passing, so that it shows in the same picture
    CHECK_FALSE(e.pending());
    REQUIRE(e.particleCount() == 3);
    const auto& P = e.particles();
    for (size_t i = 0; i < 3; ++i) {
        CHECK(glm::length(P.position[i] - vec3(10, 1, -3)) < 1e-4f);
        CHECK(glm::length(P.velocity[i] - vec3(3, 1, 0)) < 1e-3f);
        CHECK(P.size[i] == doctest::Approx(1.0f));
        CHECK(P.lifetime[i] == doctest::Approx(2.0f));
        CHECK(P.age[i] == 0.0f);
    }
    e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {1.0f, vec4(1.0f)}};
    std::vector<ParticleInstance> out;
    buildParticleInstances(e, kIdentity, vec3(0), vec3(0, 0, -1), out);
    CHECK(glm::length(out[0].color - s.tint) < 1e-4f);

    // Straight down, and along a line: evenly.
    ParticleEmitter line = counting(0.0f);
    line.shape = EmitterShape::Point;
    line.angle = 0.0f;
    line.speed = {1.0f, 1.0f};
    s = {};
    s.to = {4, 0, 0};
    s.up = {0, -1, 0};
    s.count = 4;
    line.emit(s);
    line.update(kIdentity, kDt);
    REQUIRE(line.particleCount() == 4);
    for (size_t i = 0; i < 4; ++i) {
        CHECK(line.particles().position[i].x == doctest::Approx(static_cast<float>(i + 1)));
        CHECK(line.particles().velocity[i].y == doctest::Approx(-1.0f));
    }
}

TEST_CASE("particles: when full the oldest make room, or nothing comes") {
    for (const bool recycle : {false, true}) {
        ParticleEmitter e = counting(0.0f);
        e.maxParticles = 10;
        e.recycle = recycle;
        e.speed = {0.0f, 0.0f};
        ParticleSpray s;
        s.count = 6;
        e.emit(s);
        run(e, 0.5f);
        s.from = s.to = {50, 0, 0};
        e.emit(s);
        e.update(kIdentity, kDt);
        CHECK(e.particleCount() == 10);
        int fresh = 0;
        for (size_t i = 0; i < e.particleCount(); ++i) fresh += e.particles().position[i].x > 40.0f;
        CHECK(fresh == (recycle ? 6 : 4));
        s.count = 500;
        e.emit(s);
        e.update(kIdentity, kDt);
        CHECK(e.particleCount() == 10);
        e.emit(s);
        e.clear();
        CHECK(e.particleCount() == 0); // and what was asked for is dropped (the emitter itself plays on)
        CHECK_FALSE(e.pending());
    }
}

TEST_CASE("particles: a spray picks from some of the versions, and lands on its own ground") {
    ParticleEmitter e = counting(0.0f);
    e.flipbookColumns = e.flipbookRows = 4;
    e.randomFrame = true;
    e.gravity = 1.0f;
    e.speed = {0.0f, 0.0f};
    e.collision = ParticleCollision::Ground;
    ParticleSpray s;
    s.from = s.to = {0, 9, 0};
    s.ground = 7.0f;
    s.count = 60;
    s.firstFrame = 8;
    s.frames = 4;
    e.emit(s);
    for (int i = 0; i < 180; ++i) {
        e.update(kIdentity, kDt);
        for (size_t k = 0; k < e.particleCount(); ++k) REQUIRE(e.particles().position[k].y >= 7.0f);
    }
    std::vector<ParticleInstance> out;
    buildParticleInstances(e, kIdentity, vec3(0), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 60);
    std::array<int, 4> of{};
    for (const ParticleInstance& p : out) {
        REQUIRE(p.frame.x >= 8.0f);
        REQUIRE(p.frame.x < 12.0f);
        ++of[static_cast<size_t>(p.frame.x) - 8];
    }
    for (const int n : of) CHECK(n > 4);
}

TEST_CASE("particles: the pictures of a spray can begin further on") {
    ParticleEmitter e = counting(0.0f);
    e.flipbookColumns = e.flipbookRows = 4;
    e.blendFrames = e.mirror = true;
    e.lifetime = {1.0f, 1.0f};
    ParticleSpray s;
    s.count = 8;
    s.firstFrame = 5;
    e.emit(s);
    e.update(kIdentity, 0.0f);
    std::vector<ParticleInstance> out;
    buildParticleInstances(e, kIdentity, vec3(0), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 8);
    for (const ParticleInstance& p : out) CHECK(p.frame.x == 5.0f);
    e.update(kIdentity, 0.5f);
    buildParticleInstances(e, kIdentity, vec3(0), vec3(0, 0, -1), out);
    REQUIRE(out.size() == 8);
    for (const ParticleInstance& p : out) CHECK(p.frame.x + p.frame.z == doctest::Approx(10.0f)); // half way to 15
}

TEST_CASE("particles: a draw is cut at the widest gaps in depth") {
    std::vector<ParticleInstance> far(9);
    const float depths[] = {60, 59, 40, 39.5f, 39, 12, 11, 2, 1.5f};
    for (size_t i = 0; i < far.size(); ++i) far[i].positionSize = {0, 0, -depths[i], 0.2f};
    using Ends = std::vector<size_t>;
    CHECK(splitParticleInstances(far, vec3(0), vec3(0, 0, -1), 4.0f, 4) == Ends{2, 5, 7, 9});
    CHECK(splitParticleInstances(far, vec3(0), vec3(0, 0, -1), 4.0f, 2) == Ends{5, 9}); // 27 m, between 39 and 12
    CHECK(splitParticleInstances(far, vec3(0), vec3(0, 0, -1), 100.0f, 4) == Ends{9});
    CHECK(splitParticleInstances(far, vec3(0), vec3(0, 0, -1), 4.0f, 1) == Ends{9});
    CHECK(splitParticleInstances({}, vec3(0), vec3(0, 0, -1), 4.0f, 4).empty());
}
