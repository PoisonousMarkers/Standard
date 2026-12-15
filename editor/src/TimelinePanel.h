#pragma once
// Timeline window (TimelinePanel.cpp): edits cutscene timelines (.timeline.json, see
// engine/src/cinematic/Timeline.h) with tracks of keys, clips and events on one time
// axis, and previews them in the edit-mode viewport: the playhead's pose is swapped into
// the bound entities just for the editor's draw (like the animation preview), so the
// scene itself never changes. Camera tracks can drive the viewport, audio clips play
// while the preview plays. While the game runs, the playhead follows the CutscenePlayer
// that plays the open file. Internal to the editor.
#include "Editor.h"
#include <string>

namespace sd::editor {

inline constexpr const char* kTimelineWindow = ICON_FA_FILM " Timeline###Timeline";

void drawTimelinePanel(Editor& ed);
// Every frame: advances a playing preview (and its sounds), follows a running cutscene.
void updateTimelinePanel(Editor& ed, float dt);
// Around the editor's world().render(): true applies the playhead's pose, false undoes it.
void applyTimelinePreview(Editor& ed, bool on);
// Edit mode: the camera of the timeline's Camera track at the playhead, when the
// window's camera view is on and a shot covers the playhead; else nullptr.
const Camera* timelineViewCamera(Editor& ed);

// Opens a timeline file (project-relative or absolute) in the window. False if it can't
// be read. Asks nothing: unsaved changes to the open file are kept in its undo history
// only while it stays open, so callers check timelineDirty() first.
bool openTimeline(Editor& ed, const std::string& path);
// Writes an empty timeline as <folder>/<name>.timeline.json (a free name; folder is
// absolute or project-relative, "" = cutscenes), returns its project path ("" on failure).
std::string createTimeline(Editor& ed, const std::string& folder, const std::string& name);
bool saveTimeline(Editor& ed);
bool timelineDirty();
const std::string& timelinePath(); // project-relative, "" when none is open

// The window has the keyboard: Ctrl+Z / Ctrl+Y / Ctrl+S / Del / Ctrl+D act on the timeline.
bool timelineHasFocus();
void timelineUndo(Editor& ed);
void timelineRedo(Editor& ed);
bool timelineCanUndo();
bool timelineCanRedo();
void timelineDeleteSelection(Editor& ed);
void timelineDuplicateSelection(Editor& ed);

// Playhead and preview control (also for captures and remote control).
void setTimelineTime(float seconds);
float timelineTime();
void playTimelinePreview(bool play);
void setTimelineCameraView(bool on);

// Commands (window.timeline, timeline.play, timeline.addKey, ...) and the CutscenePlayer
// inspector's "Open in Timeline".
void registerTimelineCommands(CommandRegistry& r);
void registerTimelineInspector();

} // namespace sd::editor
