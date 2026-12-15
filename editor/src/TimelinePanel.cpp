// Timeline window (window.timeline): edits a cutscene timeline (.timeline.json) and
// previews it in the edit-mode viewport. See TimelinePanel.h.
//
// Layout: a toolbar (file, transport, playhead, duration, preview toggles), then the
// track list (headers on the left, keys / clips / events on a zoomable time axis on the
// right, with the ruler on top) and a details pane on the right for whatever is
// selected. The document has its own undo history; Ctrl+Z / Ctrl+S / Del / Ctrl+D act on
// it while the window has focus.
#include "TimelinePanel.h"
#include "AnimationPreview.h" // animatedModel
#include "Theme.h"
#include "cinematic/Cutscene.h"
#include "cinematic/Timeline.h"
#include <imgui.h>
#include <imgui_internal.h> // FindWindowByName, DockId
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }

enum class SelKind { None, Track, Key, Clip, Event };

struct Selection {
    SelKind kind = SelKind::None;
    int track = -1;
    int item = -1;
    bool operator==(const Selection&) const = default;
};

// Saved state of an entity while the preview pose is swapped in for a draw.
struct SavedEntity {
    Entity e = kNullEntity;
    Transform transform;
    bool hadAnimator = false;
    std::optional<Animator> animator;
    bool meshVisible = true, modelVisible = true, lightEnabled = true, colliderEnabled = true;
};

struct State {
    // Document
    bool open = false;
    std::string path; // project-relative
    Timeline tl;
    std::string savedText; // JSON of what is on disk, for the dirty check
    std::vector<Json> undo, redo;
    std::string mergeKey;
    std::string loadError;

    // View
    float pps = 90.0f;      // pixels per second
    float viewStart = 0.0f; // seconds at the left edge
    float headerWidth = 230.0f;
    bool snap = true;
    Selection sel;
    bool focused = false;
    int fitRequest = 3; // frames left to fit the whole timeline (the window may still be settling)

    // Preview
    float time = 0.0f;
    bool playing = false;
    bool loop = false;
    bool preview = true;    // show the playhead's pose in the viewport
    bool cameraView = false; // look through the Camera track
    TimelinePlayback renderPlayback, cameraPlayback, audioPlayback;
    Camera camera;
    bool cameraValid = false;
    float audioTime = -1.0f; // last time the sound preview was evaluated; < 0 = start fresh
    std::vector<SavedEntity> saved;
    bool applied = false;
    std::string following; // play mode: name of the CutscenePlayer entity followed

    // Drags
    enum class Drag { None, Scrub, Key, ClipMove, ClipStart, ClipEnd, Event, Pan };
    Drag drag = Drag::None;
    float dragFrom = 0.0f, dragFrom2 = 0.0f, dragMouse = 0.0f;

    // UI helpers
    int renameTrack = -1;
    char renameBuf[128] = {};
    char filter[64] = {};
    std::vector<std::string> sounds; // project sound files, for the clip pickers
    double soundsListed = -100.0;
};

State& st() {
    static State s;
    return s;
}

std::string toText(const Timeline& tl) {
    Json j;
    toJson(tl, j);
    return j.dump();
}

bool isDirty() {
    State& s = st();
    return s.open && toText(s.tl) != s.savedText;
}

// One undo step before a change. Calls with the same non-empty merge key in a row make
// one step (a drag).
void record(const std::string& mergeKey = {}) {
    State& s = st();
    if (!mergeKey.empty() && mergeKey == s.mergeKey) return;
    Json j;
    toJson(s.tl, j);
    s.undo.push_back(std::move(j));
    if (s.undo.size() > 200) s.undo.erase(s.undo.begin());
    s.redo.clear();
    s.mergeKey = mergeKey;
}

void endMerge() { st().mergeKey.clear(); }

TimelineTrack* selTrack() {
    State& s = st();
    if (s.sel.track < 0 || s.sel.track >= static_cast<int>(s.tl.tracks.size())) return nullptr;
    return &s.tl.tracks[static_cast<size_t>(s.sel.track)];
}

void fixSelection() {
    State& s = st();
    TimelineTrack* t = selTrack();
    if (!t) {
        s.sel = {};
        return;
    }
    const int n = s.sel.kind == SelKind::Key     ? static_cast<int>(t->keys.size())
                  : s.sel.kind == SelKind::Clip  ? static_cast<int>(t->clips.size())
                  : s.sel.kind == SelKind::Event ? static_cast<int>(t->events.size())
                                                 : 1;
    if (s.sel.kind != SelKind::Track && (s.sel.item < 0 || s.sel.item >= n)) s.sel = {SelKind::Track, s.sel.track, -1};
}

// Sorts the selected track and keeps the same item selected.
void sortTrack(int track) {
    State& s = st();
    if (track < 0 || track >= static_cast<int>(s.tl.tracks.size())) return;
    TimelineTrack& t = s.tl.tracks[static_cast<size_t>(track)];
    const bool mine = s.sel.track == track && s.sel.item >= 0;
    if (mine && s.sel.kind == SelKind::Key && s.sel.item < static_cast<int>(t.keys.size())) {
        const TransformKey k = t.keys[static_cast<size_t>(s.sel.item)];
        t.sort();
        for (size_t i = 0; i < t.keys.size(); ++i)
            if (t.keys[i].time == k.time && t.keys[i].position == k.position) s.sel.item = static_cast<int>(i);
    } else if (mine && s.sel.kind == SelKind::Clip && s.sel.item < static_cast<int>(t.clips.size())) {
        const TimelineClip c = t.clips[static_cast<size_t>(s.sel.item)];
        t.sort();
        for (size_t i = 0; i < t.clips.size(); ++i)
            if (t.clips[i].start == c.start && t.clips[i].name == c.name && t.clips[i].duration == c.duration)
                s.sel.item = static_cast<int>(i);
    } else if (mine && s.sel.kind == SelKind::Event && s.sel.item < static_cast<int>(t.events.size())) {
        const TimelineEvent e = t.events[static_cast<size_t>(s.sel.item)];
        t.sort();
        for (size_t i = 0; i < t.events.size(); ++i)
            if (t.events[i].time == e.time && t.events[i].function == e.function) s.sel.item = static_cast<int>(i);
    } else {
        t.sort();
    }
}

float snapTime(float t, bool snap) {
    const State& s = st();
    t = std::max(t, 0.0f);
    return snap ? snapToFrame(t, s.tl.frameRate) : t;
}

ImVec4 trackColor(TrackType type) {
    switch (type) {
    case TrackType::Transform: return ImVec4(0.36f, 0.58f, 0.95f, 1.0f);
    case TrackType::Animation: return ImVec4(0.38f, 0.78f, 0.45f, 1.0f);
    case TrackType::Audio: return ImVec4(0.95f, 0.62f, 0.25f, 1.0f);
    case TrackType::Camera: return ImVec4(0.70f, 0.48f, 0.95f, 1.0f);
    case TrackType::Event: return ImVec4(0.95f, 0.82f, 0.30f, 1.0f);
    case TrackType::Activation: return ImVec4(0.30f, 0.80f, 0.80f, 1.0f);
    default: return ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
    }
}

const char* trackIcon(TrackType type) {
    switch (type) {
    case TrackType::Transform: return ICON_FA_UP_DOWN_LEFT_RIGHT;
    case TrackType::Animation: return ICON_FA_PERSON_WALKING;
    case TrackType::Audio: return ICON_FA_VOLUME_HIGH;
    case TrackType::Camera: return ICON_FA_VIDEO;
    case TrackType::Event: return ICON_FA_BOLT;
    case TrackType::Activation: return ICON_FA_TOGGLE_ON;
    default: return ICON_FA_FILM;
    }
}

const char* trackHelp(TrackType type) {
    switch (type) {
    case TrackType::Transform: return "Keys of the target's position, rotation and scale";
    case TrackType::Animation: return "Clips of the target's skinned model (its Animator)";
    case TrackType::Audio: return "Sounds started at each clip (2D, or 3D at the target)";
    case TrackType::Camera: return "Shots: the camera looks through each clip's entity";
    case TrackType::Event: return "Markers that call a function of the target's script";
    case TrackType::Activation: return "The target is shown during clips and hidden outside them";
    default: return "";
    }
}

std::string entityName(World& w, Entity e) {
    const Name* n = w.valid(e) ? w.tryGet<Name>(e) : nullptr;
    return n ? n->value : std::string();
}

std::vector<std::string> entityNames(World& w) {
    std::vector<std::string> names;
    for (auto [e, n] : w.view<Name>().each())
        if (!n.value.empty()) names.push_back(n.value);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

const std::vector<std::string>& projectSounds(Editor& ed) {
    State& s = st();
    if (ImGui::GetTime() - s.soundsListed < 5.0) return s.sounds;
    s.soundsListed = ImGui::GetTime();
    s.sounds.clear();
    std::error_code ec;
    const fs::path root(ed.projectDir());
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end && !ec;
         it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name[0] == '.' && it->is_directory()) {
            it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file() && assetKind(name) == AssetKind::Sound)
            s.sounds.push_back(fs::relative(it->path(), root, ec).generic_string());
    }
    std::sort(s.sounds.begin(), s.sounds.end());
    return s.sounds;
}

