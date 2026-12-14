#include "RemoteControl.h"

#include "Editor.h"
#include "gameplay/GameplaySystem.h"
#include "render/MeshLibrary.h"
#include "scene/SceneRegistry.h"
#include "scene/SettingsReflection.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

// A command failed: the message goes back to the caller as the error.
struct CommandError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using Step = std::function<bool(Json& result, std::string& error)>;

// What a command handler gets: its params, and a way to answer on a later frame.
struct Call {
    Editor& ed;
    const Json& params;
    std::function<void(Step)> deferFn;
    bool deferred = false;

    void defer(Step step) {
        deferred = true;
        deferFn(std::move(step));
    }
    bool has(const char* key) const { return params.is_object() && params.contains(key) && !params[key].is_null(); }
    template <typename T> T get(const char* key, T fallback) const {
        if (!has(key)) return fallback;
        try {
            return params[key].get<T>();
        } catch (const std::exception&) {
            throw CommandError(std::string("'") + key + "' has the wrong type");
        }
    }
    std::string str(const char* key) const {
        if (!has(key) || !params[key].is_string()) throw CommandError(std::string("missing string '") + key + "'");
        return params[key].get<std::string>();
    }
    const Json& object(const char* key) const {
        if (!has(key) || !params[key].is_object()) throw CommandError(std::string("missing object '") + key + "'");
        return params[key];
    }
};

using Handler = std::function<Json(Call&)>;

// --- Helpers --------------------------------------------------------------------------

u32 idOf(Entity e) { return entt::to_integral(e); }

bool alive(World& w, Entity e) { return e != kNullEntity && w.valid(e) && !w.pendingDestroy(e); }

Json entityRef(World& w, Entity e) {
    if (!alive(w, e)) return nullptr;
    return idOf(e);
}

std::string nameOf(World& w, Entity e) {
    if (const Name* n = w.tryGet<Name>(e)) return n->value;
    return {};
}

// An entity given as an id (number, or "#12") or a name.
Entity resolveEntity(Editor& ed, const Json& v, const std::string& what) {
    World& w = ed.world();
    if (v.is_number_integer()) {
        Entity e = static_cast<Entity>(v.get<u32>());
        if (!alive(w, e)) throw CommandError(what + " " + std::to_string(v.get<u32>()) + " doesn't exist");
        return e;
    }
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        if (s.size() > 1 && s[0] == '#') {
            char* end = nullptr;
            unsigned long id = std::strtoul(s.c_str() + 1, &end, 10);
            Entity e = static_cast<Entity>(static_cast<u32>(id));
            if (end && *end == 0 && alive(w, e)) return e;
        }
        Entity e = w.findByName(s);
        if (alive(w, e)) return e;
        throw CommandError("no " + what + " named '" + s + "' (list_entities shows names and ids)");
    }
    throw CommandError(what + " must be an id (number) or a name (string)");
}

// "entity" defaults to the selection.
Entity entityParam(Call& c, const char* key = "entity") {
    if (!c.has(key)) {
        if (std::string(key) == "entity" && c.ed.isSelectedValid()) return c.ed.selected();
        throw CommandError(std::string("missing '") + key + "' (an entity id or name)");
    }
    return resolveEntity(c.ed, c.params[key], key);
}

vec3 vec3Param(const Json& v, const char* what) {
    vec3 out;
    if (!fromJson(v, out)) throw CommandError(std::string("'") + what + "' must be [x, y, z]");
    return out;
}

vec3 eulerDegrees(const quat& q) {
    vec3 r = glm::eulerAngles(q);
    return vec3(math::degrees(r.x), math::degrees(r.y), math::degrees(r.z));
}

quat fromEulerDegrees(const vec3& deg) {
    return math::fromEuler(vec3(math::radians(deg.x), math::radians(deg.y), math::radians(deg.z)));
}

const char* typeName(FieldType t) {
    switch (t) {
    case FieldType::Bool: return "bool";
    case FieldType::Int: return "int";
    case FieldType::Float: return "float";
    case FieldType::String: return "string";
    case FieldType::Vec2: return "vec2 [x,y]";
    case FieldType::Vec3: return "vec3 [x,y,z]";
    case FieldType::Vec4: return "vec4 [x,y,z,w]";
    case FieldType::Quat: return "quat [x,y,z,w]";
    case FieldType::Entity: return "entity id";
    case FieldType::Mesh: return "mesh name";
    case FieldType::Enum: return "enum";
    case FieldType::StringList: return "string list";
    }
    return "?";
}

Json describeFields(const ComponentInfo& info) {
    Json fields = Json::array();
    for (const Field& f : info.fields) {
        Json j;
        j["name"] = f.name;
        j["type"] = typeName(f.type);
        if (f.hasRange()) j["range"] = {f.min, f.max};
        if (f.hint == Hint::Color) j["hint"] = "colour (sRGB 0..1)";
        if (f.hint == Hint::Angle) j["hint"] = f.type == FieldType::Quat ? "rotation" : "radians";
        if (!f.enumNames.empty()) j["values"] = f.enumNames;
        if (!f.tooltip.empty()) j["about"] = f.tooltip;
        fields.push_back(std::move(j));
    }
    return fields;
}

Json componentJson(const ComponentInfo& info, const void* data, const SerializeContext& ctx) {
    Json c = Json::object();
    info.toJson(data, c, ctx);
    return c;
}

Json entitySummary(Editor& ed, Entity e) {
    World& w = ed.world();
    Json j;
    j["id"] = idOf(e);
    j["name"] = nameOf(w, e);
    j["parent"] = entityRef(w, w.parent(e));
    Json comps = Json::array();
    for (const ComponentInfo& info : components())
        if (info.has(w, e) && info.name != "Name" && info.name != "Parent") comps.push_back(info.name);
    j["components"] = std::move(comps);
    return j;
}

