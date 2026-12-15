// The Assets window: the project's files.
//
//   +-----------------------------------------------------------------------------+
//   | < > ^  project > models > props          [search........]  [grid|list] size |
//   | + New   All Models Textures Scenes Prefabs Sounds Data          Sort: Name  |
//   +---------------+-------------------------------------------------------------+
//   | folder tree   |  tiles (thumbnail or type icon + name) or a details list    |
//   |               |                                                             |
//   +---------------+-------------------------------------------------------------+
//   | status: what is selected                                                    |
//
// Listings are cached per folder and refreshed when a folder's modification time
// changes (checked about once a second, and right away when the window gets the
// focus back). Typing in the search box, or picking a type, lists everything below
// the current folder. Thumbnails come from Thumbnails.h.
#include "Editor.h"
#include "AudioTools.h"
#include "MaterialEditor.h"
#include "ScriptTools.h"
#include "Theme.h"
#include "Thumbnails.h"
#include "TimelinePanel.h"
#include "UiEditor.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // BeginDragDropTargetCustom
#include <imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

constexpr const char* kEntityPayload = "SD_ENTITY"; // u32 entity id (Panels.cpp)
constexpr const char* kMeshPayload = "SD_MESH";     // mesh name, NUL-terminated
constexpr const char* kMeshesFolder = ":meshes";    // the "Built-in Meshes" pseudo folder
constexpr size_t kMaxSearchResults = 5000;

struct Item {
    std::string path;    // absolute, forward slashes; "mesh:<name>" for a built-in mesh
    std::string name;    // file name with its extension
    std::string label;   // what the tile shows: the name without the extension
    std::string lowered; // lower-case name, for search and sorting
    std::string folder;  // search results: the folder relative to the project
    AssetKind kind = AssetKind::Other;
    bool mesh = false;   // a built-in mesh
    u64 size = 0;
    i64 time = 0;        // modification time, seconds since the epoch
};

enum class Sort { Name, Type, Date, Size };

struct KindInfo {
    const char* label;  // "Model"
    const char* plural; // filter chip: "Models"
    const char* icon;
    ImVec4 color;
};

const KindInfo& kindInfo(AssetKind kind) {
    static const KindInfo kInfo[] = {
        {"Folder", "Folders", ICON_FA_FOLDER, ImVec4(0.86f, 0.71f, 0.38f, 1.0f)},
        {"Scene", "Scenes", ICON_FA_MOUNTAIN_SUN, ImVec4(0.42f, 0.78f, 0.55f, 1.0f)},
        {"Prefab", "Prefabs", ICON_FA_CUBES, ImVec4(0.38f, 0.66f, 1.0f, 1.0f)},
        {"Model", "Models", ICON_FA_CUBE, ImVec4(0.93f, 0.60f, 0.33f, 1.0f)},
        {"Texture", "Textures", ICON_FA_IMAGE, ImVec4(0.80f, 0.50f, 0.86f, 1.0f)},
        {"Sound", "Sounds", ICON_FA_VOLUME_HIGH, ImVec4(0.93f, 0.45f, 0.52f, 1.0f)},
        {"Data", "Data", ICON_FA_FILE_CODE, ImVec4(0.55f, 0.80f, 0.84f, 1.0f)},
        {"Script", "Scripts", ICON_FA_CODE, ImVec4(0.98f, 0.82f, 0.36f, 1.0f)},
        {"Material", "Materials", ICON_FA_PALETTE, ImVec4(0.95f, 0.52f, 0.78f, 1.0f)},
        {"UI Document", "UI", ICON_FA_OBJECT_GROUP, ImVec4(0.40f, 0.85f, 0.78f, 1.0f)},
        {"File", "Files", ICON_FA_FILE, ImVec4(0.62f, 0.64f, 0.68f, 1.0f)},
    };
    return kInfo[static_cast<int>(kind)];
}

struct BrowserState {
    std::string root;    // project folder, absolute, without a trailing slash
    std::string current; // folder shown, or kMeshesFolder
    std::vector<std::string> back, forward;

    // Listings
    std::unordered_map<std::string, std::vector<Item>> dirs; // by folder
    std::unordered_map<std::string, i64> dirStamps;          // modification time when listed
    double lastPoll = -1.0;
    u64 generation = 1; // goes up when a listing was dropped
    bool hadFocus = true;

    // What the content area shows
    std::vector<Item> items;
    std::string itemsKey;
    u64 itemsGeneration = 0;
    bool truncated = false;
    int columns = 1;

    // View options
    std::string search;
    int kindFilter = -1; // AssetKind, or -1 for everything
    Sort sort = Sort::Name;
    bool descending = false;
    bool focusSearch = false;

    // Selection: paths. `cursor` is the one the keyboard moves, `anchor` where a Shift range starts.
    std::vector<std::string> selection;
    std::string cursor, anchor;
    std::string scrollTo;

    // Rename in place
    std::string renaming;
    std::string renameBuffer;
    bool renameFocus = false;

    // Things asked for while drawing, done afterwards
    std::string navigate;
    std::vector<std::string> askDelete;
    bool openDeletePopup = false;
    bool wantFocus = false;
    std::string openTreeTo; // expand the folder tree down to this folder

    std::unordered_map<std::string, SoundRef> sounds;
};

BrowserState& state() {
    static BrowserState st;
    return st;
}

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string lowerCopy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isMeshPath(const std::string& path) { return path.rfind("mesh:", 0) == 0; }

// "crate.prefab.json" -> {"crate", ".prefab.json"}; the editor's double extensions stay whole.
void splitName(const std::string& name, bool isDir, std::string& stem, std::string& ext) {
    stem = name;
    ext.clear();
    if (isDir) return;
    const std::string low = lowerCopy(name);
    for (const char* compound : {".scene.json", ".prefab.json", ".material.json", ".ui.json", ".timeline.json", ".autosave.json"})
        if (endsWith(low, compound) && name.size() > std::strlen(compound)) {
            stem = name.substr(0, name.size() - std::strlen(compound));
            ext = name.substr(stem.size());
            return;
        }
    const size_t dot = name.rfind('.');
    if (dot != std::string::npos && dot > 0) {
        stem = name.substr(0, dot);
        ext = name.substr(dot);
    }
}

i64 toUnixSeconds(fs::file_time_type t) {
    using namespace std::chrono;
    // Portable enough: shift by the difference between the two clocks' "now".
    const auto sys = time_point_cast<system_clock::duration>(t - fs::file_time_type::clock::now() + system_clock::now());
    return duration_cast<seconds>(sys.time_since_epoch()).count();
}

i64 dirStamp(const std::string& dir) {
    std::error_code ec;
    const auto t = fs::last_write_time(dir, ec);
    return ec ? -1 : static_cast<i64>(t.time_since_epoch().count());
}

std::string parentOf(const std::string& path) { return fs::path(path).parent_path().generic_string(); }
std::string fileNameOf(const std::string& path) { return fs::path(path).filename().string(); }

bool isTimelineFile(const std::string& name) {
    const std::string low = lowerCopy(name);
    return low.size() > std::strlen(kTimelineExtension) &&
           low.compare(low.size() - std::strlen(kTimelineExtension), std::string::npos, kTimelineExtension) == 0;
}

bool isInside(const std::string& path, const std::string& folder) {
    return path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 && path[folder.size()] == '/';
}

std::string sizeText(u64 bytes) {
    char buf[32];
    if (bytes < 1024) std::snprintf(buf, sizeof(buf), "%u B", static_cast<unsigned>(bytes));
    else if (bytes < 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    else std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    return buf;
}

std::string timeText(i64 unixSeconds) {
    if (unixSeconds <= 0) return {};
    const std::time_t t = static_cast<std::time_t>(unixSeconds);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm);
    return buf;
}

// --- Listings ------------------------------------------------------------------------

