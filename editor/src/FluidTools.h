#pragma once
// Liquids in the editor (FluidTools.cpp):
//   - Entity > Fluid, Water Volume, Fluid Emitter, Fluid Drain (and the same in the
//     hierarchy's create menu): each makes a ready-to-use entity where the camera looks;
//   - the Fluid inspector's preset row (water, oil, honey, slime, lava, milk, mud, blood)
//     and, while the liquid exists, its particle count;
//   - viewport gizmos: an icon per Fluid, emitter, drain and water volume (clickable), and
//     for the selected ones their fill box, bounds, nozzle, drain box or water box;
//   - Edit mode shows a Fluid's initial fill as it will start, and water volumes keep
//     their waves moving. The liquid itself only runs in Play.
#include "Editor.h"
#include "GameplayWidgets.h" // GizmoProjector
#include <imgui.h>
#include <string>

namespace sd::editor {

// Creates one of "fluid", "water", "fluidEmitter", "fluidDrain" (one undo step, selected
// afterwards). A new emitter or drain is tied to the selected Fluid, if one is selected.
// Returns kNullEntity for another kind.
Entity createFluidEntity(Editor& ed, const std::string& kind, Entity parent = kNullEntity);

// --- Hooks (Editor.cpp, EditorUi.cpp, Viewport.cpp) ---
void registerFluidCommands(CommandRegistry& registry);
void registerFluidInspectors();
// Once per frame: moves the water's clock on in Edit mode.
void updateFluidPreview(Editor& ed, float dt);
void drawFluidGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, float iconRadius);

} // namespace sd::editor
