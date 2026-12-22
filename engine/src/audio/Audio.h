#pragma once
// Audio: WAV sounds mixed in software (audio/Mixer.h) into one SDL3 output
// stream: 2D one-shots, 3D voices, a looping music track and an ambience channel,
// five buses, reverb and a master limiter.
//
//   SoundRef jump = audio.load("sounds/jump.wav");
//   audio.play(jump, 0.8f);                    // fire and forget (2D, SFX bus)
//   audio.play(jump, 0.8f, 1.2f);              // with pitch
//   audio.playMusic(audio.load("music/cave.wav"), 0.5f, 2.0f);  // fade in over 2 s
//   audio.stopMusic(1.5f);                     // fade out over 1.5 s
//   audio.crossfadeMusic(boss, 0.6f, 1.0f, 0.5f, 0.25f); // out 1 s, 0.25 s silence, in 0.5 s
//   audio.playAmbience(audio.load("sounds/wind.wav"), 0.3f, 2.0f);  // independent of music
//
// 3D sound (the listener is set by updateAudio() from an AudioListener component
// or the scene camera, see audio/AudioComponents.h):
//
//   VoiceId v = audio.play3D(engine, pos, {.volume = 0.8f, .loop = true, .maxDistance = 40.0f});
//   audio.setVoicePosition(v, newPos);         // doppler comes from the movement
//   audio.play3D(footsteps, feet, {.pitchVariation = 0.08f, .cooldown = 0.12f}); // SoundGroup
//   audio.setBusVolume(Bus::Music, 0.3f, 2.0f); // duck the music bus over 2 s
//
// Voices: at most AudioConfig::maxRealVoices are mixed. The rest (and every voice
// that is out of range or silent) are virtual: not mixed, but their time runs on, so
// they come back at the right place. Higher priority wins a real slot; among equal
// priorities the louder one does. Over maxVoices in total, the lowest-priority
// (then oldest) voice is cut; a new voice below everything playing is refused.
//
// If no audio device is available, every call is a silent no-op.
#include "audio/AudioDsp.h"
#include "audio/Mixer.h"
#include "core/Types.h"
#include "math/Math.h"
#include <SDL3/SDL_audio.h>
#include <memory>
#include <mutex>
#include <type_traits>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

class Sound {
public:
    // Keeps the bytes as given (data()) and a float32 copy (1 or 2 channels) for the mixer.
    Sound(const SDL_AudioSpec& spec, std::vector<u8> data);
    const SDL_AudioSpec& spec() const { return m_spec; }
    const std::vector<u8>& data() const { return m_data; }
    float durationSeconds() const;

    // Mixer data: interleaved float samples, channels() per frame.
    const std::vector<float>& samples() const { return m_samples; }
    int channels() const { return m_channels; }
    i64 frames() const { return m_channels > 0 ? static_cast<i64>(m_samples.size()) / m_channels : 0; }
    int sampleRate() const { return m_spec.freq; }

private:
    SDL_AudioSpec m_spec;
    std::vector<u8> m_data;
    std::vector<float> m_samples;
    int m_channels = 0;
};

using SoundRef = Ref<Sound>;

// Variants of one sound (footsteps, impacts): each play picks one at random, never
// the same one twice in a row when there are several.
struct SoundGroup {
    std::vector<SoundRef> variants;
    bool empty() const { return variants.empty(); }
};

using VoiceId = u64;
inline constexpr VoiceId kNoVoice = 0;

// How to play a voice. Use designated initializers: {.volume = 0.5f, .loop = true}.
struct PlayParams {
    float volume = 1.0f;          // 0..1 (can go above 1)
    float pitch = 1.0f;           // 1 = normal (also changes speed)
    Bus bus = Bus::Sfx;
    bool loop = false;
    int priority = 128;           // 0..255: higher keeps its real voice when there are too many
    float volumeVariation = 0.0f; // random +- fraction of the volume per play (0.1 = +-10%)
    float pitchVariation = 0.0f;  // random +- fraction of the pitch per play
    float cooldown = 0.0f;        // seconds: refuse a new play of this sound (group) sooner than this
    int maxInstances = 0;         // >0: playing more of this sound (group) stops its oldest instance
    float fadeIn = 0.0f;          // seconds

    // 3D (play3D; play() ignores these unless spatial is set and a position given).
    bool spatial = true;          // false: no panning, distance or doppler (2D at full volume)
    float minDistance = 1.0f;     // metres at full volume
    float maxDistance = 50.0f;    // metres where it reaches silence (and goes virtual)
    Rolloff rolloff = Rolloff::Inverse;
    float spread = 0.0f;          // 0 = point source, 1 = no panning at all (big sources)
    float dopplerFactor = 1.0f;   // 0 = no doppler
    float airAbsorption = 1.0f;   // distance low-pass amount (0 = none)
    bool occlusion = false;       // physics raycasts from the listener muffle it behind walls
    float reverbSend = 1.0f;      // how much reaches the reverb of the zone the listener is in
};

