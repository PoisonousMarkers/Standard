#pragma once
// ParticleEmitter authoring (ParticleWidgets.cpp): a gradient editor for the colour keys,
// a curve editor for the size keys, the edit-mode particle preview ("Simulate") and the
// physics wireframes the viewport draws in edit mode. Internal to the editor.
//
// The emitter keeps its keys in fixed slots (ColorGradient / FloatCurve, reflected as
// "Color 1".."Color 4", "Color 1 Time".., "Size 1"..); the widgets edit those slots and
// keep them sorted by time, so scene files and prefab overrides see ordinary fields.
#include "Editor.h"
#include "particles/Particles.h"
#include "render/DebugLine.h"
#include <imgui.h>
#include <functional>
#include <string>
#include <vector>

namespace sd::editor {

// --- Key operations (keys stay sorted by time, times are clamped to 0..1) ---------------
// A new key at t with the gradient's colour there. Returns its index, -1 when all
// ColorGradient::kMaxKeys slots are in use.
int gradientAddKey(ColorGradient& g, float t);
// Moves key `index` to time t and re-sorts; returns where the key ended up.
int gradientMoveKey(ColorGradient& g, int index, float t);
// Removes key `index`; false (and nothing changes) for the last remaining key.
bool gradientRemoveKey(ColorGradient& g, int index);
// The same for curves; keys are (time, value).
int curveAddKey(FloatCurve& c, float t, float value);
int curveMoveKey(FloatCurve& c, int index, vec2 key);
bool curveRemoveKey(FloatCurve& c, int index);

// --- Widgets: edit in place, return true when the value changed this frame ---------------
// `released` is set when a drag or a field edit ended (end of an undo merge run).
// Gradient bar with key markers under it: click the bar to add a key, drag a marker to
// move it (drag it well below the bar to remove it), right-click a marker to remove it,
// double-click one to pick its colour and alpha. The selected key's colour and time are
// edited in the row below.
bool gradientEdit(const char* id, ColorGradient& g, bool* released = nullptr);
// Small plot of the curve over the normalised lifetime with draggable keys (right-click
// removes one); click the plot for a larger editor in a popup, where clicking adds keys.
// The value range fits the keys (at least 0..1). Values below minValue are clamped.
bool curveEdit(const char* id, FloatCurve& c, const char* title, bool* released = nullptr, float minValue = 0.0f);

// Records one undo step (merged with the previous one while mergeKey is the same), runs
// `change` on the ParticleEmitter of every entity in `targets` and marks the scene dirty.
void editEmitters(Editor& ed, const std::vector<Entity>& targets, const std::string& label, const std::string& mergeKey,
                  const std::function<void(ParticleEmitter&)>& change);

// --- Edit-mode particle preview -----------------------------------------------------------
// The emitters the preview runs: selected entities and their descendants that have a ParticleEmitter.
std::vector<Entity> previewEmitters(Editor& ed);
// Starts (from the beginning) or stops the preview; stopping clears the particles.
void setParticleSimulation(Editor& ed, bool on);
void restartParticleSimulation(Editor& ed);
// Called by the editor every frame in edit mode: advances the previewed emitters by dt
// (times the preview speed), and clears every other emitter of the edit world. Finished
// one-shot emitters start again, so a burst can be watched over and over.
void updateParticleSimulation(Editor& ed, float dt);
// Living particles of every emitter in the world.
size_t particleCount(World& w);

// --- Physics wireframes in edit mode --------------------------------------------------------
// The edit world has no physics bodies, so the shapes are drawn from the components:
// every Transform + RigidBody + CollisionShape and every PhysicsJoint, coloured like
// PhysicsWorld's debug draw (grey static, green dynamic, yellow kinematic, purple sensor,
// orange joint anchors, cyan joint axes). Convex hulls are drawn as their points' box.
void physicsShapeLines(World& w, std::vector<DebugLine>& out);

} // namespace sd::editor
