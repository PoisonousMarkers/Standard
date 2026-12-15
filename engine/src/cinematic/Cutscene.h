#pragma once
// Playing timelines (cinematic/Timeline.h) in a scene.
//
//   Entity director = world().create("Intro");
//   CutscenePlayer& p = world().add<CutscenePlayer>(director);
//   p.timeline = "cutscenes/intro.timeline.json";
//   p.playOnStart = true;                         // or p.play() later
//   p.onEvent = [](const TimelineEvent& e) { if (e.function == "shake") ... };
//
// The Application calls updateCutscenes() for the active scene once per frame,
// after Scene::update and the script updates (so a cutscene's camera wins over the
// game's camera code while it plays) and before the scene's tweens. From Luau:
//
//   cutscene.play(world.find("Intro"))   cutscene.stop(e)   cutscene.pause(e, true)
//   cutscene.playing(e)  cutscene.time(e)  cutscene.setTime(e, 2.5)  cutscene.duration(e)
//   cutscene.active()    -- any cutscene playing (e.g. to ignore player input)
//
// Events call `function(self, arg, player)` on the target entity's script.
#include "cinematic/Timeline.h"
#include "audio/Audio.h"
#include "render/Camera.h"
#include "scene/World.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sd {

class ScriptEngine;

// What happens when the playhead reaches the end.
enum class CutsceneWrap : u8 {
    Once, // stops; what the tracks set last stays
    Loop,
    Hold, // stays on the last frame (camera included) until stop()
};

// Where a timeline's tracks write. Every pointer may be null: that part is skipped.
struct TimelineTargets {
    World* world = nullptr;
    Camera* camera = nullptr;       // Camera tracks
    Audio* audio = nullptr;         // Audio tracks (null = silent, e.g. editor scrubbing)
    ScriptEngine* scripts = nullptr; // Event tracks
    bool fireEvents = true;
    // Which track types to apply: bit (1 << TrackType). The editor previews the camera
    // and audio on their own, say.
    u32 trackMask = ~0u;
    // Events of a timeline also go here (CutscenePlayer::onEvent).
    std::function<void(const TimelineEvent&, const TimelineTrack&)> onEvent = {};
};

// The runtime state of one timeline being played: bound entities, started voices,
// the last time evaluated. Used by CutscenePlayer and by the editor's preview.
class TimelinePlayback {
public:
    // Resolves track targets (and camera shot names) by entity name. Call again when
    // the timeline's tracks or the world's names change.
    void bind(const Timeline& timeline, World& world);
    Entity boundEntity(size_t track) const { return track < m_targets.size() ? m_targets[track] : kNullEntity; }

    // Applies every track at time t. `from` is the previous time when playing (events
    // in [from, t) fire, audio clips entered start); a negative `from` or scrub = true
    // means a jump: no events fire, voices stop, nothing new starts.
    void evaluate(const Timeline& timeline, float from, float t, TimelineTargets& out, bool scrub);
    // Stops the voices this playback started.
    void stopAudio(Audio* audio, float fadeOut = 0.0f);
    // Where the Camera track put the camera last (false when no shot covered the time).
    bool cameraActive() const { return m_cameraActive; }

private:
    std::vector<Entity> m_targets;                 // per track
    std::vector<std::vector<Entity>> m_shotTargets; // per track, per clip (Camera)
    struct Voice {
        size_t track, clip;
        VoiceId id;
    };
    std::vector<Voice> m_voices;
    std::vector<int> m_scratch;
    bool m_cameraActive = false;
};

// Plays a timeline file on its own (the entity it sits on needs nothing else).
struct CutscenePlayer {
    std::string timeline;   // project path, e.g. "cutscenes/intro.timeline.json"
    bool playOnStart = false;
    CutsceneWrap wrap = CutsceneWrap::Once;
    float speed = 1.0f;
    bool controlCamera = true; // Camera tracks drive the scene camera
    bool playAudio = true;

    // Runtime control (not saved).
    void play();            // from the start
    void stop();
    void pause(bool paused) { m_paused = paused; }
    void setTime(float seconds) { m_seekTo = seconds; }
    bool playing() const { return m_playing; }
    bool paused() const { return m_paused; }
    float time() const { return m_time; }
    float duration() const { return m_data ? m_data->duration : 0.0f; }
    // The loaded timeline (null until the first update after timeline was set).
    const Timeline* data() const { return m_data.get(); }
    // Replace the timeline with one built in code (timeline path is ignored then).
    void setData(std::shared_ptr<const Timeline> t);
    // Called for every event, with the track it is on.
    std::function<void(const TimelineEvent&, const TimelineTrack&)> onEvent;

    // Used by updateCutscenes().
    std::shared_ptr<const Timeline> m_data;
    std::string m_loadedPath;
    bool m_custom = false;
    TimelinePlayback m_playback;
    bool m_started = false;
    bool m_playing = false;
    bool m_paused = false;
    bool m_playRequested = false;
    bool m_stopRequested = false;
    bool m_fresh = false; // first evaluation after play / seek: no events before it
    float m_seekTo = -1.0f;
    float m_time = 0.0f;
};

// Updates every CutscenePlayer: loads its timeline (assets::path; reloaded when the
// path changes), starts playOnStart ones, advances the playing ones by dt * speed and
// applies them. A null camera / audio / scripts skips those tracks.
void updateCutscenes(World& world, float dt, Camera* camera, Audio* audio, ScriptEngine* scripts);
// True while any CutscenePlayer plays (paused counts).
bool cutsceneActive(World& world);

// Reflection of CutscenePlayer (called by registerBuiltinComponents).
void registerCutsceneComponents();

} // namespace sd