Json entityDetail(Editor& ed, Entity e) {
    World& w = ed.world();
    SerializeContext ctx = ed.serializeContext();
    Json j;
    j["id"] = idOf(e);
    j["name"] = nameOf(w, e);
    j["parent"] = entityRef(w, w.parent(e));
    Json kids = Json::array();
    for (Entity k : w.children(e))
        if (alive(w, k)) kids.push_back(idOf(k));
    j["children"] = std::move(kids);
    if (const Transform* t = w.tryGet<Transform>(e)) {
        j["rotationEulerDegrees"] = toJson(eulerDegrees(t->rotation));
        mat4 m = w.worldMatrix(e);
        j["worldPosition"] = toJson(vec3(m[3]));
    }
    Json comps = Json::object();
    for (const ComponentInfo& info : components()) {
        if (info.name == "Name" || info.name == "Parent" || comps.contains(info.name)) continue;
        void* data = info.get(w, e);
        if (!data) continue;
        try {
            comps[info.name] = componentJson(info, data, ctx);
        } catch (const std::exception& ex) {
            comps[info.name] = std::string("<could not serialize: ") + ex.what() + ">";
        }
    }
    j["components"] = std::move(comps);
    return j;
}

// Convenience keys for Transform patches: "RotationEuler" (degrees) and "LookAt" (a point).
void expandTransformPatch(Json& patch, const Transform& current) {
    if (auto it = patch.find("RotationEuler"); it != patch.end()) {
        patch["Rotation"] = toJson(fromEulerDegrees(vec3Param(*it, "RotationEuler")));
        patch.erase("RotationEuler");
    }
    if (auto it = patch.find("LookAt"); it != patch.end()) {
        vec3 target = vec3Param(*it, "LookAt");
        vec3 pos = current.position;
        if (auto p = patch.find("Position"); p != patch.end()) pos = vec3Param(*p, "Position");
        vec3 dir = target - pos;
        if (glm::dot(dir, dir) > 1e-8f) patch["Rotation"] = toJson(math::lookRotation(dir));
        patch.erase("LookAt");
    }
}

// Applies a JSON patch to one component (adding it if missing). No undo here.
Json patchComponent(Editor& ed, Entity e, const std::string& name, Json patch, bool replace) {
    World& w = ed.world();
    const ComponentInfo* info = components().find(name);
    if (!info) {
        std::string known;
        for (const ComponentInfo& i : components()) known += (known.empty() ? "" : ", ") + i.name;
        throw CommandError("unknown component '" + name + "'. Known: " + known);
    }
    if (info->name == "Parent") throw CommandError("use reparent_entity to change the parent");
    if (!patch.is_object()) throw CommandError("'fields' must be an object of field name -> value");
    SerializeContext ctx = ed.serializeContext();
    void* data = info->get(w, e);
    if (!data) data = info->add(w, e);
    if (!data) throw CommandError("could not add " + name);
    if (info->name == "Transform") expandTransformPatch(patch, *static_cast<Transform*>(data));
    Json value = replace ? Json::object() : componentJson(*info, data, ctx);
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (!replace && !value.contains(it.key()) && info->findField(it.key()) == nullptr && !info->fields.empty()) {
            std::string known;
            for (const Field& f : info->fields) known += (known.empty() ? "" : ", ") + f.name;
            throw CommandError(name + " has no field '" + it.key() + "'. Fields: " + known);
        }
        if (it.value().is_object() && value.contains(it.key()) && value[it.key()].is_object())
            value[it.key()].merge_patch(it.value());
        else
            value[it.key()] = it.value();
    }
    info->fromJson(data, value, ctx);
    return componentJson(*info, info->get(w, e), ctx);
}

// Refuses misspelled settings, which fieldsFromJson would skip without a word.
void requireKnownFields(const ComponentInfo& info, const Json& patch, const std::string& what, const char* alsoAllowed = nullptr) {
    if (!patch.is_object()) throw CommandError(what + " must be an object of field name -> value");
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (info.findField(it.key()) || (alsoAllowed && it.key() == alsoAllowed)) continue;
        std::string known;
        for (const Field& f : info.fields) known += (known.empty() ? "" : ", ") + f.name;
        throw CommandError(what + " has no field '" + it.key() + "'. Fields: " + known);
    }
}

Json environmentJson(const Environment& env) {
    Json j;
    fieldsToJson(environmentInfo(), &env, j, {});
    Json post;
    fieldsToJson(postProcessInfo(), &env.post, post, {});
    j["Post"] = std::move(post);
    return j;
}

void applyEnvironment(Environment& env, const Json& patch) {
    requireKnownFields(environmentInfo(), patch, "environment", "Post");
    if (auto it = patch.find("Post"); it != patch.end()) requireKnownFields(postProcessInfo(), *it, "environment.Post");
    Json cur = environmentJson(env);
    cur.merge_patch(patch);
    fieldsFromJson(environmentInfo(), &env, cur, {});
    if (auto it = cur.find("Post"); it != cur.end()) fieldsFromJson(postProcessInfo(), &env.post, *it, {});
}

Json cameraJson(const Camera& cam) {
    Json j;
    j["position"] = toJson(cam.position);
    j["forward"] = toJson(cam.forward());
    j["rotation"] = toJson(cam.rotation);
    j["fovYDegrees"] = math::degrees(cam.fovY);
    j["near"] = cam.nearPlane;
    j["far"] = cam.farPlane;
    j["orthographic"] = cam.orthographic;
    if (cam.orthographic) j["orthoSize"] = cam.orthoSize;
    return j;
}

