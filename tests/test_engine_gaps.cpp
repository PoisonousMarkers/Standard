#include <ostream>
#include <doctest/doctest.h>
#include "audio/Audio.h"
#include "core/Tween.h"
#include "game/FirstPersonController.h"
#include "scene/World.h"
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
