#include "audio/Audio.h"
#include "audio/OggVorbis.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace sd {

namespace {
constexpr float kAudible = 1e-4f;       // below this (-80 dB) a voice goes virtual
constexpr int kTopPriority = 256;       // music and ambience: above any user priority
constexpr float kMaxTrackedSpeed = 200.0f; // m/s: faster "movement" is a teleport

// One sample of any SDL PCM format as float.
float decodeSample(const u8* p, SDL_AudioFormat format) {
    const int bits = SDL_AUDIO_BITSIZE(format);
    const bool big = SDL_AUDIO_ISBIGENDIAN(format);
    u8 b[4] = {0, 0, 0, 0};
    const int bytes = bits / 8;
    for (int i = 0; i < bytes && i < 4; ++i) b[i] = p[big ? bytes - 1 - i : i]; // to little endian
    if (SDL_AUDIO_ISFLOAT(format)) {
        u32 u = static_cast<u32>(b[0]) | static_cast<u32>(b[1]) << 8 | static_cast<u32>(b[2]) << 16 |
                static_cast<u32>(b[3]) << 24;
        float f;
        std::memcpy(&f, &u, sizeof(f));
        return std::isfinite(f) ? f : 0.0f;
    }
    switch (bits) {
    case 8: return SDL_AUDIO_ISSIGNED(format) ? static_cast<float>(static_cast<int8_t>(b[0])) / 128.0f
                                             : (static_cast<float>(b[0]) - 128.0f) / 128.0f;
    case 16: return static_cast<float>(static_cast<int16_t>(static_cast<u16>(b[0] | b[1] << 8))) / 32768.0f;
    case 32: {
        const u32 u = static_cast<u32>(b[0]) | static_cast<u32>(b[1]) << 8 | static_cast<u32>(b[2]) << 16 |
                      static_cast<u32>(b[3]) << 24;
        return static_cast<float>(static_cast<double>(static_cast<i32>(u)) / 2147483648.0);
    }
    default: return 0.0f;
    }
}

float smoothing(float dt, float seconds) { return dt <= 0.0f ? 0.0f : 1.0f - std::exp(-dt / seconds); }
} // namespace

// --- Sound ------------------------------------------------------------------------

Sound::Sound(const SDL_AudioSpec& spec, std::vector<u8> data) : m_spec(spec), m_data(std::move(data)) {
    const int bytes = SDL_AUDIO_BYTESIZE(spec.format);
    if (spec.channels <= 0 || spec.freq <= 0 || bytes <= 0 || m_data.empty()) return;
    const size_t frameBytes = static_cast<size_t>(bytes) * static_cast<size_t>(spec.channels);
    const size_t frameCount = m_data.size() / frameBytes;
    m_channels = spec.channels >= 2 ? 2 : 1; // more channels: front left and right are kept
    m_samples.resize(frameCount * static_cast<size_t>(m_channels));
    for (size_t f = 0; f < frameCount; ++f) {
        const u8* frame = m_data.data() + f * frameBytes;
        for (int c = 0; c < m_channels; ++c)
            m_samples[f * static_cast<size_t>(m_channels) + static_cast<size_t>(c)] =
                decodeSample(frame + static_cast<size_t>(c * bytes), spec.format);
    }
}

float Sound::durationSeconds() const {
    int frameBytes = SDL_AUDIO_FRAMESIZE(m_spec);
    if (frameBytes <= 0 || m_spec.freq <= 0) return 0.0f;
    return static_cast<float>(m_data.size() / frameBytes) / static_cast<float>(m_spec.freq);
}

// --- Setup ------------------------------------------------------------------------

Audio::Audio() { init(AudioConfig{}); }
Audio::Audio(const AudioConfig& config) { init(config); }