// A searchable combo over `options`; true when `value` changed (one undo step).
bool pickString(const char* label, std::string& value, const std::vector<std::string>& options, const char* none = nullptr) {
    bool changed = false;
    const std::string preview = value.empty() ? (none ? none : "(none)") : value;
    if (ImGui::BeginCombo(label, preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        State& s = st();
        if (ImGui::IsWindowAppearing()) {
            s.filter[0] = 0;
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", "Search", s.filter, sizeof(s.filter));
        std::string f = s.filter;
        std::transform(f.begin(), f.end(), f.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (none && ImGui::Selectable(none, value.empty())) {
            if (!value.empty()) record(), value.clear(), changed = true;
        }
        for (const std::string& o : options) {
            std::string low = o;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (!f.empty() && low.find(f) == std::string::npos) continue;
            if (ImGui::Selectable(o.c_str(), o == value) && o != value) {
                record();
                value = o;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

// Field helpers that record an undo step (merged while dragging).
bool dragFloat(const char* label, float& v, float speed, float lo, float hi, const char* fmt, const std::string& key) {
    float x = v;
    const bool changed = ImGui::DragFloat(label, &x, speed, lo, hi, fmt);
    if (changed && x != v) {
        record(key);
        v = x;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) endMerge();
    return changed;
}

bool dragVec3(const char* label, vec3& v, float speed, const char* fmt, const std::string& key) {
    vec3 x = v;
    const bool changed = ImGui::DragFloat3(label, &x.x, speed, 0.0f, 0.0f, fmt);
    if (changed && x != v) {
        record(key);
        v = x;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) endMerge();
    return changed;
}

bool checkbox(const char* label, bool& v) {
    bool x = v;
    if (ImGui::Checkbox(label, &x) && x != v) {
        record();
        v = x;
        return true;
    }
    return false;
}

bool inputText(const char* label, std::string& v, const std::string& key) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s", v.c_str());
    if (ImGui::InputText(label, buf, sizeof(buf)) && v != buf) {
        record(key);
        v = buf;
        return true;
    }
    if (ImGui::IsItemDeactivated()) endMerge();
    return false;
}

// The target of a track, in the world being shown.
Entity trackEntity(Editor& ed, const TimelineTrack& t) {
    return t.target.empty() ? kNullEntity : ed.world().findByName(t.target);
}

TransformKey keyFromEntity(Editor& ed, Entity e, float time) {
    TransformKey k;
    k.time = time;
    if (const Transform* tr = ed.world().tryGet<Transform>(e)) {
        k.position = tr->position;
        k.rotation = glm::degrees(glm::eulerAngles(tr->rotation));
        k.scale = tr->scale;
    }
    return k;
}

// Adds (or replaces, on the same frame) a key at the playhead from the target's current
// transform. Returns false when the track has no target in the scene.
bool addKeyAtPlayhead(Editor& ed, int trackIndex) {
    State& s = st();
    if (trackIndex < 0 || trackIndex >= static_cast<int>(s.tl.tracks.size())) return false;
    TimelineTrack& t = s.tl.tracks[static_cast<size_t>(trackIndex)];
    if (t.type != TrackType::Transform || t.locked) return false;
    const Entity e = trackEntity(ed, t);
    if (e == kNullEntity) {
        ed.notify("The track's target '" + t.target + "' is not in the scene", NotifyKind::Warning);
        return false;
    }
    record();
    const float time = snapTime(s.time, true);
    TransformKey k = keyFromEntity(ed, e, time);
    int index = -1;
    for (size_t i = 0; i < t.keys.size(); ++i)
        if (std::abs(t.keys[i].time - time) < 0.5f / std::max(s.tl.frameRate, 1.0f)) index = static_cast<int>(i);
    if (index >= 0) {
        k.interp = t.keys[static_cast<size_t>(index)].interp;
        t.keys[static_cast<size_t>(index)] = k;
    } else {
        t.keys.push_back(k);
        index = static_cast<int>(t.keys.size()) - 1;
    }
    s.sel = {SelKind::Key, trackIndex, index};
    sortTrack(trackIndex);
    return true;
}

// Seconds a new clip lasts: the sound's or animation's length when known.
float naturalLength(Editor& ed, const TimelineTrack& t, const std::string& name) {
    if (t.type == TrackType::Audio && !name.empty()) {
        if (SoundRef snd = ed.app().audio().loadCached(name)) return std::max(snd->durationSeconds(), 0.1f);
    }
    if (t.type == TrackType::Animation && !name.empty()) {
        if (const Model* m = animatedModel(ed, trackEntity(ed, t)))
            if (const AnimationClip* c = m->findAnimation(name)) return std::max(c->duration, 0.1f);
    }
    return 2.0f;
}

void addItemAt(Editor& ed, int trackIndex, float time) {
    State& s = st();
    TimelineTrack& t = s.tl.tracks[static_cast<size_t>(trackIndex)];
    if (t.locked) return;
    time = snapTime(time, s.snap);
    if (t.usesKeys()) {
        const Entity e = trackEntity(ed, t);
        record();
        TransformKey k;
        if (e != kNullEntity) k = keyFromEntity(ed, e, time);
        else if (SampledTransform sm; sampleTransform(t.keys, time, sm)) k.position = sm.position, k.rotation = sm.eulerDegrees, k.scale = sm.scale;
        k.time = time;
        t.keys.push_back(k);
        s.sel = {SelKind::Key, trackIndex, static_cast<int>(t.keys.size()) - 1};
    } else if (t.usesEvents()) {
        record();
        TimelineEvent ev;
        ev.time = time;
        ev.function = "onCue";
        t.events.push_back(ev);
        s.sel = {SelKind::Event, trackIndex, static_cast<int>(t.events.size()) - 1};
    } else {
        record();
        TimelineClip c;
        c.start = time;
        // Defaults from the neighbours: the previous clip's name for Animation / Camera.
        if (!t.clips.empty()) c.name = t.clips.back().name;
        if (t.type == TrackType::Camera) {
            c.fov = t.clips.empty() ? 60.0f : t.clips.back().fov;
            if (c.name.empty() && ed.isSelectedValid()) c.name = entityName(ed.world(), ed.selected());
        }
        if (t.type == TrackType::Activation) c.name = "Active";
        if (t.type == TrackType::Animation && c.name.empty()) {
            if (const Model* m = animatedModel(ed, trackEntity(ed, t)); m && !m->animations.empty()) c.name = m->animations[0].name;
        }
        c.duration = naturalLength(ed, t, c.name);
        t.clips.push_back(c);
        s.sel = {SelKind::Clip, trackIndex, static_cast<int>(t.clips.size()) - 1};
    }
    sortTrack(trackIndex);
    if (s.tl.duration < t.contentEnd()) s.tl.duration = t.contentEnd();
}

void addTrack(Editor& ed, TrackType type) {
    State& s = st();
    record();
    TimelineTrack t;
    t.type = type;
    if (type != TrackType::Camera && ed.isSelectedValid()) t.target = entityName(ed.world(), ed.selected());
    if (type == TrackType::Camera) t.name = "Camera";
    if (type == TrackType::Audio) t.bus = Bus::Sfx;
    s.tl.tracks.push_back(t);
    s.sel = {SelKind::Track, static_cast<int>(s.tl.tracks.size()) - 1, -1};
}

void deleteTrack(int index) {
    State& s = st();
    if (index < 0 || index >= static_cast<int>(s.tl.tracks.size())) return;
    record();
    s.tl.tracks.erase(s.tl.tracks.begin() + index);
    s.sel = {};
}

// --- Preview --------------------------------------------------------------------------

bool previewing(Editor& ed) {
    const State& s = st();
    return s.open && s.preview && !ed.playing();
}

void stopSounds(Editor& ed) {
    State& s = st();
    s.audioPlayback.stopAudio(&ed.app().audio(), 0.05f);
    s.audioTime = -1.0f;
}

// While playing: the CutscenePlayer that plays the open file (or any, if none does).
CutscenePlayer* runningPlayer(Editor& ed, std::string* name) {
    State& s = st();
    CutscenePlayer* found = nullptr;
    for (auto [e, p] : ed.world().view<CutscenePlayer>().each()) {
        if (p.timeline != s.path) continue;
        if (!found || (p.playing() && !found->playing())) {
            found = &p;
            if (name) *name = entityName(ed.world(), e);
        }
    }
    return found;
}

// --- Drawing --------------------------------------------------------------------------

float rulerStep(float pxPerSecond) {
    const float steps[] = {0.05f, 0.1f, 0.2f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 15.0f, 30.0f, 60.0f};
    for (float s : steps)
        if (s * pxPerSecond >= 70.0f) return s;
    return 120.0f;
}

void drawToolbar(Editor& ed, bool editable) {
    State& s = st();
    const bool icons = theme::fonts().icons;
    const theme::Palette& pal = theme::palette();
    auto toggle = [&](const char* icon, const char* text, bool on, const char* tip) {
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, pal.buttonOn);
        const bool clicked = ImGui::Button(icons ? icon : text);
        if (on) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", tip);
        return clicked;
    };

    if (ImGui::Button(icons ? ICON_FA_FILE_CIRCLE_PLUS : "New")) {
        const std::string rel = createTimeline(ed, "cutscenes", "New Timeline");
        if (!rel.empty()) openTimeline(ed, rel);
    }
    ImGui::SetItemTooltip("New timeline in cutscenes/");
    ImGui::SameLine(0, 2);
    if (ImGui::Button(icons ? ICON_FA_FOLDER_OPEN : "Open")) ImGui::OpenPopup("open_timeline");
    ImGui::SetItemTooltip("Open a timeline of the project");
    if (ImGui::BeginPopup("open_timeline")) {
        std::vector<std::string> files;
        std::error_code ec;
        const fs::path root(ed.projectDir());
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end && !ec;
             it.increment(ec)) {
            const std::string n = it->path().filename().string();
            if (it->is_directory() && !n.empty() && n[0] == '.') {
                it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file() && n.size() > std::strlen(kTimelineExtension) &&
                n.compare(n.size() - std::strlen(kTimelineExtension), std::string::npos, kTimelineExtension) == 0)
                files.push_back(fs::relative(it->path(), root, ec).generic_string());
        }
        std::sort(files.begin(), files.end());
        if (files.empty()) ImGui::TextDisabled("No %s files in the project", kTimelineExtension);
        for (const std::string& f : files)
            if (ImGui::Selectable(f.c_str(), f == s.path)) {
                if (timelineDirty()) saveTimeline(ed);
                openTimeline(ed, f);
            }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 2);
    ImGui::BeginDisabled(!s.open || !isDirty());
    if (ImGui::Button(icons ? ICON_FA_FLOPPY_DISK : "Save")) saveTimeline(ed);
    ImGui::SetItemTooltip("Save (Ctrl+S while the Timeline has focus)");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (s.open) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(s.path.c_str());
        if (isDirty()) {
            ImGui::SameLine(0, 4);
            ImGui::TextColored(pal.warn, "*");
        }
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("No timeline open");
        return;
    }

    // Transport.
    ImGui::SameLine(0, 18);
    ImGui::BeginDisabled(ed.playing());
    if (ImGui::Button(icons ? ICON_FA_BACKWARD_STEP : "|<")) {
        s.time = 0.0f;
        stopSounds(ed);
    }
    ImGui::SetItemTooltip("Go to the start (Home)");
    ImGui::SameLine(0, 2);
    if (toggle(s.playing ? ICON_FA_PAUSE : ICON_FA_PLAY, s.playing ? "Pause" : "Play", s.playing, "Play / pause the preview (Space)"))
        playTimelinePreview(!s.playing);
    ImGui::SameLine(0, 2);
    if (ImGui::Button(icons ? ICON_FA_FORWARD_STEP : ">|")) {
        s.time = s.tl.duration;
        s.playing = false;
        stopSounds(ed);
    }
    ImGui::SetItemTooltip("Go to the end (End)");
    ImGui::SameLine(0, 2);
    if (toggle(ICON_FA_REPEAT, "Loop", s.loop, "Loop the preview")) s.loop = !s.loop;
    ImGui::EndDisabled();

    ImGui::SameLine(0, 10);
    ImGui::SetNextItemWidth(80);
    float t = s.time;
    if (ImGui::DragFloat("##time", &t, 0.01f, 0.0f, s.tl.duration, "%.2f s")) {
        s.time = std::clamp(t, 0.0f, s.tl.duration);
        stopSounds(ed);
    }
    ImGui::SetItemTooltip("Playhead (seconds)");
    ImGui::SameLine(0, 4);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("f %d", static_cast<int>(std::round(s.time * s.tl.frameRate)));

    ImGui::SameLine(0, 14);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Length");
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(70);
    ImGui::BeginDisabled(!editable);
    dragFloat("##duration", s.tl.duration, 0.05f, 0.1f, 3600.0f, "%.2f s", "duration");
    ImGui::SetItemTooltip("Where playback ends (or loops)");
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(56);
    dragFloat("##fps", s.tl.frameRate, 0.5f, 1.0f, 240.0f, "%.0f fps", "fps");
    ImGui::SetItemTooltip("Frame rate: snapping and the frame readout");
    ImGui::EndDisabled();

    ImGui::SameLine(0, 14);
    if (toggle(ICON_FA_MAGNET, "Snap", s.snap, "Snap to frames (hold Shift while dragging to move freely)")) s.snap = !s.snap;
    ImGui::SameLine(0, 2);
    if (toggle(s.preview ? ICON_FA_EYE : ICON_FA_EYE_SLASH, "Preview", s.preview,
               "Show the playhead's pose in the viewport (the scene isn't changed)"))
        s.preview = !s.preview;
    ImGui::SameLine(0, 2);
    if (toggle(ICON_FA_VIDEO, "Camera", s.cameraView, "Look through the Camera track in the viewport")) s.cameraView = !s.cameraView;
    ImGui::SameLine(0, 2);
    if (ImGui::Button(icons ? ICON_FA_EXPAND : "Fit")) s.fitRequest = 1;
    ImGui::SetItemTooltip("Fit the whole timeline (Ctrl+wheel zooms, Shift+wheel or middle-drag pans)");

    if (ed.playing()) {
        ImGui::SameLine(0, 14);
        ImGui::AlignTextToFramePadding();
        if (!s.following.empty()) ImGui::TextColored(pal.play, "Following '%s' in the game (read-only)", s.following.c_str());
        else ImGui::TextDisabled("Playing: no CutscenePlayer plays this file");
    }
}

// The track headers and their rows. Returns the height used.
void drawTracks(Editor& ed, bool editable) {
    State& s = st();
    ImGuiIO& io = ImGui::GetIO();
    const bool icons = theme::fonts().icons;
    const float rowH = std::round(ImGui::GetFrameHeight() * 1.35f);
    const float rulerH = ImGui::GetFrameHeight();
    const float headerW = s.headerWidth;
    const ImVec2 avail = ImGui::GetContentRegionAvail();

    // Ruler row (not scrolled vertically).
    const ImVec2 top = ImGui::GetCursorScreenPos();
    const float areaX0 = top.x + headerW;
    const float areaW = std::max(avail.x - headerW, 50.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (s.fitRequest > 0) {
        s.pps = std::clamp((areaW - 24.0f) / std::max(s.tl.duration, 0.5f), 5.0f, 2000.0f);
        s.viewStart = 0.0f;
        s.fitRequest--;
    }
    auto xOf = [&](float t) { return areaX0 + (t - s.viewStart) * s.pps; };
    auto tOf = [&](float x) { return s.viewStart + (x - areaX0) / s.pps; };

    dl->AddRectFilled(ImVec2(top.x, top.y), ImVec2(top.x + avail.x, top.y + rulerH), rgba(0.13f, 0.14f, 0.17f, 1.0f));
    // "+ Track" in the ruler's header cell.
    ImGui::SetCursorScreenPos(ImVec2(top.x + 4.0f, top.y));
    ImGui::BeginDisabled(!editable);
    if (ImGui::SmallButton(icons ? ICON_FA_PLUS "  Track" : "+ Track")) ImGui::OpenPopup("add_track");
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Add a track (bound to the selected entity, if any)");
    if (ImGui::BeginPopup("add_track")) {
        for (int i = 0; i < static_cast<int>(TrackType::Count); ++i) {
            const TrackType type = static_cast<TrackType>(i);
            const std::string label = icons ? std::string(trackIcon(type)) + "  " + trackTypeName(type) : trackTypeName(type);
            if (ImGui::MenuItem(label.c_str())) addTrack(ed, type);
            ImGui::SetItemTooltip("%s", trackHelp(type));
        }
        ImGui::EndPopup();
    }

    // Ruler: ticks, labels, scrub.
    dl->PushClipRect(ImVec2(areaX0, top.y), ImVec2(areaX0 + areaW, top.y + avail.y), true);
    const float step = rulerStep(s.pps);
    const float minor = step / 5.0f;
    const int firstTick = static_cast<int>(std::floor(s.viewStart / minor));
    for (int k = firstTick;; ++k) {
        const float t = static_cast<float>(k) * minor;
        const float x = xOf(t);
        if (x > areaX0 + areaW) break;
        if (t < 0.0f) continue;
        const bool major = k % 5 == 0;
        dl->AddLine(ImVec2(x, top.y + rulerH - (major ? rulerH * 0.45f : rulerH * 0.2f)), ImVec2(x, top.y + rulerH),
                    rgba(1, 1, 1, major ? 0.5f : 0.25f));
        if (major) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%gs", static_cast<double>(std::round(t * 100.0f) / 100.0f));
            dl->AddText(ImVec2(x + 3.0f, top.y + 1.0f), rgba(1, 1, 1, 0.6f), buf);
        }
    }
    dl->PopClipRect();
    ImGui::SetCursorScreenPos(ImVec2(areaX0, top.y));
    ImGui::InvisibleButton("ruler", ImVec2(areaW, rulerH));
    if (ImGui::IsItemActive() && !ed.playing()) {
        s.time = std::clamp(snapTime(tOf(io.MousePos.x), s.snap && !io.KeyShift), 0.0f, s.tl.duration);
        s.playing = false;
        stopSounds(ed);
    }
    ImGui::SetItemTooltip("Click or drag to move the playhead");

    // Tracks (scroll vertically).
    ImGui::SetCursorScreenPos(ImVec2(top.x, top.y + rulerH));
    ImGui::BeginChild("tracks", ImVec2(avail.x, std::max(avail.y - rulerH, rowH)), ImGuiChildFlags_None,
                      io.KeyCtrl || io.KeyShift ? ImGuiWindowFlags_NoScrollWithMouse : 0);
    ImDrawList* tdl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float visibleBottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
    const int count = static_cast<int>(s.tl.tracks.size());

    // Zoom / pan.
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && io.MousePos.x > areaX0) {
        if (io.KeyCtrl && io.MouseWheel != 0.0f) {
            const float mouseT = tOf(io.MousePos.x);
            s.pps = std::clamp(s.pps * std::pow(1.2f, io.MouseWheel), 5.0f, 4000.0f);
            s.viewStart = mouseT - (io.MousePos.x - areaX0) / s.pps;
        } else if (io.KeyShift && (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f)) {
            s.viewStart -= (io.MouseWheel + io.MouseWheelH) * 60.0f / s.pps;
        } else if (io.MouseWheelH != 0.0f) {
            s.viewStart -= io.MouseWheelH * 60.0f / s.pps;
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) s.viewStart -= io.MouseDelta.x / s.pps;
    }
    s.viewStart = std::max(s.viewStart, -0.5f);

    // Background rows + grid.
    const float rowsH = std::max(rowH * static_cast<float>(count), ImGui::GetContentRegionAvail().y);
    tdl->AddRectFilled(ImVec2(areaX0, origin.y), ImVec2(areaX0 + areaW, origin.y + rowsH), rgba(0.08f, 0.085f, 0.10f, 1.0f));
    tdl->PushClipRect(ImVec2(areaX0, origin.y), ImVec2(areaX0 + areaW, origin.y + rowsH), true);
    for (int k = static_cast<int>(std::floor(s.viewStart / step));; ++k) {
        const float x = xOf(static_cast<float>(k) * step);
        if (x > areaX0 + areaW) break;
        tdl->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + rowsH), rgba(1, 1, 1, 0.05f));
    }
    // Past the end: dimmed.
    const float endX = xOf(s.tl.duration);
    tdl->AddRectFilled(ImVec2(std::max(endX, areaX0), origin.y), ImVec2(areaX0 + areaW, origin.y + rowsH), rgba(0, 0, 0, 0.35f));
    tdl->AddLine(ImVec2(endX, origin.y), ImVec2(endX, origin.y + rowsH), rgba(1, 1, 1, 0.35f), 1.5f);
    tdl->PopClipRect();

    if (count == 0) {
        ImGui::SetCursorScreenPos(ImVec2(areaX0 + 12.0f, origin.y + 10.0f));
        ImGui::TextDisabled("No tracks. Select an entity and use \"+ Track\" to animate it.");
    }

    int moveFrom = -1, moveTo = -1, removeTrack = -1, duplicateTrack = -1;
    for (int ti = 0; ti < count; ++ti) {
        TimelineTrack& track = s.tl.tracks[static_cast<size_t>(ti)];
        ImGui::PushID(ti);
        const float y0 = origin.y + rowH * static_cast<float>(ti);
        const float y1 = y0 + rowH;
        if (y1 < ImGui::GetWindowPos().y || y0 > visibleBottom) { // off screen
            ImGui::PopID();
            continue;
        }
        const ImVec4 col = trackColor(track.type);
        const bool trackSelected = s.sel.track == ti;
        const bool rowLocked = track.locked || !editable;
        const Entity target = trackEntity(ed, track);
        const bool needsTarget = track.type == TrackType::Transform || track.type == TrackType::Animation ||
                                 track.type == TrackType::Activation || (track.type == TrackType::Audio && track.spatial);
        const bool missing = track.type != TrackType::Camera && ((needsTarget && track.target.empty()) || (!track.target.empty() && target == kNullEntity));

        // --- Header ---
        tdl->AddRectFilled(ImVec2(origin.x, y0), ImVec2(areaX0 - 1.0f, y1 - 1.0f),
                           trackSelected ? rgba(0.22f, 0.30f, 0.45f, 1.0f) : rgba(0.15f, 0.155f, 0.18f, 1.0f));
        tdl->AddRectFilled(ImVec2(origin.x, y0), ImVec2(origin.x + 3.0f, y1 - 1.0f), theme::u32(col));
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y0));
        const ImGuiStyle& style = ImGui::GetStyle();
        const float smallW = ImGui::CalcTextSize(ICON_FA_EYE_SLASH).x + style.FramePadding.x * 2.0f; // the widest of the toggles
        const float buttonsW = smallW * 2.0f + 2.0f + 6.0f;
        ImGui::SetNextItemAllowOverlap(); // the rename box
        ImGui::InvisibleButton("header", ImVec2(headerW - buttonsW, rowH - 1.0f));
        if (ImGui::IsItemClicked()) s.sel = {SelKind::Track, ti, -1};
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && target != kNullEntity) {
            ed.select(target);
            ed.focus(target);
        }
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("SD_TIMELINE_TRACK", &ti, sizeof(int));
            ImGui::TextUnformatted(track.label().c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("SD_TIMELINE_TRACK")) {
                moveFrom = *static_cast<const int*>(p->Data);
                moveTo = ti;
            }
            // An entity dragged from the hierarchy retargets the track.
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("SD_ENTITIES")) {
                (void)p;
                if (ed.isSelectedValid() && editable && !track.locked) {
                    record();
                    track.target = entityName(ed.world(), ed.selected());
                }
            }
            ImGui::EndDragDropTarget();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s track%s%s\n%s\nDouble-click to select the target; drag to reorder", trackTypeName(track.type),
                              track.target.empty() ? "" : "\nTarget: ", track.target.c_str(), trackHelp(track.type));
        }
        if (ImGui::BeginPopupContextItem("track_menu")) {
            s.sel = {SelKind::Track, ti, -1};
            ImGui::BeginDisabled(!editable);
            if (ImGui::MenuItem("Rename")) {
                s.renameTrack = ti;
                std::snprintf(s.renameBuf, sizeof(s.renameBuf), "%s", track.name.c_str());
            }
            if (track.type == TrackType::Transform && ImGui::MenuItem("Add Key at Playhead", "K")) addKeyAtPlayhead(ed, ti);
            if (!track.usesKeys() && ImGui::MenuItem(track.usesEvents() ? "Add Event at Playhead" : "Add Clip at Playhead"))
                addItemAt(ed, ti, s.time);
            if (ed.isSelectedValid() && track.type != TrackType::Camera && ImGui::MenuItem("Target the Selected Entity")) {
                record();
                track.target = entityName(ed.world(), ed.selected());
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate")) duplicateTrack = ti;
            if (ImGui::MenuItem("Move Up", nullptr, false, ti > 0)) moveFrom = ti, moveTo = ti - 1;
            if (ImGui::MenuItem("Move Down", nullptr, false, ti + 1 < count)) moveFrom = ti, moveTo = ti + 1;
            if (ImGui::MenuItem(track.muted ? "Unmute" : "Mute")) record(), track.muted = !track.muted;
            if (ImGui::MenuItem(track.locked ? "Unlock" : "Lock")) record(), track.locked = !track.locked;
            ImGui::Separator();
            if (ImGui::MenuItem("Delete Track")) removeTrack = ti;
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        // Icon + label (or the rename box).
        const float textY = y0 + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
        tdl->AddText(ImVec2(origin.x + 10.0f, textY), theme::u32(col), icons ? trackIcon(track.type) : "*");
        if (s.renameTrack == ti) {
            ImGui::SetCursorScreenPos(ImVec2(origin.x + 30.0f, y0 + (rowH - ImGui::GetFrameHeight()) * 0.5f));
            ImGui::SetNextItemWidth(headerW - 90.0f);
            if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
            if (ImGui::InputText("##rename", s.renameBuf, sizeof(s.renameBuf),
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
                if (track.name != s.renameBuf) record(), track.name = s.renameBuf;
                s.renameTrack = -1;
            } else if (ImGui::IsItemDeactivated()) {
                s.renameTrack = -1;
            }
        } else {
            const std::string label = track.label();
            const ImU32 textCol = track.muted ? rgba(1, 1, 1, 0.35f) : missing ? theme::u32(theme::palette().warn) : rgba(1, 1, 1, 0.9f);
            tdl->PushClipRect(ImVec2(origin.x, y0), ImVec2(areaX0 - buttonsW, y1), true);
            tdl->AddText(ImVec2(origin.x + 30.0f, textY), textCol, label.c_str());
            tdl->PopClipRect();
        }
        // Mute / lock buttons.
        ImGui::SetCursorScreenPos(ImVec2(areaX0 - buttonsW, y0 + (rowH - ImGui::GetFrameHeight()) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::BeginDisabled(!editable);
        if (ImGui::Button(icons ? (track.muted ? ICON_FA_EYE_SLASH "###mute" : ICON_FA_EYE "###mute") : (track.muted ? "m###mute" : "o###mute"),
                          ImVec2(smallW, ImGui::GetFrameHeight())))
            record(), track.muted = !track.muted;
        ImGui::SetItemTooltip(track.muted ? "Muted: skipped when playing. Click to unmute" : "Mute the track");
        ImGui::SameLine(0, 2);
        if (ImGui::Button(icons ? (track.locked ? ICON_FA_LOCK "###lock" : ICON_FA_LOCK_OPEN "###lock") : (track.locked ? "L###lock" : "l###lock"),
                          ImVec2(smallW, ImGui::GetFrameHeight())))
            record(), track.locked = !track.locked;
        ImGui::SetItemTooltip(track.locked ? "Locked: can't be edited. Click to unlock" : "Lock the track");
        ImGui::EndDisabled();
        ImGui::PopStyleColor();

        // --- Row ---
        if (trackSelected) tdl->AddRectFilled(ImVec2(areaX0, y0), ImVec2(areaX0 + areaW, y1), rgba(0.35f, 0.55f, 0.95f, 0.07f));
        tdl->AddLine(ImVec2(origin.x, y1 - 0.5f), ImVec2(areaX0 + areaW, y1 - 0.5f), rgba(1, 1, 1, 0.06f));
        ImGui::SetCursorScreenPos(ImVec2(areaX0, y0));
        ImGui::SetNextItemAllowOverlap(); // the keys / clips / events drawn over it take the mouse first
        ImGui::InvisibleButton("row", ImVec2(areaW, rowH - 1.0f));
        const bool rowHovered = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked()) s.sel = {SelKind::Track, ti, -1};
        if (rowHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !rowLocked) addItemAt(ed, ti, tOf(io.MousePos.x));
        if (rowHovered && !rowLocked)
            ImGui::SetItemTooltip("Double-click to add a %s", track.usesKeys() ? "key" : track.usesEvents() ? "event" : "clip");
        if (ImGui::BeginPopupContextItem("row_menu")) {
            const float at = tOf(ImGui::GetMousePosOnOpeningCurrentPopup().x);
            ImGui::BeginDisabled(rowLocked);
            if (ImGui::MenuItem(track.usesKeys() ? "Add Key Here" : track.usesEvents() ? "Add Event Here" : "Add Clip Here"))
                addItemAt(ed, ti, at);
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        // Drop a sound on an Audio row / an entity on a Camera row: a clip there.
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload); p && !rowLocked && track.type == TrackType::Audio) {
                const std::string asset(static_cast<const char*>(p->Data));
                if (assetKind(asset) == AssetKind::Sound) {
                    addItemAt(ed, ti, tOf(io.MousePos.x));
                    if (TimelineClip* c = s.sel.kind == SelKind::Clip ? &track.clips[static_cast<size_t>(s.sel.item)] : nullptr) {
                        c->name = asset;
                        c->duration = naturalLength(ed, track, asset);
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }

        tdl->PushClipRect(ImVec2(areaX0, y0), ImVec2(areaX0 + areaW, y1), true);
        const float iy0 = y0 + 3.0f, iy1 = y1 - 4.0f, midY = (y0 + y1) * 0.5f;
        if (track.usesKeys()) {
            // Lines between keys show the interpolation.
            for (size_t k = 0; k + 1 < track.keys.size(); ++k) {
                const float xa = xOf(track.keys[k].time), xb = xOf(track.keys[k + 1].time);
                const bool step = track.keys[k].interp == KeyInterp::Step;
                tdl->AddLine(ImVec2(xa, midY), ImVec2(xb, midY), theme::u32(col, step ? 0.25f : 0.55f), step ? 1.0f : 2.0f);
            }
            for (size_t k = 0; k < track.keys.size(); ++k) {
                TransformKey& key = track.keys[k];
                ImGui::PushID(static_cast<int>(k));
                const float x = xOf(key.time);
                const float r = rowH * 0.28f;
                ImGui::SetCursorScreenPos(ImVec2(x - r - 2.0f, iy0));
                ImGui::InvisibleButton("key", ImVec2(2.0f * r + 4.0f, iy1 - iy0));
                const bool sel = s.sel.kind == SelKind::Key && s.sel.track == ti && s.sel.item == static_cast<int>(k);
                if (ImGui::IsItemActivated()) {
                    s.sel = {SelKind::Key, ti, static_cast<int>(k)};
                    s.drag = State::Drag::Key;
                    s.dragFrom = key.time;
                }
                if (ImGui::IsItemActive() && s.drag == State::Drag::Key && !rowLocked &&
                    ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
                    const float v = snapTime(s.dragFrom + ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x / s.pps,
                                             s.snap && !io.KeyShift);
                    if (v != key.time) {
                        record("key/" + std::to_string(ti));
                        key.time = v;
                        sortTrack(ti);
                    }
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                if (ImGui::IsItemDeactivated()) endMerge(), s.drag = State::Drag::None;
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) s.time = key.time;
                if (ImGui::IsItemHovered() && !ImGui::IsItemActive())
                    ImGui::SetTooltip("Key at %.2f s (%s)\npos %.2f %.2f %.2f\nDrag to move; double-click to go there",
                                      static_cast<double>(key.time), keyInterpName(key.interp), static_cast<double>(key.position.x),
                                      static_cast<double>(key.position.y), static_cast<double>(key.position.z));
                if (ImGui::BeginPopupContextItem("key_menu")) {
                    s.sel = {SelKind::Key, ti, static_cast<int>(k)};
                    ImGui::BeginDisabled(rowLocked);
                    for (int m = 0; m < static_cast<int>(KeyInterp::Count); ++m)
                        if (ImGui::MenuItem(keyInterpName(static_cast<KeyInterp>(m)), nullptr, key.interp == static_cast<KeyInterp>(m)))
                            record(), key.interp = static_cast<KeyInterp>(m);
                    ImGui::Separator();
                    if (target != kNullEntity && ImGui::MenuItem("Set from Target")) {
                        record();
                        const KeyInterp interp = key.interp;
                        key = keyFromEntity(ed, target, key.time);
                        key.interp = interp;
                    }
                    if (ImGui::MenuItem("Delete Key", "Del")) {
                        timelineDeleteSelection(ed);
                        ImGui::EndDisabled();
                        ImGui::EndPopup();
                        ImGui::PopID();
                        break;
                    }
                    ImGui::EndDisabled();
                    ImGui::EndPopup();
                }
                // Diamond (a square for Step keys).
                const ImU32 fill = sel ? rgba(1, 1, 1, 1) : theme::u32(col);
                if (key.interp == KeyInterp::Step) tdl->AddRectFilled(ImVec2(x - r * 0.8f, midY - r * 0.8f), ImVec2(x + r * 0.8f, midY + r * 0.8f), fill);
                else tdl->AddQuadFilled(ImVec2(x, midY - r), ImVec2(x + r, midY), ImVec2(x, midY + r), ImVec2(x - r, midY), fill);
                tdl->AddQuad(ImVec2(x, midY - r), ImVec2(x + r, midY), ImVec2(x, midY + r), ImVec2(x - r, midY), rgba(0, 0, 0, 0.6f));
                ImGui::PopID();
            }
        } else if (track.usesEvents()) {
            for (size_t k = 0; k < track.events.size(); ++k) {
                TimelineEvent& ev = track.events[k];
                ImGui::PushID(static_cast<int>(k));
                const float x = xOf(ev.time);
                const float textW = ImGui::CalcTextSize(ev.function.c_str()).x;
                ImGui::SetCursorScreenPos(ImVec2(x - 4.0f, iy0));
                ImGui::InvisibleButton("event", ImVec2(textW + 16.0f, iy1 - iy0));
                const bool sel = s.sel.kind == SelKind::Event && s.sel.track == ti && s.sel.item == static_cast<int>(k);
                if (ImGui::IsItemActivated()) {
                    s.sel = {SelKind::Event, ti, static_cast<int>(k)};
                    s.drag = State::Drag::Event;
                    s.dragFrom = ev.time;
                }
                if (ImGui::IsItemActive() && s.drag == State::Drag::Event && !rowLocked &&
                    ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
                    const float v = snapTime(s.dragFrom + ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x / s.pps,
                                             s.snap && !io.KeyShift);
                    if (v != ev.time) {
                        record("event/" + std::to_string(ti));
                        ev.time = v;
                        sortTrack(ti);
                    }
                }
                if (ImGui::IsItemDeactivated()) endMerge(), s.drag = State::Drag::None;
                if (ImGui::IsItemHovered() && !ImGui::IsItemActive())
                    ImGui::SetTooltip("%.2f s: %s(self, \"%s\") on %s", static_cast<double>(ev.time), ev.function.c_str(), ev.arg.c_str(),
                                      track.target.empty() ? "(no target)" : track.target.c_str());
                const ImU32 c = sel ? rgba(1, 1, 1, 1) : theme::u32(col);
                tdl->AddLine(ImVec2(x, iy0), ImVec2(x, iy1), c, 2.0f);
                tdl->AddTriangleFilled(ImVec2(x, iy0), ImVec2(x + 9.0f, iy0 + 4.5f), ImVec2(x, iy0 + 9.0f), c);
                tdl->AddText(ImVec2(x + 11.0f, midY - ImGui::GetTextLineHeight() * 0.5f + 2.0f), rgba(1, 1, 1, 0.85f), ev.function.c_str());
                ImGui::PopID();
            }
        } else {
            for (size_t k = 0; k < track.clips.size(); ++k) {
                TimelineClip& clip = track.clips[k];
                ImGui::PushID(static_cast<int>(k));
                const float x0 = xOf(clip.start), x1 = std::max(xOf(clip.end()), x0 + 6.0f);
                const float handle = std::min(6.0f, (x1 - x0) * 0.3f);
                const bool sel = s.sel.kind == SelKind::Clip && s.sel.track == ti && s.sel.item == static_cast<int>(k);
                const std::string key = "clip/" + std::to_string(ti);
                auto dragPart = [&](const char* id, float bx0, float bx1, State::Drag kind, float from, float from2) {
                    ImGui::SetCursorScreenPos(ImVec2(bx0, iy0));
                    ImGui::InvisibleButton(id, ImVec2(std::max(bx1 - bx0, 1.0f), iy1 - iy0));
                    if (kind != State::Drag::ClipMove && (ImGui::IsItemHovered() || ImGui::IsItemActive()))
                        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                    if (ImGui::IsItemActivated()) {
                        s.sel = {SelKind::Clip, ti, static_cast<int>(k)};
                        s.drag = kind;
                        s.dragFrom = from;
                        s.dragFrom2 = from2;
                    }
                    bool moved = false;
                    if (ImGui::IsItemActive() && s.drag == kind && !rowLocked && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
                        const float dt = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x / s.pps;
                        const bool snap = s.snap && !io.KeyShift;
                        if (kind == State::Drag::ClipMove) {
                            const float v = snapTime(s.dragFrom + dt, snap);
                            if (v != clip.start) record(key), clip.start = v, moved = true;
                        } else if (kind == State::Drag::ClipStart) {
                            // Trim the start: the end stays.
                            const float end = s.dragFrom + s.dragFrom2;
                            const float v = std::min(snapTime(s.dragFrom + dt, snap), end - 1.0f / std::max(s.tl.frameRate, 1.0f));
                            if (v != clip.start) {
                                record(key);
                                if (track.type == TrackType::Animation) clip.offset = std::max(clip.offset + (v - clip.start) * clip.speed, 0.0f);
                                clip.duration = end - v;
                                clip.start = v;
                                moved = true;
                            }
                        } else {
                            const float v = std::max(snapTime(s.dragFrom2 + s.dragFrom + dt, snap) - s.dragFrom, 1.0f / std::max(s.tl.frameRate, 1.0f));
                            if (v != clip.duration) record(key), clip.duration = v, moved = true;
                        }
                    }
                    if (ImGui::IsItemDeactivated()) {
                        endMerge();
                        s.drag = State::Drag::None;
                        sortTrack(ti);
                    }
                    return moved;
                };
                dragPart("body", x0 + handle, x1 - handle, State::Drag::ClipMove, clip.start, clip.duration);
                const bool bodyHovered = ImGui::IsItemHovered();
                bool contextOpened = false;
                if (ImGui::BeginPopupContextItem("clip_menu")) {
                    contextOpened = true;
                    s.sel = {SelKind::Clip, ti, static_cast<int>(k)};
                    ImGui::BeginDisabled(rowLocked);
                    if (ImGui::MenuItem("Go to Start")) s.time = clip.start;
                    if (ImGui::MenuItem("Duplicate", "Ctrl+D")) timelineDuplicateSelection(ed);
                    if (track.type == TrackType::Audio || track.type == TrackType::Animation) {
                        if (ImGui::MenuItem("Match Length to Source")) record(), clip.duration = naturalLength(ed, track, clip.name);
                    }
                    if (ImGui::MenuItem("Delete Clip", "Del")) timelineDeleteSelection(ed);
                    ImGui::EndDisabled();
                    ImGui::EndPopup();
                }
                if (contextOpened && (s.sel.kind != SelKind::Clip || s.sel.item >= static_cast<int>(track.clips.size()))) {
                    ImGui::PopID();
                    break; // deleted
                }
                if (bodyHovered && !ImGui::IsItemActive()) {
                    ImGui::SetTooltip("%s\n%.2f s to %.2f s\nDrag to move, drag an edge to trim", clip.name.empty() ? "(unnamed)" : clip.name.c_str(),
                                      static_cast<double>(clip.start), static_cast<double>(clip.end()));
                }
                dragPart("start", x0, x0 + handle, State::Drag::ClipStart, clip.start, clip.duration);
                dragPart("end", x1 - handle, x1, State::Drag::ClipEnd, clip.start, clip.duration);

                // Draw.
                tdl->AddRectFilled(ImVec2(x0, iy0), ImVec2(x1, iy1), theme::u32(col, bodyHovered ? 0.55f : 0.42f), 4.0f);
                tdl->AddRectFilled(ImVec2(x0, iy0), ImVec2(x1, iy0 + 3.0f), theme::u32(col, 0.95f), 4.0f, ImDrawFlags_RoundCornersTop);
                // Blends: a ramp at the start (and the end for audio fades).
                if (clip.blendIn > 0.0f && track.type != TrackType::Activation) {
                    const float bx = std::min(xOf(clip.start + clip.blendIn), x1);
                    tdl->AddTriangleFilled(ImVec2(x0, iy1), ImVec2(bx, iy0 + 3.0f), ImVec2(x0, iy0 + 3.0f), rgba(0, 0, 0, 0.25f));
                }
                if (track.type == TrackType::Audio && clip.blendOut > 0.0f) {
                    const float bx = std::max(xOf(clip.end() - clip.blendOut), x0);
                    tdl->AddTriangleFilled(ImVec2(bx, iy0 + 3.0f), ImVec2(x1, iy1), ImVec2(x1, iy0 + 3.0f), rgba(0, 0, 0, 0.25f));
                }
                if (sel) tdl->AddRect(ImVec2(x0 - 1, iy0 - 1), ImVec2(x1 + 1, iy1 + 1), rgba(1, 1, 1, 0.95f), 4.0f, 0, 2.0f);
                std::string label = clip.name;
                if (track.type == TrackType::Audio) label = fs::path(label).filename().string();
                if (track.type == TrackType::Camera) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "  %.0f\xC2\xB0", static_cast<double>(clip.fov));
                    label += buf;
                }
                if (track.type == TrackType::Animation && clip.loop && icons) label = std::string(ICON_FA_REPEAT " ") + label;
                tdl->PushClipRect(ImVec2(std::max(x0, areaX0), iy0), ImVec2(std::min(x1, areaX0 + areaW), iy1), true);
                tdl->AddText(ImVec2(std::max(x0, areaX0) + 6.0f, midY - ImGui::GetTextLineHeight() * 0.5f + 1.0f), rgba(1, 1, 1, 0.95f),
                             label.c_str());
                tdl->PopClipRect();
                ImGui::PopID();
            }
        }
        tdl->PopClipRect();
        ImGui::PopID();
    }

    // Playhead.
    {
        const float x = xOf(s.time);
        if (x >= areaX0 && x <= areaX0 + areaW) {
            const ImU32 c = ed.playing() ? theme::u32(theme::palette().play) : rgba(1.0f, 0.35f, 0.3f, 0.95f);
            tdl->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + rowsH), c, 2.0f);
            dl->AddTriangleFilled(ImVec2(x - 6.0f, top.y + rulerH - 8.0f), ImVec2(x + 6.0f, top.y + rulerH - 8.0f), ImVec2(x, top.y + rulerH), c);
        }
    }

    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(avail.x, rowH * static_cast<float>(count) + 4.0f));
    ImGui::EndChild();

    if (moveFrom >= 0 && moveTo >= 0 && moveFrom != moveTo && editable) {
        record();
        TimelineTrack t = std::move(s.tl.tracks[static_cast<size_t>(moveFrom)]);
        s.tl.tracks.erase(s.tl.tracks.begin() + moveFrom);
        s.tl.tracks.insert(s.tl.tracks.begin() + moveTo, std::move(t));
        s.sel = {SelKind::Track, moveTo, -1};
    }
    if (duplicateTrack >= 0) {
        record();
        TimelineTrack copy = s.tl.tracks[static_cast<size_t>(duplicateTrack)];
        s.tl.tracks.insert(s.tl.tracks.begin() + duplicateTrack + 1, std::move(copy));
        s.sel = {SelKind::Track, duplicateTrack + 1, -1};
    }
    if (removeTrack >= 0) deleteTrack(removeTrack);
}

