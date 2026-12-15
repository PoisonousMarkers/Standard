// Terrain tooling: the viewport's brush tool, the Terrain panel, undo of strokes and
// saving of the sidecar files (see TerrainTools.h).
#include "TerrainTools.h"
#include "Theme.h"
#include "terrain/TerrainAssets.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

constexpr const char* kTerrainWindow = ICON_FA_MOUNTAIN " Terrain###Terrain";
constexpr size_t kHistoryBudget = 512u * 1024u * 1024u; // bytes of stroke regions kept for undo

// --- Undo states ---------------------------------------------------------------------------
// Every terrain that was edited has a tree of states: state 0 is what it was when the
// tool first saw it, each stroke adds a child of the current state with the touched
// region before and after. A history snapshot names a state; getting there walks the tree.
struct TerrainState {
    int parent = -1;
    int resolution = 0;
    TerrainRegion before, after;
    bool dropped = false; // regions freed to stay within the budget
};
struct TerrainHistory {
    std::shared_ptr<TerrainData> data;
    std::vector<TerrainState> states{TerrainState{}};
    int current = 0;
    int saved = -1; // the state the sidecar file holds (-1: unknown)
};

struct Stroke {
    bool active = false;
    bool recorded = false; // the undo step exists (a dab touched the terrain)
    Entity terrain = kNullEntity;
    std::shared_ptr<TerrainData> data;
    TerrainRegion whole; // everything, before the stroke
    TerrainRect touched;
    std::string label;
    TerrainBrushMode mode = TerrainBrushMode::Raise;
    float flattenTarget = 0.0f;
    bool hasFlattenTarget = false;
    vec2 lastFoliage{0.0f};
    bool hasLastFoliage = false;
    u32 seed = 1;
};

struct ToolsState {
    TerrainToolState tool;
    std::unordered_map<std::string, TerrainHistory> histories; // by sidecar path
    size_t historyBytes = 0;
    Stroke stroke;
    u32 seed = 1;
    // Panel
    std::string importPath;
    terrain::TerrainGenerate generate;
    std::vector<std::string> images; // the project's image files
    double imagesScanned = -100.0;
    bool focusPanel = false;
};

ToolsState& tools() {
    static ToolsState s;
    return s;
}

bool icons() { return theme::fonts().icons; }
float uiScale() { return ImGui::GetFontSize() / theme::kFontSize; }

TerrainHistory* findHistory(const std::string& path, const std::shared_ptr<TerrainData>& data) {
    auto it = tools().histories.find(path);
    if (it == tools().histories.end() || it->second.data != data) return nullptr;
    return &it->second;
}

void forgetHistory(TerrainHistory& h) {
    for (TerrainState& s : h.states) {
        const size_t bytes = s.before.bytes() + s.after.bytes();
        tools().historyBytes -= std::min(tools().historyBytes, bytes);
    }
}

// The history of a terrain's data, started now if there is none (or it belongs to other data:
// the scene was opened again).
TerrainHistory& historyFor(const std::string& path, const std::shared_ptr<TerrainData>& data) {
    TerrainHistory& h = tools().histories[path];
    if (h.data != data) {
        forgetHistory(h);
        h = TerrainHistory{};
        h.data = data;
    }
    return h;
}

void trimHistories() {
    ToolsState& st = tools();
    if (st.historyBytes <= kHistoryBudget) return;
    // Oldest states first, of whichever terrain; the newest few of each are kept.
    for (auto& [path, h] : st.histories) {
        (void)path;
        for (size_t i = 1; i + 8 < h.states.size() && st.historyBytes > kHistoryBudget; ++i) {
            TerrainState& s = h.states[i];
            if (s.dropped) continue;
            st.historyBytes -= std::min(st.historyBytes, s.before.bytes() + s.after.bytes());
            s.before = {};
            s.after = {};
            s.dropped = true;
        }
    }
}

// Adds a state after the current one.
void commitState(TerrainHistory& h, TerrainRegion before, TerrainRegion after) {
    TerrainState s;
    s.parent = h.current;
    s.resolution = h.data ? h.data->resolution() : 0;
    tools().historyBytes += before.bytes() + after.bytes();
    s.before = std::move(before);
    s.after = std::move(after);
    h.states.push_back(std::move(s));
    h.current = static_cast<int>(h.states.size()) - 1;
    trimHistories();
}

// Moves the data from the current state to `target` through their common ancestor.
void walkTo(TerrainHistory& h, int target) {
    if (!h.data || target == h.current || target < 0 || target >= static_cast<int>(h.states.size())) return;
    std::vector<int> down; // target and its ancestors
    for (int s = target; s >= 0; s = h.states[static_cast<size_t>(s)].parent) down.push_back(s);
    auto isAncestorOfTarget = [&](int s) { return std::find(down.begin(), down.end(), s) != down.end(); };
    bool lost = false;
    auto apply = [&](const TerrainState& s, const TerrainRegion& region) {
        if (s.dropped || s.resolution != h.data->resolution()) lost = true;
        else h.data->restore(region);
    };
    int s = h.current;
    while (s >= 0 && !isAncestorOfTarget(s)) { // undo up to the common ancestor
        const TerrainState& state = h.states[static_cast<size_t>(s)];
        apply(state, state.before);
        s = state.parent;
    }
    const auto from = std::find(down.begin(), down.end(), s);
    for (auto it = std::make_reverse_iterator(from); it != down.rend(); ++it) { // redo down to the target
        const TerrainState& state = h.states[static_cast<size_t>(*it)];
        apply(state, state.after);
    }
    h.current = target;
    if (lost) SD_WARN("Terrain: this undo step is older than the terrain history kept in memory; the heights may not match it");
}

// The same rectangle (and foliage cells) as `like`, cut out of a copy of the whole terrain.
TerrainRegion cutRegion(const TerrainRegion& whole, const TerrainRegion& like) {
    TerrainRegion out;
    out.rect = like.rect;
    const size_t w = static_cast<size_t>(like.rect.width()), stride = static_cast<size_t>(whole.rect.width());
    out.heights.resize(like.rect.count());
    out.splat.resize(like.rect.count() * TerrainData::kMaxLayers);
    for (int z = like.rect.z0; z < like.rect.z1; ++z) {
        const size_t src = static_cast<size_t>(z - whole.rect.z0) * stride + static_cast<size_t>(like.rect.x0 - whole.rect.x0);
        const size_t dst = static_cast<size_t>(z - like.rect.z0) * w;
        std::copy_n(whole.heights.begin() + static_cast<std::ptrdiff_t>(src), w, out.heights.begin() + static_cast<std::ptrdiff_t>(dst));
        std::copy_n(whole.splat.begin() + static_cast<std::ptrdiff_t>(src * TerrainData::kMaxLayers), w * TerrainData::kMaxLayers,
                    out.splat.begin() + static_cast<std::ptrdiff_t>(dst * TerrainData::kMaxLayers));
    }
    for (const TerrainRegion::Cell& cell : like.foliage) {
        TerrainRegion::Cell c;
        c.index = cell.index;
        for (const TerrainRegion::Cell& w2 : whole.foliage)
            if (w2.index == cell.index) {
                c.instances = w2.instances;
                break;
            }
        out.foliage.push_back(std::move(c));
    }
    return out;
}

