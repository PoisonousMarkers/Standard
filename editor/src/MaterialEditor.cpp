// Material editor: see MaterialEditor.h.
#include "MaterialEditor.h"
#include "Theme.h"
#include "Thumbnails.h"
#include <nlohmann/json.hpp>
#include <imgui.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <unordered_map>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

ImTextureRef textureRef(const Texture* tex) {
    return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex->handle())));
}

std::string fileNameOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// --- Live previews ------------------------------------------------------------------------

struct PreviewEntry {
    std::string signature; // of the material last rendered
    TextureRef texture;
    double renderedAt = -1.0;
};
std::unordered_map<std::string, PreviewEntry> g_previews;
struct Retired {
    TextureRef texture;
    int frame;
};
std::vector<Retired> g_retired; // replaced previews a draw list of this frame may still use
u64 g_renders = 0;
int g_renderFrame = -1, g_rendersThisFrame = 0;

// Everything that changes how the material looks.
std::string signature(const Material& m) {
    char b[512];
    std::snprintf(b, sizeof(b), "%g %g %g %g|%g %g %g %g|%d|%g %g %g %g|%g %g %g %g %g %g %g|%p %p %p %p %p", m.color.r, m.color.g, m.color.b,
                  m.color.a, m.emissive.r, m.emissive.g, m.emissive.b, m.emissiveIntensity, m.unlit ? 1 : 0, m.metallic, m.roughness,
                  m.normalScale, m.occlusionStrength, m.antiTiling, m.macroVariation, m.detailScale, m.detailStrength, m.wetness, m.puddles,
                  m.puddleScale, static_cast<const void*>(m.albedo.get()), static_cast<const void*>(m.normalMap.get()),
                  static_cast<const void*>(m.metallicRoughness.get()), static_cast<const void*>(m.occlusion.get()),
                  static_cast<const void*>(m.emissiveMap.get()));
    return b;
}

// --- Asset JSON ------------------------------------------------------------------------------

Json materialJson(Editor& ed, const Material& m) {
    const ComponentInfo* info = components().find<MeshRenderer>();
    MeshRenderer mr;
    mr.material = m;
    Json j = Json::object();
    info->toJson(&mr, j, ed.serializeContext());
    j.erase("Mesh");
    j.erase("Visible");
    return j;
}

// Project image files (relative), for the texture slots' pickers; rescanned every few seconds.
const std::vector<std::string>& projectFiles(Editor& ed, AssetKind kind) {
    struct Scan {
        std::vector<std::string> files;
        double at = -10.0;
        std::string project;
    };
    static std::unordered_map<int, Scan> scans;
    Scan& scan = scans[static_cast<int>(kind)];
    if (nowSeconds() - scan.at < 3.0 && scan.project == ed.projectDir()) return scan.files;
    scan.at = nowSeconds();
    scan.project = ed.projectDir();
    scan.files.clear();
    std::error_code ec;
    for (fs::recursive_directory_iterator it(ed.projectDir(), fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name[0] == '.') {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(ec) && assetKind(name) == kind) scan.files.push_back(ed.assetRelative(it->path().generic_string()));
    }
    std::sort(scan.files.begin(), scan.files.end());
    return scan.files;
}

// --- Inspector ---------------------------------------------------------------------------------

const char* mapLabel(const MaterialMap& map) {
    const std::string key = map.key;
    if (key == "Albedo Map") return "Albedo";
    if (key == "Normal Map") return "Normal";
    if (key == "Metal Rough Map") return "Metal / Rough";
    if (key == "Occlusion Map") return "Occlusion";
    if (key == "Emissive Map") return "Emissive";
    return map.key;
}

