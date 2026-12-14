// Navigation tooling: bake panel, background bake, navmesh preview and the test path tool
// (see NavigationTools.h).
#include "NavigationTools.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

constexpr float kBakeBudgetMs = 6.0f; // tiles built per frame while baking

struct NavToolsState {
    NavMeshSettings settings = [] {
        NavMeshSettings s;
        s.includeAllMeshes = true; // the editor bakes the level's meshes unless told otherwise
        return s;
    }();
    bool baking = false;
    std::chrono::steady_clock::time_point bakeStart{};
    u64 sceneSerial = ~0ull;      // scene the navmesh belongs to
    std::string scenePath;        // its file when last checked
    bool unsaved = false;         // baked, not written to the scene's .navmesh yet
    std::string savedFile;        // where it was last loaded from / saved to
    u64 version = 1;              // goes up when the navmesh changes
    // Preview
    u64 meshVersion = 0;
    MeshRef mesh;
    std::vector<vec3> triangles;  // navmesh surface (3 per triangle), for clicks
    std::vector<DebugLine> edges;
    // Test path
    bool has[2] = {false, false};
    vec3 point[2] = {vec3(0.0f), vec3(0.0f)};
    int nextPoint = 0;
    u64 pathVersion = 0;          // version + point changes the path was found for
    u64 pathKey = 0;
    std::vector<vec3> path;
    bool partial = false;
    std::string lastError;
};

NavToolsState& state() {
    static NavToolsState s;
    return s;
}

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

std::optional<float> rayTriangle(const Ray& ray, const vec3& a, const vec3& b, const vec3& c) {
    const vec3 e1 = b - a, e2 = c - a;
    const vec3 pv = glm::cross(ray.direction, e2);
    const float det = glm::dot(e1, pv);
    if (std::abs(det) < 1e-9f) return std::nullopt;
    const float inv = 1.0f / det;
    const vec3 tv = ray.origin - a;
    const float u = glm::dot(tv, pv) * inv;
    if (u < 0.0f || u > 1.0f) return std::nullopt;
    const vec3 qv = glm::cross(tv, e1);
    const float v = glm::dot(ray.direction, qv) * inv;
    if (v < 0.0f || u + v > 1.0f) return std::nullopt;
    const float t = glm::dot(e2, qv) * inv;
    if (t < 0.0f) return std::nullopt;
    return t;
}

// The CPU triangles and edges of the current navmesh (and the GPU mesh, when a renderer is given).
void refreshPreview(Editor& ed, Renderer* renderer) {
    NavToolsState& st = state();
    if (st.meshVersion == st.version && (st.mesh || !renderer || st.triangles.empty())) return;
    Navigation& nav = editorNavigation(ed);
    st.triangles.clear();
    st.edges.clear();
    nav.debugTriangles(st.triangles);
    std::vector<DebugLine> lines;
    nav.debugLines(lines);
    // Only the navmesh's own edges (blue); agents and obstacles aren't part of the bake preview.
    for (const DebugLine& l : lines)
        if (l.color.b > 0.9f && l.color.r < 0.3f) st.edges.push_back(l);
    st.mesh = nullptr;
    if (renderer && !st.triangles.empty()) {
        MeshData data;
        const vec3 lift(0.0f, 0.03f, 0.0f);
        for (size_t i = 0; i + 2 < st.triangles.size(); i += 3) {
            vec3 a = st.triangles[i], b = st.triangles[i + 1], c = st.triangles[i + 2];
            vec3 n = glm::cross(b - a, c - a);
            if (glm::length(n) < 1e-9f) continue;
            if (n.y < 0.0f) {
                std::swap(b, c);
                n = -n;
            }
            n = glm::normalize(n);
            const u32 base = static_cast<u32>(data.vertices.size());
            for (const vec3& p : {a, b, c}) data.vertices.push_back({p + lift, n, vec2(0.0f)});
            data.indices.insert(data.indices.end(), {base, base + 1, base + 2});
        }
        if (!data.indices.empty()) st.mesh = renderer->createMesh(data);
    }
    st.meshVersion = st.version;
}

void changed() {
    NavToolsState& st = state();
    ++st.version;
    st.pathKey = 0; // find the test path again
}

