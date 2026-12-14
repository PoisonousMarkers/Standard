// Prefabs and placing project files in the scene. See the Prefabs section of Editor.h.
//
// An instance is its root's Transform, Name, parent and position among its siblings,
// the link to the file, which of its entities come from the file ("parts", matched by
// child-index path), and its overrides. Overrides are found by comparing the instance
// with the file loaded into a scratch world (component by component, key by key in the
// component's JSON), so any change - inspector, gizmo, script, remote control - counts.
// Refreshing an instance (Apply of another instance, opening a scene) makes its parts
// match the file again, keeping entity ids, then puts the overrides back on top;
// entities added below the parts stay. A prefab inside another prefab is stored
// flattened (the inner link is dropped). Not tracked: entities of the prefab removed
// from an instance (they come back on the next refresh) and reordering parts.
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
#include <functional>
#include <memory>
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

// --- A prefab file loaded into a scratch world -------------------------------------------
// Diffing and refreshing instances compare an instance with the file, entity by entity
// (matched by child-index path) and component by component. The loaded file is kept
// until it changes on disk (or the editor writes it).
struct PrefabData {
    fs::file_time_type mtime{};
    std::uintmax_t size = 0;
    Json json;                                        // the normalised file
    std::unique_ptr<World> world;
    Entity root = kNullEntity;
    std::vector<std::pair<std::string, Entity>> paths; // root ("") first, then depth-first in child order
    std::unordered_map<std::string, Entity> byPath;
    std::unordered_map<Entity, std::string> pathOf;
};

std::unordered_map<std::string, std::shared_ptr<PrefabData>>& prefabCache() {
    static std::unordered_map<std::string, std::shared_ptr<PrefabData>> cache;
    return cache;
}

void forgetPrefabData(const std::string& relative) { prefabCache().erase(relative); }

std::string childPath(const std::string& parent, size_t index) {
    return parent.empty() ? std::to_string(index) : parent + "/" + std::to_string(index);
}

// Every entity from `root` down, with its child-index path.
void walkPaths(World& world, Entity root, std::vector<std::pair<std::string, Entity>>& out, const std::string& path = {}) {
    out.emplace_back(path, root);
    const std::vector<Entity> kids = world.children(root);
    for (size_t i = 0; i < kids.size(); ++i) walkPaths(world, kids[i], out, childPath(path, i));
}

void indexPaths(PrefabData& d) {
    d.byPath.clear();
    d.pathOf.clear();
    for (const auto& [path, e] : d.paths) {
        d.byPath[path] = e;
        d.pathOf[e] = path;
    }
}

std::shared_ptr<PrefabData> loadPrefabData(const Json& normalized, const SerializeContext& ctx) {
    auto d = std::make_shared<PrefabData>();
    d->json = normalized;
    d->world = std::make_unique<World>();
    SceneResult r = sceneFromJson(normalized, *d->world, nullptr, ctx);
    if (!r || r.roots.empty()) return nullptr;
    d->root = r.roots.front();
    walkPaths(*d->world, d->root, d->paths);
    indexPaths(*d);
    return d;
}

std::shared_ptr<const PrefabData> prefabData(Editor& ed, const std::string& relative, std::string& error) {
    const std::string full = ed.assetAbsolute(relative);
    std::error_code ec;
    const fs::file_time_type mtime = fs::last_write_time(full, ec);
    if (ec) {
        error = "could not read " + full;
        return nullptr;
    }
    const std::uintmax_t size = fs::file_size(full, ec);
    auto& cache = prefabCache();
    if (auto it = cache.find(relative); it != cache.end() && it->second->mtime == mtime && it->second->size == size) return it->second;
    Json prefab;
    if (!loadPrefabFile(ed, relative, prefab, error)) return nullptr;
    std::shared_ptr<PrefabData> d = loadPrefabData(prefab, ed.serializeContext());
    if (!d) {
        error = "the prefab " + relative + " has no entities";
        return nullptr;
    }
    d->mtime = mtime;
    d->size = size;
    cache[relative] = d;
    return d;
}

// --- An instance's parts ----------------------------------------------------------------
struct InstanceMap {
    std::unordered_map<std::string, Entity> byPath;
    std::unordered_map<Entity, std::string> pathOf;
};

// The instance's entities that come from the file, by path. Scenes saved before parts
// were recorded have none: then every entity below the root counts, by position.
InstanceMap instanceMap(World& world, Entity root) {
    InstanceMap m;
    const PrefabInstance* link = world.tryGet<PrefabInstance>(root);
    auto add = [&](const std::string& path, Entity e) {
        m.byPath[path] = e;
        m.pathOf[e] = path;
    };
    if (!link || link->parts.empty()) {
        std::vector<std::pair<std::string, Entity>> all;
        walkPaths(world, root, all);
        for (const auto& [path, e] : all) add(path, e);
        return m;
    }
    add("", root);
    for (const PrefabPart& part : link->parts)
        if (!part.path.empty() && world.valid(part.entity) && !world.pendingDestroy(part.entity) && world.isAncestor(root, part.entity))
            add(part.path, part.entity);
    return m;
}

// Components that aren't compared or copied: the root's own (Transform, Name, place in
// the hierarchy, the link) and, below it, the hierarchy itself.
bool skipComponent(const ComponentInfo& info, bool isRoot) {
    if (!info.saved || info.name == "PrefabInstance") return true;
    if (isRoot) return keptOnInstanceRoot(info.name);
    return info.name == "Parent" || info.name == "SiblingIndex";
}

// A component's JSON with its Entity fields written as {"$part": path} / {"$entity": id},
// so values from the file and from the instance can be compared.
using EntityCodec = std::function<Json(const Json&)>;