const std::vector<Item>& listDir(const std::string& dir) {
    BrowserState& st = state();
    if (auto it = st.dirs.find(dir); it != st.dirs.end()) return it->second;
    std::vector<Item> out;
    std::error_code ec;
    for (fs::directory_iterator i(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && i != end; i.increment(ec)) {
        Item item;
        item.name = i->path().filename().string();
        if (item.name.empty() || item.name[0] == '.') continue; // hidden: .thumbs, .trash, .git ...
        std::error_code e2;
        const bool isDir = i->is_directory(e2);
        if (!isDir && endsWith(lowerCopy(item.name), ".autosave.json")) continue; // the editor's own backups
        item.path = i->path().generic_string();
        item.kind = isDir ? AssetKind::Folder : assetKind(item.name);
        std::string ext;
        splitName(item.name, isDir, item.label, ext);
        // Plain files keep their extension in the label: it is all that tells them apart.
        if (item.kind == AssetKind::Other || item.kind == AssetKind::Data) item.label = item.name;
        item.lowered = lowerCopy(item.name);
        if (!isDir) item.size = static_cast<u64>(i->file_size(e2));
        const auto t = i->last_write_time(e2);
        if (!e2) item.time = toUnixSeconds(t);
        out.push_back(std::move(item));
    }
    st.dirStamps[dir] = dirStamp(dir);
    return st.dirs.emplace(dir, std::move(out)).first->second;
}

void invalidateListings() {
    BrowserState& st = state();
    st.dirs.clear();
    st.dirStamps.clear();
    ++st.generation;
}

// Drops the listings of folders that changed on disk.
void pollListings() {
    BrowserState& st = state();
    bool changed = false;
    for (auto it = st.dirStamps.begin(); it != st.dirStamps.end();) {
        if (dirStamp(it->first) != it->second) {
            st.dirs.erase(it->first);
            it = st.dirStamps.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed) ++st.generation;
}

void collectRecursive(const std::string& dir, const std::string& root, std::vector<Item>& out, bool& truncated) {
    if (out.size() >= kMaxSearchResults) {
        truncated = true;
        return;
    }
    // Copy: listing a subfolder can rehash the cache this reference points into.
    const std::vector<Item> entries = listDir(dir);
    for (const Item& item : entries) {
        if (item.kind == AssetKind::Folder) {
            collectRecursive(item.path, root, out, truncated);
        } else if (out.size() < kMaxSearchResults) {
            out.push_back(item);
            const std::string folder = parentOf(item.path);
            out.back().folder = folder.size() > root.size() ? folder.substr(root.size() + 1) : std::string();
        } else {
            truncated = true;
        }
    }
}

bool recursiveView(const BrowserState& st) { return !st.search.empty() || st.kindFilter >= 0; }

void sortItems(std::vector<Item>& items, Sort sort, bool descending) {
    std::stable_sort(items.begin(), items.end(), [&](const Item& a, const Item& b) {
        const bool da = a.kind == AssetKind::Folder, db = b.kind == AssetKind::Folder;
        if (da != db) return da; // folders first, whatever the order
        int c = 0;
        switch (sort) {
        case Sort::Type: c = static_cast<int>(a.kind) - static_cast<int>(b.kind); break;
        case Sort::Date: c = a.time < b.time ? 1 : a.time > b.time ? -1 : 0; break; // newest first
        case Sort::Size: c = a.size < b.size ? 1 : a.size > b.size ? -1 : 0; break; // largest first
        case Sort::Name: break;
        }
        if (c == 0) {
            c = a.lowered.compare(b.lowered);
            if (sort != Sort::Name) return c < 0; // ties stay alphabetical
        }
        return descending ? c > 0 : c < 0;
    });
}

void rebuildItems(Editor& ed) {
    BrowserState& st = state();
    const std::string key = st.current + "|" + st.search + "|" + std::to_string(st.kindFilter) + "|" +
                            std::to_string(static_cast<int>(st.sort)) + (st.descending ? "d" : "a");
    if (key == st.itemsKey && st.itemsGeneration == st.generation) return;
    st.itemsKey = key;
    st.itemsGeneration = st.generation;
    st.items.clear();
    st.truncated = false;

    // Search words: all must be part of the name.
    std::vector<std::string> words;
    {
        const std::string low = lowerCopy(st.search);
        size_t i = 0;
        while (i < low.size()) {
            while (i < low.size() && low[i] == ' ') ++i;
            size_t end = low.find(' ', i);
            if (end == std::string::npos) end = low.size();
            if (end > i) words.push_back(low.substr(i, end - i));
            i = end;
        }
    }
    auto matches = [&](const Item& item) {
        if (st.kindFilter >= 0 && static_cast<int>(item.kind) != st.kindFilter) return false;
        for (const std::string& w : words)
            if (item.lowered.find(w) == std::string::npos) return false;
        return true;
    };

    if (st.current == kMeshesFolder) {
        for (const std::string& name : ed.meshes().names()) {
            Item item;
            item.path = "mesh:" + name;
            item.name = item.label = name;
            item.lowered = lowerCopy(name);
            item.kind = AssetKind::Model;
            item.mesh = true;
            if (matches(item)) st.items.push_back(std::move(item));
        }
    } else if (recursiveView(st)) {
        std::vector<Item> all;
        collectRecursive(st.current, st.root, all, st.truncated);
        for (Item& item : all)
            if (matches(item)) st.items.push_back(std::move(item));
    } else {
        st.items = listDir(st.current);
    }
    sortItems(st.items, st.sort, st.descending);
}

// --- Selection -------------------------------------------------------------------------

bool isSelected(const std::string& path) {
    const BrowserState& st = state();
    return std::find(st.selection.begin(), st.selection.end(), path) != st.selection.end();
}

void selectOnly(const std::string& path) {
    BrowserState& st = state();
    st.selection.clear();
    if (!path.empty()) st.selection.push_back(path);
    st.cursor = st.anchor = path;
}

void clearSelection() { selectOnly({}); }

int indexOf(const std::string& path) {
    const BrowserState& st = state();
    for (size_t i = 0; i < st.items.size(); ++i)
        if (st.items[i].path == path) return static_cast<int>(i);
    return -1;
}

void selectRangeTo(const std::string& path) {
    BrowserState& st = state();
    const int a = indexOf(st.anchor), b = indexOf(path);
    if (a < 0 || b < 0) {
        selectOnly(path);
        return;
    }
    st.selection.clear();
    for (int i = std::min(a, b); i <= std::max(a, b); ++i) st.selection.push_back(st.items[static_cast<size_t>(i)].path);
    st.cursor = path;
}

void toggleSelected(const std::string& path) {
    BrowserState& st = state();
    auto it = std::find(st.selection.begin(), st.selection.end(), path);
    if (it != st.selection.end()) st.selection.erase(it);
    else st.selection.push_back(path);
    st.cursor = st.anchor = path;
}

// Selected files and folders (never built-in meshes), the clicked one included.
std::vector<std::string> selectedFiles(const std::string& including = {}) {
    const BrowserState& st = state();
    std::vector<std::string> out;
    if (!including.empty() && !isSelected(including)) out.push_back(including);
    else out = st.selection;
    out.erase(std::remove_if(out.begin(), out.end(), isMeshPath), out.end());
    return out;
}

// --- Navigation --------------------------------------------------------------------------

void goTo(const std::string& folder, bool history = true) {
    BrowserState& st = state();
    if (folder.empty() || folder == st.current) return;
    if (history) {
        st.back.push_back(st.current);
        if (st.back.size() > 64) st.back.erase(st.back.begin());
        st.forward.clear();
    }
    st.current = folder;
    st.renaming.clear();
    st.openTreeTo = folder;
    clearSelection();
}

void goBack() {
    BrowserState& st = state();
    if (st.back.empty()) return;
    st.forward.push_back(st.current);
    const std::string to = st.back.back();
    st.back.pop_back();
    goTo(to, false);
}

void goForward() {
    BrowserState& st = state();
    if (st.forward.empty()) return;
    st.back.push_back(st.current);
    const std::string to = st.forward.back();
    st.forward.pop_back();
    goTo(to, false);
}

void goUp() {
    BrowserState& st = state();
    if (st.current == kMeshesFolder) goTo(st.root);
    else if (st.current != st.root) goTo(parentOf(st.current));
}

// --- File operations ---------------------------------------------------------------------

// dir/stem.ext, or "dir/stem 2.ext"... if that exists.
std::string uniquePath(const std::string& dir, const std::string& stem, const std::string& ext) {
    std::error_code ec;
    std::string path = dir + "/" + stem + ext;
    for (int i = 2; fs::exists(path, ec) && i < 10000; ++i) path = dir + "/" + stem + " " + std::to_string(i) + ext;
    return path;
}

void startRename(const std::string& path) {
    BrowserState& st = state();
    if (path.empty() || isMeshPath(path)) return;
    std::error_code ec;
    std::string ext;
    splitName(fileNameOf(path), fs::is_directory(path, ec), st.renameBuffer, ext);
    st.renaming = path;
    st.renameFocus = true;
}

std::string writableFolder(const BrowserState& st) { return st.current == kMeshesFolder ? st.root : st.current; }

void newFolder() {
    BrowserState& st = state();
    const std::string path = uniquePath(writableFolder(st), "New Folder", "");
    std::error_code ec;
    if (!fs::create_directory(path, ec)) {
        SD_ERROR("Could not create folder {}: {}", path, ec.message());
        return;
    }
    if (st.current == kMeshesFolder) goTo(st.root);
    st.search.clear();
    st.kindFilter = -1;
    invalidateListings();
    selectOnly(path);
    st.scrollTo = path;
    startRename(path);
}

void newScene(Editor& ed) {
    BrowserState& st = state();
    const std::string path = uniquePath(writableFolder(st), "New Scene", ".scene.json");
    // An empty world with the editor's default look.
    World world;
    SceneSettings settings;
    settings.environment.clearColor = color::hex(0x15171d);
    settings.environment.ambient = color::hex(0x2a2d38);
    settings.camera.position = {0.0f, 4.0f, 8.0f};
    settings.camera.lookAt({0.0f, 0.5f, 0.0f});
    if (SceneResult r = saveSceneFile(path, world, settings, ed.serializeContext()); !r) {
        ed.notify("Could not create the scene: " + r.error, NotifyKind::Error);
        return;
    }
    if (st.current == kMeshesFolder) goTo(st.root);
    st.search.clear();
    st.kindFilter = -1;
    invalidateListings();
    selectOnly(path);
    st.scrollTo = path;
    startRename(path);
}

// A script from the template, in the current folder, then rename it in place.
void newScriptFile(Editor& ed) {
    BrowserState& st = state();
    const std::string rel = createScript(ed, writableFolder(st), "NewScript");
    if (rel.empty()) return;
    const std::string path = ed.assetAbsolute(rel);
    if (st.current == kMeshesFolder) goTo(st.root);
    st.search.clear();
    st.kindFilter = -1;
    invalidateListings();
    selectOnly(path);
    st.scrollTo = path;
    startRename(path);
}

void newMaterialFile(Editor& ed) {
    BrowserState& st = state();
    const std::string rel = createMaterialAsset(ed, writableFolder(st), "New Material");
    if (rel.empty()) return;
    const std::string path = ed.assetAbsolute(rel);
    if (st.current == kMeshesFolder) goTo(st.root);
    st.search.clear();
    st.kindFilter = -1;
    invalidateListings();
    selectOnly(path);
    st.scrollTo = path;
    startRename(path);
}

// An empty timeline in the current folder, then rename it in place.
void newTimelineFile(Editor& ed) {
    BrowserState& st = state();
    const std::string rel = createTimeline(ed, writableFolder(st), "New Timeline");
    if (rel.empty()) return;
    const std::string path = ed.assetAbsolute(rel);
    if (st.current == kMeshesFolder) goTo(st.root);
    st.search.clear();
    st.kindFilter = -1;
    invalidateListings();
    selectOnly(path);
    st.scrollTo = path;
    startRename(path);
}

// A UI document from the template, in the current folder, then rename it in place.
void newUiFile(Editor& ed) {
    BrowserState& st = state();
    const std::string rel = createUiDocument(ed, writableFolder(st), "New UI");
    if (rel.empty()) return;
    const std::string path = ed.assetAbsolute(rel);
    if (st.current == kMeshesFolder) goTo(st.root);
    st.search.clear();
    st.kindFilter = -1;
    invalidateListings();
    selectOnly(path);
    st.scrollTo = path;
    startRename(path);
}

bool renameFile(Editor& ed, const std::string& path, const std::string& newStem) {
    std::error_code ec;
    const bool isDir = fs::is_directory(path, ec);
    std::string stem, ext;
    splitName(fileNameOf(path), isDir, stem, ext);
    std::string name = newStem;
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    while (!name.empty() && name.front() == ' ') name.erase(name.begin());
    if (name.empty() || name == stem) return false;
    if (name.find_first_of("/\\:*?\"<>|") != std::string::npos || name[0] == '.') {
        ed.notify("That name can't be used for a file", NotifyKind::Warning);
        return false;
    }
    const std::string to = parentOf(path) + "/" + name + ext;
    if (fs::exists(to, ec)) {
        ed.notify(name + ext + " already exists", NotifyKind::Warning);
        return false;
    }
    fs::rename(path, to, ec);
    if (ec) {
        ed.notify("Could not rename: " + ec.message(), NotifyKind::Error);
        return false;
    }
    ed.retargetPrefabInstances(path, to);
    BrowserState& st = state();
    if (st.current == path || isInside(st.current, path)) st.current = to + st.current.substr(path.size());
    invalidateListings();
    selectOnly(to);
    st.scrollTo = to;
    return true;
}

void duplicateFiles(Editor& ed, const std::vector<std::string>& paths) {
    BrowserState& st = state();
    std::vector<std::string> made;
    for (const std::string& path : paths) {
        std::error_code ec;
        const bool isDir = fs::is_directory(path, ec);
        std::string stem, ext;
        splitName(fileNameOf(path), isDir, stem, ext);
        const std::string to = uniquePath(parentOf(path), stem + " copy", ext);
        fs::copy(path, to, fs::copy_options::recursive, ec);
        if (ec) ed.notify("Could not duplicate " + fileNameOf(path) + ": " + ec.message(), NotifyKind::Error);
        else made.push_back(to);
    }
    if (made.empty()) return;
    invalidateListings();
    st.selection = made;
    st.cursor = st.anchor = st.scrollTo = made.back();
}

// Deleting moves files into <project>/.trash (hidden from the browser), so a slip
// can be undone with any file manager, on every platform.
void trashFiles(Editor& ed, const std::vector<std::string>& paths) {
    BrowserState& st = state();
    const std::string trash = st.root + "/.trash";
    std::error_code ec;
    fs::create_directories(trash, ec);
    int moved = 0;
    for (const std::string& path : paths) {
        if (path == st.root || !isInside(path, st.root)) continue;
        const bool isDir = fs::is_directory(path, ec);
        std::string stem, ext;
        splitName(fileNameOf(path), isDir, stem, ext);
        const std::string to = uniquePath(trash, stem, ext);
        fs::rename(path, to, ec);
        if (ec) { // e.g. another volume: copy, then remove
            ec.clear();
            fs::copy(path, to, fs::copy_options::recursive, ec);
            if (!ec) fs::remove_all(path, ec);
        }
        if (ec) {
            ed.notify("Could not delete " + fileNameOf(path) + ": " + ec.message(), NotifyKind::Error);
            continue;
        }
        ++moved;
        if (st.current == path || isInside(st.current, path)) st.current = parentOf(path);
    }
    if (moved == 0) return;
    invalidateListings();
    clearSelection();
    ed.notify(moved == 1 ? "Moved " + fileNameOf(paths.front()) + " to .trash" : "Moved " + std::to_string(moved) + " items to .trash",
              NotifyKind::Info);
}

void moveFiles(Editor& ed, const std::vector<std::string>& paths, const std::string& folder) {
    BrowserState& st = state();
    std::vector<std::string> moved;
    for (const std::string& path : paths) {
        if (path == folder || parentOf(path) == folder || isInside(folder, path)) continue; // onto itself / into its own child
        std::error_code ec;
        const std::string to = folder + "/" + fileNameOf(path);
        if (fs::exists(to, ec)) {
            ed.notify(fileNameOf(path) + " already exists in " + fileNameOf(folder), NotifyKind::Warning);
            continue;
        }
        fs::rename(path, to, ec);
        if (ec) {
            ed.notify("Could not move " + fileNameOf(path) + ": " + ec.message(), NotifyKind::Error);
            continue;
        }
        ed.retargetPrefabInstances(path, to);
        if (st.current == path || isInside(st.current, path)) st.current = to + st.current.substr(path.size());
        moved.push_back(to);
    }
    if (moved.empty()) return;
    invalidateListings();
    clearSelection();
    ed.notify(moved.size() == 1 ? "Moved " + fileNameOf(moved.front()) + " to " + fileNameOf(folder)
                                : "Moved " + std::to_string(moved.size()) + " items to " + fileNameOf(folder),
              NotifyKind::Info);
}

void showInFileManager(const std::string& folder) {
    const std::string url = "file://" + folder;
    if (!SDL_OpenURL(url.c_str())) SD_WARN("Could not open {}: {}", folder, SDL_GetError());
}

void openItem(Editor& ed, const Item& item) {
    BrowserState& st = state();
    if (item.mesh) {
        // A new entity with this mesh, in front of the camera.
        const bool preset = item.name == "cube" || item.name == "sphere" || item.name == "plane";
        const Entity e = ed.createEntity(preset ? item.name : "empty");
        if (!preset && e != kNullEntity) {
            ed.world().add<MeshRenderer>(e, ed.meshes().get(item.name), solidMaterial(vec4(0.8f, 0.8f, 0.8f, 1.0f)));
            ed.world().get<Name>(e).value = item.name;
        }
        return;
    }
    switch (item.kind) {
    case AssetKind::Folder: st.navigate = item.path; break;
    case AssetKind::Scene: ed.openScene(item.path); break; // asks first if there are unsaved changes
    case AssetKind::Prefab:
    case AssetKind::Model: ed.placeAsset(item.path); break;
    case AssetKind::Sound: // play / stop the preview (AudioTools.cpp)
        if (soundPreviewPlaying(ed, item.path)) stopSoundPreview(ed);
        else startSoundPreview(ed, item.path);
        break;
    case AssetKind::Script: openInExternalEditor(ed, item.path, 1); break;
    case AssetKind::UiDocument: openUiDocument(ed, item.path); break; // UiEditor.cpp
    case AssetKind::Material: {
        // Onto the selected renderers (values are copied in).
        std::vector<Entity> targets;
        for (Entity e : ed.selection())
            if (ed.world().valid(e) && ed.world().has<MeshRenderer>(e)) targets.push_back(e);
        if (targets.empty() || ed.playing()) ed.notify("Select entities with a MeshRenderer to apply " + item.name, NotifyKind::Info);
        else applyMaterialAsset(ed, targets, item.path);
        break;
    }
    case AssetKind::Data:
        if (isTimelineFile(item.name)) {
            openTimeline(ed, item.path); // TimelinePanel.cpp
            break;
        }
        // Items, NPCs and sequences are edited in the Game Data window.
        if (isInside(item.path, st.root + "/data")) {
            panels().gameData = true;
            ImGui::SetWindowFocus(kGameDataWindow);
        }
        break;
    default: break;
    }
}

// --- Drawing helpers ---------------------------------------------------------------------

ImTextureRef textureRef(const Texture* tex) {
    return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex->handle())));
}

