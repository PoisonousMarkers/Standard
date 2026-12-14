#pragma once
// Navigation tooling in the editor (NavigationTools.cpp):
//   - the Navigation panel: bake settings (agent radius / height / max climb / max slope,
//     cell size...), Bake (time-sliced over frames with Navigation::beginBuild / buildStep,
//     so the editor keeps drawing; a progress bar and Cancel), Clear;
//   - the baked navmesh is saved next to the scene (Navigation::pathForScene: a.scene.json ->
//     a.scene.navmesh) as soon as the scene has a file, loaded again when the scene is opened,
//     and carried into Play (a game's own build() / load() in onEnter replaces it);
//   - the navmesh in the viewport: translucent filled polygons and their edges (Gizmos menu);
//   - the test path tool: click two points on the navmesh to see the path Detour finds.
#include "Editor.h"
#include "GameplayWidgets.h" // GizmoProjector
#include <imgui.h>
#include <vector>

namespace sd::editor {

void drawNavigationPanel(Editor& ed);
// The settings the next bake uses (the panel edits them; a loaded navmesh brings its own).
NavMeshSettings& navBakeSettings();

// Starts a bake of the edit scene (Edit mode only). It runs over the next frames
// (updateNavigationTools); false if there is nothing to bake from.
bool startNavBake(Editor& ed);
void cancelNavBake(Editor& ed);
bool navBaking(Editor& ed);
float navBakeProgress(Editor& ed);
// Bakes right away (tests, tools). True if a navmesh came out.
bool bakeNavMeshNow(Editor& ed);
// Forgets the navmesh and deletes the scene's .navmesh file.
void clearNavMesh(Editor& ed);
// The edit scene's navigation (the play scene's while playing).
Navigation& editorNavigation(Editor& ed);
// Where the scene's navmesh is saved ("" for an unsaved scene).
std::string navMeshFile(Editor& ed);

// Test path: point 0 is the start, 1 the end (snapped to the navmesh). The path is
// recomputed whenever either point or the navmesh changes. False: no path (yet).
void setNavTestPoint(Editor& ed, int which, const vec3& point);
void clearNavTestPath();
bool navTestPath(Editor& ed, std::vector<vec3>& corners);
// A click of the test path tool along `ray`: the first click places the start, the next
// the end (then the start again...). Shift places the end. False if the ray misses the navmesh.
bool navPathToolClick(Editor& ed, const Ray& ray, bool shift);
// Nearest hit of a ray on the navmesh surface.
bool raycastNavMesh(Editor& ed, const Ray& ray, vec3& hit);

// Once per frame: runs a bake, saves / loads the scene's navmesh file.
void updateNavigationTools(Editor& ed, float dt);
// From Editor::onRender (edit mode): the navmesh and the test path in the 3D view.
void drawNavMeshPreview(Editor& ed, Renderer& renderer);
// Viewport overlay: the test path's start / end markers and a hint while the tool is on.
void drawNavPathOverlay(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, ImVec2 viewportPos);
// Before Play's onEnter: the edit scene's navmesh goes into the play scene.
void carryNavMeshIntoPlay(Editor& ed, Scene& playScene);
void shutdownNavigationTools(Editor& ed);

} // namespace sd::editor