Json componentJson(const ComponentInfo& info, World& world, Entity e, const SerializeContext& ctx, const EntityCodec& encode) {
    Json j = Json::object();
    const void* c = info.get(world, e);
    if (!c) return nullptr;
    info.toJson(c, j, ctx);
    if (j.is_object())
        for (const Field& f : info.fields)
            if (f.type == FieldType::Entity)
                if (auto it = j.find(f.name); it != j.end()) *it = encode(*it);
    return j;
}

Json entityId(Entity e) { return Json(entt::to_integral(e)); }

// File side: ids are scratch entities; inside the prefab they become paths.
EntityCodec encodePrefab(const PrefabData& d) {
    return [&d](const Json& v) -> Json {
        if (!v.is_number_unsigned()) return nullptr;
        auto it = d.pathOf.find(static_cast<Entity>(v.get<std::underlying_type_t<Entity>>()));
        return it != d.pathOf.end() ? Json{{"$part", it->second}} : Json(nullptr);
    };
}

// Instance side: parts become paths, other entities stay ids.
EntityCodec encodeInstance(World& world, const InstanceMap& m) {
    return [&world, &m](const Json& v) -> Json {
        if (!v.is_number_unsigned()) return nullptr;
        const Entity e = static_cast<Entity>(v.get<std::underlying_type_t<Entity>>());
        if (auto it = m.pathOf.find(e); it != m.pathOf.end()) return Json{{"$part", it->second}};
        return world.valid(e) ? Json{{"$entity", entityId(e)}} : Json(nullptr);
    };
}

// Back to ids: paths through `byPath`; outside entities kept only if `keepOutside`.
EntityCodec decodeWith(World& world, const std::unordered_map<std::string, Entity>& byPath, bool keepOutside) {
    return [&world, &byPath, keepOutside](const Json& v) -> Json {
        if (v.is_object()) {
            if (auto p = v.find("$part"); p != v.end() && p->is_string()) {
                auto it = byPath.find(p->get<std::string>());
                return it != byPath.end() ? entityId(it->second) : Json(nullptr);
            }
            if (auto e = v.find("$entity"); keepOutside && e != v.end() && e->is_number_unsigned()) {
                const Entity id = static_cast<Entity>(e->get<std::underlying_type_t<Entity>>());
                return world.valid(id) ? entityId(id) : Json(nullptr);
            }
        }
        return v.is_number_unsigned() ? v : Json(nullptr);
    };
}

bool isEntityKey(const ComponentInfo& info, const std::string& key) {
    const Field* f = info.findField(key);
    return f && f->type == FieldType::Entity;
}

// Sets one key of a component (or the whole component when key is empty; null removes
// it) from an encoded value.
void setComponentValue(World& world, Entity e, const ComponentInfo& info, const std::string& key, const Json& encoded,
                       const EntityCodec& decode, const SerializeContext& ctx) {
    try {
        if (key.empty()) {
            if (encoded.is_null()) {
                info.remove(world, e);
                return;
            }
            Json j = encoded;
            if (j.is_object())
                for (const Field& f : info.fields)
                    if (f.type == FieldType::Entity)
                        if (auto it = j.find(f.name); it != j.end()) *it = decode(*it);
            info.remove(world, e);
            info.fromJson(info.add(world, e), j, ctx);
        } else {
            void* c = info.get(world, e);
            if (!c) return;
            Json cur = Json::object();
            info.toJson(c, cur, ctx);
            if (!cur.is_object()) return;
            cur[key] = isEntityKey(info, key) ? decode(encoded) : encoded;
            info.fromJson(c, cur, ctx);
        }
    } catch (const std::exception& ex) {
        SD_WARN("Prefab: {}.{} could not be set: {}", info.name, key, ex.what());
    }
    if (info.typeId == entt::type_hash<Transform>::value() && world.has<Transform>(e)) world.setTransformImmediate(e, world.get<Transform>(e));
}

// The differences between an instance and its prefab file (see PrefabOverride).
std::vector<PrefabOverride> diffInstance(World& world, Entity root, const PrefabData& d, const SerializeContext& ctx) {
    std::vector<PrefabOverride> out;
    const InstanceMap m = instanceMap(world, root);
    const EntityCodec encP = encodePrefab(d), encI = encodeInstance(world, m);
    World& pw = *d.world;
    for (const auto& [path, pe] : d.paths) {
        auto found = m.byPath.find(path);
        if (found == m.byPath.end()) continue; // a part the instance lost: it comes back on the next refresh
        const Entity ie = found->second;
        for (const ComponentInfo& info : components()) {
            if (skipComponent(info, path.empty())) continue;
            const bool inPrefab = info.has(pw, pe), inInstance = info.has(world, ie);
            if (!inPrefab && !inInstance) continue;
            if (!inPrefab || !inInstance) {
                const Json value = inInstance ? componentJson(info, world, ie, ctx, encI) : Json(nullptr);
                out.push_back({path, info.name, {}, value.dump()});
                continue;
            }
            const Json pj = componentJson(info, pw, pe, ctx, encP), ij = componentJson(info, world, ie, ctx, encI);
            if (!pj.is_object() || !ij.is_object()) {
                if (pj != ij) out.push_back({path, info.name, {}, ij.dump()});
                continue;
            }
            for (auto it = ij.begin(); it != ij.end(); ++it) {
                auto p = pj.find(it.key());
                if (p == pj.end() || *p != it.value()) out.push_back({path, info.name, it.key(), it.value().dump()});
            }
        }
    }
    return out;
}

