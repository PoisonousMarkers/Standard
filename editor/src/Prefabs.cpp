// Prefabs and placing project files in the scene. See the Prefabs section of Editor.h.
//
// What is tracked, and what isn't: an instance is its root's Transform, Name, parent
// and position among its siblings, plus the link to the file. Everything else - the
// root's other components and all of its children - is the prefab's, and is replaced
// from the file on Revert, when another instance is applied and when a scene is
// opened. There are no per-property overrides as in Unity: a change to an instance
// lives until one of those reloads it, or until it is applied to the prefab.
// A prefab inside another prefab is stored flattened (the inner link is dropped).
#include "Editor.h"
#include "Theme.h"
#include "Thumbnails.h"
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

std::string lowerCopy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool endsWith(const std::string& s, const char* suffix) {
    const size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool readText(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return true;
}

bool writeText(const std::string& path, const std::string& text) {
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << text;
    return static_cast<bool>(f);
}

// What an instance keeps when its contents are replaced from the file.
bool keptOnInstanceRoot(const std::string& component) {
    return component == "Transform" || component == "Name" || component == "Parent" || component == "SiblingIndex" ||
           component == "PrefabInstance";
}

// Turns entitiesToJson output into what a prefab file holds: one root (without a
// parent, sibling index or prefab link, at position 0) and its children, with
// references to entities outside the subtree cleared and nested prefab links dropped.
// Going through a scratch world does all of that with the engine's own loader.
bool normalizePrefab(const Json& in, Json& out, const SerializeContext& ctx, std::string& error) {
    World scratch;
    SceneResult r = sceneFromJson(in, scratch, nullptr, ctx);
    if (!r) {
        error = r.error;
        return false;
    }
    if (r.roots.empty()) {
        error = "the prefab has no entities";
        return false;
    }
    const Entity root = r.roots.front();
    for (size_t i = 1; i < r.roots.size(); ++i) scratch.destroyImmediate(r.roots[i]); // a prefab has one root
    auto& reg = scratch.registry();
    reg.remove<Parent>(root);
    reg.remove<SiblingIndex>(root);
    for (Entity e : r.entities)
        if (scratch.valid(e)) reg.remove<PrefabInstance>(e);
    scratch.get<Transform>(root).position = vec3(0.0f);
    out = entitiesToJson(scratch, {root}, ctx);
    return true;
}

bool loadPrefabFile(Editor& ed, const std::string& relative, Json& out, std::string& error) {
    std::string text;
    const std::string full = ed.assetAbsolute(relative);
    if (!readText(full, text)) {
        error = "could not read " + full;
        return false;
    }
    Json raw = Json::parse(text, nullptr, false);
    if (raw.is_discarded()) {
        error = "invalid JSON in " + full;
        return false;
    }
    return normalizePrefab(raw, out, ed.serializeContext(), error);
}

// Creates the entities of a normalised prefab. With `into`, that entity becomes the
// root: it keeps its id (so references to the instance from elsewhere in the scene
// stay valid) and the components listed in keptOnInstanceRoot.
Entity loadPrefabEntities(World& world, const Json& prefab, const SerializeContext& baseCtx, Entity into) {
    auto list = prefab.find("entities");
    if (list == prefab.end() || !list->is_array() || list->empty()) return kNullEntity;
    size_t rootIndex = 0;
    for (size_t i = 0; i < list->size(); ++i) {
        auto comps = (*list)[i].find("components");
        if (comps == (*list)[i].end() || !comps->contains("Parent")) {
            rootIndex = i;
            break;
        }
    }
    const bool reuse = into != kNullEntity && world.valid(into);
    std::unordered_map<Entity, Entity> created; // id in the file -> entity
    std::vector<Entity> entities;
    for (size_t i = 0; i < list->size(); ++i) {
        const Entity e = i == rootIndex && reuse ? into : world.create();
        entities.push_back(e);
        auto id = (*list)[i].find("id");
        if (id != (*list)[i].end() && id->is_number_unsigned()) created.emplace(static_cast<Entity>(id->get<u32>()), e);
    }
    SerializeContext ctx = baseCtx;
    ctx.mapEntity = [&](Entity saved) {
        auto it = created.find(saved);
        return it != created.end() ? it->second : kNullEntity;
    };
    auto& reg = world.registry();
    for (size_t i = 0; i < list->size(); ++i) {
        const Entity e = entities[i];
        auto comps = (*list)[i].find("components");
        if (comps == (*list)[i].end() || !comps->is_object()) continue;
        for (auto it = comps->begin(); it != comps->end(); ++it) {
            if (i == rootIndex && reuse && keptOnInstanceRoot(it.key())) continue;
            const ComponentInfo* info = components().find(it.key());
            if (!info) {
                reg.get_or_emplace<UnknownComponents>(e).json[it.key()] = it.value().dump();
                continue;
            }
            if (!info->saved) continue;
            try {
                info->fromJson(info->add(world, e), it.value(), ctx);
            } catch (const std::exception& ex) {
                SD_WARN("Prefab: component '{}' failed to load: {}", it.key(), ex.what());
            }
        }
    }
    for (Entity e : entities) {
        const Transform& t = reg.get_or_emplace<Transform>(e);
        reg.emplace_or_replace<PreviousTransform>(e, PreviousTransform{t});
        if (const Parent* p = reg.try_get<Parent>(e); p && (!reg.valid(p->value) || p->value == e)) reg.remove<Parent>(e);
    }
    return entities[rootIndex];
}

// Empties an instance for a reload: its children go, and so do the root's components
// other than the ones an instance keeps.
void clearInstance(World& world, Entity root) {
    std::vector<Entity> below, stack = world.children(root);
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        below.push_back(e);
        for (Entity c : world.children(e)) stack.push_back(c);
    }
    for (Entity e : below)
        if (world.valid(e)) world.destroyImmediate(e);
    for (const ComponentInfo& info : components())
        if (!keptOnInstanceRoot(info.name)) info.remove(world, root);
    world.registry().remove<UnknownComponents>(root);
}

