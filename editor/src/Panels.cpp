// Editor panels: Hierarchy, Assets, Console (+ log capture), Stats.
// The Inspector and Scene settings live in Inspector.cpp; the Viewport in Viewport.cpp.
#include "Editor.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <spdlog/sinks/base_sink.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd::editor {

namespace fs = std::filesystem;

PanelVisibility& panels() {
    static PanelVisibility visibility;
    return visibility;
}

namespace {

constexpr const char* kEntityPayload = "SD_ENTITY"; // u32 entity id
constexpr const char* kMeshPayload = "SD_MESH";     // mesh name, NUL-terminated

u32 entityId(Entity e) { return static_cast<u32>(entt::to_integral(e)); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool acceptEntityDrop(Entity& out) {
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kEntityPayload)) {
        u32 id = 0;
        std::memcpy(&id, p->Data, sizeof(id));
        out = static_cast<Entity>(id);
        return true;
    }
    return false;
}

// =====================================================================================
// Hierarchy
// =====================================================================================

// Changes to the world are collected while drawing and applied afterwards, so the
// tree being iterated never changes under us.
struct HierarchyAction {
    enum Kind { None, Create, Duplicate, Delete, Reparent, Rename } kind = None;
    Entity entity = kNullEntity; // subject / parent for Create
    Entity target = kNullEntity; // Reparent: new parent (null = root)
    std::string text;            // Create: preset, Rename: new name
};

struct HierarchyState {
    std::string filter;
    Entity renaming = kNullEntity;
    std::string renameBuffer;
    bool renameFocus = false;
    HierarchyAction action;
};

HierarchyState& hierarchyState() {
    static HierarchyState state;
    return state;
}

void startRename(Editor& ed, Entity e) {
    HierarchyState& st = hierarchyState();
    st.renaming = e;
    const Name* n = ed.world().tryGet<Name>(e);
    st.renameBuffer = n ? n->value : std::string();
    st.renameFocus = true;
}

void createMenuItems(HierarchyAction& action, Entity parent) {
    static const char* const kPresets[][2] = {
        {"Empty", "empty"}, {"Cube", "cube"}, {"Sphere", "sphere"}, {"Plane", "plane"}, {"Light", "light"}};
    for (const auto& p : kPresets)
        if (ImGui::MenuItem(p[0])) action = {HierarchyAction::Create, parent, kNullEntity, p[1]};
}