const char* mapTooltip(const MaterialMap& map) {
    const std::string key = map.key;
    if (key == "Albedo Map") return "Colour texture (sRGB), multiplied with the base colour";
    if (key == "Normal Map") return "Tangent-space normal map, OpenGL (+Y) convention";
    if (key == "Metal Rough Map") return "glTF packing: G = roughness, B = metallic";
    if (key == "Occlusion Map") return "Baked ambient occlusion in R";
    if (key == "Emissive Map") return "Emission texture (sRGB), multiplied with the emissive colour";
    return "";
}

bool beginRows(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6.5f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

void rowLabel(const char* name, const char* tip = nullptr) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    if (tip && *tip) ImGui::SetItemTooltip("%s", tip);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
}

// One value: the widget edits a copy; a change is applied to every target (one undo step per
// interaction: drags merge).
template <typename T, typename Widget, typename Set>
void matValue(Editor& ed, const std::vector<Entity>& targets, const std::string& key, const char* name, T value, Widget&& widget, Set&& set) {
    if (widget(value))
        editMaterials(ed, targets, std::string("Edit Material.") + name, key + "/mat/" + name, [&](Material& m) { set(m, value); });
    if (ImGui::IsItemDeactivated()) ed.endUndoMerge();
}

void setMap(Editor& ed, const std::vector<Entity>& targets, const MaterialMap& map, const std::string& rel) {
    TextureRef tex = rel.empty() ? nullptr : ed.app().renderer().loadTexture(rel, map.srgb);
    if (!rel.empty() && !tex) {
        ed.notify("Could not load the texture " + rel, NotifyKind::Error);
        return;
    }
    editMaterials(ed, targets, std::string(rel.empty() ? "Clear " : "Set ") + map.key, {}, [&](Material& m) { m.*map.member = tex; });
}

// A texture slot: thumbnail (click for a list of the project's images), file name, clear
// button; drop an image from the Assets panel on it.
void textureSlot(Editor& ed, const std::vector<Entity>& targets, const Material& m, const MaterialMap& map) {
    const bool icons = theme::fonts().icons;
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const TextureRef& tex = m.*map.member;
    const std::string path = tex ? tex->path() : std::string();
    const float thumb = std::round(34.0f * s);
    ImGui::PushID(map.key);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##thumb", ImVec2(thumb, thumb));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + thumb, p.y + thumb), ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 4.0f * s);
    Texture* preview = !path.empty() ? ed.thumbnails().get(ed.assetAbsolute(path)) : nullptr;
    if (preview) dl->AddImageRounded(textureRef(preview), ImVec2(p.x + 2.0f * s, p.y + 2.0f * s), ImVec2(p.x + thumb - 2.0f * s, p.y + thumb - 2.0f * s),
                                     ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 3.0f * s);
    else if (icons) {
        const ImVec2 ts = ImGui::CalcTextSize(ICON_FA_IMAGE);
        dl->AddText(ImVec2(p.x + (thumb - ts.x) * 0.5f, p.y + (thumb - ts.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), ICON_FA_IMAGE);
    }
    dl->AddRect(p, ImVec2(p.x + thumb, p.y + thumb), ImGui::GetColorU32(ImGuiCol_Border), 4.0f * s);
    ImGui::SetItemTooltip("%s\n%s\nClick to pick an image, or drop one from the Assets panel", mapTooltip(map),
                          path.empty() ? "(none)" : path.c_str());
    if (clicked) ImGui::OpenPopup("pick");
    bool dropped = false;
    std::string droppedPath;
    auto dropTarget = [&] {
        if (!ImGui::BeginDragDropTarget()) return;
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(kAssetPayload, ImGuiDragDropFlags_AcceptBeforeDelivery)) {
            const std::string rel(static_cast<const char*>(pl->Data));
            if (assetKind(rel) != AssetKind::Texture) ImGui::SetTooltip("Only images go here");
            else if (pl->IsDelivery()) {
                dropped = true;
                droppedPath = rel;
            }
        }
        ImGui::EndDragDropTarget();
    };
    dropTarget();
    ImGui::SameLine(0.0f, 6.0f * s);
    ImGui::BeginGroup();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (thumb - ImGui::GetTextLineHeight() * 2.0f - ImGui::GetStyle().ItemSpacing.y) * 0.5f);
    ImGui::TextUnformatted(path.empty() ? "(none)" : fileNameOf(path).c_str());
    ImGui::TextDisabled("%s", path.empty() ? (map.srgb ? "colour" : "data") : tex ? (std::to_string(tex->width()) + " x " + std::to_string(tex->height())).c_str() : "");
    ImGui::EndGroup();
    dropTarget();
    if (!path.empty()) {
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (thumb - ImGui::GetFrameHeight()) * 0.5f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        if (ImGui::Button(icons ? ICON_FA_XMARK "##clear" : "x##clear", ImVec2(ImGui::GetFrameHeight(), 0.0f))) setMap(ed, targets, map, {});
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Remove the texture");
    }
    if (ImGui::BeginPopup("pick")) {
        if (ImGui::Selectable("(none)", path.empty()) && !path.empty()) setMap(ed, targets, map, {});
        const std::vector<std::string>& images = projectFiles(ed, AssetKind::Texture);
        for (const std::string& f : images)
            if (ImGui::Selectable(f.c_str(), f == path) && f != path) setMap(ed, targets, map, f);
        if (images.empty()) ImGui::TextDisabled("No images in the project");
        ImGui::EndPopup();
    }
    if (dropped) setMap(ed, targets, map, droppedPath);
    ImGui::PopID();
}