void centeredIcon(ImDrawList* dl, ImVec2 min, ImVec2 max, const char* icon, float size, ImU32 color) {
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, icon);
    dl->AddText(font, size, ImVec2(std::round((min.x + max.x - ts.x) * 0.5f), std::round((min.y + max.y - ts.y) * 0.5f)), color, icon);
}

// Draws an image inside a box, keeping its proportions.
void fitImage(ImDrawList* dl, const Texture* tex, ImVec2 min, ImVec2 max, float rounding) {
    const float w = static_cast<float>(std::max(tex->width(), 1u)), h = static_cast<float>(std::max(tex->height(), 1u));
    const float scale = std::min((max.x - min.x) / w, (max.y - min.y) / h);
    const ImVec2 half(std::round(w * scale * 0.5f), std::round(h * scale * 0.5f));
    const ImVec2 c(std::round((min.x + max.x) * 0.5f), std::round((min.y + max.y) * 0.5f));
    dl->AddImageRounded(textureRef(tex), ImVec2(c.x - half.x, c.y - half.y), ImVec2(c.x + half.x, c.y + half.y), ImVec2(0, 0),
                        ImVec2(1, 1), IM_COL32_WHITE, rounding);
}

// The size an image gets in a box of `size`, keeping its proportions.
ImVec2 fittedSize(const Texture* tex, float size) {
    const float w = static_cast<float>(std::max(tex->width(), 1u)), h = static_cast<float>(std::max(tex->height(), 1u));
    const float scale = size / std::max(w, h);
    return ImVec2(std::round(w * scale), std::round(h * scale));
}

// Breaks a label into at most two lines that fit `width`; the second ends in "..." if cut.
void wrapLabel(const std::string& text, float width, std::string& line1, std::string& line2) {
    line1 = text;
    line2.clear();
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return;
    auto fit = [&](const std::string& s, size_t from) {
        size_t n = 0, last = 0;
        while (from + n < s.size()) {
            size_t step = 1; // whole UTF-8 sequences
            while (from + n + step < s.size() && (static_cast<unsigned char>(s[from + n + step]) & 0xC0) == 0x80) ++step;
            if (ImGui::CalcTextSize(s.c_str() + from, s.c_str() + from + n + step).x > width) break;
            n += step;
            last = n;
        }
        return last;
    };
    size_t n = std::max<size_t>(fit(text, 0), 1);
    // Prefer to break after a separator near the end of the line.
    for (size_t k = n; k > n / 2 && k > 0; --k)
        if (std::strchr(" _-.", text[k - 1])) {
            n = k;
            break;
        }
    line1 = text.substr(0, n);
    line2 = text.substr(n);
    while (!line2.empty() && line2.front() == ' ') line2.erase(line2.begin());
    if (ImGui::CalcTextSize(line2.c_str()).x > width) {
        const float dots = ImGui::CalcTextSize("...").x;
        std::string cut = line2;
        while (!cut.empty() && ImGui::CalcTextSize(cut.c_str()).x + dots > width) {
            cut.pop_back();
            while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();
        }
        line2 = cut + "...";
    }
}