void drawDetails(Editor& ed, bool editable) {
    State& s = st();
    const bool icons = theme::fonts().icons;
    fixSelection();
    TimelineTrack* t = selTrack();
    if (!t) {
        ImGui::TextDisabled("Timeline");
        ImGui::Separator();
        ImGui::BeginDisabled(!editable);
        ImGui::TextUnformatted("Notes");
        std::string notes = s.tl.notes;
        char buf[1024];
        std::snprintf(buf, sizeof(buf), "%s", notes.c_str());
        if (ImGui::InputTextMultiline("##notes", buf, sizeof(buf), ImVec2(-1, ImGui::GetTextLineHeight() * 5)) && notes != buf) {
            record("notes");
            s.tl.notes = buf;
        }
        if (ImGui::IsItemDeactivated()) endMerge();
        ImGui::EndDisabled();
        ImGui::Spacing();
        ImGui::TextWrapped("%zu tracks, %.2f s. Select a track, key, clip or event to edit it. Add a CutscenePlayer to an "
                           "entity to play this file in the game.",
                           s.tl.tracks.size(), static_cast<double>(s.tl.duration));
        return;
    }
    const int ti = s.sel.track;
    const bool locked = t->locked || !editable;
    ImGui::PushID("details");
    ImGui::TextColored(trackColor(t->type), "%s %s", icons ? trackIcon(t->type) : "", trackTypeName(t->type));
    ImGui::SameLine();
    ImGui::TextDisabled("track %d", ti + 1);
    ImGui::Separator();
    ImGui::BeginDisabled(locked);
    ImGui::PushItemWidth(-1);
    auto row = [](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(ImGui::GetFontSize() * 5.2f);
        ImGui::SetNextItemWidth(-1);
    };
    const std::vector<std::string> names = entityNames(ed.world());

    if (s.sel.kind == SelKind::Track) {
        row("Name");
        inputText("##name", t->name, "track/name");
        if (t->type != TrackType::Camera) {
            row("Target");
            pickString("##target", t->target, names, "(none)");
            if (t->type != TrackType::Camera && ed.isSelectedValid()) {
                ImGui::Dummy(ImVec2(ImGui::GetFontSize() * 4.9f, 0));
                ImGui::SameLine();
                if (ImGui::SmallButton("Use Selected Entity")) {
                    record();
                    t->target = entityName(ed.world(), ed.selected());
                }
            }
            if (!t->target.empty() && trackEntity(ed, *t) == kNullEntity)
                ImGui::TextColored(theme::palette().warn, "No entity named '%s' in this scene", t->target.c_str());
        }
        if (t->type == TrackType::Audio) {
            row("Bus");
            int bus = static_cast<int>(t->bus);
            const char* buses[] = {"Master", "Music", "Ambience", "Sfx", "Voice"};
            if (ImGui::Combo("##bus", &bus, buses, kBusCount) && bus != static_cast<int>(t->bus)) record(), t->bus = static_cast<Bus>(bus);
            row("3D");
            checkbox("At the target##spatial", t->spatial);
        }
        row("Muted");
        checkbox("##muted", t->muted);
        ImGui::EndDisabled();
        row("Locked");
        ImGui::BeginDisabled(!editable);
        checkbox("##locked", t->locked);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(locked);
        ImGui::Spacing();
        ImGui::TextWrapped("%s.", trackHelp(t->type));
        if (t->type == TrackType::Transform) {
            ImGui::Spacing();
            if (ImGui::Button(icons ? ICON_FA_DIAMOND "  Key at Playhead (K)" : "Key at Playhead (K)")) addKeyAtPlayhead(ed, ti);
            ImGui::SetItemTooltip("Adds a key from the target's current transform (move it first; the preview pose is only drawn)");
        } else {
            ImGui::Spacing();
            if (ImGui::Button(t->usesEvents() ? "Add Event at Playhead" : "Add Clip at Playhead")) addItemAt(ed, ti, s.time);
        }
        ImGui::Spacing();
        if (ImGui::Button(icons ? ICON_FA_TRASH_CAN "  Delete Track" : "Delete Track")) deleteTrack(ti);
    } else if (s.sel.kind == SelKind::Key) {
        TransformKey& k = t->keys[static_cast<size_t>(s.sel.item)];
        const std::string mk = "key/" + std::to_string(ti) + "/" + std::to_string(s.sel.item) + "/";
        row("Time");
        if (dragFloat("##time", k.time, 0.01f, 0.0f, 3600.0f, "%.3f s", mk + "time")) sortTrack(ti);
        row("Position");
        dragVec3("##pos", k.position, 0.01f, "%.3f", mk + "pos");
        row("Rotation");
        dragVec3("##rot", k.rotation, 0.5f, "%.1f\xC2\xB0", mk + "rot");
        row("Scale");
        dragVec3("##scale", k.scale, 0.01f, "%.3f", mk + "scale");
        row("To next");
        int interp = static_cast<int>(k.interp);
        const char* interps[] = {"Smooth", "Linear", "Ease In Out", "Step"};
        if (ImGui::Combo("##interp", &interp, interps, static_cast<int>(KeyInterp::Count)) && interp != static_cast<int>(k.interp))
            record(), k.interp = static_cast<KeyInterp>(interp);
        ImGui::SetItemTooltip("How the value moves from this key to the next one");
        ImGui::Spacing();
        const Entity target = trackEntity(ed, *t);
        ImGui::BeginDisabled(target == kNullEntity);
        if (ImGui::Button("Set from Target")) {
            record();
            const KeyInterp keep = k.interp;
            k = keyFromEntity(ed, target, k.time);
            k.interp = keep;
        }
        ImGui::SetItemTooltip("Copy the target's current transform into this key");
        ImGui::SameLine();
        if (ImGui::Button("Apply to Target") && !ed.playing()) {
            ed.recordUndo("Apply Timeline Key");
            Transform& tr = ed.world().get<Transform>(target);
            tr.position = k.position;
            tr.rotation = glm::normalize(math::fromEuler(glm::radians(k.rotation)));
            tr.scale = k.scale;
            ed.markDirty();
        }
        ImGui::SetItemTooltip("Move the target in the scene to this key (an undo step of the scene)");
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Go to")) s.time = k.time;
    } else if (s.sel.kind == SelKind::Clip) {
        TimelineClip& c = t->clips[static_cast<size_t>(s.sel.item)];
        const std::string mk = "clip/" + std::to_string(ti) + "/" + std::to_string(s.sel.item) + "/";
        switch (t->type) {
        case TrackType::Animation: {
            row("Clip");
            std::vector<std::string> clips;
            if (const Model* m = animatedModel(ed, trackEntity(ed, *t)))
                for (const AnimationClip& a : m->animations) clips.push_back(a.name);
            if (clips.empty()) inputText("##clip", c.name, mk + "name");
            else pickString("##clip", c.name, clips);
            break;
        }
        case TrackType::Audio: {
            row("Sound");
            pickString("##sound", c.name, projectSounds(ed));
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload)) {
                    const std::string asset(static_cast<const char*>(p->Data));
                    if (assetKind(asset) == AssetKind::Sound) record(), c.name = asset;
                }
                ImGui::EndDragDropTarget();
            }
            break;
        }
        case TrackType::Camera:
            row("Camera");
            pickString("##camera", c.name, names);
            ImGui::SetItemTooltip("The entity whose position and rotation the camera takes (looking down its -Z)");
            break;
        default:
            row("Label");
            inputText("##label", c.name, mk + "name");
            break;
        }
        row("Start");
        if (dragFloat("##start", c.start, 0.01f, 0.0f, 3600.0f, "%.3f s", mk + "start")) sortTrack(ti);
        row("Length");
        dragFloat("##duration", c.duration, 0.01f, 0.01f, 3600.0f, "%.3f s", mk + "duration");
        if (t->type == TrackType::Animation) {
            row("Speed");
            dragFloat("##speed", c.speed, 0.01f, -10.0f, 10.0f, "%.2fx", mk + "speed");
            row("Offset");
            dragFloat("##offset", c.offset, 0.01f, 0.0f, 3600.0f, "%.3f s", mk + "offset");
            ImGui::SetItemTooltip("Seconds into the animation at the clip's start");
            row("Blend in");
            dragFloat("##blend", c.blendIn, 0.01f, 0.0f, 10.0f, "%.2f s", mk + "blend");
            ImGui::SetItemTooltip("Cross-fade from what played before");
            row("Loop");
            checkbox("##loop", c.loop);
        } else if (t->type == TrackType::Audio) {
            row("Volume");
            dragFloat("##volume", c.volume, 0.01f, 0.0f, 4.0f, "%.2f", mk + "volume");
            row("Pitch");
            dragFloat("##pitch", c.speed, 0.01f, 0.1f, 4.0f, "%.2f", mk + "pitch");
            row("Fade in");
            dragFloat("##fadein", c.blendIn, 0.01f, 0.0f, 30.0f, "%.2f s", mk + "fadein");
            row("Fade out");
            dragFloat("##fadeout", c.blendOut, 0.01f, 0.0f, 30.0f, "%.2f s", mk + "fadeout");
            ImGui::TextDisabled("Sounds start at the clip start only (not mid-clip).");
        } else if (t->type == TrackType::Camera) {
            row("FOV");
            dragFloat("##fov", c.fov, 0.2f, 5.0f, 150.0f, "%.1f\xC2\xB0", mk + "fov");
            row("Blend in");
            dragFloat("##blend", c.blendIn, 0.01f, 0.0f, 30.0f, "%.2f s", mk + "blend");
            ImGui::SetItemTooltip("Glide from the previous shot over this long (0 = cut)");
            if (ed.isSelectedValid() && !ed.playing()) {
                if (ImGui::Button("Use Selected Entity")) record(), c.name = entityName(ed.world(), ed.selected());
            }
        }
        ImGui::Spacing();
        if (ImGui::Button("Go to Start")) s.time = c.start;
        ImGui::SameLine();
        if (ImGui::Button(icons ? ICON_FA_TRASH_CAN "  Delete" : "Delete")) timelineDeleteSelection(ed);
    } else if (s.sel.kind == SelKind::Event) {
        TimelineEvent& ev = t->events[static_cast<size_t>(s.sel.item)];
        const std::string mk = "event/" + std::to_string(ti) + "/" + std::to_string(s.sel.item) + "/";
        row("Time");
        if (dragFloat("##time", ev.time, 0.01f, 0.0f, 3600.0f, "%.3f s", mk + "time")) sortTrack(ti);
        row("Function");
        inputText("##fn", ev.function, mk + "fn");
        row("Argument");
        inputText("##arg", ev.arg, mk + "arg");
        ImGui::Spacing();
        ImGui::TextWrapped("Calls %s(self, \"%s\") on the script of '%s' (and the CutscenePlayer's onEvent in C++). Events don't "
                           "fire in the edit-mode preview.",
                           ev.function.c_str(), ev.arg.c_str(), t->target.empty() ? "(no target)" : t->target.c_str());
        if (ImGui::Button(icons ? ICON_FA_TRASH_CAN "  Delete" : "Delete")) timelineDeleteSelection(ed);
    }
    ImGui::PopItemWidth();
    ImGui::EndDisabled();
    ImGui::PopID();
}