void entityContextMenu(Editor& ed, Entity e) {
    HierarchyState& st = hierarchyState();
    if (ImGui::BeginPopupContextItem("entity_ctx")) {
        ed.select(e);
        if (ImGui::BeginMenu("Create Child")) {
            createMenuItems(st.action, e);
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D")) st.action = {HierarchyAction::Duplicate, e, kNullEntity, {}};
        if (ImGui::MenuItem("Rename", "F2")) startRename(ed, e);
        if (ed.world().valid(ed.world().parent(e)) && ImGui::MenuItem("Unparent"))
            st.action = {HierarchyAction::Reparent, e, kNullEntity, {}};
        ImGui::Separator();
        if (ImGui::MenuItem("Delete", "Del")) st.action = {HierarchyAction::Delete, e, kNullEntity, {}};
        ImGui::EndPopup();
    }
}

// Small text markers after the label for lights and meshes.
void entityMarkers(World& world, Entity e) {
    const bool light = world.has<PointLightComponent>(e);
    const bool mesh = world.has<MeshRenderer>(e);
    if (!light && !mesh) return;
    ImGui::SameLine();
    ImGui::TextDisabled("%s%s", mesh ? "[M]" : "", light ? "[L]" : "");
}

void drawEntityNode(Editor& ed, Entity e, bool recurse) {
    World& world = ed.world();
    HierarchyState& st = hierarchyState();

    std::vector<Entity> kids;
    if (recurse)
        for (Entity c : world.children(e))
            if (!world.pendingDestroy(c)) kids.push_back(c);

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_DrawLinesToNodes;
    if (kids.empty()) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (ed.selected() == e) flags |= ImGuiTreeNodeFlags_Selected;

    ImGui::PushID(static_cast<int>(entityId(e)));
    const bool renaming = st.renaming == e;
    std::string label = renaming ? std::string() : ed.entityLabel(e);
    bool open = ImGui::TreeNodeEx("##node", flags | (renaming ? ImGuiTreeNodeFlags_AllowOverlap : 0), "%s", label.c_str());

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) ed.select(e);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) ed.focus(e);

    if (ImGui::BeginDragDropSource()) {
        u32 id = entityId(e);
        ImGui::SetDragDropPayload(kEntityPayload, &id, sizeof(id));
        ImGui::TextUnformatted(ed.entityLabel(e).c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
        Entity dropped = kNullEntity;
        if (acceptEntityDrop(dropped) && dropped != e && world.valid(dropped))
            st.action = {HierarchyAction::Reparent, dropped, e, {}};
        ImGui::EndDragDropTarget();
    }
    entityContextMenu(ed, e);

    if (renaming) {
        ImGui::SameLine();
        if (st.renameFocus) {
            ImGui::SetKeyboardFocusHere();
            st.renameFocus = false;
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        bool enter = ImGui::InputText("##rename", &st.renameBuffer,
                                      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            st.renaming = kNullEntity;
        } else if (enter || ImGui::IsItemDeactivated()) {
            st.action = {HierarchyAction::Rename, e, kNullEntity, st.renameBuffer};
            st.renaming = kNullEntity;
        }
    } else {
        entityMarkers(world, e);
    }

    if (open && !kids.empty()) {
        for (Entity c : kids) drawEntityNode(ed, c, true);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void applyHierarchyAction(Editor& ed) {
    HierarchyState& st = hierarchyState();
    HierarchyAction a = std::move(st.action);
    st.action = {};
    World& world = ed.world();
    switch (a.kind) {
    case HierarchyAction::None:
        break;
    case HierarchyAction::Create: {
        Entity parent = world.valid(a.entity) ? a.entity : kNullEntity;
        Entity created = ed.createEntity(a.text, parent);
        if (world.valid(created)) ed.select(created);
        break;
    }
    case HierarchyAction::Duplicate:
        if (world.valid(a.entity)) {
            Entity copy = ed.duplicate(a.entity);
            if (world.valid(copy)) ed.select(copy);
        }
        break;
    case HierarchyAction::Delete:
        if (world.valid(a.entity)) {
            bool wasSelected = ed.selected() == a.entity;
            ed.destroy(a.entity);
            if (wasSelected) ed.select(kNullEntity);
        }
        break;
    case HierarchyAction::Reparent:
        if (world.valid(a.entity) && world.parent(a.entity) != a.target) ed.reparent(a.entity, a.target);
        break;
    case HierarchyAction::Rename:
        if (world.valid(a.entity)) {
            Name* n = world.tryGet<Name>(a.entity);
            if (!n || n->value != a.text) {
                ed.recordUndo("Rename");
                world.add<Name>(a.entity, Name{a.text});
                ed.markDirty();
            }
        }
        break;
    }
}

} // namespace

void drawHierarchy(Editor& ed) {
    if (!panels().hierarchy) return;
    if (!ImGui::Begin(kHierarchyWindow, &panels().hierarchy)) {
        ImGui::End();
        return;
    }
    World& world = ed.world();
    HierarchyState& st = hierarchyState();
    if (st.renaming != kNullEntity && !world.valid(st.renaming)) st.renaming = kNullEntity;

    // Toolbar: create button + search box.
    if (ImGui::Button("+")) ImGui::OpenPopup("create_popup");
    ImGui::SetItemTooltip("Create entity");
    if (ImGui::BeginPopup("create_popup")) {
        createMenuItems(st.action, kNullEntity);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "Search", &st.filter);

    ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_None);

    std::vector<Entity> all;
    for (Entity e : world.view<Transform>())
        if (!world.pendingDestroy(e)) all.push_back(e);
    std::sort(all.begin(), all.end(), [](Entity a, Entity b) { return entityId(a) < entityId(b); });

    if (!st.filter.empty()) {
        // Flat list of matches.
        std::string needle = lower(st.filter);
        for (Entity e : all)
            if (lower(ed.entityLabel(e)).find(needle) != std::string::npos) drawEntityNode(ed, e, false);
    } else {
        for (Entity e : all)
            if (!world.valid(world.parent(e))) drawEntityNode(ed, e, true);
    }

    // The rest of the panel: drop here to unparent, right-click to create.
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float h = std::max(avail.y, ImGui::GetFrameHeight() * 2.0f);
    ImVec2 dropPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##empty", ImVec2(std::max(avail.x, 1.0f), h));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) ed.select(kNullEntity);
    ImGui::OpenPopupOnItemClick("empty_ctx", ImGuiPopupFlags_MouseButtonRight);
    if (ImGui::GetDragDropPayload() && ImGui::GetDragDropPayload()->IsDataType(kEntityPayload)) {
        ImGui::GetWindowDrawList()->AddText(ImVec2(dropPos.x + 4.0f, dropPos.y + 4.0f),
                                            ImGui::GetColorU32(ImGuiCol_TextDisabled), "Drop here to unparent");
    }
    if (ImGui::BeginDragDropTarget()) {
        Entity dropped = kNullEntity;
        if (acceptEntityDrop(dropped) && world.valid(dropped))
            st.action = {HierarchyAction::Reparent, dropped, kNullEntity, {}};
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopup("empty_ctx")) {
        ImGui::TextDisabled("Create");
        ImGui::Separator();
        createMenuItems(st.action, kNullEntity);
        ImGui::EndPopup();
    }

    // Keys while the hierarchy has focus (Ctrl+D / C / V are global).
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
        st.renaming == kNullEntity) {
        Entity sel = ed.selected();
        if (sel != kNullEntity && world.valid(sel)) {
            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) st.action = {HierarchyAction::Delete, sel, kNullEntity, {}};
            if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) startRename(ed, sel);
        }
    }

    ImGui::EndChild();
    ImGui::End();

    applyHierarchyAction(ed);
}