// A sidecar path no terrain of the world (or file of the project) uses yet.
std::string freeTerrainPath(Editor& ed, World& world) {
    std::string stem = ed.scenePath().empty() ? std::string("terrain") : fs::path(ed.scenePath()).stem().string();
    if (const size_t dot = stem.find('.'); dot != std::string::npos) stem.resize(dot); // level.scene.json -> level
    if (stem.empty()) stem = "terrain";
    for (int n = 1; n < 10000; ++n) {
        const std::string path = "terrain/" + stem + (n == 1 ? "" : "_" + std::to_string(n)) + ".terrain";
        bool used = tools().histories.count(path) != 0;
        for (auto [e, t] : world.view<Terrain>().each()) {
            (void)e;
            used = used || t.path == path;
        }
        std::error_code ec;
        if (!used && !fs::exists(assets::path(path), ec)) return path;
    }
    return "terrain/" + stem + ".terrain";
}

// Strokes are tracked by sidecar path: a terrain without one gets it now.
void ensurePath(Editor& ed, World& world, Terrain& t) {
    if (t.path.empty()) t.path = freeTerrainPath(ed, world);
}

bool validTerrain(World& w, Entity e) { return e != kNullEntity && w.valid(e) && !w.pendingDestroy(e) && w.has<Terrain>(e); }

const std::vector<std::string>& projectImages() {
    ToolsState& st = tools();
    const double now = ImGui::GetTime();
    if (now - st.imagesScanned < 3.0) return st.images;
    st.imagesScanned = now;
    st.images.clear();
    std::error_code ec;
    const fs::path root = assets::root();
    if (root.empty() || !fs::is_directory(root, ec)) return st.images;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end && !ec; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        if (assetKind(it->path().filename().string()) != AssetKind::Texture) continue;
        st.images.push_back(fs::relative(it->path(), root, ec).generic_string());
        if (st.images.size() >= 2000) break;
    }
    std::sort(st.images.begin(), st.images.end());
    return st.images;
}

// Translucent toggle button in the style of the viewport toolbar.
bool overlayToggle(const char* label, bool active, const char* tip) {
    const theme::Palette& p = theme::palette();
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.55f) : ImVec4(0.08f, 0.09f, 0.11f, 0.78f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.7f) : ImVec4(0.20f, 0.22f, 0.26f, 0.92f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.93f, 0.95f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.07f));
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(5);
    if (tip) ImGui::SetItemTooltip("%s", tip);
    return clicked;
}

const char* brushIcon(TerrainBrushMode mode) {
    switch (mode) {
    case TerrainBrushMode::Raise: return ICON_FA_ARROW_UP;
    case TerrainBrushMode::Lower: return ICON_FA_ARROW_DOWN;
    case TerrainBrushMode::Smooth: return ICON_FA_WATER;
    case TerrainBrushMode::Flatten: return ICON_FA_MINUS;
    case TerrainBrushMode::Noise: return ICON_FA_CHART_LINE;
    case TerrainBrushMode::Paint: return ICON_FA_PAINTBRUSH;
    case TerrainBrushMode::PlaceFoliage: return ICON_FA_SEEDLING;
    case TerrainBrushMode::EraseFoliage: return ICON_FA_ERASER;
    }
    return "";
}

const char* brushTip(TerrainBrushMode mode) {
    switch (mode) {
    case TerrainBrushMode::Raise: return "Raise the ground (Shift: lower)";
    case TerrainBrushMode::Lower: return "Lower the ground (Shift: raise)";
    case TerrainBrushMode::Smooth: return "Smooth bumps away";
    case TerrainBrushMode::Flatten: return "Flatten toward a height: where the stroke starts, or the one picked with Ctrl+click";
    case TerrainBrushMode::Noise: return "Roughen with noise";
    case TerrainBrushMode::Paint: return "Paint the selected material layer";
    case TerrainBrushMode::PlaceFoliage: return "Scatter the selected foliage layer (where its slope, height and material rules allow)";
    case TerrainBrushMode::EraseFoliage: return "Remove foliage";
    }
    return "";
}

// --- Panel sections --------------------------------------------------------------------------

// A texture slot of a layer: the built-in procedural textures, then the project's images.
bool texturePicker(const char* label, std::string& path, bool allowNone) {
    bool changed = false;
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Normal Map").x - 12.0f * uiScale());
    if (ImGui::BeginCombo(label, path.empty() ? "(none)" : path.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (allowNone && ImGui::Selectable("(none)", path.empty()) && !path.empty()) {
            path.clear();
            changed = true;
        }
        if (!allowNone)
            for (const std::string& kind : terrain::builtinLayerKinds()) {
                const std::string value = "builtin:" + kind;
                if (ImGui::Selectable(value.c_str(), value == path) && value != path) {
                    path = value;
                    changed = true;
                }
            }
        ImGui::Separator();
        const std::vector<std::string>& images = projectImages();
        for (const std::string& f : images)
            if (ImGui::Selectable(f.c_str(), f == path) && f != path) {
                path = f;
                changed = true;
            }
        if (images.empty()) ImGui::TextDisabled("No images in the project");
        ImGui::EndCombo();
    }
    // An image dragged from the Assets panel.
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(kAssetPayload)) {
            const std::string rel(static_cast<const char*>(pl->Data));
            if (assetKind(rel) == AssetKind::Texture && rel != path) {
                path = rel;
                changed = true;
            }
        }
        ImGui::EndDragDropTarget();
    }
    return changed;
}

