#include <ostream> // doctest prints values with operator<<
#include <doctest/doctest.h>
#include "audio/Audio.h"
#include "core/Tween.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <memory>
#include <vector>

using namespace sd;

TEST_CASE("easing curves start at 0 and end at 1") {
    const EaseFn fns[] = {ease::linear,    ease::inQuad,   ease::outQuad, ease::inOutQuad,
                          ease::inCubic,   ease::outCubic, ease::inOutCubic, ease::inSine,
                          ease::outSine,   ease::inOutSine, ease::outBack};
    for (EaseFn f : fns) {
        CHECK(f(0.0f) == doctest::Approx(0.0f).epsilon(1e-5));
        CHECK(f(1.0f) == doctest::Approx(1.0f).epsilon(1e-5));
    }
    CHECK(ease::inOutQuad(0.5f) == doctest::Approx(0.5f));
    CHECK(ease::inOutCubic(0.5f) == doctest::Approx(0.5f));
    CHECK(ease::inOutSine(0.5f) == doctest::Approx(0.5f));
    CHECK(ease::inQuad(0.5f) < 0.5f);
    CHECK(ease::outQuad(0.5f) > 0.5f);
    bool overshoots = false;
    for (int i = 1; i < 100; ++i) overshoots |= ease::outBack(i / 100.0f) > 1.0f;
    CHECK(overshoots);
}

TEST_CASE("tweens reach the midpoint and end values") {
    Tweens tw;
    float f = 2.0f;
    vec3 p{0.0f};
    vec4 c{0, 0, 0, 1};
    tw.to(f, 4.0f, 1.0f, ease::linear);
    tw.to(p, vec3(2, 4, -6), 1.0f, ease::linear);
    tw.to(c, vec4(1, 0.5f, 0, 0), 1.0f, ease::linear);
    CHECK(tw.size() == 3u);
    tw.update(0.5f);
    CHECK(f == doctest::Approx(3.0f));
    CHECK(p.x == doctest::Approx(1.0f));
    CHECK(p.y == doctest::Approx(2.0f));
    CHECK(p.z == doctest::Approx(-3.0f));
    CHECK(c.x == doctest::Approx(0.5f));
    CHECK(c.y == doctest::Approx(0.25f));
    CHECK(c.w == doctest::Approx(0.5f));
    tw.update(0.75f);
    CHECK(f == 4.0f);
    CHECK(p.z == -6.0f);
    CHECK(tw.size() == 0u);

    quat q(1, 0, 0, 0);
    quat end = glm::angleAxis(math::radians(90.0f), math::kUp);
    tw.to(q, end, 1.0f, ease::linear);
    tw.update(0.5f);
    CHECK(glm::angle(q) == doctest::Approx(math::radians(45.0f)).epsilon(1e-3));
    tw.update(0.5f);
    CHECK(glm::angle(q) == doctest::Approx(math::radians(90.0f)).epsilon(1e-3));
}

TEST_CASE("start value is captured after the delay") {
    Tweens tw;
    float f = 0.0f;
    tw.to(f, 10.0f, 1.0f, ease::linear).delay(1.0f);
    tw.update(0.5f);
    CHECK(f == 0.0f);
    f = 6.0f; // changed while the tween waits
    tw.update(0.5f); // delay just ends, no progress yet
    CHECK(f == doctest::Approx(6.0f));
    tw.update(0.5f);
    CHECK(f == doctest::Approx(8.0f));

    // Leftover time after a delay counts toward the tween.
    float g = 0.0f;
    tw.to(g, 1.0f, 1.0f, ease::linear).delay(0.25f);
    tw.update(0.75f);
    CHECK(g == doctest::Approx(0.5f));
}

TEST_CASE("onComplete fires exactly once") {
    Tweens tw;
    float f = 0.0f;
    int done = 0;
    TweenId id = tw.to(f, 1.0f, 0.5f).onComplete([&] { ++done; });
    CHECK(tw.active(id));
    for (int i = 0; i < 10; ++i) tw.update(0.1f);
    CHECK(done == 1);
    CHECK_FALSE(tw.active(id));
    CHECK(f == 1.0f);

    // Cancelled tweens don't complete.
    TweenId other = tw.to(f, 0.0f, 0.5f).onComplete([&] { ++done; });
    tw.update(0.1f);
    tw.cancel(other);
    tw.update(1.0f);
    CHECK(done == 1);
}

