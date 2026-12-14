// UI Editor: documents, undo, the canvas and its tools (see UiEditor.h). The palette,
// hierarchy and inspector are in UiEditorPanels.cpp.
#include "UiEditorInternal.h"
#include "Theme.h"
#include "Thumbnails.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace sd::editor {

namespace fs = std::filesystem;
using namespace uied;

namespace uied {

namespace {

State g_state;

struct ScreenPreset {
    const char* label;
    vec2 size;
};
const ScreenPreset kScreenPresets[] = {
    {"1920 x 1080  (Full HD)", {1920.0f, 1080.0f}},
    {"1280 x 720  (HD)", {1280.0f, 720.0f}},
    {"2560 x 1440  (QHD)", {2560.0f, 1440.0f}},
    {"1080 x 1920  (Portrait)", {1080.0f, 1920.0f}},
    {"2400 x 1080  (Phone)", {2400.0f, 1080.0f}},
    {"1024 x 768  (4:3)", {1024.0f, 768.0f}},
};
constexpr int kCustomPreset = static_cast<int>(sizeof(kScreenPresets) / sizeof(kScreenPresets[0]));
constexpr size_t kUndoLimit = 200;

// Canvas interaction (one drag at a time).
struct Drag {
    enum Kind { None, Move, Resize, Pan, Reorder } kind = None;
    vec2 startMouse{0.0f}; // ImGui pixels
    UiRect startRect;      // the active node, UI units
    std::vector<std::pair<std::string, UiRect>> starts; // every moved node
    int hx = 0, hy = 0;    // resize handle
    vec2 startPan{0.0f};
    bool moved = false;
    std::string mergeKey;
    std::string path;      // the dragged node
    size_t reorderIndex = static_cast<size_t>(-1);
};
Drag g_drag;
int g_dragSerial = 0;

struct Guide {
    vec2 a, b; // UI units
};
std::vector<Guide> g_guides;

const char* kSafeLabel = "Title safe 90%";

} // namespace

State& state() { return g_state; }

Doc* doc() {
    State& s = g_state;
    if (s.active < 0 || s.active >= static_cast<int>(s.docs.size())) return nullptr;
    return s.docs[static_cast<size_t>(s.active)].get();
}

float scale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

// The documents' fonts (GPU textures once drawn: released in shutdownUiEditor).
FontRef g_regular, g_semibold;
bool g_fontsTried = false;

FontRef& uiFont(bool bold) {
    FontRef& regular = g_regular;
    FontRef& semibold = g_semibold;
    bool& tried = g_fontsTried;
    if (!tried) {
        tried = true;
        std::string dir = theme::fonts().dir;
#ifdef SD_EDITOR_FONTS_DIR
        if (dir.empty()) dir = std::string(SD_EDITOR_FONTS_DIR) + "/";
#endif
        regular = Font::fromFile(dir + "Inter-Regular.ttf");
        semibold = Font::fromFile(dir + "Inter-SemiBold.ttf");
        if (!semibold) semibold = regular;
    }
    return bold ? semibold : regular;
}

UiTheme documentTheme() {
    UiTheme t = UiTheme::dark();
    t.font = uiFont(false);
    t.bold = uiFont(true);
    return t;
}

// --- Paths --------------------------------------------------------------------------

std::string pathOf(const Doc& d, const UiNode* n) {
    if (!n || n == d.root) return {};
    std::vector<size_t> idx;
    for (const UiNode* p = n; p && p != d.root; p = p->parent()) {
        if (!p->parent()) return "?";
        idx.push_back(p->indexInParent());
    }
    std::string s;
    for (auto it = idx.rbegin(); it != idx.rend(); ++it) {
        if (!s.empty()) s += '/';
        s += std::to_string(*it);
    }
    return s;
}

UiNode* nodeAt(const Doc& d, const std::string& path) {
    if (!d.root) return nullptr;
    if (path.empty()) return d.root;
    UiNode* n = d.root;
    size_t i = 0;
    while (i <= path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        const size_t k = static_cast<size_t>(std::strtoul(path.c_str() + i, nullptr, 10));
        if (k >= n->children().size() || n->children()[k]->removed()) return nullptr;
        n = n->children()[k].get();
        i = j + 1;
    }
    return n;
}

std::vector<UiNode*> selectedNodes(Doc& d) {
    std::vector<UiNode*> out;
    for (const std::string& p : d.selection)
        if (UiNode* n = nodeAt(d, p)) out.push_back(n);
    return out;
}

UiNode* activeNode(Doc& d) {
    if (d.selection.empty()) return nullptr;
    return nodeAt(d, d.active);
}

void setSelection(Doc& d, const std::vector<UiNode*>& nodes, UiNode* active) {
    d.selection.clear();
    for (UiNode* n : nodes)
        if (n) d.selection.push_back(pathOf(d, n));
    if (!active && !nodes.empty()) active = nodes.back();
    d.active = active ? pathOf(d, active) : std::string();
}

bool isContainer(const UiNode& n) {
    const std::string t = n.typeName();
    return t == "node" || t == "panel" || t == "scroll";
}

const char* kindIcon(const std::string& t) {
    if (t == "node") return ICON_FA_VECTOR_SQUARE;
    if (t == "row") return ICON_FA_TABLE_COLUMNS;
    if (t == "column") return ICON_FA_BARS;
    if (t == "panel") return ICON_FA_SQUARE;
    if (t == "label") return ICON_FA_FONT;
    if (t == "image") return ICON_FA_IMAGE;
    if (t == "button") return ICON_FA_HAND_POINTER;
    if (t == "toggle") return ICON_FA_TOGGLE_ON;
    if (t == "slider") return ICON_FA_SLIDERS;
    if (t == "progress") return ICON_FA_BARS_PROGRESS;
    if (t == "scroll") return ICON_FA_SCROLL;
    if (t == "input") return ICON_FA_I_CURSOR;
    if (t == "dropdown") return ICON_FA_CARET_DOWN;
    return ICON_FA_SQUARE;
}

std::string kindLabel(const std::string& t) {
    if (t == "node") return "Container";
    if (t == "row") return "Row";
    if (t == "column") return "Column";
    if (t == "panel") return "Panel";
    if (t == "label") return "Label";
    if (t == "image") return "Image";
    if (t == "button") return "Button";
    if (t == "toggle") return "Toggle";
    if (t == "slider") return "Slider";
    if (t == "progress") return "Progress Bar";
    if (t == "scroll") return "Scroll View";
    if (t == "input") return "Text Input";
    if (t == "dropdown") return "Dropdown";
    return t;
}

ImVec4 kindColor(const std::string& t) {
    if (t == "node" || t == "row" || t == "column") return ImVec4(0.62f, 0.66f, 0.74f, 1.0f);
    if (t == "panel" || t == "scroll") return ImVec4(0.45f, 0.70f, 1.0f, 1.0f);
    if (t == "label") return ImVec4(0.92f, 0.80f, 0.45f, 1.0f);
    if (t == "image") return ImVec4(0.80f, 0.55f, 0.90f, 1.0f);
    return ImVec4(0.45f, 0.85f, 0.60f, 1.0f); // interactive widgets
}

std::string nodeLabel(const UiNode& n) {
    if (!n.id().empty()) return n.id();
    return kindLabel(n.typeName());
}

UiRect parentInner(UiNode* n) {
    UiNode* p = n ? n->parent() : nullptr;
    if (!p) return {};
    const UiEdges& pad = p->layout.padding;
    const UiRect& r = p->rect();
    return {r.pos + vec2(pad.left, pad.top), glm::max(r.size - pad.size(), vec2(0.0f))};
}

// --- Documents ------------------------------------------------------------------------

namespace {

std::string snapshotOf(const Doc& d) { return d.root ? ui::saveDocument(*d.root, d.info).dump() : std::string(); }

bool loadInto(Doc& d, const ui::Json& json, std::string* error) {
    if (d.root) d.root->remove();
    d.root = nullptr;
    d.ctx->layout(g_state.screen); // drops the removed tree
    ui::LoadOptions o;
    UiNode* root = ui::loadDocument(json, d.ctx->root(), o, &d.info, error);
    if (!root) return false;
    d.root = root;
    d.ctx->setReferenceResolution(d.info.reference, d.info.match);
    d.ctx->layout(g_state.screen);
    return true;
}

std::unique_ptr<Doc> makeDoc() {
    auto d = std::make_unique<Doc>();
    d->ctx = std::make_unique<UiContext>();
    d->ctx->setTheme(documentTheme());
    d->input.onMouseMove(vec2(-100000.0f), vec2(0.0f));
    return d;
}

std::string titleOf(const std::string& path) {
    std::string name = fs::path(path).filename().string();
    if (name.size() > 8 && name.compare(name.size() - 8, 8, ".ui.json") == 0) name.resize(name.size() - 8);
    return name;
}

ui::Json defaultDocument() {
    return ui::Json::parse(R"({
  "format": "standard.ui", "version": 1, "reference": [1920, 1080], "match": 0.5,
  "root": { "type": "node", "name": "root", "anchor": [0, 0], "width": "100%", "height": "100%",
    "children": [
      { "type": "panel", "name": "Panel", "anchor": [0.5, 0.5], "width": 560, "padding": [40, 36], "gap": 16,
        "children": [
          { "type": "label", "name": "Title", "text": "<b>New UI</b>", "fontSize": 44, "textAlign": "center" },
          { "type": "button", "name": "Button", "text": "Button" }
        ] }
    ] }
})");
}

std::string stripDigits(std::string s) {
    while (!s.empty() && std::isdigit(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s.empty() ? std::string("Node") : s;
}

void renameCopies(Doc& d, ui::Json& j, std::vector<std::string>& taken) {
    if (auto it = j.find("name"); it != j.end() && it->is_string()) {
        const std::string base = stripDigits(it->get<std::string>());
        std::string name = base;
        for (int i = 2; d.root->find(name) || std::find(taken.begin(), taken.end(), name) != taken.end(); ++i)
            name = base + std::to_string(i);
        taken.push_back(name);
        *it = name;
    }
    if (auto it = j.find("children"); it != j.end() && it->is_array())
        for (ui::Json& c : *it) renameCopies(d, c, taken);
}

ui::Json widgetJson(const std::string& kind, bool absolute) {
    ui::Json j;
    if (kind == "row") {
        j = {{"type", "node"}, {"direction", "row"}, {"gap", 12}, {"align", "center"}, {"minWidth", 64}, {"minHeight", 40}};
    } else if (kind == "column") {
        j = {{"type", "node"}, {"gap", 12}, {"minWidth", 64}, {"minHeight", 40}};
    } else {
        j = {{"type", kind}};
    }
    if (kind == "node" && absolute) j["width"] = 320, j["height"] = 200;
    if (kind == "panel") {
        j["padding"] = 24;
        j["gap"] = 12;
        if (absolute) j["width"] = 480, j["height"] = 320;
    }
    if (kind == "label") j["text"] = "Label";
    if (kind == "button") j["text"] = "Button";
    if (kind == "image") j["width"] = 128, j["height"] = 128;
    if (kind == "toggle") j["text"] = "Toggle", j["on"] = true;
    if (kind == "slider") j["width"] = 360, j["value"] = 0.5;
    if (kind == "progress") j["width"] = 360, j["height"] = 24, j["value"] = 0.6;
    if (kind == "scroll") j["width"] = 400, j["height"] = 300;
    if (kind == "input") j["width"] = 360, j["placeholder"] = "Type here...";
    if (kind == "dropdown") j["width"] = 360, j["options"] = {"Low", "Medium", "High"}, j["selected"] = 1;
    return j;
}

std::string nameBaseFor(const std::string& kind) {
    std::string base = kindLabel(kind);
    base.erase(std::remove(base.begin(), base.end(), ' '), base.end());
    return base;
}

} // namespace

void relayout(Doc& d) { d.ctx->layout(g_state.screen); }

void changed(Doc& d) {
    ++d.serial;
    relayout(d);
}

void record(Editor& ed, Doc& d, const std::string& label, const std::string& mergeKey) {
    (void)ed;
    if (d.preview) return; // preview changes are thrown away
    if (!mergeKey.empty() && mergeKey == d.mergeKey && !d.undo.empty()) return;
    d.mergeKey = mergeKey;
    d.undo.push_back(snapshotOf(d));
    d.undoLabels.push_back(label);
    if (d.undo.size() > kUndoLimit) {
        d.undo.erase(d.undo.begin());
        d.undoLabels.erase(d.undoLabels.begin());
    }
    d.redo.clear();
    d.redoLabels.clear();
}

std::string uniqueName(Doc& d, const std::string& base) {
    std::string name = base;
    for (int i = 2; d.root && d.root->find(name); ++i) name = base + std::to_string(i);
    return name;
}

void editSelected(Editor& ed, Doc& d, const std::string& label, const std::string& mergeKey, const std::function<void(UiNode&)>& fn) {
    std::vector<UiNode*> nodes = selectedNodes(d);
    if (nodes.empty() && d.root) nodes.push_back(d.root); // nothing selected: the inspector shows the root
    if (nodes.empty()) return;
    record(ed, d, label, mergeKey);
    for (UiNode* n : nodes) fn(*n);
    changed(d);
}

void deleteNodes(Editor& ed, Doc& d, const std::vector<UiNode*>& nodesIn) {
    std::vector<UiNode*> nodes;
    for (UiNode* n : nodesIn)
        if (n && n != d.root) nodes.push_back(n);
    if (nodes.empty()) return;
    record(ed, d, nodes.size() == 1 ? "Delete " + nodeLabel(*nodes[0]) : "Delete " + std::to_string(nodes.size()) + " Nodes");
    UiNode* parent = nodes.back()->parent();
    for (UiNode* n : nodes) n->remove();
    changed(d);
    setSelection(d, parent && parent != d.root ? std::vector<UiNode*>{parent} : std::vector<UiNode*>{});
}

void copySelection(Doc& d) {
    ui::Json arr = ui::Json::array();
    for (UiNode* n : selectedNodes(d))
        if (n != d.root) arr.push_back(ui::nodeToJson(*n));
    if (!arr.empty()) g_state.clipboard = arr.dump();
}

void pasteInto(Editor& ed, Doc& d, UiNode* parent) {
    if (g_state.clipboard.empty() || !d.root) return;
    ui::Json arr = ui::Json::parse(g_state.clipboard, nullptr, false);
    if (!arr.is_array() || arr.empty()) return;
    if (!parent) parent = d.root;
    record(ed, d, "Paste");
    std::vector<std::string> taken;
    std::vector<UiNode*> made;
    for (ui::Json& j : arr) {
        renameCopies(d, j, taken);
        if (UiNode* n = ui::nodeFromJson(j, *parent)) made.push_back(n);
    }
    changed(d);
    setSelection(d, made);
}

void moveInParent(Editor& ed, Doc& d, UiNode* n, int delta) {
    if (!n || n == d.root || !n->parent()) return;
    const int idx = static_cast<int>(n->indexInParent()) + delta;
    if (idx < 0 || idx >= static_cast<int>(n->parent()->children().size())) return;
    record(ed, d, delta < 0 ? "Move Up" : "Move Down");
    n->setIndexInParent(static_cast<size_t>(idx));
    changed(d);
    setSelection(d, {n});
}

} // namespace uied

// --- Public API -----------------------------------------------------------------------

bool openUiDocument(Editor& ed, const std::string& pathIn) {
    State& s = g_state;
    const std::string path = fs::path(ed.assetAbsolute(pathIn)).lexically_normal().generic_string();
    for (size_t i = 0; i < s.docs.size(); ++i) {
        if (s.docs[i]->path == path) {
            setActiveUiDocument(static_cast<int>(i));
            panels().uiEditor = true;
            s.focusWindow = true;
            return true;
        }
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        ed.notify("Could not open " + pathIn, NotifyKind::Error);
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ui::Json json = ui::Json::parse(text, nullptr, false);
    std::string error = json.is_discarded() ? "not valid JSON" : "";
    auto d = makeDoc();
    d->path = path;
    d->title = titleOf(path);
    if (error.empty() && !loadInto(*d, json, &error)) {
        if (error.empty()) error = "unreadable";
    }
    if (!error.empty()) {
        ed.notify(fs::path(path).filename().string() + ": " + error, NotifyKind::Error);
        return false;
    }
    d->saved = snapshotOf(*d);
    s.docs.push_back(std::move(d));
    setActiveUiDocument(static_cast<int>(s.docs.size()) - 1);
    panels().uiEditor = true;
    s.focusWindow = true;
    return true;
}

std::string createUiDocument(Editor& ed, const std::string& folderIn, const std::string& name) {
    const std::string folder = folderIn.empty() ? ed.assetAbsolute("ui") : ed.assetAbsolute(folderIn);
    std::error_code ec;
    fs::create_directories(folder, ec);
    std::string stem = name.empty() ? std::string("New UI") : name;
    std::string path = folder + "/" + stem + ".ui.json";
    for (int i = 2; fs::exists(path, ec); ++i) path = folder + "/" + stem + " " + std::to_string(i) + ".ui.json";
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        ed.notify("Could not write " + path, NotifyKind::Error);
        return {};
    }
    out << defaultDocument().dump(2) << '\n';
    out.close();
    const std::string rel = ed.assetRelative(path);
    return rel.empty() ? fs::path(path).generic_string() : rel;
}

void newUiDocument(Editor& ed) {
    const std::string rel = createUiDocument(ed, "ui", "New UI");
    if (rel.empty()) return;
    ed.revealAsset(rel);
    openUiDocument(ed, rel);
}

bool saveUiDocument(Editor& ed) {
    Doc* d = doc();
    if (!d || !d->root) return false;
    if (d->preview) uiSetPreview(ed, false);
    std::string error;
    if (!ui::saveDocumentFile(d->path, *d->root, d->info, nullptr, &error)) {
        ed.notify("Could not save " + d->title + ": " + error, NotifyKind::Error);
        return false;
    }
    d->saved = snapshotOf(*d);
    d->savedSerial = d->serial;
    ed.notify("Saved " + fs::path(d->path).filename().string(), NotifyKind::Success);
    return true;
}

bool uiDocumentDirty(int index) {
    State& s = g_state;
    if (index < 0 || index >= static_cast<int>(s.docs.size())) return false;
    Doc& d = *s.docs[static_cast<size_t>(index)];
    if (d.serial == d.savedSerial) return false;
    const std::string now = d.preview ? d.previewSnapshot : snapshotOf(d);
    if (now == d.saved) {
        d.savedSerial = d.serial;
        return false;
    }
    return true;
}

bool closeUiDocument(Editor& ed, int index, bool force) {
    (void)ed;
    State& s = g_state;
    if (index < 0 || index >= static_cast<int>(s.docs.size())) return false;
    if (!force && uiDocumentDirty(index)) {
        s.askClose = index;
        return false;
    }
    Doc& d = *s.docs[static_cast<size_t>(index)];
    if (d.overlayHandle && ed.playing())
        if (UiNode* n = ed.app().scene()->ui().byHandle(d.overlayHandle)) n->remove();
    s.docs.erase(s.docs.begin() + index);
    if (s.active >= static_cast<int>(s.docs.size())) s.active = static_cast<int>(s.docs.size()) - 1;
    else if (s.active > index) --s.active;
    s.selectTab = s.active;
    return true;
}

int uiDocumentCount() { return static_cast<int>(g_state.docs.size()); }
int activeUiDocument() { return g_state.active; }
void setActiveUiDocument(int index) {
    State& s = g_state;
    if (index < 0 || index >= static_cast<int>(s.docs.size())) return;
    s.active = index;
    s.selectTab = index;
    relayout(*s.docs[static_cast<size_t>(index)]);
}
std::string uiDocumentPath(int index) {
    if (index < 0 || index >= uiDocumentCount()) return {};
    return g_state.docs[static_cast<size_t>(index)]->path;
}

UiNode* uiDocRoot() { return doc() ? doc()->root : nullptr; }
UiContext* uiDocContext() { return doc() ? doc()->ctx.get() : nullptr; }
ui::DocumentInfo* uiDocInfo() { return doc() ? &doc()->info : nullptr; }

UiNode* uiAddWidget(Editor& ed, const std::string& kind, UiNode* parent, const vec2* at, size_t index) {
    Doc* d = doc();
    if (!d || !d->root) return nullptr;
    if (!parent) {
        parent = activeNode(*d);
        while (parent && parent != d->root && !isContainer(*parent)) parent = parent->parent();
        if (!parent) parent = d->root;
    }
    // Absolute in the root or in a container whose children are all absolute; else in the flow.
    bool absolute = parent == d->root;
    if (!absolute) {
        bool anyFlow = false, any = false;
        for (const auto& c : parent->children()) {
            if (c->removed()) continue;
            any = true;
            anyFlow = anyFlow || !c->layout.absolute;
        }
        absolute = any && !anyFlow;
    }
    ui::Json j = widgetJson(kind, absolute);
    j["name"] = uniqueName(*d, nameBaseFor(kind));
    if (absolute) {
        const UiEdges& pad = parent->layout.padding;
        const UiRect inner{parent->rect().pos + vec2(pad.left, pad.top), parent->rect().size - pad.size()};
        const vec2 p = at ? *at : inner.center();
        j["anchor"] = {0.5, 0.5};
        j["offset"] = {std::round(p.x - inner.center().x), std::round(p.y - inner.center().y)};
    }
    record(ed, *d, "Add " + kindLabel(kind));
    std::string error;
    UiNode* n = ui::nodeFromJson(j, *parent, {}, &error, index);
    if (!n) {
        ed.notify("Could not add " + kind + ": " + error, NotifyKind::Error);
        return nullptr;
    }
    changed(*d);
    setSelection(*d, {n});
    return n;
}

bool uiReparent(Editor& ed, UiNode* node, UiNode* parent, size_t index) {
    Doc* d = doc();
    if (!d || !node || !parent || node == d->root) return false;
    for (UiNode* p = parent; p; p = p->parent())
        if (p == node) return false;
    const UiRect before = node->rect();
    record(ed, *d, "Reparent " + nodeLabel(*node));
    if (node->parent() == parent) {
        size_t from = node->indexInParent();
        if (index != static_cast<size_t>(-1) && index > from) --index; // the node itself leaves its slot
        node->setIndexInParent(index == static_cast<size_t>(-1) ? parent->children().size() : index);
    } else {
        parent->adopt(*node);
        if (index != static_cast<size_t>(-1)) node->setIndexInParent(index);
    }
    relayout(*d);
    if (node->layout.absolute) {
        // Same place on screen in the new parent.
        const UiRect inner = parentInner(node);
        const UiLayout& L = node->layout;
        node->layout.offset = glm::round(before.pos - inner.pos - L.anchor * inner.size + L.pivot * before.size);
    }
    changed(*d);
    setSelection(*d, {node});
    return true;
}

namespace {

// Size value for `px` keeping the unit's meaning where it can (percent stays percent).
UiSize resized(const UiSize& old, float pixels, float base) {
    if (old.unit == UiUnit::Percent && base > 0.0f) return percent(std::round(pixels / base * 1000.0f) / 10.0f);
    return px(std::round(pixels));
}

void placeRect(UiNode* node, const UiRect& rect) {
    const UiRect cur = node->rect();
    const UiRect inner = parentInner(node);
    UiLayout& L = node->layout;
    const bool sizeX = std::fabs(rect.size.x - cur.size.x) > 0.01f;
    const bool sizeY = std::fabs(rect.size.y - cur.size.y) > 0.01f;
    if (sizeX) L.width = resized(L.width, rect.size.x, inner.size.x);
    if (sizeY) L.height = resized(L.height, rect.size.y, inner.size.y);
    if (L.absolute) L.offset = glm::round(rect.pos - inner.pos - L.anchor * inner.size + L.pivot * rect.size);
}

} // namespace

void uiSetRect(Editor& ed, UiNode* node, const UiRect& rect, const std::string& mergeKey) {
    Doc* d = doc();
    if (!d || !node || node == d->root) return;
    record(ed, *d, rect.size == node->rect().size ? "Move " + nodeLabel(*node) : "Resize " + nodeLabel(*node), mergeKey);
    placeRect(node, rect);
    changed(*d);
}

void uiApplyAnchorPreset(Editor& ed, UiNode* node, int h, int v, bool keepPosition) {
    Doc* d = doc();
    if (!d || !node || node == d->root) return;
    record(ed, *d, "Anchor Preset");
    const UiRect r = node->rect();
    const UiRect inner = parentInner(node);
    UiLayout& L = node->layout;
    L.absolute = true;
    const int axes[2] = {h, v};
    for (int a = 0; a < 2; ++a) {
        const int k = axes[a];
        UiSize& size = a == 0 ? L.width : L.height;
        if (k == 3) {
            L.anchor[a] = 0.0f;
            L.pivot[a] = 0.0f;
            size = fill();
            L.offset[a] = 0.0f;
            continue;
        }
        const float t = static_cast<float>(k) * 0.5f;
        L.anchor[a] = t;
        L.pivot[a] = t;
        if (size.unit == UiUnit::Fill || size.unit == UiUnit::Auto) size = px(std::round(r.size[a]));
        L.offset[a] = keepPosition ? std::round(r.pos[a] - inner.pos[a] - t * inner.size[a] + t * r.size[a]) : 0.0f;
    }
    changed(*d);
}

UiRect uiNodeRect(UiNode* node) { return node ? node->rect() : UiRect{}; }
void uiLayoutNow() {
    if (Doc* d = doc()) relayout(*d);
}

void uiSelect(UiNode* node, bool add) {
    Doc* d = doc();
    if (!d) return;
    if (!node) {
        d->selection.clear();
        d->active.clear();
        return;
    }
    std::vector<UiNode*> nodes = add ? selectedNodes(*d) : std::vector<UiNode*>{};
    if (std::find(nodes.begin(), nodes.end(), node) == nodes.end()) nodes.push_back(node);
    setSelection(*d, nodes, node);
}

std::vector<UiNode*> uiSelection() { return doc() ? selectedNodes(*doc()) : std::vector<UiNode*>{}; }

void uiDeleteSelection(Editor& ed) {
    if (Doc* d = doc()) deleteNodes(ed, *d, selectedNodes(*d));
}

void uiCopySelection() {
    if (Doc* d = doc()) copySelection(*d);
}

void uiPaste(Editor& ed) {
    Doc* d = doc();
    if (!d) return;
    UiNode* parent = activeNode(*d);
    while (parent && parent != d->root && !isContainer(*parent)) parent = parent->parent();
    pasteInto(ed, *d, parent);
}

std::vector<UiNode*> uiDuplicateSelection(Editor& ed) {
    Doc* d = doc();
    std::vector<UiNode*> made;
    if (!d) return made;
    std::vector<UiNode*> nodes;
    for (UiNode* n : selectedNodes(*d))
        if (n != d->root) nodes.push_back(n);
    if (nodes.empty()) return made;
    record(ed, *d, "Duplicate");
    std::vector<std::string> taken;
    for (UiNode* n : nodes) {
        ui::Json j = ui::nodeToJson(*n);
        renameCopies(*d, j, taken);
        if (n->layout.absolute && j.contains("offset")) {
            j["offset"][0] = j["offset"][0].get<float>() + 20.0f;
            j["offset"][1] = j["offset"][1].get<float>() + 20.0f;
        } else if (n->layout.absolute) {
            j["offset"] = {20, 20};
        }
        if (UiNode* c = ui::nodeFromJson(j, *n->parent(), {}, nullptr, n->indexInParent() + 1)) made.push_back(c);
    }
    changed(*d);
    setSelection(*d, made);
    return made;
}

void uiRecordUndo(Editor& ed, const std::string& label, const std::string& mergeKey) {
    if (Doc* d = doc()) record(ed, *d, label, mergeKey);
}
void uiChanged() {
    if (Doc* d = doc()) changed(*d);
}

namespace {
void restore(Doc& d, const std::string& snapshot) {
    const std::vector<std::string> sel = d.selection;
    const std::string active = d.active;
    loadInto(d, ui::Json::parse(snapshot), nullptr);
    d.selection.clear();
    for (const std::string& p : sel)
        if (nodeAt(d, p)) d.selection.push_back(p);
    d.active = nodeAt(d, active) ? active : (d.selection.empty() ? std::string() : d.selection.back());
    ++d.serial;
}
} // namespace

void uiUndo(Editor& ed) {
    Doc* d = doc();
    if (!d || d->undo.empty()) return;
    if (d->preview) uiSetPreview(ed, false);
    d->redo.push_back(snapshotOf(*d));
    d->redoLabels.push_back(d->undoLabels.back());
    const std::string snap = std::move(d->undo.back());
    d->undo.pop_back();
    d->undoLabels.pop_back();
    d->mergeKey.clear();
    restore(*d, snap);
}

void uiRedo(Editor& ed) {
    Doc* d = doc();
    if (!d || d->redo.empty()) return;
    if (d->preview) uiSetPreview(ed, false);
    d->undo.push_back(snapshotOf(*d));
    d->undoLabels.push_back(d->redoLabels.back());
    const std::string snap = std::move(d->redo.back());
    d->redo.pop_back();
    d->redoLabels.pop_back();
    d->mergeKey.clear();
    restore(*d, snap);
}

bool uiCanUndo() { return doc() && !doc()->undo.empty(); }
bool uiCanRedo() { return doc() && !doc()->redo.empty(); }
void uiEndMerge() {
    if (Doc* d = doc()) d->mergeKey.clear();
}

void uiSetScreenSize(vec2 size) {
    State& s = g_state;
    s.screen = glm::max(size, vec2(16.0f));
    s.screenPreset = kCustomPreset;
    for (int i = 0; i < kCustomPreset; ++i)
        if (kScreenPresets[i].size == s.screen) s.screenPreset = i;
    for (auto& d : s.docs) {
        d->zoom = 0.0f;
        relayout(*d);
    }
}
vec2 uiScreenSize() { return g_state.screen; }
void uiSetZoom(float zoom) {
    if (Doc* d = doc()) {
        d->zoom = zoom;
        d->pan = vec2(0.0f);
    }
}

void uiSetPreview(Editor& ed, bool on) {
    (void)ed;
    Doc* d = doc();
    if (!d || d->preview == on) return;
    if (on) {
        d->previewSnapshot = snapshotOf(*d);
        d->preview = true;
        d->clicks = 0;
        d->log.clear();
        // Every click target reports clicks; changes are logged.
        std::function<void(UiNode&)> hook = [&](UiNode& n) {
            const std::string label = nodeLabel(n);
            Doc* dd = d;
            if (n.focusable() || dynamic_cast<UiButton*>(&n)) {
                n.onClick([dd, label] {
                    ++dd->clicks;
                    dd->log = "Clicked '" + label + "'";
                });
            }
            n.onChange([dd, label](float v) {
                char buf[96];
                std::snprintf(buf, sizeof(buf), "'%s' changed to %g", label.c_str(), static_cast<double>(v));
                dd->log = buf;
            });
            n.onSubmit([dd, label](const std::string& text) { dd->log = "'" + label + "' submitted \"" + text + "\""; });
            for (const auto& c : n.children()) hook(*c);
        };
        if (d->root) hook(*d->root);
        d->input = Input();
        d->input.onMouseMove(vec2(-100000.0f), vec2(0.0f));
    } else {
        d->preview = false;
        const std::string snap = std::move(d->previewSnapshot);
        d->previewSnapshot.clear();
        d->ctx->setFocus(nullptr);
        d->ctx->closePopup();
        restore(*d, snap);
        --d->serial; // nothing changed
        d->input = Input();
        d->input.onMouseMove(vec2(-100000.0f), vec2(0.0f));
    }
}

bool uiPreview() { return doc() && doc()->preview; }

void uiPreviewPointer(vec2 uiPoint, bool down) {
    Doc* d = doc();
    if (!d || !d->preview) return;
    // One update at the screen size: UI units -> pixels.
    const float sc = UiContext::computeScale(g_state.screen, d->info.reference, d->info.match);
    const vec2 p = uiPoint * sc;
    d->input.beginFrame();
    d->input.onMouseMove(p, p - d->input.mousePosition() + vec2(0.001f));
    if (down != d->previewDown) d->input.onMouseButton(MouseButton::Left, down);
    d->previewDown = down;
    d->ctx->update(d->input, g_state.screen, 1.0f / 60.0f);
}

int uiPreviewClicks() { return doc() ? doc()->clicks : 0; }
const std::string& uiPreviewLog() {
    static const std::string none;
    return doc() ? doc()->log : none;
}

void uiSetShowInPlay(bool on) {
    if (Doc* d = doc()) d->showInPlay = on;
}

bool uiEditorHasFocus() { return g_state.focused && doc(); }

void uiShowAllInspectorSections(bool open) {
    g_state.sectionsOpen = open;
    ++g_state.sectionsGeneration;
}

void uiSetMaximized(bool on) {
    if (g_state.maximized == on) return;
    g_state.maximized = on;
    g_state.focusWindow = true; // the maximized window, or the docked tab again
}

void uiOpenAnchorPresets() { g_state.openAnchorPopup = true; }

void shutdownUiEditor() {
    g_state.docs.clear();
    g_state.active = -1;
    g_state.clipboard.clear();
    g_regular.reset();
    g_semibold.reset();
    g_fontsTried = false;
}

// --- Show in Play ---------------------------------------------------------------------

void updateUiEditor(Editor& ed, float dt) {
    (void)dt;
    // Play starts with a document shown in the game: bring the game view forward (the
    // UI Editor is usually a tab in front of it).
    static bool wasPlaying = false;
    if (ed.playing() && !wasPlaying) {
        bool shown = false;
        for (auto& dp : g_state.docs) shown = shown || (dp->showInPlay && dp->root);
        if (shown) {
            g_state.maximized = false;
            g_state.focusWindow = false;
            g_state.focusFrames = 0;
            ImGuiWindow* vp = ImGui::FindWindowByName(kViewportWindow);
            ImGuiWindow* ue = ImGui::FindWindowByName(kUiEditorWindow);
            if (vp && (!ue || !vp->DockNode || vp->DockNode == ue->DockNode)) ImGui::SetWindowFocus(kViewportWindow);
        }
    }
    wasPlaying = ed.playing();
    for (auto& dp : g_state.docs) {
        Doc& d = *dp;
        if (!ed.playing()) {
            d.overlayHandle = 0;
            d.overlayScene = nullptr;
            continue;
        }
        Scene* scene = ed.app().scene();
        UiContext& ui = scene->ui();
        UiNode* existing = d.overlayScene == scene && d.overlayHandle ? ui.byHandle(d.overlayHandle) : nullptr;
        if (!d.showInPlay || !d.root) {
            if (existing) existing->remove();
            d.overlayHandle = 0;
            continue;
        }
        if (existing && d.overlaySerial == d.serial) continue;
        if (existing) existing->remove();
        if (!ui.theme().font) {
            UiTheme t = ui.theme();
            t.font = uiFont(false);
            t.bold = uiFont(true);
            ui.setTheme(t, false);
        }
        const ui::Json json = ui::Json::parse(d.preview ? d.previewSnapshot : snapshotOf(d));
        UiNode* n = ui::loadDocument(json, ui.root());
        d.overlayHandle = n ? n->handle() : 0;
        d.overlayScene = scene;
        d.overlaySerial = d.serial;
    }
}

// --- Thumbnails -----------------------------------------------------------------------

Image renderUiThumbnail(Editor& ed, const std::string& absolutePath, u32 size) {
    std::ifstream in(absolutePath, std::ios::binary);
    if (!in) return {};
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const ui::Json json = ui::Json::parse(text, nullptr, false);
    if (json.is_discarded()) return {};
    UiContext ctx;
    ctx.setTheme(documentTheme());
    ui::DocumentInfo info;
    if (!ui::loadDocument(json, ctx.root(), {}, &info)) return {};
    // Twice the size, then a 2x2 box filter.
    const vec2 ref = glm::max(info.reference, vec2(16.0f));
    const float k = static_cast<float>(size * 2) / std::max(ref.x, ref.y);
    const ivec2 px(std::max(2, static_cast<int>(std::round(ref.x * k))), std::max(2, static_cast<int>(std::round(ref.y * k))));
    UiDrawList list;
    ctx.draw(list, vec2(px));
    Image big = ed.app().renderer().renderUiImage(list, px, g_state.background);
    if (big.width < 2) return {};
    Image out;
    out.width = big.width / 2;
    out.height = big.height / 2;
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    for (u32 y = 0; y < out.height; ++y)
        for (u32 x = 0; x < out.width; ++x)
            for (u32 c = 0; c < 4; ++c) {
                u32 sum = 0;
                for (u32 sy = 0; sy < 2; ++sy)
                    for (u32 sx = 0; sx < 2; ++sx) sum += big.pixels[((y * 2 + sy) * big.width + x * 2 + sx) * 4 + c];
                out.pixels[(y * out.width + x) * 4 + c] = static_cast<u8>((sum + 2) / 4);
            }
    return out;
}

// --- Commands -------------------------------------------------------------------------

void registerUiEditorCommands(Editor& ed) {
    CommandRegistry& r = ed.commands();
    auto hasDoc = [](Editor&) { return doc() != nullptr; };
    r.add({.id = "ui.new", .label = "New UI Document", .category = "UI", .icon = ICON_FA_OBJECT_GROUP,
           .run = [](Editor& e) { newUiDocument(e); }});
    r.add({.id = "ui.save", .label = "Save UI Document", .category = "UI", .icon = ICON_FA_FLOPPY_DISK,
           .run = [](Editor& e) { saveUiDocument(e); }, .enabled = hasDoc});
    r.add({.id = "ui.preview", .label = "Preview UI Document", .category = "UI", .icon = ICON_FA_PLAY,
           .run = [](Editor& e) { uiSetPreview(e, !uiPreview()); }, .enabled = hasDoc,
           .checked = [](Editor&) { return uiPreview(); }});
    r.add({.id = "ui.showInPlay", .label = "Show UI Document over the Game in Play", .category = "UI", .icon = ICON_FA_LAYER_GROUP,
           .run = [](Editor&) {
               if (Doc* d = doc()) d->showInPlay = !d->showInPlay;
           },
           .enabled = hasDoc, .checked = [](Editor&) { return doc() && doc()->showInPlay; }});
    r.add({.id = "ui.maximize", .label = "Maximize UI Editor", .category = "UI", .icon = ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER,
           .run = [](Editor&) { uiSetMaximized(!g_state.maximized); }, .enabled = hasDoc,
           .checked = [](Editor&) { return g_state.maximized; }});
    r.add({.id = "ui.fit", .label = "Fit UI Canvas", .category = "UI", .icon = ICON_FA_EXPAND, .run = [](Editor&) { uiSetZoom(0.0f); },
           .enabled = hasDoc});
    r.add({.id = "window.uiEditor", .label = "UI Editor", .category = "View", .icon = ICON_FA_OBJECT_GROUP,
           .run = [](Editor&) {
               panels().uiEditor = !panels().uiEditor;
               if (panels().uiEditor) g_state.focusWindow = true;
           },
           .checked = [](Editor&) { return panels().uiEditor; }});
}

// --- Canvas ---------------------------------------------------------------------------

namespace {

struct View {
    ImVec2 canvasMin, canvasMax; // the canvas region
    ImVec2 origin;               // where UI (0, 0) is
    float k = 1.0f;              // ImGui pixels per UI unit
    vec2 size{0.0f};             // the screen in UI units
    ImVec2 toScreen(vec2 p) const { return ImVec2(origin.x + p.x * k, origin.y + p.y * k); }
    vec2 toUi(ImVec2 p) const { return vec2((p.x - origin.x) / k, (p.y - origin.y) / k); }
};

ImU32 col(const ImVec4& c, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a)); }