void reloadInstance(Editor& ed, Entity root, const Json& prefab) {
    World& world = ed.world();
    clearInstance(world, root);
    loadPrefabEntities(world, prefab, ed.serializeContext(), root);
}

std::string fileStem(const std::string& path) {
    std::string name = fs::path(path).filename().string();
    if (endsWith(lowerCopy(name), kPrefabExtension)) return name.substr(0, name.size() - std::strlen(kPrefabExtension));
    return fs::path(name).stem().string();
}

// A name that is safe as a file name on every platform.
std::string safeFileName(std::string name) {
    for (char& c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 32 || std::strchr("<>:\"/\\|?*", c)) c = '_';
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    while (!name.empty() && name.front() == ' ') name.erase(name.begin());
    return name.empty() ? "Prefab" : name;
}

// World-space bounds of everything drawn under `root` (false if nothing is).
bool subtreeBounds(Editor& ed, Entity root, AABB& out) {
    World& world = ed.world();
    bool any = false;
    std::vector<Entity> stack{root};
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        AABB b;
        if ((world.has<MeshRenderer>(e) || world.has<ModelRenderer>(e)) && ed.entityWorldBounds(e, b)) {
            if (!any) out = b;
            out.min = glm::min(out.min, b.min);
            out.max = glm::max(out.max, b.max);
            any = true;
        }
        for (Entity c : world.children(e)) stack.push_back(c);
    }
    return any;
}

