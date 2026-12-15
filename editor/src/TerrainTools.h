#pragma once
// Terrain tooling in the editor (TerrainTools.cpp):
//   - the Terrain tool of the viewport (toolbar button, or Tools > Terrain Tool): while it
//     is on, the left mouse button paints on the terrain under the cursor instead of
//     selecting. Brushes: Raise, Lower, Smooth, Flatten (Ctrl+click picks the height),
//     Noise, Paint layer, Place foliage, Erase foliage. A circle on the ground shows the
//     brush. [ and ] change the radius (Ctrl+wheel too), Shift+wheel the strength; Shift
//     inverts Raise / Lower; Esc leaves the tool;
//   - the Terrain panel: brush settings, the material layers with texture pickers, the
//     foliage layers, heightmap import (PNG, 16 bit) and procedural generation;
//   - undo: a stroke is one step of the editor's history. The scene snapshots the history
//     is made of don't hold the heights (they live in the sidecar file), so each step
//     carries a tag naming the terrain's state, and the tool keeps what a stroke changed
//     (the touched region before and after) to move between states;
//   - saving the scene writes the sidecar files; Play gets a copy of the unsaved heights.
#include "Editor.h"
#include "GameplayWidgets.h" // GizmoProjector
#include "terrain/Terrain.h"
#include "terrain/TerrainTools.h"
#include <imgui.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace sd::editor {

enum class TerrainBrushMode { Raise, Lower, Smooth, Flatten, Noise, Paint, PlaceFoliage, EraseFoliage };
const char* terrainBrushName(TerrainBrushMode mode);

struct TerrainToolState {
    bool active = false;    // the viewport paints instead of selecting
    bool panelOpen = false; // the Terrain panel
    TerrainBrushMode mode = TerrainBrushMode::Raise;
    float radius = 8.0f;    // metres
    float strength = 0.5f;  // 0..1
    float falloff = 0.5f;   // 0 hard .. 1 soft
    int layer = 0;          // material layer the Paint brush paints
    int foliageLayer = 0;   // foliage layer the Place / Erase brushes use
    bool eraseAllLayers = false;
    float flattenHeight = 0.0f; // local metres; picked with Ctrl+click
    bool flattenPicked = false; // false: a stroke flattens to the height where it starts
    float noiseAmplitude = 2.0f;
    float noiseFrequency = 0.08f;
    // The brush on the ground (this frame).
    bool hasCursor = false;
    vec3 cursor{0.0f};
    Entity cursorTerrain = kNullEntity;
};
TerrainToolState& terrainTool();
void setTerrainToolActive(Editor& ed, bool on);

// Entity > Create Terrain: a flat 128 m terrain with a grass and a rock layer, its
// sidecar path chosen. One undo step. Returns the entity.
Entity createTerrain(Editor& ed);
// The terrain the panel works on: the selected one, else the first of the scene.
Entity activeTerrain(Editor& ed);

// A brush stroke on `terrain` (what the viewport does while the mouse is held; also for
// tests and scripts): begin, any number of dabs at world positions, end. The stroke is
// one undo step, recorded at the first dab that touches the terrain.
bool beginTerrainStroke(Editor& ed, Entity terrain);
void terrainStrokeDab(Editor& ed, const vec3& worldPoint, float dt, bool invert = false);
void endTerrainStroke(Editor& ed);
bool terrainStrokeActive();

// A change of the whole terrain (import, generate, scatter...) as one undo step. `fn` may
// change the component and its data.
bool editTerrain(Editor& ed, Entity terrain, const std::string& label, const std::function<void(Terrain&, TerrainData&)>& fn);
// Heights from an image file (PNG, 16 or 8 bit; any size). One undo step.
bool importTerrainHeightmap(Editor& ed, Entity terrain, const std::string& fullPath);
// Writes the sidecar of every terrain of `world` that changed (choosing a path for those
// without one). Called when the scene is saved. False if a file could not be written.
bool saveTerrains(Editor& ed, World& world);

// --- Hooks (Editor.cpp, Viewport.cpp, ViewportOverlay.cpp, EditorUi.cpp) ---
// Once per frame: the Terrain panel.
void updateTerrainTools(Editor& ed);
// From the viewport, with the ray under the mouse. `canPaint`: the mouse is over the 3D
// view and free (no gizmo, no camera move). True while the tool is on: left clicks are its.
bool terrainToolViewport(Editor& ed, const Ray& ray, bool canPaint);
// Before the camera's zoom: takes the wheel for the brush while Ctrl or Shift is held.
void terrainToolWheel(Editor& ed);
// The brush circle on the terrain.
void drawTerrainToolOverlay(Editor& ed, ImDrawList* dl, const GizmoProjector& pj);
// The toolbar's toggle button.
void drawTerrainToolbarButton(Editor& ed);
void registerTerrainCommands(CommandRegistry& registry);
void shutdownTerrainTools();

// Undo: the state of every terrain of `world`, added to a history snapshot under "terrain".
void terrainSnapshotTags(World& world, Json& snapshot);
// Around the reload of the world from a snapshot: keeps the terrains' data (so the
// heights don't come from the stale sidecar files), then moves each terrain to the state
// the snapshot names.
class TerrainRestoreScope {
public:
    explicit TerrainRestoreScope(World& world);
    ~TerrainRestoreScope();
    TerrainRestoreScope(const TerrainRestoreScope&) = delete;
    TerrainRestoreScope& operator=(const TerrainRestoreScope&) = delete;
    void apply(World& world, const Json& snapshot);

private:
    std::unordered_map<std::string, std::shared_ptr<TerrainData>> m_keep;
};
// Around the copy of the edit world into a play scene: the play scene's terrains get
// copies of the edit scene's (unsaved) data.
class TerrainPlayScope {
public:
    explicit TerrainPlayScope(World& editWorld);
    ~TerrainPlayScope();
    TerrainPlayScope(const TerrainPlayScope&) = delete;
    TerrainPlayScope& operator=(const TerrainPlayScope&) = delete;
};

} // namespace sd::editor
