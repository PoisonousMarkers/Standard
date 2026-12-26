#include <ostream>
#include <doctest/doctest.h>
#include "audio/Audio.h"
#include "core/Tween.h"
#include "game/FirstPersonController.h"
#include "scene/World.h"
#include "scene/SurfaceMotion.h"
#include <SDL3/SDL.h>
#include <cmath>

using namespace sd;

TEST_CASE("Tweens: paused and timeScale") {
    Tweens tw;
    float v = 0.0f;
    tw.to(v, 10.0f, 1.0f, ease::linear);
    tw.update(0.0f);
    tw.paused = true;
    tw.update(0.5f);
    CHECK(v == doctest::Approx(0.0f));
    tw.paused = false;
    tw.timeScale = 0.5f;
    tw.update(0.5f); // 0.25 s of tween time
    CHECK(v == doctest::Approx(2.5f));
}

TEST_CASE("Tweens: a new to() on the same target replaces the old one") {
    Tweens tw;
    float v = 0.0f;
    TweenId first = tw.to(v, 100.0f, 1.0f, ease::linear);
    tw.update(0.5f);
    TweenId second = tw.to(v, 0.0f, 1.0f, ease::linear);
    CHECK_FALSE(tw.active(first));
    CHECK(tw.active(second));
    float before = v;
    tw.update(0.5f);
    CHECK(v < before); // only the second tween drives v now
    tw.cancelTarget(&v);
    CHECK_FALSE(tw.active(second));
}

TEST_CASE("FirstPersonController: movement lock keeps mouse look") {
    World world;
    Input input;
    FirstPersonController fpc;
    fpc.setPosition({0, 0, 0});
    fpc.setMovementLocked(true);
    input.onKey(SDL_SCANCODE_W, true);
    for (int i = 0; i < 30; ++i) fpc.fixedUpdate(world, input, 1.0f / 60.0f);
    CHECK(glm::length(fpc.feet()) == doctest::Approx(0.0f));
    float yaw = fpc.yaw();
    fpc.look({100.0f, 0.0f});
    CHECK(fpc.yaw() != doctest::Approx(yaw));
    fpc.setMovementLocked(false);
    for (int i = 0; i < 30; ++i) fpc.fixedUpdate(world, input, 1.0f / 60.0f);
    CHECK(glm::length(fpc.feet()) > 0.1f);
}

TEST_CASE("Audio: play returns a voice id that can be stopped") {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Audio audio;
    REQUIRE(audio.available());
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
    std::vector<u8> bytes(44100 * sizeof(float)); // 1 s of silence
    SoundRef s = Audio::fromPcm(spec, bytes);
    VoiceId a = audio.play(s);
    VoiceId b = audio.play(s);
    CHECK(a != kNoVoice);
    CHECK(a != b);
    CHECK(audio.playing(a));
    audio.stop(a);
    CHECK_FALSE(audio.playing(a));
    CHECK(audio.playing(b));
    audio.stop(a); // already stopped: ignored
    CHECK(audio.activeVoices() == 1);
    CHECK(audio.play(nullptr) == kNoVoice);
}

TEST_CASE("ExtraColliders: every shape blocks rays and reports its own layer") {
    World w;
    Entity e = w.create(Transform{{0, 0, -5}});
    w.add<Collider>(e, Collider::box(vec3(0.5f), kLayerWall));
    ExtraColliders extra;
    Collider far = Collider::box(vec3(0.5f), kLayerInteractable);
    far.offset = {3, 0, 0};
    extra.shapes.push_back(far);
    w.add<ExtraColliders>(e, extra);

    RayHit a = w.raycast(Ray{{0, 0, 0}, {0, 0, -1}}, 20.0f);
    CHECK(a.entity == e);
    CHECK(a.layer == kLayerWall);
    RayHit b = w.raycast(Ray{{3, 0, 0}, {0, 0, -1}}, 20.0f);
    CHECK(b.entity == e);
    CHECK(b.layer == kLayerInteractable);
    CHECK_FALSE(w.raycast(Ray{{3, 0, 0}, {0, 0, -1}}, 20.0f, kLayerWall));
    CHECK(w.overlapSphere(Sphere{{3, 0, -5}, 0.2f}).size() == 1);
    w.setActive(e, false);
    CHECK_FALSE(w.raycast(Ray{{3, 0, 0}, {0, 0, -1}}, 20.0f));
}

TEST_CASE("FirstPersonController collides with extra shapes") {
    World w;
    Entity e = w.create(Transform{{0, 0, 0}});
    ExtraColliders extra;
    Collider wall = Collider::box({5.0f, 2.0f, 0.1f}, kLayerWall);
    wall.offset = {0, 1, -2};
    extra.shapes.push_back(wall);
    w.add<ExtraColliders>(e, extra);
    Input input;
    input.onKey(SDL_SCANCODE_W, true);
    FirstPersonController fpc;
    fpc.setPosition({0, 0, 0});
    for (int i = 0; i < 120; ++i) fpc.fixedUpdate(w, input, 1.0f / 60.0f);
    CHECK(fpc.feet().z > -2.0f + 0.1f);
}

TEST_CASE("Weather stays on the ground when a visible plant slot is reused") {
    World w;
    const Entity plant = w.create(), carried = w.create();
    w.add<NoInterpolation>(plant);
    w.add<NoInterpolation>(carried); // equipment also follows its current transform
    w.add<WorldSurface>(plant);
    const mat4 start(1.0f);
    mat4 away = start;
    away[3].x = 5.0f;
    SurfaceMotion first(w.registry(), true);
    CHECK_FALSE(first.moves(plant, start));
    CHECK_FALSE(first.moves(carried, start));
    SurfaceMotion next(w.registry(), true);
    CHECK_FALSE(next.moves(plant, away));
    CHECK(next.moves(carried, away));
    CHECK(next.moves(carried, start)); // back where it began, still a moving object
    CHECK_FALSE(SurfaceMotion(w.registry(), false).moves(carried, away));
}

TEST_CASE("NoInterpolation renders at the current transform") {
    World w;
    Entity e = w.create();
    w.get<Transform>(e).position = {0, 0, 0};
    w.snapshotTransforms();
    w.get<Transform>(e).position = {10, 0, 0};
    CHECK(w.interpolatedWorldMatrix(e, 0.0f)[3].x == doctest::Approx(0.0f));
    w.add<NoInterpolation>(e);
    CHECK(w.interpolatedWorldMatrix(e, 0.0f)[3].x == doctest::Approx(10.0f));
}