void handleKeys(Editor& ed, bool editable) {
    State& s = st();
    if (!s.focused || ImGui::GetIO().WantTextInput) return;
    if (!ed.playing()) {
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) playTimelinePreview(!s.playing);
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) s.time = 0.0f, stopSounds(ed);
        if (ImGui::IsKeyPressed(ImGuiKey_End, false)) s.time = s.tl.duration, s.playing = false, stopSounds(ed);
        const float frame = 1.0f / std::max(s.tl.frameRate, 1.0f);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) s.time = std::max(0.0f, snapToFrame(s.time, s.tl.frameRate) - frame), s.playing = false;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            s.time = std::min(s.tl.duration, snapToFrame(s.time, s.tl.frameRate) + frame), s.playing = false;
    }
    if (editable && ImGui::IsKeyPressed(ImGuiKey_K, false)) {
        // K: a key on the selected Transform track, else on the first one targeting the selected entity.
        int track = -1;
        if (TimelineTrack* t = selTrack(); t && t->type == TrackType::Transform) track = s.sel.track;
        if (track < 0 && ed.isSelectedValid()) {
            const std::string name = entityName(ed.world(), ed.selected());
            for (size_t i = 0; i < s.tl.tracks.size(); ++i)
                if (s.tl.tracks[i].type == TrackType::Transform && s.tl.tracks[i].target == name) track = static_cast<int>(i);
            if (track < 0 && !name.empty()) {
                addTrack(ed, TrackType::Transform);
                track = static_cast<int>(s.tl.tracks.size()) - 1;
            }
        }
        if (track >= 0) addKeyAtPlayhead(ed, track);
    }
    if (editable && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) timelineDeleteSelection(ed);
}

} // namespace

