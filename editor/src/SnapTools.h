#pragma once
// Vertex snapping and grid placement (SnapTools.cpp).
//
// Vertex snap (hold V while moving with the gizmo, like Unity): the selection's vertex
// nearest the cursor when the drag starts is carried onto the vertex under the cursor of
// any other object. Vertices come from the CPU copy of a MeshRenderer's mesh (the built-in
// meshes and every mesh registered with MeshLibrary::setData); models (glTF) and meshes
// without CPU data use the corners of their bounds (per model part) instead.
//
// Grid: the move increments can differ per axis (snap popover), and "Snap Selection to
// Grid" rounds the selected objects' world positions to them (one undo step).
#include "Editor.h"
#include <functional>
#include <imgui.h>
#include <vector>

namespace sd::editor {

// World-space snap points of one entity (not its children): mesh vertices, or bounds
// corners as described above. Duplicates are merged; at most `maxPoints`.
std::vector<vec3> snapVertices(Editor& ed, Entity e, size_t maxPoints = 20000);
// The same for the entities and all their descendants.
std::vector<vec3> snapVerticesOf(Editor& ed, const std::vector<Entity>& entities);

// Moves the selection (its roots) by `offset`, as one undo step (merged under mergeKey).
void moveSelectionBy(Editor& ed, const vec3& offset, const std::string& label, const std::string& mergeKey = {});

// World-space vertex snap, for scripts and tests: the selection's vertex nearest
// `sourceNear` goes onto the vertex of another (visible, unselected) object nearest
// `targetNear`. One undo step. Returns the offset applied, or nullopt if either vertex is missing.
std::optional<vec3> snapSelectionVertex(Editor& ed, const vec3& sourceNear, const vec3& targetNear);

// Screen-space queries for the viewport. project: world -> window position (false behind the camera).
using ProjectFn = std::function<bool(const vec3&, ImVec2&)>;
// The vertex of `points` nearest `mouse` on screen (no radius limit). False if none is in front.
bool nearestOnScreen(const std::vector<vec3>& points, const ProjectFn& project, ImVec2 mouse, vec3& out);
// The vertex under the cursor: nearest on screen within `radius` pixels, among the visible
// meshes and models that are not in `ignore` (nor below them).
bool vertexUnderCursor(Editor& ed, const ProjectFn& project, ImVec2 mouse, float radius, const std::vector<Entity>& ignore, vec3& out);

// The move increments the grid uses (per axis, or the single one).
vec3 gridIncrements(Editor& ed);
// Rounds each selected root's world position to gridIncrements(); one undo step. Returns
// how many entities moved.
int snapSelectionToGrid(Editor& ed);

} // namespace sd::editor