void applyCamera(Camera& cam, const Json& p) {
    if (auto it = p.find("position"); it != p.end()) cam.position = vec3Param(*it, "position");
    if (auto it = p.find("rotation"); it != p.end()) {
        quat q;
        if (!fromJson(*it, q)) throw CommandError("'rotation' must be [x, y, z, w]");
        cam.rotation = glm::normalize(q);
    }
    if (auto it = p.find("rotationEuler"); it != p.end()) cam.rotation = fromEulerDegrees(vec3Param(*it, "rotationEuler"));
    if (auto it = p.find("lookAt"); it != p.end()) cam.lookAt(vec3Param(*it, "lookAt"));
    if (auto it = p.find("fovYDegrees"); it != p.end() && it->is_number()) cam.fovY = math::radians(it->get<float>());
    if (auto it = p.find("near"); it != p.end() && it->is_number()) cam.nearPlane = it->get<float>();
    if (auto it = p.find("far"); it != p.end() && it->is_number()) cam.farPlane = it->get<float>();
    if (auto it = p.find("orthographic"); it != p.end() && it->is_boolean()) cam.orthographic = it->get<bool>();
    if (auto it = p.find("orthoSize"); it != p.end() && it->is_number()) cam.orthoSize = std::max(0.01f, it->get<float>());
}

int levelFromName(const std::string& s) {
    static const char* names[] = {"trace", "debug", "info", "warn", "error", "critical"};
    for (int i = 0; i < 6; ++i)
        if (s == names[i]) return i;
    if (s == "warning") return 3;
    throw CommandError("level must be trace, debug, info, warn, error or critical");
}

const char* levelName(int level) {
    static const char* names[] = {"trace", "debug", "info", "warn", "error", "critical", "off"};
    return names[std::clamp(level, 0, 6)];
}

Json statusJson(Editor& ed) {
    Json j;
    j["mode"] = ed.mode() == Mode::Edit ? "edit" : ed.mode() == Mode::Play ? "playing" : "paused";
    j["app"] = ed.appName();
    j["scene"] = ed.scenePath();
    j["dirty"] = ed.dirty();
    j["projectDir"] = ed.projectDir();
    j["sceneType"] = ed.settings().sceneType;
    j["entityCount"] = ed.world().size();
    j["selected"] = ed.isSelectedValid() ? Json(idOf(ed.selected())) : Json(nullptr);
    j["canUndo"] = ed.canUndo();
    j["canRedo"] = ed.canRedo();
    j["registeredSceneTypes"] = sceneNames();
    return j;
}

// Waits for a file the renderer / editor writes on a later frame.
Step waitForFile(std::string path, int maxFrames) {
    auto frames = std::make_shared<int>(0);
    return [path = std::move(path), maxFrames, frames](Json& result, std::string& error) {
        std::error_code ec;
        if (fs::exists(path, ec) && fs::file_size(path, ec) > 0) {
            ++*frames;
            if (*frames < 2) return false; // let the writer finish closing it
            result["path"] = path;
            result["bytes"] = static_cast<u64>(fs::file_size(path, ec));
            return true;
        }
        if (++*frames > maxFrames) {
            error = "the screenshot wasn't written (is the window minimized?)";
            return true;
        }
        return false;
    };
}

// A command failed half way: undo its step so it is all or nothing. While playing
// nothing is recorded (and everything is thrown away on stop anyway).
void rollback(Editor& ed) {
    if (!ed.playing() && ed.canUndo()) ed.undo();
}

void requireEdit(Editor& ed, const char* what) {
    if (ed.playing()) throw CommandError(std::string(what) + " only works in edit mode: call stop first");
}

void requireNotDirty(Call& c) {
    if (c.ed.dirty() && !c.get<bool>("discardChanges", false))
        throw CommandError("the scene has unsaved changes: save_scene first, or pass discardChanges: true");
    c.ed.discardChanges();
}

// --- Commands ---------------------------------------------------------------------------

