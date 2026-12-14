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
    destroyMusic();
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

void Audio::play(const SoundRef& sound, float volume, float pitch) {
    if (!m_device || !sound || sound->data().empty()) return;
    if (static_cast<int>(m_voices.size()) >= kMaxVoices) {
        SDL_DestroyAudioStream(m_voices.front().stream);
        m_voices.erase(m_voices.begin());
    }
    SDL_AudioStream* stream = SDL_CreateAudioStream(&sound->spec(), &m_deviceSpec);
    if (!stream) {
        SD_WARN("SDL_CreateAudioStream failed: {}", SDL_GetError());
        return;
    }
    SDL_SetAudioStreamGain(stream, std::max(0.0f, volume) * m_master);
    if (pitch > 0.0f && std::abs(pitch - 1.0f) > 1e-3f) SDL_SetAudioStreamFrequencyRatio(stream, std::clamp(pitch, 0.01f, 100.0f));
    SDL_PutAudioStreamData(stream, sound->data().data(), static_cast<int>(sound->data().size()));
    SDL_FlushAudioStream(stream);
    if (!SDL_BindAudioStream(m_device, stream)) {
        SD_WARN("SDL_BindAudioStream failed: {}", SDL_GetError());
        SDL_DestroyAudioStream(stream);
        return;
    }
    m_voices.push_back({stream, sound});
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

void Audio::playMusic(const SoundRef& sound, float volume, float fadeInSeconds) {
    if (!m_device || !sound || sound->data().empty()) return;
    destroyMusic();
    SDL_AudioStream* stream = SDL_CreateAudioStream(&sound->spec(), &m_deviceSpec);
    if (!stream) {
        SD_WARN("SDL_CreateAudioStream failed: {}", SDL_GetError());
        return;
    }
    m_music.stream = stream;
    m_music.sound = sound;
    m_music.stopAfterFade = false;
    if (fadeInSeconds > 0.0f) {
        m_music.volume = 0.0f;
        m_music.target = volume;
        m_music.fadeRate = volume / fadeInSeconds;
    } else {
        m_music.volume = m_music.target = volume;
        m_music.fadeRate = 0.0f;
    }
    applyMusicGain();
    SDL_SetAudioStreamGetCallback(stream, &Audio::loopCallback, sound.get());
    SDL_BindAudioStream(m_device, stream);
}

void Audio::fadeMusicTo(float volume, float seconds) {
    if (!m_music.stream) return;
    m_music.target = std::max(0.0f, volume);
    if (seconds <= 0.0f) {
        m_music.volume = m_music.target;
        m_music.fadeRate = 0.0f;
        applyMusicGain();
    } else {
        m_music.fadeRate = std::abs(m_music.target - m_music.volume) / seconds;
    }
}

void Audio::stopMusic(float fadeOutSeconds) {
    if (!m_music.stream) return;
    if (fadeOutSeconds <= 0.0f) {
        destroyMusic();
        return;
    }
    fadeMusicTo(0.0f, fadeOutSeconds);
    m_music.stopAfterFade = true;
}

void Audio::destroyMusic() {
    if (m_music.stream) SDL_DestroyAudioStream(m_music.stream); // also unbinds and stops callbacks
    m_music = Music{};
}

void Audio::applyMusicGain() {
    if (m_music.stream) SDL_SetAudioStreamGain(m_music.stream, m_music.volume * m_master);
}

void Audio::setMasterVolume(float volume) {
    float old = m_master;
    m_master = std::max(0.0f, volume);
    for (Voice& v : m_voices) {
        float g = SDL_GetAudioStreamGain(v.stream);
        SDL_SetAudioStreamGain(v.stream, old > 0.0f ? g / old * m_master : m_master);
    }
    applyMusicGain();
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

    if (m_music.stream && m_music.fadeRate > 0.0f) {
        float step = m_music.fadeRate * dt;
        if (std::abs(m_music.target - m_music.volume) <= step) {
            m_music.volume = m_music.target;
            m_music.fadeRate = 0.0f;
        } else {
            m_music.volume += m_music.target > m_music.volume ? step : -step;
        }
        applyMusicGain();
        if (m_music.fadeRate == 0.0f && m_music.stopAfterFade) destroyMusic();
    }
}

} // namespace sd