// The thumbnail of an item, or nullptr (then its type icon is drawn).
Texture* thumbnailOf(Editor& ed, const Item& item) {
    if (item.kind == AssetKind::Folder) return nullptr;
    if (!item.mesh && !Thumbnails::supports(item.name)) return nullptr;
    return ed.thumbnails().get(item.path);
}

void itemTooltip(Editor& ed, const Item& item) {
    if (!ImGui::BeginItemTooltip()) return;
    const KindInfo& info = kindInfo(item.kind);
    const float s = uiScale();
    if (Texture* tex = thumbnailOf(ed, item)) {
        const float size = std::round(128.0f * s);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 fitted = fittedSize(tex, size);
        ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + fitted.x, p.y + fitted.y), ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f * s);
        ImGui::Image(textureRef(tex), fitted);
    }
    ImGui::TextUnformatted(item.name.c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, info.color);
    ImGui::TextUnformatted(item.mesh ? "Built-in mesh" : info.label);
    ImGui::PopStyleColor();
    if (!item.mesh && item.kind != AssetKind::Folder) {
        ImGui::SameLine();
        ImGui::TextDisabled("  %s  %s", sizeText(item.size).c_str(), timeText(item.time).c_str());
    }
    if (!item.folder.empty()) ImGui::TextDisabled("%s", item.folder.c_str());
    const char* hint = item.mesh                         ? "Drag onto a Mesh field or into the viewport"
                       : item.kind == AssetKind::Prefab  ? "Drag into the viewport or the hierarchy to place an instance"
                       : item.kind == AssetKind::Model   ? "Drag into the viewport or the hierarchy to place it"
                       : item.kind == AssetKind::Scene   ? "Double-click to open"
                       : item.kind == AssetKind::Sound   ? "Click the play button or double-click to preview; drag onto a Sound field"
                       : item.kind == AssetKind::Script  ? "Double-click to open in the script editor; drag onto a Script field"
                       : item.kind == AssetKind::Material ? "Double-click to apply to the selection; drag onto a material preview"
                       : item.kind == AssetKind::UiDocument ? "Double-click to open in the UI Editor"
                       : isTimelineFile(item.name)          ? "Double-click to open in the Timeline; drag onto a CutscenePlayer"
                                                         : nullptr;
    if (hint) ImGui::TextDisabled("%s", hint);
    ImGui::EndTooltip();
}

// --- Item interaction (shared by tiles and list rows) --------------------------------------

struct ItemEvents {
    const Item* open = nullptr;
};

// Call right after the item's widget. Handles click / drag / drop / context menu.
void itemBehaviour(Editor& ed, const Item& item, bool clicked, ItemEvents& events) {
    BrowserState& st = state();
    ImGuiIO& io = ImGui::GetIO();
    if (clicked) {
        if (io.KeyCtrl) toggleSelected(item.path);
        else if (io.KeyShift) selectRangeTo(item.path);
        else if (!isSelected(item.path) || st.selection.size() == 1) selectOnly(item.path);
        else st.cursor = item.path; // a press on a multi-selection keeps it (for dragging)
        if (st.renaming != item.path) st.renaming.clear();
    }
    // A plain click on one of several selected items selects just it, on release.
    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !io.KeyCtrl && !io.KeyShift &&
        !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left) && st.selection.size() > 1 && isSelected(item.path) &&
        !ImGui::GetDragDropPayload())
        selectOnly(item.path);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !io.KeyCtrl && !io.KeyShift)
        events.open = &item;

    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
        const float s = uiScale();
        if (item.mesh) {
            ImGui::SetDragDropPayload(kMeshPayload, item.name.c_str(), item.name.size() + 1);
        } else {
            const std::string rel = ed.assetRelative(item.path);
            ImGui::SetDragDropPayload(kAssetPayload, rel.c_str(), rel.size() + 1);
        }
        const KindInfo& info = kindInfo(item.kind);
        if (Texture* tex = thumbnailOf(ed, item)) {
            ImGui::Image(textureRef(tex), fittedSize(tex, 48.0f * s));
            ImGui::SameLine();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, info.color);
            ImGui::TextUnformatted(info.icon);
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        const size_t count = !item.mesh && isSelected(item.path) ? selectedFiles().size() : 1;
        if (count > 1) ImGui::Text("%s\n+ %zu more", item.label.c_str(), count - 1);
        else ImGui::TextUnformatted(item.label.c_str());
        ImGui::EndDragDropSource();
    }
    // Files dropped on a folder move into it.
    if (item.kind == AssetKind::Folder && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload)) {
            const std::string dropped = ed.assetAbsolute(static_cast<const char*>(p->Data));
            moveFiles(ed, selectedFiles(dropped), item.path);
        }
        Entity dropped = kNullEntity;
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kEntityPayload)) {
            u32 id = 0;
            std::memcpy(&id, p->Data, sizeof(id));
            dropped = static_cast<Entity>(id);
            if (ed.world().valid(dropped)) {
                const std::string rel = ed.createPrefab(dropped, item.path + "/");
                if (!rel.empty()) invalidateListings();
            }
        }
        ImGui::EndDragDropTarget();
    }
}

void itemContextMenu(Editor& ed, const Item& item, ItemEvents& events) {
    BrowserState& st = state();
    if (!ImGui::BeginPopupContextItem("item_ctx")) return;
    if (ImGui::IsWindowAppearing() && !isSelected(item.path)) selectOnly(item.path);
    const bool icons = theme::fonts().icons;
    auto entry = [&](const char* icon, const char* label, const char* shortcut = nullptr, bool enabled = true) {
        return ImGui::MenuItemEx(label, icons ? icon : nullptr, shortcut, false, enabled);
    };
    const std::vector<std::string> files = selectedFiles(item.path);
    const bool many = files.size() > 1;
    if (many) {
        ImGui::TextDisabled("%zu items", files.size());
        ImGui::Separator();
    }
    if (item.mesh) {
        if (entry(ICON_FA_PLUS, "Create Entity")) events.open = &item;
        ImGui::EndPopup();
        return;
    }
    const bool editing = !ed.playing();
    switch (item.kind) {
    case AssetKind::Folder:
        if (entry(ICON_FA_FOLDER_OPEN, "Open", "Enter", !many)) events.open = &item;
        break;
    case AssetKind::Scene:
        if (entry(ICON_FA_FOLDER_OPEN, "Open Scene", "Enter", !many)) events.open = &item;
        break;
    case AssetKind::Prefab:
    case AssetKind::Model:
        if (entry(ICON_FA_PLUS, "Place in Scene", "Enter", !many && editing)) events.open = &item;
        break;
    case AssetKind::Sound:
        if (entry(ICON_FA_PLAY, "Play", "Enter", !many)) events.open = &item;
        break;
    case AssetKind::Script:
        if (entry(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE, "Open in Script Editor", "Enter", !many)) events.open = &item;
        if (entry(ICON_FA_CIRCLE_CHECK, "Check for Errors", nullptr, !many)) {
            std::string error;
            if (checkScript(ed, ed.assetRelative(item.path), &error)) ed.notify("No errors in " + item.name, NotifyKind::Success);
            else ed.notify(error, NotifyKind::Error);
        }
        break;
    case AssetKind::Material:
        if (entry(ICON_FA_PALETTE, "Apply to Selection", "Enter", !many && editing)) events.open = &item;
        break;
    case AssetKind::UiDocument:
        if (entry(ICON_FA_OBJECT_GROUP, "Open in UI Editor", "Enter", !many)) events.open = &item;
        break;
    case AssetKind::Data:
        if (isTimelineFile(item.name) && entry(ICON_FA_FILM, "Open in Timeline", "Enter", !many)) events.open = &item;
        break;
    default: break;
    }
    if (recursiveView(st) || item.kind == AssetKind::Folder) {
        if (entry(ICON_FA_FOLDER_TREE, "Show in Folder Tree", nullptr, !many)) ed.revealAsset(item.path);
    }
    ImGui::Separator();
    if (entry(ICON_FA_PEN, "Rename", "F2", !many)) startRename(item.path);
    if (entry(ICON_FA_CLONE, "Duplicate")) duplicateFiles(ed, files); // (Ctrl+D duplicates entities, everywhere)
    if (entry(ICON_FA_TRASH_CAN, "Delete", "Del")) {
        st.askDelete = files;
        st.openDeletePopup = true;
    }
    ImGui::Separator();
    if (entry(ICON_FA_COPY, "Copy Path", nullptr, !many)) ImGui::SetClipboardText(ed.assetRelative(item.path).c_str());
    if (entry(ICON_FA_COPY, "Copy Absolute Path", nullptr, !many)) ImGui::SetClipboardText(item.path.c_str());
    if (entry(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE, "Show in File Manager"))
        showInFileManager(item.kind == AssetKind::Folder ? item.path : parentOf(item.path));
    ImGui::EndPopup();
}

void createMenuItems(Editor& ed) {
    const bool icons = theme::fonts().icons;
    if (ImGui::MenuItemEx("New Folder", icons ? ICON_FA_FOLDER_PLUS : nullptr)) newFolder();
    if (ImGui::MenuItemEx("New Scene", icons ? ICON_FA_MOUNTAIN_SUN : nullptr)) newScene(ed);
    if (ImGui::MenuItemEx("New Script", icons ? ICON_FA_CODE : nullptr)) newScriptFile(ed);
    if (ImGui::MenuItemEx("New Material", icons ? ICON_FA_PALETTE : nullptr)) newMaterialFile(ed);
    if (ImGui::MenuItemEx("New UI", icons ? ICON_FA_OBJECT_GROUP : nullptr)) newUiFile(ed);
    if (ImGui::MenuItemEx("New Timeline", icons ? ICON_FA_FILM : nullptr)) newTimelineFile(ed);
    const Entity selected = ed.isSelectedValid() ? ed.selected() : kNullEntity;
    const std::string label = selected != kNullEntity ? "Prefab from '" + ed.entityLabel(selected) + "'" : std::string("Prefab from Selection");
    if (ImGui::MenuItemEx(label.c_str(), icons ? ICON_FA_CUBES : nullptr, nullptr, false, selected != kNullEntity && !ed.playing())) {
        const std::string rel = ed.createPrefab(selected, writableFolder(state()) + "/");
        if (!rel.empty()) ed.revealAsset(rel);
    }
}