// State of one voice, for HUDs and tests.
struct VoiceInfo {
    bool valid = false;        // false: unknown or finished
    bool isVirtual = false;
    Bus bus = Bus::Sfx;
    int priority = 0;
    float time = 0.0f;         // seconds into the sound
    float gain = 0.0f;         // volume * distance attenuation * occlusion (before bus gains)
    float gainLeft = 0.0f;     // after panning
    float gainRight = 0.0f;
    float pitchRatio = 1.0f;   // pitch * doppler
    float doppler = 1.0f;
    float lowPassHz = 22000.0f;
    float occlusion = 0.0f;    // smoothed 0 (clear) .. 1 (blocked)
    float distance = 0.0f;
    vec3 position{0.0f};
    const Sound* sound = nullptr;
};

struct AudioStats {
    int voices = 0;        // all playing voices
    int realVoices = 0;    // of which mixed
    int virtualVoices = 0; // of which not mixed (time still runs)
    float peak = 0.0f;     // output peak meter (falls off slowly)
    float limiterGain = 1.0f;
    ReverbParams reverb;   // current listener reverb (after zone blending)
};

// Level of one bus, for mixer meters (Audio::busMeter): linear amplitude, 1 = full scale.
struct BusMeter {
    float peak = 0.0f; // largest sample, held and falling off slowly
    float rms = 0.0f;  // loudness: root mean square over about the last 0.3 s
};

struct AudioConfig {
    bool device = true;      // false: offline, no SDL device; call render() yourself (tests, tools)
    int sampleRate = 48000;  // offline mode only; with a device its own rate is used
    int maxRealVoices = 32;  // voices mixed at once
    int maxVoices = 256;     // real + virtual
    float occlusionRateHz = 10.0f; // occlusion raycasts per voice per second (round robin)
};

class Audio {
public:
    static constexpr int kMaxVoices = 32; // default AudioConfig::maxRealVoices

    Audio();
    explicit Audio(const AudioConfig& config);
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool available() const { return m_available; }
    int sampleRate() const { return m_mixer ? m_mixer->sampleRate() : 0; }

    // Load a WAV or Ogg Vorbis file from the assets folder ("sounds/spark.wav",
    // "music/night.ogg"). nullptr on failure.
    SoundRef load(const std::string& assetPath);
    // Like load(), but each path is read once and kept (failures too).
    SoundRef loadCached(const std::string& assetPath);
    // Load from an absolute path or one relative to the working directory.
    static SoundRef loadFile(const std::string& fullPath);
    // Wrap raw PCM data (for generated sounds).
    static SoundRef fromPcm(const SDL_AudioSpec& spec, std::vector<u8> data);

    // One-shot, 2D, on the SFX bus. volume 0..1 (can go above 1), pitch 1 = normal.
    // Returns an id for stop() / playing(), or kNoVoice if nothing was played. Ids are
    // never reused.
    VoiceId play(const SoundRef& sound, float volume = 1.0f, float pitch = 1.0f);
    // 2D with full control (params.spatial is ignored: no position).
    VoiceId play(const SoundRef& sound, const PlayParams& params);
    VoiceId play(const SoundGroup& group, const PlayParams& params = {});
    // 3D voice at a world position.
    VoiceId play3D(const SoundRef& sound, const vec3& position, const PlayParams& params = {});
    VoiceId play3D(const SoundGroup& group, const vec3& position, const PlayParams& params = {});

    // Stop one voice (e.g. a voice line when dialogue is skipped). Unknown or
    // finished ids are ignored. fadeOutSeconds > 0 fades it first.
    void stop(VoiceId voice, float fadeOutSeconds = 0.0f);
    bool playing(VoiceId voice) const;
    // Every voice except the music and ambience channels.
    void stopAllSounds();

    void setVoicePosition(VoiceId voice, const vec3& position);
    void setVoiceVolume(VoiceId voice, float volume);
    void setVoicePitch(VoiceId voice, float pitch);
    // Replace a voice's parameters (volume, pitch, bus, loop, 3D settings); the random
    // variation it started with is kept. Cooldown and maxInstances are ignored.
    void setVoiceParams(VoiceId voice, const PlayParams& params);
    VoiceInfo voiceInfo(VoiceId voice) const;
    bool isVirtual(VoiceId voice) const { return voiceInfo(voice).isVirtual; }

