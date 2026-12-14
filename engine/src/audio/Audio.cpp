#include "audio/Audio.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace sd {

float Sound::durationSeconds() const {
    int frameBytes = SDL_AUDIO_FRAMESIZE(m_spec);
    if (frameBytes <= 0 || m_spec.freq <= 0) return 0.0f;
    return static_cast<float>(m_data.size() / frameBytes) / static_cast<float>(m_spec.freq);
}

Audio::Audio() {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SD_WARN("Audio disabled: SDL audio init failed: {}", SDL_GetError());
        return;
    }
    m_device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!m_device) {
        SD_WARN("Audio disabled: no playback device: {}", SDL_GetError());
        return;
    }
    SDL_GetAudioDeviceFormat(m_device, &m_deviceSpec, nullptr);
    SD_INFO("Audio: {} ({} Hz, {} ch, driver {})", SDL_GetAudioDeviceName(m_device), m_deviceSpec.freq,
            m_deviceSpec.channels, SDL_GetCurrentAudioDriver());
}

Audio::~Audio() {
    stopAllSounds();
    m_pendingMusic = PendingMusic{};
    destroyLoop(m_music);
    destroyLoop(m_ambience);
    if (m_device) SDL_CloseAudioDevice(m_device);
    if (SDL_WasInit(SDL_INIT_AUDIO)) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

SoundRef Audio::fromPcm(const SDL_AudioSpec& spec, std::vector<u8> data) {
    return std::make_shared<Sound>(spec, std::move(data));
}

SoundRef Audio::loadFile(const std::string& fullPath) {
    SDL_AudioSpec spec{};
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (!SDL_LoadWAV(fullPath.c_str(), &spec, &buf, &len)) {
        SD_WARN("Could not load sound '{}': {}", fullPath, SDL_GetError());
        return nullptr;
    }
    std::vector<u8> data(buf, buf + len);
    SDL_free(buf);
    return fromPcm(spec, std::move(data));
}

SoundRef Audio::load(const std::string& assetPath) { return loadFile(assets::path(assetPath)); }

VoiceId Audio::play(const SoundRef& sound, float volume, float pitch) {
    if (!m_device || !sound || sound->data().empty()) return kNoVoice;
    if (static_cast<int>(m_voices.size()) >= kMaxVoices) {
        SDL_DestroyAudioStream(m_voices.front().stream);
        m_voices.erase(m_voices.begin());
    }
    SDL_AudioStream* stream = SDL_CreateAudioStream(&sound->spec(), &m_deviceSpec);
    if (!stream) {
        SD_WARN("SDL_CreateAudioStream failed: {}", SDL_GetError());
        return kNoVoice;
    }
    SDL_SetAudioStreamGain(stream, std::max(0.0f, volume) * m_master);
    if (pitch > 0.0f && std::abs(pitch - 1.0f) > 1e-3f) SDL_SetAudioStreamFrequencyRatio(stream, std::clamp(pitch, 0.01f, 100.0f));
    SDL_PutAudioStreamData(stream, sound->data().data(), static_cast<int>(sound->data().size()));
    SDL_FlushAudioStream(stream);
    if (!SDL_BindAudioStream(m_device, stream)) {
        SD_WARN("SDL_BindAudioStream failed: {}", SDL_GetError());
        SDL_DestroyAudioStream(stream);
        return kNoVoice;
    }
    VoiceId id = m_nextVoice++;
    m_voices.push_back({id, stream, sound});
    return id;
}

void Audio::stop(VoiceId voice) {
    for (auto it = m_voices.begin(); it != m_voices.end(); ++it) {
        if (it->id == voice) {
            SDL_DestroyAudioStream(it->stream);
            m_voices.erase(it);
            return;
        }
    }
}

bool Audio::playing(VoiceId voice) const {
    for (const Voice& v : m_voices)
        if (v.id == voice) return true;
    return false;
}

void Audio::stopAllSounds() {
    for (Voice& v : m_voices) SDL_DestroyAudioStream(v.stream);
    m_voices.clear();
}

void SDLCALL Audio::loopCallback(void* userdata, SDL_AudioStream* stream, int additional, int /*total*/) {
    // Runs on the audio thread. Keep at least one extra copy of the track queued.
    auto* sound = static_cast<Sound*>(userdata);
    const auto& data = sound->data();
    if (data.empty()) return;
    int queued = SDL_GetAudioStreamQueued(stream);
    while (queued < additional + static_cast<int>(data.size())) {
        SDL_PutAudioStreamData(stream, data.data(), static_cast<int>(data.size()));
        queued += static_cast<int>(data.size());
    }
}

void Audio::startLoop(LoopChannel& ch, const SoundRef& sound, float volume, float fadeInSeconds) {
    if (!m_device || !sound || sound->data().empty()) return;
    destroyLoop(ch);
    SDL_AudioStream* stream = SDL_CreateAudioStream(&sound->spec(), &m_deviceSpec);
    if (!stream) {
        SD_WARN("SDL_CreateAudioStream failed: {}", SDL_GetError());
        return;
    }
    volume = std::max(0.0f, volume);
    ch.stream = stream;
    ch.sound = sound; // owned by the channel for as long as the stream (and its callback) lives
    ch.stopAfterFade = false;
    if (fadeInSeconds > 0.0f) {
        ch.volume = 0.0f;
        ch.target = volume;
        ch.fadeRate = volume / fadeInSeconds;
    } else {
        ch.volume = ch.target = volume;
        ch.fadeRate = 0.0f;
    }
    applyGain(ch);
    SDL_SetAudioStreamGetCallback(stream, &Audio::loopCallback, ch.sound.get());
    if (!SDL_BindAudioStream(m_device, stream)) {
        SD_WARN("SDL_BindAudioStream failed: {}", SDL_GetError());
        destroyLoop(ch);
    }
}

void Audio::fadeLoopTo(LoopChannel& ch, float volume, float seconds) {
    if (!ch.stream) return;
    ch.target = std::max(0.0f, volume);
    if (seconds <= 0.0f) {
        ch.volume = ch.target;
        ch.fadeRate = 0.0f;
        applyGain(ch);
    } else {
        ch.fadeRate = std::abs(ch.target - ch.volume) / seconds;
    }
}

void Audio::stopLoop(LoopChannel& ch, float fadeOutSeconds) {
    if (!ch.stream) return;
    if (fadeOutSeconds <= 0.0f) {
        destroyLoop(ch);
        return;
    }
    fadeLoopTo(ch, 0.0f, fadeOutSeconds);
    ch.stopAfterFade = true;
}

void Audio::updateLoop(LoopChannel& ch, float dt) {
    if (!ch.stream) return;
    if (ch.fadeRate > 0.0f) {
        float step = ch.fadeRate * dt;
        if (std::abs(ch.target - ch.volume) <= step) {
            ch.volume = ch.target;
            ch.fadeRate = 0.0f;
        } else {
            ch.volume += ch.target > ch.volume ? step : -step;
        }
        applyGain(ch);
    }
    // Also covers a fade-out requested when the volume was already at 0.
    if (ch.fadeRate == 0.0f && ch.stopAfterFade) destroyLoop(ch);
}

void Audio::destroyLoop(LoopChannel& ch) {
    // Destroying the stream unbinds it and waits out any running get-callback, so
    // only after that is it safe to release the Sound the callback reads.
    if (ch.stream) SDL_DestroyAudioStream(ch.stream);
    ch.stream = nullptr;
    ch = LoopChannel{};
}

void Audio::applyGain(LoopChannel& ch) const {
    if (ch.stream) SDL_SetAudioStreamGain(ch.stream, ch.volume * m_master);
}

void Audio::playMusic(const SoundRef& sound, float volume, float fadeInSeconds) {
    m_pendingMusic = PendingMusic{};
    startLoop(m_music, sound, volume, fadeInSeconds);
}

void Audio::fadeMusicTo(float volume, float seconds) { fadeLoopTo(m_music, volume, seconds); }

void Audio::stopMusic(float fadeOutSeconds) {
    m_pendingMusic = PendingMusic{};
    stopLoop(m_music, fadeOutSeconds);
}

void Audio::crossfadeMusic(const SoundRef& next, float volume, float fadeOutSeconds, float fadeInSeconds,
                           float gapSeconds) {
    if (!m_device) return;
    if (!next || next->data().empty()) {
        stopMusic(fadeOutSeconds);
        return;
    }
    m_pendingMusic = PendingMusic{next, std::max(0.0f, volume), std::max(0.0f, fadeInSeconds), std::max(0.0f, gapSeconds)};
    stopLoop(m_music, fadeOutSeconds); // no-op when nothing plays; destroys at once for fadeOut <= 0
    if (!m_music.stream && m_pendingMusic.gapLeft <= 0.0f) {
        PendingMusic p = std::move(m_pendingMusic);
        m_pendingMusic = PendingMusic{};
        startLoop(m_music, p.next, p.volume, p.fadeIn);
    }
}

void Audio::playAmbience(const SoundRef& sound, float volume, float fadeInSeconds) {
    startLoop(m_ambience, sound, volume, fadeInSeconds);
}

void Audio::stopAmbience(float fadeOutSeconds) { stopLoop(m_ambience, fadeOutSeconds); }

void Audio::fadeAmbienceTo(float volume, float seconds) { fadeLoopTo(m_ambience, volume, seconds); }

void Audio::setMasterVolume(float volume) {
    float old = m_master;
    m_master = std::max(0.0f, volume);
    for (Voice& v : m_voices) {
        float g = SDL_GetAudioStreamGain(v.stream);
        SDL_SetAudioStreamGain(v.stream, old > 0.0f ? g / old * m_master : m_master);
    }
    applyGain(m_music);
    applyGain(m_ambience);
}

void Audio::update(float dt) {
    if (!m_device) return;
    // Free voices that finished playing.
    m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(),
                                  [](Voice& v) {
                                      if (SDL_GetAudioStreamQueued(v.stream) > 0) return false;
                                      SDL_DestroyAudioStream(v.stream);
                                      return true;
                                  }),
                   m_voices.end());

    bool musicWasGone = m_music.stream == nullptr;
    updateLoop(m_music, dt);
    updateLoop(m_ambience, dt);

    // Pending crossfade: once the old track has faded out, count down the gap, then start.
    if (m_pendingMusic.next && !m_music.stream) {
        if (musicWasGone) m_pendingMusic.gapLeft -= dt;
        if (m_pendingMusic.gapLeft <= 0.0f) {
            PendingMusic p = std::move(m_pendingMusic);
            m_pendingMusic = PendingMusic{};
            startLoop(m_music, p.next, p.volume, p.fadeIn);
        }
    }
}

} // namespace sd
