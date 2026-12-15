#pragma once
// Timelines: authored cutscenes. A timeline is a set of tracks laid out on one time
// axis, each driving one entity of the scene (named by its Name component, like the
// gameplay actions do):
//
//   Transform   keys (position, rotation in degrees, scale) interpolated per segment
//   Animation   clips that play an Animator clip (cross-faded by blendIn)
//   Audio       clips that start a sound (2D, or 3D at the target), with fades
//   Camera      shots: the scene camera looks through the target entity, blending
//               from the previous shot over blendIn
//   Event       markers that call a function of the target's Luau script (and the
//               C++ handler of the CutscenePlayer)
//   Activation  clips while which the target is shown; hidden outside them
//
// Timelines are files in the project ("cutscenes/intro.timeline.json") played by a
// CutscenePlayer component (cinematic/Cutscene.h); the editor's Timeline window
// edits them.
//
//   {
//     "duration": 8, "frameRate": 30,
//     "tracks": [
//       {"type": "Transform", "target": "Crate", "keys": [
//           {"time": 0, "position": [0,0,0]},
//           {"time": 2, "position": [0,2,0], "rotation": [0,90,0], "interp": "EaseInOut"}]},
//       {"type": "Camera", "clips": [{"start": 0, "duration": 4, "name": "ShotA", "fov": 50},
//                                     {"start": 4, "duration": 4, "name": "ShotB", "blendIn": 1}]},
//       {"type": "Event", "target": "Door", "events": [{"time": 3, "function": "open", "arg": "fast"}]}
//     ]
//   }
#include "audio/Mixer.h" // Bus
#include "math/Math.h"
#include <nlohmann/json_fwd.hpp>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace sd {

inline constexpr const char* kTimelineExtension = ".timeline.json";

enum class TrackType : u8 { Transform, Animation, Audio, Camera, Event, Activation, Count };
const char* trackTypeName(TrackType type);
bool trackTypeFromName(const std::string& name, TrackType& out);

// How a transform key moves to the next one.
enum class KeyInterp : u8 {
    Smooth,    // Catmull-Rom: passes through every key without stopping
    Linear,
    EaseInOut, // slows into and out of both keys
    Step,      // holds this key's value until the next key
    Count
};
const char* keyInterpName(KeyInterp interp);
bool keyInterpFromName(const std::string& name, KeyInterp& out);

struct TransformKey {
    float time = 0.0f;
    vec3 position{0.0f};
    vec3 rotation{0.0f}; // euler degrees (as the inspector shows them)
    vec3 scale{1.0f};
    KeyInterp interp = KeyInterp::Smooth; // toward the next key
};

// A span on a clip track. Which fields mean something depends on the track:
//   Animation: name = Animator clip, speed, loop (else held at its end), offset = seconds
//              into the clip at the start, blendIn = cross-fade from what played before
//   Audio:     name = sound path, volume, speed = pitch, blendIn / blendOut = fades
//   Camera:    name = entity to look through, fov (degrees), blendIn = blend from the
//              shot before
//   Activation: just the span (name is a label)
struct TimelineClip {
    float start = 0.0f;
    float duration = 1.0f;
    std::string name = {}; // (the "= {}" keep -Wextra quiet with designated initializers)
    float speed = 1.0f;
    float volume = 1.0f;
    float offset = 0.0f;
    float blendIn = 0.0f;
    float blendOut = 0.0f;
    float fov = 60.0f;
    bool loop = false;

    float end() const { return start + duration; }
    bool contains(float t) const { return t >= start && t < end(); }
};

// A marker on an Event track: at `time`, calls function(self, arg) on the script of
// the track's target (and the CutscenePlayer's onEvent handler, if any).
struct TimelineEvent {
    float time = 0.0f;
    std::string function = {};
    std::string arg = {};
};

struct TimelineTrack {
    TrackType type = TrackType::Transform;
    std::string name;   // label in the editor; empty = the target's name
    std::string target; // entity name (unused by Camera tracks: their clips name the cameras)
    bool muted = false; // skipped when playing
    bool locked = false; // editor: can't be edited
    // Audio tracks
    Bus bus = Bus::Sfx;
    bool spatial = false; // play at the target's position

    std::vector<TransformKey> keys;    // Transform, sorted by time
    std::vector<TimelineClip> clips;   // Animation, Audio, Camera, Activation; sorted by start
    std::vector<TimelineEvent> events; // Event, sorted by time

    bool usesKeys() const { return type == TrackType::Transform; }
    bool usesEvents() const { return type == TrackType::Event; }
    bool usesClips() const { return !usesKeys() && !usesEvents(); }
    std::string label() const; // name, else target, else the type
    // End of the last key / clip / event.
    float contentEnd() const;
    void sort();
};

struct Timeline {
    float duration = 10.0f; // seconds; playback ends (or loops) here
    float frameRate = 30.0f; // editor snapping and the frame readout
    std::string notes;
    std::vector<TimelineTrack> tracks;

    float contentEnd() const;
    void sort(); // every track's keys / clips / events by time

    bool load(const std::filesystem::path& file, std::string* error = nullptr);
    bool save(const std::filesystem::path& file) const;
};

void toJson(const Timeline& t, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, Timeline& out, std::string* error = nullptr);
void toJson(const TimelineTrack& t, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, TimelineTrack& out, std::string* error = nullptr);

// --- Sampling (pure functions; the player and the editor both use them) ---

struct SampledTransform {
    vec3 position{0.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 eulerDegrees{0.0f};
    vec3 scale{1.0f};
};
// The keys' value at time t: held before the first and after the last key.
// False when there are no keys.
bool sampleTransform(const std::vector<TransformKey>& keys, float t, SampledTransform& out);

// Index of the clip that covers t (the latest-starting one when clips overlap), or -1.
int clipAt(const std::vector<TimelineClip>& clips, float t);
// Seconds into an Animation clip's source at timeline time t (offset, speed, loop with
// `clipLength`, else clamped to it; clipLength <= 0 = unknown, no wrap or clamp).
float animationClipTime(const TimelineClip& clip, float t, float clipLength);
// Indices of the events with from <= time < to, in time order.
void eventsInRange(const std::vector<TimelineEvent>& events, float from, float to, std::vector<int>& out);

// Snap a time to the frame grid.
inline float snapToFrame(float t, float frameRate) {
    return frameRate > 0.0f ? std::round(t * frameRate) / frameRate : t;
}

} // namespace sd