// The rename box, placed by the caller. Returns true while it is shown.
void renameField(Editor& ed, const Item& item, float width) {
    BrowserState& st = state();
    if (st.renameFocus) {
        ImGui::SetKeyboardFocusHere();
        st.renameFocus = false;
    }
    ImGui::SetNextItemWidth(width);
    const bool enter = ImGui::InputText("##rename", &st.renameBuffer, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        st.renaming.clear();
    } else if (enter || ImGui::IsItemDeactivated()) {
        const std::string path = item.path, name = st.renameBuffer;
        st.renaming.clear();
        renameFile(ed, path, name);
    }
}

// --- Grid ----------------------------------------------------------------------------------

void drawTile(Editor& ed, const Item& item, ImVec2 pos, float thumb, float tileW, float tileH, ItemEvents& events) {
    BrowserState& st = state();
    const theme::Palette& pal = theme::palette();
    const float s = uiScale();
    const bool selected = isSelected(item.path);
    const KindInfo& info = kindInfo(item.kind);

    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(item.path.c_str());
    const bool clicked = ImGui::InvisibleButton("##tile", ImVec2(tileW, tileH), ImGuiButtonFlags_PressedOnClick);
    const bool hovered = ImGui::IsItemHovered();
    itemBehaviour(ed, item, clicked, events);
    itemContextMenu(ed, item, events);
    if (hovered && !ImGui::GetDragDropPayload() && st.renaming.empty()) itemTooltip(ed, item);
    if (st.scrollTo == item.path) {
        ImGui::SetScrollHereY(0.5f);
        st.scrollTo.clear();
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + tileW, pos.y + tileH);
    const float round = 5.0f * s;
    if (selected) {
        dl->AddRectFilled(pos, max, theme::u32(pal.accent, 0.28f), round);
        dl->AddRect(pos, max, theme::u32(pal.accent, 0.9f), round, 0, 1.0f);
    } else if (hovered) {
        dl->AddRectFilled(pos, max, ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.35f), round);
    }

    // Thumbnail box
    const float pad = std::round((tileW - thumb) * 0.5f);
    const ImVec2 tmin(pos.x + pad, pos.y + pad), tmax(tmin.x + thumb, tmin.y + thumb);
    Texture* tex = thumbnailOf(ed, item);
    if (item.kind == AssetKind::Folder) {
        centeredIcon(dl, tmin, tmax, hovered ? ICON_FA_FOLDER_OPEN : ICON_FA_FOLDER, thumb * 0.62f, theme::u32(info.color));
    } else {
        dl->AddRectFilled(tmin, tmax, theme::u32(theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_FrameBg), pal.text, 0.07f)), 4.0f * s);
        if (tex) {
            fitImage(dl, tex, tmin, tmax, 4.0f * s);
        } else {
            const bool pending = !item.mesh && ed.thumbnails().pending(item.path);
            centeredIcon(dl, tmin, tmax, info.icon, thumb * 0.42f, theme::u32(info.color, pending ? 0.35f : 0.9f));
        }
        // A line in the type's colour under the picture.
        dl->AddRectFilled(ImVec2(tmin.x, tmax.y - std::round(2.0f * s)), tmax, theme::u32(info.color, 0.95f), 4.0f * s,
                          ImDrawFlags_RoundCornersBottom);
        // Prefabs get their icon on the picture: it is what tells them from models at a glance.
        if (tex && thumb >= 56.0f * s && item.kind == AssetKind::Prefab) {
            const float b = std::round(18.0f * s);
            const ImVec2 bmin(tmin.x + 3.0f * s, tmax.y - b - 5.0f * s), bmax(bmin.x + b, bmin.y + b);
            dl->AddRectFilled(bmin, bmax, IM_COL32(16, 18, 22, 200), 4.0f * s);
            centeredIcon(dl, bmin, bmax, info.icon, b * 0.62f, theme::u32(info.color));
        }
    }

    // Sounds: a play / stop button on the picture while hovered or playing (a click on it
    // previews the sound instead of only selecting the tile).
    if (item.kind == AssetKind::Sound && !item.mesh) {
        const bool playingThis = soundPreviewPlaying(ed, item.path);
        if (hovered || playingThis) {
            const float r = std::round(std::max(10.0f * s, thumb * 0.16f));
            const ImVec2 c(std::round(tmin.x + r + 5.0f * s), std::round(tmax.y - r - 7.0f * s));
            const ImVec2 m = ImGui::GetMousePos();
            const bool overButton = hovered && (m.x - c.x) * (m.x - c.x) + (m.y - c.y) * (m.y - c.y) <= (r + 2.0f) * (r + 2.0f);
            dl->AddCircleFilled(c, r, overButton ? theme::u32(info.color) : IM_COL32(16, 18, 22, 215), 24);
            dl->AddCircle(c, r, theme::u32(info.color, 0.95f), 24, 1.5f * s);
            const char* glyph = playingThis ? ICON_FA_STOP : ICON_FA_PLAY;
            ImFont* font = ImGui::GetFont();
            const float fs = r * 0.95f;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, glyph);
            dl->AddText(font, fs, ImVec2(c.x - ts.x * 0.5f + (playingThis ? 0.0f : 1.0f * s), c.y - ts.y * 0.5f),
                        overButton ? IM_COL32(16, 18, 22, 255) : theme::u32(info.color), glyph);
            if (playingThis) {
                // Progress around the button.
                SoundRef snd = editorSound(ed, item.path);
                const float dur = snd ? snd->durationSeconds() : 0.0f;
                if (dur > 0.0f) {
                    const float t = std::fmod(soundPreviewTime(ed), dur) / dur;
                    dl->PathArcTo(c, r + 3.0f * s, -IM_PI * 0.5f, -IM_PI * 0.5f + t * 2.0f * IM_PI, 24);
                    dl->PathStroke(theme::u32(info.color), 0, 2.0f * s);
                }
            }
            if (overButton && clicked && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift) {
                if (playingThis) stopSoundPreview(ed);
                else startSoundPreview(ed, item.path);
            }
        }
    }

    // Name: up to two centred lines, or the rename box.
    const float textTop = tmax.y + std::round(4.0f * s);
    const float textW = tileW - 6.0f * s;
    if (st.renaming == item.path) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 2.0f * s, textTop - 2.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f * s, 2.0f * s));
        renameField(ed, item, tileW - 4.0f * s);
        ImGui::PopStyleVar();
    } else {
        std::string l1, l2;
        wrapLabel(item.label, textW, l1, l2);
        const ImU32 col = theme::u32(pal.text, selected || hovered ? 1.0f : 0.9f);
        const float lineH = ImGui::GetTextLineHeight();
        const float w1 = ImGui::CalcTextSize(l1.c_str()).x;
        dl->AddText(ImVec2(std::round(pos.x + (tileW - w1) * 0.5f), textTop), col, l1.c_str());
        if (!l2.empty()) {
            const float w2 = ImGui::CalcTextSize(l2.c_str()).x;
            dl->AddText(ImVec2(std::round(pos.x + (tileW - w2) * 0.5f), textTop + lineH), col, l2.c_str());
        }
    }
    ImGui::PopID();
}

void drawGrid(Editor& ed, ItemEvents& events) {
    BrowserState& st = state();
    const float s = uiScale();
    const float thumb = std::round(ed.prefs().assetTileSize * s);
    const float tileW = thumb + std::round(14.0f * s);
    const float tileH = thumb + std::round(11.0f * s) + ImGui::GetTextLineHeight() * 2.0f;
    const float gap = std::round(6.0f * s);
    const float avail = ImGui::GetContentRegionAvail().x;
    st.columns = std::max(1, static_cast<int>((avail + gap) / (tileW + gap)));
    const int count = static_cast<int>(st.items.size());
    const int rows = (count + st.columns - 1) / st.columns;
    const ImVec2 origin = ImGui::GetCursorScreenPos();

    // Only the rows on screen are drawn; the one to scroll to is included.
    ImGuiListClipper clipper;
    clipper.Begin(rows, tileH + gap);
    if (!st.scrollTo.empty())
        if (const int i = indexOf(st.scrollTo); i >= 0) clipper.IncludeItemByIndex(i / st.columns);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            for (int col = 0; col < st.columns; ++col) {
                const int i = row * st.columns + col;
                if (i >= count) break;
                const ImVec2 pos(origin.x + static_cast<float>(col) * (tileW + gap), origin.y + static_cast<float>(row) * (tileH + gap));
                drawTile(ed, st.items[static_cast<size_t>(i)], pos, thumb, tileW, tileH, events);
            }
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(rows) * (tileH + gap)));
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
}

// --- List ----------------------------------------------------------------------------------