// Roots of the subtrees added below an instance's parts.
std::vector<Entity> addedObjects(World& world, Entity root) {
    std::vector<Entity> out;
    const InstanceMap m = instanceMap(world, root);
    std::vector<Entity> stack{root};
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        const std::vector<Entity> kids = world.children(e);
        for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
            if (world.pendingDestroy(*it)) continue;
            if (m.pathOf.count(*it)) stack.push_back(*it);
            else out.push_back(*it);
        }
    }
    return out;
}

void destroySubtree(World& world, Entity e, const std::unordered_set<Entity>& keep) {
    std::vector<Entity> all, stack{e};
    while (!stack.empty()) {
        const Entity x = stack.back();
        stack.pop_back();
        all.push_back(x);
        for (Entity c : world.children(x)) stack.push_back(c);
    }
    for (Entity x : all) {
        if (!world.valid(x)) continue;
        if (keep.count(x)) world.registry().remove<Parent>(x); // re-parented by the refresh
        else world.destroyImmediate(x);
    }
}

// Makes an instance match its prefab file plus `overrides`. Entities are matched by path
// and keep their ids (references to them stay valid); new parts are created, parts the
// file no longer has are removed, entities added to the instance stay where they are.
// fresh: a new instance, whose root also takes its Transform and Name from the file.
void syncInstance(Editor& ed, World& world, Entity root, const PrefabData& d, const std::vector<PrefabOverride>& overrides, bool fresh = false) {
    const InstanceMap m = instanceMap(world, root);
    std::unordered_map<Entity, Entity> s2t; // scratch entity -> instance entity
    std::unordered_set<Entity> reused;
    std::vector<PrefabPart> parts;
    for (const auto& [path, se] : d.paths) {
        Entity t;
        if (auto it = m.byPath.find(path); it != m.byPath.end()) {
            t = it->second;
            reused.insert(t);
        } else {
            t = world.create();
        }
        s2t[se] = t;
        parts.push_back({path, t});
    }
    for (const auto& [path, e] : m.byPath)
        if (!d.byPath.count(path) && world.valid(e)) destroySubtree(world, e, reused);

    // Start reused entities from scratch (the root keeps what an instance owns).
    for (Entity t : reused) {
        for (const ComponentInfo& info : components()) {
            if (t == root && (keptOnInstanceRoot(info.name) && !(fresh && (info.name == "Transform" || info.name == "Name")))) continue;
            info.remove(world, t);
        }
        world.registry().remove<UnknownComponents>(t);
    }

    // Copy the file's components (entity references are mapped to the instance).
    World& pw = *d.world;
    const SerializeContext ctx = ed.serializeContext();
    SerializeContext toInstance = ctx;
    toInstance.mapEntity = [&s2t](Entity saved) {
        auto it = s2t.find(saved);
        return it != s2t.end() ? it->second : kNullEntity;
    };
    for (const auto& [path, se] : d.paths) {
        const Entity t = s2t[se];
        const bool isRoot = path.empty();
        for (const ComponentInfo& info : components()) {
            if (!info.saved || info.name == "PrefabInstance") continue;
            if (isRoot && keptOnInstanceRoot(info.name) && !(fresh && (info.name == "Transform" || info.name == "Name"))) continue;
            const void* src = info.get(pw, se);
            if (!src) continue;
            try {
                Json j = Json::object();
                info.toJson(src, j, ctx);
                info.fromJson(info.add(world, t), j, toInstance);
            } catch (const std::exception& ex) {
                SD_WARN("Prefab: component '{}' failed to load: {}", info.name, ex.what());
            }
        }
        if (const auto* unknown = pw.registry().try_get<UnknownComponents>(se)) world.registry().emplace_or_replace<UnknownComponents>(t, *unknown);
    }

    if (PrefabInstance* link = world.tryGet<PrefabInstance>(root)) link->parts = parts;

    // Then the instance's own values.
    InstanceMap now;
    for (const PrefabPart& p : parts) {
        now.byPath[p.path] = p.entity;
        now.pathOf[p.entity] = p.path;
    }
    const EntityCodec decode = decodeWith(world, now.byPath, true);
    for (const PrefabOverride& o : overrides) {
        auto it = now.byPath.find(o.target);
        const ComponentInfo* info = components().find(o.component);
        if (it == now.byPath.end() || !info || skipComponent(*info, o.target.empty())) continue;
        const Json value = Json::parse(o.value, nullptr, false);
        if (value.is_discarded()) continue;
        setComponentValue(world, it->second, *info, o.key, value, decode, ctx);
    }

    // Parts in the file's order among their siblings (added entities after them).
    for (const auto& [path, se] : d.paths) {
        const std::vector<Entity> want = [&] {
            std::vector<Entity> v;
            for (Entity c : pw.children(se)) v.push_back(s2t[c]);
            return v;
        }();
        if (want.empty()) continue;
        std::vector<Entity> have;
        for (Entity c : world.children(s2t[se]))
            if (now.pathOf.count(c)) have.push_back(c);
        if (have != want)
            for (size_t i = 0; i < want.size(); ++i) world.setSiblingIndex(want[i], static_cast<int>(i));
    }

    auto& reg = world.registry();
    for (const PrefabPart& p : parts) {
        const Transform& t = reg.get_or_emplace<Transform>(p.entity);
        reg.emplace_or_replace<PreviousTransform>(p.entity, PreviousTransform{t});
        if (const Parent* par = reg.try_get<Parent>(p.entity); par && (!reg.valid(par->value) || par->value == p.entity)) reg.remove<Parent>(p.entity);
    }
}

// The paths of a subtree as an instance would record them (the root is `base`).
std::vector<PrefabPart> partsOf(World& world, Entity root, const std::string& base = {}) {
    std::vector<std::pair<std::string, Entity>> all;
    walkPaths(world, root, all, base);
    std::vector<PrefabPart> out;
    for (const auto& [path, e] : all) out.push_back({path, e});
    return out;
}