// --- Public -------------------------------------------------------------------------------

bool openTimeline(Editor& ed, const std::string& path) {
    State& s = st();
    const std::string rel = ed.assetRelative(path).empty() ? path : ed.assetRelative(path);
    Timeline tl;
    std::string error;
    if (!tl.load(ed.assetAbsolute(rel), &error) && tl.tracks.empty()) {
        ed.notify("Can't open " + rel + ": " + error, NotifyKind::Error);
        SD_WARN("Timeline: {}", error);
        return false;
    }
    if (!error.empty()) SD_WARN("Timeline '{}': {}", rel, error);
    stopSounds(ed);
    s.open = true;
    s.path = rel;
    s.tl = std::move(tl);
    s.savedText = toText(s.tl);
    s.undo.clear();
    s.redo.clear();
    s.mergeKey.clear();
    s.sel = {};
    s.time = 0.0f;
    s.playing = false;
    s.fitRequest = 3;
    panels().timeline = true;
    ImGui::SetWindowFocus(kTimelineWindow);
    return true;
}

std::string createTimeline(Editor& ed, const std::string& folder, const std::string& name) {
    const fs::path dir = fs::path(ed.assetAbsolute(folder.empty() ? std::string("cutscenes") : folder));
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::string file;
    for (int i = 0; i < 1000; ++i) {
        file = name + (i ? " " + std::to_string(i + 1) : std::string()) + kTimelineExtension;
        if (!fs::exists(dir / file)) break;
    }
    Timeline tl;
    tl.duration = 5.0f;
    if (!tl.save(dir / file)) {
        ed.notify("Can't write " + (dir / file).string(), NotifyKind::Error);
        return {};
    }
    return ed.assetRelative((dir / file).generic_string());
}