void Audio::init(const AudioConfig& config) {
    m_config = config;
    m_config.maxRealVoices = std::clamp(m_config.maxRealVoices, 1, 256);
    m_config.maxVoices = std::max(m_config.maxVoices, m_config.maxRealVoices);
    m_voices.reserve(static_cast<size_t>(m_config.maxVoices) + 4);
    const int slots = m_config.maxRealVoices + 16; // spares for voices still fading out
    m_slotSounds.resize(static_cast<size_t>(slots));

    if (!m_config.device) {
        m_mixer = std::make_unique<Mixer>(m_config.sampleRate, slots);
        m_available = true;
        return;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { // counted: ~Audio gives back only this one
        SD_WARN("Audio disabled: SDL audio init failed: {}", SDL_GetError());
        return;
    }
    m_ownsSubsystem = true;
    m_device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!m_device) {
        SD_WARN("Audio disabled: no playback device: {}", SDL_GetError());
        return;
    }
    SDL_GetAudioDeviceFormat(m_device, &m_deviceSpec, nullptr);
    const int rate = m_deviceSpec.freq > 0 ? m_deviceSpec.freq : 48000;
    m_mixer = std::make_unique<Mixer>(rate, slots);
    m_callbackBuffer.resize(static_cast<size_t>(Mixer::kBlock) * 2);

    // One stereo float stream carries the whole mix; SDL converts it to the device format.
    const SDL_AudioSpec mixSpec{SDL_AUDIO_F32, 2, rate};
    m_stream = SDL_CreateAudioStream(&mixSpec, &m_deviceSpec);
    if (!m_stream || !SDL_SetAudioStreamGetCallback(m_stream, &Audio::streamCallback, this) ||
        !SDL_BindAudioStream(m_device, m_stream)) {
        SD_WARN("Audio disabled: cannot create the output stream: {}", SDL_GetError());
        if (m_stream) SDL_DestroyAudioStream(m_stream);
        m_stream = nullptr;
        SDL_CloseAudioDevice(m_device);
        m_device = 0;
        return;
    }
    m_available = true;
    SD_INFO("Audio: {} ({} Hz, {} ch, driver {}), software mixer with {} voices", SDL_GetAudioDeviceName(m_device),
            m_deviceSpec.freq, m_deviceSpec.channels, SDL_GetCurrentAudioDriver(), m_config.maxRealVoices);
}