// "Pillar 2 > MeshRenderer > Color" for lists of overrides.
std::string overrideLabel(World& world, Entity root, const PrefabOverride& o) {
    const InstanceMap m = instanceMap(world, root);
    std::string who = "?";
    if (auto it = m.byPath.find(o.target); it != m.byPath.end()) {
        const Name* n = world.tryGet<Name>(it->second);
        who = n && !n->value.empty() ? n->value : "Entity " + std::to_string(entt::to_integral(it->second));
        if (!o.target.empty()) who += " #" + o.target; // parts often share a name
    }
    std::string text = who + "  \xe2\x80\xba  " + o.component;
    if (!o.key.empty()) text += "  \xe2\x80\xba  " + o.key;
    else text += o.value == "null" ? "  (removed)" : "  (added)";
    return text;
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
    if (endsWith(n, kMaterialExtension)) return AssetKind::Material;
    if (endsWith(n, ".ui.json")) return AssetKind::UiDocument;
    if (endsWith(n, ".luau") || endsWith(n, ".lua")) return AssetKind::Script;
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
    if (!normalizePrefab(entitiesToJson(w, {root}, ctx), prefab, ctx, error)) {
        SD_ERROR("Create prefab failed: {}", error);
        notify("Could not create the prefab " + fs::path(full).filename().string(), NotifyKind::Error);
        return {};
    }
    recordUndo("Create Prefab"); // before the file changes: the undo step records instances of an older file as they were
    if (!writeText(full, toPrettyString(prefab))) {
        dropLastUndo();
        SD_ERROR("Create prefab failed: could not write {}", full);
        notify("Could not create the prefab " + fs::path(full).filename().string(), NotifyKind::Error);
        return {};
    }
    forgetPrefabData(rel);
    w.registry().remove<PrefabInstance>(root);
    PrefabInstance link{rel};
    link.parts = partsOf(w, root);
    w.add<PrefabInstance>(root, std::move(link));
    markDirty();
    SD_INFO("Created prefab {} from '{}'", rel, entityLabel(root));
    notify("Created prefab " + rel, NotifyKind::Success);
    return rel;
}

Entity Editor::instantiatePrefab(const std::string& path, Entity parent, const vec3* worldPosition) {
    if (playing()) return kNullEntity;
    const std::string rel = assetRelative(path);
    std::string error = "the file is outside the project folder";
    std::shared_ptr<const PrefabData> d = rel.empty() ? nullptr : prefabData(*this, rel, error);
    if (!d) {
        SD_ERROR("Could not place prefab {}: {}", path, error);
        notify("Could not place " + fs::path(path).filename().string() + ": " + error, NotifyKind::Error);
        return kNullEntity;
    }
    recordUndo("Place " + fileStem(rel));
    World& w = world();
    const Entity root = w.create();
    w.add<PrefabInstance>(root, PrefabInstance{rel});
    syncInstance(*this, w, root, *d, {}, true);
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
    // Outer instances first: refreshing one removes the links of instances flattened into it.
    std::vector<Entity> instances;
    for (Entity e : hierarchyOrder())
        if (const PrefabInstance* p = w.tryGet<PrefabInstance>(e); p && e != except && (source.empty() || p->source == source))
            instances.push_back(e);
    int count = 0;
    for (Entity e : instances) {
        if (!w.valid(e) || w.pendingDestroy(e)) continue;
        const PrefabInstance* link = w.tryGet<PrefabInstance>(e);
        if (!link) continue;
        std::string error;
        std::shared_ptr<const PrefabData> d = prefabData(*this, link->source, error);
        if (!d) {
            SD_WARN("Prefab instance '{}': {} (left as it is)", entityLabel(e), error);
            continue;
        }
        const std::vector<PrefabOverride> overrides = link->overrides; // the instance's own values come back on top
        syncInstance(*this, w, e, *d, overrides);
        ++count;
    }
    if (count > 0) pruneSelection();
    return count;
}

void Editor::capturePrefabOverrides(World& w) {
    const SerializeContext ctx = serializeContext();
    for (auto [e, link] : w.view<PrefabInstance>().each()) {
        if (w.pendingDestroy(e)) continue;
        std::string error;
        if (std::shared_ptr<const PrefabData> d = prefabData(*this, link.source, error)) link.overrides = diffInstance(w, e, *d, ctx);
    }
}

std::vector<PrefabOverride> Editor::prefabOverrides(Entity instance) {
    World& w = world();
    const PrefabInstance* link = w.valid(instance) ? w.tryGet<PrefabInstance>(instance) : nullptr;
    if (!link) return {};
    // Diffing is cheap but not free: once per change of the scene (or of the file).
    struct Cached {
        u64 serial = 0;
        World* world = nullptr;
        const PrefabData* data = nullptr;
        std::vector<PrefabOverride> list;
    };
    static std::unordered_map<Entity, Cached> cache;
    std::string error;
    std::shared_ptr<const PrefabData> d = prefabData(*this, link->source, error);
    if (!d) return link->overrides;
    Cached& c = cache[instance];
    if (c.serial != m_changeSerial || c.world != &w || c.data != d.get()) {
        if (cache.size() > 256) {
            cache.clear();
            return prefabOverrides(instance);
        }
        c.serial = m_changeSerial;
        c.world = &w;
        c.data = d.get();
        c.list = diffInstance(w, instance, *d, serializeContext());
    }
    return c.list;
}

