#include "audio/AudioComponents.h"
#include "core/Profile.h"
#include "physics/PhysicsWorld.h"
#include "render/Camera.h"
#include "scene/Reflection.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {

// Position, rotation and scale of a world matrix (scale assumed non-zero).
void decompose(const mat4& m, vec3& position, quat& rotation, vec3& scale) {
    position = vec3(m[3]);
    scale = {glm::length(vec3(m[0])), glm::length(vec3(m[1])), glm::length(vec3(m[2]))};
    const vec3 sx = scale.x > 1e-6f ? vec3(m[0]) / scale.x : vec3(1, 0, 0);
    const vec3 sy = scale.y > 1e-6f ? vec3(m[1]) / scale.y : vec3(0, 1, 0);
    const vec3 sz = scale.z > 1e-6f ? vec3(m[2]) / scale.z : vec3(0, 0, 1);
    rotation = glm::normalize(glm::quat_cast(glm::mat3(sx, sy, sz)));
}

float smoothstep01(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}

VoiceId startSource(Audio& audio, const AudioSource& src, const vec3& position) {
    SoundGroup group;
    if (!src.sound.empty())
        if (SoundRef s = audio.loadCached(src.sound)) group.variants.push_back(std::move(s));
    for (const std::string& path : src.variants)
        if (!path.empty())
            if (SoundRef s = audio.loadCached(path)) group.variants.push_back(std::move(s));
    if (group.empty()) return kNoVoice;
    PlayParams p = src.params();
    p.cooldown = 0.0f;
    p.maxInstances = 0;
    return group.variants.size() == 1 ? audio.play3D(group.variants[0], position, p) : audio.play3D(group, position, p);
}

} // namespace

PlayParams AudioSource::params() const {
    PlayParams p;
    p.volume = volume;
    p.pitch = pitch;
    p.bus = bus == Bus::Count ? Bus::Sfx : bus;
    p.loop = loop;
    p.priority = priority;
    p.volumeVariation = volumeVariation;
    p.pitchVariation = pitchVariation;
    p.spatial = spatial;
    p.minDistance = minDistance;
    p.maxDistance = maxDistance;
    p.rolloff = rolloff;
    p.spread = spread;
    p.dopplerFactor = dopplerFactor;
    p.occlusion = occlusion;
    p.reverbSend = reverbSend;
    return p;
}

float ReverbZone::weight(const mat4& world, const vec3& point) const {
    if (!enabled) return 0.0f;
    vec3 position, scale;
    quat rotation;
    decompose(world, position, rotation, scale);
    float outside = 0.0f; // metres outside the shape
    if (shape == Shape::Sphere) {
        const float r = radius * std::max(scale.x, std::max(scale.y, scale.z));
        outside = glm::length(point - position) - r;
    } else {
        const vec3 local = glm::conjugate(rotation) * (point - position);
        const vec3 half = 0.5f * size * scale;
        outside = glm::length(glm::max(glm::abs(local) - half, vec3(0.0f)));
    }
    if (outside <= 0.0f) return 1.0f;
    if (blendDistance <= 0.0f) return 0.0f;
    return 1.0f - smoothstep01(outside / blendDistance);
}

ReverbParams reverbAt(const World& world, const vec3& point) {
    ReverbParams out;
    out.wet = 0.0f;
    float total = 0.0f, strongest = 0.0f, decay = 0.0f, damping = 0.0f, wet = 0.0f;
    for (auto [e, zone] : world.view<const ReverbZone>().each()) {
        const float w = zone.weight(world.worldMatrix(e), point);
        if (w <= 0.0f) continue;
        total += w;
        strongest = std::max(strongest, w);
        decay += w * zone.decay;
        damping += w * zone.damping;
        wet += w * zone.wet;
    }
    if (total > 0.0f) {
        // Settings are the weighted mix of the zones; the amount follows the strongest one.
        out.decay = decay / total;
        out.damping = damping / total;
        out.wet = wet / total * strongest;
    }
    return out;
}