const std::map<std::string, Handler>& commands() {
    static const std::map<std::string, Handler> table = {
        {"ping", [](Call&) { return Json{{"pong", true}}; }},
        {"get_status", [](Call& c) { return statusJson(c.ed); }},

        // --- Entities ---
        {"list_entities",
         [](Call& c) {
             World& w = c.ed.world();
             std::string filter = c.get<std::string>("nameContains", "");
             std::string comp = c.get<std::string>("withComponent", "");
             const ComponentInfo* info = comp.empty() ? nullptr : components().find(comp);
             if (!comp.empty() && !info) throw CommandError("unknown component '" + comp + "'");
             size_t limit = c.get<size_t>("limit", 500);
             std::vector<Entity> all;
             for (Entity e : w.view<Transform>()) // every entity has one
                 if (alive(w, e)) all.push_back(e);
             std::sort(all.begin(), all.end(), [](Entity a, Entity b) { return idOf(a) < idOf(b); });
             Json list = Json::array();
             size_t matched = 0;
             for (Entity e : all) {
                 if (!filter.empty()) {
                     std::string n = nameOf(w, e), f = filter;
                     auto lower = [](std::string s) {
                         for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                         return s;
                     };
                     if (lower(n).find(lower(f)) == std::string::npos) continue;
                 }
                 if (info && !info->has(w, e)) continue;
                 if (++matched <= limit) list.push_back(entitySummary(c.ed, e));
             }
             return Json{{"entities", list}, {"total", matched}, {"truncated", matched > limit}};
         }},
        {"get_entity", [](Call& c) { return entityDetail(c.ed, entityParam(c)); }},
        {"create_entity",
         [](Call& c) {
             std::string preset = c.get<std::string>("preset", "empty");
             static const char* presets[] = {"empty", "cube", "sphere", "plane", "light"};
             if (std::find(std::begin(presets), std::end(presets), preset) == std::end(presets))
                 throw CommandError("preset must be empty, cube, sphere, plane or light");
             Entity parent = c.has("parent") ? resolveEntity(c.ed, c.params["parent"], "parent") : kNullEntity;
             Entity e = c.ed.createEntity(preset, parent); // records undo
             World& w = c.ed.world();
             try {
                 if (c.has("name")) {
                     if (Name* n = w.tryGet<Name>(e)) n->value = c.str("name");
                     else w.add<Name>(e, Name{c.str("name")});
                 }
                 if (c.has("position")) w.get<Transform>(e).position = vec3Param(c.params["position"], "position");
                 if (c.has("components")) {
                     const Json& comps = c.object("components");
                     for (auto it = comps.begin(); it != comps.end(); ++it) patchComponent(c.ed, e, it.key(), it.value(), false);
                 }
             } catch (...) {
                 rollback(c.ed);
                 throw;
             }
             c.ed.select(e);
             c.ed.markDirty();
             return entityDetail(c.ed, e);
         }},
        {"spawn_model",
         [](Call& c) {
             std::string model = c.str("model");
             Entity parent = c.has("parent") ? resolveEntity(c.ed, c.params["parent"], "parent") : kNullEntity;
             Entity e = c.ed.createEntity("empty", parent);
             World& w = c.ed.world();
             try {
                 std::string name = c.get<std::string>("name", fs::path(model).stem().string());
                 if (Name* n = w.tryGet<Name>(e)) n->value = name;
                 if (c.has("position")) w.get<Transform>(e).position = vec3Param(c.params["position"], "position");
                 if (c.has("rotationEuler")) w.get<Transform>(e).rotation = fromEulerDegrees(vec3Param(c.params["rotationEuler"], "rotationEuler"));
                 if (c.has("scale")) {
                     const Json& s = c.params["scale"];
                     w.get<Transform>(e).scale = s.is_number() ? vec3(s.get<float>()) : vec3Param(s, "scale");
                 }
                 Json comp = patchComponent(c.ed, e, "ModelRenderer", Json{{"Model", model}}, false);
                 if (!comp.contains("Model") || comp["Model"].get<std::string>().empty()) {
                     throw CommandError("could not load model '" + model + "' (list_assets shows the project's .glb/.gltf files)");
                 }
             } catch (...) {
                 rollback(c.ed);
                 throw;
             }
             c.ed.select(e);
             c.ed.markDirty();
             return entityDetail(c.ed, e);
         }},
        {"set_component",
         [](Call& c) {
             Entity e = entityParam(c);
             std::string comp = c.str("component");
             const Json& fields = c.object("fields");
             c.ed.recordUndo("Set " + comp);
             Json value;
             try {
                 value = patchComponent(c.ed, e, comp, fields, c.get<bool>("replace", false));
             } catch (...) {
                 rollback(c.ed);
                 throw;
             }
             c.ed.markDirty();
             return Json{{"entity", idOf(e)}, {"component", comp}, {"value", value}};
         }},
        {"set_transform",
         [](Call& c) {
             Entity e = entityParam(c);
             Json patch = Json::object();
             if (c.has("position")) patch["Position"] = c.params["position"];
             if (c.has("rotationEuler")) patch["RotationEuler"] = c.params["rotationEuler"];
             if (c.has("lookAt")) patch["LookAt"] = c.params["lookAt"];
             if (c.has("scale")) {
                 const Json& s = c.params["scale"];
                 patch["Scale"] = s.is_number() ? toJson(vec3(s.get<float>())) : s;
             }
             if (patch.empty()) throw CommandError("give position, rotationEuler, lookAt and/or scale");
             c.ed.recordUndo("Move");
             try {
                 patchComponent(c.ed, e, "Transform", patch, false);
             } catch (...) {
                 rollback(c.ed);
                 throw;
             }
             c.ed.markDirty();
             return entityDetail(c.ed, e);
         }},
        {"remove_component",
         [](Call& c) {
             Entity e = entityParam(c);
             std::string comp = c.str("component");
             const ComponentInfo* info = components().find(comp);
             if (!info) throw CommandError("unknown component '" + comp + "'");
             if (!info->removable) throw CommandError(comp + " can't be removed");
             if (!info->has(c.ed.world(), e)) throw CommandError("the entity has no " + comp);
             c.ed.recordUndo("Remove " + comp);
             info->remove(c.ed.world(), e);
             c.ed.markDirty();
             return entitySummary(c.ed, e);
         }},
        {"rename_entity",
         [](Call& c) {
             Entity e = entityParam(c);
             c.ed.recordUndo("Rename");
             World& w = c.ed.world();
             if (Name* n = w.tryGet<Name>(e)) n->value = c.str("name");
             else w.add<Name>(e, Name{c.str("name")});
             c.ed.markDirty();
             return entitySummary(c.ed, e);
         }},
        {"delete_entity",
         [](Call& c) {
             Entity e = entityParam(c);
             c.ed.destroy(e); // with children, records undo
             return Json{{"deleted", idOf(e)}};
         }},
        {"duplicate_entity",
         [](Call& c) {
             Entity copy = c.ed.duplicate(entityParam(c));
             if (copy == kNullEntity) throw CommandError("duplicate failed");
             return entityDetail(c.ed, copy);
         }},
        {"reparent_entity",
         [](Call& c) {
             Entity e = entityParam(c);
             Entity parent = c.has("parent") ? resolveEntity(c.ed, c.params["parent"], "parent") : kNullEntity;
             if (!c.ed.reparent(e, parent)) throw CommandError("can't parent an entity under itself or its children");
             return entitySummary(c.ed, e);
         }},
        {"select_entity",
         [](Call& c) {
             Entity e = c.has("entity") ? entityParam(c) : kNullEntity;
             c.ed.select(e);
             if (e != kNullEntity && c.get<bool>("focus", true)) c.ed.focus(e);
             return Json{{"selected", e == kNullEntity ? Json(nullptr) : Json(idOf(e))}};
         }},
        {"list_component_types",
         [](Call& c) {
             std::string only = c.get<std::string>("name", "");
             Json list = Json::array();
             for (const ComponentInfo& info : components()) {
                 if (!only.empty() && info.name != only) continue;
                 Json j;
                 j["name"] = info.name;
                 if (!info.category.empty()) j["category"] = info.category;
                 if (!info.removable) j["removable"] = false;
                 j["fields"] = describeFields(info);
                 if (info.fields.empty()) j["note"] = "custom JSON: see get_entity output of an entity that has it";
                 list.push_back(std::move(j));
             }
             if (!only.empty() && list.empty()) throw CommandError("unknown component '" + only + "'");
             return Json{{"components", list}};
         }},
        {"list_meshes", [](Call& c) { return Json{{"meshes", c.ed.meshes().names()}}; }},
        {"list_assets",
         [](Call& c) {
             fs::path root = c.ed.projectDir();
             std::string sub = c.get<std::string>("folder", "");
             std::string ext = c.get<std::string>("extension", "");
             if (!ext.empty() && ext[0] != '.') ext = "." + ext;
             fs::path dir = root / sub;
             std::error_code ec;
             if (!fs::is_directory(dir, ec)) throw CommandError("no folder '" + sub + "' in the project");
             Json files = Json::array();
             size_t count = 0;
             for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
                  it != fs::recursive_directory_iterator(); it.increment(ec)) {
                 if (ec) break;
                 if (!it->is_regular_file(ec)) continue;
                 if (!ext.empty() && it->path().extension().string() != ext) continue;
                 if (++count <= 2000) files.push_back(fs::relative(it->path(), root, ec).generic_string());
             }
             return Json{{"projectDir", root.generic_string()}, {"files", files}, {"total", count}};
         }},

        // --- Scene settings, render settings, view camera ---
        {"get_scene_settings",
         [](Call& c) {
             Json j;
             j["sceneType"] = c.ed.settings().sceneType;
             j["environment"] = environmentJson(c.ed.environment());
             j["gameCamera"] = cameraJson(c.ed.settings().camera);
             return j;
         }},
        {"set_scene_settings",
         [](Call& c) {
             if (c.has("sceneType")) {
                 std::string t = c.str("sceneType");
                 if (!t.empty() && !isSceneRegistered(t)) throw CommandError("scene type '" + t + "' isn't registered");
             }
             c.ed.recordUndo("Scene settings");
             try {
                 if (c.has("sceneType")) c.ed.settings().sceneType = c.str("sceneType");
                 if (c.has("environment")) applyEnvironment(c.ed.environment(), c.params["environment"]);
                 if (c.has("gameCamera")) applyCamera(c.ed.settings().camera, c.object("gameCamera"));
             } catch (...) {
                 rollback(c.ed);
                 throw;
             }
             c.ed.markDirty();
             Json j;
             j["sceneType"] = c.ed.settings().sceneType;
             j["environment"] = environmentJson(c.ed.environment());
             j["gameCamera"] = cameraJson(c.ed.settings().camera);
             return j;
         }},
        {"get_render_settings",
         [](Call& c) {
             Json j;
             fieldsToJson(renderSettingsInfo(), &c.ed.app().renderer().settings(), j, {});
             return j;
         }},
        {"set_render_settings",
         [](Call& c) {
             RenderSettings& rs = c.ed.app().renderer().settings();
             Json cur;
             fieldsToJson(renderSettingsInfo(), &rs, cur, {});
             requireKnownFields(renderSettingsInfo(), c.object("settings"), "settings");
             cur.merge_patch(c.object("settings"));
             fieldsFromJson(renderSettingsInfo(), &rs, cur, {});
             Json j;
             fieldsToJson(renderSettingsInfo(), &rs, j, {});
             return j;
         }},
        {"describe_settings",
         [](Call&) {
             Json j;
             j["environment"] = describeFields(environmentInfo());
             j["environment.Post"] = describeFields(postProcessInfo());
             j["renderSettings"] = describeFields(renderSettingsInfo());
             return j;
         }},
        {"get_view_camera",
         [](Call& c) {
             Json j = cameraJson(c.ed.viewport().camera);
             j["throughGameCamera"] = c.ed.viewport().gameCamera;
             j["viewportSize"] = toJson(c.ed.viewport().size);
             return j;
         }},
        {"set_view_camera",
         [](Call& c) {
             auto& v = c.ed.viewport();
             c.ed.finishCameraMove();
             if (c.has("throughGameCamera")) v.gameCamera = c.get<bool>("throughGameCamera", false);
             if (c.has("view")) {
                 const std::string name = c.str("view");
                 bool known = false;
                 for (int i = 0; i <= static_cast<int>(ViewAxis::Right); ++i)
                     if (name == viewAxisName(static_cast<ViewAxis>(i)) || (i == 0 && name == "persp")) {
                         c.ed.setViewAxis(static_cast<ViewAxis>(i), false);
                         known = true;
                     }
                 if (!known) throw CommandError("'view' must be Perspective, Top, Bottom, Front, Back, Left or Right");
             }
             applyCamera(v.camera, c.params);
             if (!v.camera.orthographic && v.viewAxis != ViewAxis::Perspective) v.viewAxis = ViewAxis::Perspective;
             vec3 f = v.camera.forward();
             v.yaw = std::atan2(-f.x, -f.z);
             v.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
             v.flying = false;
             Json j = cameraJson(v.camera);
             j["throughGameCamera"] = v.gameCamera;
             return j;
         }},
        {"focus_entity",
         [](Call& c) {
             Entity e = entityParam(c);
             c.ed.select(e);
             c.ed.focus(e);
             return Json{{"focused", idOf(e)}};
         }},

        // --- Files, undo ---
        {"save_scene",
         [](Call& c) {
             requireEdit(c.ed, "save_scene");
             bool ok = c.has("path") ? c.ed.saveSceneAs(c.str("path")) : !c.ed.scenePath().empty() && c.ed.saveScene();
             if (!ok) throw CommandError(c.ed.scenePath().empty() ? "the scene has never been saved: give a path (relative to the project)"
                                                                 : "save failed (see get_log)");
             return Json{{"saved", c.ed.scenePath()}};
         }},
        {"open_scene",
         [](Call& c) {
             std::string path = c.str("path");
             requireNotDirty(c);
             if (c.ed.playing()) c.ed.stop();
             if (!c.ed.openScene(path)) throw CommandError("could not open '" + path + "' (see get_log)");
             return statusJson(c.ed);
         }},
        {"new_scene",
         [](Call& c) {
             requireNotDirty(c);
             if (c.ed.playing()) c.ed.stop();
             c.ed.newScene();
             return statusJson(c.ed);
         }},
        {"undo",
         [](Call& c) {
             if (!c.ed.canUndo()) throw CommandError("nothing to undo");
             c.ed.undo();
             return statusJson(c.ed);
         }},
        {"redo",
         [](Call& c) {
             if (!c.ed.canRedo()) throw CommandError("nothing to redo");
             c.ed.redo();
             return statusJson(c.ed);
         }},

        // --- Play ---
        {"play",
         [](Call& c) {
             c.ed.play();
             if (!c.ed.playing()) throw CommandError("play failed (see get_log)");
             return statusJson(c.ed);
         }},
        {"pause",
         [](Call& c) {
             if (!c.ed.playing()) throw CommandError("not playing");
             c.ed.pause(c.get<bool>("paused", true));
             return statusJson(c.ed);
         }},
        {"step",
         [](Call& c) {
             if (!c.ed.playing()) throw CommandError("not playing");
             c.ed.step();
             return statusJson(c.ed);
         }},
        {"stop",
         [](Call& c) {
             c.ed.stop();
             return statusJson(c.ed);
         }},
        {"wait",
         [](Call& c) {
             int frames = c.get<int>("frames", 0);
             float seconds = c.get<float>("seconds", 0.0f);
             if (frames <= 0 && seconds <= 0.0f) frames = 1;
             seconds = std::min(seconds, 60.0f);
             auto start = std::chrono::steady_clock::now();
             auto count = std::make_shared<int>(0);
             c.defer([frames, seconds, start, count](Json& result, std::string&) {
                 ++*count;
                 float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
                 if (*count < frames || elapsed < seconds) return false;
                 result["frames"] = *count;
                 result["seconds"] = elapsed;
                 return true;
             });
             return Json();
         }},
        {"get_game_state",
         [](Call& c) {
             GameplaySystem* game = c.ed.playing() ? activeGameplay() : nullptr;
             if (!game) throw CommandError(c.ed.playing() ? "the running scene has no GameplaySystem" : "not playing: call play first");
             Json j;
             game->state().toJson(j);
             return j;
         }},
        {"set_game_state",
         [](Call& c) {
             GameplaySystem* game = c.ed.playing() ? activeGameplay() : nullptr;
             if (!game) throw CommandError(c.ed.playing() ? "the running scene has no GameplaySystem" : "not playing: call play first");
             GameState& gs = game->state();
             if (c.has("flags")) {
                 const Json& flags = c.object("flags");
                 for (auto it = flags.begin(); it != flags.end(); ++it) {
                     if (!it.value().is_number_integer()) throw CommandError("flag values must be integers");
                     gs.set(it.key(), it.value().get<int>());
                 }
             }
             if (c.has("give"))
                 for (const auto& item : c.params["give"]) gs.give(item.get<std::string>());
             if (c.has("take"))
                 for (const auto& item : c.params["take"]) gs.take(item.get<std::string>());
             Json j;
             gs.toJson(j);
             return j;
         }},

        // --- Game data (items, NPCs, sequences) ---
        {"get_game_data",
         [](Call& c) {
             Json j;
             c.ed.gameData().toJson(j);
             return j;
         }},
        {"set_game_data",
         [](Call& c) {
             Json j;
             c.ed.gameData().toJson(j);
             j.merge_patch(c.object("data"));
             GameData data;
             std::vector<std::string> errors;
             if (!data.fromJson(j, &errors)) {
                 std::string msg = "game data rejected:";
                 for (const auto& e : errors) msg += "\n  " + e;
                 throw CommandError(msg);
             }
             c.ed.recordUndo("Game data");
             c.ed.gameData() = std::move(data);
             c.ed.markDirty();
             Json out;
             c.ed.gameData().toJson(out);
             Json warnings = c.ed.gameData().lint();
             return Json{{"data", out}, {"lint", warnings}};
         }},

        // --- Console, screenshots ---
        {"get_log",
         [](Call& c) {
             size_t count = c.get<size_t>("count", 100);
             int minLevel = levelFromName(c.get<std::string>("level", "info"));
             std::string contains = c.get<std::string>("contains", "");
             std::vector<Json> lines;
             {
                 std::lock_guard lock(capturedLogMutex());
                 const auto& log = capturedLog();
                 for (auto it = log.rbegin(); it != log.rend() && lines.size() < count; ++it) {
                     if (it->level < minLevel) continue;
                     if (!contains.empty() && it->text.find(contains) == std::string::npos) continue;
                     lines.push_back(Json{{"level", levelName(it->level)}, {"time", it->time}, {"source", it->source}, {"text", it->text}});
                 }
             }
             std::reverse(lines.begin(), lines.end());
             if (c.get<bool>("clear", false)) c.ed.clearLog();
             return Json{{"lines", lines}};
         }},
        {"screenshot",
         [](Call& c) {
             std::string path = c.str("path");
             std::string kind = c.get<std::string>("kind", "viewport");
             int delay = std::max(0, c.get<int>("waitFrames", 0));
             if (kind != "viewport" && kind != "editor") throw CommandError("kind must be viewport or editor");
             std::error_code ec;
             fs::path folder = fs::path(path).parent_path();
             if (!folder.empty()) fs::create_directories(folder, ec);
             if (!folder.empty() && !fs::is_directory(folder, ec)) throw CommandError("can't create the folder " + folder.string());
             fs::remove(path, ec);
             auto frames = std::make_shared<int>(0);
             auto waiting = std::make_shared<Step>();
             Editor* ed = &c.ed;
             c.defer([=](Json& result, std::string& error) {
                 if (!*waiting) {
                     if ((*frames)++ < delay) return false;
                     if (kind == "viewport") ed->app().renderer().requestCapture(path);
                     else ed->requestUiCapture(path);
                     *waiting = waitForFile(path, 120);
                     return false;
                 }
                 bool done = (*waiting)(result, error);
                 if (done && error.empty()) result["kind"] = kind;
                 return done;
             });
             return Json();
         }},
        {"quit_editor",
         [](Call& c) {
             requireNotDirty(c);
             if (c.ed.playing()) c.ed.stop();
             c.ed.requestExit();
             return Json{{"quitting", true}};
         }},
    };
    return table;
}

} // namespace

