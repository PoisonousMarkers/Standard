#include "Prefs.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>

namespace sd::editor {

namespace {
using json = nlohmann::json;

template <typename T>
void read(const json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it == j.end()) return;
    try {
        out = it->get<T>();
    } catch (const json::exception&) {
        // keep the default
    }
}

void readColor(const json& j, const char* key, float (&out)[3]) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return;
    for (size_t i = 0; i < 3; ++i)
        if ((*it)[i].is_number()) out[i] = std::clamp((*it)[i].get<float>(), 0.0f, 1.0f);
}
// Three numbers, unclamped.
void readVec3(const json& j, const char* key, float (&out)[3]) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return;
    for (size_t i = 0; i < 3; ++i)
        if ((*it)[i].is_number()) out[i] = (*it)[i].get<float>();
}
} // namespace

void EditorPrefs::addRecent(const std::string& path) {
    if (path.empty()) return;
    recentScenes.erase(std::remove(recentScenes.begin(), recentScenes.end(), path), recentScenes.end());
    recentScenes.insert(recentScenes.begin(), path);
    if (recentScenes.size() > kMaxRecent) recentScenes.resize(kMaxRecent);
}

bool EditorPrefs::save(const std::string& path) const {
    json j;
    j["uiScale"] = uiScale;
    j["theme"] = theme == ThemeKind::Light ? "light" : "dark";
    j["accent"] = {accent[0], accent[1], accent[2]};
    j["playModeTint"] = playModeTint;
    j["playTint"] = {playTint[0], playTint[1], playTint[2]};
    j["autosaveMinutes"] = autosaveMinutes;
    j["flySpeed"] = flySpeed;
    j["assetTileSize"] = assetTileSize;
    j["assetListView"] = assetListView;
    j["consoleClearOnPlay"] = consoleClearOnPlay;
    j["consoleCollapse"] = consoleCollapse;
    j["physicsDebug"] = physicsDebug;
    j["mixerSaveToProject"] = mixerSaveToProject;
    j["externalEditor"] = externalEditor;
    j["recentScenes"] = recentScenes;
    j["openScenes"] = openScenes;
    j["activeScene"] = activeScene;
    j["layoutVersion"] = layoutVersion;
    json marks = json::object();
    for (const auto& [scene, list] : bookmarks) {
        json slots = json::array();
        for (size_t i = 0; i < list.size(); ++i) {
            const CameraBookmark& b = list[i];
            if (!b.set) continue;
            slots.push_back({{"slot", i + 1},
                             {"position", {b.position[0], b.position[1], b.position[2]}},
                             {"yaw", b.yaw},
                             {"pitch", b.pitch},
                             {"orthographic", b.orthographic},
                             {"orthoSize", b.orthoSize},
                             {"viewAxis", b.viewAxis}});
        }
        if (!slots.empty()) marks[scene] = std::move(slots);
    }
    j["cameraBookmarks"] = std::move(marks);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << j.dump(2) << '\n';
    return static_cast<bool>(f);
}

bool EditorPrefs::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    json j = json::parse(f, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    read(j, "uiScale", uiScale);
    uiScale = std::clamp(uiScale, 0.5f, 3.0f);
    std::string themeName;
    read(j, "theme", themeName);
    if (!themeName.empty()) theme = themeName == "light" ? ThemeKind::Light : ThemeKind::Dark;
    readColor(j, "accent", accent);
    read(j, "playModeTint", playModeTint);
    readColor(j, "playTint", playTint);
    read(j, "autosaveMinutes", autosaveMinutes);
    autosaveMinutes = std::clamp(autosaveMinutes, 0.0f, 120.0f);
    read(j, "flySpeed", flySpeed);
    flySpeed = std::clamp(flySpeed, 0.1f, 500.0f);
    read(j, "assetTileSize", assetTileSize);
    assetTileSize = std::clamp(assetTileSize, 40.0f, 200.0f);
    read(j, "assetListView", assetListView);
    read(j, "consoleClearOnPlay", consoleClearOnPlay);
    read(j, "consoleCollapse", consoleCollapse);
    read(j, "physicsDebug", physicsDebug);
    read(j, "mixerSaveToProject", mixerSaveToProject);
    read(j, "externalEditor", externalEditor);
    read(j, "recentScenes", recentScenes);
    if (recentScenes.size() > kMaxRecent) recentScenes.resize(kMaxRecent);
    read(j, "openScenes", openScenes);
    read(j, "activeScene", activeScene);
    read(j, "layoutVersion", layoutVersion);
    if (auto it = j.find("cameraBookmarks"); it != j.end() && it->is_object()) {
        bookmarks.clear();
        for (auto scene = it->begin(); scene != it->end(); ++scene) {
            if (!scene->is_array()) continue;
            CameraBookmarks list{};
            for (const json& m : *scene) {
                if (!m.is_object()) continue;
                int slot = 0;
                read(m, "slot", slot);
                if (slot < 1 || slot > static_cast<int>(list.size())) continue;
                CameraBookmark& b = list[static_cast<size_t>(slot - 1)];
                b.set = true;
                readVec3(m, "position", b.position);
                read(m, "yaw", b.yaw);
                read(m, "pitch", b.pitch);
                read(m, "orthographic", b.orthographic);
                read(m, "orthoSize", b.orthoSize);
                read(m, "viewAxis", b.viewAxis);
            }
            bookmarks[scene.key()] = list;
        }
    }
    return true;
}

} // namespace sd::editor