// Puts a new root where it was asked for. With a position (a drop on a surface) the
// lowest point of what is drawn rests on it, so a model whose origin is at its centre
// doesn't sink into the floor. Without one: in front of the camera, or at the
// parent's origin.
void placeRoot(Editor& ed, Entity root, Entity parent, const vec3* worldPosition) {
    World& world = ed.world();
    Transform& t = world.get<Transform>(root);
    const bool parented = parent != kNullEntity && world.valid(parent);
    if (parented) world.setParent(root, parent, false);
    if (worldPosition || !parented) {
        vec3 target;
        if (worldPosition) {
            target = *worldPosition;
        } else {
            const Camera& cam = ed.viewport().camera;
            const vec3 f = cam.forward();
            float dist = 6.0f;
            if (f.y < -0.05f) dist = math::clamp(-cam.position.y / f.y, 1.0f, 30.0f);
            target = glm::round((cam.position + f * dist) * 2.0f) / 2.0f;
        }
        const mat4 toLocal = parented ? glm::inverse(world.worldMatrix(parent)) : mat4(1.0f);
        t.position = vec3(toLocal * vec4(target, 1.0f));
        AABB b;
        if (subtreeBounds(ed, root, b) && b.min.y < target.y - 1e-4f) {
            target.y += target.y - b.min.y;
            t.position = vec3(toLocal * vec4(target, 1.0f));
        }
    } else {
        t.position = vec3(0.0f);
    }
    world.setTransformImmediate(root, t);
}

std::optional<float> hitBounds(const mat4& m, AABB b, const Ray& ray) {
    const mat4 inv = glm::inverse(m);
    const vec3 o = vec3(inv * vec4(ray.origin, 1.0f));
    const vec3 d = vec3(inv * vec4(ray.direction, 0.0f));
    const float len = glm::length(d);
    if (len < 1e-8f) return std::nullopt;
    for (int i = 0; i < 3; ++i)
        if (b.max[i] - b.min[i] < 0.02f) { // flat meshes (planes) get a little thickness
            b.min[i] -= 0.01f;
            b.max[i] += 0.01f;
        }
    auto hit = geom::raycast(Ray{o, d / len}, b);
    if (!hit) return std::nullopt;
    const vec3 local = o + d / len * *hit;
    return glm::length(vec3(m * vec4(local, 1.0f)) - ray.origin);
}

} // namespace

AssetKind assetKind(const std::string& fileName) {
    const std::string n = lowerCopy(fileName);
    if (endsWith(n, ".scene.json") || endsWith(n, ".scene")) return AssetKind::Scene;
    if (endsWith(n, kPrefabExtension)) return AssetKind::Prefab;
    if (endsWith(n, ".glb") || endsWith(n, ".gltf")) return AssetKind::Model;
    if (endsWith(n, ".png") || endsWith(n, ".jpg") || endsWith(n, ".jpeg") || endsWith(n, ".tga") || endsWith(n, ".bmp"))
        return AssetKind::Texture;
    if (endsWith(n, ".wav") || endsWith(n, ".ogg") || endsWith(n, ".mp3") || endsWith(n, ".flac")) return AssetKind::Sound;
    if (endsWith(n, ".json")) return AssetKind::Data;
    return AssetKind::Other;
}

std::string Editor::assetRelative(const std::string& path) const {
    const std::string full = resolvePath(path);
    const std::string& root = m_options.projectDir; // absolute, generic, with a trailing slash
    if (full.size() > root.size() && full.compare(0, root.size(), root) == 0) return full.substr(root.size());
    return {};
}

// ---------------------------------------------------------------------------
// Prefab commands
// ---------------------------------------------------------------------------

Entity Editor::prefabInstanceRoot(Entity e) {
    World& w = world();
    for (int guard = 0; e != kNullEntity && w.valid(e) && guard < 4096; e = w.parent(e), ++guard)
        if (w.has<PrefabInstance>(e)) return e;
    return kNullEntity;
}

