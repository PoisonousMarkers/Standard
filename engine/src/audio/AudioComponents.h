#pragma once
// 3D audio components and the system that drives Audio from a World.
//
//   Entity ears = world.create("Ears");            // usually the camera / player head
//   world.add<AudioListener>(ears);
//   Entity fire = world.create(Transform{{4, 0.5f, -2}}, "Campfire");
//   AudioSource src;
//   src.sound = "sounds/fire.wav";
//   src.loop = true;
//   src.maxDistance = 25.0f;
//   src.occlusion = true;                          // muffled behind walls
//   world.add<AudioSource>(fire, src);             // plays from the next frame (autoPlay)
//   Entity cave = world.create(Transform{{0, 2, -30}}, "Cave");
//   world.add<ReverbZone>(cave, ReverbZone{.size = {12, 5, 20}, .decay = 3.5f, .wet = 0.45f});
//
// The Application calls updateAudio() for the active scene once per frame, right
// before Audio::update(). All three components are reflected (editor and scene files).
#include "audio/Audio.h"
#include "scene/World.h"
#include <string>
#include <vector>

namespace sd {

struct Camera;
class PhysicsWorld;

// The ears. The first enabled one is used; without one, the scene camera is.
// Its position and rotation come from the entity's world transform (-Z ahead).
struct AudioListener {
    bool enabled = true;
};

// A sound emitted from the entity's position.
struct AudioSource {
    std::string sound;                 // WAV in the assets folder, e.g. "sounds/fire.wav"
    std::vector<std::string> variants; // more sounds: each play picks one of sound + variants
    Bus bus = Bus::Sfx;
    float volume = 1.0f;
    float pitch = 1.0f;
    bool loop = false;
    bool autoPlay = true;              // start when the entity appears (once, unless looping)
    bool spatial = true;               // false: plays 2D (no panning, distance or doppler)
    float minDistance = 1.0f;
    float maxDistance = 40.0f;
    Rolloff rolloff = Rolloff::Inverse;
    float spread = 0.0f;               // 0 = point, 1 = fills the stereo field
    float dopplerFactor = 1.0f;
    bool occlusion = false;
    float reverbSend = 1.0f;
    int priority = 128;
    float volumeVariation = 0.0f;
    float pitchVariation = 0.0f;

    // Runtime control (not saved). play() (re)starts at the next updateAudio().
    void play() { m_playRequested = true; }
    void stop() { m_stopRequested = true; }
    VoiceId voice() const { return m_voice; } // kNoVoice when not playing

    // Used by updateAudio().
    PlayParams params() const;
    VoiceId m_voice = kNoVoice;
    bool m_started = false;
    bool m_playRequested = false;
    bool m_stopRequested = false;
};

// Reverb heard while the listener is inside the zone, blending in over
// blendDistance metres around it. The shape follows the entity's world transform
// (position, rotation and scale).
struct ReverbZone {
    enum class Shape : u8 { Box, Sphere };
    Shape shape = Shape::Box;
    vec3 size{10.0f};          // Box: full size in metres (before entity scale)
    float radius = 5.0f;       // Sphere
    float blendDistance = 2.0f;
    float decay = 2.5f;        // seconds (RT60)
    float wet = 0.35f;
    float damping = 0.5f;
    bool enabled = true;

    // 0 (outside, farther than blendDistance) .. 1 (inside) for a point.
    float weight(const mat4& world, const vec3& point) const;
};

// Reverb settings for a listener at `point`: the zones it is in, weighted by how
// far inside; dry (wet 0) outside all zones.
ReverbParams reverbAt(const World& world, const vec3& point);

// Once per frame for the active scene: sets the listener (first AudioListener, else
// `camera`), the zone reverb, starts / moves / stops AudioSource voices and runs
// the occlusion raycasts (physics bodies and World colliders) at a low rate.
void updateAudio(Audio& audio, World& world, const Camera& camera, PhysicsWorld* physics, float dt);

// Reflection of AudioListener, AudioSource and ReverbZone (called by registerBuiltinComponents).
void registerAudioComponents();

} // namespace sd