void drawMaterialRow(Editor& ed, const std::vector<Entity>& targets, void* component) {
    MeshRenderer& mr = *static_cast<MeshRenderer*>(component);
    const Material& m = mr.material;
    const bool icons = theme::fonts().icons;
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const std::string key = std::to_string(static_cast<u32>(entt::to_integral(targets.front())));

    // Preview sphere (drop a material asset on it to apply that asset), with the main values beside it.
    const float pv = std::round(92.0f * s);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##preview", ImVec2(pv, pv));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // A checkerboard shows through transparent materials.
    const float cell = pv / 8.0f;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
            dl->AddRectFilled(ImVec2(p.x + cell * x, p.y + cell * y), ImVec2(p.x + cell * (x + 1), p.y + cell * (y + 1)),
                              (x + y) % 2 ? IM_COL32(58, 61, 68, 255) : IM_COL32(44, 46, 52, 255));
    if (Texture* tex = materialPreview(ed, key, m)) dl->AddImage(textureRef(tex), p, ImVec2(p.x + pv, p.y + pv));
    dl->AddRect(p, ImVec2(p.x + pv, p.y + pv), ImGui::GetColorU32(ImGuiCol_Border), 4.0f * s);
    ImGui::SetItemTooltip("Live preview. Drop a material asset (.material.json) here to apply it.");
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(kAssetPayload, ImGuiDragDropFlags_AcceptBeforeDelivery)) {
            const std::string rel(static_cast<const char*>(pl->Data));
            if (assetKind(rel) != AssetKind::Material) ImGui::SetTooltip("Drop a material asset here");
            else if (pl->IsDelivery()) applyMaterialAsset(ed, targets, rel);
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::SameLine(0.0f, 8.0f * s);
    ImGui::BeginGroup();
    if (beginRows("##main")) {
        rowLabel("Base Colour", "Albedo for dielectrics, reflectance (F0) for metals; alpha < 1 is transparent");
        matValue(ed, targets, key, "Color", m.color,
                 [](vec4& v) { return ImGui::ColorEdit4("##color", &v.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf); },
                 [](Material& t, const vec4& v) { t.color = v; });
        rowLabel("Metallic", "0 dielectric .. 1 metal");
        matValue(ed, targets, key, "Metallic", m.metallic,
                 [](float& v) { return ImGui::SliderFloat("##metallic", &v, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp); },
                 [](Material& t, float v) { t.metallic = v; });
        rowLabel("Roughness", "0 mirror .. 1 matte");
        matValue(ed, targets, key, "Roughness", m.roughness,
                 [](float& v) { return ImGui::SliderFloat("##roughness", &v, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp); },
                 [](Material& t, float v) { t.roughness = v; });
        ImGui::EndTable();
    }
    // Quick presets for the common looks.
    struct Preset {
        const char* name;
        float metallic, roughness;
    };
    static const Preset presets[] = {{"Matte", 0.0f, 0.9f}, {"Plastic", 0.0f, 0.4f}, {"Metal", 1.0f, 0.3f}, {"Mirror", 1.0f, 0.02f}};
    for (const Preset& pr : presets) {
        if (&pr != presets) ImGui::SameLine(0.0f, 3.0f * s);
        if (ImGui::SmallButton(pr.name))
            editMaterials(ed, targets, std::string("Material preset ") + pr.name, {}, [&](Material& t) {
                t.metallic = pr.metallic;
                t.roughness = pr.roughness;
            });
        ImGui::SetItemTooltip("Metallic %.2g, roughness %.2g", pr.metallic, pr.roughness);
    }
    ImGui::EndGroup();

    // Emission and textures fold away (open by default when they are in use).
    auto section = [&](const char* title, const char* id, bool used, const std::string& summary) {
        ImGui::SetNextItemOpen(used, ImGuiCond_Once);
        const std::string label = std::string(title) + "###" + id;
        const bool open = ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen);
        if (!summary.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", summary.c_str());
        }
        return open;
    };
    const bool emits = (m.emissive.r + m.emissive.g + m.emissive.b) * m.emissiveIntensity > 0.0f;
    if (section("Emission", "emission", emits, emits ? "" : "none") && beginRows("##emission")) {
        rowLabel("Colour", "Emitted light (sRGB); bloom picks up bright values");
        matValue(ed, targets, key, "Emissive", m.emissive,
                 [](vec3& v) { return ImGui::ColorEdit3("##emissive", &v.x, ImGuiColorEditFlags_Float); },
                 [](Material& t, const vec3& v) { t.emissive = v; });
        rowLabel("Intensity", "HDR multiplier (flames: 4-20)");
        matValue(ed, targets, key, "Emissive Intensity", m.emissiveIntensity,
                 [](float& v) { return ImGui::DragFloat("##intensity", &v, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp); },
                 [](Material& t, float v) { t.emissiveIntensity = v; });
        ImGui::EndTable();
    }

    // Texture maps.
    int maps = 0;
    for (const MaterialMap& map : materialMaps()) maps += (m.*map.member) ? 1 : 0;
    if (section("Textures", "textures", maps > 0, maps == 0 ? "none" : std::to_string(maps) + (maps == 1 ? " map" : " maps")) &&
        beginRows("##maps")) {
        for (const MaterialMap& map : materialMaps()) {
            rowLabel(mapLabel(map), mapTooltip(map));
            textureSlot(ed, targets, m, map);
        }
        ImGui::EndTable();
    }

    // Options.
    ImGui::Spacing();
    bool castShadows = m.castShadows, unlit = m.unlit;
    if (ImGui::Checkbox("Cast Shadows", &castShadows))
        editMaterials(ed, targets, "Edit Material.Cast Shadows", {}, [&](Material& t) { t.castShadows = castShadows; });
    ImGui::SameLine(0.0f, 16.0f * s);
    if (ImGui::Checkbox("Unlit", &unlit)) editMaterials(ed, targets, "Edit Material.Unlit", {}, [&](Material& t) { t.unlit = unlit; });
    ImGui::SetItemTooltip("Colour and emission only, no lighting");

    // Material assets.
    if (ImGui::Button(icons ? ICON_FA_FLOPPY_DISK "  Save as Asset..." : "Save as Asset...")) {
        const std::string rel = createMaterialAsset(ed, {}, ed.entityLabel(targets.front()), &m);
        if (!rel.empty()) {
            ed.revealAsset(rel);
            ed.notify("Saved " + rel, NotifyKind::Success);
        }
    }
    ImGui::SetItemTooltip("Write these values to materials/<name>.material.json (apply it to other renderers later)");
    ImGui::SameLine(0.0f, 4.0f * s);
    if (ImGui::Button(icons ? ICON_FA_FOLDER_OPEN "  Apply Asset" : "Apply Asset")) ImGui::OpenPopup("apply_material");
    ImGui::SetItemTooltip("Copy the values of a material asset into this material (or drop one on the preview)");
    if (ImGui::BeginPopup("apply_material")) {
        const std::vector<std::string>& files = projectFiles(ed, AssetKind::Material);
        for (const std::string& f : files) {
            ImGui::PushID(f.c_str());
            Texture* thumb = ed.thumbnails().get(ed.assetAbsolute(f));
            const float h = ImGui::GetTextLineHeight() * 1.6f;
            if (ImGui::Selectable("##item", false, 0, ImVec2(0.0f, h))) applyMaterialAsset(ed, targets, f);
            ImGui::SameLine(0.0f, 0.0f);
            if (thumb) ImGui::Image(textureRef(thumb), ImVec2(h, h));
            else ImGui::Dummy(ImVec2(h, h));
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(f.c_str());
            ImGui::PopID();
        }
        if (files.empty()) ImGui::TextDisabled("No material assets yet: use Save as Asset");
        ImGui::EndPopup();
    }
}

} // namespace