TEST_CASE("loops and yoyo") {
    Tweens tw;
    float f = 0.0f;
    int done = 0;
    tw.to(f, 1.0f, 1.0f, ease::linear).loops(3).onComplete([&] { ++done; });
    tw.update(0.5f);
    CHECK(f == doctest::Approx(0.5f));
    tw.update(1.0f); // second play, halfway: restarts from the captured start
    CHECK(f == doctest::Approx(0.5f));
    tw.update(1.0f);
    CHECK(f == doctest::Approx(0.5f));
    CHECK(done == 0);
    tw.update(1.0f);
    CHECK(f == 1.0f);
    CHECK(done == 1);

    float y = 0.0f;
    tw.to(y, 1.0f, 1.0f, ease::linear).loops(2).yoyo(true).onComplete([&] { ++done; });
    tw.update(0.75f);
    CHECK(y == doctest::Approx(0.75f));
    tw.update(0.5f); // 0.25 into the return leg
    CHECK(y == doctest::Approx(0.75f));
    tw.update(0.5f);
    CHECK(y == doctest::Approx(0.25f));
    tw.update(0.5f);
    CHECK(y == 0.0f);
    CHECK(done == 2);

    float z = 0.0f;
    TweenId forever = tw.to(z, 1.0f, 0.5f, ease::linear).loops(-1).yoyo(true);
    for (int i = 0; i < 100; ++i) tw.update(0.1f);
    CHECK(tw.active(forever));
    CHECK(z >= 0.0f);
    CHECK(z <= 1.0f);
    tw.cancel(forever);
    CHECK_FALSE(tw.active(forever));
    CHECK(tw.size() == 0u);
}

TEST_CASE("custom tweens receive eased t") {
    Tweens tw;
    std::vector<float> seen;
    tw.custom(1.0f, [&](float t) { seen.push_back(t); }, ease::inQuad);
    tw.update(0.5f);
    tw.update(0.5f);
    REQUIRE(seen.size() == 2);
    CHECK(seen[0] == doctest::Approx(0.25f));
    CHECK(seen[1] == 1.0f);
}

TEST_CASE("after and every timers") {
    Tweens tw;
    int once = 0, ticks = 0, forever = 0;
    tw.after(1.0f, [&] { ++once; });
    tw.every(0.25f, [&] { ++ticks; }, 3);
    TweenId f = tw.every(0.1f, [&] { ++forever; });
    tw.update(0.5f);
    CHECK(once == 0);
    CHECK(ticks == 2);
    tw.update(0.6f);
    CHECK(once == 1);
    CHECK(ticks == 3);
    tw.update(10.0f);
    CHECK(once == 1);
    CHECK(ticks == 3);
    CHECK(forever >= 100);
    CHECK(tw.active(f));
    CHECK(tw.size() == 1u);
    tw.cancelAll();
    CHECK(tw.size() == 0u);
    CHECK_FALSE(tw.active(f));

    int delayed = 0;
    tw.after(0.5f, [&] { ++delayed; }).delay(1.0f);
    tw.update(1.25f);
    CHECK(delayed == 0);
    tw.update(0.3f);
    CHECK(delayed == 1);
}

TEST_CASE("cancel and active are safe with any id") {
    Tweens tw;
    CHECK_FALSE(tw.active(kNullTween));
    CHECK_FALSE(tw.active(12345));
    tw.cancel(12345);
    float f = 0.0f, g = 0.0f; // separate targets: to() on the same target replaces
    TweenId a = tw.to(f, 1.0f, 1.0f);
    TweenId b = tw.to(g, 1.0f, 1.0f);
    CHECK(a != b);
    CHECK(tw.active(a));
    tw.cancel(a);
    CHECK_FALSE(tw.active(a));
    CHECK(tw.active(b));
    tw.cancel(a); // twice is fine
    tw.update(2.0f);
    CHECK_FALSE(tw.active(b));
    tw.cancel(b);
    CHECK(tw.size() == 0u);
}

TEST_CASE("callbacks can start and cancel tweens during update") {
    Tweens tw;
    float f = 0.0f;
    int chained = 0;
    TweenId second = kNullTween;
    tw.after(0.5f, [&] {
        second = tw.to(f, 1.0f, 1.0f, ease::linear).onComplete([&] { ++chained; });
        for (int i = 0; i < 50; ++i) tw.after(0.1f, [] {}); // many additions: no invalidated iteration
    });
    TweenId victim = tw.every(0.1f, [] {});
    tw.after(0.5f, [&] { tw.cancel(victim); });
    tw.update(0.5f);
    CHECK(tw.active(second));
    CHECK_FALSE(tw.active(victim));
    CHECK(f == 0.0f); // added during update: starts advancing next update
    tw.update(0.5f);
    CHECK(f == doctest::Approx(0.5f));
    tw.update(0.5f);
    CHECK(chained == 1);
    CHECK(tw.size() == 0u);

    // A tween cancelling itself and cancelAll from inside a callback.
    int calls = 0;
    TweenId self = kNullTween;
    self = tw.every(0.1f, [&] {
        ++calls;
        tw.cancel(self);
    });
    tw.update(1.0f);
    CHECK(calls == 1);
    tw.every(0.1f, [&] { tw.cancelAll(); });
    tw.every(0.1f, [&] { ++calls; });
    tw.update(1.0f);
    CHECK(tw.size() == 0u);
}