bool saveTimeline(Editor& ed) {
    State& s = st();
    if (!s.open) return false;
    s.tl.sort();
    if (!s.tl.save(ed.assetAbsolute(s.path))) {
        ed.notify("Can't save " + s.path, NotifyKind::Error);
        return false;
    }
    s.savedText = toText(s.tl);
    ed.notify("Saved " + s.path, NotifyKind::Success);
    return true;
}

bool timelineDirty() { return isDirty(); }
const std::string& timelinePath() { return st().path; }
bool timelineHasFocus() { return st().focused && st().open; }
bool timelineCanUndo() { return !st().undo.empty(); }
bool timelineCanRedo() { return !st().redo.empty(); }

void timelineUndo(Editor& ed) {
    (void)ed;
    State& s = st();
    if (s.undo.empty()) return;
    Json now;
    toJson(s.tl, now);
    s.redo.push_back(std::move(now));
    fromJson(s.undo.back(), s.tl);
    s.undo.pop_back();
    s.mergeKey.clear();
    fixSelection();
}

void timelineRedo(Editor& ed) {
    (void)ed;
    State& s = st();
    if (s.redo.empty()) return;
    Json now;
    toJson(s.tl, now);
    s.undo.push_back(std::move(now));
    fromJson(s.redo.back(), s.tl);
    s.redo.pop_back();
    s.mergeKey.clear();
    fixSelection();
}

