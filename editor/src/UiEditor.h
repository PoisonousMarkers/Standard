#pragma once
// UI Editor (UiEditor.cpp, UiEditorPanels.cpp): edits game UI documents (.ui.json, see
// engine/src/ui/UiDocument.h) in a dockable window next to the viewport, like Godot's
// 2D / Control editor or Unity's UI Builder:
//   - document tabs (several .ui.json open at once), each with its own undo history;
//   - a canvas that renders the document with the game's UI renderer (Renderer::renderUi)
//     at a chosen screen size (1920x1080, 1280x720, 1080x1920 portrait, custom), with zoom /
//     pan, a pixel grid and safe-area guides;
//   - a widget palette (click, or drag onto the canvas or the hierarchy), a hierarchy
//     (reparent by drag, rename, duplicate, delete), selection on the canvas with move /
//     resize handles, snapping to parent and sibling edges / centres with guide lines, and
//     a Unity-style anchor preset grid;
//   - an inspector for layout, style, text and widget properties (multi-selection edits
//     every selected node; drags merge into one undo step);
//   - Shift+Space maximizes the editor over the whole dock space;
//   - Preview: the canvas becomes the game UI (hover, press, sliders, focus) without
//     changing the document; "Show in Play" puts the document over the running game.
// Internal to the editor. Node pointers returned here are valid until the next structural
// change, undo or reload of the document (find them again by name).
#include "Editor.h"
#include <string>
#include <vector>

namespace sd::editor {

inline constexpr const char* kUiEditorWindow = ICON_FA_OBJECT_GROUP " UI Editor###UI Editor";
inline constexpr const char* kUiWidgetPayload = "SD_UI_WIDGET"; // palette drag: the widget kind, NUL-terminated

// --- Documents ---
// Opens a .ui.json (absolute or project-relative) in a tab of the UI Editor (or switches to
// it when it is already open) and shows the window. False if it can't be read.
bool openUiDocument(Editor& ed, const std::string& path);
// Writes a new document (a full-screen root with a centred panel) to folder/name.ui.json
// (folder project-relative or absolute, "" = ui/; the name is made unique). Returns the
// project-relative path ("" on failure); absolute if the folder is outside the project.
std::string createUiDocument(Editor& ed, const std::string& folder, const std::string& name);
// File > New UI: createUiDocument in ui/ and open it.
void newUiDocument(Editor& ed);
bool saveUiDocument(Editor& ed);           // the active document; false if there is none or it failed
bool closeUiDocument(Editor& ed, int index, bool force = false); // asks first when unsaved (unless force)
int uiDocumentCount();
int activeUiDocument();                    // -1 if none
void setActiveUiDocument(int index);
std::string uiDocumentPath(int index);     // absolute
bool uiDocumentDirty(int index);

// --- The active document (no-ops without one) ---
UiNode* uiDocRoot();
UiContext* uiDocContext();
ui::DocumentInfo* uiDocInfo();
// A new widget of a palette kind ("panel", "button", "row", "column"...) under `parent`
// (nullptr: the selected container, else the root), selected. In the root (or with `at`,
// a point in UI units inside an absolute parent) it is placed absolutely; inside a layout
// container it joins the flow (at `index`, default the end). One undo step.
UiNode* uiAddWidget(Editor& ed, const std::string& kind, UiNode* parent = nullptr, const vec2* at = nullptr,
                    size_t index = static_cast<size_t>(-1));
// Moves `node` under `parent` at `index` among its children (clamped). Keeps an absolute
// node where it is on screen. False if that would put a node inside itself. One undo step.
bool uiReparent(Editor& ed, UiNode* node, UiNode* parent, size_t index = static_cast<size_t>(-1));
// Places a node at a rectangle in UI units relative to the document (move / resize).
// Absolute nodes get offset (and px sizes); flow nodes only their size. mergeKey: as
// Editor::recordUndo (a drag is one step).
void uiSetRect(Editor& ed, UiNode* node, const UiRect& rect, const std::string& mergeKey = {});
// Unity-style anchor presets: h / v are 0 start, 1 centre, 2 end, 3 stretch. The node
// becomes absolute; keepPosition leaves it where it is on screen (else it moves to the
// anchor point, like Shift+click in the grid).
void uiApplyAnchorPreset(Editor& ed, UiNode* node, int h, int v, bool keepPosition = true);
// Rectangle of a node in document UI units (from the last layout).
UiRect uiNodeRect(UiNode* node);
void uiLayoutNow(); // lays the active document out at its screen size

// Selection (by node; the inspector shows the last one).
void uiSelect(UiNode* node, bool add = false);
std::vector<UiNode*> uiSelection();
void uiDeleteSelection(Editor& ed);
void uiCopySelection();
void uiPaste(Editor& ed); // into the selected container (else the root)
std::vector<UiNode*> uiDuplicateSelection(Editor& ed);
// Undo / redo of the active document.
void uiUndo(Editor& ed);
void uiRedo(Editor& ed);
bool uiCanUndo();
bool uiCanRedo();
void uiEndMerge();
// Records an undo step for an edit made directly on the nodes (call BEFORE changing them).
void uiRecordUndo(Editor& ed, const std::string& label, const std::string& mergeKey = {});
void uiChanged(); // call after changing nodes directly (dirty, thumbnails, Show in Play)

// Screen size the canvas emulates (pixels); the document's reference resolution scales it.
void uiSetScreenSize(vec2 size);
vec2 uiScreenSize();
void uiSetZoom(float zoom); // 0 = fit
// Preview: input goes to the UI; leaving it restores the document as it was.
void uiSetPreview(Editor& ed, bool on);
bool uiPreview();
// Preview helpers for tests and captures: mouse at a point in UI units (down / up).
void uiPreviewPointer(vec2 uiPoint, bool down);
int uiPreviewClicks();            // clicks on buttons (and other click targets) since the preview started
const std::string& uiPreviewLog(); // "Clicked 'resume'"
// Show the document over the running game in Play.
void uiSetShowInPlay(bool on);

// --- Editor integration ---
void drawUiEditor(Editor& ed);           // the window (call every frame)
void updateUiEditor(Editor& ed, float dt); // Show in Play, every frame (also with the window closed)
bool uiEditorHasFocus();                 // the UI Editor window (or a child) had the keyboard last frame
void registerUiEditorCommands(Editor& ed);
// A document's thumbnail: rendered at its reference aspect, at most `size` pixels wide / tall.
Image renderUiThumbnail(Editor& ed, const std::string& absolutePath, u32 size);
void shutdownUiEditor(); // releases GPU targets (before the device goes)
// For captures: which inspector sections are open, the canvas's hover outline, etc.
void uiShowAllInspectorSections(bool open);
void uiSetMaximized(bool on); // the editor over the whole dock space (Shift+Space)
void uiOpenAnchorPresets(); // opens the anchor preset grid of the selected node (next frame)

} // namespace sd::editor
