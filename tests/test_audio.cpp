#include <ostream> // doctest prints values with operator<<; MSVC needs this for shared_ptr
#include <doctest/doctest.h>
#include "audio/Audio.h"
#include <SDL3/SDL.h>
#include <cmath>

using namespace sd;

namespace {
SoundRef makeTone(float seconds) {
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
    int n = static_cast<int>(seconds * spec.freq);
    std::vector<u8> bytes(n * sizeof(float));
    auto* f = reinterpret_cast<float*>(bytes.data());
    for (int i = 0; i < n; ++i) f[i] = 0.2f * std::sin(i * 0.05f);
    return Audio::fromPcm(spec, std::move(bytes));
}
} // namespace

TEST_CASE("audio plays one-shots, frees finished voices and fades music out") {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Audio audio;
    REQUIRE(audio.available());

    SoundRef tone = makeTone(0.1f);
    CHECK(tone->durationSeconds() == doctest::Approx(0.1f).epsilon(0.01));
    audio.play(tone, 0.5f);
    audio.play(tone, 0.5f, 1.5f);
    CHECK(audio.activeVoices() == 2);
    for (int i = 0; i < 100 && audio.activeVoices() > 0; ++i) {
        SDL_Delay(10);
        audio.update(0.01f);
    }
    CHECK(audio.activeVoices() == 0);

    audio.playMusic(makeTone(0.05f), 1.0f, 0.2f);
    CHECK(audio.musicPlaying());
    for (int i = 0; i < 30; ++i) {
        SDL_Delay(10);
        audio.update(0.01f); // looping keeps it alive well past its 0.05 s length
    }
    CHECK(audio.musicPlaying());
    audio.stopMusic(0.1f);
    for (int i = 0; i < 20; ++i) audio.update(0.01f);
    CHECK_FALSE(audio.musicPlaying());

    CHECK_FALSE(audio.load("does/not/exist.wav"));
}