// --- RemoteControl ----------------------------------------------------------------------

RemoteControl::RemoteControl(Editor& editor, int port) : m_ed(editor), m_port(port) {
    if (port <= 0) return; // handle() only (tests)
    std::string error;
    m_server = net::LocalSocket::listen(static_cast<uint16_t>(port), &error);
    if (m_server) SD_INFO("Remote control listening on 127.0.0.1:{} (tools/mcp connects Claude here)", port);
    else SD_WARN("Remote control: can't listen on port {} ({}); is another editor running?", port, error);
}

RemoteControl::~RemoteControl() = default;

void RemoteControl::send(Client& client, const Json& id, const Json& result, const std::string& error) {
    Json reply;
    reply["id"] = id;
    if (error.empty()) reply["result"] = result.is_null() ? Json::object() : result;
    else reply["error"] = error;
    if (!client.socket.sendAll(reply.dump(-1, ' ', false, nlohmann::detail::error_handler_t::replace) + "\n")) client.closed = true;
}

Json RemoteControl::handle(const Json& request) {
    Json id = request.contains("id") ? request["id"] : Json(nullptr);
    Json reply;
    reply["id"] = id;
    std::string method = request.contains("method") && request["method"].is_string() ? request["method"].get<std::string>() : "";
    static const Json kEmpty = Json::object();
    const Json& params = request.contains("params") ? request["params"] : kEmpty;
    auto it = commands().find(method);
    if (it == commands().end()) {
        if (method == "list_commands") {
            Json names = Json::array();
            for (const auto& [name, fn] : commands()) names.push_back(name);
            reply["result"] = Json{{"commands", names}};
        } else {
            reply["error"] = "unknown method '" + method + "' (list_commands lists them)";
        }
        return reply;
    }
    Call call{m_ed, params, [this, id](Step step) { Deferred d;
        d.id = id;
        d.step = std::move(step);
        m_newDeferred.push_back(std::move(d)); }};
    try {
        Json result = it->second(call);
        if (call.deferred) reply["deferred"] = true;
        else reply["result"] = result.is_null() ? Json::object() : result;
    } catch (const CommandError& e) {
        reply["error"] = e.what();
    } catch (const std::exception& e) {
        reply["error"] = std::string("bad request: ") + e.what();
    }
    return reply;
}