void drawList(Editor& ed, ItemEvents& events) {
    BrowserState& st = state();
    const theme::Palette& pal = theme::palette();
    const float s = uiScale();
    st.columns = 1;
    const bool showFolder = recursiveView(st) && st.current != kMeshesFolder;
    const ImGuiTableFlags flags = ImGuiTableFlags_Sortable | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;
    if (!ImGui::BeginTable("asset_list", showFolder ? 5 : 4, flags)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 0.0f, 0);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 80.0f * s, 1);
    ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending, 76.0f * s, 3);
    ImGui::TableSetupColumn("Modified", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending, 128.0f * s, 2);
    if (showFolder) ImGui::TableSetupColumn("Folder", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoSort, 0.0f, 4);
    ImGui::TableHeadersRow();
    // Clicking a header changes the same sort order the toolbar shows.
    if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs(); specs && specs->SpecsDirty) {
        if (specs->SpecsCount > 0) {
            const ImGuiTableColumnSortSpecs& spec = specs->Specs[0];
            st.sort = static_cast<Sort>(spec.ColumnUserID);
            const bool naturalDescending = st.sort == Sort::Date || st.sort == Sort::Size;
            st.descending = (spec.SortDirection == ImGuiSortDirection_Descending) != naturalDescending;
        }
        specs->SpecsDirty = false;
    }

    const float rowH = ImGui::GetFrameHeight();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(st.items.size()), rowH);
    if (!st.scrollTo.empty())
        if (const int i = indexOf(st.scrollTo); i >= 0) clipper.IncludeItemByIndex(i);
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const Item& item = st.items[static_cast<size_t>(i)];
            const KindInfo& info = kindInfo(item.kind);
            ImGui::PushID(item.path.c_str());
            ImGui::TableNextRow(ImGuiTableRowFlags_None, rowH);
            ImGui::TableSetColumnIndex(0);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const bool renaming = st.renaming == item.path;
            const bool clicked = ImGui::Selectable("##row", isSelected(item.path),
                                                   ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
                                                   ImVec2(0, rowH));
            const bool hovered = ImGui::IsItemHovered();
            itemBehaviour(ed, item, clicked, events);
            itemContextMenu(ed, item, events);
            if (hovered && !ImGui::GetDragDropPayload() && st.renaming.empty()) itemTooltip(ed, item);
            if (st.scrollTo == item.path) {
                ImGui::SetScrollHereY(0.5f);
                st.scrollTo.clear();
            }
            // Small thumbnail or icon, then the name.
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float ic = rowH - 4.0f * s;
            const ImVec2 imin(p.x + 2.0f * s, p.y + 2.0f * s), imax(imin.x + ic, imin.y + ic);
            if (Texture* tex = thumbnailOf(ed, item)) fitImage(dl, tex, imin, imax, 2.0f * s);
            else centeredIcon(dl, imin, imax, info.icon, ImGui::GetFontSize(), theme::u32(info.color));
            const float textX = imax.x + 6.0f * s;
            if (renaming) {
                ImGui::SameLine();
                ImGui::SetCursorScreenPos(ImVec2(textX, p.y));
                renameField(ed, item, std::max(120.0f * s, ImGui::GetContentRegionAvail().x));
            } else {
                dl->AddText(ImVec2(textX, p.y + (rowH - ImGui::GetFontSize()) * 0.5f), theme::u32(pal.text), item.name.c_str());
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", item.mesh ? "Mesh" : info.label);
            ImGui::TableSetColumnIndex(2);
            ImGui::AlignTextToFramePadding();
            if (!item.mesh && item.kind != AssetKind::Folder) ImGui::TextDisabled("%s", sizeText(item.size).c_str());
            ImGui::TableSetColumnIndex(3);
            ImGui::AlignTextToFramePadding();
            if (!item.mesh) ImGui::TextDisabled("%s", timeText(item.time).c_str());
            if (showFolder) {
                ImGui::TableSetColumnIndex(4);
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", item.folder.c_str());
            }
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

// --- Folder tree ---------------------------------------------------------------------------

void folderNode(Editor& ed, const std::string& dir, const std::string& label, bool isRoot) {
    BrowserState& st = state();
    const bool icons = theme::fonts().icons;
    // Copy: a drop or a context menu action below can drop the listing.
    std::vector<Item> subdirs;
    for (const Item& d : listDir(dir))
        if (d.kind == AssetKind::Folder) subdirs.push_back(d);
    std::sort(subdirs.begin(), subdirs.end(), [](const Item& a, const Item& b) { return a.lowered < b.lowered; });

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
    if (subdirs.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
    if (isRoot) flags |= ImGuiTreeNodeFlags_DefaultOpen;
    const bool current = st.current == dir;
    if (current) flags |= ImGuiTreeNodeFlags_Selected;
    if (!st.openTreeTo.empty() && isInside(st.openTreeTo, dir)) ImGui::SetNextItemOpen(true);

    ImGui::PushID(dir.c_str());
    const bool open = ImGui::TreeNodeEx("##folder", flags, "%s", "");
    const bool clicked = ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen();
    // Icon and label drawn over the node, so the icon can have the folder colour.
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
        float x = rmin.x + ImGui::GetTreeNodeToLabelSpacing();
        const float y = rmin.y + (rmax.y - rmin.y - ImGui::GetFontSize()) * 0.5f;
        if (icons) {
            dl->AddText(ImVec2(x, y), theme::u32(kindInfo(AssetKind::Folder).color), open && !subdirs.empty() ? ICON_FA_FOLDER_OPEN : ICON_FA_FOLDER);
            x += ImGui::GetFontSize() * 1.45f;
        }
        dl->AddText(ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
    }
    if (clicked) st.navigate = dir;
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload)) {
            const std::string dropped = ed.assetAbsolute(static_cast<const char*>(p->Data));
            moveFiles(ed, selectedFiles(dropped), dir);
        }
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kEntityPayload)) {
            u32 id = 0;
            std::memcpy(&id, p->Data, sizeof(id));
            if (ed.world().valid(static_cast<Entity>(id)) && !ed.createPrefab(static_cast<Entity>(id), dir + "/").empty())
                invalidateListings();
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("folder_ctx")) {
        if (ImGui::MenuItemEx("New Folder", icons ? ICON_FA_FOLDER_PLUS : nullptr)) {
            goTo(dir);
            newFolder();
        }
        if (!isRoot) {
            if (ImGui::MenuItemEx("Rename", icons ? ICON_FA_PEN : nullptr)) {
                goTo(parentOf(dir));
                selectOnly(dir);
                st.scrollTo = dir;
                startRename(dir);
            }
            if (ImGui::MenuItemEx("Delete", icons ? ICON_FA_TRASH_CAN : nullptr)) {
                st.askDelete = {dir};
                st.openDeletePopup = true;
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItemEx("Copy Path", icons ? ICON_FA_COPY : nullptr)) ImGui::SetClipboardText(dir.c_str());
        if (ImGui::MenuItemEx("Show in File Manager", icons ? ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE : nullptr)) showInFileManager(dir);
        ImGui::EndPopup();
    }
    if (open) {
        for (const Item& d : subdirs) folderNode(ed, d.path, d.name, false);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void folderTree(Editor& ed) {
    BrowserState& st = state();
    const bool icons = theme::fonts().icons;
    const float s = uiScale();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 1.0f * s));
    std::string rootName = fileNameOf(st.root);
    if (rootName.empty()) rootName = st.root;
    folderNode(ed, st.root, rootName, true);
    st.openTreeTo.clear();

    // The renderer's mesh library, as a folder of its own.
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_FramePadding;
    if (st.current == kMeshesFolder) flags |= ImGuiTreeNodeFlags_Selected;
    ImGui::TreeNodeEx("##meshes", flags, "%s", "");
    if (ImGui::IsItemClicked()) st.navigate = kMeshesFolder;
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
        float x = rmin.x + ImGui::GetTreeNodeToLabelSpacing();
        const float y = rmin.y + (rmax.y - rmin.y - ImGui::GetFontSize()) * 0.5f;
        if (icons) {
            dl->AddText(ImVec2(x, y), theme::u32(kindInfo(AssetKind::Model).color), ICON_FA_SHAPES);
            x += ImGui::GetFontSize() * 1.45f;
        }
        dl->AddText(ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text), "Built-in Meshes");
    }
    ImGui::PopStyleVar();
}

// --- Toolbar -------------------------------------------------------------------------------

bool iconButton(const char* icon, const char* fallback, const char* tooltip, bool enabled = true, bool on = false) {
    const theme::Palette& pal = theme::palette();
    ImGui::BeginDisabled(!enabled);
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, pal.buttonOn);
    else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    const bool clicked = ImGui::Button(theme::fonts().icons ? icon : fallback);
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    if (tooltip) ImGui::SetItemTooltip("%s", tooltip);
    return clicked;
}