// The topmost visible node under a point (UI units), deepest first; the root is never hit.
UiNode* hitNode(Doc& d, UiNode& n, vec2 p) {
    if (!n.visible() || n.removed()) return nullptr;
    for (auto it = n.children().rbegin(); it != n.children().rend(); ++it)
        if (UiNode* h = hitNode(d, **it, p)) return h;
    if (&n != d.root && n.rect().contains(p)) return &n;
    return nullptr;
}

UiNode* containerAt(Doc& d, vec2 p, const UiNode* exclude) {
    UiNode* n = hitNode(d, *d.root, p);
    for (; n; n = n->parent()) {
        bool excluded = false;
        for (UiNode* q = n; q; q = q->parent()) excluded = excluded || q == exclude;
        if (!excluded && isContainer(*n)) return n;
    }
    return d.root;
}

// Flow index under a point along the parent's main axis.
size_t flowIndex(UiNode& parent, vec2 p, const UiNode* skip) {
    const bool row = parent.layout.direction == UiDirection::Row;
    size_t i = 0, idx = 0;
    for (const auto& c : parent.children()) {
        if (c->removed() || c->layout.absolute || !c->visible()) {
            ++i;
            continue;
        }
        if (c.get() != skip) {
            const vec2 cc = c->rect().center();
            if ((row ? p.x : p.y) > (row ? cc.x : cc.y)) idx = i + 1;
        }
        ++i;
    }
    return idx;
}