Audio::~Audio() {
    // Destroying the stream unbinds it and waits out a running callback; only then
    // may the sounds it reads go.
    if (m_stream) SDL_DestroyAudioStream(m_stream);
    m_stream = nullptr;
    m_pendingMusic = PendingMusic{};
    m_voices.clear();
    m_slotSounds.clear();
    m_mixer.reset();
    if (m_device) SDL_CloseAudioDevice(m_device);
    if (m_ownsSubsystem) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void SDLCALL Audio::streamCallback(void* userdata, SDL_AudioStream* stream, int additional, int /*total*/) {
    // Runs on the audio thread: no allocation, the lock is held for one block at a time.
    auto* self = static_cast<Audio*>(userdata);
    int frames = (additional + 7) / 8; // stereo float frames
    float* buffer = self->m_callbackBuffer.data();
    while (frames > 0) {
        const int n = std::min(frames, Mixer::kBlock);
        {
            std::lock_guard<std::mutex> lock(self->m_mutex);
            self->m_mixer->render(buffer, n);
        }
        SDL_PutAudioStreamData(stream, buffer, n * 8);
        frames -= n;
    }
}

void Audio::render(float* out, int frames) {
    if (!m_mixer || m_stream) { // with a device the callback owns the output
        std::fill(out, out + 2 * std::max(frames, 0), 0.0f);
        return;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_mixer->render(out, frames);
}

// --- Loading -----------------------------------------------------------------------

SoundRef Audio::fromPcm(const SDL_AudioSpec& spec, std::vector<u8> data) {
    return std::make_shared<Sound>(spec, std::move(data));
}

// WAV (any PCM format SDL reads) or Ogg Vorbis, told apart by their first bytes.
SoundRef Audio::loadFile(const std::string& fullPath) {
    size_t fileSize = 0;
    void* file = SDL_LoadFile(fullPath.c_str(), &fileSize);
    if (!file) {
        SD_WARN("Could not load sound '{}': {}", fullPath, SDL_GetError());
        return nullptr;
    }
    SDL_AudioSpec spec{};
    std::vector<u8> data;
    if (looksLikeOgg(file, fileSize)) {
        std::string error;
        const bool ok = decodeOggVorbis(file, fileSize, spec, data, error);
        SDL_free(file);
        if (!ok) {
            SD_WARN("Could not load sound '{}': {}", fullPath, error);
            return nullptr;
        }
        return fromPcm(spec, std::move(data));
    }
    Uint8* buf = nullptr;
    Uint32 len = 0;
    const bool ok = SDL_LoadWAV_IO(SDL_IOFromConstMem(file, fileSize), true, &spec, &buf, &len);
    SDL_free(file);
    if (!ok) {
        SD_WARN("Could not load sound '{}': {}", fullPath, SDL_GetError());
        return nullptr;
    }
    data.assign(buf, buf + len);
    SDL_free(buf);
    return fromPcm(spec, std::move(data));
}

SoundRef Audio::load(const std::string& assetPath) { return loadFile(assets::path(assetPath)); }

SoundRef Audio::loadCached(const std::string& assetPath) {
    auto it = m_cache.find(assetPath);
    if (it == m_cache.end()) it = m_cache.emplace(assetPath, load(assetPath)).first;
    return it->second;
}

// --- Voices --------------------------------------------------------------------------

float Audio::random01() {
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return static_cast<float>(m_rng >> 8) / 16777216.0f;
}

Audio::Voice* Audio::find(VoiceId id) {
    if (id == kNoVoice) return nullptr;
    for (Voice& v : m_voices)
        if (v.id == id) return &v;
    return nullptr;
}

const Audio::Voice* Audio::find(VoiceId id) const { return const_cast<Audio*>(this)->find(id); }

VoiceId Audio::play(const SoundRef& sound, float volume, float pitch) {
    PlayParams p;
    p.volume = volume;
    p.pitch = pitch;
    return start(sound, sound.get(), p, nullptr);
}

VoiceId Audio::play(const SoundRef& sound, const PlayParams& params) { return start(sound, sound.get(), params, nullptr); }

VoiceId Audio::play3D(const SoundRef& sound, const vec3& position, const PlayParams& params) {
    return start(sound, sound.get(), params, &position);
}

const SoundRef* Audio::pick(const SoundGroup& group, const void*& key) {
    size_t valid[64];
    size_t n = 0;
    for (size_t i = 0; i < group.variants.size() && n < 64; ++i)
        if (group.variants[i] && group.variants[i]->frames() > 0) valid[n++] = i;
    if (n == 0) return nullptr;
    key = group.variants[valid[0]].get(); // the group's identity for cooldowns and instance limits
    size_t choice = valid[static_cast<size_t>(random01() * static_cast<float>(n)) % n];
    auto last = m_lastPick.find(key);
    if (n > 1 && last != m_lastPick.end() && last->second == choice) {
        // Never the same variant twice in a row: take one of the others.
        size_t at = 0;
        while (valid[at] != choice) ++at;
        const size_t offset = 1 + static_cast<size_t>(random01() * static_cast<float>(n - 1)) % (n - 1);
        choice = valid[(at + offset) % n];
    }
    m_lastPick[key] = choice;
    return &group.variants[choice];
}

VoiceId Audio::play(const SoundGroup& group, const PlayParams& params) {
    if (!m_available) return kNoVoice;
    const void* key = nullptr;
    const SoundRef* s = pick(group, key);
    return s ? start(*s, key, params, nullptr) : kNoVoice;
}

VoiceId Audio::play3D(const SoundGroup& group, const vec3& position, const PlayParams& params) {
    if (!m_available) return kNoVoice;
    const void* key = nullptr;
    const SoundRef* s = pick(group, key);
    return s ? start(*s, key, params, &position) : kNoVoice;
}

VoiceId Audio::start(const SoundRef& sound, const void* key, const PlayParams& params, const vec3* position) {
    if (!m_available || !sound || sound->frames() <= 0) return kNoVoice;
    if (!key) key = sound.get();

    if (params.cooldown > 0.0f) {
        auto it = m_lastStart.find(key);
        if (it != m_lastStart.end() && m_time - it->second < static_cast<double>(params.cooldown)) return kNoVoice;
    }
    auto removeVoice = [this](size_t i) {
        if (m_voices[i].slot >= 0) {
            std::lock_guard<std::mutex> lock(m_mutex);
            releaseSlot(m_voices[i].slot);
        }
        m_voices.erase(m_voices.begin() + static_cast<std::ptrdiff_t>(i));
    };
    if (params.maxInstances > 0) {
        for (;;) {
            int count = 0;
            size_t oldest = m_voices.size();
            for (size_t i = 0; i < m_voices.size(); ++i) {
                if (m_voices[i].key != key || m_voices[i].stopAfterFade) continue;
                ++count;
                if (oldest == m_voices.size() || m_voices[i].order < m_voices[oldest].order) oldest = i;
            }
            if (count < params.maxInstances) break;
            removeVoice(oldest);
        }
    }
    if (static_cast<int>(m_voices.size()) >= m_config.maxVoices) {
        // Cut the least important voice: lowest priority, then oldest.
        size_t victim = m_voices.size();
        for (size_t i = 0; i < m_voices.size(); ++i) {
            const Voice& v = m_voices[i];
            if (victim == m_voices.size() || v.params.priority < m_voices[victim].params.priority ||
                (v.params.priority == m_voices[victim].params.priority && v.order < m_voices[victim].order))
                victim = i;
        }
        if (victim == m_voices.size() || m_voices[victim].params.priority > params.priority) return kNoVoice;
        removeVoice(victim);
    }

    Voice v;
    v.id = m_nextVoice++;
    v.sound = sound;
    v.key = key;
    v.params = params;
    v.params.priority = std::clamp(params.priority, 0, 255); // above 255: music and ambience only
    v.spatial = position && params.spatial;
    if (params.volumeVariation > 0.0f) v.volumeMul = std::max(0.0f, 1.0f + params.volumeVariation * (2.0f * random01() - 1.0f));
    if (params.pitchVariation > 0.0f) v.pitchMul = std::max(0.05f, 1.0f + params.pitchVariation * (2.0f * random01() - 1.0f));
    if (params.fadeIn > 0.0f) {
        v.fade = 0.0f;
        v.fadeRate = 1.0f / params.fadeIn;
    }
    if (position) {
        v.position = v.lastPosition = *position;
        v.hasLastPosition = true;
    }
    v.order = ++m_order;
    m_lastStart[key] = m_time;
    spatialize(v, 0.0f);

    // Straight to a real slot when it is audible and one is free, so it starts this
    // frame; otherwise it begins virtual and update() decides.
    int real = 0;
    for (const Voice& o : m_voices) real += o.slot >= 0 ? 1 : 0;
    if (v.audibility > kAudible && real < m_config.maxRealVoices) {
        std::lock_guard<std::mutex> lock(m_mutex);
        const int slot = m_mixer->findFreeSlot();
        if (slot >= 0) {
            m_slotSounds[static_cast<size_t>(slot)] = sound;
            m_mixer->start(slot, sound->samples().data(), sound->frames(), sound->channels(), 0.0, v.mix);
            v.slot = slot;
        }
    }
    const VoiceId id = v.id;
    m_voices.push_back(std::move(v));
    return id;
}

void Audio::stop(VoiceId voice, float fadeOutSeconds) {
    for (size_t i = 0; i < m_voices.size(); ++i) {
        Voice& v = m_voices[i];
        if (v.id != voice) continue;
        if (fadeOutSeconds > 0.0f) {
            v.fadeTarget = 0.0f;
            v.fadeRate = std::max(v.fade, 1e-3f) / fadeOutSeconds;
            v.stopAfterFade = true;
            return;
        }
        if (v.slot >= 0) {
            std::lock_guard<std::mutex> lock(m_mutex);
            releaseSlot(v.slot);
        }
        m_voices.erase(m_voices.begin() + static_cast<std::ptrdiff_t>(i));
        return;
    }
}

void Audio::releaseSlot(int slot) {
    // Caller holds m_mutex. A silent slot is freed at once: its sound can go now.
    m_mixer->release(slot);
    if (!m_mixer->slotBusy(slot)) m_slotSounds[static_cast<size_t>(slot)].reset();
}

bool Audio::playing(VoiceId voice) const { return find(voice) != nullptr; }

void Audio::stopAllSounds() {
    std::vector<VoiceId> ids;
    for (const Voice& v : m_voices)
        if (v.id != m_music.voice && v.id != m_ambience.voice) ids.push_back(v.id);
    for (VoiceId id : ids) stop(id);
}

void Audio::setVoicePosition(VoiceId voice, const vec3& position) {
    if (Voice* v = find(voice)) {
        if (v->hasLastPosition && position == v->position) return; // unchanged: not a movement
        v->position = position;
        v->moved = true;
        if (!v->hasLastPosition) {
            v->lastPosition = position;
            v->hasLastPosition = true;
        }
    }
}

void Audio::setVoiceVolume(VoiceId voice, float volume) {
    if (Voice* v = find(voice)) v->params.volume = std::max(0.0f, volume);
}

void Audio::setVoicePitch(VoiceId voice, float pitch) {
    if (Voice* v = find(voice)) v->params.pitch = std::max(0.01f, pitch);
}

void Audio::setVoiceParams(VoiceId voice, const PlayParams& params) {
    Voice* v = find(voice);
    if (!v) return;
    const bool hadPosition = v->hasLastPosition;
    const int priority = v->params.priority > 255 ? v->params.priority : std::clamp(params.priority, 0, 255);
    v->params = params;
    v->params.priority = priority;
    v->spatial = params.spatial && hadPosition;
}

float Audio::voiceTime(const Voice& v) const {
    const int rate = v.sound ? v.sound->sampleRate() : 0;
    return rate > 0 ? static_cast<float>(v.frame / rate) : 0.0f;
}

VoiceInfo Audio::voiceInfo(VoiceId voice) const {
    VoiceInfo info;
    const Voice* v = find(voice);
    if (!v) return info;
    info.valid = true;
    info.isVirtual = v->slot < 0;
    info.bus = v->params.bus;
    info.priority = v->params.priority;
    info.time = voiceTime(*v);
    info.gain = v->gain;
    info.gainLeft = v->mix.gainLeft;
    info.gainRight = v->mix.gainRight;
    info.pitchRatio = v->params.pitch * v->pitchMul * v->doppler;
    info.doppler = v->doppler;
    info.lowPassHz = v->mix.lowPassHz;
    info.occlusion = v->occlusion;
    info.distance = v->distance;
    info.position = v->position;
    info.sound = v->sound.get();
    return info;
}

// --- Ownership -----------------------------------------------------------------------

void Audio::claimVoice(VoiceId voice, const void* owner, u32 key) {
    if (Voice* v = find(voice)) {
        v->owner = owner;
        v->ownerKey = key;
        v->claimRound = m_claimRound;
    }
}

u32 Audio::voiceOwnerKey(VoiceId voice, const void* owner) const {
    const Voice* v = find(voice);
    return v && v->owner == owner ? v->ownerKey : ~0u;
}

void Audio::releaseUnclaimedVoices() {
    std::vector<VoiceId> gone;
    for (const Voice& v : m_voices)
        if (v.owner && v.claimRound != m_claimRound) gone.push_back(v.id);
    for (VoiceId id : gone) stop(id);
    ++m_claimRound;
}

// --- Music and ambience ---------------------------------------------------------------

void Audio::startLoop(LoopChannel& ch, Bus bus, const SoundRef& sound, float volume, float fadeInSeconds) {
    if (!m_available || !sound || sound->frames() <= 0) return;
    destroyLoop(ch);
    volume = std::max(0.0f, volume);
    if (fadeInSeconds > 0.0f) {
        ch.volume = 0.0f;
        ch.target = volume;
        ch.fadeRate = volume / fadeInSeconds;
    } else {
        ch.volume = ch.target = volume;
        ch.fadeRate = 0.0f;
    }
    ch.stopAfterFade = false;
    PlayParams p;
    p.volume = ch.volume;
    p.bus = bus;
    p.loop = true;
    p.priority = 255;
    p.spatial = false;
    p.reverbSend = 0.0f;
    ch.voice = start(sound, nullptr, p, nullptr);
    ch.sound = ch.voice != kNoVoice ? sound : nullptr;
    if (Voice* v = find(ch.voice)) v->params.priority = kTopPriority; // never cut or virtualised for a user voice
}

void Audio::fadeLoopTo(LoopChannel& ch, float volume, float seconds) {
    if (ch.voice == kNoVoice) return;
    ch.target = std::max(0.0f, volume);
    if (seconds <= 0.0f) {
        ch.volume = ch.target;
        ch.fadeRate = 0.0f;
        setVoiceVolume(ch.voice, ch.volume);
    } else {
        ch.fadeRate = std::abs(ch.target - ch.volume) / seconds;
    }
}

void Audio::stopLoop(LoopChannel& ch, float fadeOutSeconds) {
    if (ch.voice == kNoVoice) return;
    if (fadeOutSeconds <= 0.0f) {
        destroyLoop(ch);
        return;
    }
    fadeLoopTo(ch, 0.0f, fadeOutSeconds);
    ch.stopAfterFade = true;
}

void Audio::updateLoop(LoopChannel& ch, float dt) {
    if (ch.voice == kNoVoice) return;
    if (!find(ch.voice)) { // stopped from outside
        ch = LoopChannel{};
        return;
    }
    if (ch.fadeRate > 0.0f) {
        const float step = ch.fadeRate * dt;
        if (std::abs(ch.target - ch.volume) <= step) {
            ch.volume = ch.target;
            ch.fadeRate = 0.0f;
        } else {
            ch.volume += ch.target > ch.volume ? step : -step;
        }
        setVoiceVolume(ch.voice, ch.volume);
    }
    // Also covers a fade-out requested when the volume was already at 0.
    if (ch.fadeRate == 0.0f && ch.stopAfterFade) destroyLoop(ch);
}

void Audio::destroyLoop(LoopChannel& ch) {
    if (ch.voice != kNoVoice) stop(ch.voice);
    ch = LoopChannel{};
}

void Audio::playMusic(const SoundRef& sound, float volume, float fadeInSeconds) {
    m_pendingMusic = PendingMusic{};
    startLoop(m_music, Bus::Music, sound, volume, fadeInSeconds);
}

void Audio::fadeMusicTo(float volume, float seconds) { fadeLoopTo(m_music, volume, seconds); }

void Audio::stopMusic(float fadeOutSeconds) {
    m_pendingMusic = PendingMusic{};
    stopLoop(m_music, fadeOutSeconds);
}

void Audio::crossfadeMusic(const SoundRef& next, float volume, float fadeOutSeconds, float fadeInSeconds,
                           float gapSeconds) {
    if (!m_available) return;
    if (!next || next->frames() <= 0) {
        stopMusic(fadeOutSeconds);
        return;
    }
    m_pendingMusic = PendingMusic{next, std::max(0.0f, volume), std::max(0.0f, fadeInSeconds), std::max(0.0f, gapSeconds)};
    stopLoop(m_music, fadeOutSeconds); // no-op when nothing plays; stops at once for fadeOut <= 0
    if (m_music.voice == kNoVoice && m_pendingMusic.gapLeft <= 0.0f) {
        PendingMusic p = std::move(m_pendingMusic);
        m_pendingMusic = PendingMusic{};
        startLoop(m_music, Bus::Music, p.next, p.volume, p.fadeIn);
    }
}

void Audio::playAmbience(const SoundRef& sound, float volume, float fadeInSeconds) {
    startLoop(m_ambience, Bus::Ambience, sound, volume, fadeInSeconds);
}

void Audio::stopAmbience(float fadeOutSeconds) { stopLoop(m_ambience, fadeOutSeconds); }

void Audio::fadeAmbienceTo(float volume, float seconds) { fadeLoopTo(m_ambience, volume, seconds); }

// --- Buses and listener ------------------------------------------------------------------

void Audio::setBusVolume(Bus bus, float volume, float fadeSeconds) {
    if (bus == Bus::Count) return;
    BusState& b = m_buses[idx(bus)];
    b.target = std::max(0.0f, volume);
    if (fadeSeconds <= 0.0f) {
        b.volume = b.target;
        b.fadeRate = 0.0f;
    } else {
        b.fadeRate = std::abs(b.target - b.volume) / fadeSeconds;
    }
}

void Audio::setBusMuted(Bus bus, bool muted) {
    if (bus != Bus::Count) m_buses[idx(bus)].muted = muted;
}

void Audio::setListener(const vec3& position, const quat& rotation) {
    m_listenerRot = glm::normalize(rotation);
    if (m_listenerHasLast && position == m_listenerPos) return;
    m_listenerPos = position;
    m_listenerMoved = true;
}

AudioStats Audio::stats() const {
    AudioStats s;
    s.voices = static_cast<int>(m_voices.size());
    for (const Voice& v : m_voices) s.realVoices += v.slot >= 0 ? 1 : 0;
    s.virtualVoices = s.voices - s.realVoices;
    s.peak = m_peak;
    s.limiterGain = m_limiterGain;
    s.reverb = m_reverb;
    return s;
}

// --- Per-frame work -------------------------------------------------------------------------

namespace {
// Velocity from positions that may be updated less often than every frame (fixed
// steps): the movement since the last change over the time it took.
void trackVelocity(vec3& velocity, vec3& last, const vec3& now, bool moved, float& sinceMove, float dt) {
    sinceMove += dt;
    if (moved && sinceMove > 0.25f) { // not updated for a while: a jump, not a speed
        velocity = vec3(0.0f);
        last = now;
        sinceMove = 0.0f;
    } else if (moved && sinceMove > 0.0f) {
        vec3 v = (now - last) / sinceMove;
        if (glm::length(v) > kMaxTrackedSpeed) v = vec3(0.0f); // teleport
        velocity += (v - velocity) * smoothing(sinceMove, 0.06f);
        last = now;
        sinceMove = 0.0f;
    } else if (sinceMove > 0.1f) {
        velocity += (vec3(0.0f) - velocity) * smoothing(dt, 0.06f); // stopped moving
    }
}
} // namespace

void Audio::spatialize(Voice& v, float dt) {
    (void)dt;
    const Bus bus = v.params.bus == Bus::Count ? Bus::Sfx : v.params.bus;
    const BusState& master = m_buses[0];
    const BusState& own = m_buses[idx(bus)];
    float busGain = master.muted ? 0.0f : master.volume;
    if (bus != Bus::Master) busGain *= own.muted ? 0.0f : own.volume;

    const float volume = std::max(0.0f, v.params.volume) * v.volumeMul * v.fade;
    const float outRate = static_cast<float>(m_mixer->sampleRate());
    const float baseRate = static_cast<float>(v.sound->sampleRate()) / outRate * std::max(0.01f, v.params.pitch) * v.pitchMul;
    MixerVoiceParams& m = v.mix;
    m.bus = bus;
    m.loop = v.params.loop;
    m.spatial = v.spatial;
    if (!v.spatial) {
        m.gainLeft = m.gainRight = volume;
        m.rate = baseRate;
        m.lowPassHz = 22000.0f;
        m.reverbSend = 0.0f;
        v.gain = volume;
        v.doppler = 1.0f;
        v.distance = 0.0f;
        v.audibility = volume * busGain;
        return;
    }

    const vec3 rel = v.position - m_listenerPos;
    const float dist = glm::length(rel);
    float att = dsp::distanceGain(v.params.rolloff, dist, v.params.minDistance, v.params.maxDistance);
    // Direction in listener space: +X right, -Z ahead.
    const vec3 local = glm::conjugate(m_listenerRot) * rel;
    float pan = dist > 1e-4f ? local.x / dist : 0.0f;
    pan *= 1.0f - math::saturate(v.params.spread);
    // Close to (or inside) the source the direction is unstable: blend to the centre.
    pan *= math::saturate(dist / std::max(0.25f, 0.5f * v.params.minDistance));
    const dsp::StereoGain lr = dsp::equalPowerPan(pan);

    const float occ = v.occlusion;
    att *= 1.0f + (0.25f - 1.0f) * occ; // blocked: -12 dB
    float cutoff = dsp::airAbsorptionCutoff(dist, v.params.airAbsorption);
    cutoff += (std::min(cutoff, 700.0f) - cutoff) * occ;
    if (dist > 1e-4f) cutoff *= 1.0f - 0.3f * math::saturate(local.z / dist); // behind the head: a bit duller

    v.doppler = dsp::dopplerRatio(m_listenerPos, m_listenerVel, v.position, v.velocity, v.params.dopplerFactor);
    v.distance = dist;
    v.gain = volume * att;
    m.gainLeft = v.gain * lr.left;
    m.gainRight = v.gain * lr.right;
    m.rate = baseRate * v.doppler;
    m.lowPassHz = cutoff;
    // Far voices are relatively more reverberant: the send falls off slower than the direct sound.
    m.reverbSend = std::max(0.0f, v.params.reverbSend) * volume * std::sqrt(att);
    v.audibility = std::max(v.gain, m.reverbSend * m_reverb.wet) * busGain;
}

void Audio::occlusionPass(float dt, OcclusionFn fn, void* ctx) {
    if (!m_available || m_voices.empty()) return;
    auto eligible = [](const Voice& v) { return v.spatial && v.params.occlusion; };
    size_t n = 0;
    for (const Voice& v : m_voices) n += eligible(v) ? 1 : 0;
    if (n == 0) {
        m_occlusionBudget = 0.0f;
        return;
    }
    // New voices are tested at once and start at their result (no fade from "clear").
    for (Voice& v : m_voices) {
        if (!eligible(v) || v.occlusionTested) continue;
        v.occlusionTarget = v.occlusion = fn(ctx, m_listenerPos, v.position, v.ownerKey) ? 1.0f : 0.0f;
        v.occlusionTested = true;
    }
    m_occlusionBudget += static_cast<float>(n) * std::max(0.0f, m_config.occlusionRateHz) * dt;
    size_t tests = static_cast<size_t>(m_occlusionBudget);
    m_occlusionBudget -= static_cast<float>(tests);
    tests = std::min(tests, n);
    const size_t count = m_voices.size();
    for (size_t step = 0; step < count && tests > 0; ++step) {
        Voice& v = m_voices[(m_occlusionCursor + step) % count];
        if (!eligible(v)) continue;
        v.occlusionTarget = fn(ctx, m_listenerPos, v.position, v.ownerKey) ? 1.0f : 0.0f;
        --tests;
        if (tests == 0) m_occlusionCursor = (m_occlusionCursor + step + 1) % count;
    }
}

void Audio::update(float dt) {
    SD_PROFILE_SCOPE("Audio");
    if (!m_available) return;
    dt = std::max(dt, 0.0f);
    m_time += dt;
    const float outRate = static_cast<float>(m_mixer->sampleRate());

    // 1. What the mixer did since the last frame: positions, finished voices, freed slots.
    std::vector<SoundRef> released; // dropped after the lock
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (Voice& v : m_voices) {
            if (v.slot < 0) continue;
            if (!m_mixer->slotBusy(v.slot)) {
                if (m_mixer->slotEnded(v.slot)) v.finished = true;
                v.slot = -1;
            } else {
                v.frame = m_mixer->slotPosition(v.slot);
            }
        }
        for (size_t s = 0; s < m_slotSounds.size(); ++s)
            if (m_slotSounds[s] && !m_mixer->slotBusy(static_cast<int>(s))) released.push_back(std::move(m_slotSounds[s]));
        m_peak = std::max(m_mixer->peak(), m_peak * std::exp(-3.0f * dt));
        m_limiterGain = m_mixer->limiterGain();
        const Mixer::BusLevels levels = m_mixer->takeBusLevels();
        const float fall = std::exp(-3.0f * dt), blend = 1.0f - std::exp(-dt / 0.3f);
        for (size_t b = 0; b < static_cast<size_t>(kBusCount); ++b) {
            BusMeter& m = m_busMeters[b];
            m.peak = std::max(levels.peak[b], m.peak * fall);
            if (levels.frames > 0) m.rms += (std::sqrt(levels.meanSquare[b]) - m.rms) * blend;
        }
    }
    m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [](const Voice& v) { return v.finished; }),
                   m_voices.end());

    // 2. Bus fades.
    for (BusState& b : m_buses) {
        if (b.fadeRate <= 0.0f) continue;
        const float step = b.fadeRate * dt;
        if (std::abs(b.target - b.volume) <= step) {
            b.volume = b.target;
            b.fadeRate = 0.0f;
        } else {
            b.volume += b.target > b.volume ? step : -step;
        }
    }

    // 3. Music and ambience fades, pending crossfade.
    const bool musicWasGone = m_music.voice == kNoVoice;
    updateLoop(m_music, dt);
    updateLoop(m_ambience, dt);
    if (m_pendingMusic.next && m_music.voice == kNoVoice) {
        if (musicWasGone) m_pendingMusic.gapLeft -= dt;
        if (m_pendingMusic.gapLeft <= 0.0f) {
            PendingMusic p = std::move(m_pendingMusic);
            m_pendingMusic = PendingMusic{};
            startLoop(m_music, Bus::Music, p.next, p.volume, p.fadeIn);
        }
    }

    // 4. Listener velocity and reverb glide.
    trackVelocity(m_listenerVel, m_listenerLastPos, m_listenerPos, m_listenerMoved && m_listenerHasLast,
                  m_listenerSinceMove, dt);
    if (!m_listenerHasLast) {
        m_listenerLastPos = m_listenerPos;
        m_listenerHasLast = m_listenerMoved;
    }
    m_listenerMoved = false;
    {
        const float k = smoothing(dt, 0.4f);
        m_reverb.decay += (m_reverbTarget.decay - m_reverb.decay) * k;
        m_reverb.wet += (m_reverbTarget.wet - m_reverb.wet) * k;
        m_reverb.damping += (m_reverbTarget.damping - m_reverb.damping) * k;
    }

    // 5. Voice fades, occlusion smoothing, 3D placement.
    std::vector<int> releaseSlots;
    const float occK = smoothing(dt, 0.1f);
    for (Voice& v : m_voices) {
        if (v.fadeRate > 0.0f) {
            const float step = v.fadeRate * dt;
            if (std::abs(v.fadeTarget - v.fade) <= step) {
                v.fade = v.fadeTarget;
                v.fadeRate = 0.0f;
            } else {
                v.fade += v.fadeTarget > v.fade ? step : -step;
            }
        }
        if (v.stopAfterFade && v.fadeRate == 0.0f) {
            v.finished = true;
            if (v.slot >= 0) releaseSlots.push_back(v.slot);
            v.slot = -1;
            continue;
        }
        v.occlusion += (v.occlusionTarget - v.occlusion) * occK;
        if (v.spatial) {
            trackVelocity(v.velocity, v.lastPosition, v.position, v.moved, v.sinceMove, dt);
            v.moved = false;
        }
        spatialize(v, dt);
    }
    m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [](const Voice& v) { return v.finished; }),
                   m_voices.end());

    // 6. Pick the real voices: priority, then loudness, then age.
    std::vector<size_t> order;
    order.reserve(m_voices.size());
    for (size_t i = 0; i < m_voices.size(); ++i)
        if (m_voices[i].audibility > kAudible) order.push_back(i);
    std::sort(order.begin(), order.end(), [this](size_t a, size_t b) {
        const Voice& va = m_voices[a];
        const Voice& vb = m_voices[b];
        if (va.params.priority != vb.params.priority) return va.params.priority > vb.params.priority;
        if (va.audibility != vb.audibility) return va.audibility > vb.audibility;
        return va.order < vb.order;
    });
    std::vector<char> wantReal(m_voices.size(), 0);
    for (size_t k = 0; k < order.size() && k < static_cast<size_t>(m_config.maxRealVoices); ++k) wantReal[order[k]] = 1;

    // 7. Virtual voices: their time runs on without mixing.
    for (size_t i = 0; i < m_voices.size(); ++i) {
        Voice& v = m_voices[i];
        if (wantReal[i] || v.slot >= 0) continue;
        v.frame += static_cast<double>(v.mix.rate) * static_cast<double>(outRate) * static_cast<double>(dt);
        const double frames = static_cast<double>(v.sound->frames());
        if (v.frame >= frames) {
            if (v.params.loop) v.frame = std::fmod(v.frame, frames);
            else v.finished = true;
        }
    }

    // 8. Apply everything to the mixer in one short lock.
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (int s : releaseSlots) releaseSlot(s);
        for (size_t i = 0; i < m_voices.size(); ++i) {
            Voice& v = m_voices[i];
            if (v.finished) continue;
            if (!wantReal[i]) {
                if (v.slot >= 0) { // real -> virtual: keep its place in the sound
                    v.frame = m_mixer->slotPosition(v.slot);
                    m_mixer->setParams(v.slot, v.mix); // silent ones are then freed at once
                    releaseSlot(v.slot);
                    v.slot = -1;
                }
                continue;
            }
            if (v.slot >= 0) {
                m_mixer->setParams(v.slot, v.mix);
                continue;
            }
            const int slot = m_mixer->findFreeSlot();
            if (slot < 0) continue; // all slots still fading out: try again next frame
            m_slotSounds[static_cast<size_t>(slot)] = v.sound;
            m_mixer->start(slot, v.sound->samples().data(), v.sound->frames(), v.sound->channels(), v.frame, v.mix);
            v.slot = slot;
        }
        for (int b = 0; b < kBusCount; ++b) {
            const BusState& bs = m_buses[b];
            m_mixer->setBusGain(static_cast<Bus>(b), bs.muted ? 0.0f : bs.volume);
        }
        m_mixer->setReverb(m_reverb);
    }
    m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [](const Voice& v) { return v.finished; }),
                   m_voices.end());
    released.clear();
}

} // namespace sd