void saveIfPossible(Editor& ed) {
    NavToolsState& st = state();
    Navigation& nav = editorNavigation(ed);
    const std::string file = navMeshFile(ed);
    if (!st.unsaved || file.empty() || !nav.hasNavMesh()) return;
    if (nav.save(file)) {
        st.unsaved = false;
        st.savedFile = file;
        SD_INFO("Navigation: saved the navmesh to {}", file);
    }
}

std::string shortPath(Editor& ed, const std::string& path) {
    const std::string rel = ed.assetRelative(path);
    return rel.empty() ? fs::path(path).filename().string() : rel;
}

} // namespace

NavMeshSettings& navBakeSettings() { return state().settings; }

Navigation& editorNavigation(Editor& ed) { return ed.app().scene()->navigation(); }

std::string navMeshFile(Editor& ed) { return ed.scenePath().empty() ? std::string() : Navigation::pathForScene(ed.scenePath()); }

// --- Baking ------------------------------------------------------------------------------------

bool startNavBake(Editor& ed) {
    NavToolsState& st = state();
    if (ed.playing()) return false;
    Navigation& nav = editorNavigation(ed);
    // The scene only gets the renderer's meshes once it runs scripts: the bake needs their CPU copies.
    nav.setMeshLibrary(&ed.meshes());
    st.baking = false;
    if (!nav.beginBuild(st.settings)) {
        st.lastError = "Nothing to bake: add static bodies, NavMeshSource meshes, or turn on All Meshes";
        ed.notify(st.lastError, NotifyKind::Warning);
        changed();
        return false;
    }
    st.baking = true;
    st.lastError.clear();
    st.bakeStart = std::chrono::steady_clock::now();
    return true;
}

void cancelNavBake(Editor& ed) {
    NavToolsState& st = state();
    if (!st.baking) return;
    editorNavigation(ed).cancelBuild();
    st.baking = false;
    ed.notify("Navmesh bake cancelled", NotifyKind::Info);
}

bool navBaking(Editor& ed) { return state().baking && editorNavigation(ed).building(); }

float navBakeProgress(Editor& ed) { return navBaking(ed) ? editorNavigation(ed).buildProgress() : 0.0f; }

namespace {
void finishBake(Editor& ed) {
    NavToolsState& st = state();
    Navigation& nav = editorNavigation(ed);
    st.baking = false;
    changed();
    if (!nav.buildSucceeded()) {
        st.lastError = "No walkable area for these agent settings";
        ed.notify("Navmesh bake: " + st.lastError, NotifyKind::Warning);
        return;
    }
    st.unsaved = true;
    saveIfPossible(ed);
    char msg[160];
    std::snprintf(msg, sizeof(msg), "Navmesh baked: %zu polygons in %.0f ms%s", nav.polygonCount(), static_cast<double>(nav.lastBuildMs()),
                  st.unsaved ? " (saved with the scene once it has a file)" : "");
    ed.notify(msg, NotifyKind::Success);
}
} // namespace

bool bakeNavMeshNow(Editor& ed) {
    if (!startNavBake(ed)) return false;
    Navigation& nav = editorNavigation(ed);
    while (!nav.buildStep(1e30f)) {}
    finishBake(ed);
    return nav.hasNavMesh();
}

void clearNavMesh(Editor& ed) {
    NavToolsState& st = state();
    if (st.baking) cancelNavBake(ed);
    editorNavigation(ed).clear();
    st.unsaved = false;
    const std::string file = navMeshFile(ed);
    std::error_code ec;
    if (!file.empty() && fs::exists(file, ec)) {
        fs::remove(file, ec);
        SD_INFO("Navigation: removed {}", file);
    }
    clearNavTestPath();
    changed();
}

// --- Per frame ---------------------------------------------------------------------------------