// Snap the rectangle's edges / centre to the parent's and siblings' (UI units). Which edges
// may move: moveX / moveY (whole rect), or the resize handle's edges.
void snapRect(Doc& d, UiNode* node, UiRect& r, float threshold, int hx, int hy, bool move) {
    g_guides.clear();
    if (!node || !node->parent()) return;
    std::vector<float> xs, ys;
    std::vector<UiRect> spans; // the target's rectangle for guide lengths
    const UiRect inner = parentInner(node);
    std::vector<std::pair<float, UiRect>> tx, ty;
    auto addTargets = [&](const UiRect& t) {
        for (float x : {t.pos.x, t.center().x, t.max().x}) tx.push_back({x, t});
        for (float y : {t.pos.y, t.center().y, t.max().y}) ty.push_back({y, t});
    };
    addTargets(inner);
    if (node->parent() != d.root) addTargets(node->parent()->rect());
    for (const auto& c : node->parent()->children()) {
        if (c.get() == node || c->removed() || !c->visible()) continue;
        bool selected = false;
        for (const std::string& p : d.selection) selected = selected || nodeAt(d, p) == c.get();
        if (!selected) addTargets(c->rect());
    }
    auto snapAxis = [&](int axis, const std::vector<std::pair<float, UiRect>>& targets) {
        // Candidate edges of r on this axis: start, centre, end (which ones may move).
        const int h = axis == 0 ? hx : hy;
        std::vector<int> edges; // 0 start, 1 centre, 2 end
        if (move) edges = {0, 1, 2};
        else if (h < 0) edges = {0};
        else if (h > 0) edges = {2};
        float best = threshold;
        float bestDelta = 0.0f;
        int bestEdge = -1;
        UiRect bestTarget;
        float bestValue = 0.0f;
        for (int e : edges) {
            const float v = e == 0 ? r.pos[axis] : e == 1 ? r.pos[axis] + r.size[axis] * 0.5f : r.pos[axis] + r.size[axis];
            for (const auto& [t, rect] : targets) {
                const float dist = std::fabs(t - v);
                if (dist < best) {
                    best = dist;
                    bestDelta = t - v;
                    bestEdge = e;
                    bestTarget = rect;
                    bestValue = t;
                }
            }
        }
        if (bestEdge < 0) return false;
        if (move) {
            r.pos[axis] += bestDelta;
        } else if (bestEdge == 0) {
            r.pos[axis] += bestDelta;
            r.size[axis] -= bestDelta;
        } else {
            r.size[axis] += bestDelta;
        }
        const int o = 1 - axis;
        const float lo = std::min(r.pos[o], bestTarget.pos[o]), hi = std::max(r.max()[o], bestTarget.max()[o]);
        Guide g;
        g.a[axis] = g.b[axis] = bestValue;
        g.a[o] = lo;
        g.b[o] = hi;
        g_guides.push_back(g);
        return true;
    };
    const bool sx = snapAxis(0, tx);
    const bool sy = snapAxis(1, ty);
    // Grid where nothing else snapped.
    if (g_state.grid && g_state.gridSize > 0.0f) {
        const float gs = g_state.gridSize;
        auto grid = [&](int axis, bool snapped) {
            if (snapped) return;
            const int h = axis == 0 ? hx : hy;
            if (move) {
                r.pos[axis] = std::round(r.pos[axis] / gs) * gs;
            } else if (h < 0) {
                const float end = r.max()[axis];
                r.pos[axis] = std::round(r.pos[axis] / gs) * gs;
                r.size[axis] = end - r.pos[axis];
            } else if (h > 0) {
                r.size[axis] = std::round(r.max()[axis] / gs) * gs - r.pos[axis];
            }
        };
        grid(0, sx);
        grid(1, sy);
    }
}

void drawDashedRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c, float dash) {
    auto line = [&](ImVec2 p, ImVec2 q) {
        const float len = std::max(std::fabs(q.x - p.x), std::fabs(q.y - p.y));
        for (float t = 0.0f; t < len; t += dash * 2.0f) {
            const float t1 = std::min(t + dash, len);
            dl->AddLine(ImVec2(p.x + (q.x - p.x) * t / len, p.y + (q.y - p.y) * t / len),
                        ImVec2(p.x + (q.x - p.x) * t1 / len, p.y + (q.y - p.y) * t1 / len), c, 1.0f);
        }
    };
    line(a, ImVec2(b.x, a.y));
    line(ImVec2(b.x, a.y), b);
    line(b, ImVec2(a.x, b.y));
    line(ImVec2(a.x, b.y), a);
}

void drawBounds(ImDrawList* dl, const View& v, Doc& d, UiNode& n, int depth) {
    if (!n.visible() || n.removed()) return;
    if (&n != d.root && isContainer(n)) {
        const UiRect& r = n.rect();
        drawDashedRect(dl, v.toScreen(r.pos), v.toScreen(r.max()), IM_COL32(255, 255, 255, 46), 4.0f);
    } else if (&n != d.root) {
        const UiRect& r = n.rect();
        dl->AddRect(v.toScreen(r.pos), v.toScreen(r.max()), IM_COL32(255, 255, 255, 22));
    }
    for (const auto& c : n.children()) drawBounds(dl, v, d, *c, depth + 1);
}