void timelineDeleteSelection(Editor& ed) {
    (void)ed;
    State& s = st();
    TimelineTrack* t = selTrack();
    if (!t || ed.playing() || t->locked) return;
    const size_t i = static_cast<size_t>(std::max(s.sel.item, 0));
    switch (s.sel.kind) {
    case SelKind::Track: deleteTrack(s.sel.track); return;
    case SelKind::Key:
        if (i < t->keys.size()) record(), t->keys.erase(t->keys.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    case SelKind::Clip:
        if (i < t->clips.size()) record(), t->clips.erase(t->clips.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    case SelKind::Event:
        if (i < t->events.size()) record(), t->events.erase(t->events.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    default: return;
    }
    s.sel = {SelKind::Track, s.sel.track, -1};
}

void timelineDuplicateSelection(Editor& ed) {
    State& s = st();
    TimelineTrack* t = selTrack();
    if (!t || ed.playing() || t->locked) return;
    const size_t i = static_cast<size_t>(std::max(s.sel.item, 0));
    // The copy goes right after the original (at the playhead for keys and events).
    switch (s.sel.kind) {
    case SelKind::Track: {
        record();
        TimelineTrack copy = *t;
        s.tl.tracks.insert(s.tl.tracks.begin() + s.sel.track + 1, std::move(copy));
        s.sel = {SelKind::Track, s.sel.track + 1, -1};
        return;
    }
    case SelKind::Key:
        if (i < t->keys.size()) {
            record();
            TransformKey k = t->keys[i];
            k.time = snapTime(s.time != k.time ? s.time : k.time + 1.0f, true);
            t->keys.push_back(k);
            s.sel.item = static_cast<int>(t->keys.size()) - 1;
        }
        break;
    case SelKind::Clip:
        if (i < t->clips.size()) {
            record();
            TimelineClip c = t->clips[i];
            c.start = c.end();
            t->clips.push_back(c);
            s.sel.item = static_cast<int>(t->clips.size()) - 1;
        }
        break;
    case SelKind::Event:
        if (i < t->events.size()) {
            record();
            TimelineEvent e = t->events[i];
            e.time = snapTime(s.time != e.time ? s.time : e.time + 0.5f, true);
            t->events.push_back(e);
            s.sel.item = static_cast<int>(t->events.size()) - 1;
        }
        break;
    default: return;
    }
    sortTrack(s.sel.track);
}

void setTimelineTime(float seconds) {
    State& s = st();
    s.time = std::clamp(seconds, 0.0f, std::max(s.tl.duration, 0.0f));
}
float timelineTime() { return st().time; }
void setTimelineCameraView(bool on) { st().cameraView = on; }

void playTimelinePreview(bool play) {
    State& s = st();
    if (!s.open) return;
    if (play && s.time >= s.tl.duration - 1e-4f) s.time = 0.0f;
    s.playing = play;
    s.audioTime = -1.0f;
}

void updateTimelinePanel(Editor& ed, float dt) {
    State& s = st();
    if (!s.open) return;
    if (ed.playing()) {
        // Follow the running cutscene.
        s.playing = false;
        stopSounds(ed);
        s.following.clear();
        if (CutscenePlayer* p = runningPlayer(ed, &s.following)) s.time = p->time();
        s.cameraValid = false;
        return;
    }
    s.following.clear();
    Audio& audio = ed.app().audio();
    if (s.playing) {
        const float from = s.time;
        s.time += dt;
        if (s.time >= s.tl.duration) {
            if (s.loop && s.tl.duration > 0.0f) {
                // Sounds up to the end, then from the start.
                TimelineTargets targets{.world = &ed.world(), .audio = &audio, .fireEvents = false, .trackMask = 1u << static_cast<u32>(TrackType::Audio)};
                s.audioPlayback.evaluate(s.tl, s.audioTime < 0.0f ? from : s.audioTime, s.tl.duration + 1e-4f, targets, false);
                s.time = std::fmod(s.time, s.tl.duration);
                s.audioTime = 0.0f;
            } else {
                s.time = s.tl.duration;
                s.playing = false;
            }
        }
        if (s.playing) {
            TimelineTargets targets{.world = &ed.world(), .audio = &audio, .fireEvents = false, .trackMask = 1u << static_cast<u32>(TrackType::Audio)};
            const float audioFrom = s.audioTime < 0.0f ? from : s.audioTime;
            s.audioPlayback.evaluate(s.tl, audioFrom, s.time, targets, s.audioTime < 0.0f && from > 0.0f && false);
            s.audioTime = s.time;
        } else {
            stopSounds(ed);
        }
    } else if (s.audioTime >= 0.0f) {
        stopSounds(ed);
    }
    // The Camera track's view at the playhead.
    s.cameraValid = false;
    if (s.preview && s.cameraView) {
        s.camera = ed.viewport().camera; // near / far of the editor camera
        TimelineTargets targets{.world = &ed.world(), .camera = &s.camera, .fireEvents = false,
                                .trackMask = 1u << static_cast<u32>(TrackType::Camera)};
        s.cameraPlayback.bind(s.tl, ed.world());
        s.cameraPlayback.evaluate(s.tl, s.time, s.time, targets, true);
        s.cameraValid = s.cameraPlayback.cameraActive();
    }
}

const Camera* timelineViewCamera(Editor& ed) {
    const State& s = st();
    return previewing(ed) && s.cameraView && s.cameraValid ? &s.camera : nullptr;
}

void applyTimelinePreview(Editor& ed, bool on) {
    State& s = st();
    World& w = ed.world();
    if (!on) {
        if (!s.applied) return;
        // Restore in reverse, so an entity saved twice ends with its first state.
        for (auto it = s.saved.rbegin(); it != s.saved.rend(); ++it) {
            const SavedEntity& sv = *it;
            if (!w.valid(sv.e)) continue;
            if (Transform* t = w.tryGet<Transform>(sv.e)) *t = sv.transform;
            if (!sv.hadAnimator) {
                if (w.has<Animator>(sv.e)) w.remove<Animator>(sv.e);
            } else if (sv.animator) {
                if (Animator* a = w.tryGet<Animator>(sv.e)) *a = *sv.animator;
            }
            if (auto* m = w.tryGet<MeshRenderer>(sv.e)) m->visible = sv.meshVisible;
            if (auto* m = w.tryGet<ModelRenderer>(sv.e)) m->visible = sv.modelVisible;
            if (auto* l = w.tryGet<PointLightComponent>(sv.e)) l->enabled = sv.lightEnabled;
            if (auto* c = w.tryGet<Collider>(sv.e)) c->enabled = sv.colliderEnabled;
        }
        s.saved.clear();
        s.applied = false;
        return;
    }
    if (!previewing(ed) || s.tl.tracks.empty()) return;
    s.renderPlayback.bind(s.tl, w);
    s.saved.clear();
    for (size_t i = 0; i < s.tl.tracks.size(); ++i) {
        const Entity e = s.renderPlayback.boundEntity(i);
        if (e == kNullEntity || !w.valid(e) || s.tl.tracks[i].muted) continue;
        SavedEntity sv;
        sv.e = e;
        if (const Transform* t = w.tryGet<Transform>(e)) sv.transform = *t;
        sv.hadAnimator = w.has<Animator>(e);
        if (sv.hadAnimator && s.tl.tracks[i].type == TrackType::Animation) sv.animator = w.get<Animator>(e);
        if (auto* m = w.tryGet<MeshRenderer>(e)) sv.meshVisible = m->visible;
        if (auto* m = w.tryGet<ModelRenderer>(e)) sv.modelVisible = m->visible;
        if (auto* l = w.tryGet<PointLightComponent>(e)) sv.lightEnabled = l->enabled;
        if (auto* c = w.tryGet<Collider>(e)) sv.colliderEnabled = c->enabled;
        s.saved.push_back(std::move(sv));
    }
    TimelineTargets targets{.world = &w, .fireEvents = false,
                            .trackMask = ~((1u << static_cast<u32>(TrackType::Audio)) | (1u << static_cast<u32>(TrackType::Camera)) |
                                           (1u << static_cast<u32>(TrackType::Event)))};
    // Just before the end when parked there, so clips that end at the end still show.
    const float t = s.time >= s.tl.duration ? std::max(s.tl.duration - 1e-4f, 0.0f) : s.time;
    s.renderPlayback.evaluate(s.tl, t, t, targets, true);
    s.applied = true;
}

void drawTimelinePanel(Editor& ed) {
    State& s = st();
    bool& open = panels().timeline;
    if (!open) {
        s.focused = false;
        if (s.playing) s.playing = false, stopSounds(ed);
        return;
    }
    // First time: docked with the Console (the bottom row).
    if (ImGuiWindow* console = ImGui::FindWindowByName(kConsoleWindow); console && console->DockId &&
        !ImGui::FindWindowSettingsByID(ImHashStr(kTimelineWindow)))
        ImGui::SetNextWindowDockID(console->DockId, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(900, 320), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kTimelineWindow, &open)) {
        s.focused = false;
        ImGui::End();
        return;
    }
    s.focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const bool editable = s.open && !ed.playing();

    drawToolbar(ed, editable);
    if (!s.open) {
        ImGui::Spacing();
        ImGui::TextWrapped("A timeline lays out keys, animation clips, sounds, camera shots and script events of a cutscene "
                           "on one time axis. Create one with the New button (or Assets > New > New Timeline), or double-click "
                           "a .timeline.json file in the Assets panel.");
        ImGui::End();
        return;
    }
    ImGui::Separator();

    const float detailsW = std::min(ImGui::GetFontSize() * 20.0f, ImGui::GetContentRegionAvail().x * 0.4f);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::BeginChild("timeline_main", ImVec2(avail.x - detailsW - ImGui::GetStyle().ItemSpacing.x, avail.y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawTracks(ed, editable);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("timeline_details", ImVec2(detailsW, avail.y), ImGuiChildFlags_Borders);
    drawDetails(ed, editable);
    ImGui::EndChild();

    handleKeys(ed, editable);
    ImGui::End();
}

void registerTimelineCommands(CommandRegistry& r) {
    auto openTl = [](Editor&) { return st().open; };
    r.add({.id = "window.timeline", .label = "Show Timeline", .category = "Window", .icon = ICON_FA_FILM,
           .run = [](Editor&) {
               panels().timeline = true;
               ImGui::SetWindowFocus(kTimelineWindow);
           },
           .checked = [](Editor&) { return panels().timeline; }});
    r.add({.id = "timeline.new", .label = "New Timeline", .category = "Timeline", .icon = ICON_FA_FILE_CIRCLE_PLUS,
           .run = [](Editor& ed) {
               const std::string rel = createTimeline(ed, "cutscenes", "New Timeline");
               if (!rel.empty()) openTimeline(ed, rel);
           },
           .enabled = [](Editor& ed) { return !ed.playing(); }});
    r.add({.id = "timeline.save", .label = "Save Timeline", .category = "Timeline", .icon = ICON_FA_FLOPPY_DISK,
           .run = [](Editor& ed) { saveTimeline(ed); }, .enabled = openTl});
    r.add({.id = "timeline.play", .label = "Play / Pause Timeline Preview", .category = "Timeline", .icon = ICON_FA_PLAY,
           .run = [](Editor&) { playTimelinePreview(!st().playing); },
           .enabled = [](Editor& ed) { return st().open && !ed.playing(); }, .checked = [](Editor&) { return st().playing; }});
    r.add({.id = "timeline.addKey", .label = "Add Timeline Key for Selection", .category = "Timeline", .icon = ICON_FA_DIAMOND,
           .run = [](Editor& ed) {
               State& s = st();
               if (!ed.isSelectedValid()) return;
               const std::string name = entityName(ed.world(), ed.selected());
               int track = -1;
               for (size_t i = 0; i < s.tl.tracks.size(); ++i)
                   if (s.tl.tracks[i].type == TrackType::Transform && s.tl.tracks[i].target == name) track = static_cast<int>(i);
               if (track < 0) {
                   addTrack(ed, TrackType::Transform);
                   track = static_cast<int>(s.tl.tracks.size()) - 1;
               }
               addKeyAtPlayhead(ed, track);
           },
           .enabled = [](Editor& ed) { return st().open && !ed.playing() && ed.isSelectedValid(); }});
    r.add({.id = "timeline.cameraView", .label = "Look Through Timeline Camera", .category = "Timeline", .icon = ICON_FA_VIDEO,
           .run = [](Editor&) { st().cameraView = !st().cameraView; }, .enabled = openTl,
           .checked = [](Editor&) { return st().cameraView; }});
}

void registerTimelineInspector() {
    registerComponentInspector("CutscenePlayer", [](Editor& ed, Entity e, void* component) {
        (void)e;
        auto* p = static_cast<CutscenePlayer*>(component);
        const bool icons = theme::fonts().icons;
        if (!p->timeline.empty()) {
            if (ImGui::Button(icons ? ICON_FA_FILM "  Open in Timeline" : "Open in Timeline")) openTimeline(ed, p->timeline);
        } else if (!ed.playing()) {
            if (ImGui::Button(icons ? ICON_FA_FILE_CIRCLE_PLUS "  New Timeline" : "New Timeline")) {
                const std::string rel = createTimeline(ed, "cutscenes", entityName(ed.world(), e).empty() ? "Cutscene" : entityName(ed.world(), e));
                if (!rel.empty()) {
                    ed.recordUndo("Set CutscenePlayer.Timeline");
                    p->timeline = rel;
                    ed.markDirty();
                    openTimeline(ed, rel);
                }
            }
        }
        if (ed.playing()) {
            ImGui::SameLine();
            if (p->playing()) {
                ImGui::TextDisabled("%.2f / %.2f s%s", static_cast<double>(p->time()), static_cast<double>(p->duration()),
                                    p->paused() ? " (paused)" : "");
                if (ImGui::SmallButton("Stop")) p->stop();
            } else if (ImGui::SmallButton("Play")) {
                p->play();
            }
        }
        // Drop a timeline file on the component.
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(kAssetPayload)) {
                const std::string asset(static_cast<const char*>(pl->Data));
                if (asset.size() > std::strlen(kTimelineExtension) &&
                    asset.compare(asset.size() - std::strlen(kTimelineExtension), std::string::npos, kTimelineExtension) == 0) {
                    ed.recordUndo("Set CutscenePlayer.Timeline");
                    p->timeline = asset;
                    ed.markDirty();
                }
            }
            ImGui::EndDragDropTarget();
        }
    });
}

} // namespace sd::editor