void updateNavigationTools(Editor& ed, float dt) {
    (void)dt;
    NavToolsState& st = state();
    if (ed.playing()) return;
    // A scene was opened or made: its own navmesh (if it was baked before) comes from its file.
    if (st.sceneSerial != ed.sceneSerial()) {
        st.sceneSerial = ed.sceneSerial();
        st.scenePath = ed.scenePath();
        st.baking = false;
        st.unsaved = false;
        st.savedFile.clear();
        st.lastError.clear();
        clearNavTestPath();
        const std::string file = navMeshFile(ed);
        std::error_code ec;
        Navigation& nav = editorNavigation(ed);
        if (!file.empty() && fs::exists(file, ec) && nav.load(file)) {
            st.savedFile = file;
            NavMeshSettings s = nav.settings();
            st.settings = s;
            SD_INFO("Navigation: loaded {} ({} polygons)", file, nav.polygonCount());
        }
        changed();
    }
    // Saved under a (new) name: the navmesh goes with it.
    if (st.scenePath != ed.scenePath()) {
        st.scenePath = ed.scenePath();
        if (editorNavigation(ed).hasNavMesh()) st.unsaved = true;
    }
    saveIfPossible(ed);
    if (st.baking) {
        Navigation& nav = editorNavigation(ed);
        if (!nav.building()) st.baking = false;
        else if (nav.buildStep(kBakeBudgetMs)) finishBake(ed);
    }
}

void carryNavMeshIntoPlay(Editor& ed, Scene& playScene) {
    Navigation& nav = editorNavigation(ed);
    if (!nav.hasNavMesh()) return;
    const std::string tmp = (fs::temp_directory_path() / "sd_editor_play.navmesh").string();
    if (nav.save(tmp)) playScene.navigation().load(tmp);
    std::error_code ec;
    fs::remove(tmp, ec);
}

void shutdownNavigationTools(Editor& ed) {
    (void)ed;
    NavToolsState& st = state();
    st.mesh = nullptr;
    st.meshVersion = 0;
}

// --- Test path ---------------------------------------------------------------------------------

void setNavTestPoint(Editor& ed, int which, const vec3& point) {
    NavToolsState& st = state();
    which = std::clamp(which, 0, 1);
    Navigation& nav = editorNavigation(ed);
    const std::optional<vec3> snapped = nav.nearestPoint(point, vec3(0.5f, 2.0f, 0.5f));
    st.point[which] = snapped ? *snapped : point;
    st.has[which] = true;
    st.nextPoint = which == 0 ? 1 : 0;
    st.pathKey = 0;
}

void clearNavTestPath() {
    NavToolsState& st = state();
    st.has[0] = st.has[1] = false;
    st.nextPoint = 0;
    st.path.clear();
    st.pathKey = 0;
}

bool navTestPath(Editor& ed, std::vector<vec3>& corners) {
    NavToolsState& st = state();
    if (!st.has[0] || !st.has[1]) return false;
    const u64 key = st.version * 1000003ull + 1;
    if (st.pathKey != key) {
        Navigation& nav = editorNavigation(ed);
        st.path = nav.findPath(st.point[0], st.point[1]);
        st.partial = false;
        if (st.path.empty()) {
            st.path = nav.findPath(st.point[0], st.point[1], true);
            st.partial = !st.path.empty();
        }
        st.pathKey = key;
    }
    corners = st.path;
    return !st.path.empty() && !st.partial;
}

bool raycastNavMesh(Editor& ed, const Ray& ray, vec3& hit) {
    refreshPreview(ed, nullptr);
    const std::vector<vec3>& tris = state().triangles;
    float best = FLT_MAX;
    for (size_t i = 0; i + 2 < tris.size(); i += 3)
        if (auto t = rayTriangle(ray, tris[i], tris[i + 1], tris[i + 2]); t && *t < best) best = *t;
    if (best == FLT_MAX) return false;
    hit = ray.origin + ray.direction * best;
    return true;
}

bool navPathToolClick(Editor& ed, const Ray& ray, bool shift) {
    vec3 hit;
    if (!raycastNavMesh(ed, ray, hit)) {
        ed.notify("Click on the navmesh (bake one first in the Navigation panel)", NotifyKind::Info);
        return false;
    }
    NavToolsState& st = state();
    const int which = shift ? 1 : st.nextPoint;
    setNavTestPoint(ed, which, hit);
    return true;
}

// --- Drawing -----------------------------------------------------------------------------------