void editMaterials(Editor& ed, const std::vector<Entity>& targets, const std::string& label, const std::string& mergeKey,
                   const std::function<void(Material&)>& change) {
    World& w = ed.world();
    ed.recordUndo(label, mergeKey);
    for (Entity e : targets)
        if (MeshRenderer* mr = w.tryGet<MeshRenderer>(e)) change(mr->material);
    ed.markDirty();
}

bool saveMaterialAsset(Editor& ed, const Material& material, const std::string& path) {
    const std::string abs = ed.assetAbsolute(path);
    std::ofstream out(abs, std::ios::binary);
    if (!out || !(out << materialJson(ed, material).dump(2) << "\n")) {
        SD_ERROR("Could not write the material {}", abs);
        return false;
    }
    return true;
}

bool loadMaterialAsset(Editor& ed, const std::string& path, Material& out) {
    std::ifstream in(ed.assetAbsolute(path), std::ios::binary);
    if (!in) return false;
    const Json j = Json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        SD_WARN("Material {}: not a JSON object", path);
        return false;
    }
    const ComponentInfo* info = components().find<MeshRenderer>();
    MeshRenderer mr;
    try {
        info->fromJson(&mr, j, ed.serializeContext());
    } catch (const std::exception& ex) {
        SD_WARN("Material {}: {}", path, ex.what());
        return false;
    }
    out = mr.material;
    return true;
}