std::vector<Entity> Editor::prefabAddedObjects(Entity instance) {
    World& w = world();
    if (!w.valid(instance) || !w.has<PrefabInstance>(instance)) return {};
    return addedObjects(w, instance);
}

bool Editor::prefabPartPath(Entity e, std::string& path) {
    const Entity root = prefabInstanceRoot(e);
    if (root == kNullEntity) return false;
    const InstanceMap m = instanceMap(world(), root);
    auto it = m.pathOf.find(e);
    if (it == m.pathOf.end()) return false;
    path = it->second;
    return true;
}

std::string Editor::prefabOverrideLabel(Entity instance, const PrefabOverride& o) {
    World& w = world();
    return w.valid(instance) ? overrideLabel(w, instance, o) : std::string();
}

namespace {
bool sameTarget(const PrefabOverride& a, const PrefabOverride& b) {
    return a.target == b.target && a.component == b.component && (a.key == b.key || a.key.empty() || b.key.empty());
}
} // namespace

bool Editor::revertPrefabOverride(Entity instance, const PrefabOverride& o) {
    World& w = world();
    PrefabInstance* link = !playing() && w.valid(instance) ? w.tryGet<PrefabInstance>(instance) : nullptr;
    const ComponentInfo* info = components().find(o.component);
    if (!link || !info) return false;
    std::string error;
    std::shared_ptr<const PrefabData> d = prefabData(*this, link->source, error);
    if (!d) {
        notify("Could not revert: " + error, NotifyKind::Error);
        return false;
    }
    const InstanceMap m = instanceMap(w, instance);
    auto pe = d->byPath.find(o.target);
    auto ie = m.byPath.find(o.target);
    if (pe == d->byPath.end() || ie == m.byPath.end()) return false;
    const SerializeContext ctx = serializeContext();
    recordUndo("Revert " + o.component + (o.key.empty() ? "" : "." + o.key));
    // The file's value, with references inside the prefab pointed at this instance's parts.
    const Json fileValue = componentJson(*info, *d->world, pe->second, ctx, encodePrefab(*d));
    const EntityCodec decode = decodeWith(w, m.byPath, true);
    if (o.key.empty()) setComponentValue(w, ie->second, *info, {}, fileValue, decode, ctx);
    else if (fileValue.is_object() && fileValue.contains(o.key)) setComponentValue(w, ie->second, *info, o.key, fileValue[o.key], decode, ctx);
    link = w.tryGet<PrefabInstance>(instance);
    if (link) std::erase_if(link->overrides, [&](const PrefabOverride& x) { return sameTarget(x, o); });
    markDirty();
    return true;
}

// Writes `scratch` (a copy of the prefab, changed) to the prefab file and refreshes the
// other instances. The undo step must have been recorded before.
bool Editor::writePrefabFrom(World& scratch, Entity scratchRoot, const std::string& source, Entity except) {
    const SerializeContext ctx = serializeContext();
    Json prefab;
    std::string error;
    if (!normalizePrefab(entitiesToJson(scratch, {scratchRoot}, ctx), prefab, ctx, error) || !writeText(resolvePath(source), toPrettyString(prefab))) {
        SD_ERROR("Apply to prefab failed: {}", error.empty() ? "could not write " + resolvePath(source) : error);
        notify("Could not write " + source, NotifyKind::Error);
        return false;
    }
    forgetPrefabData(source);
    const int others = refreshPrefabInstances(source, except);
    if (others > 0) SD_INFO("Updated {} other instance(s) of {}", others, source);
    return true;
}

bool Editor::applyPrefabOverride(Entity instance, const PrefabOverride& o) {
    World& w = world();
    PrefabInstance* link = !playing() && w.valid(instance) ? w.tryGet<PrefabInstance>(instance) : nullptr;
    const ComponentInfo* info = components().find(o.component);
    if (!link || !info) return false;
    const std::string src = link->source;
    std::string error;
    std::shared_ptr<const PrefabData> d = prefabData(*this, src, error);
    if (!d) {
        notify("Could not apply: " + error, NotifyKind::Error);
        return false;
    }
    const InstanceMap m = instanceMap(w, instance);
    auto ie = m.byPath.find(o.target);
    if (ie == m.byPath.end() || !d->byPath.count(o.target)) return false;
    const SerializeContext ctx = serializeContext();
    const Json value = info->has(w, ie->second) ? componentJson(*info, w, ie->second, ctx, encodeInstance(w, m)) : Json(nullptr);

    // A fresh copy of the file, changed in that one place.
    std::shared_ptr<PrefabData> copy = loadPrefabData(d->json, ctx);
    if (!copy) return false;
    const Entity se = copy->byPath[o.target];
    const EntityCodec decode = decodeWith(*copy->world, copy->byPath, false); // outside references can't go into a prefab
    recordUndo("Apply " + o.component + (o.key.empty() ? "" : "." + o.key) + " to Prefab");
    if (o.key.empty()) setComponentValue(*copy->world, se, *info, {}, value, decode, ctx);
    else if (value.is_object() && value.contains(o.key) && info->has(*copy->world, se))
        setComponentValue(*copy->world, se, *info, o.key, value[o.key], decode, ctx);
    if (!writePrefabFrom(*copy->world, copy->root, src, instance)) {
        dropLastUndo();
        return false;
    }
    link = w.tryGet<PrefabInstance>(instance);
    if (link) std::erase_if(link->overrides, [&](const PrefabOverride& x) { return sameTarget(x, o); });
    markDirty();
    notify("Applied " + o.component + (o.key.empty() ? "" : "." + o.key) + " to " + fs::path(src).filename().string(), NotifyKind::Success);
    return true;
}