void drawNavMeshPreview(Editor& ed, Renderer& renderer) {
    NavToolsState& st = state();
    const Editor::ViewportState& v = ed.viewport();
    Navigation& nav = editorNavigation(ed);
    if ((v.showNavMesh || v.navPathTool) && nav.hasNavMesh()) {
        refreshPreview(ed, &renderer);
        if (st.mesh) {
            Material m = solidMaterial(vec4(0.20f, 0.62f, 1.0f, 0.30f), vec3(0.0f), true);
            m.castShadows = false;
            renderer.drawMesh(*st.mesh, mat4(1.0f), m);
        }
        if (!st.edges.empty()) renderer.drawLines(st.edges);
    }
    std::vector<vec3> corners;
    navTestPath(ed, corners);
    if (corners.size() >= 2) {
        std::vector<DebugLine> lines;
        const vec3 lift(0.0f, 0.12f, 0.0f);
        const vec4 color = st.partial ? vec4(1.0f, 0.4f, 0.3f, 1.0f) : vec4(1.0f, 0.85f, 0.2f, 1.0f);
        for (size_t i = 1; i < corners.size(); ++i) {
            // A thicker look: three slightly offset lines.
            for (float o : {-0.02f, 0.0f, 0.02f}) lines.push_back({corners[i - 1] + lift + vec3(o, 0, o), corners[i] + lift + vec3(o, 0, o), color});
        }
        for (const vec3& c : corners) lines.push_back({c + lift, c + lift + vec3(0.0f, 0.35f, 0.0f), color});
        renderer.drawLines(lines);
    }
}

void drawNavPathOverlay(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, ImVec2 viewportPos) {
    NavToolsState& st = state();
    const Editor::ViewportState& v = ed.viewport();
    const float s = uiScale();
    const ImU32 colors[2] = {ImGui::ColorConvertFloat4ToU32(ImVec4(0.35f, 0.9f, 0.45f, 1.0f)),
                             ImGui::ColorConvertFloat4ToU32(ImVec4(0.95f, 0.38f, 0.32f, 1.0f))};
    const char* letters[2] = {"A", "B"};
    for (int i = 0; i < 2; ++i) {
        if (!st.has[i]) continue;
        ImVec2 at;
        if (!pj.project(st.point[i] + vec3(0.0f, 0.12f, 0.0f), at)) continue;
        const float r = 9.0f * s;
        dl->AddLine(at, ImVec2(at.x, at.y - 18.0f * s), colors[i], 2.0f * s);
        dl->AddCircleFilled(ImVec2(at.x, at.y - 18.0f * s - r), r, colors[i], 20);
        const ImVec2 ts = ImGui::CalcTextSize(letters[i]);
        dl->AddText(ImVec2(at.x - ts.x * 0.5f, at.y - 18.0f * s - r - ts.y * 0.5f), IM_COL32(15, 15, 18, 255), letters[i]);
        dl->AddCircleFilled(at, 3.0f * s, colors[i], 12);
    }
    if (!v.navPathTool) return;
    // Hint box at the bottom left of the viewport.
    std::string text = "Test path: click the navmesh to place ";
    text += st.nextPoint == 0 ? "A (start)" : "B (end)";
    text += "  |  Shift+click: B  |  Esc: done";
    std::vector<vec3> corners;
    const bool found = navTestPath(ed, corners);
    std::string result;
    if (st.has[0] && st.has[1]) {
        float len = 0.0f;
        for (size_t i = 1; i < corners.size(); ++i) len += glm::distance(corners[i - 1], corners[i]);
        char buf[96];
        if (found) std::snprintf(buf, sizeof(buf), "Path: %zu corners, %.1f m", corners.size(), static_cast<double>(len));
        else if (!corners.empty()) std::snprintf(buf, sizeof(buf), "B can't be reached: partial path %.1f m", static_cast<double>(len));
        else std::snprintf(buf, sizeof(buf), "No path");
        result = buf;
    }
    const ImVec2 pad(10.0f * s, 6.0f * s);
    const ImVec2 t1 = ImGui::CalcTextSize(text.c_str()), t2 = result.empty() ? ImVec2(0, 0) : ImGui::CalcTextSize(result.c_str());
    const float w = std::max(t1.x, t2.x) + pad.x * 2.0f, h = t1.y + (result.empty() ? 0.0f : t2.y + 3.0f * s) + pad.y * 2.0f;
    const ImVec2 a(viewportPos.x + 10.0f * s, viewportPos.y + 48.0f * s), b(a.x + w, a.y + h);
    dl->AddRectFilled(a, b, IM_COL32(18, 20, 26, 215), 6.0f * s);
    dl->AddRect(a, b, IM_COL32(255, 210, 60, 140), 6.0f * s);
    dl->AddText(ImVec2(a.x + pad.x, a.y + pad.y), IM_COL32(235, 235, 240, 255), text.c_str());
    if (!result.empty())
        dl->AddText(ImVec2(a.x + pad.x, a.y + pad.y + t1.y + 3.0f * s), found ? IM_COL32(255, 214, 70, 255) : IM_COL32(255, 120, 100, 255), result.c_str());
}