bool applyMaterialAsset(Editor& ed, const std::vector<Entity>& targets, const std::string& path) {
    Material m;
    if (!loadMaterialAsset(ed, path, m)) {
        ed.notify("Could not read the material " + path, NotifyKind::Error);
        return false;
    }
    bool any = false;
    for (Entity e : targets) any = any || ed.world().has<MeshRenderer>(e);
    if (!any) {
        ed.notify("Select an entity with a MeshRenderer to apply a material", NotifyKind::Warning);
        return false;
    }
    editMaterials(ed, targets, "Apply material " + fileNameOf(path), {}, [&](Material& t) { t = m; });
    return true;
}

std::string createMaterialAsset(Editor& ed, const std::string& folder, const std::string& name, const Material* from) {
    std::string dir = folder.empty() ? ed.projectDir() + "materials" : ed.assetAbsolute(folder);
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::string stem;
    for (char c : name) stem += (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') ? '_' : c;
    if (stem.empty()) stem = "New Material";
    std::string path;
    for (int i = 0; i < 1000; ++i) {
        path = dir + "/" + stem + (i ? " " + std::to_string(i) : std::string()) + kMaterialExtension;
        if (!fs::exists(path, ec)) break;
    }
    Material m;
    if (from) m = *from;
    if (!saveMaterialAsset(ed, m, path)) {
        ed.notify("Could not write " + path, NotifyKind::Error);
        return {};
    }
    return ed.assetRelative(fs::path(path).generic_string());
}

Texture* materialPreview(Editor& ed, const std::string& key, const Material& material) {
    const int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : 0;
    g_retired.erase(std::remove_if(g_retired.begin(), g_retired.end(), [&](const Retired& r) { return r.frame + 3 <= frame; }), g_retired.end());
    if (frame != g_renderFrame) {
        g_renderFrame = frame;
        g_rendersThisFrame = 0;
    }
    if (g_previews.size() > 256 && !g_previews.count(key)) { // bounded: forget them all, the visible ones come back
        for (auto& [k, e] : g_previews)
            if (e.texture) g_retired.push_back({std::move(e.texture), frame});
        g_previews.clear();
    }
    PreviewEntry& entry = g_previews[key];
    const std::string sig = signature(material);
    const double now = nowSeconds();
    // Throttled: at most every kPreviewInterval per preview while a value is dragged, and a
    // couple of renders per frame in all.
    if (sig != entry.signature && (now - entry.renderedAt >= kPreviewInterval || !entry.texture) && g_rendersThisFrame < 2) {
        const Image image = ed.thumbnails().renderMaterial(material, 128);
        ++g_rendersThisFrame;
        ++g_renders;
        entry.signature = sig;
        entry.renderedAt = now;
        if (entry.texture) g_retired.push_back({std::move(entry.texture), frame});
        entry.texture = image.width > 0 ? ed.app().renderer().createTexture(image, false, false) : nullptr;
    }
    return entry.texture.get();
}

u64 materialPreviewRenders() { return g_renders; }

void clearMaterialPreviews() {
    g_previews.clear();
    g_retired.clear();
}

void drawModelMaterials(Editor& ed, const Model& model) {
    if (model.parts.empty()) return;
    char title[64];
    std::snprintf(title, sizeof(title), "Materials (%zu)###model_materials", model.parts.size());
    if (!ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_SpanAvailWidth)) return;
    ImGui::TextDisabled("From the model file (read-only); Tint multiplies the colour.");
    const float h = std::round(ImGui::GetTextLineHeight() * 2.2f);
    for (size_t i = 0; i < model.parts.size(); ++i) {
        const ModelPart& part = model.parts[i];
        const Material& m = part.material;
        ImGui::PushID(static_cast<int>(i));
        if (Texture* tex = materialPreview(ed, model.name + "#" + std::to_string(i), m)) ImGui::Image(textureRef(tex), ImVec2(h, h));
        else ImGui::Dummy(ImVec2(h, h));
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextUnformatted(part.name.empty() ? "(unnamed part)" : part.name.c_str());
        int maps = 0;
        for (const MaterialMap& map : materialMaps()) maps += (m.*map.member) ? 1 : 0;
        ImGui::TextDisabled("metallic %.2f  roughness %.2f  %d map%s", m.metallic, m.roughness, maps, maps == 1 ? "" : "s");
        ImGui::EndGroup();
        ImGui::PopID();
    }
    ImGui::TreePop();
}

void registerMaterialInspector() {
    std::vector<std::string> fields{"Color", "Metallic", "Roughness", "Emissive", "Emissive Intensity", "Cast Shadows", "Unlit"};
    for (const MaterialMap& map : materialMaps()) fields.push_back(map.key);
    registerFieldGroupWidget("MeshRenderer", {.label = "Material",
                                              .tooltip = "This renderer's material (each MeshRenderer has its own; material assets copy values in)",
                                              .fields = fields,
                                              .draw = drawMaterialRow});
}

} // namespace sd::editor