std::string Editor::createPrefab(Entity root, const std::string& path) {
    World& w = world();
    if (playing() || !w.valid(root)) return {};

    // Where to: a given file, a given folder ("props/"), or prefabs/<name>.
    std::string full;
    std::error_code ec;
    const std::string base = safeFileName(entityLabel(root));
    std::string folder = m_options.projectDir + "prefabs/";
    if (!path.empty()) {
        const std::string resolved = resolvePath(path);
        if (path.back() == '/' || path.back() == '\\' || fs::is_directory(resolved, ec)) {
            folder = resolved;
            if (folder.back() != '/') folder += '/';
        } else {
            full = resolved;
            if (!endsWith(lowerCopy(full), kPrefabExtension)) full += kPrefabExtension;
        }
    }
    if (full.empty()) {
        full = folder + base + kPrefabExtension;
        for (int i = 2; fs::exists(full, ec) && i < 10000; ++i) full = folder + base + " " + std::to_string(i) + kPrefabExtension;
    }
    const std::string rel = assetRelative(full);
    if (rel.empty()) {
        notify("Prefabs have to be saved inside the project folder", NotifyKind::Error);
        return {};
    }

    const SerializeContext ctx = serializeContext();
    Json prefab;
    std::string error;
    if (!normalizePrefab(entitiesToJson(w, {root}, ctx), prefab, ctx, error) || !writeText(full, toPrettyString(prefab))) {
        SD_ERROR("Create prefab failed: {}", error.empty() ? "could not write " + full : error);
        notify("Could not create the prefab " + fs::path(full).filename().string(), NotifyKind::Error);
        return {};
    }
    recordUndo("Create Prefab");
    w.add<PrefabInstance>(root, PrefabInstance{rel});
    markDirty();
    SD_INFO("Created prefab {} from '{}'", rel, entityLabel(root));
    notify("Created prefab " + rel, NotifyKind::Success);
    return rel;
}

Entity Editor::instantiatePrefab(const std::string& path, Entity parent, const vec3* worldPosition) {
    if (playing()) return kNullEntity;
    const std::string rel = assetRelative(path);
    Json prefab;
    std::string error = "the file is outside the project folder";
    if (rel.empty() || !loadPrefabFile(*this, rel, prefab, error)) {
        SD_ERROR("Could not place prefab {}: {}", path, error);
        notify("Could not place " + fs::path(path).filename().string() + ": " + error, NotifyKind::Error);
        return kNullEntity;
    }
    recordUndo("Place " + fileStem(rel));
    World& w = world();
    const Entity root = loadPrefabEntities(w, prefab, serializeContext(), kNullEntity);
    if (root == kNullEntity) return kNullEntity;
    w.add<PrefabInstance>(root, PrefabInstance{rel});
    if (!w.has<Name>(root)) w.add<Name>(root, Name{fileStem(rel)});
    placeRoot(*this, root, parent, worldPosition);
    select(root);
    markDirty();
    return root;
}

Entity Editor::placeModel(const std::string& path, Entity parent, const vec3* worldPosition) {
    if (playing()) return kNullEntity;
    const std::string rel = assetRelative(path);
    Ref<Model> model = rel.empty() ? nullptr : m_app->renderer().loadModel(rel);
    if (!model) {
        notify("Could not load the model " + fs::path(path).filename().string(), NotifyKind::Error);
        return kNullEntity;
    }
    recordUndo("Place " + fileStem(rel));
    World& w = world();
    const Entity e = w.create(Transform{}, fileStem(rel));
    ModelRenderer mr;
    mr.model = std::move(model);
    w.add<ModelRenderer>(e, std::move(mr));
    placeRoot(*this, e, parent, worldPosition);
    select(e);
    markDirty();
    return e;
}

Entity Editor::placeAsset(const std::string& path, Entity parent, const vec3* worldPosition) {
    switch (assetKind(fs::path(path).filename().string())) {
    case AssetKind::Prefab: return instantiatePrefab(path, parent, worldPosition);
    case AssetKind::Model: return placeModel(path, parent, worldPosition);
    default: return kNullEntity;
    }
}

int Editor::refreshPrefabInstances(const std::string& source, Entity except) {
    World& w = world();
    // Outer instances first: reloading one removes any instance nested inside it.
    std::vector<Entity> instances;
    for (Entity e : hierarchyOrder())
        if (const PrefabInstance* p = w.tryGet<PrefabInstance>(e); p && e != except && (source.empty() || p->source == source))
            instances.push_back(e);
    std::unordered_map<std::string, Json> files; // null = unreadable
    int count = 0;
    for (Entity e : instances) {
        if (!w.valid(e) || w.pendingDestroy(e)) continue;
        const PrefabInstance* link = w.tryGet<PrefabInstance>(e);
        if (!link) continue;
        const std::string src = link->source;
        auto it = files.find(src);
        if (it == files.end()) {
            Json prefab;
            std::string error;
            if (!loadPrefabFile(*this, src, prefab, error)) {
                SD_WARN("Prefab instance '{}': {} (left as it is)", entityLabel(e), error);
                prefab = nullptr;
            }
            it = files.emplace(src, std::move(prefab)).first;
        }
        if (it->second.is_null()) continue;
        reloadInstance(*this, e, it->second);
        ++count;
    }
    if (count > 0) pruneSelection();
    return count;
}