    // One looping music track (Music bus). Starting a new track replaces the current one.
    void playMusic(const SoundRef& sound, float volume = 1.0f, float fadeInSeconds = 0.0f);
    void stopMusic(float fadeOutSeconds = 0.0f);
    // Fade the music volume to a new level (e.g. duck it under a sound effect).
    void fadeMusicTo(float volume, float seconds);
    bool musicPlaying() const { return m_music.voice != kNoVoice; }
    // The track on the music channel (also while it fades out), or nullptr.
    const Sound* currentMusic() const { return m_music.sound.get(); }
    // Fade the current track out over fadeOutSeconds, wait gapSeconds, then start
    // `next` fading in to `volume`. With nothing playing, `next` fades in after the
    // gap. A newer crossfadeMusic / playMusic / stopMusic call replaces a pending
    // one. A null `next` just fades the music out.
    void crossfadeMusic(const SoundRef& next, float volume = 1.0f, float fadeOutSeconds = 1.0f,
                        float fadeInSeconds = 1.0f, float gapSeconds = 0.0f);

    // A second looping channel (wind, rain, room tone) on the Ambience bus.
    void playAmbience(const SoundRef& sound, float volume = 1.0f, float fadeInSeconds = 0.0f);
    void stopAmbience(float fadeOutSeconds = 0.0f);
    void fadeAmbienceTo(float volume, float seconds);
    bool ambiencePlaying() const { return m_ambience.voice != kNoVoice; }

    // --- Buses ---
    // Volume of a bus (linear, 0..), optionally faded over `fadeSeconds`.
    void setBusVolume(Bus bus, float volume, float fadeSeconds = 0.0f);
    float busVolume(Bus bus) const { return m_buses[idx(bus)].volume; } // current (mid-fade too)
    void setBusMuted(Bus bus, bool muted);
    bool busMuted(Bus bus) const { return m_buses[idx(bus)].muted; }
    // What the bus put out as of the last update() (after its volume; Master = the final
    // output). Zero without a device that is playing.
    BusMeter busMeter(Bus bus) const { return bus == Bus::Count ? BusMeter{} : m_busMeters[idx(bus)]; }
    // The Master bus.
    void setMasterVolume(float volume) { setBusVolume(Bus::Master, volume); }
    float masterVolume() const { return busVolume(Bus::Master); }

    // --- Listener and environment (updateAudio() sets these for the active scene) ---
    // Ears at `position`, looking down the rotation's -Z with +X to the right. Its
    // velocity (for doppler) comes from how far it moved between updates.
    void setListener(const vec3& position, const quat& rotation);
    const vec3& listenerPosition() const { return m_listenerPos; }
    const quat& listenerRotation() const { return m_listenerRot; }
    // Reverb the listener should hear; glides there over about half a second.
    void setReverbTarget(const ReverbParams& params) { m_reverbTarget = params; }

    // Occlusion raycasts for voices with PlayParams::occlusion, round robin at
    // AudioConfig::occlusionRateHz per voice. blocked(from, to, owner) returns true
    // when something solid is between the listener and the voice (owner: the entity id
    // given to claimVoice, or ~0u). updateAudio() calls this with physics raycasts.
    template <typename Fn> void updateOcclusion(float dt, Fn&& blocked) {
        using F = std::remove_reference_t<Fn>;
        occlusionPass(dt, [](void* ctx, const vec3& a, const vec3& b, u32 owner) {
            return static_cast<bool>((*static_cast<F*>(ctx))(a, b, owner));
        }, const_cast<void*>(static_cast<const void*>(&blocked)));
    }

    // Called by the Application once per frame: runs fades and crossfades, places the
    // 3D voices, picks the real ones and frees finished voices.
    void update(float dt);
    int activeVoices() const { return static_cast<int>(m_voices.size()); }
    AudioStats stats() const;

    // Offline mode (AudioConfig::device = false): mix `frames` frames of interleaved
    // stereo float into out. With a device the audio callback does this.
    void render(float* out, int frames);

    // Seed of the random pitch / volume variation and group picks.
    void setRandomSeed(u32 seed) { m_rng = seed ? seed : 1u; }