void updateAudio(Audio& audio, World& world, const Camera& camera, PhysicsWorld* physics, float dt) {
    SD_PROFILE_SCOPE("Audio scene");
    if (!audio.available()) return;

    // Listener: the first enabled AudioListener, else the camera.
    Entity listener = kNullEntity;
    for (auto [e, l] : world.view<AudioListener>().each()) {
        if (!l.enabled || world.pendingDestroy(e)) continue;
        listener = e;
        break;
    }
    if (listener != kNullEntity) {
        vec3 position, scale;
        quat rotation;
        decompose(world.worldMatrix(listener), position, rotation, scale);
        audio.setListener(position, rotation);
    } else {
        audio.setListener(camera.position, camera.rotation);
    }
    audio.setReverbTarget(reverbAt(world, audio.listenerPosition()));

    // Sources.
    for (auto [e, src] : world.view<AudioSource>().each()) {
        const u32 key = static_cast<u32>(entt::to_integral(e));
        // A voice that finished, or one copied along with the component from another entity, isn't ours.
        if (src.m_voice != kNoVoice && audio.voiceOwnerKey(src.m_voice, &world) != key) src.m_voice = kNoVoice;
        if (world.pendingDestroy(e)) continue; // not claimed: stopped below
        if (src.m_stopRequested) {
            if (src.m_voice != kNoVoice) audio.stop(src.m_voice, 0.05f);
            src.m_voice = kNoVoice;
            src.m_stopRequested = false;
            src.m_started = true; // autoPlay doesn't start it again
            continue;
        }
        const vec3 position = vec3(world.worldMatrix(e)[3]);
        if (src.m_playRequested || (src.autoPlay && !src.m_started)) {
            if (src.m_voice != kNoVoice) audio.stop(src.m_voice);
            src.m_voice = startSource(audio, src, position);
            src.m_started = true;
            src.m_playRequested = false;
        }
        if (src.m_voice == kNoVoice) continue;
        audio.setVoicePosition(src.m_voice, position);
        audio.setVoiceParams(src.m_voice, src.params()); // inspector / script edits apply live
        audio.claimVoice(src.m_voice, &world, key);
    }
    audio.releaseUnclaimedVoices();

    // Occlusion: is anything solid between the listener and the source?
    audio.updateOcclusion(dt, [&](const vec3& from, const vec3& to, u32 owner) {
        const vec3 d = to - from;
        const float len = glm::length(d);
        if (len < 0.1f) return false;
        const Ray ray{from, d / len};
        const float maxDistance = len - 0.05f;
        const Entity source = owner == ~0u ? kNullEntity : static_cast<Entity>(owner);
        auto counts = [&](const RayHit& h) {
            // Not the source itself, nor the listener's own body, nor anything the ray starts in.
            return h.entity != source && h.entity != listener && h.distance > 0.02f &&
                   !(source != kNullEntity && world.valid(h.entity) && world.isAncestor(h.entity, source));
        };
        if (physics)
            for (const RayHit& h : physics->raycastAll(ray, maxDistance))
                if (counts(h)) return true;
        const RayHit h = world.raycast(ray, maxDistance, kLayerAll, source);
        return h && counts(h);
    });
}

void registerAudioComponents() {
    const FieldOptions busNames = enumNames({"Master", "Music", "Ambience", "SFX", "Voice"});
    reflect<AudioListener>("AudioListener")
        .category("Audio")
        .field("Enabled", &AudioListener::enabled, {.tooltip = "The first enabled listener is used; none = the camera"});

    reflect<AudioSource>("AudioSource")
        .category("Audio")
        .field("Sound", &AudioSource::sound, {.tooltip = "WAV or Ogg Vorbis in the assets folder, e.g. sounds/fire.wav"})
        .field("Variants", &AudioSource::variants, {.tooltip = "More sounds: each play picks one at random"})
        .field("Bus", &AudioSource::bus, busNames)
        .field("Volume", &AudioSource::volume, {.min = 0, .max = 4, .speed = 0.01f})
        .field("Pitch", &AudioSource::pitch, {.min = 0.05f, .max = 4, .speed = 0.01f})
        .field("Loop", &AudioSource::loop)
        .field("Auto Play", &AudioSource::autoPlay, {.tooltip = "Start when the entity appears"})
        .field("Spatial", &AudioSource::spatial, {.tooltip = "Off: plays 2D, without panning, distance or doppler"})
        .field("Min Distance", &AudioSource::minDistance, {.min = 0.01f, .max = 1000, .speed = 0.05f, .tooltip = "Metres at full volume"})
        .field("Max Distance", &AudioSource::maxDistance, {.min = 0.1f, .max = 5000, .speed = 0.2f, .tooltip = "Metres where it fades to silence"})
        .field("Rolloff", &AudioSource::rolloff, enumNames({"Inverse", "Linear", "Exponential"}))
        .field("Spread", &AudioSource::spread, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "0 = point source, 1 = no panning"})
        .field("Doppler", &AudioSource::dopplerFactor, {.min = 0, .max = 5, .speed = 0.01f})
        .field("Occlusion", &AudioSource::occlusion, {.tooltip = "Muffled when something solid is in the way"})
        .field("Reverb Send", &AudioSource::reverbSend, {.min = 0, .max = 2, .speed = 0.01f})
        .field("Priority", &AudioSource::priority, {.min = 0, .max = 255, .tooltip = "Higher keeps a real voice when too many play"})
        .field("Volume Variation", &AudioSource::volumeVariation, {.min = 0, .max = 1, .speed = 0.005f})
        .field("Pitch Variation", &AudioSource::pitchVariation, {.min = 0, .max = 1, .speed = 0.005f});

    reflect<ReverbZone>("ReverbZone")
        .category("Audio")
        .field("Shape", &ReverbZone::shape, enumNames({"Box", "Sphere"}))
        .field("Size", &ReverbZone::size, {.min = 0, .max = 10000, .speed = 0.05f, .tooltip = "Box: full size in metres"})
        .field("Radius", &ReverbZone::radius, {.min = 0, .max = 10000, .speed = 0.05f, .tooltip = "Sphere"})
        .field("Blend Distance", &ReverbZone::blendDistance, {.min = 0, .max = 100, .speed = 0.05f, .tooltip = "Metres outside the shape over which it fades in"})
        .field("Decay", &ReverbZone::decay, {.min = 0.1f, .max = 20, .speed = 0.02f, .tooltip = "Seconds for the tail to fall by 60 dB"})
        .field("Wet", &ReverbZone::wet, {.min = 0, .max = 1, .speed = 0.005f})
        .field("Damping", &ReverbZone::damping, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Higher = darker tail"})
        .field("Enabled", &ReverbZone::enabled);
}

} // namespace sd