void breadcrumbs(float maxX) {
    BrowserState& st = state();
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = uiScale();
    struct Crumb {
        std::string label, path;
    };
    std::vector<Crumb> crumbs;
    std::string rootName = fileNameOf(st.root);
    if (rootName.empty()) rootName = st.root;
    crumbs.push_back({rootName, st.root});
    if (st.current == kMeshesFolder) {
        crumbs.push_back({"Built-in Meshes", kMeshesFolder});
    } else if (st.current.size() > st.root.size()) {
        std::string walk = st.root;
        for (const fs::path& part : fs::path(st.current.substr(st.root.size() + 1))) {
            walk += "/" + part.string();
            crumbs.push_back({part.string(), walk});
        }
    }
    // When the path doesn't fit, the leading folders collapse into "...".
    const float sep = 14.0f * s;
    auto widthFrom = [&](size_t first) {
        float w = 0.0f;
        for (size_t i = first; i < crumbs.size(); ++i)
            w += ImGui::CalcTextSize(crumbs[i].label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f + (i > first ? sep : 0.0f);
        return w;
    };
    size_t first = 0;
    const float room = maxX - ImGui::GetCursorScreenPos().x;
    while (first + 1 < crumbs.size() && widthFrom(first) + (first > 0 ? sep + 20.0f * s : 0.0f) > room) ++first;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * s, ImGui::GetStyle().ItemSpacing.y));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    auto chevron = [&] {
        ImGui::SameLine();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float size = ImGui::GetFontSize() * 0.62f, w = std::round(10.0f * s);
        const char* glyph = icons ? ICON_FA_CHEVRON_RIGHT : ">";
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, glyph);
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size,
                                            ImVec2(std::round(p.x + (w - ts.x) * 0.5f), std::round(p.y + (ImGui::GetFrameHeight() - ts.y) * 0.5f)),
                                            theme::u32(pal.textFaint), glyph);
        ImGui::Dummy(ImVec2(w, ImGui::GetFrameHeight()));
        ImGui::SameLine();
    };
    if (first > 0) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("...");
        ImGui::SetItemTooltip("%s", crumbs[first - 1].path.c_str());
        chevron();
    }
    for (size_t i = first; i < crumbs.size(); ++i) {
        if (i > first) chevron();
        const bool last = i + 1 == crumbs.size();
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_Text, last ? pal.text : pal.textDim);
        if (ImGui::Button(crumbs[i].label.c_str())) st.navigate = crumbs[i].path;
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void toolbar(Editor& ed) {
    BrowserState& st = state();
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = uiScale();
    EditorPrefs& prefs = ed.prefs();
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

    // Row 1: history, path, search, view.
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * s, ImGui::GetStyle().ItemSpacing.y));
    if (iconButton(ICON_FA_ARROW_LEFT, "<", "Back  (Alt+Left)", !st.back.empty())) goBack();
    ImGui::SameLine();
    if (iconButton(ICON_FA_ARROW_RIGHT, ">", "Forward  (Alt+Right)", !st.forward.empty())) goForward();
    ImGui::SameLine();
    if (iconButton(ICON_FA_ARROW_UP, "^", "Up one folder  (Backspace)", st.current != st.root)) goUp();
    ImGui::PopStyleVar();
    ImGui::SameLine(0.0f, 8.0f * s);

    const float sliderW = prefs.assetListView ? 0.0f : std::round(84.0f * s);
    const float viewW = ImGui::GetFrameHeight() * 2.0f + 2.0f * s;
    const float searchW = std::clamp((right - ImGui::GetCursorScreenPos().x) * 0.32f, 110.0f * s, 260.0f * s);
    const float rightBlock = searchW + viewW + sliderW + 22.0f * s;
    breadcrumbs(right - rightBlock - 8.0f * s);

    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(std::max(ImGui::GetCursorScreenPos().x, right - rightBlock), ImGui::GetCursorScreenPos().y));
    {
        // Search box with a magnifier inside and a clear button.
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float iconPad = icons ? ImGui::GetFontSize() + 8.0f * s : 0.0f;
        if (st.focusSearch) {
            ImGui::SetKeyboardFocusHere();
            st.focusSearch = false;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x + iconPad, ImGui::GetStyle().FramePadding.y));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f * s);
        ImGui::SetNextItemWidth(searchW);
        ImGui::InputTextWithHint("##asset_search", "Search", &st.search);
        ImGui::PopStyleVar(2);
        ImGui::SetItemTooltip("Searches this folder and everything below it  (Ctrl+F)");
        if (icons)
            ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + 9.0f * s, p.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) * 0.5f),
                                                theme::u32(pal.textDim), ICON_FA_MAGNIFYING_GLASS);
        if (!st.search.empty()) {
            const float b = ImGui::GetFrameHeight();
            ImGui::SameLine();
            ImGui::SetCursorScreenPos(ImVec2(p.x + searchW - b, p.y));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f * s);
            if (ImGui::Button(icons ? ICON_FA_XMARK "##clear_search" : "x##clear_search", ImVec2(b, b))) st.search.clear();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::SetCursorScreenPos(ImVec2(p.x + searchW, p.y));
            ImGui::Dummy(ImVec2(0, 0));
        }
    }
    ImGui::SameLine(0.0f, 8.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * s, ImGui::GetStyle().ItemSpacing.y));
    bool prefsChanged = false;
    if (iconButton(ICON_FA_TABLE_CELLS_LARGE, "Grid", "Tiles", true, !prefs.assetListView) && prefs.assetListView) {
        prefs.assetListView = false;
        prefsChanged = true;
    }
    ImGui::SameLine();
    if (iconButton(ICON_FA_LIST, "List", "Details list", true, prefs.assetListView) && !prefs.assetListView) {
        prefs.assetListView = true;
        prefsChanged = true;
    }
    ImGui::PopStyleVar();
    if (!prefs.assetListView) {
        ImGui::SameLine(0.0f, 8.0f * s);
        // A thin track with a round handle, like a zoom slider.
        const ImVec2 sp = ImGui::GetCursorScreenPos();
        const float fh = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(sliderW);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0, 0, 0, 0));
        ImGui::SliderFloat("##tile_size", &prefs.assetTileSize, 40.0f, 200.0f, "", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopStyleColor(5);
        {
            const bool active = ImGui::IsItemActive() || ImGui::IsItemHovered();
            const float t = (prefs.assetTileSize - 40.0f) / 160.0f, r = std::round(5.0f * s);
            const float x0 = sp.x + r, x1 = sp.x + sliderW - r, y = std::round(sp.y + fh * 0.5f);
            const float x = x0 + (x1 - x0) * t;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), ImGui::GetColorU32(ImGuiCol_FrameBgHovered), 3.0f * s);
            dl->AddLine(ImVec2(x0, y), ImVec2(x, y), theme::u32(pal.accent, 0.9f), 3.0f * s);
            dl->AddCircleFilled(ImVec2(x, y), r, theme::u32(active ? pal.text : pal.textDim));
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) prefsChanged = true;
        ImGui::SetItemTooltip("Thumbnail size  (Ctrl+wheel)");
    }
    if (prefsChanged) ed.savePrefs();

    // Row 2: create, type filter, sort.
    if (ImGui::Button(icons ? ICON_FA_PLUS "  New" : "+ New")) ImGui::OpenPopup("asset_create");
    ImGui::SetItemTooltip("Create a folder, a scene or a prefab here");
    if (ImGui::BeginPopup("asset_create")) {
        createMenuItems(ed);
        ImGui::EndPopup();
    }
    ImGui::SameLine(0.0f, 10.0f * s);

    // Chips: one type at a time; a chip lists that type in every folder below this one.
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * s, ImGui::GetStyle().ItemSpacing.y));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * s, ImGui::GetStyle().FramePadding.y));
    auto chip = [&](const char* label, const char* icon, const ImVec4& color, int value) {
        const bool on = st.kindFilter == value;
        ImGui::PushStyleColor(ImGuiCol_Button, on ? theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_FrameBg), color, 0.38f)
                                                  : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
        ImGui::PushStyleColor(ImGuiCol_Text, on ? pal.text : pal.textDim);
        const std::string text = icon && icons && value >= 0 ? std::string(icon) + " " + label : std::string(label);
        if (ImGui::Button(text.c_str())) st.kindFilter = on ? -1 : value;
        ImGui::PopStyleColor(2);
        if (on && value >= 0) {
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect(a, b, theme::u32(color, 0.85f), 12.0f * s);
        }
        ImGui::SameLine();
    };
    chip("All", nullptr, pal.accent, -1);
    for (AssetKind kind : {AssetKind::Model, AssetKind::Texture, AssetKind::Material, AssetKind::Scene, AssetKind::Prefab,
                           AssetKind::UiDocument, AssetKind::Script, AssetKind::Sound, AssetKind::Data}) {
        const KindInfo& info = kindInfo(kind);
        // Stop adding chips when they would run into the sort control.
        if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(info.plural).x + 60.0f * s > right - 150.0f * s) break;
        chip(info.plural, info.icon, info.color, static_cast<int>(kind));
    }
    ImGui::PopStyleVar(3);

    // Sort order, right-aligned.
    static const char* const kSortNames[] = {"Name", "Type", "Date", "Size"};
    const std::string sortLabel = std::string(kSortNames[static_cast<int>(st.sort)]);
    const float comboW = std::round(92.0f * s);
    const float dirW = ImGui::GetFrameHeight();
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(std::max(ImGui::GetCursorScreenPos().x, right - comboW - dirW - 2.0f * s), ImGui::GetCursorScreenPos().y));
    ImGui::SetNextItemWidth(comboW);
    if (ImGui::BeginCombo("##asset_sort", sortLabel.c_str())) {
        for (int i = 0; i < 4; ++i)
            if (ImGui::Selectable(kSortNames[i], static_cast<int>(st.sort) == i)) st.sort = static_cast<Sort>(i);
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Sort by");
    ImGui::SameLine(0.0f, 2.0f * s);
    if (iconButton(st.descending ? ICON_FA_ARROW_UP_WIDE_SHORT : ICON_FA_ARROW_DOWN_WIDE_SHORT, st.descending ? "v" : "^",
                   "Reverse the order"))
        st.descending = !st.descending;
}

// --- Keyboard ------------------------------------------------------------------------------

void keyboard(Editor& ed, ItemEvents& events) {
    BrowserState& st = state();
    ImGuiIO& io = ImGui::GetIO();
    const int count = static_cast<int>(st.items.size());
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) st.focusSearch = true;
    if (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) return goBack();
    if (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) return goForward();
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) return goUp();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
        st.selection.clear();
        for (const Item& item : st.items) st.selection.push_back(item.path);
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return clearSelection();

    // Arrows move the cursor; Shift extends from the anchor.
    int move = 0;
    bool jump = false;
    const int page = st.columns * 3;
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) move = ed.prefs().assetListView ? 0 : 1;
    else if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) move = ed.prefs().assetListView ? 0 : -1;
    else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) move = st.columns;
    else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) move = -st.columns;
    else if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) move = page;
    else if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) move = -page;
    else if (ImGui::IsKeyPressed(ImGuiKey_Home)) jump = true, move = -count;
    else if (ImGui::IsKeyPressed(ImGuiKey_End)) jump = true, move = count;
    if ((move != 0 || jump) && count > 0) {
        int i = indexOf(st.cursor);
        if (i < 0) {
            i = move > 0 ? 0 : count - 1;
        } else {
            int to = i + move;
            // Up / down past the ends stays in the column on the last row.
            if (!jump && (to < 0 || to >= count) && std::abs(move) > 1) to = i;
            i = std::clamp(to, 0, count - 1);
        }
        const std::string path = st.items[static_cast<size_t>(i)].path;
        if (io.KeyShift) selectRangeTo(path);
        else selectOnly(path);
        st.scrollTo = path;
        return;
    }

    const int cursor = indexOf(st.cursor);
    const Item* item = cursor >= 0 && isSelected(st.cursor) ? &st.items[static_cast<size_t>(cursor)] : nullptr;
    if (!item) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) events.open = item;
    if (item->mesh) return;
    if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) startRename(item->path);
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
        st.askDelete = selectedFiles();
        st.openDeletePopup = !st.askDelete.empty();
    }
}