TEST_CASE("destroying Tweens with pending tweens calls nothing") {
    int called = 0;
    auto token = std::make_shared<int>(7);
    {
        Tweens tw;
        float f = 0.0f;
        tw.to(f, 1.0f, 1.0f).onComplete([&] { ++called; });
        tw.after(1.0f, [&called, token] { ++called; });
        tw.update(0.5f);
        tw.every(0.1f, [&] { ++called; }); // still pending
        CHECK(token.use_count() == 2);
    }
    CHECK(called == 0);
    CHECK(token.use_count() == 1); // captured state was released
}

namespace {
SoundRef makeLoop(float seconds, float freq) {
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
    int n = static_cast<int>(seconds * spec.freq);
    std::vector<u8> bytes(static_cast<size_t>(n) * sizeof(float));
    auto* f = reinterpret_cast<float*>(bytes.data());
    for (int i = 0; i < n; ++i) f[i] = 0.2f * std::sin(static_cast<float>(i) * freq);
    return Audio::fromPcm(spec, std::move(bytes));
}

void pump(Audio& audio, int steps) {
    for (int i = 0; i < steps; ++i) {
        SDL_Delay(2);
        audio.update(0.01f);
    }
}
} // namespace

TEST_CASE("crossfadeMusic switches tracks and ambience is independent") {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Audio audio;
    REQUIRE(audio.available());

    SoundRef a = makeLoop(0.05f, 0.05f);
    SoundRef b = makeLoop(0.05f, 0.08f);
    SoundRef c = makeLoop(0.05f, 0.11f);
    SoundRef wind = makeLoop(0.05f, 0.02f);

    // Nothing playing: fades the new track in after the gap.
    CHECK(audio.currentMusic() == nullptr);
    audio.crossfadeMusic(a, 0.8f, 0.1f, 0.1f, 0.05f);
    CHECK_FALSE(audio.musicPlaying());
    pump(audio, 10);
    CHECK(audio.musicPlaying());
    CHECK(audio.currentMusic() == a.get());

    audio.playAmbience(wind, 0.5f, 0.1f);
    CHECK(audio.ambiencePlaying());

    // Old track fades out (still current meanwhile), then the new one takes over.
    audio.crossfadeMusic(b, 0.8f, 0.1f, 0.1f, 0.0f);
    CHECK(audio.currentMusic() == a.get());
    pump(audio, 20);
    CHECK(audio.musicPlaying());
    CHECK(audio.currentMusic() == b.get());
    CHECK(a.use_count() == 1); // the old track was released
    CHECK(audio.ambiencePlaying());

    // A newer call mid-crossfade wins.
    audio.crossfadeMusic(a, 0.8f, 0.2f, 0.1f, 0.0f);
    pump(audio, 5);
    audio.crossfadeMusic(c, 0.8f, 0.1f, 0.1f, 0.0f);
    pump(audio, 30);
    CHECK(audio.currentMusic() == c.get());
    CHECK(b.use_count() == 1);
    CHECK(a.use_count() == 1);

    // Music and ambience stop independently.
    audio.stopMusic(0.05f);
    pump(audio, 10);
    CHECK_FALSE(audio.musicPlaying());
    CHECK(audio.currentMusic() == nullptr);
    CHECK(audio.ambiencePlaying());

    audio.playMusic(a, 1.0f);
    audio.fadeAmbienceTo(0.0f, 0.05f);
    pump(audio, 10);
    CHECK(audio.ambiencePlaying()); // faded to 0 but still running
    audio.stopAmbience(0.1f);       // already silent: stops on the next update
    pump(audio, 2);
    CHECK_FALSE(audio.ambiencePlaying());
    CHECK(wind.use_count() == 1);
    CHECK(audio.musicPlaying());
    CHECK(audio.currentMusic() == a.get());

    // Immediate crossfade with no fades or gap.
    audio.crossfadeMusic(b, 1.0f, 0.0f, 0.0f, 0.0f);
    CHECK(audio.currentMusic() == b.get());
    audio.crossfadeMusic(nullptr, 1.0f, 0.0f);
    CHECK_FALSE(audio.musicPlaying());
}