void RemoteControl::run(const std::shared_ptr<Client>& client, const std::string& line) {
    Json request = Json::parse(line, nullptr, false);
    if (request.is_discarded() || !request.is_object()) {
        send(*client, nullptr, {}, "request is not a JSON object");
        return;
    }
    m_newDeferred.clear();
    Json reply = handle(request);
    if (reply.contains("deferred")) {
        for (Deferred& d : m_newDeferred) {
            d.client = client;
            m_deferred.push_back(std::move(d));
        }
        m_newDeferred.clear();
        return;
    }
    client->socket.sendAll(reply.dump(-1, ' ', false, nlohmann::detail::error_handler_t::replace) + "\n");
}

void RemoteControl::poll() {
    if (!m_server) return;
    while (net::LocalSocket s = m_server.accept()) {
        auto c = std::make_shared<Client>();
        c->socket = std::move(s);
        m_clients.push_back(std::move(c));
    }

    // Commands that answer later.
    for (size_t i = 0; i < m_deferred.size();) {
        Deferred& d = m_deferred[i];
        auto client = d.client.lock();
        Json result;
        std::string error;
        bool done = false;
        try {
            done = !client || client->closed || d.step(result, error);
        } catch (const std::exception& e) {
            error = e.what();
            done = true;
        }
        if (done) {
            if (client && !client->closed) send(*client, d.id, result, error);
            m_deferred.erase(m_deferred.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }

    for (auto& client : m_clients) {
        if (!client->socket.receive(client->buffer)) client->closed = true;
        size_t nl;
        int handled = 0;
        while ((nl = client->buffer.find('\n')) != std::string::npos && handled++ < 64) {
            std::string line = client->buffer.substr(0, nl);
            client->buffer.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) run(client, line);
        }
        if (client->buffer.size() > (64u << 20)) client->closed = true; // runaway sender
    }
    std::erase_if(m_clients, [](const std::shared_ptr<Client>& c) { return c->closed; });
}

// --- Self-test --------------------------------------------------------------------------

int runRemoteControlChecks(Editor& ed) {
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        if (!ok) ++failures;
        if (ok) SD_INFO("self-test ok: remote {}", what);
        else SD_ERROR("self-test FAILED: remote {}", what);
    };
    RemoteControl rc(ed, 0); // port 0: no socket, handle() only
    int id = 0;
    auto call = [&](const std::string& method, Json params = Json::object()) {
        return rc.handle(Json{{"id", ++id}, {"method", method}, {"params", std::move(params)}});
    };
    auto ok = [](const Json& r) { return r.contains("result"); };

    // Every editor tool the MCP server offers is a command here.
    static const char* kTools =
#include "../../tools/mcp/Tools.inc"
        ;
    Json tools = Json::parse(kTools, nullptr, false);
    check(tools.is_array() && !tools.empty(), "MCP tool list parses");
    for (const Json& t : tools)
        if (t.value("editor", false))
            check(commands().count(t["name"].get<std::string>()) == 1, "has command " + t["name"].get<std::string>());

    const size_t start = ed.world().size();
    Json r = call("create_entity", {{"preset", "cube"}, {"name", "Remote Box"}, {"position", {1, 2, 3}},
                                    {"components", {{"MeshRenderer", {{"Color", {1, 0, 0, 1}}}}}}});
    check(ok(r) && r["result"]["components"]["MeshRenderer"]["Color"][1] == 0 && r["result"]["components"]["Transform"]["Position"][1] == 2,
          "create_entity with components");
    r = call("set_transform", {{"entity", "Remote Box"}, {"rotationEuler", {0, 40, 0}}, {"scale", 2}});
    check(ok(r) && std::abs(r["result"]["rotationEulerDegrees"][1].get<float>() - 40.0f) < 0.05f &&
              r["result"]["components"]["Transform"]["Scale"][0] == 2,
          "set_transform (Euler degrees, uniform scale)");
    r = call("set_component", {{"entity", "Remote Box"}, {"component", "MeshRenderer"}, {"fields", {{"Nope", 1}}}});
    check(r.contains("error"), "set_component refuses an unknown field");
    const size_t withBox = ed.world().size();
    r = call("create_entity", {{"preset", "cube"}, {"components", {{"NoSuchComponent", Json::object()}}}});
    ed.world().flushDestroyed();
    check(r.contains("error") && ed.world().size() == withBox, "a failed create_entity leaves nothing behind");
    r = call("list_entities", {{"nameContains", "remote box"}});
    check(ok(r) && r["result"]["total"] == 1, "list_entities by name");
    r = call("get_entity", {{"entity", "Remote Box"}});
    check(ok(r) && r["result"]["name"] == "Remote Box", "get_entity by name");
    r = call("get_entity", {{"entity", 999999}});
    check(r.contains("error"), "get_entity with a bad id is an error");
    r = call("set_scene_settings", {{"environment", {{"Post", {{"Exposure", 0.25}}}}}});
    check(ok(r) && std::abs(r["result"]["environment"]["Post"]["Exposure"].get<float>() - 0.25f) < 1e-4f, "set_scene_settings (post)");
    check(call("undo").contains("result") && call("undo").contains("result") && call("undo").contains("result"), "undo");
    ed.world().flushDestroyed();
    check(ed.world().size() == start && ed.world().findByName("Remote Box") == kNullEntity, "undo removes the created entity");
    check(ok(call("list_component_types")) && ok(call("describe_settings")) && ok(call("get_render_settings")) &&
              ok(call("get_game_data")) && ok(call("get_log", {{"count", 5}})),
          "read-only commands");
    check(call("no_such_method").contains("error"), "unknown method is an error");
    check(call("set_render_settings", {{"settings", {{"No Such Setting", 1}}}}).contains("error") &&
              call("set_scene_settings", {{"environment", {{"Fgo", true}}}}).contains("error") &&
              call("set_scene_settings", {{"environment", {{"Post", {{"Exposre", 1}}}}}}).contains("error"),
          "misspelled settings are errors");
    ed.world().flushDestroyed();
    {
        std::error_code ec;
        fs::path dir = fs::temp_directory_path(ec) / "standard_remote_selftest";
        fs::remove_all(dir, ec);
        r = call("screenshot", {{"path", (dir / "new" / "shot.png").string()}});
        check(r.contains("deferred") && fs::is_directory(dir / "new", ec), "screenshot creates the folder it saves to");
        fs::remove_all(dir, ec);
    }
    {
        // A box with a wall 1 m behind where the camera would go: framing must stay on the near side.
        World& w = ed.world();
        Entity box = w.create(Transform{{500, 0, 500}, quat(1, 0, 0, 0), vec3(1.0f)}, "Framed");
        Entity wall = w.create(Transform{{500, 0, 502.5f}, quat(1, 0, 0, 0), vec3(1.0f)}, "Blocker");
        w.add<Collider>(wall, Collider::box({5.0f, 5.0f, 0.1f}));
        Camera cam;
        cam.position = {500, 0, 510};
        cam.lookAt({500, 0, 500});
        ed.frameEntity(box, cam);
        check(cam.position.z < 502.4f && cam.position.z > 501.0f, "framing comes closer than a wall in the way");
        w.get<Transform>(wall).position.z = 500.9f;
        cam.position = {500, 0, 510};
        cam.lookAt({500, 0, 500});
        ed.frameEntity(box, cam);
        check(cam.position.z < 500.8f && glm::length(cam.position - vec3(500, 0, 500)) > 1.5f, "framing turns away from a wall right behind");
        w.destroy(box);
        w.destroy(wall);
        w.flushDestroyed();
    }
    r = call("play");
    check(ok(r) && r["result"]["mode"] == "playing", "play");
    r = call("set_game_state", {{"flags", {{"remote_test", 2}}}});
    check(ok(r) && r["result"]["flags"]["remote_test"] == 2, "set_game_state while playing");
    r = call("stop");
    check(ok(r) && r["result"]["mode"] == "edit", "stop");
    check(call("get_game_state").contains("error"), "get_game_state needs play");
    while (ed.canUndo()) ed.undo();
    ed.world().flushDestroyed();
    const bool wasDirty = ed.dirty();
    call("create_entity", {{"preset", "cube"}});
    const bool dirtyAfterEdit = ed.dirty();
    call("undo");
    ed.world().flushDestroyed();
    check(!wasDirty && dirtyAfterEdit && !ed.dirty(), "undoing every change leaves nothing to save");
    return failures;
}

} // namespace sd::editor