void canvasKeys(Editor& ed, Doc& d) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    std::vector<UiNode*> sel = selectedNodes(d);
    if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) deleteNodes(ed, d, sel);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) setSelection(d, {});
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_0)) uiSetZoom(0.0f);
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_1)) uiSetZoom(1.0f);
    vec2 nudge(0.0f);
    const float step = io.KeyShift ? 10.0f : 1.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) nudge.x -= step;
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) nudge.x += step;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) nudge.y -= step;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) nudge.y += step;
    if (nudge != vec2(0.0f)) {
        bool any = false;
        for (UiNode* n : sel) any = any || n->layout.absolute;
        if (any) {
            record(ed, d, "Nudge", "nudge");
            for (UiNode* n : sel)
                if (n->layout.absolute) n->layout.offset += nudge;
            changed(d);
        }
    }
    if (!ImGui::IsKeyDown(ImGuiKey_LeftArrow) && !ImGui::IsKeyDown(ImGuiKey_RightArrow) && !ImGui::IsKeyDown(ImGuiKey_UpArrow) &&
        !ImGui::IsKeyDown(ImGuiKey_DownArrow) && d.mergeKey == "nudge")
        d.mergeKey.clear();
}

// Feeds the canvas's mouse and keys to the document's UI (Preview).
void previewInput(Doc& d, const View& v, bool hovered, bool focused, ImVec2 imageMin, float texelsPerPixel) {
    ImGuiIO& io = ImGui::GetIO();
    Input& in = d.input;
    in.beginFrame();
    const vec2 m = hovered || d.previewDown ? vec2((io.MousePos.x - imageMin.x) * texelsPerPixel, (io.MousePos.y - imageMin.y) * texelsPerPixel)
                                            : vec2(-100000.0f);
    if (m != in.mousePosition()) in.onMouseMove(m, m - in.mousePosition());
    const bool down = io.MouseDown[0] && (hovered || d.previewDown);
    if (down != d.previewDown && (hovered || !down)) {
        in.onMouseButton(MouseButton::Left, down);
        d.previewDown = down;
    }
    if (hovered && io.MouseWheel != 0.0f) in.onMouseWheel(io.MouseWheel);
    (void)v;
    if (focused) {
        const std::pair<ImGuiKey, Key> keys[] = {
            {ImGuiKey_LeftArrow, SDL_SCANCODE_LEFT}, {ImGuiKey_RightArrow, SDL_SCANCODE_RIGHT}, {ImGuiKey_UpArrow, SDL_SCANCODE_UP},
            {ImGuiKey_DownArrow, SDL_SCANCODE_DOWN}, {ImGuiKey_Enter, SDL_SCANCODE_RETURN},    {ImGuiKey_Space, SDL_SCANCODE_SPACE},
            {ImGuiKey_Tab, SDL_SCANCODE_TAB},        {ImGuiKey_Escape, SDL_SCANCODE_ESCAPE},  {ImGuiKey_Backspace, SDL_SCANCODE_BACKSPACE},
            {ImGuiKey_LeftShift, SDL_SCANCODE_LSHIFT}};
        for (const auto& [ik, sk] : keys) {
            if (ImGui::IsKeyPressed(ik, false)) in.onKey(sk, true);
            if (ImGui::IsKeyReleased(ik)) in.onKey(sk, false);
        }
        std::string typed;
        for (int i = 0; i < io.InputQueueCharacters.Size; ++i) {
            const ImWchar c = io.InputQueueCharacters[i];
            if (c >= 32) appendUtf8(typed, c);
        }
        if (!typed.empty()) in.onTextInput(typed);
    }
}

