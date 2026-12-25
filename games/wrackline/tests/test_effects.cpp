// What flies and puffs, without a screen: how much of it there can be, that it stops, and that it changes nothing.
#include "Effects.h"
#include "Fight.h"
#include "RocketView.h"

using namespace wl;

namespace {
struct Stage : YardWorld {
    Effects effects;
    RocketView rockets;
    std::unique_ptr<Sim> sim;
    Stage() {
        sim = std::make_unique<Sim>(world, physics, nav, tuning, art, 1u);
        effects.build(world, art);
        rockets.build(world, art);
    }
    // As YardScene::draw does it, then as the engine moves the particles before the next picture.
    void frame(const std::vector<FxEvent>& events) {
        effects.update(kDt);
        for (const FxEvent& e : events) effects.play(e, {0, 1.4f, 0});
        effects.follow(*sim, -1.0e9f, kDt);
        effects.drawBullets(sim->bullets(), 1.0f, {0, 1.4f, 0});
        rockets.draw(sim->rockets(), 1.0f);
        updateParticles(world, kDt);
    }
    size_t alive() const {
        size_t n = 0;
        for (auto [e, p] : const_cast<World&>(world).view<ParticleEmitter>().each()) n += p.particleCount();
        return n;
    }
    size_t draws() const { // looking along -Z from the middle, with everything in view
        size_t n = 0;
        std::vector<ParticleInstance> one;
        const vec3 eye{0, 1.6f, 0}, ahead{0, 0, -1};
        for (auto [e, p] : const_cast<World&>(world).view<ParticleEmitter>().each()) {
            if (p.particleCount() == 0) continue;
            buildParticleInstances(p, mat4(1.0f), eye, ahead, one);
            n += p.splitDepth > 0.0f ? splitParticleInstances(one, eye, ahead, p.splitDepth, ParticleEmitter::kMaxSplits).size() : 1;
        }
        return n;
    }
};

// Everything at once and everywhere: more than any fight has.
std::vector<FxEvent> busy(int frame) {
    std::vector<FxEvent> all;
    const auto at = [&](int k) { return vec3(std::sin(1.7f * static_cast<float>(k + frame)) * 12.0f, 0.5f, -3.0f - 5.0f * static_cast<float>((k * 7 + frame) % 9)); };
    const auto every = [&](int frames, Fx type, int k, int value = 0, float strength = 1.0f) {
        if ((frame + k) % frames == 0) all.push_back({type, at(k), k % 2 ? vec3(0, 1, 0) : vec3(0, 0, 1), value, strength});
    };
    every(6, Fx::MuzzleFlash, 1, kHalyard);
    for (int i = 0; i < 9; ++i) every(40, Fx::WallHit, i % 3, kScupper);
    every(6, Fx::WallHit, 2);
    every(9, Fx::PlateHit, 3);
    every(12, Fx::WeakHit, 4);
    every(5, Fx::RobotMuzzle, 5);
    every(7, Fx::RocketBurst, 6);
    every(50, Fx::Shell, 7, 0, 3.0f);
    every(90, Fx::PartBreak, 8);
    every(120, Fx::RobotFall, 9);
    every(300, Fx::LimpetBlast, 10);
    every(20, Fx::Splash, 11, 0, 0.6f);
    every(18, Fx::Footstep, 12, 1, 0.8f);
    every(100, Fx::CrateTip, 13);
    return all;
}
} // namespace

TEST_CASE("effects: the worst fight stays under 1500 particles and 60 draws") {
    Stage s;
    size_t most = 0, draws = 0;
    for (int i = 0; i < 900; ++i) {
        s.frame(busy(i));
        most = std::max(most, s.alive());
        draws = std::max(draws, s.draws());
    }
    MESSAGE("at most " << most << " particles in " << draws << " draws");
    CHECK(most <= 1500);
    CHECK(most > 500); // it is a busy one
    CHECK(draws <= 60);
}

TEST_CASE("effects: when it is over nothing is left, and nothing goes on") {
    Stage s;
    for (int i = 0; i < 120; ++i) s.frame(busy(i));
    CHECK(s.alive() > 100);
    for (int i = 0; i < 420; ++i) s.frame({});
    CHECK(s.alive() == 0);
    CHECK(s.draws() == 0);
    for (int i = 0; i < 60; ++i) s.frame(busy(i));
    s.effects.clear();
    CHECK(s.alive() == 0);
}

TEST_CASE("effects: less detail means fewer of them") {
    Stage full, low;
    low.effects.setDetail(0.25f);
    size_t a = 0, b = 0;
    for (int i = 0; i < 300; ++i) {
        full.frame(busy(i));
        low.frame(busy(i));
        a = std::max(a, full.alive());
        b = std::max(b, low.alive());
    }
    MESSAGE(a << " and " << b);
    CHECK(static_cast<float>(b) < 0.45f * static_cast<float>(a));
    CHECK(b > 0);
}