bool Editor::revertAddedObject(Entity added) {
    World& w = world();
    const Entity root = prefabInstanceRoot(added);
    if (playing() || root == kNullEntity || added == root) return false;
    std::string path;
    if (prefabPartPath(added, path)) return false; // a part of the prefab, not an added object
    recordUndo("Remove Added " + entityLabel(added));
    w.destroyWithChildren(added);
    pruneSelection();
    markDirty();
    return true;
}

bool Editor::applyAddedObject(Entity added) {
    World& w = world();
    const Entity root = prefabInstanceRoot(added);
    if (playing() || root == kNullEntity || added == root) return false;
    std::string parentPath, ignored;
    if (prefabPartPath(added, ignored) || !prefabPartPath(w.parent(added), parentPath)) return false; // only the top of an added subtree
    const std::string src = w.get<PrefabInstance>(root).source;
    std::string error;
    std::shared_ptr<const PrefabData> d = prefabData(*this, src, error);
    if (!d || !d->byPath.count(parentPath)) {
        notify("Could not apply: " + (error.empty() ? std::string("the prefab changed") : error), NotifyKind::Error);
        return false;
    }
    const SerializeContext ctx = serializeContext();
    std::shared_ptr<PrefabData> copy = loadPrefabData(d->json, ctx);
    if (!copy) return false;
    const Entity parentInFile = copy->byPath[parentPath];
    SceneResult r = instantiate(*copy->world, entitiesToJson(w, {added}, ctx), ctx);
    if (!r || r.roots.empty()) return false;
    // Last among its new siblings, as it will be in the file.
    copy->world->registry().remove<SiblingIndex>(r.roots.front());
    copy->world->setParent(r.roots.front(), parentInFile, false);
    const size_t index = copy->world->children(parentInFile).size() - 1;

    recordUndo("Apply Added " + entityLabel(added) + " to Prefab"); // also records this instance's overrides
    if (!writePrefabFrom(*copy->world, copy->root, src, root)) {
        dropLastUndo();
        return false;
    }
    // The added entities are parts of the prefab now.
    PrefabInstance& link = w.get<PrefabInstance>(root);
    for (const PrefabPart& p : partsOf(w, added, childPath(parentPath, index))) link.parts.push_back(p);
    if (std::shared_ptr<const PrefabData> now = prefabData(*this, src, error)) {
        const std::vector<PrefabOverride> overrides = link.overrides;
        syncInstance(*this, w, root, *now, overrides);
    }
    pruneSelection();
    markDirty();
    notify("Applied " + entityLabel(added) + " to " + fs::path(src).filename().string(), NotifyKind::Success);
    return true;
}

