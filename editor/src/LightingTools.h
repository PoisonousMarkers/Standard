#pragma once
// Lighting tooling in the editor (LightingTools.cpp):
//   - the Lighting window (window.lighting), like Unity's Lighting window / Godot's
//     WorldEnvironment: presets (Day, Overcast, Dusk, Night, Interior), sky and ambient,
//     the sun with a draggable compass, fog, exposure and tonemapping, per-scene shadow
//     quality, reflections, the scene's lights (enable, solo, all on / off) and the probes
//     with Bake Lighting. Every scene edit is an undo step;
//   - Bake Lighting: every ReflectionProbe is captured into a prefiltered cube map and every
//     probe of every LightProbeVolume into spherical harmonics, one capture per frame (the
//     editor stays usable; progress, a time estimate and Cancel), saved next to the scene
//     (<scene>.lighting, render/BakedLighting.h), loaded again with it and carried into Play.
//     Bake Selected re-bakes only the selected probes / volumes and keeps the rest. A bake
//     never touches the lighting in use until it finishes: cancelling it (or anything that
//     cancels it: Play, another scene) leaves the previous bake as it was, on disk too;
//   - viewport gizmos: a point light's range sphere, a spot light's cone, an intensity stem,
//     the boxes of reflection probes and light probe volumes (with the blend distance), all
//     with drag handles; probes drawn as spheres in the scene (Gizmos > Probes);
//   - colour temperature (Kelvin) next to light colours in the inspector.
#include "Editor.h"
#include "GameplayWidgets.h" // GizmoProjector
#include <imgui.h>
#include <functional>
#include <memory>
#include <string>

namespace sd::editor {

inline constexpr const char* kLightingWindow = ICON_FA_LIGHTBULB " Lighting###Lighting";
void drawLightingWindow(Editor& ed);
bool& lightingWindowOpen();
// Lighting window section to open and scroll to next frame ("Environment", "Sun", "Probes", "Lights"), for captures.
void requestLightingSection(const std::string& section);

// --- Presets ----------------------------------------------------------------------------------
enum class LightingPreset { Day, Overcast, Dusk, Night, Interior, Count };
const char* lightingPresetName(LightingPreset preset);
bool lightingPresetFromName(const std::string& name, LightingPreset& out); // case-insensitive
// Sets sky, sun, ambient, fog and exposure of the scene's environment: one undo step.
void applyLightingPreset(Editor& ed, LightingPreset preset);

// The sun as compass angles: azimuth (degrees clockwise from north = -Z) and elevation
// (degrees above the horizon) of the direction towards the sun.
vec3 sunDirectionFromAngles(float azimuthDeg, float elevationDeg); // Environment::sunDirection (the way light travels)
void sunAnglesFromDirection(const vec3& sunDirection, float& azimuthDeg, float& elevationDeg);

// --- Lights -----------------------------------------------------------------------------------
// Solo: only this light stays on (one undo step). All on / off: every PointLight (one step).
void soloLight(Editor& ed, Entity light);
void setAllLights(Editor& ed, bool on);

// --- Bake -------------------------------------------------------------------------------------
struct LightingBakeSettings {
    int probeResolution = 128;      // reflection probes: texels per cube face (64 / 128 / 256)
    int volumeProbeResolution = 16; // light probe volume: per cube face of each probe's capture
};
LightingBakeSettings& lightingBakeSettings();
// Starts a bake of the edit scene (Edit mode only): one capture per frame (updateLightingTools).
// False if there is nothing to bake (no ReflectionProbe or LightProbeVolume).
bool startLightingBake(Editor& ed);
// Bake Selected (lighting.bakeSelected): only the selected ReflectionProbes and
// LightProbeVolumes; everything else of the current bake is kept (reflection probes keep the
// size already baked). False if the selection holds none.
bool startLightingBakeSelected(Editor& ed);
bool lightingSelectionBakeable(Editor& ed);
void cancelLightingBake(Editor& ed);
bool lightingBaking();
float lightingBakeProgress(); // 0..1
double lightingBakeRemainingSeconds(); // estimate for the running bake
// What a bake would do and roughly how long it takes: captures times the measured time per
// capture (scaled by resolution), or a first guess from the frame time before any bake.
struct LightingBakeEstimate {
    int captures = 0, reflectionProbes = 0, volumes = 0, volumeProbes = 0;
    double seconds = 0.0;
    bool measured = false; // from timed captures (else a first guess)
};
LightingBakeEstimate lightingBakeEstimate(Editor& ed, bool selectedOnly);
int lightingBakeCaptures();   // captures done in the current / last bake
// Forgets the baked lighting and deletes the scene's .lighting file. One undo step is not
// recorded (bakes aren't part of undo).
void clearBakedLighting(Editor& ed);
// The edit scene's baked lighting (nullptr if none) and where it is saved ("" until the scene has a file).
std::shared_ptr<const BakedLighting> editorBakedLighting(Editor& ed);
std::string bakedLightingFile(Editor& ed);
// Once per frame: runs a bake, loads the scene's baked lighting when a scene is opened,
// saves it once the scene has a file.
void updateLightingTools(Editor& ed);
// Before Play's onEnter: the edit scene's baked lighting goes into the play scene.
void carryBakedLightingIntoPlay(Editor& ed, Scene& playScene);
// From Editor::onRender (edit mode): probe spheres (Gizmos > Probes), not while baking.
void drawProbePreviews(Editor& ed, Renderer& renderer);

// --- Viewport handles -------------------------------------------------------------------------
// Drag handles of the selected light / probe / volume. Radius: on the range sphere (a spot
// light's tip); SpotAngle: on the cone's rim; Intensity: the end of a stem below the light;
// Box*: the faces of a probe's or volume's box (resizes it symmetrically).
enum class LightHandle { None, Radius, SpotAngle, Intensity, BoxPX, BoxNX, BoxPY, BoxNY, BoxPZ, BoxNZ };
// Where a handle is in the world as seen from `cam` (Radius sits on the camera's right of
// the light). False if the entity has no such handle.
bool lightHandlePosition(Editor& ed, Entity e, LightHandle handle, const Camera& cam, vec3& out);
// A drag: begin on a handle, update with the ray under the mouse (records one undo step,
// merged over the drag), end on release. The viewport drives these; tests can too.
bool beginLightHandleDrag(Editor& ed, Entity e, LightHandle handle, const Camera& cam);
bool updateLightHandleDrag(Editor& ed, const Ray& ray);
void endLightHandleDrag(Editor& ed);
bool lightHandleDragging();
// Draws the selection's lighting gizmos and runs their handles. rayAt: the pick ray at a
// window position. mouseFree: the mouse may start a drag (viewport hovered, not flying).
// Returns true while a handle is hovered or dragged (the viewport then leaves the click
// to it: no selection change, no transform gizmo).
bool drawLightingGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, const std::function<Ray(ImVec2)>& rayAt,
                        const Camera& cam, bool mouseFree, float uiScale);

// Inspector extras: Kelvin next to PointLight colours, bake status of probes (registered at start).
void registerLightingInspectors();
// Kelvin colour temperature popup for a colour (sRGB). True when it changed the colour.
bool kelvinButton(const char* id, vec3& color);

} // namespace sd::editor