void drawCanvas(Editor& ed, Doc& d) {
    State& s = g_state;
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 cmin = ImGui::GetCursorScreenPos();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    avail.x = std::max(avail.x, 64.0f);
    avail.y = std::max(avail.y, 64.0f);
    const ImVec2 cmax(cmin.x + avail.x, cmin.y + avail.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const theme::Palette& pal = theme::palette();

    // Zoom: fit leaves a margin around the screen.
    const vec2 screen = s.screen;
    // Fit stays on (following the canvas and screen size) until the zoom is changed.
    if (d.fit && d.zoom != d.fitZoom) d.fit = false;
    if (d.zoom <= 0.0f) {
        d.fit = true;
        d.pan = vec2(0.0f);
    }
    if (d.fit) {
        const float margin = 48.0f * scale();
        d.zoom = d.fitZoom = std::max(0.02f, std::min((avail.x - margin) / screen.x, (avail.y - margin) / screen.y));
    }
    const float zoom = d.zoom;
    const float uiScaleS = UiContext::computeScale(screen, d.info.reference, d.info.match);
    View v;
    v.canvasMin = cmin;
    v.canvasMax = cmax;
    v.k = zoom * uiScaleS;
    v.size = screen / uiScaleS;
    const ImVec2 screenMin(std::round(cmin.x + avail.x * 0.5f + d.pan.x - screen.x * zoom * 0.5f),
                           std::round(cmin.y + avail.y * 0.5f + d.pan.y - screen.y * zoom * 0.5f));
    const ImVec2 screenMax(screenMin.x + screen.x * zoom, screenMin.y + screen.y * zoom);
    v.origin = screenMin;

    // Background: a darker canvas with a subtle checker.
    dl->PushClipRect(cmin, cmax, true);
    dl->AddRectFilled(cmin, cmax, IM_COL32(24, 25, 29, 255));
    {
        const float cell = 16.0f * scale();
        for (float y = cmin.y; y < cmax.y; y += cell)
            for (float x = cmin.x + (static_cast<int>((y - cmin.y) / cell) % 2) * cell; x < cmax.x; x += cell * 2.0f)
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cell, y + cell), IM_COL32(28, 29, 34, 255));
    }

    // Interaction surface.
    ImGui::SetCursorScreenPos(cmin);
    ImGui::InvisibleButton("##uicanvas", avail, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle |
                                                    ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const bool focusedCanvas = ImGui::IsItemFocused() || (ImGui::IsWindowFocused() && hovered);
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Middle)) ImGui::SetItemDefaultFocus();

    // Render the document with the game UI renderer.
    const float fb = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
    vec2 texSize = screen * zoom * fb;
    const float cap = 4096.0f / std::max(texSize.x, texSize.y);
    if (cap < 1.0f) texSize *= cap;
    texSize = glm::max(glm::round(texSize), vec2(8.0f));
    const float texelsPerPixel = texSize.x / std::max(screenMax.x - screenMin.x, 1.0f);
    if (d.preview) previewInput(d, v, hovered && g_drag.kind != Drag::Pan, focusedCanvas || s.focused, screenMin, texelsPerPixel);
    d.ctx->update(d.input, texSize, io.DeltaTime);
    UiDrawList list;
    d.ctx->draw(list, texSize);
    relayout(d); // back to the screen size for the editing tools (UI units are the same)
    // Shadow under the screen, then the image.
    dl->AddRectFilled(ImVec2(screenMin.x + 4, screenMin.y + 6), ImVec2(screenMax.x + 4, screenMax.y + 6), IM_COL32(0, 0, 0, 90), 2.0f);
    if (ed.app().renderer().renderUi(list, d.target, ivec2(texSize), s.background) && d.target.texture())
        dl->AddImage(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(d.target.texture()))), screenMin, screenMax);
    dl->AddRect(ImVec2(screenMin.x - 1, screenMin.y - 1), ImVec2(screenMax.x + 1, screenMax.y + 1),
                d.preview ? col(pal.success) : IM_COL32(255, 255, 255, 40), 0.0f, 0, d.preview ? 2.0f : 1.0f);

    // Pixel grid (UI units), when it is not too dense.
    if (s.grid && !d.preview && s.gridSize > 0.0f) {
        const float stepPx = s.gridSize * v.k;
        if (stepPx >= 5.0f) {
            dl->PushClipRect(screenMin, screenMax, true);
            const int major = 10;
            int i = 0;
            for (float x = 0.0f; x <= v.size.x; x += s.gridSize, ++i) {
                const float sx = v.toScreen(vec2(x, 0)).x;
                dl->AddLine(ImVec2(sx, screenMin.y), ImVec2(sx, screenMax.y), i % major == 0 ? IM_COL32(255, 255, 255, 26) : IM_COL32(255, 255, 255, 10));
            }
            i = 0;
            for (float y = 0.0f; y <= v.size.y; y += s.gridSize, ++i) {
                const float sy = v.toScreen(vec2(0, y)).y;
                dl->AddLine(ImVec2(screenMin.x, sy), ImVec2(screenMax.x, sy), i % major == 0 ? IM_COL32(255, 255, 255, 26) : IM_COL32(255, 255, 255, 10));
            }
            dl->PopClipRect();
        }
    }
    // Safe areas: title safe (90%) and action safe (95%).
    if (s.safeArea && !d.preview) {
        auto inset = [&](float f, ImU32 c, const char* label) {
            const vec2 m = v.size * (1.0f - f) * 0.5f;
            const ImVec2 a = v.toScreen(m), b = v.toScreen(v.size - m);
            drawDashedRect(dl, a, b, c, 6.0f);
            // The label sits in the bottom-right corner (game UI rarely goes there), when there is room.
            const ImVec2 ts = label ? ImGui::CalcTextSize(label) : ImVec2(0, 0);
            if (label && b.x - a.x > ts.x * 4.0f) dl->AddText(ImVec2(b.x - ts.x - 6, b.y - ts.y - 4), c, label);
        };
        inset(0.95f, IM_COL32(255, 196, 80, 70), nullptr);
        inset(0.90f, IM_COL32(255, 196, 80, 110), kSafeLabel);
    }

    if (!d.root) {
        dl->PopClipRect();
        return;
    }
    const vec2 mouseUi = v.toUi(io.MousePos);
    const float threshold = 7.0f * scale() / v.k;

    // --- Edit-mode tools ---
    UiNode* active = d.preview ? nullptr : activeNode(d);
    std::vector<UiNode*> sel = d.preview ? std::vector<UiNode*>{} : selectedNodes(d);
    if (s.bounds && !d.preview) drawBounds(dl, v, d, *d.root, 0);

    // Handles of the active node.
    const float hs = 4.0f * scale();
    auto handlePos = [&](const UiRect& r, int hx, int hy) {
        return v.toScreen(vec2(r.pos.x + r.size.x * (hx + 1) * 0.5f, r.pos.y + r.size.y * (hy + 1) * 0.5f));
    };
    int hoverHx = 0, hoverHy = 0;
    bool overHandle = false;
    if (active && active != d.root && sel.size() == 1 && g_drag.kind == Drag::None && hovered) {
        for (int hy = -1; hy <= 1; ++hy)
            for (int hx = -1; hx <= 1; ++hx) {
                if (!hx && !hy) continue;
                const ImVec2 p = handlePos(active->rect(), hx, hy);
                if (std::fabs(io.MousePos.x - p.x) <= hs + 3 && std::fabs(io.MousePos.y - p.y) <= hs + 3) {
                    overHandle = true;
                    hoverHx = hx;
                    hoverHy = hy;
                }
            }
    }
    if (overHandle) {
        ImGui::SetMouseCursor(hoverHx == 0 ? ImGuiMouseCursor_ResizeNS : hoverHy == 0 ? ImGuiMouseCursor_ResizeEW
                              : (hoverHx == hoverHy) ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
    }

    // Mouse: pan (middle, or Space + left), zoom (wheel), select / move / resize (left).
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space) && !d.preview;
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || (space && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) {
        g_drag = {};
        g_drag.kind = Drag::Pan;
        g_drag.startMouse = vec2(io.MousePos.x, io.MousePos.y);
        g_drag.startPan = d.pan;
    }
    if (hovered && io.MouseWheel != 0.0f && (!d.preview || io.KeyCtrl)) {
        const float factor = std::pow(1.15f, io.MouseWheel);
        const float nz = std::clamp(d.zoom * factor, 0.05f, 16.0f);
        // Keep the point under the cursor in place.
        const ImVec2 centre(cmin.x + avail.x * 0.5f, cmin.y + avail.y * 0.5f);
        const vec2 rel(io.MousePos.x - centre.x - d.pan.x, io.MousePos.y - centre.y - d.pan.y);
        d.pan -= rel * (nz / d.zoom - 1.0f);
        d.zoom = nz;
    }
    if (!d.preview && hovered && !space && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && g_drag.kind == Drag::None) {
        g_drag = {};
        g_drag.startMouse = vec2(io.MousePos.x, io.MousePos.y);
        g_drag.mergeKey = "canvas-drag-" + std::to_string(++g_dragSerial);
        if (overHandle && active) {
            g_drag.kind = Drag::Resize;
            g_drag.hx = hoverHx;
            g_drag.hy = hoverHy;
            g_drag.startRect = active->rect();
            g_drag.path = pathOf(d, active);
        } else {
            UiNode* hit = hitNode(d, *d.root, mouseUi);
            // Clicking inside the selection keeps it (so a group can be moved).
            const bool inSelection = hit && std::find(sel.begin(), sel.end(), hit) != sel.end();
            if (io.KeyCtrl || io.KeyShift) {
                if (hit) {
                    std::vector<UiNode*> next = sel;
                    auto it = std::find(next.begin(), next.end(), hit);
                    if (it != next.end()) next.erase(it);
                    else next.push_back(hit);
                    setSelection(d, next, it == sel.end() ? hit : nullptr);
                }
            } else if (!inSelection) {
                setSelection(d, hit ? std::vector<UiNode*>{hit} : std::vector<UiNode*>{});
            } else {
                d.active = pathOf(d, hit);
            }
            sel = selectedNodes(d);
            active = activeNode(d);
            if (hit && active) {
                g_drag.kind = active->layout.absolute ? Drag::Move : Drag::Reorder;
                g_drag.startRect = active->rect();
                g_drag.path = pathOf(d, active);
                for (UiNode* n : sel)
                    if (n->layout.absolute) g_drag.starts.push_back({pathOf(d, n), n->rect()});
            }
        }
    }
    if (g_drag.kind != Drag::None) {
        const vec2 mouse(io.MousePos.x, io.MousePos.y);
        const vec2 deltaPx = mouse - g_drag.startMouse;
        if (glm::length(deltaPx) > 3.0f) g_drag.moved = true;
        const bool released = !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle);
        const bool noSnap = io.KeyAlt || !s.snap;
        if (g_drag.kind == Drag::Pan) {
            d.pan = g_drag.startPan + deltaPx;
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        } else if (g_drag.moved && (g_drag.kind == Drag::Move || g_drag.kind == Drag::Resize)) {
            UiNode* n = nodeAt(d, g_drag.path);
            if (n) {
                const vec2 delta = deltaPx / v.k;
                UiRect r = g_drag.startRect;
                if (g_drag.kind == Drag::Move) {
                    r.pos += delta;
                    if (!noSnap) snapRect(d, n, r, threshold, 0, 0, true);
                    else g_guides.clear();
                    r.pos = glm::round(r.pos);
                    const vec2 applied = r.pos - g_drag.startRect.pos;
                    record(ed, d, "Move " + nodeLabel(*n), g_drag.mergeKey);
                    for (const auto& [p, start] : g_drag.starts)
                        if (UiNode* m = nodeAt(d, p)) placeRect(m, {start.pos + applied, start.size});
                } else {
                    if (g_drag.hx < 0) {
                        r.pos.x += delta.x;
                        r.size.x -= delta.x;
                    } else if (g_drag.hx > 0) {
                        r.size.x += delta.x;
                    }
                    if (g_drag.hy < 0) {
                        r.pos.y += delta.y;
                        r.size.y -= delta.y;
                    } else if (g_drag.hy > 0) {
                        r.size.y += delta.y;
                    }
                    if (io.KeyShift && g_drag.hx != 0 && g_drag.hy != 0 && g_drag.startRect.size.y > 0.0f) {
                        // Keep the aspect ratio.
                        const float aspect = g_drag.startRect.size.x / g_drag.startRect.size.y;
                        const float w = std::max(r.size.x, r.size.y * aspect);
                        if (g_drag.hx < 0) r.pos.x = g_drag.startRect.max().x - w;
                        if (g_drag.hy < 0) r.pos.y = g_drag.startRect.max().y - w / aspect;
                        r.size = vec2(w, w / aspect);
                    }
                    if (!noSnap) snapRect(d, n, r, threshold, g_drag.hx, g_drag.hy, false);
                    else g_guides.clear();
                    if (!n->layout.absolute) r.pos = n->rect().pos; // the flow places it
                    r.size = glm::max(glm::round(r.size), vec2(1.0f));
                    r.pos = glm::round(r.pos);
                    record(ed, d, "Resize " + nodeLabel(*n), g_drag.mergeKey);
                    placeRect(n, r);
                }
                changed(d);
            }
        } else if (g_drag.moved && g_drag.kind == Drag::Reorder) {
            UiNode* n = nodeAt(d, g_drag.path);
            if (n && n->parent()) g_drag.reorderIndex = flowIndex(*n->parent(), mouseUi, n);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        if (released) {
            if (g_drag.kind == Drag::Reorder && g_drag.moved && g_drag.reorderIndex != static_cast<size_t>(-1)) {
                UiNode* n = nodeAt(d, g_drag.path);
                if (n && n->parent()) uiReparent(ed, n, n->parent(), g_drag.reorderIndex);
            }
            g_drag = {};
            g_guides.clear();
            d.mergeKey.clear();
        }
    }
    active = d.preview ? nullptr : activeNode(d);
    sel = d.preview ? std::vector<UiNode*>{} : selectedNodes(d);

    // Hover outline (canvas or hierarchy row).
    if (!d.preview) {
        UiNode* hov = nullptr;
        if (!s.hoverPath.empty()) hov = nodeAt(d, s.hoverPath);
        else if (hovered && g_drag.kind == Drag::None && !overHandle) hov = hitNode(d, *d.root, mouseUi);
        if (hov && std::find(sel.begin(), sel.end(), hov) == sel.end())
            dl->AddRect(v.toScreen(hov->rect().pos), v.toScreen(hov->rect().max()), col(pal.accent, 0.55f), 0.0f, 0, 1.0f);
    }
    // Selection.
    for (UiNode* n : sel) {
        if (n == d.root) continue;
        const UiRect& r = n->rect();
        dl->AddRect(v.toScreen(r.pos), v.toScreen(r.max()), col(pal.accent), 0.0f, 0, n == active ? 2.0f : 1.5f);
    }
    if (active && active != d.root) {
        const UiRect& r = active->rect();
        // Anchor marker: where the node is pinned in its parent, joined to the pivot.
        if (active->layout.absolute) {
            const UiRect inner = parentInner(active);
            const vec2 a = inner.pos + active->layout.anchor * inner.size;
            const vec2 pv = r.pos + active->layout.pivot * r.size;
            const ImVec2 as = v.toScreen(a), ps = v.toScreen(pv);
            drawDashedRect(dl, v.toScreen(inner.pos), v.toScreen(inner.max()), col(pal.accent, 0.35f), 3.0f);
            dl->AddLine(as, ps, col(pal.accent, 0.6f), 1.0f);
            const float t = 7.0f * scale();
            for (int i = 0; i < 4; ++i) { // four petals, like Unity's anchor flower
                const float ang = 0.785398f + i * 1.570796f;
                const ImVec2 dir(std::cos(ang), std::sin(ang));
                const ImVec2 tip(as.x - dir.x * 2.0f, as.y - dir.y * 2.0f);
                const ImVec2 b1(tip.x - dir.x * t - dir.y * t * 0.45f, tip.y - dir.y * t + dir.x * t * 0.45f);
                const ImVec2 b2(tip.x - dir.x * t + dir.y * t * 0.45f, tip.y - dir.y * t - dir.x * t * 0.45f);
                dl->AddTriangleFilled(tip, b1, b2, IM_COL32(255, 255, 255, 220));
                dl->AddTriangle(tip, b1, b2, IM_COL32(20, 20, 24, 200));
            }
            dl->AddCircleFilled(ps, 3.5f * scale(), col(pal.accent));
            dl->AddCircle(ps, 3.5f * scale(), IM_COL32(255, 255, 255, 220));
        }
        if (sel.size() == 1) {
            for (int hy = -1; hy <= 1; ++hy)
                for (int hx = -1; hx <= 1; ++hx) {
                    if (!hx && !hy) continue;
                    const ImVec2 p = handlePos(r, hx, hy);
                    const bool hot = (overHandle && hx == hoverHx && hy == hoverHy) || (g_drag.kind == Drag::Resize && hx == g_drag.hx && hy == g_drag.hy);
                    dl->AddRectFilled(ImVec2(p.x - hs, p.y - hs), ImVec2(p.x + hs, p.y + hs), hot ? col(pal.accent) : IM_COL32(255, 255, 255, 255));
                    dl->AddRect(ImVec2(p.x - hs, p.y - hs), ImVec2(p.x + hs, p.y + hs), col(pal.accent), 0.0f, 0, 1.5f);
                }
        }
        // Size / position read-out while dragging.
        if (g_drag.kind == Drag::Move || g_drag.kind == Drag::Resize) {
            char buf[64];
            if (g_drag.kind == Drag::Resize) std::snprintf(buf, sizeof(buf), "%.0f x %.0f", r.size.x, r.size.y);
            else std::snprintf(buf, sizeof(buf), "%.0f, %.0f", r.pos.x, r.pos.y);
            const ImVec2 ts = ImGui::CalcTextSize(buf);
            const ImVec2 at(v.toScreen(r.center()).x - ts.x * 0.5f, v.toScreen(r.max()).y + 8.0f * scale());
            dl->AddRectFilled(ImVec2(at.x - 6, at.y - 2), ImVec2(at.x + ts.x + 6, at.y + ts.y + 2), col(pal.accent), 4.0f);
            dl->AddText(at, IM_COL32(255, 255, 255, 255), buf);
        }
    }
    // Reorder indicator.
    if (g_drag.kind == Drag::Reorder && g_drag.moved && g_drag.reorderIndex != static_cast<size_t>(-1)) {
        UiNode* n = nodeAt(d, g_drag.path);
        if (n && n->parent()) {
            UiNode& p = *n->parent();
            const bool row = p.layout.direction == UiDirection::Row;
            const UiRect inner = parentInner(n);
            float at = row ? inner.pos.x : inner.pos.y;
            size_t i = 0;
            for (const auto& c : p.children()) {
                if (i == g_drag.reorderIndex) break;
                if (!c->removed() && !c->layout.absolute && c->visible()) at = row ? c->rect().max().x : c->rect().max().y;
                ++i;
            }
            const ImVec2 a = row ? v.toScreen(vec2(at, inner.pos.y)) : v.toScreen(vec2(inner.pos.x, at));
            const ImVec2 b = row ? v.toScreen(vec2(at, inner.max().y)) : v.toScreen(vec2(inner.max().x, at));
            dl->AddLine(a, b, IM_COL32(255, 80, 200, 255), 3.0f);
        }
    }
    // Snap guides.
    for (const Guide& g : g_guides) dl->AddLine(v.toScreen(g.a), v.toScreen(g.b), IM_COL32(255, 70, 190, 255), 1.5f);

    // Palette drops onto the canvas.
    if (!d.preview && ImGui::BeginDragDropTarget()) {
        UiNode* target = containerAt(d, mouseUi, nullptr);
        if (target && target != d.root)
            dl->AddRect(v.toScreen(target->rect().pos), v.toScreen(target->rect().max()), IM_COL32(255, 70, 190, 255), 0.0f, 0, 2.0f);
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kUiWidgetPayload)) {
            const std::string kind(static_cast<const char*>(p->Data));
            size_t index = static_cast<size_t>(-1);
            bool flow = target != d.root;
            if (flow) {
                bool anyFlow = false, any = false;
                for (const auto& c : target->children()) {
                    if (c->removed()) continue;
                    any = true;
                    anyFlow = anyFlow || !c->layout.absolute;
                }
                flow = !any || anyFlow;
                if (flow) index = flowIndex(*target, mouseUi, nullptr);
            }
            uiAddWidget(ed, kind, target, flow ? nullptr : &mouseUi, index);
        }
        ImGui::EndDragDropTarget();
    }

    // Overlays: preview badge, zoom.
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%.0f x %.0f  |  %.0f%%", screen.x, screen.y, zoom * 100.0f);
        const ImVec2 ts = ImGui::CalcTextSize(buf);
        const ImVec2 at(cmax.x - ts.x - 12.0f * scale(), cmax.y - ts.y - 8.0f * scale());
        dl->AddRectFilled(ImVec2(at.x - 6, at.y - 3), ImVec2(cmax.x - 6.0f * scale(), at.y + ts.y + 3), IM_COL32(0, 0, 0, 140), 4.0f);
        dl->AddText(at, IM_COL32(220, 222, 228, 255), buf);
        if (d.preview) {
            const char* badge = ICON_FA_PLAY "  PREVIEW";
            const ImVec2 bs = ImGui::CalcTextSize(badge);
            const ImVec2 bp(cmin.x + 10.0f * scale(), cmin.y + 8.0f * scale());
            dl->AddRectFilled(ImVec2(bp.x - 8, bp.y - 4), ImVec2(bp.x + bs.x + 8, bp.y + bs.y + 4), col(pal.success, 0.9f), 5.0f);
            dl->AddText(bp, IM_COL32(16, 20, 16, 255), badge);
            if (!d.log.empty()) {
                const ImVec2 ls = ImGui::CalcTextSize(d.log.c_str());
                const ImVec2 lp(bp.x + bs.x + 22.0f * scale(), bp.y);
                dl->AddRectFilled(ImVec2(lp.x - 8, lp.y - 4), ImVec2(lp.x + ls.x + 8, lp.y + ls.y + 4), IM_COL32(0, 0, 0, 150), 5.0f);
                dl->AddText(lp, IM_COL32(230, 232, 236, 255), d.log.c_str());
            }
        }
    }
    dl->PopClipRect();

    if (!d.preview && (s.focused || focusedCanvas) && !ImGui::IsAnyItemActive()) canvasKeys(ed, d);
    else if (!d.preview && hovered && ImGui::IsItemActive()) canvasKeys(ed, d);
}

