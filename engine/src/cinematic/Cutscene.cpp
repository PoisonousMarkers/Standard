#include "cinematic/Cutscene.h"
#include "animation/Animator.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "scene/Components.h"
#include "scene/Reflection.h"
#include "scripting/ScriptEngine.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {

struct CameraPose {
    vec3 position{0.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    float fovDegrees = 60.0f;
};

CameraPose shotPose(World& world, Entity e, const TimelineClip& clip) {
    CameraPose p;
    p.fovDegrees = clip.fov;
    if (e != kNullEntity && world.valid(e)) {
        const Transform t = Transform::fromMatrix(world.worldMatrix(e));
        p.position = t.position;
        p.rotation = t.rotation;
    }
    return p;
}

float smooth01(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

// Past the end by a hair, so events and clip ends exactly at the end are reached.
constexpr float kEndEpsilon = 1e-4f;

} // namespace

// --- TimelinePlayback -------------------------------------------------------------

void TimelinePlayback::bind(const Timeline& timeline, World& world) {
    m_targets.assign(timeline.tracks.size(), kNullEntity);
    m_shotTargets.assign(timeline.tracks.size(), {});
    for (size_t i = 0; i < timeline.tracks.size(); ++i) {
        const TimelineTrack& track = timeline.tracks[i];
        if (!track.target.empty()) m_targets[i] = world.findByName(track.target);
        if (track.type == TrackType::Camera) {
            for (const TimelineClip& c : track.clips)
                m_shotTargets[i].push_back(c.name.empty() ? kNullEntity : world.findByName(c.name));
        }
    }
}

void TimelinePlayback::stopAudio(Audio* audio, float fadeOut) {
    if (audio)
        for (const Voice& v : m_voices) audio->stop(v.id, fadeOut);
    m_voices.clear();
}

void TimelinePlayback::evaluate(const Timeline& timeline, float from, float t, TimelineTargets& out, bool scrub) {
    World* world = out.world;
    if (!world) return;
    if (m_targets.size() != timeline.tracks.size()) bind(timeline, *world);
    const bool jump = scrub || from < 0.0f || t < from;
    if (jump) stopAudio(out.audio, 0.05f);
    m_cameraActive = false;

    for (size_t ti = 0; ti < timeline.tracks.size(); ++ti) {
        const TimelineTrack& track = timeline.tracks[ti];
        if (track.muted || !(out.trackMask & (1u << static_cast<u32>(track.type)))) continue;
        Entity e = m_targets[ti];
        if (e != kNullEntity && !world->valid(e)) e = m_targets[ti] = kNullEntity;
        const bool hasTarget = e != kNullEntity;

        switch (track.type) {
        case TrackType::Transform: {
            SampledTransform s;
            if (!hasTarget || !sampleTransform(track.keys, t, s)) break;
            Transform tr;
            tr.position = s.position;
            tr.rotation = s.rotation;
            tr.scale = s.scale;
            world->setTransformImmediate(e, tr); // no interpolation smear between fixed steps
            break;
        }
        case TrackType::Animation: {
            if (!hasTarget) break;
            const int ci = clipAt(track.clips, t);
            if (ci < 0) break;
            Animator* an = world->tryGet<Animator>(e);
            if (!an || !an->model) {
                // A skinned model without an Animator (or one that hasn't run yet) gets one.
                const ModelRenderer* mr = world->tryGet<ModelRenderer>(e);
                if (!mr || !mr->model) break;
                if (!an) an = &world->add<Animator>(e, mr->model);
                else an->model = mr->model;
            }
            const TimelineClip& c = track.clips[static_cast<size_t>(ci)];
            if (an->clip() != c.name || an->looping() != c.loop) {
                if (!an->play(c.name, jump ? 0.0f : c.blendIn, c.loop)) break;
            }
            an->setTime(animationClipTime(c, t, an->duration()));
            an->evaluate();
            break;
        }
        case TrackType::Audio: {
            if (!out.audio) break;
            // Voices of clips that ended (or will within their fade-out).
            for (size_t v = 0; v < m_voices.size();) {
                const Voice& voice = m_voices[v];
                const bool ours = voice.track == ti;
                const TimelineClip* c = ours && voice.clip < track.clips.size() ? &track.clips[voice.clip] : nullptr;
                if (ours && (!c || t >= c->end() - c->blendOut || t < c->start)) {
                    out.audio->stop(voice.id, c ? std::max(c->blendOut, 0.0f) : 0.0f);
                    m_voices.erase(m_voices.begin() + static_cast<std::ptrdiff_t>(v));
                } else {
                    if (ours && track.spatial && hasTarget)
                        out.audio->setVoicePosition(voice.id, vec3(world->worldMatrix(e)[3]));
                    ++v;
                }
            }
            if (jump) break; // nothing starts mid-clip
            for (size_t ci = 0; ci < track.clips.size(); ++ci) {
                const TimelineClip& c = track.clips[ci];
                if (c.start < from || c.start >= t || c.name.empty()) continue;
                SoundRef sound = out.audio->loadCached(c.name);
                if (!sound) continue;
                PlayParams params;
                params.volume = c.volume;
                params.pitch = c.speed;
                params.bus = track.bus;
                params.fadeIn = c.blendIn;
                VoiceId id = kNoVoice;
                if (track.spatial && hasTarget) id = out.audio->play3D(sound, vec3(world->worldMatrix(e)[3]), params);
                else {
                    params.spatial = false;
                    id = out.audio->play(sound, params);
                }
                if (id != kNoVoice) m_voices.push_back({ti, ci, id});
            }
            break;
        }
        case TrackType::Camera: {
            if (!out.camera) break;
            const int ci = clipAt(track.clips, t);
            if (ci < 0) break;
            const std::vector<Entity>& shots = m_shotTargets[ti];
            auto shotEntity = [&](size_t i) {
                Entity s = i < shots.size() ? shots[i] : kNullEntity;
                return s != kNullEntity && world->valid(s) ? s : kNullEntity;
            };
            const TimelineClip& c = track.clips[static_cast<size_t>(ci)];
            CameraPose pose = shotPose(*world, shotEntity(static_cast<size_t>(ci)), c);
            if (shotEntity(static_cast<size_t>(ci)) == kNullEntity) break;
            // Blend from the shot before (the latest one that ends at or after this start).
            if (c.blendIn > 0.0f && t - c.start < c.blendIn) {
                int prev = -1;
                for (int i = 0; i < ci; ++i)
                    if (track.clips[static_cast<size_t>(i)].end() >= c.start - 1e-3f && shotEntity(static_cast<size_t>(i)) != kNullEntity)
                        prev = i;
                if (prev >= 0) {
                    const CameraPose a = shotPose(*world, shotEntity(static_cast<size_t>(prev)), track.clips[static_cast<size_t>(prev)]);
                    const float u = smooth01((t - c.start) / c.blendIn);
                    pose.position = glm::mix(a.position, pose.position, u);
                    pose.rotation = glm::slerp(a.rotation, pose.rotation, u);
                    pose.fovDegrees = glm::mix(a.fovDegrees, pose.fovDegrees, u);
                }
            }
            out.camera->position = pose.position;
            out.camera->rotation = glm::normalize(pose.rotation);
            out.camera->fovY = glm::radians(std::clamp(pose.fovDegrees, 1.0f, 179.0f));
            out.camera->orthographic = false;
            m_cameraActive = true;
            break;
        }
        case TrackType::Event: {
            if (jump || !out.fireEvents) break;
            eventsInRange(track.events, from, t, m_scratch);
            for (int idx : m_scratch) {
                const TimelineEvent& ev = track.events[static_cast<size_t>(idx)];
                if (out.onEvent) out.onEvent(ev, track);
                if (out.scripts && hasTarget && !ev.function.empty()) out.scripts->callFunction(e, ev.function, ev.arg);
            }
            break;
        }
        case TrackType::Activation: {
            if (!hasTarget) break;
            world->setActive(e, clipAt(track.clips, t) >= 0);
            break;
        }
        default: break;
        }
    }
}

// --- CutscenePlayer ---------------------------------------------------------------

void CutscenePlayer::play() {
    m_playRequested = true;
    m_stopRequested = false;
}

void CutscenePlayer::stop() {
    m_stopRequested = true;
    m_playRequested = false;
}

void CutscenePlayer::setData(std::shared_ptr<const Timeline> t) {
    m_data = std::move(t);
    m_custom = m_data != nullptr;
    m_loadedPath.clear();
}

void updateCutscenes(World& world, float dt, Camera* camera, Audio* audio, ScriptEngine* scripts) {
    auto view = world.view<CutscenePlayer>();
    if (view.begin() == view.end()) return;
    SD_PROFILE_SCOPE("Cutscenes");
    // Event callbacks may add or remove players: walk a copy of the list.
    std::vector<Entity> players(view.begin(), view.end());
    for (Entity e : players) {
        if (!world.valid(e)) continue;
        CutscenePlayer* p = world.tryGet<CutscenePlayer>(e);
        if (!p) continue;

        if (!p->m_custom && p->timeline != p->m_loadedPath) {
            p->m_loadedPath = p->timeline;
            p->m_data.reset();
            if (!p->timeline.empty()) {
                auto t = std::make_shared<Timeline>();
                std::string error;
                if (t->load(assets::path(p->timeline), &error) || !t->tracks.empty()) p->m_data = std::move(t);
                if (!error.empty()) SD_WARN("Cutscene '{}': {}", p->timeline, error);
            }
            if (p->m_data) p->m_playback.bind(*p->m_data, world);
        }
        if (!p->m_started) {
            p->m_started = true;
            if (p->playOnStart) p->m_playRequested = true;
        }
        if (p->m_stopRequested) {
            p->m_stopRequested = false;
            p->m_playing = false;
            p->m_playback.stopAudio(audio, 0.1f);
        }
        if (p->m_playRequested && p->m_data) {
            p->m_playRequested = false;
            p->m_playing = true;
            p->m_paused = false;
            p->m_time = 0.0f;
            p->m_seekTo = -1.0f;
            p->m_playback.stopAudio(audio, 0.1f);
            p->m_playback.bind(*p->m_data, world); // names may have changed since the load
        }
        if (!p->m_playing || !p->m_data) continue;

        const std::shared_ptr<const Timeline> data = p->m_data; // kept alive through callbacks
        const float duration = std::max(data->duration, 0.0f);
        TimelineTargets targets;
        targets.world = &world;
        targets.camera = p->controlCamera ? camera : nullptr;
        targets.audio = p->playAudio ? audio : nullptr;
        targets.scripts = scripts;
        targets.onEvent = p->onEvent;

        bool scrub = false;
        float from = p->m_time;
        if (p->m_seekTo >= 0.0f) {
            p->m_time = from = std::clamp(p->m_seekTo, 0.0f, duration);
            p->m_seekTo = -1.0f;
            scrub = true;
        }
        if (!p->m_paused) p->m_time += dt * p->speed;
        if (p->speed < 0.0f) scrub = true; // backwards: no events or sounds

        if (p->m_time >= duration && !scrub) {
            // Held on the last frame: just before the end, so clips that end there still show.
            const float holdTime = std::max(duration - kEndEpsilon, 0.0f);
            if (from >= duration && p->wrap == CutsceneWrap::Hold) {
                p->m_time = duration;
                p->m_playback.evaluate(*data, holdTime, holdTime, targets, false);
                continue;
            }
            p->m_playback.evaluate(*data, from, duration + kEndEpsilon, targets, false);
            p = world.valid(e) ? world.tryGet<CutscenePlayer>(e) : nullptr; // callbacks may remove it
            if (!p) continue;
            switch (p->wrap) {
            case CutsceneWrap::Loop:
                if (duration > 0.0f) {
                    p->m_time = std::fmod(p->m_time, duration);
                    p->m_playback.evaluate(*data, 0.0f, p->m_time, targets, false);
                } else {
                    p->m_time = 0.0f;
                }
                break;
            case CutsceneWrap::Hold:
                p->m_time = duration;
                p->m_playback.evaluate(*data, holdTime, holdTime, targets, false);
                break;
            default:
                p->m_time = duration;
                p->m_playing = false;
                p->m_playback.stopAudio(audio, 0.1f);
                break;
            }
            continue;
        }
        if (p->m_time < 0.0f) {
            p->m_time = 0.0f;
            if (p->wrap == CutsceneWrap::Once) p->m_playing = false;
        }
        p->m_time = std::min(p->m_time, duration);
        p->m_playback.evaluate(*data, from, p->m_time, targets, scrub);
    }
}

bool cutsceneActive(World& world) {
    for (auto [e, p] : world.view<CutscenePlayer>().each())
        if (p.playing()) return true;
    return false;
}

void registerCutsceneComponents() {
    reflect<CutscenePlayer>("CutscenePlayer")
        .category("Cinematic")
        .field("Timeline", &CutscenePlayer::timeline, {.tooltip = "Timeline file in the project, e.g. cutscenes/intro.timeline.json"})
        .field("Play On Start", &CutscenePlayer::playOnStart, {.tooltip = "Start playing when the scene starts"})
        .field("Wrap", &CutscenePlayer::wrap,
               {.tooltip = "At the end: stop (Once), start again (Loop) or stay on the last frame until stopped (Hold)",
                .enumNames = {"Once", "Loop", "Hold"}})
        .field("Speed", &CutscenePlayer::speed, {.min = -4, .max = 4, .speed = 0.01f})
        .field("Control Camera", &CutscenePlayer::controlCamera, {.tooltip = "Camera tracks drive the scene camera"})
        .field("Play Audio", &CutscenePlayer::playAudio);
}

} // namespace sd
