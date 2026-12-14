#pragma once
// Widgets for authoring gameplay data: conditions, action lists, id pickers. Used by
// the Game Data window (GameDataPanel.cpp) and the gameplay component inspectors.
//
// Editing follows the editor's undo rule: the widget edits a copy, and only when it
// changed is ed.recordUndo() called (with a merge key, so a drag or a run of typing is
// one step), then the value applied and the scene marked dirty:
//
//   undoable(ed, item.name, "Edit Item.Name", [](std::string& v) { return ImGui::InputText("##name", &v); });
//   editCondition(ed, "##when", node.when);
//   editActionList(ed, "actions", node.actions);
#include "Editor.h"
#include "gameplay/Action.h"
#include "gameplay/Condition.h"
#include <imgui.h>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sd::editor {

// Merge key for an undo step: `label` hashed with the current ImGui id stack, so the
// same field merges with itself and nothing else.
std::string undoKey(const char* label);

// Runs `widget(copy)`; if it returns true records undo (merged per field while `merge`),
// assigns the copy to `target` and marks dirty. Ends the merge run when the widget
// (or group) is released.
template <typename T, typename Widget>
bool undoable(Editor& ed, T& target, const char* label, Widget&& widget, bool merge = true) {
    T value = target;
    const bool changed = widget(value);
    if (changed) {
        ed.recordUndo(label, merge ? undoKey(label) : std::string());
        target = std::move(value);
        ed.markDirty();
    }
    if (ImGui::IsItemDeactivated()) ed.endUndoMerge();
    return changed;
}

// Records undo, runs `change`, marks dirty: for structural edits (add, delete, reorder).
template <typename Fn> void commit(Editor& ed, const std::string& label, Fn&& change) {
    ed.recordUndo(label);
    change();
    ed.markDirty();
}

// --- Layout ---------------------------------------------------------------------------
// Two-column "label | widget" table, like the inspector's. labelEm = label column width in font sizes.
bool beginFieldTable(const char* id, float labelEm = 6.5f);
void fieldLabel(const char* name, const char* tooltip = nullptr); // starts a row; the widget fills column 2
// Small square icon-ish buttons for list rows. Return true when clicked.
bool rowButton(const char* label, const char* tooltip);
// Up / down / duplicate / delete buttons, right-aligned on the current line. Returns
// 0 nothing, 1 up, 2 down, 3 duplicate, 4 delete.
int rowControls(bool canUp, bool canDown, float rightEdge);
float rowControlsWidth();
// `text` shortened with "..." to fit `width` pixels.
std::string fitText(const std::string& text, float width);

// What the user asked to do with a row of a list.
struct RowAction {
    int op = 0;     // RowOp
    int index = -1; // the row
    int to = -1;    // kRowMove: where it was dropped
};
// A framed, collapsible header for row `index` of `count`: drag it onto another row of
// the same `dragType` to reorder; a "..." button (and right-click) offers move up / down,
// duplicate and delete. `id` is the stable ImGui id ("###row"). Returns open like TreeNodeEx.
bool rowHeader(const char* id, const std::string& label, int index, int count, const char* dragType, RowAction& action,
               ImGuiTreeNodeFlags extraFlags = 0);
