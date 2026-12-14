#pragma once
// Project Settings window (per project, saved to <project>/project.json; see
// engine app/ProjectSettings.h): General, Input map, Physics, Rendering.
// Editor preferences (per user) are a different window (Prefs.h).
#include <string>

union SDL_Event;

namespace sd::editor {

class Editor;

// "Press to bind": the next key, gamepad button or mouse click (inside the capture
// box) is added to `action` in the project's input map. Esc cancels.
void beginBindCapture(Editor& ed, const std::string& action);
bool bindCaptureActive();
void cancelBindCapture();
// Called by Editor::onEvent first: returns true when the event was taken as a binding
// (or Esc cancelled the capture).
bool bindCaptureEvent(Editor& ed, const SDL_Event& ev);

} // namespace sd::editor
