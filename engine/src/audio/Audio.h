#pragma once
// Audio: WAV sounds, one-shot playback, a looping music track and a separate
// looping ambience channel, on SDL3 audio streams (SDL converts sample rates and
// formats for us).
//
//   SoundRef jump = audio.load("sounds/jump.wav");
//   audio.play(jump, 0.8f);                    // fire and forget
//   audio.play(jump, 0.8f, 1.2f);              // with pitch
//   audio.playMusic(audio.load("music/cave.wav"), 0.5f, 2.0f);  // fade in over 2 s
//   audio.stopMusic(1.5f);                     // fade out over 1.5 s
//   audio.crossfadeMusic(boss, 0.6f, 1.0f, 0.5f, 0.25f); // out 1 s, 0.25 s silence, in 0.5 s
//   audio.playAmbience(audio.load("sounds/wind.wav"), 0.3f, 2.0f);  // independent of music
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

using VoiceId = u64;
inline constexpr VoiceId kNoVoice = 0;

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
    // When all voices are busy, the oldest one is cut. Returns an id for stop() /
    // playing(), or kNoVoice if nothing was played. Ids are never reused.
    VoiceId play(const SoundRef& sound, float volume = 1.0f, float pitch = 1.0f);
    // Stop one voice (e.g. a voice line when dialogue is skipped). Unknown or
    // finished ids are ignored.
    void stop(VoiceId voice);
    bool playing(VoiceId voice) const;
    void stopAllSounds();

    // One looping music track. Starting a new track replaces the current one.
    void playMusic(const SoundRef& sound, float volume = 1.0f, float fadeInSeconds = 0.0f);
    void stopMusic(float fadeOutSeconds = 0.0f);
    // Fade the music volume to a new level (e.g. duck it under a sound effect).
    void fadeMusicTo(float volume, float seconds);
    bool musicPlaying() const { return m_music.stream != nullptr; }
    // The track on the music channel (also while it fades out), or nullptr.
    const Sound* currentMusic() const { return m_music.sound.get(); }
    // Fade the current track out over fadeOutSeconds, wait gapSeconds, then start
    // `next` fading in to `volume`. With nothing playing, `next` fades in after the
    // gap. A newer crossfadeMusic / playMusic / stopMusic call replaces a pending
    // one. A null `next` just fades the music out.
    void crossfadeMusic(const SoundRef& next, float volume = 1.0f, float fadeOutSeconds = 1.0f,
                        float fadeInSeconds = 1.0f, float gapSeconds = 0.0f);

    // A second looping channel (wind, rain, room tone), independent of music.
    void playAmbience(const SoundRef& sound, float volume = 1.0f, float fadeInSeconds = 0.0f);
    void stopAmbience(float fadeOutSeconds = 0.0f);
    void fadeAmbienceTo(float volume, float seconds);
    bool ambiencePlaying() const { return m_ambience.stream != nullptr; }

    void setMasterVolume(float volume);
    float masterVolume() const { return m_master; }

    // Called by the Application once per frame: runs fades and crossfades, frees finished voices.
    void update(float dt);
    int activeVoices() const { return static_cast<int>(m_voices.size()); }

private:
    struct Voice {
        VoiceId id = kNoVoice;
        SDL_AudioStream* stream = nullptr;
        SoundRef sound; // keeps the data alive while playing
    };
    // A looping stream with a volume fade (used for music and ambience).
    struct LoopChannel {
        SDL_AudioStream* stream = nullptr;
        SoundRef sound;          // the stream's get-callback reads it: destroy the stream first
        float volume = 1.0f;     // current
        float target = 1.0f;     // fade target
        float fadeRate = 0.0f;   // volume units per second (0 = no fade)
        bool stopAfterFade = false;
    };
    // Crossfade waiting for the old track to fade out and the gap to pass.
    struct PendingMusic {
        SoundRef next;
        float volume = 1.0f;
        float fadeIn = 0.0f;
        float gapLeft = 0.0f;
    };

    static void SDLCALL loopCallback(void* userdata, SDL_AudioStream* stream, int additional, int total);
    void startLoop(LoopChannel& ch, const SoundRef& sound, float volume, float fadeInSeconds);
    void fadeLoopTo(LoopChannel& ch, float volume, float seconds);
    void stopLoop(LoopChannel& ch, float fadeOutSeconds);
    void updateLoop(LoopChannel& ch, float dt);
    static void destroyLoop(LoopChannel& ch);
    void applyGain(LoopChannel& ch) const;

    SDL_AudioDeviceID m_device = 0;
    SDL_AudioSpec m_deviceSpec{};
    std::vector<Voice> m_voices;
    VoiceId m_nextVoice = 1;
    LoopChannel m_music;
    LoopChannel m_ambience;
    PendingMusic m_pendingMusic; // valid while m_pendingMusic.next is set
    float m_master = 1.0f;
};

} // namespace sd