void deletePopup(Editor& ed) {
    BrowserState& st = state();
    const float s = uiScale();
    if (st.openDeletePopup) {
        st.openDeletePopup = false;
        ImGui::OpenPopup("Delete###asset_delete");
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.4f), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Delete###asset_delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    if (st.askDelete.size() == 1) ImGui::Text("Delete \"%s\"?", fileNameOf(st.askDelete.front()).c_str());
    else ImGui::Text("Delete %zu items?", st.askDelete.size());
    ImGui::TextDisabled("They are moved to the project's .trash folder,\nso they can be put back with a file manager.");
    // Prefabs that the open scene uses: their instances keep working, but can't be reverted.
    int used = 0;
    for (const std::string& path : st.askDelete) {
        const std::string rel = ed.assetRelative(path);
        for (auto [e, link] : ed.world().view<PrefabInstance>().each()) {
            (void)e;
            if (link.source == rel || isInside(link.source, rel)) ++used;
        }
    }
    if (used > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::palette().warn);
        ImGui::Text("%d prefab instance%s in the open scene will lose %s file.", used, used == 1 ? "" : "s", used == 1 ? "its" : "their");
        ImGui::PopStyleColor();
    }
    ImGui::Dummy(ImVec2(0, 4.0f * s));
    const bool confirm = ImGui::Button("Move to Trash", ImVec2(130.0f * s, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel", ImVec2(90.0f * s, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (confirm) trashFiles(ed, st.askDelete);
    if (confirm || cancel) {
        st.askDelete.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void statusLine(Editor& ed) {
    BrowserState& st = state();
    const size_t n = st.selection.size();
    ImGui::AlignTextToFramePadding();
    if (n == 1) {
        const int i = indexOf(st.selection.front());
        if (i >= 0) {
            const Item& item = st.items[static_cast<size_t>(i)];
            const KindInfo& info = kindInfo(item.kind);
            ImGui::PushStyleColor(ImGuiCol_Text, info.color);
            ImGui::TextUnformatted(theme::fonts().icons ? info.icon : info.label);
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (item.mesh) {
                ImGui::TextDisabled("%s   Built-in mesh", item.name.c_str());
            } else if (item.kind == AssetKind::Folder) {
                ImGui::TextDisabled("%s/", ed.assetRelative(item.path).c_str());
            } else {
                ImGui::TextDisabled("%s   %s   %s   %s", ed.assetRelative(item.path).c_str(), info.label, sizeText(item.size).c_str(),
                                    timeText(item.time).c_str());
            }
            return;
        }
    }
    if (n > 1) ImGui::TextDisabled("%zu of %zu selected", n, st.items.size());
    else if (st.truncated) ImGui::TextDisabled("First %zu matches - narrow the search", st.items.size());
    else ImGui::TextDisabled("%zu item%s", st.items.size(), st.items.size() == 1 ? "" : "s");
    if (const size_t queued = ed.thumbnails().queued(); queued > 0) {
        ImGui::SameLine();
        ImGui::TextDisabled("   making %zu thumbnail%s...", queued, queued == 1 ? "" : "s");
    }
}

void initState(Editor& ed) {
    BrowserState& st = state();
    std::string root = fs::path(ed.projectDir()).lexically_normal().generic_string();
    while (root.size() > 1 && root.back() == '/') root.pop_back();
    if (root != st.root) {
        st = BrowserState{};
        st.root = root;
        st.current = root;
    }
    std::error_code ec;
    if (st.current != kMeshesFolder && (st.current.empty() || (st.current != st.root && !isInside(st.current, st.root)) ||
                                        !fs::is_directory(st.current, ec)))
        st.current = st.root;
}

} // namespace

void shutdownAssetBrowser() { state() = BrowserState{}; }

void Editor::revealAsset(const std::string& path) {
    initState(*this);
    BrowserState& st = state();
    const std::string full = resolvePath(path);
    std::error_code ec;
    if (!fs::exists(full, ec) || (full != st.root && !isInside(full, st.root))) return;
    st.search.clear();
    st.kindFilter = -1;
    goTo(parentOf(full));
    st.openTreeTo = full;
    invalidateListings();
    selectOnly(full);
    st.scrollTo = full;
    st.wantFocus = true;
    panels().assets = true;
}

void setAssetBrowserView(Editor& ed, const AssetBrowserView& view) {
    initState(ed);
    BrowserState& st = state();
    if (view.folder == "meshes") {
        goTo(kMeshesFolder);
    } else if (!view.folder.empty()) {
        std::error_code ec;
        const std::string full = ed.assetAbsolute(view.folder);
        if (fs::is_directory(full, ec)) goTo(full);
    }
    st.search = view.search;
    st.kindFilter = -1;
    for (int k = 1; k <= static_cast<int>(AssetKind::Other); ++k)
        if (!view.kind.empty() && lowerCopy(kindInfo(static_cast<AssetKind>(k)).plural) == lowerCopy(view.kind)) st.kindFilter = k;
    if (view.list >= 0) ed.prefs().assetListView = view.list != 0;
    if (view.tileSize > 0.0f) ed.prefs().assetTileSize = std::clamp(view.tileSize, 40.0f, 200.0f);
    if (!view.select.empty()) {
        const std::string full = ed.assetAbsolute(view.select);
        selectOnly(full);
        st.scrollTo = full;
    }
}

void drawAssets(Editor& ed) {
    if (!panels().assets) return;
    BrowserState& st = state();
    initState(ed);
    if (st.wantFocus) {
        st.wantFocus = false;
        ImGui::SetNextWindowFocus();
    }
    if (!ImGui::Begin(kAssetsWindow, &panels().assets, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();
        return;
    }
    const float s = uiScale();
    ImGuiIO& io = ImGui::GetIO();

    // Refresh: about once a second, and at once when the application gets the focus back
    // (the usual moment files have changed: an export from another program).
    const bool focus = (SDL_GetWindowFlags(ed.app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const double now = nowSeconds();
    if ((focus && !st.hadFocus) || now - st.lastPoll > 1.0 || ImGui::IsWindowAppearing()) {
        st.lastPoll = now;
        pollListings();
    }
    st.hadFocus = focus;

    toolbar(ed);
    rebuildItems(ed);
    const float statusH = ImGui::GetFrameHeightWithSpacing();
    ItemEvents events;

    // Left: folders.
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * s);
    ImGui::BeginChild("asset_folders", ImVec2(std::round(190.0f * s), -statusH), ImGuiChildFlags_ResizeX | ImGuiChildFlags_AlwaysUseWindowPadding);
    folderTree(ed);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::SameLine();

    // Right: the folder's contents.
    const bool list = ed.prefs().assetListView;
    ImGui::BeginChild("asset_content", ImVec2(0, -statusH), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoNav | (list ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse : 0));
    const ImVec2 contentMin = ImGui::GetWindowPos();
    const ImVec2 contentMax(contentMin.x + ImGui::GetWindowSize().x, contentMin.y + ImGui::GetWindowSize().y);
    const bool contentHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    const bool contentFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    if (st.items.empty()) {
        ImGui::Dummy(ImVec2(0, 10.0f * s));
        const char* text = !st.search.empty() || st.kindFilter >= 0 ? "Nothing matches" : "This folder is empty";
        const float w = ImGui::CalcTextSize(text).x;
        ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetContentRegionAvail().x - w) * 0.5f));
        ImGui::TextDisabled("%s", text);
        if (st.search.empty() && st.kindFilter < 0) {
            const char* hint = "Right-click to create a folder or a scene; drag an entity here to make a prefab";
            const float hw = ImGui::CalcTextSize(hint).x;
            ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetContentRegionAvail().x - hw) * 0.5f));
            ImGui::TextDisabled("%s", hint);
        }
    } else if (list) {
        drawList(ed, events);
    } else {
        drawGrid(ed, events);
    }

    // Ctrl + wheel changes the tile size.
    if (!list && contentHovered && io.KeyCtrl && io.MouseWheel != 0.0f) {
        ed.prefs().assetTileSize = std::clamp(ed.prefs().assetTileSize + io.MouseWheel * 8.0f, 40.0f, 200.0f);
    }
    // Empty space: click deselects, right-click opens the create menu.
    if (contentHovered && !ImGui::IsAnyItemHovered()) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            clearSelection();
            st.renaming.clear();
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) ImGui::OpenPopup("asset_empty_ctx");
    }
    if (ImGui::BeginPopup("asset_empty_ctx")) {
        createMenuItems(ed);
        ImGui::Separator();
        const bool icons = theme::fonts().icons;
        if (ImGui::MenuItemEx("Refresh", icons ? ICON_FA_ARROWS_ROTATE : nullptr)) {
            invalidateListings();
            ed.thumbnails().clear();
            st.sounds.clear();
        }
        if (ImGui::MenuItemEx("Copy Path", icons ? ICON_FA_COPY : nullptr)) ImGui::SetClipboardText(writableFolder(st).c_str());
        if (ImGui::MenuItemEx("Show in File Manager", icons ? ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE : nullptr))
            showInFileManager(writableFolder(st));
        ImGui::EndPopup();
    }
    if (contentFocused && !io.WantTextInput && st.renaming.empty() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
        keyboard(ed, events);
    ImGui::EndChild();

    // An entity dragged from the hierarchy onto the contents becomes a prefab in this folder.
    if (const ImGuiPayload* dragged = ImGui::GetDragDropPayload(); dragged && dragged->IsDataType(kEntityPayload) && !ed.playing()) {
        if (ImGui::BeginDragDropTargetCustom(ImRect(contentMin, contentMax), ImGui::GetID("asset_content_drop"))) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kEntityPayload)) {
                u32 id = 0;
                std::memcpy(&id, p->Data, sizeof(id));
                const Entity e = static_cast<Entity>(id);
                if (ed.world().valid(e)) {
                    const std::string rel = ed.createPrefab(e, writableFolder(st) + "/");
                    if (!rel.empty()) ed.revealAsset(rel);
                }
            }
            ImGui::EndDragDropTarget();
        }
        // Say what a drop will do.
        if (ImGui::IsMouseHoveringRect(contentMin, contentMax)) {
            const char* text = "Drop to create a prefab here";
            const ImVec2 ts = ImGui::CalcTextSize(text);
            ImDrawList* dl = ImGui::GetForegroundDrawList();
            const ImVec2 c((contentMin.x + contentMax.x) * 0.5f, contentMax.y - ts.y - 14.0f * s);
            dl->AddRectFilled(ImVec2(c.x - ts.x * 0.5f - 10.0f * s, c.y - 5.0f * s), ImVec2(c.x + ts.x * 0.5f + 10.0f * s, c.y + ts.y + 5.0f * s),
                              IM_COL32(20, 22, 27, 230), 6.0f * s);
            dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y), theme::u32(kindInfo(AssetKind::Prefab).color), text);
        }
    }

    statusLine(ed);
    deletePopup(ed);

    // What was asked for while drawing.
    if (events.open) {
        const Item item = *events.open; // a copy: opening can change the listing
        openItem(ed, item);
    }
    if (!st.navigate.empty()) {
        const std::string to = std::move(st.navigate);
        st.navigate.clear();
        goTo(to);
    }
    ImGui::End();
}

} // namespace sd::editor