void drawLayers(Editor& ed, Entity e) {
    World& w = ed.world();
    ToolsState& st = tools();
    const size_t count = w.get<Terrain>(e).layers.size();
    st.tool.layer = std::clamp(st.tool.layer, 0, std::max(0, static_cast<int>(count) - 1));
    for (size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        TerrainLayer layer = w.get<Terrain>(e).layers[i];
        const bool selected = st.tool.layer == static_cast<int>(i);
        ImGui::AlignTextToFramePadding();
        if (ImGui::RadioButton("##paint", selected)) {
            st.tool.layer = static_cast<int>(i);
            st.tool.mode = TerrainBrushMode::Paint;
        }
        ImGui::SetItemTooltip("Paint with this layer");
        ImGui::SameLine();
        const std::string header = std::to_string(i) + "  " + layer.name + "###layer";
        const bool open = ImGui::TreeNodeEx(header.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
        if (open) {
            bool changed = false;
            changed |= ImGui::InputText("Name", &layer.name);
            changed |= texturePicker("Albedo", layer.albedo, false);
            ImGui::SetItemTooltip("Colour texture (alpha = height, for height blending)");
            changed |= texturePicker("Normal Map", layer.normal, true);
            changed |= ImGui::ColorEdit3("Tint", &layer.color.x);
            changed |= ImGui::DragFloat("Tiling", &layer.tiling, 0.05f, 0.1f, 200.0f, "%.2f m");
            changed |= ImGui::SliderFloat("Roughness", &layer.roughness, 0.0f, 1.0f);
            changed |= ImGui::SliderFloat("Normal Strength", &layer.normalStrength, 0.0f, 2.0f);
            changed |= ImGui::SliderFloat("Height Blend", &layer.heightBlend, 0.0f, 1.0f);
            ImGui::SetItemTooltip("0: plain cross-fade. 1: the higher material shows through sharply");
            if (changed) {
                ed.recordUndo("Edit Terrain Layer", "terrain.layer." + std::to_string(i));
                w.get<Terrain>(e).layers[i] = layer;
                ed.markDirty();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::BeginDisabled(count >= static_cast<size_t>(TerrainData::kMaxLayers));
    if (ImGui::Button(icons() ? ICON_FA_PLUS "  Add Layer" : "Add Layer")) {
        ed.recordUndo("Add Terrain Layer");
        const std::vector<std::string>& kinds = terrain::builtinLayerKinds();
        TerrainLayer layer = TerrainLayer::builtin(kinds[count % kinds.size()]);
        w.get<Terrain>(e).layers.push_back(layer);
        st.tool.layer = static_cast<int>(count);
        ed.markDirty();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(count <= 1);
    if (ImGui::Button(icons() ? ICON_FA_TRASH_CAN "  Remove Last" : "Remove Last")) {
        // What was painted with it goes back to layer 0.
        const int gone = static_cast<int>(count) - 1;
        editTerrain(ed, e, "Remove Terrain Layer", [gone](Terrain& t, TerrainData& data) {
            t.layers.pop_back();
            std::vector<u8> splat(data.rawSplat().begin(), data.rawSplat().end());
            for (size_t i = 0; i + TerrainData::kMaxLayers <= splat.size(); i += TerrainData::kMaxLayers) {
                splat[i] = static_cast<u8>(std::min(255, splat[i] + splat[i + static_cast<size_t>(gone)]));
                splat[i + static_cast<size_t>(gone)] = 0;
            }
            data.setSplat(data.fullRect(), splat);
        });
    }
    ImGui::EndDisabled();
}

void drawFoliage(Editor& ed, Entity e) {
    World& w = ed.world();
    ToolsState& st = tools();
    const size_t count = w.get<Terrain>(e).foliage.size();
    st.tool.foliageLayer = std::clamp(st.tool.foliageLayer, 0, std::max(0, static_cast<int>(count) - 1));
    const size_t layerCount = w.get<Terrain>(e).layers.size();
    int remove = -1, scatter = -1, clear = -1;
    for (size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        FoliageLayer layer = w.get<Terrain>(e).foliage[i];
        ImGui::AlignTextToFramePadding();
        if (ImGui::RadioButton("##place", st.tool.foliageLayer == static_cast<int>(i))) {
            st.tool.foliageLayer = static_cast<int>(i);
            if (st.tool.mode != TerrainBrushMode::EraseFoliage) st.tool.mode = TerrainBrushMode::PlaceFoliage;
        }
        ImGui::SetItemTooltip("Place this layer with the brush");
        ImGui::SameLine();
        const TerrainData* data = w.get<Terrain>(e).dataIfAny();
        const std::string header = layer.name + "  (" + std::to_string(data ? data->foliageCount(static_cast<u32>(i)) : size_t{0}) + ")###foliage";
        if (ImGui::TreeNodeEx(header.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
            bool changed = false;
            changed |= ImGui::InputText("Name", &layer.name);
            if (ImGui::BeginCombo("Mesh", layer.mesh.c_str())) {
                for (const std::string& kind : terrain::builtinFoliageKinds()) {
                    const std::string value = "builtin:" + kind;
                    if (ImGui::Selectable(value.c_str(), value == layer.mesh) && value != layer.mesh) {
                        layer.mesh = value;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            changed |= ImGui::InputText("Mesh Path", &layer.mesh);
            ImGui::SetItemTooltip("builtin:grass (blades that sway in the wind), builtin:tree, builtin:bush, builtin:rock,\nmesh:<name>, or a model file (models/pine.glb)");
            changed |= ImGui::DragFloat("Density", &layer.density, 0.005f, 0.0f, 20.0f, "%.3f / m2", ImGuiSliderFlags_Logarithmic);
            changed |= ImGui::DragFloatRange2("Scale", &layer.scale.x, &layer.scale.y, 0.01f, 0.05f, 20.0f);
            changed |= ImGui::Checkbox("Random Rotation", &layer.randomRotation);
            changed |= ImGui::DragFloatRange2("Slope", &layer.slope.x, &layer.slope.y, 0.25f, 0.0f, 90.0f, "%.0f deg");
            changed |= ImGui::DragFloatRange2("Height", &layer.height.x, &layer.height.y, 0.25f, -1.0e6f, 1.0e6f, "%.1f m");
            ImGui::TextUnformatted("On layers");
            for (size_t l = 0; l < layerCount; ++l) {
                ImGui::SameLine();
                bool on = (layer.layerMask & (1u << l)) != 0;
                if (ImGui::Checkbox(("##mask" + std::to_string(l)).c_str(), &on)) {
                    layer.layerMask = on ? (layer.layerMask | (1u << l)) : (layer.layerMask & ~(1u << l));
                    changed = true;
                }
                ImGui::SetItemTooltip("%s", w.get<Terrain>(e).layers[l].name.c_str());
            }
            changed |= ImGui::DragFloat("Cull Distance", &layer.cullDistance, 0.5f, 5.0f, 2000.0f, "%.0f m");
            changed |= ImGui::ColorEdit3("Tint", &layer.color.x);
            changed |= ImGui::SliderFloat("Colour Variation", &layer.colorVariation, 0.0f, 1.0f);
            if (layer.isGrass()) changed |= ImGui::SliderFloat("Wind", &layer.wind, 0.0f, 3.0f);
            else {
                changed |= ImGui::Checkbox("Cast Shadows", &layer.castShadows);
                changed |= ImGui::Checkbox("Collider", &layer.collider);
                ImGui::SetItemTooltip("An upright capsule per instance in the terrain's body (tree trunks)");
                if (layer.collider) {
                    changed |= ImGui::DragFloat("Collider Radius", &layer.colliderRadius, 0.01f, 0.02f, 10.0f, "%.2f m");
                    changed |= ImGui::DragFloat("Collider Height", &layer.colliderHeight, 0.05f, 0.1f, 100.0f, "%.2f m");
                }
            }
            if (changed) {
                ed.recordUndo("Edit Foliage Layer", "terrain.foliage." + std::to_string(i));
                w.get<Terrain>(e).foliage[i] = layer;
                ed.markDirty();
            }
            if (ImGui::Button("Scatter Everywhere")) scatter = static_cast<int>(i);
            ImGui::SetItemTooltip("Replace this layer's instances with a scatter over the whole terrain");
            ImGui::SameLine();
            if (ImGui::Button("Clear")) clear = static_cast<int>(i);
            ImGui::SameLine();
            if (ImGui::Button("Remove Layer")) remove = static_cast<int>(i);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (ImGui::Button(icons() ? ICON_FA_PLUS "  Add Foliage Layer" : "Add Foliage Layer")) {
        ed.recordUndo("Add Foliage Layer");
        FoliageLayer layer;
        static const char* const kNames[] = {"Grass", "Trees", "Bushes", "Rocks"};
        static const char* const kMeshes[] = {"builtin:grass", "builtin:tree", "builtin:bush", "builtin:rock"};
        static const float kDensity[] = {2.0f, 0.02f, 0.02f, 0.01f};
        static const float kCull[] = {60.0f, 300.0f, 150.0f, 200.0f};
        const size_t k = count % 4;
        layer.name = kNames[k];
        layer.mesh = kMeshes[k];
        layer.density = kDensity[k];
        layer.cullDistance = kCull[k];
        layer.collider = k == 1;
        w.get<Terrain>(e).foliage.push_back(layer);
        st.tool.foliageLayer = static_cast<int>(count);
        ed.markDirty();
    }
    if (scatter >= 0) {
        const u32 seed = ++st.seed;
        editTerrain(ed, e, "Scatter Foliage", [scatter, seed](Terrain& t, TerrainData& data) {
            terrain::scatterFoliage(data, static_cast<u32>(scatter), t.foliage[static_cast<size_t>(scatter)], seed);
        });
    }
    if (clear >= 0)
        editTerrain(ed, e, "Clear Foliage", [clear](Terrain&, TerrainData& data) {
            data.removeFoliage(data.size() * 0.5f, glm::length(data.size()), clear);
        });
    if (remove >= 0)
        editTerrain(ed, e, "Remove Foliage Layer", [remove](Terrain& t, TerrainData& data) {
            t.foliage.erase(t.foliage.begin() + remove);
            data.removeFoliageLayer(static_cast<u32>(remove));
        });
}

void drawHeightmapSection(Editor& ed, Entity e) {
    ToolsState& st = tools();
    ImGui::TextDisabled("Import (PNG, 16 or 8 bit greyscale; black = 0, white = Height Scale)");
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Browse  ").x - 30.0f * uiScale());
    ImGui::InputTextWithHint("##import", "image in the project, or a full path", &st.importPath);
    ImGui::SameLine();
    if (ImGui::Button("Browse")) ImGui::OpenPopup("terrainImages");
    if (ImGui::BeginPopup("terrainImages")) {
        const std::vector<std::string>& images = projectImages();
        for (const std::string& f : images)
            if (ImGui::Selectable(f.c_str())) st.importPath = f;
        if (images.empty()) ImGui::TextDisabled("No images in the project");
        ImGui::EndPopup();
    }
    ImGui::BeginDisabled(st.importPath.empty());
    if (ImGui::Button(icons() ? ICON_FA_FILE_IMPORT "  Import Heightmap" : "Import Heightmap")) {
        const fs::path given(st.importPath);
        importTerrainHeightmap(ed, e, given.is_absolute() ? given.string() : assets::path(st.importPath));
    }
    ImGui::EndDisabled();

    ImGui::SeparatorText("Generate");
    int seed = static_cast<int>(st.generate.seed);
    if (ImGui::InputInt("Seed", &seed)) st.generate.seed = static_cast<u32>(std::max(seed, 0));
    ImGui::DragFloat("Feature Size", &st.generate.frequency, 0.0005f, 0.001f, 0.2f, "%.4f cycles / m");
    ImGui::SliderInt("Octaves", &st.generate.octaves, 1, 8);
    ImGui::SliderFloat("Amplitude", &st.generate.amplitude, 0.05f, 1.0f);
    ImGui::SliderFloat("Valley", &st.generate.valley, 0.0f, 1.0f);
    if (ImGui::Button("Generate Hills")) {
        const terrain::TerrainGenerate params = st.generate;
        editTerrain(ed, e, "Generate Terrain", [params](Terrain&, TerrainData& data) { terrain::generateFbm(data, params); });
    }
    ImGui::SetItemTooltip("Replaces the heights of the whole terrain with fractal noise");
    ImGui::SameLine();
    if (ImGui::Button("Paint by Slope")) {
        editTerrain(ed, e, "Paint Terrain by Slope", [](Terrain& t, TerrainData& data) {
            if (t.layers.size() < 2) return;
            const terrain::TerrainPaintRule rules[] = {{.layer = 1, .minSlope = 30.0f, .blend = 6.0f, .noise = 0.2f}};
            terrain::autoPaint(data, rules);
        });
    }
    ImGui::SetItemTooltip("Layer 1 on everything steeper than 30 degrees, layer 0 elsewhere");
    ImGui::SameLine();
    if (ImGui::Button("Erode")) {
        editTerrain(ed, e, "Erode Terrain", [](Terrain&, TerrainData& data) {
            terrain::erode(data, {.center = data.size() * 0.5f, .radius = glm::length(data.size()), .strength = 1.0f, .falloff = 0.0f}, 8, 35.0f);
        });
    }
    ImGui::SetItemTooltip("Thermal erosion over the whole terrain: steep slopes slide down");
}

void drawPanel(Editor& ed) {
    ToolsState& st = tools();
    TerrainToolState& tool = st.tool;
    if (!tool.panelOpen) return;
    if (st.focusPanel) {
        ImGui::SetNextWindowFocus();
        st.focusPanel = false;
    }
    ImGui::SetNextWindowSize(ImVec2(360.0f * uiScale(), 620.0f * uiScale()), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kTerrainWindow, &tool.panelOpen)) {
        ImGui::End();
        return;
    }
    if (ed.playing()) {
        ImGui::TextDisabled("Terrain tools are available in Edit mode.");
        ImGui::End();
        return;
    }
    World& w = ed.world();
    const Entity e = activeTerrain(ed);
    if (e == kNullEntity) {
        ImGui::TextWrapped("The scene has no terrain yet.");
        if (ImGui::Button(icons() ? ICON_FA_MOUNTAIN "  Create Terrain" : "Create Terrain")) createTerrain(ed);
        ImGui::End();
        return;
    }
    const Name* name = w.tryGet<Name>(e);
    ImGui::Text("%s", name ? name->value.c_str() : "Terrain");
    {
        const Terrain& t = w.get<Terrain>(e);
        ImGui::SameLine();
        ImGui::TextDisabled("%d x %d, %.0f x %.0f m", t.resolution, t.resolution, static_cast<double>(t.size.x), static_cast<double>(t.size.y));
    }
    bool active = tool.active;
    if (ImGui::Checkbox("Paint in the viewport", &active)) setTerrainToolActive(ed, active);
    ImGui::SetItemTooltip("While on, the left mouse button paints on the terrain instead of selecting.\n[ ] or Ctrl+wheel: radius. Shift+wheel: strength. Esc: leave the tool.");

    // Brushes
    const TerrainBrushMode modes[] = {TerrainBrushMode::Raise,   TerrainBrushMode::Lower, TerrainBrushMode::Smooth,       TerrainBrushMode::Flatten,
                                      TerrainBrushMode::Noise,   TerrainBrushMode::Paint, TerrainBrushMode::PlaceFoliage, TerrainBrushMode::EraseFoliage};
    int column = 0;
    for (TerrainBrushMode m : modes) {
        if (column++ % 4 != 0) ImGui::SameLine();
        const bool on = tool.mode == m;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        const std::string label = (icons() ? std::string(brushIcon(m)) + " " : std::string()) + terrainBrushName(m);
        if (ImGui::Button(label.c_str(), ImVec2((ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetStyle().WindowPadding.x - 3.0f * ImGui::GetStyle().ItemSpacing.x) / 4.0f, 0.0f))) {
            tool.mode = m;
            setTerrainToolActive(ed, true);
        }
        if (on) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", brushTip(m));
    }
    ImGui::SliderFloat("Radius", &tool.radius, 0.5f, 200.0f, "%.1f m", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Strength", &tool.strength, 0.01f, 1.0f);
    ImGui::SliderFloat("Falloff", &tool.falloff, 0.0f, 1.0f);
    ImGui::SetItemTooltip("0: a hard disc. 1: fades all the way from the centre");
    if (tool.mode == TerrainBrushMode::Flatten) {
        ImGui::Checkbox("Fixed height", &tool.flattenPicked);
        ImGui::SetItemTooltip("Off: each stroke flattens to the height where it starts. Ctrl+click in the viewport picks a height.");
        ImGui::BeginDisabled(!tool.flattenPicked);
        ImGui::DragFloat("Height", &tool.flattenHeight, 0.05f, 0.0f, w.get<Terrain>(e).heightScale, "%.2f m");
        ImGui::EndDisabled();
    } else if (tool.mode == TerrainBrushMode::Noise) {
        ImGui::DragFloat("Amplitude", &tool.noiseAmplitude, 0.05f, 0.05f, 100.0f, "%.2f m");
        ImGui::DragFloat("Frequency", &tool.noiseFrequency, 0.001f, 0.002f, 2.0f, "%.3f cycles / m");
    } else if (tool.mode == TerrainBrushMode::EraseFoliage) {
        ImGui::Checkbox("Every foliage layer", &tool.eraseAllLayers);
    }

    if (ImGui::CollapsingHeader("Material Layers", ImGuiTreeNodeFlags_DefaultOpen)) drawLayers(ed, e);
    if (validTerrain(w, e) && ImGui::CollapsingHeader("Foliage", ImGuiTreeNodeFlags_DefaultOpen)) drawFoliage(ed, e);
    if (validTerrain(w, e) && ImGui::CollapsingHeader("Heightmap")) drawHeightmapSection(ed, e);
    if (validTerrain(w, e) && ImGui::CollapsingHeader("File", ImGuiTreeNodeFlags_DefaultOpen)) {
        const Terrain& t = w.get<Terrain>(e);
        ImGui::TextDisabled("Sidecar");
        ImGui::SameLine();
        ImGui::TextUnformatted(t.path.empty() ? "(chosen when the scene is saved)" : t.path.c_str());
        if (ImGui::Button(icons() ? ICON_FA_FLOPPY_DISK "  Save Terrain File" : "Save Terrain File")) {
            if (saveTerrains(ed, w)) ed.notify("Terrain saved", NotifyKind::Success);
        }
        ImGui::SetItemTooltip("Writes the heights, weights and foliage to the sidecar file now (saving the scene does it too)");
    }
    ImGui::End();
}

// One dab of the current stroke at a local position.
void applyDab(Editor& ed, Stroke& s, const vec2& local, float dt, bool invert) {
    const TerrainToolState& tool = tools().tool;
    World& w = ed.world();
    if (!validTerrain(w, s.terrain)) return;
    TerrainData& data = *s.data;
    TerrainBrush brush{.center = local, .radius = tool.radius, .strength = 1.0f, .falloff = tool.falloff};
    const TerrainRect rect = terrain::brushRect(data, brush);
    if (rect.empty()) return;
    const float rate = std::clamp(tool.strength, 0.0f, 1.0f);
    // Foliage is placed by distance moved, not by time: holding still doesn't pile it up.
    if (s.mode == TerrainBrushMode::PlaceFoliage) {
        if (s.hasLastFoliage && glm::distance(s.lastFoliage, local) < tool.radius * 0.5f) return;
        if (static_cast<size_t>(tool.foliageLayer) >= w.get<Terrain>(s.terrain).foliage.size()) return;
    }
    if (!s.recorded) {
        ed.recordUndo(s.label);
        s.recorded = true;
    }
    Terrain& t = w.get<Terrain>(s.terrain); // after recordUndo: the snapshot may touch the registry
    switch (s.mode) {
    case TerrainBrushMode::Raise:
    case TerrainBrushMode::Lower: {
        const float sign = (s.mode == TerrainBrushMode::Raise) != invert ? 1.0f : -1.0f;
        terrain::raise(data, brush, sign * rate * 12.0f * dt);
        break;
    }
    case TerrainBrushMode::Smooth:
        brush.strength = std::clamp(rate * dt * 12.0f, 0.0f, 1.0f);
        terrain::smooth(data, brush);
        break;
    case TerrainBrushMode::Flatten:
        brush.strength = std::clamp(rate * dt * 10.0f, 0.0f, 1.0f);
        terrain::flatten(data, brush, s.flattenTarget);
        break;
    case TerrainBrushMode::Noise:
        terrain::noise(data, brush, tool.noiseAmplitude * rate * dt * 4.0f, tool.noiseFrequency, s.seed);
        break;
    case TerrainBrushMode::Paint:
        brush.strength = std::clamp(rate * dt * 10.0f, 0.0f, 1.0f);
        if (tool.layer >= 0 && static_cast<size_t>(tool.layer) < t.layers.size()) terrain::paint(data, brush, tool.layer);
        break;
    case TerrainBrushMode::PlaceFoliage:
        brush.strength = rate;
        terrain::placeFoliage(data, brush, static_cast<u32>(tool.foliageLayer), t.foliage[static_cast<size_t>(tool.foliageLayer)], ++tools().seed);
        s.lastFoliage = local;
        s.hasLastFoliage = true;
        break;
    case TerrainBrushMode::EraseFoliage:
        terrain::eraseFoliage(data, brush, tool.eraseAllLayers ? -1 : tool.foliageLayer);
        break;
    }
    s.touched = s.touched.merged(rect);
    ed.markDirty();
}

} // namespace

const char* terrainBrushName(TerrainBrushMode mode) {
    switch (mode) {
    case TerrainBrushMode::Raise: return "Raise";
    case TerrainBrushMode::Lower: return "Lower";
    case TerrainBrushMode::Smooth: return "Smooth";
    case TerrainBrushMode::Flatten: return "Flatten";
    case TerrainBrushMode::Noise: return "Noise";
    case TerrainBrushMode::Paint: return "Paint";
    case TerrainBrushMode::PlaceFoliage: return "Foliage";
    case TerrainBrushMode::EraseFoliage: return "Erase";
    }
    return "";
}

TerrainToolState& terrainTool() { return tools().tool; }

void setTerrainToolActive(Editor& ed, bool on) {
    TerrainToolState& tool = tools().tool;
    if (!on) endTerrainStroke(ed);
    if (on && !tool.active) {
        tool.panelOpen = true;
        ed.viewport().navPathTool = false; // one click tool at a time
    }
    tool.active = on;
    if (!on) tool.hasCursor = false;
}

Entity activeTerrain(Editor& ed) {
    World& w = ed.world();
    if (validTerrain(w, ed.selected())) return ed.selected();
    for (auto [e, t] : w.view<Terrain>().each()) {
        (void)t;
        if (!w.pendingDestroy(e)) return e;
    }
    return kNullEntity;
}

Entity createTerrain(Editor& ed) {
    if (ed.playing()) return kNullEntity;
    ed.recordUndo("Create Terrain");
    World& w = ed.world();
    // Centred under the view, on the ground plane.
    const Camera& cam = ed.viewport().camera;
    vec3 focus = cam.position + cam.forward() * 40.0f;
    if (cam.forward().y < -0.05f) focus = cam.position + cam.forward() * math::clamp(-cam.position.y / cam.forward().y, 1.0f, 200.0f);
    const float size = 128.0f;
    const vec3 corner = glm::round(vec3(focus.x - size * 0.5f, 0.0f, focus.z - size * 0.5f));
    Entity e = w.create(Transform{corner}, "Terrain");
    Terrain& t = w.add<Terrain>(e);
    t.size = vec2(size);
    t.heightScale = 40.0f;
    t.resolution = 257;
    t.layers = {TerrainLayer::builtin("grass"), TerrainLayer::builtin("rock", 6.0f), TerrainLayer::builtin("dirt"), TerrainLayer::builtin("sand")};
    t.path = freeTerrainPath(ed, w);
    // A little above zero, so the Lower brush has somewhere to go.
    TerrainData& data = t.ensureData();
    std::vector<float> heights(data.fullRect().count(), 4.0f);
    data.setHeights(data.fullRect(), heights);
    w.get<Transform>(e).position.y = -4.0f;
    historyFor(t.path, t.data);
    ed.select(e);
    ed.markDirty();
    tools().tool.panelOpen = true;
    return e;
}

bool beginTerrainStroke(Editor& ed, Entity terrain) {
    endTerrainStroke(ed);
    World& w = ed.world();
    if (ed.playing() || !validTerrain(w, terrain)) return false;
    Terrain& t = w.get<Terrain>(terrain);
    t.ensureData();
    ensurePath(ed, w, t);
    Stroke& s = tools().stroke;
    s = Stroke{};
    s.active = true;
    s.terrain = terrain;
    s.data = t.data;
    s.mode = tools().tool.mode;
    s.label = std::string("Terrain ") + terrainBrushName(s.mode);
    s.seed = ++tools().seed;
    s.whole = s.data->capture(s.data->fullRect());
    s.flattenTarget = tools().tool.flattenHeight;
    s.hasFlattenTarget = tools().tool.flattenPicked;
    s.data->beginEdit(); // the collision shape waits for the end of the stroke
    return true;
}

void terrainStrokeDab(Editor& ed, const vec3& worldPoint, float dt, bool invert) {
    Stroke& s = tools().stroke;
    if (!s.active || !validTerrain(ed.world(), s.terrain)) return;
    const vec3 o = terrain::origin(ed.world(), s.terrain);
    const vec2 local(worldPoint.x - o.x, worldPoint.z - o.z);
    if (!s.hasFlattenTarget) {
        s.flattenTarget = s.data->height(local.x, local.y);
        s.hasFlattenTarget = true;
    }
    applyDab(ed, s, local, std::clamp(dt, 0.0f, 0.1f), invert);
}

void endTerrainStroke(Editor& ed) {
    Stroke& s = tools().stroke;
    if (!s.active) return;
    s.active = false;
    s.data->endEdit();
    if (s.recorded && !s.touched.empty()) {
        World& w = ed.world();
        const std::string path = validTerrain(w, s.terrain) ? w.get<Terrain>(s.terrain).path : std::string();
        if (!path.empty()) {
            TerrainRegion after = s.data->capture(s.touched);
            TerrainRegion before = cutRegion(s.whole, after);
            commitState(historyFor(path, s.data), std::move(before), std::move(after));
        }
        ed.endUndoMerge();
    }
    s = Stroke{};
}

bool terrainStrokeActive() { return tools().stroke.active; }

bool editTerrain(Editor& ed, Entity terrain, const std::string& label, const std::function<void(Terrain&, TerrainData&)>& fn) {
    endTerrainStroke(ed);
    World& w = ed.world();
    if (ed.playing() || !validTerrain(w, terrain) || !fn) return false;
    {
        Terrain& t = w.get<Terrain>(terrain);
        t.ensureData();
        ensurePath(ed, w, t);
    }
    ed.recordUndo(label);
    Terrain& t = w.get<Terrain>(terrain);
    std::shared_ptr<TerrainData> data = t.data;
    TerrainHistory& h = historyFor(t.path, data);
    TerrainRegion before = data->capture(data->fullRect());
    fn(t, *data);
    commitState(h, std::move(before), data->capture(data->fullRect()));
    ed.markDirty();
    return true;
}

bool importTerrainHeightmap(Editor& ed, Entity terrain, const std::string& fullPath) {
    // Decode first: a file that isn't an image should not leave an undo step.
    World& w = ed.world();
    if (!validTerrain(w, terrain)) return false;
    TerrainData probe(33, vec2(1.0f), 1.0f);
    if (!probe.importHeightmapFile(fullPath)) {
        ed.notify("Could not read the heightmap " + fs::path(fullPath).filename().string(), NotifyKind::Error);
        return false;
    }
    bool ok = false;
    editTerrain(ed, terrain, "Import Heightmap", [&](Terrain&, TerrainData& data) { ok = data.importHeightmapFile(fullPath); });
    if (ok) ed.notify("Imported " + fs::path(fullPath).filename().string(), NotifyKind::Success);
    return ok;
}

bool saveTerrains(Editor& ed, World& world) {
    bool ok = true;
    for (auto [e, t] : world.view<Terrain>().each()) {
        if (world.pendingDestroy(e) || !t.data) continue;
        ensurePath(ed, world, t);
        const std::string full = assets::path(t.path);
        TerrainHistory* h = findHistory(t.path, t.data);
        std::error_code ec;
        const bool onDisk = fs::exists(full, ec);
        // Unchanged since it was loaded or last saved: leave the file alone.
        if (onDisk && (!h || h->saved == h->current)) continue;
        if (onDisk && h && h->saved < 0 && h->current == 0) {
            h->saved = 0;
            continue;
        }
        fs::create_directories(fs::path(full).parent_path(), ec);
        if (t.save()) {
            historyFor(t.path, t.data).saved = historyFor(t.path, t.data).current;
            SD_INFO("Saved terrain {}", full);
        } else {
            ok = false;
            SD_ERROR("Could not save terrain {}", full);
            ed.notify("Could not save the terrain file " + t.path, NotifyKind::Error);
        }
    }
    return ok;
}

void updateTerrainTools(Editor& ed) {
    TerrainToolState& tool = tools().tool;
    if (ed.playing() && tool.active) setTerrainToolActive(ed, false);
    drawPanel(ed);
}

bool terrainToolViewport(Editor& ed, const Ray& ray, bool canPaint) {
    ToolsState& st = tools();
    TerrainToolState& tool = st.tool;
    if (!tool.active || ed.playing()) {
        endTerrainStroke(ed);
        tool.hasCursor = false;
        return false;
    }
    World& w = ed.world();
    const ImGuiIO& io = ImGui::GetIO();
    // The brush on the ground: on the stroke's terrain while one is painted, else the nearest.
    tool.hasCursor = false;
    if (st.stroke.active && validTerrain(w, st.stroke.terrain)) {
        const vec3 o = terrain::origin(w, st.stroke.terrain);
        float distance = 0.0f;
        if (st.stroke.data->raycast(Ray{ray.origin - o, ray.direction}, 10000.0f, distance)) {
            tool.hasCursor = true;
            tool.cursor = ray.origin + ray.direction * distance;
            tool.cursorTerrain = st.stroke.terrain;
        }
    } else if (canPaint || st.stroke.active) {
        if (const terrain::TerrainHit hit = terrain::raycast(w, ray, 10000.0f)) {
            tool.hasCursor = true;
            tool.cursor = hit.point;
            tool.cursorTerrain = hit.entity;
        }
    }
    if (canPaint && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket, true)) tool.radius = std::max(0.5f, tool.radius / 1.15f);
        if (ImGui::IsKeyPressed(ImGuiKey_RightBracket, true)) tool.radius = std::min(200.0f, tool.radius * 1.15f);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            setTerrainToolActive(ed, false);
            return true; // this Esc is the tool's
        }
    }
    if (canPaint && tool.hasCursor && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (tool.mode == TerrainBrushMode::Flatten && io.KeyCtrl) {
            // Pick the height to flatten to.
            const vec3 o = terrain::origin(w, tool.cursorTerrain);
            tool.flattenHeight = tool.cursor.y - o.y;
            tool.flattenPicked = true;
        } else {
            beginTerrainStroke(ed, tool.cursorTerrain);
        }
    }
    if (st.stroke.active) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) endTerrainStroke(ed);
        else if (tool.hasCursor) terrainStrokeDab(ed, tool.cursor, io.DeltaTime, io.KeyShift);
    }
    return true;
}

void terrainToolWheel(Editor& ed) {
    TerrainToolState& tool = tools().tool;
    ImGuiIO& io = ImGui::GetIO();
    if (!tool.active || ed.playing() || io.MouseWheel == 0.0f || !(io.KeyCtrl || io.KeyShift)) return;
    if (io.KeyCtrl) tool.radius = std::clamp(tool.radius * std::pow(1.12f, io.MouseWheel), 0.5f, 200.0f);
    else tool.strength = std::clamp(tool.strength + io.MouseWheel * 0.05f, 0.01f, 1.0f);
    io.MouseWheel = 0.0f; // not a zoom
}

void drawTerrainToolOverlay(Editor& ed, ImDrawList* dl, const GizmoProjector& pj) {
    const TerrainToolState& tool = tools().tool;
    if (!tool.active || !tool.hasCursor || ed.playing()) return;
    World& w = ed.world();
    if (!validTerrain(w, tool.cursorTerrain)) return;
    const TerrainData* data = w.get<Terrain>(tool.cursorTerrain).dataIfAny();
    if (!data) return;
    const vec3 o = terrain::origin(w, tool.cursorTerrain);
    const float s = uiScale();
    const bool erase = tool.mode == TerrainBrushMode::EraseFoliage || tool.mode == TerrainBrushMode::Lower;
    const ImU32 outer = erase ? IM_COL32(255, 140, 110, 235) : IM_COL32(255, 226, 122, 235);
    const ImU32 inner = erase ? IM_COL32(255, 140, 110, 110) : IM_COL32(255, 226, 122, 110);
    // The circle follows the ground; the inner one marks where the falloff starts.
    auto ring = [&](float radius, ImU32 color, float thickness) {
        constexpr int kSegments = 64;
        vec3 prev{0.0f};
        for (int i = 0; i <= kSegments; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(kSegments) * 6.2831853f;
            vec3 p = tool.cursor + vec3(std::cos(a), 0.0f, std::sin(a)) * radius;
            p.y = o.y + data->height(p.x - o.x, p.z - o.z) + 0.05f;
            if (i > 0) pj.line(prev, p, color, thickness);
            prev = p;
        }
    };
    ring(tool.radius, outer, 2.0f * s);
    if (tool.falloff > 0.02f && tool.falloff < 0.98f) ring(tool.radius * (1.0f - tool.falloff), inner, 1.0f * s);
    pj.line(tool.cursor, tool.cursor + vec3(0.0f, std::max(0.5f, tool.radius * 0.15f), 0.0f), outer, 1.5f * s);
    ImVec2 at;
    if (pj.project(tool.cursor, at)) {
        char text[96];
        std::snprintf(text, sizeof(text), "%s  r %.1f m  %.0f%%", terrainBrushName(tool.mode), static_cast<double>(tool.radius), static_cast<double>(tool.strength * 100.0f));
        const ImVec2 ts = ImGui::CalcTextSize(text);
        const ImVec2 tl(at.x + 16.0f * s, at.y + 14.0f * s);
        dl->AddRectFilled(tl, ImVec2(tl.x + ts.x + 8.0f * s, tl.y + ts.y + 4.0f * s), IM_COL32(12, 14, 18, 190), 3.0f * s);
        dl->AddText(ImVec2(tl.x + 4.0f * s, tl.y + 2.0f * s), IM_COL32(255, 236, 170, 255), text);
    }
}

void drawTerrainToolbarButton(Editor& ed) {
    const TerrainToolState& tool = tools().tool;
    const std::string label = tool.active ? std::string(ICON_FA_MOUNTAIN "  ") + terrainBrushName(tool.mode) + "###terrainTool" : std::string(ICON_FA_MOUNTAIN "###terrainTool");
    if (overlayToggle(label.c_str(), tool.active,
                      "Terrain tool: paint on the terrain with the left mouse button\n[ ] or Ctrl+wheel: radius. Shift+wheel: strength. Esc: leave"))
        setTerrainToolActive(ed, !tool.active);
}

void registerTerrainCommands(CommandRegistry& r) {
    r.add({.id = "entity.create.terrain", .label = "Create Terrain", .category = "Entity", .icon = ICON_FA_MOUNTAIN,
           .run = [](Editor& ed) { createTerrain(ed); }, .enabled = [](Editor& ed) { return !ed.playing(); }});
    r.add({.id = "terrain.tool", .label = "Terrain Tool", .category = "Terrain", .icon = ICON_FA_MOUNTAIN,
           .run = [](Editor& ed) { setTerrainToolActive(ed, !terrainTool().active); },
           .enabled = [](Editor& ed) { return !ed.playing(); }, .checked = [](Editor&) { return terrainTool().active; }});
    r.add({.id = "window.terrain", .label = "Show Terrain Panel", .category = "Window", .icon = ICON_FA_MOUNTAIN,
           .run = [](Editor&) {
               terrainTool().panelOpen = true;
               tools().focusPanel = true;
           },
           .checked = [](Editor&) { return terrainTool().panelOpen; }});
    r.add({.id = "terrain.save", .label = "Save Terrain Files", .category = "Terrain", .icon = ICON_FA_FLOPPY_DISK,
           .run = [](Editor& ed) {
               if (saveTerrains(ed, ed.world())) ed.notify("Terrain saved", NotifyKind::Success);
           },
           .enabled = [](Editor& ed) { return !ed.playing(); }});
    struct Brush {
        TerrainBrushMode mode;
        const char* id;
    };
    static const Brush kBrushes[] = {{TerrainBrushMode::Raise, "raise"},   {TerrainBrushMode::Lower, "lower"}, {TerrainBrushMode::Smooth, "smooth"},
                                     {TerrainBrushMode::Flatten, "flatten"}, {TerrainBrushMode::Noise, "noise"}, {TerrainBrushMode::Paint, "paint"},
                                     {TerrainBrushMode::PlaceFoliage, "foliage"}, {TerrainBrushMode::EraseFoliage, "eraseFoliage"}};
    for (const Brush& b : kBrushes) {
        const TerrainBrushMode mode = b.mode;
        r.add({.id = std::string("terrain.brush.") + b.id, .label = std::string("Terrain Brush: ") + terrainBrushName(mode), .category = "Terrain",
               .icon = brushIcon(mode),
               .run = [mode](Editor& ed) {
                   terrainTool().mode = mode;
                   setTerrainToolActive(ed, true);
               },
               .enabled = [](Editor& ed) { return !ed.playing(); },
               .checked = [mode](Editor&) { return terrainTool().active && terrainTool().mode == mode; }});
    }
}

void shutdownTerrainTools() {
    ToolsState& st = tools();
    st.stroke = Stroke{};
    st.histories.clear();
    st.historyBytes = 0;
    st.tool.active = false;
    terrain::setDataSource({});
}

void terrainSnapshotTags(World& world, Json& snapshot) {
    Json tags = Json::object();
    for (auto [e, t] : world.view<Terrain>().each()) {
        if (world.pendingDestroy(e) || t.path.empty()) continue;
        if (const TerrainHistory* h = findHistory(t.path, t.data)) tags[t.path] = h->current;
    }
    if (!tags.empty()) snapshot["terrain"] = std::move(tags);
}

TerrainRestoreScope::TerrainRestoreScope(World& world) {
    // A stroke in progress cannot survive the world being replaced.
    Stroke& s = tools().stroke;
    if (s.active) {
        s.data->endEdit();
        s = Stroke{};
    }
    for (auto [e, t] : world.view<Terrain>().each()) {
        (void)e;
        if (!t.path.empty() && t.data) m_keep.emplace(t.path, t.data);
    }
    // The world's own data first; then what the tool remembers of a terrain that is not in
    // the world right now (redo of its creation); else the file.
    terrain::setDataSource([this](const Terrain& t) -> std::shared_ptr<TerrainData> {
        if (auto it = m_keep.find(t.path); it != m_keep.end()) return it->second;
        if (auto it = tools().histories.find(t.path); it != tools().histories.end()) return it->second.data;
        return nullptr;
    });
}

TerrainRestoreScope::~TerrainRestoreScope() { terrain::setDataSource({}); }

void TerrainRestoreScope::apply(World& world, const Json& snapshot) {
    terrain::setDataSource({});
    const auto tags = snapshot.find("terrain");
    for (auto [e, t] : world.view<Terrain>().each()) {
        (void)e;
        if (t.path.empty() || !t.data) continue;
        TerrainHistory* h = findHistory(t.path, t.data);
        if (!h) continue;
        // A snapshot from before the terrain was first edited names no state: that was state 0.
        int target = 0;
        if (tags != snapshot.end() && tags->is_object())
            if (auto it = tags->find(t.path); it != tags->end() && it->is_number_integer()) target = it->get<int>();
        walkTo(*h, target);
        t.ensureData();
    }
}

TerrainPlayScope::TerrainPlayScope(World& editWorld) {
    auto copies = std::make_shared<std::unordered_map<std::string, std::shared_ptr<TerrainData>>>();
    for (auto [e, t] : editWorld.view<Terrain>().each()) {
        (void)e;
        if (!t.path.empty() && t.data) copies->emplace(t.path, t.data);
    }
    // A copy each: the game may sculpt its terrain without touching the scene being edited.
    terrain::setDataSource([copies](const Terrain& t) -> std::shared_ptr<TerrainData> {
        if (auto it = copies->find(t.path); it != copies->end()) return std::make_shared<TerrainData>(*it->second);
        return nullptr;
    });
}

TerrainPlayScope::~TerrainPlayScope() { terrain::setDataSource({}); }

} // namespace sd::editor
