#pragma once
// Shared state of the UI Editor's files (UiEditor.cpp, UiEditorPanels.cpp). Internal.
#include "UiEditor.h"
#include <imgui.h>
#include <memory>

namespace sd::editor::uied {

// One open document.
struct Doc {
    std::string path;  // absolute
    std::string title; // file name without .ui.json
    std::unique_ptr<UiContext> ctx;
    UiNode* root = nullptr; // the document's root node (a child of ctx->root())
    ui::DocumentInfo info;
    std::vector<std::string> undo, redo, undoLabels, redoLabels;
    std::string mergeKey;
    std::string saved;  // JSON text when last loaded / saved
    u64 serial = 1;     // goes up with every change
    u64 savedSerial = 1;
    // Selection: index paths from the root ("" = the root, "0/2" = third child of the first child).
    std::vector<std::string> selection;
    std::string active;
    // View
    float zoom = 0.0f; // 0: fit on the next frame
    bool fit = false;   // zoom follows the canvas size (until zoomed)
    float fitZoom = 0.0f;
    vec2 pan{0.0f};    // canvas offset of the screen's centre from the canvas's centre (ImGui pixels)
    UiRenderTarget target;
    // Preview
    bool preview = false;
    std::string previewSnapshot;
    Input input;
    int clicks = 0;
    std::string log;
    vec2 previewMouse{-100000.0f};
    bool previewDown = false;
    // Show in Play
    bool showInPlay = false;
    u32 overlayHandle = 0;
    u64 overlaySerial = 0;
    const void* overlayScene = nullptr;
};

struct State {
    std::vector<std::unique_ptr<Doc>> docs;
    int active = -1;
    int selectTab = -1;   // the tab bar selects this tab next frame
    int askClose = -1;    // close with unsaved changes: Save / Discard / Cancel
    bool focused = false; // the window had focus last frame
    bool focusWindow = false;
    int focusFrames = 0;
    bool maximized = false; // Shift+Space: the editor covers the whole dock space
    vec2 screen{1920.0f, 1080.0f};
    int screenPreset = 0; // index into kScreenPresets; custom = last
    bool grid = true;
    float gridSize = 10.0f;
    bool snap = true;
    bool safeArea = true;
    bool bounds = true;   // outlines of every node
    vec4 background{0.20f, 0.23f, 0.29f, 1.0f};
    std::string clipboard; // JSON array of nodes
    std::string renaming;  // path of the hierarchy row being renamed
    std::string renameBuffer;
    bool renameFocus = false;
    std::string inspectorState = "all"; // which style state the inspector edits: all, normal, hover...
    bool sectionsOpen = false;          // captures: every inspector section open
    int sectionsGeneration = 0;
    bool openAnchorPopup = false; // capture: open the anchor preset grid once
    std::string hoverPath; // hierarchy row under the mouse: outlined on the canvas
};

State& state();
Doc* doc();                    // the active document or nullptr
FontRef& uiFont(bool bold);    // Inter from the editor's fonts folder
UiTheme documentTheme();       // UiTheme::dark() with those fonts

// Paths and nodes.
std::string pathOf(const Doc& d, const UiNode* n);
UiNode* nodeAt(const Doc& d, const std::string& path);
std::vector<UiNode*> selectedNodes(Doc& d);
UiNode* activeNode(Doc& d);
void setSelection(Doc& d, const std::vector<UiNode*>& nodes, UiNode* active = nullptr);
bool isContainer(const UiNode& n);
const char* kindIcon(const std::string& type);
std::string kindLabel(const std::string& type);
std::string nodeLabel(const UiNode& n);

// Edits (UiEditor.cpp).
void record(Editor& ed, Doc& d, const std::string& label, const std::string& mergeKey = {});
void changed(Doc& d);
void relayout(Doc& d);
std::string uniqueName(Doc& d, const std::string& base);
// Applies `fn` to every selected node (one undo step, merged by mergeKey).
void editSelected(Editor& ed, Doc& d, const std::string& label, const std::string& mergeKey,
                  const std::function<void(UiNode&)>& fn);
void deleteNodes(Editor& ed, Doc& d, const std::vector<UiNode*>& nodes);
void copySelection(Doc& d);
void pasteInto(Editor& ed, Doc& d, UiNode* parent);
void moveInParent(Editor& ed, Doc& d, UiNode* n, int delta);
UiRect parentInner(UiNode* n); // the parent's inner box in document UI units

// Panels (UiEditorPanels.cpp).
void drawPalette(Editor& ed, Doc& d);
void drawHierarchyPanel(Editor& ed, Doc& d);
void drawInspectorPanel(Editor& ed, Doc& d);
void drawAnchorPresetGrid(Editor& ed, Doc& d, UiNode& n);

float scale(); // ImGui UI scale
ImVec4 kindColor(const std::string& type);

} // namespace sd::editor::uied