bool Editor::applyPrefab(Entity instance) {
    World& w = world();
    const PrefabInstance* link = !playing() && w.valid(instance) ? w.tryGet<PrefabInstance>(instance) : nullptr;
    if (!link || link->source.empty()) return false;
    const std::string src = link->source;
    const SerializeContext ctx = serializeContext();
    Json prefab;
    std::string error;
    if (!normalizePrefab(entitiesToJson(w, {instance}, ctx), prefab, ctx, error)) {
        SD_ERROR("Apply prefab failed: {}", error);
        notify("Could not write " + src, NotifyKind::Error);
        return false;
    }
    recordUndo("Apply Prefab"); // first: records every instance's overrides against the file as it was
    if (!writeText(resolvePath(src), toPrettyString(prefab))) {
        dropLastUndo();
        SD_ERROR("Apply prefab failed: could not write {}", resolvePath(src));
        notify("Could not write " + src, NotifyKind::Error);
        return false;
    }
    forgetPrefabData(src);
    // Everything below the instance is the prefab now, overrides and added entities included.
    PrefabInstance& own = w.get<PrefabInstance>(instance);
    own.parts = partsOf(w, instance);
    own.overrides.clear();
    if (std::shared_ptr<const PrefabData> d = prefabData(*this, src, error)) syncInstance(*this, w, instance, *d, {});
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
    std::string error;
    std::shared_ptr<const PrefabData> d = prefabData(*this, src, error);
    if (!d) {
        SD_ERROR("Revert prefab failed: {}", error);
        notify("Could not revert: " + error, NotifyKind::Error);
        return false;
    }
    recordUndo("Revert Prefab");
    // Added entities go, every override goes, the parts come back as the file has them.
    for (Entity added : addedObjects(w, instance)) w.destroyWithChildren(added);
    w.flushDestroyed();
    w.get<PrefabInstance>(instance).overrides.clear();
    syncInstance(*this, w, instance, *d, {});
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

void Editor::dropLastUndo() {
    if (m_undo.empty()) return;
    m_undo.pop_back();
    m_undoLabels.pop_back();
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

namespace {

// The "N overrides" list: every override and added object of an instance, each with
// Revert / Apply, and Revert All / Apply All at the bottom.
void drawOverridesPopup(Editor& ed, Entity root) {
    World& world = ed.world();
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const ImVec4 blue = theme::mix(pal.accent, ImVec4(0.45f, 0.7f, 1.0f, 1.0f), 0.6f);
    const std::vector<PrefabOverride> overrides = ed.prefabOverrides(root);
    const std::vector<Entity> added = ed.prefabAddedObjects(root);
    const bool editing = !ed.playing();

    ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    ImGui::Text("Overrides of %s", ed.entityLabel(root).c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("Values and entities that differ from %s", world.get<PrefabInstance>(root).source.c_str());
    ImGui::Separator();

    enum { None, RevertOne, ApplyOne, RevertAdded, ApplyAdded, RevertAll, ApplyAll } action = None;
    PrefabOverride picked;
    Entity pickedEntity = kNullEntity;
    const float rowButtons = ImGui::GetFrameHeight() * 2.0f + 4.0f * s;
    const float listW = std::max(360.0f * s, ImGui::CalcTextSize("Overrides of a long instance name here").x);
    if (overrides.empty() && added.empty()) {
        ImGui::Dummy(ImVec2(listW, 2.0f * s));
        ImGui::TextDisabled("No overrides: the instance matches the prefab.");
    } else {
        ImGui::SetNextWindowSizeConstraints(ImVec2(listW, 0.0f), ImVec2(listW, 320.0f * s));
        ImGui::BeginChild("##override_list", ImVec2(listW, 0.0f), ImGuiChildFlags_AutoResizeY);
        auto row = [&](int id, const char* icon, const ImVec4& iconColor, const std::string& text, const char* tip, Entity select) {
            ImGui::PushID(id);
            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text, iconColor);
            ImGui::TextUnformatted(icon);
            ImGui::PopStyleColor();
            ImGui::SameLine();
            const float textW = ImGui::GetContentRegionAvail().x - rowButtons - 6.0f * s;
            if (ImGui::Selectable(text.c_str(), false, ImGuiSelectableFlags_AllowOverlap, ImVec2(textW, ImGui::GetFrameHeight())) &&
                select != kNullEntity)
                ed.select(select);
            ImGui::SetItemTooltip("%s", tip);
            ImGui::SameLine(ImGui::GetContentRegionMax().x - rowButtons);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::BeginDisabled(!editing);
            const bool revert = ImGui::Button(icons ? ICON_FA_ROTATE_LEFT : "R", ImVec2(ImGui::GetFrameHeight(), 0));
            ImGui::SetItemTooltip("Revert to the prefab's value");
            ImGui::SameLine(0.0f, 4.0f * s);
            const bool apply = ImGui::Button(icons ? ICON_FA_FILE_EXPORT : "A", ImVec2(ImGui::GetFrameHeight(), 0));
            ImGui::SetItemTooltip("Apply to the prefab file (other instances update)");
            ImGui::EndDisabled();
            ImGui::PopStyleColor();
            ImGui::PopID();
            return revert ? 1 : apply ? 2 : 0;
        };
        int id = 0;
        for (const PrefabOverride& o : overrides) {
            std::string path;
            Entity target = kNullEntity;
            for (const PrefabPart& p : world.get<PrefabInstance>(root).parts)
                if (p.path == o.target) target = p.entity;
            if (o.target.empty()) target = root;
            const bool removed = o.key.empty() && o.value == "null";
            const char* icon = !icons ? "*" : o.key.empty() ? (removed ? ICON_FA_SQUARE_MINUS : ICON_FA_SQUARE_PLUS) : ICON_FA_PEN;
            const int r = row(id++, icon, removed ? pal.warn : blue, ed.prefabOverrideLabel(root, o),
                              o.key.empty() ? (removed ? "Component removed from the instance" : "Component added to the instance")
                                            : "Value changed on the instance",
                              target);
            if (r) {
                action = r == 1 ? RevertOne : ApplyOne;
                picked = o;
            }
        }
        for (Entity e : added) {
            const int r = row(id++, icons ? ICON_FA_CIRCLE_PLUS : "+", pal.success, ed.entityLabel(e) + "  (added entity)",
                              "Entity added to the instance (with its children)", e);
            if (r) {
                action = r == 1 ? RevertAdded : ApplyAdded;
                pickedEntity = e;
            }
        }
        ImGui::EndChild();
    }
    ImGui::Separator();
    const bool any = !overrides.empty() || !added.empty();
    ImGui::BeginDisabled(!editing || !any);
    if (ImGui::Button(icons ? ICON_FA_ROTATE_LEFT "  Revert All" : "Revert All")) action = RevertAll;
    ImGui::SetItemTooltip("Drop every override and added entity");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_Button), blue, 0.45f));
    if (ImGui::Button(icons ? ICON_FA_FILE_EXPORT "  Apply All" : "Apply All")) action = ApplyAll;
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Write the whole instance to the prefab file");
    ImGui::EndDisabled();

    switch (action) {
    case RevertOne: ed.revertPrefabOverride(root, picked); break;
    case ApplyOne: ed.applyPrefabOverride(root, picked); break;
    case RevertAdded: ed.revertAddedObject(pickedEntity); break;
    case ApplyAdded: ed.applyAddedObject(pickedEntity); break;
    case RevertAll: ed.revertPrefab(root); ImGui::CloseCurrentPopup(); break;
    case ApplyAll: ed.applyPrefab(root); ImGui::CloseCurrentPopup(); break;
    case None: break;
    }
}

int g_openOverrides = 0; // for captures: open the overrides list after this many header draws

} // namespace

void openPrefabOverrides() { g_openOverrides = 6; }

void clearPrefabCache() { prefabCache().clear(); }