// =====================================================================================
// Assets
// =====================================================================================

namespace {

struct DirEntry {
    fs::path path;
    std::string name;
    bool isDir = false;
    uintmax_t size = 0;
};

struct AssetsState {
    fs::path current; // folder shown on the right
    std::map<fs::path, std::vector<DirEntry>> cache;
    double cacheTime = -1.0;
    std::unordered_map<std::string, SoundRef> sounds;
    std::string meshFilter;
};

AssetsState& assetsState() {
    static AssetsState state;
    return state;
}

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

const std::vector<DirEntry>& listDir(const fs::path& dir) {
    AssetsState& st = assetsState();
    auto it = st.cache.find(dir);
    if (it != st.cache.end()) return it->second;
    std::vector<DirEntry> out;
    std::error_code ec;
    for (fs::directory_iterator i(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && i != end;
         i.increment(ec)) {
        DirEntry d;
        d.path = i->path();
        d.name = d.path.filename().string();
        if (d.name.empty() || d.name[0] == '.') continue; // hidden files
        std::error_code e2;
        d.isDir = i->is_directory(e2);
        if (!d.isDir) d.size = i->file_size(e2);
        out.push_back(std::move(d));
    }
    std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) {
        if (a.isDir != b.isDir) return a.isDir;
        return lower(a.name) < lower(b.name);
    });
    return st.cache.emplace(dir, std::move(out)).first->second;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isScene(const std::string& name) {
    std::string n = lower(name);
    return endsWith(n, ".scene.json") || endsWith(n, ".scene");
}
bool isWav(const std::string& name) { return endsWith(lower(name), ".wav"); }

void folderTree(const fs::path& dir, const std::string& label) {
    AssetsState& st = assetsState();
    bool hasSubdirs = false;
    for (const DirEntry& d : listDir(dir))
        if (d.isDir) {
            hasSubdirs = true;
            break;
        }
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth;
    if (!hasSubdirs) flags |= ImGuiTreeNodeFlags_Leaf;
    if (st.current == dir) flags |= ImGuiTreeNodeFlags_Selected;
    // A folder on the way to the current one starts open.
    std::string cur = st.current.generic_string(), here = dir.generic_string();
    if (cur.size() > here.size() && cur.compare(0, here.size(), here) == 0) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    bool open = ImGui::TreeNodeEx(here.c_str(), flags, "%s", label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) st.current = dir;
    if (open) {
        for (const DirEntry& d : listDir(dir))
            if (d.isDir) folderTree(d.path, d.name);
        ImGui::TreePop();
    }
}

std::string sizeText(uintmax_t bytes) {
    char buf[32];
    if (bytes < 1024) std::snprintf(buf, sizeof(buf), "%u B", static_cast<unsigned>(bytes));
    else if (bytes < 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    else std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    return buf;
}

void filesTab(Editor& ed) {
    AssetsState& st = assetsState();
    std::error_code ec;
    fs::path root = ed.projectDir().empty() ? fs::current_path(ec) : fs::absolute(ed.projectDir(), ec);
    root = root.lexically_normal();
    if (!root.has_filename() && root.has_relative_path()) root = root.parent_path(); // drop a trailing separator
    if (st.current.empty() || st.current.generic_string().rfind(root.generic_string(), 0) != 0 ||
        !fs::is_directory(st.current, ec))
        st.current = root;

    // Refresh the cached listings every ~2 s, or on demand.
    double now = nowSeconds();
    bool refresh = ImGui::Button("Refresh");
    if (refresh || now - st.cacheTime > 2.0) {
        st.cache.clear();
        st.cacheTime = now;
    }

    // Breadcrumb: root > sub > sub
    ImGui::SameLine();
    fs::path rel = st.current.lexically_relative(root);
    fs::path walk = root;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, ImGui::GetStyle().ItemSpacing.y));
    if (ImGui::SmallButton(root.filename().string().empty() ? root.string().c_str() : root.filename().string().c_str()))
        st.current = root;
    int depth = 0;
    for (const fs::path& part : rel) {
        if (part == ".") continue;
        walk /= part;
        ImGui::SameLine();
        ImGui::TextDisabled(">");
        ImGui::SameLine();
        ImGui::PushID(depth++);
        if (ImGui::SmallButton(part.string().c_str())) st.current = walk;
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::Separator();

    // Left: folder tree. Right: contents of the current folder.
    ImGui::BeginChild("folders", ImVec2(ImGui::GetFontSize() * 12.0f, 0),
                      ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    folderTree(root, root.filename().string().empty() ? root.string() : root.filename().string());
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("files", ImVec2(0, 0));
    if (st.current != root && ImGui::Selectable("..", false, ImGuiSelectableFlags_AllowDoubleClick) &&
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        st.current = st.current.parent_path();

    fs::path next; // folder to enter (applied after the loop: the listing may be invalidated)
    if (ImGui::BeginTable("files_table", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("size", ImGuiTableColumnFlags_WidthFixed);
        int row = 0;
        for (const DirEntry& d : listDir(st.current)) {
            ImGui::PushID(row++);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const bool scene = !d.isDir && isScene(d.name);
            std::string label = d.isDir ? "[" + d.name + "]" : d.name;
            if (scene) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.8f, 1.0f, 1.0f));
            bool clicked = ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick);
            if (scene) ImGui::PopStyleColor();
            if (clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if (d.isDir) next = d.path;
                else if (scene) ed.openScene(d.path.string());
            }
            if (scene) ImGui::SetItemTooltip("Double-click to open");
            if (ImGui::BeginPopupContextItem("file_ctx")) {
                if (scene && ImGui::MenuItem("Open scene")) ed.openScene(d.path.string());
                if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(d.path.generic_string().c_str());
                ImGui::EndPopup();
            }

            ImGui::TableSetColumnIndex(1);
            if (!d.isDir && isWav(d.name) && ed.app().audio().available()) {
                if (ImGui::SmallButton("Play")) {
                    std::string key = d.path.string();
                    SoundRef& sound = st.sounds[key];
                    if (!sound) sound = ed.app().audio().loadFile(key);
                    if (sound) ed.app().audio().play(sound);
                }
            }
            ImGui::TableSetColumnIndex(2);
            if (!d.isDir) ImGui::TextDisabled("%s", sizeText(d.size).c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    if (!next.empty()) st.current = next;
    if (refresh) st.sounds.clear(); // pick up re-exported sounds
}

void meshesTab(Editor& ed) {
    AssetsState& st = assetsState();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##meshfilter", "Search", &st.meshFilter);
    ImGui::TextDisabled("Drag a mesh onto a Mesh field in the Inspector.");
    ImGui::BeginChild("mesh_list");
    std::string needle = lower(st.meshFilter);
    for (const std::string& name : ed.meshes().names()) {
        if (!needle.empty() && lower(name).find(needle) == std::string::npos) continue;
        ImGui::Selectable(name.c_str());
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload(kMeshPayload, name.c_str(), name.size() + 1);
            ImGui::Text("Mesh: %s", name.c_str());
            ImGui::EndDragDropSource();
        }
    }
    ImGui::EndChild();
}

} // namespace

void drawAssets(Editor& ed) {
    if (!panels().assets) return;
    if (!ImGui::Begin(kAssetsWindow, &panels().assets)) {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTabBar("assets_tabs")) {
        if (ImGui::BeginTabItem("Files")) {
            filesTab(ed);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Meshes")) {
            meshesTab(ed);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// =====================================================================================
// Console
// =====================================================================================

std::mutex& capturedLogMutex();

namespace {

constexpr size_t kMaxLogLines = 3000;

// Keeps formatted lines (no colour codes) in capturedLog(). spdlog may call it
// from any thread (e.g. audio), so the deque is guarded by capturedLogMutex().
class CaptureSink final : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t buf;
        formatter_->format(msg, buf);
        std::string text(buf.data(), buf.size());
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
        std::lock_guard lock(capturedLogMutex());
        std::deque<LogLine>& log = capturedLog();
        log.push_back({static_cast<int>(msg.level), std::move(text)});
        while (log.size() > kMaxLogLines) log.pop_front();
    }
    void flush_() override {}
};

struct ConsoleState {
    bool showInfo = true, showWarn = true, showError = true;
    ImGuiTextFilter filter;
    size_t lastCount = 0;
    bool scrollToBottom = false;
};

ConsoleState& consoleState() {
    static ConsoleState state;
    return state;
}

ImVec4 levelColor(int level) {
    switch (level) {
    case spdlog::level::trace:
    case spdlog::level::debug:
        return ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
    case spdlog::level::warn:
        return ImVec4(1.0f, 0.8f, 0.3f, 1.0f);
    case spdlog::level::err:
    case spdlog::level::critical:
        return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
    default:
        return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }
}

bool levelShown(const ConsoleState& st, int level) {
    if (level >= spdlog::level::err) return st.showError;
    if (level == spdlog::level::warn) return st.showWarn;
    return st.showInfo;
}

} // namespace

// Guards capturedLog(). Not declared in Editor.h yet; Editor::clearLog() should lock it:
//   std::mutex& capturedLogMutex();
std::mutex& capturedLogMutex() {
    static std::mutex m;
    return m;
}

std::deque<LogLine>& capturedLog() {
    static std::deque<LogLine> lines;
    return lines;
}

void installLogCapture() {
    static bool installed = false;
    if (installed) return;
    installed = true;
    log::init(); // make sure the "standard" logger is the default before adding to it
    auto sink = std::make_shared<CaptureSink>();
    sink->set_pattern("[%H:%M:%S.%e] [%l] %v");
    spdlog::default_logger()->sinks().push_back(std::move(sink));
}

void drawConsole(Editor& ed) {
    (void)ed;
    if (!panels().console) return;
    if (!ImGui::Begin(kConsoleWindow, &panels().console)) {
        ImGui::End();
        return;
    }
    ConsoleState& st = consoleState();

    bool clear = ImGui::Button("Clear");
    ImGui::SameLine();
    bool copy = ImGui::Button("Copy");
    ImGui::SameLine();
    ImGui::Checkbox("Info", &st.showInfo);
    ImGui::SameLine();
    ImGui::Checkbox("Warn", &st.showWarn);
    ImGui::SameLine();
    ImGui::Checkbox("Error", &st.showError);
    ImGui::SameLine();
    st.filter.Draw("##filter", -FLT_MIN);
    if (ImGui::IsItemHovered() && !st.filter.IsActive()) ImGui::SetTooltip("Filter (\"word,-exclude\")");
    ImGui::Separator();

    ImGui::BeginChild("log", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    {
        // Held while drawing: other threads only wait for the length of this panel.
        std::lock_guard lock(capturedLogMutex());
        std::deque<LogLine>& log = capturedLog();
        if (clear) {
            log.clear();
            st.lastCount = 0;
        }
        std::vector<int> visible;
        visible.reserve(log.size());
        for (size_t i = 0; i < log.size(); ++i)
            if (levelShown(st, log[i].level) && st.filter.PassFilter(log[i].text.c_str()))
                visible.push_back(static_cast<int>(i));

        if (copy) {
            std::string all;
            for (int i : visible) all += log[static_cast<size_t>(i)].text + "\n";
            ImGui::SetClipboardText(all.c_str());
        }

        // Follow new lines only if the view was already at the bottom.
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visible.size()));
        while (clipper.Step())
            for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
                const LogLine& line = log[static_cast<size_t>(visible[static_cast<size_t>(r)])];
                ImGui::PushStyleColor(ImGuiCol_Text, levelColor(line.level));
                ImGui::TextUnformatted(line.text.c_str());
                ImGui::PopStyleColor();
            }
        if (log.size() != st.lastCount && atBottom) st.scrollToBottom = true;
        st.lastCount = log.size();
    }
    if (st.scrollToBottom) {
        ImGui::SetScrollHereY(1.0f);
        st.scrollToBottom = false;
    }
    ImGui::EndChild();
    ImGui::End();
}

// =====================================================================================
// Stats
// =====================================================================================

void drawStats(Editor& ed) {
    if (!panels().stats) return;
    if (!ImGui::Begin(kStatsWindow, &panels().stats)) {
        ImGui::End();
        return;
    }
    const FrameTiming& t = ed.app().timing();
    const RenderStats& r = ed.app().renderer().stats();
    const char* mode = ed.mode() == Mode::Edit ? "Edit" : ed.mode() == Mode::Play ? "Play" : "Paused";

    if (ImGui::BeginTable("stats", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        auto row = [](const char* name) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(name);
            ImGui::TableSetColumnIndex(1);
        };
        row("FPS"); ImGui::Text("%.1f", t.fps);
        row("Frame"); ImGui::Text("%.2f ms", t.frameSeconds * 1000.0);
        row("Time"); ImGui::Text("%.1f s", t.timeSeconds);
        row("Fixed steps"); ImGui::Text("%llu", static_cast<unsigned long long>(t.fixedSteps));
        row("Draw calls"); ImGui::Text("%u", r.drawCalls);
        row("Instances"); ImGui::Text("%u", r.instances);
        row("Triangles"); ImGui::Text("%u", r.triangles);
        row("Lights"); ImGui::Text("%u", r.lights);
        row("Entities"); ImGui::Text("%zu", ed.world().size());
        row("Mode"); ImGui::TextUnformatted(mode);
        row("Audio voices"); ImGui::Text("%d", ed.app().audio().activeVoices());
        ImGui::EndTable();
    }
    ImGui::End();
}

} // namespace sd::editor