    // --- Voice ownership (used by updateAudio for AudioSource components) ---
    // Mark a voice as belonging to `owner` (e.g. a World) and entity `key` this round.
    void claimVoice(VoiceId voice, const void* owner, u32 key);
    // Owner key of a claimed voice, or ~0u.
    u32 voiceOwnerKey(VoiceId voice, const void* owner) const;
    // Stop claimed voices that nobody claimed since the last call (their entity or
    // component is gone, or the scene changed), then start a new round.
    void releaseUnclaimedVoices();

private:
    struct Voice {
        VoiceId id = kNoVoice;
        SoundRef sound;
        const void* key = nullptr; // sound or group identity for cooldown / maxInstances
        PlayParams params;
        bool spatial = false;
        float volumeMul = 1.0f, pitchMul = 1.0f; // random variation
        float fade = 1.0f, fadeTarget = 1.0f, fadeRate = 0.0f;
        bool stopAfterFade = false;
        vec3 position{0.0f}, lastPosition{0.0f}, velocity{0.0f};
        bool moved = false;      // position set since the last update
        bool hasLastPosition = false;
        float sinceMove = 0.0f;  // seconds since the position last changed
        float occlusion = 0.0f, occlusionTarget = 0.0f;
        bool occlusionTested = false;
        int slot = -1;           // mixer slot when real
        double frame = 0.0;      // read position in source frames (kept while virtual)
        bool finished = false;
        u64 order = 0;           // start order
        // Computed by update().
        float audibility = 0.0f;
        MixerVoiceParams mix;
        float gain = 0.0f, doppler = 1.0f, distance = 0.0f;
        // Ownership (AudioSource).
        const void* owner = nullptr;
        u32 ownerKey = ~0u;
        u64 claimRound = 0;
    };
    struct BusState {
        float volume = 1.0f, target = 1.0f, fadeRate = 0.0f;
        bool muted = false;
    };
    // A looping voice with a volume fade (music and ambience).
    struct LoopChannel {
        VoiceId voice = kNoVoice;
        SoundRef sound;
        float volume = 1.0f, target = 1.0f, fadeRate = 0.0f;
        bool stopAfterFade = false;
    };
    // Crossfade waiting for the old track to fade out and the gap to pass.
    struct PendingMusic {
        SoundRef next;
        float volume = 1.0f;
        float fadeIn = 0.0f;
        float gapLeft = 0.0f;
    };
    using OcclusionFn = bool (*)(void*, const vec3&, const vec3&, u32);

    static size_t idx(Bus b) { return static_cast<size_t>(b); }
    void init(const AudioConfig& config);
    static void SDLCALL streamCallback(void* userdata, SDL_AudioStream* stream, int additional, int total);
    VoiceId start(const SoundRef& sound, const void* key, const PlayParams& params, const vec3* position);
    const SoundRef* pick(const SoundGroup& group, const void*& key);
    Voice* find(VoiceId id);
    const Voice* find(VoiceId id) const;
    float random01();
    void startLoop(LoopChannel& ch, Bus bus, const SoundRef& sound, float volume, float fadeInSeconds);
    void fadeLoopTo(LoopChannel& ch, float volume, float seconds);
    void stopLoop(LoopChannel& ch, float fadeOutSeconds);
    void updateLoop(LoopChannel& ch, float dt);
    void destroyLoop(LoopChannel& ch);
    void spatialize(Voice& v, float dt);
    void occlusionPass(float dt, OcclusionFn fn, void* ctx);
    float voiceTime(const Voice& v) const;
    void releaseSlot(int slot); // with m_mutex held

    bool m_available = false;
    AudioConfig m_config;
    SDL_AudioDeviceID m_device = 0;
    bool m_ownsSubsystem = false; // SDL_InitSubSystem succeeded, to be paired in the destructor
    SDL_AudioSpec m_deviceSpec{};
    SDL_AudioStream* m_stream = nullptr;
    std::unique_ptr<Mixer> m_mixer;
    std::mutex m_mutex;                // guards m_mixer (and m_slotSounds) against the callback
    std::vector<SoundRef> m_slotSounds; // keeps each slot's data alive until the mixer lets go
    std::vector<float> m_callbackBuffer;

    std::vector<Voice> m_voices;
    VoiceId m_nextVoice = 1;
    u64 m_order = 0;
    LoopChannel m_music;
    LoopChannel m_ambience;
    PendingMusic m_pendingMusic; // valid while m_pendingMusic.next is set
    BusState m_buses[kBusCount];

    vec3 m_listenerPos{0.0f}, m_listenerLastPos{0.0f}, m_listenerVel{0.0f};
    quat m_listenerRot{1.0f, 0.0f, 0.0f, 0.0f};
    bool m_listenerMoved = false, m_listenerHasLast = false;
    float m_listenerSinceMove = 0.0f;
    ReverbParams m_reverbTarget{};
    ReverbParams m_reverb{};

    std::unordered_map<std::string, SoundRef> m_cache;
    std::unordered_map<const void*, double> m_lastStart; // cooldowns
    std::unordered_map<const void*, size_t> m_lastPick;  // group variant last played
    double m_time = 0.0;
    u32 m_rng = 0x9e3779b9u;
    size_t m_occlusionCursor = 0;
    float m_occlusionBudget = 0.0f;
    u64 m_claimRound = 1;
    float m_peak = 0.0f;
    float m_limiterGain = 1.0f;
    BusMeter m_busMeters[kBusCount];
};

} // namespace sd