bool Editor::applyPrefab(Entity instance) {
    World& w = world();
    const PrefabInstance* link = !playing() && w.valid(instance) ? w.tryGet<PrefabInstance>(instance) : nullptr;
    if (!link || link->source.empty()) return false;
    const std::string src = link->source;
    const SerializeContext ctx = serializeContext();
    Json prefab;
    std::string error;
    if (!normalizePrefab(entitiesToJson(w, {instance}, ctx), prefab, ctx, error) ||
        !writeText(resolvePath(src), toPrettyString(prefab))) {
        SD_ERROR("Apply prefab failed: {}", error.empty() ? "could not write " + resolvePath(src) : error);
        notify("Could not write " + src, NotifyKind::Error);
        return false;
    }
    recordUndo("Apply Prefab");
    const int others = refreshPrefabInstances(src, instance);
    markDirty();
    SD_INFO("Applied '{}' to {} ({} other instances updated)", entityLabel(instance), src, others);
    notify("Applied to " + fs::path(src).filename().string() +
               (others > 0 ? "  (" + std::to_string(others) + (others == 1 ? " other instance" : " other instances") + " updated)" : ""),
           NotifyKind::Success);
    return true;
}

bool Editor::revertPrefab(Entity instance) {
    World& w = world();
    const PrefabInstance* link = !playing() && w.valid(instance) ? w.tryGet<PrefabInstance>(instance) : nullptr;
    if (!link) return false;
    const std::string src = link->source;
    Json prefab;
    std::string error;
    if (!loadPrefabFile(*this, src, prefab, error)) {
        SD_ERROR("Revert prefab failed: {}", error);
        notify("Could not revert: " + error, NotifyKind::Error);
        return false;
    }
    recordUndo("Revert Prefab");
    reloadInstance(*this, instance, prefab);
    pruneSelection();
    markDirty();
    return true;
}

bool Editor::unpackPrefab(Entity instance) {
    World& w = world();
    if (playing() || !w.valid(instance) || !w.has<PrefabInstance>(instance)) return false;
    recordUndo("Unpack Prefab");
    w.remove<PrefabInstance>(instance);
    markDirty();
    return true;
}

void Editor::retargetPrefabInstances(const std::string& oldPath, const std::string& newPath) {
    const std::string from = assetRelative(oldPath), to = assetRelative(newPath);
    if (from.empty() || to.empty() || from == to) return;
    // A folder moves every prefab below it.
    const std::string prefix = from + "/";
    bool changed = false;
    for (auto [e, link] : world().view<PrefabInstance>().each()) {
        (void)e;
        if (link.source == from) {
            link.source = to;
            changed = true;
        } else if (link.source.compare(0, prefix.size(), prefix) == 0) {
            link.source = to + "/" + link.source.substr(prefix.size());
            changed = true;
        }
    }
    if (changed) markDirty();
}

// ---------------------------------------------------------------------------
// Dropping files into the scene
// ---------------------------------------------------------------------------

Ray Editor::viewportRay(vec2 windowPos) const {
    const Camera& cam = m_view.gameCamera ? m_settings.camera : m_view.camera;
    const vec2 size = glm::max(m_view.size, vec2(1.0f));
    const vec2 ndc{(windowPos.x - m_view.origin.x) / size.x * 2.0f - 1.0f, 1.0f - (windowPos.y - m_view.origin.y) / size.y * 2.0f};
    const mat4 inv = glm::inverse(cam.viewProjection(size.x / size.y));
    const vec4 n = inv * vec4(ndc, 0.0f, 1.0f), f = inv * vec4(ndc, 1.0f, 1.0f);
    const vec3 a = vec3(n) / n.w, b = vec3(f) / f.w;
    return Ray{a, glm::normalize(b - a)};
}