// Toolbar above the canvas.
void drawToolbar(Editor& ed, Doc& d) {
    State& s = g_state;
    const theme::Palette& pal = theme::palette();
    const float sc = scale();
    auto toggle = [&](const char* id, const char* icon, bool& value, const char* tip) {
        ImGui::PushID(id);
        if (value) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(pal.accent.x, pal.accent.y, pal.accent.z, 0.35f));
        if (ImGui::Button(icon)) value = !value;
        if (value) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        ImGui::PopID();
        ImGui::SameLine();
    };
    if (ImGui::Button(ICON_FA_FLOPPY_DISK)) saveUiDocument(ed);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save (Ctrl+S)");
    ImGui::SameLine();
    ImGui::BeginDisabled(d.undo.empty());
    if (ImGui::Button(ICON_FA_ROTATE_LEFT)) uiUndo(ed);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Undo %s (Ctrl+Z)", d.undoLabels.empty() ? "" : d.undoLabels.back().c_str());
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(d.redo.empty());
    if (ImGui::Button(ICON_FA_ROTATE_RIGHT)) uiRedo(ed);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Redo %s (Ctrl+Y)", d.redoLabels.empty() ? "" : d.redoLabels.back().c_str());
    ImGui::EndDisabled();
    ImGui::SameLine(0, 14.0f * sc);

    // Screen size.
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled(ICON_FA_DISPLAY);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(190.0f * sc);
    const char* current = s.screenPreset < kCustomPreset ? kScreenPresets[s.screenPreset].label : "Custom";
    if (ImGui::BeginCombo("##screen", current)) {
        for (int i = 0; i < kCustomPreset; ++i)
            if (ImGui::Selectable(kScreenPresets[i].label, s.screenPreset == i)) uiSetScreenSize(kScreenPresets[i].size);
        if (ImGui::Selectable("Custom", s.screenPreset == kCustomPreset)) s.screenPreset = kCustomPreset;
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Screen size to preview the document at (it scales from its reference resolution)");
    if (s.screenPreset == kCustomPreset) {
        ImGui::SameLine();
        int wh[2] = {static_cast<int>(s.screen.x), static_cast<int>(s.screen.y)};
        ImGui::SetNextItemWidth(110.0f * sc);
        if (ImGui::InputInt2("##custom", wh, ImGuiInputTextFlags_EnterReturnsTrue)) {
            uiSetScreenSize(vec2(static_cast<float>(std::clamp(wh[0], 16, 8192)), static_cast<float>(std::clamp(wh[1], 16, 8192))));
            s.screenPreset = kCustomPreset;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_ARROWS_ROTATE "##flip")) {
        uiSetScreenSize(vec2(s.screen.y, s.screen.x));
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Swap width and height (portrait / landscape)");
    ImGui::SameLine(0, 14.0f * sc);

    // Zoom.
    if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS_MINUS)) d.zoom = std::max(0.05f, d.zoom / 1.25f);
    ImGui::SameLine();
    char zoomText[16];
    std::snprintf(zoomText, sizeof(zoomText), "%.0f%%", d.zoom * 100.0f);
    ImGui::SetNextItemWidth(64.0f * sc);
    if (ImGui::BeginCombo("##zoom", zoomText, ImGuiComboFlags_NoArrowButton)) {
        for (float z : {0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f}) {
            char b[16];
            std::snprintf(b, sizeof(b), "%.0f%%", z * 100.0f);
            if (ImGui::Selectable(b)) uiSetZoom(z);
        }
        if (ImGui::Selectable("Fit (Ctrl+0)")) uiSetZoom(0.0f);
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS_PLUS)) d.zoom = std::min(16.0f, d.zoom * 1.25f);
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_EXPAND)) uiSetZoom(0.0f);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fit the screen in the canvas (Ctrl+0); wheel zooms, middle mouse or Space+drag pans");
    ImGui::SameLine(0, 14.0f * sc);

    toggle("grid", ICON_FA_TABLE_CELLS, s.grid, "Pixel grid (snaps when snapping is on)");
    toggle("snap", ICON_FA_MAGNET, s.snap, "Snap to the parent's and siblings' edges and centres, and to the grid (hold Alt to move freely)");
    toggle("safe", ICON_FA_TV, s.safeArea, "Safe-area guides (title safe 90%, action safe 95%)");
    toggle("bounds", ICON_FA_VECTOR_SQUARE, s.bounds, "Outline every node");
    ImGui::SameLine();
    ImGui::ColorEdit3("##uibg", &s.background.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Canvas background (stands in for the game behind the UI)");
    ImGui::SameLine(0, 8.0f * sc);
    if (ImGui::Button(s.maximized ? ICON_FA_DOWN_LEFT_AND_UP_RIGHT_TO_CENTER : ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER))
        uiSetMaximized(!s.maximized);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(s.maximized ? "Restore the docked layout (Shift+Space)" : "Maximize the UI Editor over the dock space (Shift+Space)");
    ImGui::SameLine(0, 8.0f * sc);

    // Preview / Show in Play (right side; icons only when the window is narrow).
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const float wPreviewFull = ImGui::CalcTextSize(ICON_FA_PLAY "  Preview").x + 20.0f * sc;
    const float wPlayFull = ImGui::CalcTextSize(ICON_FA_LAYER_GROUP "  Show in Play").x + 40.0f * sc;
    const bool compact = right - ImGui::GetCursorPosX() < wPreviewFull + wPlayFull + 16.0f * sc;
    const float wPreview = compact ? ImGui::GetFrameHeight() + 6.0f * sc : wPreviewFull;
    const float wPlay = compact ? ImGui::GetFrameHeight() * 2.0f + 8.0f * sc : wPlayFull;
    const float x = right - wPreview - wPlay - 12.0f * sc;
    if (x > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(x);
    bool play = d.showInPlay;
    if (ImGui::Checkbox(compact ? ICON_FA_LAYER_GROUP "##showInPlay" : ICON_FA_LAYER_GROUP "  Show in Play", &play)) d.showInPlay = play;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Show in Play: while playing, show this document over the game (in the scene's UI); edits update it live");
    ImGui::SameLine();
    const bool preview = d.preview;
    if (preview) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(pal.success.x, pal.success.y, pal.success.z, 0.55f));
    const char* label = compact ? (preview ? ICON_FA_STOP : ICON_FA_PLAY) : (preview ? ICON_FA_STOP "  Stop" : ICON_FA_PLAY "  Preview");
    if (ImGui::Button(label, ImVec2(wPreview, 0))) uiSetPreview(ed, !preview);
    if (preview) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Preview: use the UI as a player would (hover, press, drag sliders, keys).\nStopping restores the document.");
}

void drawClosePopup(Editor& ed) {
    State& s = g_state;
    if (s.askClose >= 0) {
        ImGui::OpenPopup("Close UI Document");
    }
    if (ImGui::BeginPopupModal("Close UI Document", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const int i = s.askClose;
        if (i < 0 || i >= uiDocumentCount()) {
            s.askClose = -1;
            ImGui::CloseCurrentPopup();
        } else {
            ImGui::Text("%s has unsaved changes.", s.docs[static_cast<size_t>(i)]->title.c_str());
            if (ImGui::Button("Save")) {
                const int keep = s.active;
                s.active = i;
                if (saveUiDocument(ed)) closeUiDocument(ed, i, true);
                else s.active = keep;
                s.askClose = -1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Discard")) {
                closeUiDocument(ed, i, true);
                s.askClose = -1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                s.askClose = -1;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
}

void drawEmpty(Editor& ed) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const char* line1 = "No UI document open";
    const char* line2 = "Double-click a .ui.json in Assets, or create one:";
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + (avail.x - ImGui::CalcTextSize(line2).x) * 0.5f,
                               ImGui::GetCursorPosY() + avail.y * 0.4f));
    const float x = ImGui::GetCursorPosX();
    ImGui::TextDisabled("%s", line1);
    ImGui::SetCursorPosX(x);
    ImGui::TextDisabled("%s", line2);
    ImGui::SetCursorPosX(x);
    if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  New UI Document")) newUiDocument(ed);
}

} // namespace

namespace {

// Everything inside the window: document tabs, toolbar, palette + hierarchy | canvas | inspector.
void drawBody(Editor& ed) {
    State& s = g_state;
    s.focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const float sc = scale();
    // Document tabs.
    ImGui::SetCursorPos(ImVec2(6.0f * sc, 4.0f * sc));
    if (ImGui::BeginTabBar("##uidocs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll)) {
        int closeIndex = -1;
        for (size_t i = 0; i < s.docs.size(); ++i) {
            Doc& d = *s.docs[i];
            bool keep = true;
            ImGuiTabItemFlags flags = uiDocumentDirty(static_cast<int>(i)) ? ImGuiTabItemFlags_UnsavedDocument : 0;
            if (s.selectTab == static_cast<int>(i)) flags |= ImGuiTabItemFlags_SetSelected;
            const std::string label = std::string(ICON_FA_OBJECT_GROUP " ") + d.title + "###uidoc" + d.path;
            if (ImGui::BeginTabItem(label.c_str(), &keep, flags)) {
                if (s.selectTab < 0 || s.selectTab == static_cast<int>(i)) s.active = static_cast<int>(i);
                ImGui::EndTabItem();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", ed.assetRelative(d.path).empty() ? d.path.c_str() : ed.assetRelative(d.path).c_str());
            if (!keep) closeIndex = static_cast<int>(i);
        }
        if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) newUiDocument(ed);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("New UI document");
        ImGui::EndTabBar();
        s.selectTab = -1;
        if (closeIndex >= 0) closeUiDocument(ed, closeIndex);
    }
    drawClosePopup(ed);

    Doc* d = doc();
    if (!d) {
        drawEmpty(ed);
        return;
    }
    ImGui::SetCursorPosX(8.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f * sc, 4.0f * sc));
    drawToolbar(ed, *d);
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 2.0f * sc));

    // Palette + hierarchy | canvas | inspector.
    const ImGuiTableFlags tf = ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoSavedSettings;
    if (ImGui::BeginTable("##uieditor", 3, tf, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthFixed, 230.0f * sc);
        ImGui::TableSetupColumn("canvas", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthFixed, 330.0f * sc);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        const float h = ImGui::GetContentRegionAvail().y;
        if (ImGui::BeginChild("##uileft", ImVec2(0, h), ImGuiChildFlags_None)) {
            drawPalette(ed, *d);
            drawHierarchyPanel(ed, *d);
        }
        ImGui::EndChild();
        ImGui::TableSetColumnIndex(1);
        if (ImGui::BeginChild("##uicanvas", ImVec2(0, h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            drawCanvas(ed, *d);
        ImGui::EndChild();
        ImGui::TableSetColumnIndex(2);
        if (ImGui::BeginChild("##uiright", ImVec2(0, h), ImGuiChildFlags_None)) drawInspectorPanel(ed, *d);
        ImGui::EndChild();
        ImGui::EndTable();
    }
}

} // namespace

void drawUiEditor(Editor& ed) {
    State& s = g_state;
    if (!panels().uiEditor) {
        s.focused = false;
        s.maximized = false;
        return;
    }
    // Shift+Space: maximize over the whole dock space (and back), like Unity.
    if (s.focused && !ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_Space, false))
        uiSetMaximized(!s.maximized);
    if (s.maximized) {
        // A separate window over the dock space; the docked tab steps aside meanwhile.
        ImVec2 pos = ImGui::GetMainViewport()->WorkPos, size = ImGui::GetMainViewport()->WorkSize;
        if (ImGuiWindow* vp = ImGui::FindWindowByName(kViewportWindow); vp && vp->DockNode) {
            const ImGuiDockNode* root = ImGui::DockNodeGetRootNode(vp->DockNode);
            pos = root->Pos;
            size = root->Size;
        }
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize(size);
        if (s.focusWindow) {
            ImGui::SetNextWindowFocus();
            s.focusWindow = false;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        const bool open = ImGui::Begin("UI Editor###UI Editor (maximized)", nullptr,
                                       ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                           ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings |
                                           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar(2);
        if (open) drawBody(ed);
        ImGui::End();
        return;
    }
    // First time (no saved layout for it): a tab beside the viewport.
    if (!ImGui::FindWindowByName(kUiEditorWindow) && !ImGui::FindWindowSettingsByID(ImHashStr(kUiEditorWindow)))
        if (ImGuiWindow* vp = ImGui::FindWindowByName(kViewportWindow); vp && vp->DockId)
            ImGui::SetNextWindowDockID(vp->DockId, ImGuiCond_Always);
    // Focus requests last a few frames: the window may only be docked on its first frames.
    if (s.focusWindow) {
        ImGui::SetNextWindowFocus();
        if (s.focusFrames <= 0) s.focusFrames = 4;
        if (--s.focusFrames <= 0) s.focusWindow = false;
    }
    ImGui::SetNextWindowSize(ImVec2(1200, 720), ImGuiCond_FirstUseEver);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const bool open = ImGui::Begin(kUiEditorWindow, &panels().uiEditor, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (!open) {
        s.focused = false;
        ImGui::End();
        return;
    }
    drawBody(ed);
    ImGui::End();
}

} // namespace sd::editor
