#pragma once
// Viewport overlays (ViewportOverlay.cpp): the compact toolbar in the top-left corner
// (View / Shading / Gizmos / Camera menus, stats, gizmo pivot, help), the view-axis
// gizmo in the top-right corner and the frame stats. Internal to the editor.
#include "Editor.h"
#include <imgui.h>

namespace sd::editor {

// The toolbar and its menus. Returns true while the mouse is over it or one of its
// menus is open (the viewport then ignores clicks and hover).
bool drawViewportToolbar(Editor& ed, ImVec2 pos, ImVec2 size);

// The orientation widget: X / Y / Z axes as the camera sees them. Clicking an axis
// looks along it, clicking the centre toggles orthographic. `view` is the camera's
// view matrix. Returns true while the mouse is over it.
bool drawAxisGizmo(Editor& ed, ImDrawList* dl, ImVec2 center, float radius, const mat4& view);

// Edit mode, when the selection holds particle emitters: play / pause, restart, stop and
// speed of the particle preview, its time and particle count, in a box whose bottom-right
// corner is `bottomRight`. Returns true while the mouse is over it.
bool drawParticlePreviewPanel(Editor& ed, ImVec2 bottomRight);

// Edit mode, when the selection (or the animation preview) is a skinned model with clips:
// play / pause, restart, stop, loop and the clip of the edit-mode animation preview, with a
// scrub bar. Returns true while the mouse is over it.
bool drawAnimationPreviewPanel(Editor& ed, ImVec2 bottomRight);

// "stat fps": frame time, draw calls, triangles... right-aligned at topRight.
void drawViewportStats(Editor& ed, ImDrawList* dl, ImVec2 topRight);

} // namespace sd::editor
