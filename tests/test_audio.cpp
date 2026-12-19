#include <ostream> // doctest prints values with operator<<; MSVC needs this for shared_ptr
#include <doctest/doctest.h>
#include "audio/Audio.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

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

namespace {
// Crossings of zero going up per second, on one channel of a loaded sound: its pitch.
float risingCrossingsPerSecond(const Sound& s, int channel) {
    const auto& x = s.samples();
    int crossings = 0;
    for (i64 f = 1; f < s.frames(); ++f) {
        const float a = x[static_cast<size_t>((f - 1) * s.channels() + channel)];
        const float b = x[static_cast<size_t>(f * s.channels() + channel)];
        if (a < 0.0f && b >= 0.0f) ++crossings;
    }
    return static_cast<float>(crossings) * static_cast<float>(s.sampleRate()) / static_cast<float>(s.frames());
}
} // namespace

// tests/data/tone_stereo.ogg: 0.5 s at 22.05 kHz, 440 Hz left, 880 Hz right, peak 1/16
// (ffmpeg's sine source is at 1/8, then halved; Vorbis q2);
// tone_mono.wav: 0.1 s of 440 Hz, 16-bit. Both made with ffmpeg's sine source.
TEST_CASE("audio loads Ogg Vorbis and WAV files, told apart by their contents") {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Audio audio;
    SoundRef ogg = audio.loadFile(std::string(SD_TEST_DATA_DIR) + "/tone_stereo.ogg");
    REQUIRE(ogg);
    CHECK(ogg->channels() == 2);
    CHECK(ogg->sampleRate() == 22050);
    CHECK(ogg->frames() == 11025); // Vorbis keeps the exact length
    CHECK(ogg->durationSeconds() == doctest::Approx(0.5f).epsilon(0.001));
    CHECK(risingCrossingsPerSecond(*ogg, 0) == doctest::Approx(440.0f).epsilon(0.02));
    CHECK(risingCrossingsPerSecond(*ogg, 1) == doctest::Approx(880.0f).epsilon(0.02));
    float peak = 0.0f;
    for (float v : ogg->samples()) peak = std::max(peak, std::fabs(v));
    CHECK(peak == doctest::Approx(0.0625f).epsilon(0.2)); // 16-bit full scale is 1, not 32768

    SoundRef wav = audio.loadFile(std::string(SD_TEST_DATA_DIR) + "/tone_mono.wav");
    REQUIRE(wav);
    CHECK(wav->channels() == 1);
    CHECK(wav->frames() == 2205);
    CHECK(risingCrossingsPerSecond(*wav, 0) == doctest::Approx(440.0f).epsilon(0.03));

    // The same Ogg bytes under a .wav name still load (the first bytes decide), and a
    // damaged file is refused without crashing.
    const std::string dir = (std::filesystem::temp_directory_path() / "").string();
    size_t size = 0;
    void* bytes = SDL_LoadFile((std::string(SD_TEST_DATA_DIR) + "/tone_stereo.ogg").c_str(), &size);
    REQUIRE(bytes);
    const std::string renamed = dir + "sd_test_ogg_named.wav";
    const std::string damaged = dir + "sd_test_ogg_damaged.ogg";
    REQUIRE(SDL_SaveFile(renamed.c_str(), bytes, size));
    std::vector<u8> cut(static_cast<const u8*>(bytes), static_cast<const u8*>(bytes) + 64); // headers cut short
    SDL_free(bytes);
    REQUIRE(SDL_SaveFile(damaged.c_str(), cut.data(), cut.size()));
    SoundRef named = audio.loadFile(renamed);
    REQUIRE(named);
    CHECK(named->frames() == 11025);
    CHECK_FALSE(audio.loadFile(damaged));
    SDL_RemovePath(renamed.c_str());
    SDL_RemovePath(damaged.c_str());
}