vec3 Editor::dropPoint(const Ray& ray) {
    World& w = world();
    float best = -1.0f;
    auto consider = [&](Entity e, const AABB& bounds) {
        if (w.pendingDestroy(e) || isHidden(e)) return;
        if (auto d = hitBounds(w.worldMatrix(e), bounds, ray); d && (best < 0.0f || *d < best)) best = *d;
    };
    for (auto [e, t, mr] : w.view<Transform, MeshRenderer>().each()) {
        (void)t;
        if (mr.visible && mr.mesh) consider(e, mr.mesh->bounds());
    }
    for (auto [e, t, mr] : w.view<Transform, ModelRenderer>().each()) {
        (void)t;
        if (mr.visible && mr.model) consider(e, mr.model->bounds);
    }
    // The ground plane, when it is nearer (or nothing else was hit).
    if (ray.direction.y < -1e-4f) {
        const float ground = -ray.origin.y / ray.direction.y;
        if (ground > 0.0f && ground < 1000.0f && (best < 0.0f || ground < best)) best = ground;
    }
    if (best < 0.0f) best = 6.0f;
    return ray.origin + ray.direction * best;
}

void viewportAssetDrop(Editor& ed, const Ray* ray) {
    const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload);
    if (!payload || !payload->Data || payload->DataSize <= 0) return;
    const std::string path(static_cast<const char*>(payload->Data));
    const AssetKind kind = assetKind(fs::path(path).filename().string());
    if (kind == AssetKind::Scene) {
        ed.openScene(path);
        return;
    }
    if (kind != AssetKind::Prefab && kind != AssetKind::Model) return;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const vec3 point = ed.dropPoint(ray ? *ray : ed.viewportRay({mouse.x, mouse.y}));
    ed.placeAsset(path, kNullEntity, &point);
}

// ---------------------------------------------------------------------------
// Inspector header
// ---------------------------------------------------------------------------