// --- Panel -------------------------------------------------------------------------------------

void drawNavigationPanel(Editor& ed) {
    bool& open = panels().navigation;
    if (!open) return;
    const float s = uiScale();
    if (ImGuiWindow* insp = ImGui::FindWindowByName(kInspectorWindow);
        insp && insp->DockId && !ImGui::FindWindowSettingsByID(ImHashStr(kNavigationWindow)))
        ImGui::SetNextWindowDockID(insp->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kNavigationWindow, &open)) {
        ImGui::End();
        return;
    }
    NavToolsState& st = state();
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    Navigation& nav = editorNavigation(ed);
    Editor::ViewportState& v = ed.viewport();
    const bool baking = navBaking(ed);
    NavMeshSettings& set = st.settings;

    // Status card.
    {
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const float h = ImGui::GetTextLineHeightWithSpacing() * 2.0f + 12.0f * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), ImGui::GetColorU32(ImGuiCol_FrameBg), 6.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(a.x + 10.0f * s, a.y + 6.0f * s));
        ImGui::BeginGroup();
        if (ed.playing()) {
            ImGui::TextColored(p.warn, "Playing: the game's navmesh (%zu polygons)", nav.polygonCount());
            ImGui::TextDisabled("Bake in Edit mode");
        } else if (nav.hasNavMesh()) {
            ImGui::TextColored(p.success, "%s%zu polygons in %zu tiles", icons ? ICON_FA_CIRCLE_CHECK "  " : "", nav.polygonCount(), nav.tileCount());
            if (st.unsaved) ImGui::TextDisabled("Baked in %.0f ms; saved with the scene once it has a file", static_cast<double>(nav.lastBuildMs()));
            else if (!st.savedFile.empty()) ImGui::TextDisabled("%s", shortPath(ed, st.savedFile).c_str());
            else ImGui::TextDisabled("Baked in %.0f ms", static_cast<double>(nav.lastBuildMs()));
        } else {
            ImGui::TextDisabled("%sNot baked", icons ? ICON_FA_ROUTE "  " : "");
            if (!st.lastError.empty()) ImGui::TextColored(p.warn, "%s", st.lastError.c_str());
            else ImGui::TextDisabled("Bake makes the walkable area for AI agents");
        }
        ImGui::EndGroup();
        ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + h + 6.0f * s));
    }

    // Bake / Clear, progress.
    ImGui::BeginDisabled(ed.playing());
    if (baking) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "Baking %.0f%%", static_cast<double>(navBakeProgress(ed) * 100.0f));
        ImGui::ProgressBar(navBakeProgress(ed), ImVec2(-90.0f * s, 0.0f), buf);
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(-FLT_MIN, 0))) cancelNavBake(ed);
    } else {
        const float bw = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.6f;
        ImGui::PushStyleColor(ImGuiCol_Button, theme::mix(p.accent, ImGui::GetStyleColorVec4(ImGuiCol_Button), 0.35f));
        if (ImGui::Button(icons ? ICON_FA_HAMMER "  Bake" : "Bake", ImVec2(bw, 0))) startNavBake(ed);
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Build the navmesh from the scene (over the next frames; the editor stays usable)");
        ImGui::SameLine(0, 6.0f * s);
        ImGui::BeginDisabled(!nav.hasNavMesh() && st.savedFile.empty());
        if (ImGui::Button(icons ? ICON_FA_TRASH_CAN "  Clear" : "Clear", ImVec2(-FLT_MIN, 0))) clearNavMesh(ed);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Forget the navmesh and delete the scene's .navmesh file");
    }
    ImGui::EndDisabled();
    ImGui::Spacing();

    // Settings.
    auto header = [&](const char* text) {
        ImGui::Spacing();
        ImGui::PushFont(theme::fonts().bold, 0.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopFont();
    };
    auto row = [&](const char* label, const char* tip) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        if (tip) ImGui::SetItemTooltip("%s", tip);
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    ImGui::BeginDisabled(baking || ed.playing());
    header(icons ? ICON_FA_PERSON_WALKING "  Agent" : "Agent");
    if (ImGui::BeginTable("##agent", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("l", ImGuiTableColumnFlags_WidthFixed, 110.0f * s);
        ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch);
        row("Radius", "Walls are kept this far away (m)");
        ImGui::DragFloat("##radius", &set.agentRadius, 0.01f, 0.05f, 5.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
        row("Height", "Lower ceilings are not walkable (m)");
        ImGui::DragFloat("##height", &set.agentHeight, 0.01f, 0.1f, 10.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
        row("Max climb", "Tallest step walked up (m)");
        ImGui::DragFloat("##climb", &set.maxClimb, 0.01f, 0.0f, 5.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
        row("Max slope", "Steepest walkable slope");
        ImGui::SliderFloat("##slope", &set.maxSlopeDegrees, 0.0f, 89.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndTable();
    }
    header(icons ? ICON_FA_TABLE_CELLS "  Voxels" : "Voxels");
    if (ImGui::BeginTable("##voxels", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("l", ImGuiTableColumnFlags_WidthFixed, 110.0f * s);
        ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch);
        row("Cell size", "Horizontal voxel size: smaller is more exact and slower (m)");
        ImGui::DragFloat("##cs", &set.cellSize, 0.005f, 0.02f, 2.0f, "%.3f m", ImGuiSliderFlags_AlwaysClamp);
        row("Cell height", "Vertical voxel size (m)");
        ImGui::DragFloat("##ch", &set.cellHeight, 0.005f, 0.02f, 2.0f, "%.3f m", ImGuiSliderFlags_AlwaysClamp);
        row("Tile size", "Cells per tile side: tiles are built (and rebuilt) one by one");
        ImGui::DragInt("##tile", &set.tileSize, 1.0f, 8, 256, "%d cells", ImGuiSliderFlags_AlwaysClamp);
        row("Min region", "Islands smaller than this (cells, squared) are dropped");
        ImGui::DragFloat("##region", &set.minRegionSize, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndTable();
    }
    header(icons ? ICON_FA_CUBES "  Geometry" : "Geometry");
    ImGui::TextDisabled("Static physics bodies are always used.");
    ImGui::Checkbox("NavMeshSource meshes", &set.includeMeshSources);
    ImGui::SetItemTooltip("MeshRenderers tagged with a NavMeshSource component");
    ImGui::Checkbox("All meshes", &set.includeAllMeshes);
    ImGui::SetItemTooltip("Every visible MeshRenderer of the level (not agents or moving bodies)");
    if (ImGui::SmallButton("Defaults")) {
        set = NavMeshSettings{};
        set.includeAllMeshes = true;
    }
    ImGui::EndDisabled();

    // View and test path.
    header(icons ? ICON_FA_EYE "  View" : "View");
    ImGui::Checkbox("Show navmesh in the viewport", &v.showNavMesh);
    ImGui::BeginDisabled(ed.playing() || !nav.hasNavMesh());
    const char* toolLabel = v.navPathTool ? (icons ? ICON_FA_ROUTE "  Test Path (on)" : "Test Path (on)") : (icons ? ICON_FA_ROUTE "  Test Path" : "Test Path");
    if (v.navPathTool) ImGui::PushStyleColor(ImGuiCol_Button, theme::mix(p.accent, ImGui::GetStyleColorVec4(ImGuiCol_Button), 0.2f));
    if (ImGui::Button(toolLabel)) {
        v.navPathTool = !v.navPathTool;
        if (v.navPathTool) ImGui::SetWindowFocus(kViewportWindow);
    }
    if (v.navPathTool) ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Click two points on the navmesh in the viewport to see the path an agent takes");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear Path")) clearNavTestPath();
    ImGui::EndDisabled();
    std::vector<vec3> corners;
    if (st.has[0] && st.has[1]) {
        const bool found = navTestPath(ed, corners);
        float len = 0.0f;
        for (size_t i = 1; i < corners.size(); ++i) len += glm::distance(corners[i - 1], corners[i]);
        if (found) ImGui::TextColored(p.success, "Path: %zu corners, %.1f m", corners.size(), static_cast<double>(len));
        else if (!corners.empty()) ImGui::TextColored(p.warn, "B can't be reached (partial path %.1f m)", static_cast<double>(len));
        else ImGui::TextColored(p.warn, "No path between A and B");
    }
    ImGui::End();
}

} // namespace sd::editor
