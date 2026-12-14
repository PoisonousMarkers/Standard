#pragma once
// Audio: WAV sounds, one-shot playback and one looping music track, on SDL3
// audio streams (SDL converts sample rates and formats for us).
//
//   SoundRef jump = audio.load("sounds/jump.wav");
//   audio.play(jump, 0.8f);                    // fire and forget
//   audio.play(jump, 0.8f, 1.2f);              // with pitch
//   audio.playMusic(audio.load("music/cave.wav"), 0.5f, 2.0f);  // fade in over 2 s
//   audio.stopMusic(1.5f);                     // fade out over 1.5 s
//
// If no audio device is available, every call is a silent no-op.
#include "core/Types.h"
#include <SDL3/SDL_audio.h>
#include <string>
#include <vector>

namespace sd {

class Sound {
public:
    Sound(const SDL_AudioSpec& spec, std::vector<u8> data) : m_spec(spec), m_data(std::move(data)) {}
    const SDL_AudioSpec& spec() const { return m_spec; }
    const std::vector<u8>& data() const { return m_data; }
    float durationSeconds() const;

private:
    SDL_AudioSpec m_spec;
    std::vector<u8> m_data;
};

using SoundRef = Ref<Sound>;

class Audio {
public:
    static constexpr int kMaxVoices = 32;

    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool available() const { return m_device != 0; }

    // Load a WAV file from the assets folder ("sounds/spark.wav"). nullptr on failure.
    SoundRef load(const std::string& assetPath);
    // Load from an absolute path or one relative to the working directory.
    SoundRef loadFile(const std::string& fullPath);
    // Wrap raw PCM data (for generated sounds).
    static SoundRef fromPcm(const SDL_AudioSpec& spec, std::vector<u8> data);

    // One-shot. volume 0..1 (can go above 1), pitch 1 = normal (also changes speed).
    // When all voices are busy, the oldest one is cut.
    void play(const SoundRef& sound, float volume = 1.0f, float pitch = 1.0f);
    void stopAllSounds();

    // One looping music track. Starting a new track replaces the current one.
    void playMusic(const SoundRef& sound, float volume = 1.0f, float fadeInSeconds = 0.0f);
    void stopMusic(float fadeOutSeconds = 0.0f);
    // Fade the music volume to a new level (e.g. duck it under a sound effect).
    void fadeMusicTo(float volume, float seconds);
    bool musicPlaying() const { return m_music.stream != nullptr; }

    void setMasterVolume(float volume);
    float masterVolume() const { return m_master; }

    // Called by the Application once per frame: runs fades, frees finished voices.
    void update(float dt);
    int activeVoices() const { return static_cast<int>(m_voices.size()); }

private:
    struct Voice {
        SDL_AudioStream* stream = nullptr;
        SoundRef sound; // keeps the data alive while playing
    };
    struct Music {
        SDL_AudioStream* stream = nullptr;
        SoundRef sound;
        float volume = 1.0f;     // current
        float target = 1.0f;     // fade target
        float fadeRate = 0.0f;   // volume units per second (0 = no fade)
        bool stopAfterFade = false;
    };

    static void SDLCALL loopCallback(void* userdata, SDL_AudioStream* stream, int additional, int total);
    void destroyMusic();
    void applyMusicGain();

    SDL_AudioDeviceID m_device = 0;
    SDL_AudioSpec m_deviceSpec{};
    std::vector<Voice> m_voices;
    Music m_music;
    float m_master = 1.0f;
};

} // namespace sd