enum RowOp { kRowNone = 0, kRowUp = 1, kRowDown = 2, kRowDuplicate = 3, kRowDelete = 4, kRowMove = 5 };
// Applies a RowOp to a vector (with undo). Returns the new index of the moved/duplicated row, or -1.
template <typename T> int applyRowOp(Editor& ed, std::vector<T>& list, int index, int op, const char* what) {
    if (op == kRowNone || index < 0 || index >= static_cast<int>(list.size())) return -1;
    const size_t i = static_cast<size_t>(index);
    int result = -1;
    switch (op) {
    case kRowUp:
        if (i == 0) return -1;
        commit(ed, std::string("Move ") + what, [&] { std::swap(list[i], list[i - 1]); });
        result = index - 1;
        break;
    case kRowDown:
        if (i + 1 >= list.size()) return -1;
        commit(ed, std::string("Move ") + what, [&] { std::swap(list[i], list[i + 1]); });
        result = index + 1;
        break;
    case kRowDuplicate:
        commit(ed, std::string("Duplicate ") + what, [&] {
            T copy = list[i];
            list.insert(list.begin() + index + 1, std::move(copy));
        });
        result = index + 1;
        break;
    case kRowDelete:
        commit(ed, std::string("Delete ") + what, [&] { list.erase(list.begin() + index); });
        break;
    default: break;
    }
    return result;
}
template <typename T> int applyRowAction(Editor& ed, std::vector<T>& list, const RowAction& a, const char* what) {
    if (a.op != kRowMove) return applyRowOp(ed, list, a.index, a.op, what);
    const int n = static_cast<int>(list.size());
    if (a.index < 0 || a.index >= n || a.to < 0 || a.to >= n || a.index == a.to) return -1;
    commit(ed, std::string("Move ") + what, [&] {
        T moved = std::move(list[static_cast<size_t>(a.index)]);
        list.erase(list.begin() + a.index);
        list.insert(list.begin() + a.to, std::move(moved));
    });
    return a.to;
}

// --- Pickers --------------------------------------------------------------------------
// A text field with a drop-down of suggestions. Anything may be typed; a value that is
// not among `options` (when there are options) is drawn in orange. Width: CalcItemWidth().
bool comboInput(const char* id, std::string& value, const std::vector<std::string>& options, const char* hint = nullptr,
                const char* unknownTooltip = "Not a known id");

std::vector<std::string> entityNames(Editor& ed);   // Name components (+ Interactable ids), sorted, unique
std::vector<std::string> itemIds(Editor& ed);       // GameData items, in data order
std::vector<std::string> npcIds(Editor& ed);
std::vector<std::string> sequenceIds(Editor& ed);
std::vector<std::string> soundIds(Editor& ed);      // <project>/sounds/**, relative, without extension
std::vector<std::string> knownFlags(Editor& ed);    // flags read or written anywhere in the data and scene

// Items of a use rule or show rule. useRule: empty = empty hands, "*" = any item;
// otherwise empty = any item. Returns true when the list changed.
bool itemsMultiSelect(const char* id, std::vector<std::string>& items, const std::vector<std::string>& known, bool useRule);
std::string itemsSummary(const std::vector<std::string>& items, bool useRule);

// --- Conditions and actions ----------------------------------------------------------------
// A condition as text: re-parsed on every edit, a red error line below while it doesn't
// parse, and a tooltip with the flags and items it reads. Edits in place.
bool editCondition(const char* label, Condition& condition);
// The same with undo.
bool editCondition(Editor& ed, const char* label, Condition& condition);

// Lines edited as one multi-line box, one line per line.
bool editLines(Editor& ed, const char* label, std::vector<std::string>& lines, float heightInLines = 3.0f);

// One action: type, at, duration, then only the fields its type uses (with undo).
bool editAction(Editor& ed, const char* id, Action& action);
// A list of actions: collapsible rows with reorder / duplicate / delete, and "+ Action".
bool editActionList(Editor& ed, const char* id, ActionList& list);
// "SetFlag seq = 4", "Look \"A cold draft\"", for row headers and timeline bars.
std::string actionSummary(const Action& a);
// Bar / accent colour for an action's category (state, feedback, world, flow).
ImU32 actionColor(ActionType type, float alpha = 1.0f);

// --- Viewport overlay ----------------------------------------------------------------------
// Trigger (green) and Area (blue) boxes, for the viewport to call while drawing its
// overlay (not called by the editor yet: Viewport.cpp decides when to draw them).
struct GizmoProjector {
    std::function<bool(const vec3& world, ImVec2& screen)> project;              // false if behind the camera
    std::function<void(const vec3& a, const vec3& b, ImU32 color, float thickness)> line; // clipped world-space line
};
void drawGameplayGizmos(Editor& ed, ImDrawList* drawList, const GizmoProjector& projector);

} // namespace sd::editor