void drawPrefabHeader(Editor& ed, Entity e) {
    World& world = ed.world();
    const Entity root = ed.prefabInstanceRoot(e);
    if (root == kNullEntity) return;
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const ImVec4 blue = theme::mix(pal.accent, ImVec4(0.45f, 0.7f, 1.0f, 1.0f), 0.6f);
    const std::string source = world.get<PrefabInstance>(root).source;
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const bool editing = !ed.playing();

    if (root != e) {
        // Inside an instance: say so, and offer the way to its root.
        std::string path;
        const bool part = ed.prefabPartPath(e, path);
        ImGui::PushStyleColor(ImGuiCol_Text, part ? blue : pal.success);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(icons ? (part ? ICON_FA_CUBES : ICON_FA_CIRCLE_PLUS) : "Prefab");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled(part ? "Part of" : "Added to");
        ImGui::SameLine();
        if (ImGui::SmallButton(ed.entityLabel(root).c_str())) ed.select(root);
        ImGui::SetItemTooltip("Select the prefab instance's root (%s)", source.c_str());
        if (part) {
            int mine = 0;
            for (const PrefabOverride& o : ed.prefabOverrides(root))
                if (o.target == path) ++mine;
            if (mine > 0) {
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Text, blue);
                ImGui::Text("%d override%s here", mine, mine == 1 ? "" : "s");
                ImGui::PopStyleColor();
            }
        } else {
            // An added entity: it can go into the prefab, or go away.
            bool topLevel = false;
            for (Entity a : ed.prefabAddedObjects(root)) topLevel = topLevel || a == e;
            if (topLevel) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("Not in the prefab file:");
                ImGui::SameLine();
                ImGui::BeginDisabled(!editing);
                if (ImGui::SmallButton(icons ? ICON_FA_FILE_EXPORT " Apply" : "Apply")) ed.applyAddedObject(e);
                ImGui::SetItemTooltip("Add this entity (and its children) to the prefab file");
                ImGui::SameLine();
                if (ImGui::SmallButton(icons ? ICON_FA_ROTATE_LEFT " Revert" : "Revert")) ed.revertAddedObject(e);
                ImGui::SetItemTooltip("Remove this entity from the instance");
                ImGui::EndDisabled();
            }
        }
        ImGui::Separator();
        return;
    }

    std::error_code ec;
    const std::string full = ed.assetAbsolute(source);
    const bool missing = !fs::exists(full, ec);
    const int overrideCount = missing ? 0 : static_cast<int>(ed.prefabOverrides(root).size() + ed.prefabAddedObjects(root).size());

    ImGui::PushID("prefab_header");
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float pad = std::round(7.0f * s);
    const float lineH = ImGui::GetTextLineHeight();
    const float buttonH = lineH + std::round(6.0f * s);
    const float width = ImGui::GetContentRegionAvail().x;
    // Three rows beside the picture: title (with the overrides pill), path, buttons.
    const float height = pad * 2.0f + lineH * 2.0f + std::round(9.0f * s) + buttonH;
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

    // Overrides pill, top right: "3 overrides" (opens the list).
    const float textX = tmax.x + pad + 2.0f * s;
    float titleRight = start.x + width - pad;
    if (!missing) {
        char pill[48];
        if (overrideCount > 0) std::snprintf(pill, sizeof(pill), "%d override%s %s", overrideCount, overrideCount == 1 ? "" : "s", icons ? ICON_FA_CARET_DOWN : "v");
        else std::snprintf(pill, sizeof(pill), "No overrides %s", icons ? ICON_FA_CARET_DOWN : "v");
        const ImVec2 ts = ImGui::CalcTextSize(pill);
        const ImVec2 pmax(start.x + width - pad, start.y + pad - 2.0f * s + lineH + 4.0f * s);
        const ImVec2 pmin(pmax.x - ts.x - 16.0f * s, start.y + pad - 2.0f * s);
        ImGui::SetCursorScreenPos(pmin);
        const bool clicked = ImGui::InvisibleButton("##overrides", ImVec2(pmax.x - pmin.x, pmax.y - pmin.y));
        const bool hovered = ImGui::IsItemHovered();
        const ImVec4 pillColor = overrideCount > 0 ? blue : pal.textDim;
        dl->AddRectFilled(pmin, pmax, theme::u32(pillColor, hovered ? 0.32f : overrideCount > 0 ? 0.2f : 0.1f), (pmax.y - pmin.y) * 0.5f);
        if (overrideCount > 0) {
            ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
            dl->AddText(ImVec2(pmin.x + 8.0f * s, pmin.y + 2.0f * s), theme::u32(pal.text), pill);
            ImGui::PopFont();
        } else {
            dl->AddText(ImVec2(pmin.x + 8.0f * s, pmin.y + 2.0f * s), theme::u32(pal.textDim), pill);
        }
        ImGui::SetItemTooltip("Values and entities of this instance that differ from the prefab");
        if (g_openOverrides > 0 && --g_openOverrides == 0) ImGui::OpenPopup("##override_popup");
        if (clicked) ImGui::OpenPopup("##override_popup");
        ImGui::SetNextWindowPos(ImVec2(pmax.x, pmax.y + 4.0f * s), ImGuiCond_Appearing, ImVec2(1.0f, 0.0f));
        if (ImGui::BeginPopup("##override_popup")) {
            drawOverridesPopup(ed, root);
            ImGui::EndPopup();
        }
        titleRight = pmin.x - 6.0f * s;
    }

    // Title line and path.
    dl->PushClipRect(ImVec2(textX, start.y), ImVec2(titleRight, start.y + height), true);
    ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    const std::string title = "Prefab  " + fileStem(source);
    dl->AddText(ImVec2(textX, start.y + pad - 1.0f * s), theme::u32(blue), title.c_str());
    ImGui::PopFont();
    dl->PopClipRect();
    dl->PushClipRect(ImVec2(textX, start.y), ImVec2(start.x + width - pad, start.y + height), true);
    const std::string sub = missing ? "Missing file: " + source : source;
    dl->AddText(ImVec2(textX, start.y + pad + lineH + 4.0f * s), theme::u32(missing ? pal.warn : pal.textDim), sub.c_str());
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
               "Apply All: write this instance (overrides and added entities) to the prefab file\nand update every other instance of it in the scene", editing))
        action = Apply;
    if (button(ICON_FA_ROTATE_LEFT, "Revert",
               "Revert All: drop every override and added entity: the instance becomes the prefab again.\nKeeps the root's Transform, Name and place in the hierarchy",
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