void drawPrefabHeader(Editor& ed, Entity e) {
    World& world = ed.world();
    const Entity root = ed.prefabInstanceRoot(e);
    if (root == kNullEntity) return;
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const ImVec4 blue = theme::mix(pal.accent, ImVec4(0.45f, 0.7f, 1.0f, 1.0f), 0.6f);
    const std::string source = world.get<PrefabInstance>(root).source;
    const float s = ImGui::GetFontSize() / theme::kFontSize;

    if (root != e) {
        // Inside an instance: say so, and offer the way to its root.
        ImGui::PushStyleColor(ImGuiCol_Text, blue);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(icons ? ICON_FA_CUBES : "Prefab");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled("Part of");
        ImGui::SameLine();
        if (ImGui::SmallButton(ed.entityLabel(root).c_str())) ed.select(root);
        ImGui::SetItemTooltip("Select the prefab instance's root.\nChanges here are kept until the instance is reverted or reloaded;\nApply on the root writes them to %s.",
                              source.c_str());
        ImGui::Separator();
        return;
    }

    std::error_code ec;
    const std::string full = ed.assetAbsolute(source);
    const bool missing = !fs::exists(full, ec);
    const bool editing = !ed.playing();

    ImGui::PushID("prefab_header");
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float pad = std::round(7.0f * s);
    const float lineH = ImGui::GetTextLineHeight();
    const float buttonH = lineH + std::round(6.0f * s);
    const float width = ImGui::GetContentRegionAvail().x;
    // Three rows beside the picture: title, path, buttons.
    const float height = pad * 2.0f + lineH * 2.0f + std::round(7.0f * s) + buttonH;
    const float thumb = height - pad * 2.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(start, ImVec2(start.x + width, start.y + height), theme::u32(blue, 0.10f), 5.0f * s);
    dl->AddRectFilled(start, ImVec2(start.x + std::round(3.0f * s), start.y + height), theme::u32(blue, 0.9f), 5.0f * s,
                      ImDrawFlags_RoundCornersLeft);

    // Thumbnail (or the prefab icon while it is being made).
    const ImVec2 tmin(start.x + pad + 3.0f * s, start.y + pad), tmax(tmin.x + thumb, tmin.y + thumb);
    dl->AddRectFilled(tmin, tmax, ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f * s);
    if (Texture* tex = missing ? nullptr : ed.thumbnails().get(full)) {
        dl->AddImageRounded(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex->handle()))), tmin, tmax, ImVec2(0, 0),
                            ImVec2(1, 1), IM_COL32_WHITE, 4.0f * s);
    } else if (icons) {
        const float fs2 = thumb * 0.5f;
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs2, FLT_MAX, 0.0f, ICON_FA_CUBES);
        dl->AddText(ImGui::GetFont(), fs2, ImVec2((tmin.x + tmax.x - ts.x) * 0.5f, (tmin.y + tmax.y - ts.y) * 0.5f),
                    theme::u32(missing ? pal.warn : blue), ICON_FA_CUBES);
    }

    // Title line and path.
    const float textX = tmax.x + pad + 2.0f * s;
    dl->PushClipRect(ImVec2(textX, start.y), ImVec2(start.x + width - pad, start.y + height), true);
    ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    const std::string title = "Prefab  " + fileStem(source);
    dl->AddText(ImVec2(textX, start.y + pad - 1.0f * s), theme::u32(blue), title.c_str());
    ImGui::PopFont();
    const std::string sub = missing ? "Missing file: " + source : source;
    dl->AddText(ImVec2(textX, start.y + pad + lineH + 2.0f * s), theme::u32(missing ? pal.warn : pal.textDim), sub.c_str());
    dl->PopClipRect();

    // Buttons along the bottom of the box.
    ImGui::SetCursorScreenPos(ImVec2(textX, start.y + height - pad - buttonH));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * s, 3.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * s, 0.0f));
    enum { None, Select, Apply, Revert, Unpack } action = None;
    // Icon and label where there is room, else the labels, else just the icons.
    const float room = start.x + width - pad - textX;
    float labelsW = 0.0f;
    for (const char* text : {"Select", "Apply", "Revert", "Unpack"}) labelsW += ImGui::CalcTextSize(text).x + 16.0f * s + 4.0f * s;
    const float iconW = ImGui::GetFontSize() * 1.15f + ImGui::CalcTextSize("  ").x;
    const int mode = !icons ? 1 : room >= labelsW + iconW * 4.0f ? 0 : room >= labelsW ? 1 : 2;
    auto button = [&](const char* icon, const char* text, const char* tip, bool enabled) {
        ImGui::BeginDisabled(!enabled);
        const std::string label = mode == 0 ? theme::label(icon, text) : mode == 1 ? std::string(text) : std::string(icon) + "###" + text;
        const bool clicked = ImGui::Button(label.c_str());
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", tip);
        ImGui::SameLine();
        return clicked;
    };
    if (button(ICON_FA_MAGNIFYING_GLASS, "Select", "Show the prefab file in the asset browser", !missing)) action = Select;
    if (button(ICON_FA_FILE_EXPORT, "Apply",
               "Write this instance to the prefab file and update\nevery other instance of it in the scene", editing))
        action = Apply;
    if (button(ICON_FA_ROTATE_LEFT, "Revert",
               "Reload this instance from the prefab file.\nKeeps the root's Transform and Name; other changes are lost",
               editing && !missing))
        action = Revert;
    if (button(ICON_FA_LINK_SLASH, "Unpack", "Remove the link to the prefab file; the entities stay as they are", editing))
        action = Unpack;
    ImGui::NewLine();
    ImGui::PopStyleVar(2);
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + height));
    ImGui::Dummy(ImVec2(width, 3.0f * s));
    ImGui::PopID();

    switch (action) {
    case Select: ed.revealAsset(full); break;
    case Apply: ed.applyPrefab(root); break;
    case Revert: ed.revertPrefab(root); break;
    case Unpack: ed.unpackPrefab(root); break;
    case None: break;
    }
}

} // namespace sd::editor