TEST_CASE("effects: rockets and shells are seen, and nothing shows where they will land") {
    YardWorld y;
    Art art;
    art.sphere = art.cube = art.cylinder = MeshRef(std::make_shared<int>(), reinterpret_cast<Mesh*>(&y)); // something to show; nobody looks into it
    art.make = [&](const MeshData&) { return art.sphere; };
    Effects effects;
    RocketView view;
    const auto seen = [&] {
        size_t n = 0;
        for (auto [e, r] : y.world.view<MeshRenderer>().each()) n += r.visible && r.mesh == art.sphere;
        return n;
    };
    effects.build(y.world, art);
    view.build(y.world, art);
    const size_t none = seen();
    Fight f; // for its rules; what is drawn stands in the other world
    Rockets rockets;
    for (int i = 0; i < 6; ++i) rockets.mark(f.ctx, 1, i, {0, 1, 0}, {3.0f * static_cast<float>(i), 0, -20}, 0.0f, 1.5f);
    view.draw(rockets, 1.0f);
    CHECK(rockets.all().size() == 6);
    CHECK(seen() == none); // aimed at you, and you are not told
    rockets.launch(f.ctx, 1, 0, {0, 1, 0});
    view.draw(rockets, 1.0f);
    CHECK(seen() == none + 2); // the rocket and its flame
    view.clear();
    CHECK(seen() == none);
    std::vector<Shell> shells(3);
    for (Shell& s : shells) s.from = {0, 2, 0}, s.to = {0, 0, -30}, s.flight = 2.0f, s.time = 0.5f;
    effects.drawShells(shells);
    CHECK(seen() == none + 3); // one thing for each, and that is the shell
    effects.drawShells({});
    CHECK(seen() == none);
}

TEST_CASE("effects: amber is only for a weak point that was hit") {
    // The first picture after the event, everything that glows by itself: its red must not run away from its blue.
    const auto warmth = [](Fx type) {
        Stage s;
        s.frame({{type, {0, 1, -5}, {0, 0, 1}, 0, 1.0f}});
        float worst = 1.0f;
        std::vector<ParticleInstance> one;
        for (auto [e, p] : s.world.view<ParticleEmitter>().each()) {
            if (p.blend != ParticleBlend::Additive) continue;
            buildParticleInstances(p, mat4(1.0f), {0, 1, 0}, {0, 0, -1}, one);
            for (const ParticleInstance& i : one) worst = std::max(worst, i.color.r / std::max(i.color.b, 1.0e-4f));
        }
        return worst;
    };
    CHECK(warmth(Fx::WeakHit) > 4.0f);
    for (const Fx type : {Fx::MuzzleFlash, Fx::RobotMuzzle, Fx::PlateHit, Fx::PlateBreak, Fx::CoreHit, Fx::Shell, Fx::RocketBurst, Fx::LimpetBlast, Fx::Tear, Fx::RobotDown, Fx::Lob, Fx::CableCut}) {
        CAPTURE(static_cast<int>(type));
        CHECK(warmth(type) < 1.6f);
    }
}

TEST_CASE("effects: a flash is there in the picture of the shot and gone two later") {
    Stage s;
    s.effects.play({Fx::MuzzleFlash, {0, 1, 0}, {0, 0, -1}, kHalyard}, {0, 1.4f, 0});
    const auto flashes = [&] {
        size_t n = 0;
        for (auto [e, p] : s.world.view<ParticleEmitter>().each())
            if (p.texture == "fx/fx_flashes.png") n += p.particleCount();
        return n;
    };
    CHECK(flashes() == 1);
    updateParticles(s.world, kDt);
    CHECK(flashes() == 1);
    updateParticles(s.world, kDt);
    CHECK(flashes() == 0);
}

TEST_CASE("effects: watching the game does not change it") {
    const auto play = [](bool watched) {
        YardWorld y;
        Sim sim(y.world, y.physics, y.nav, y.tuning, y.art, 5u);
        Effects effects;
        if (watched) effects.build(y.world, y.art);
        sim.start(wl::Area::Pen);
        PlayerInput in;
        in.move = {0, 1};
        for (int i = 0; i < 400; ++i) {
            in.fireHeld = i % 60 < 30;
            in.firePressed = i % 60 == 0;
            sim.look({0.2f, 0.0f}, in.fireHeld, kDt);
            sim.step(in, kDt);
            if (watched) {
                effects.update(kDt);
                for (const FxEvent& e : sim.fx) effects.play(e, {0, 1, 0});
                effects.follow(sim, -1.0e9f, kDt);
                updateParticles(y.world, kDt);
            }
            sim.fx.clear();
        }
        return sim.save().dump();
    };
    CHECK(play(true) == play(false));
}
