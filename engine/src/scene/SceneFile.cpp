#include "scene/SceneFile.h"
#include "scene/SettingsReflection.h"
#include "core/Log.h"
#include "scene/Components.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace sd {

namespace {

constexpr const char* kSceneFormat = "standard.scene";
constexpr const char* kEntitiesFormat = "standard.entities";
constexpr int kVersion = 1;

using EntityId = std::underlying_type_t<Entity>;

std::string dumpCompact(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

// --- Pretty printing ---------------------------------------------------------------

void writePretty(std::string& out, const Json& j, int indent) {
    auto newline = [&](int n) {
        out += '\n';
        out.append(static_cast<size_t>(n), ' ');
    };
    if (j.is_object() && !j.empty()) {
        out += '{';
        bool first = true;
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (!first) out += ',';
            first = false;
            newline(indent + 2);
            out += dumpCompact(Json(it.key()));
            out += ": ";
            writePretty(out, it.value(), indent + 2);
        }
        newline(indent);
        out += '}';
    } else if (j.is_array() && !j.empty()) {
        // Vectors and other lists of plain values stay on one line.
        bool flat = std::none_of(j.begin(), j.end(), [](const Json& e) { return e.is_structured(); });
        out += '[';
        bool first = true;
        for (const Json& e : j) {
            if (!first) out += flat ? ", " : ",";
            first = false;
            if (!flat) newline(indent + 2);
            writePretty(out, e, indent + 2);
        }
        if (!flat) newline(indent);
        out += ']';
    } else {
        out += dumpCompact(j);
    }
}

// --- Settings ----------------------------------------------------------------------

Json environmentToJson(const Environment& env) {
    Json j;
    fieldsToJson(environmentInfo(), &env, j, {});
    Json post;
    fieldsToJson(postProcessInfo(), &env.post, post, {});
    j["Post"] = std::move(post);
    return j;
}

Json cameraToJson(const Camera& cam) {
    Json j = Json::object();
    j["position"] = toJson(cam.position);
    j["rotation"] = toJson(cam.rotation);
    j["fovY"] = toJson(cam.fovY);
    j["near"] = toJson(cam.nearPlane);
    j["far"] = toJson(cam.farPlane);
    return j;
}

// Missing or malformed keys keep the default.
template <typename V> void read(const Json& obj, const char* key, V& out) {
    if (auto it = obj.find(key); it != obj.end() && !fromJson(*it, out))
        SD_WARN("Scene load: setting '{}' has an unexpected value, keeping the default", key);
}

void read(const Json& obj, const char* key, bool& out) {
    if (auto it = obj.find(key); it != obj.end() && it->is_boolean()) out = it->get<bool>();
}

void settingsFromJson(const Json& j, SceneSettings& s) {
    s = SceneSettings{};
    if (auto it = j.find("sceneType"); it != j.end() && it->is_string()) s.sceneType = it->get<std::string>();
    if (auto it = j.find("environment"); it != j.end() && it->is_object()) {
        fieldsFromJson(environmentInfo(), &s.environment, *it, {});
        if (auto post = it->find("Post"); post != it->end()) fieldsFromJson(postProcessInfo(), &s.environment.post, *post, {});
        // Scene files from before the renderer rebuild used camelCase keys.
        read(*it, "clearColor", s.environment.clearColor);
        read(*it, "ambient", s.environment.ambient);
        read(*it, "fog", s.environment.fog);
        read(*it, "fogColor", s.environment.fogColor);
        read(*it, "fogStart", s.environment.fogStart);
        read(*it, "fogEnd", s.environment.fogEnd);
    }
    if (auto it = j.find("camera"); it != j.end() && it->is_object()) {
        read(*it, "position", s.camera.position);
        read(*it, "rotation", s.camera.rotation);
        read(*it, "fovY", s.camera.fovY);
        read(*it, "near", s.camera.nearPlane);
        read(*it, "far", s.camera.farPlane);
    }
}

// --- Saving entities ---------------------------------------------------------------

bool byId(Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); }

Json entityToJson(World& world, Entity e, const SerializeContext& ctx) {
    Json comps = Json::object();
    for (const ComponentInfo& info : components()) {
        if (!info.saved || comps.contains(info.name)) continue;
        const void* data = info.get(world, e);
        if (!data) continue;
        Json c = Json::object();
        try {
            info.toJson(data, c, ctx);
        } catch (const std::exception& ex) {
            SD_WARN("Scene save: component '{}' failed to save: {}", info.name, ex.what());
            continue;
        }
        comps[info.name] = std::move(c);
    }
    // Data for components this build doesn't have goes back out untouched.
    if (const auto* unknown = world.registry().try_get<UnknownComponents>(e)) {
        for (const auto& [name, text] : unknown->json) {
            if (comps.contains(name)) continue; // it has become a known component since
            Json c = Json::parse(text, nullptr, false);
            if (!c.is_discarded()) comps[name] = std::move(c);
        }
    }
    Json j = Json::object();
    j["id"] = entt::to_integral(e);
    j["components"] = std::move(comps);
    return j;
}

Json entitiesArray(const World& constWorld, std::vector<Entity> entities, const SerializeContext& ctx) {
    // The type-erased getters take World&; saving only reads through them.
    World& world = const_cast<World&>(constWorld);
    std::sort(entities.begin(), entities.end(), byId);
    entities.erase(std::unique(entities.begin(), entities.end()), entities.end());
    Json arr = Json::array();
    for (Entity e : entities) {
        if (!world.valid(e) || world.pendingDestroy(e)) continue;
        arr.push_back(entityToJson(world, e, ctx));
    }
    return arr;
}

std::vector<Entity> allEntities(const World& world) {
    std::vector<Entity> out;
    for (Entity e : world.registry().view<Entity>())
        if (world.valid(e)) out.push_back(e);
    return out;
}

// --- Loading entities --------------------------------------------------------------

enum class OutsideRefs { Clear, KeepIfAlive };

// `j` is a scene or an entity list. Validates everything that can make the load
// fail before touching the world.
SceneResult loadEntities(const Json& j, World& world, const SerializeContext& userCtx, OutsideRefs outside) {
    SceneResult result;
    if (!j.is_object()) {
        result.error = "not a scene: the top level should be a JSON object";
        return result;
    }
    auto format = j.find("format");
    if (format == j.end() || !format->is_string() || (*format != kSceneFormat && *format != kEntitiesFormat)) {
        result.error = std::string("not a scene: \"format\" should be \"") + kSceneFormat + "\"";
        return result;
    }
    if (auto v = j.find("version"); v != j.end() && v->is_number_integer() && v->get<int>() > kVersion) {
        result.error = "the scene was saved by a newer version of the engine (file version " +
                       std::to_string(v->get<int>()) + ", this build reads up to " + std::to_string(kVersion) + ")";
        return result;
    }
    static const Json kNoEntities = Json::array();
    auto found = j.find("entities");
    const Json& list = found != j.end() ? *found : kNoEntities;
    if (!list.is_array()) {
        result.error = "\"entities\" should be an array";
        return result;
    }
    for (const Json& item : list) {
        if (!item.is_object()) {
            result.error = "every entry of \"entities\" should be an object";
            return result;
        }
    }

    auto& reg = world.registry();
    // Only an empty world can hand out the saved ids.
    const bool preserveIds = allEntities(world).empty();

    // 1. Create every entity, so references can be resolved whatever the order.
    std::unordered_map<Entity, Entity> created; // saved id -> new entity
    for (const Json& item : list) {
        auto id = item.find("id");
        Entity e;
        if (id != item.end() && id->is_number_unsigned()) {
            Entity saved = static_cast<Entity>(id->get<EntityId>());
            e = preserveIds ? reg.create(saved) : reg.create();
            if (!created.emplace(saved, e).second) SD_WARN("Scene load: entity id {} appears twice", id->get<EntityId>());
        } else {
            e = reg.create();
        }
        result.entities.push_back(e);
    }

    const std::unordered_set<Entity> createdSet(result.entities.begin(), result.entities.end());
    SerializeContext ctx = userCtx;
    ctx.mapEntity = [&](Entity saved) {
        if (saved == kNullEntity) return kNullEntity;
        if (auto it = created.find(saved); it != created.end()) return it->second;
        // An outside reference only counts if that entity was here before the load;
        // a new entity may happen to have received the same id.
        if (outside == OutsideRefs::KeepIfAlive && world.valid(saved) && !createdSet.count(saved)) return saved;
        return kNullEntity;
    };

    // 2. Components.
    for (size_t i = 0; i < list.size(); ++i) {
        Entity e = result.entities[i];
        auto comps = list[i].find("components");
        if (comps == list[i].end() || !comps->is_object()) continue;
        for (auto it = comps->begin(); it != comps->end(); ++it) {
            const ComponentInfo* info = components().find(it.key());
            if (!info) {
                SD_WARN("Scene load: unknown component '{}' (kept as raw data)", it.key());
                reg.get_or_emplace<UnknownComponents>(e).json[it.key()] = dumpCompact(it.value());
                continue;
            }
            if (!info->saved) continue;
            try {
                info->fromJson(info->add(world, e), it.value(), ctx);
            } catch (const std::exception& ex) {
                SD_WARN("Scene load: component '{}' failed to load: {}", it.key(), ex.what());
            }
        }
    }

    // 3. What World::create guarantees, and the list of roots.
    for (Entity e : result.entities) {
        const Transform& t = reg.get_or_emplace<Transform>(e);
        reg.emplace_or_replace<PreviousTransform>(e, PreviousTransform{t});
        if (const Parent* p = reg.try_get<Parent>(e); p && (!reg.valid(p->value) || p->value == e)) reg.remove<Parent>(e);
        const Parent* p = reg.try_get<Parent>(e);
        if (!p || !createdSet.count(p->value)) result.roots.push_back(e);
    }
    return result;
}

// Runs a load so that no exception leaves the API.
template <typename Fn> SceneResult guarded(Fn&& fn) {
    try {
        return fn();
    } catch (const std::exception& ex) {
        SceneResult r;
        r.error = ex.what();
        return r;
    }
}

bool parse(const std::string& text, Json& out, std::string& error) {
    try {
        out = Json::parse(text);
        return true;
    } catch (const std::exception& ex) {
        error = std::string("invalid JSON: ") + ex.what();
        return false;
    }
}

} // namespace

std::string toPrettyString(const Json& json) {
    std::string out;
    writePretty(out, json, 0);
    out += '\n';
    return out;
}

// --- Whole scenes -------------------------------------------------------------------

Json sceneToJson(const World& world, const SceneSettings& settings, const SerializeContext& ctx) {
    Json j = Json::object();
    j["format"] = kSceneFormat;
    j["version"] = kVersion;
    j["sceneType"] = settings.sceneType;
    j["environment"] = environmentToJson(settings.environment);
    j["camera"] = cameraToJson(settings.camera);
    j["entities"] = entitiesArray(world, allEntities(world), ctx);
    return j;
}

std::string sceneToString(const World& world, const SceneSettings& settings, const SerializeContext& ctx) {
    return toPrettyString(sceneToJson(world, settings, ctx));
}

SceneResult saveSceneFile(const std::string& path, const World& world, const SceneSettings& settings,
                          const SerializeContext& ctx) {
    return guarded([&] {
        SceneResult r;
        std::string text = sceneToString(world, settings, ctx);
        // Write next to the target and rename, so a crash can't leave half a scene.
        std::string temp = path + ".tmp";
        {
            std::ofstream file(temp, std::ios::binary | std::ios::trunc);
            file.write(text.data(), static_cast<std::streamsize>(text.size()));
            file.close();
            if (!file) {
                r.error = "can't write '" + temp + "'";
                return r;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            r.error = "can't write '" + path + "': " + ec.message();
            std::filesystem::remove(temp, ec);
        }
        return r;
    });
}

SceneResult sceneFromJson(const Json& json, World& world, SceneSettings* settings, const SerializeContext& ctx) {
    return guarded([&] {
        SceneResult r = loadEntities(json, world, ctx, OutsideRefs::Clear);
        if (r && settings) settingsFromJson(json, *settings);
        return r;
    });
}

SceneResult sceneFromString(const std::string& text, World& world, SceneSettings* settings, const SerializeContext& ctx) {
    Json json;
    SceneResult r;
    if (!parse(text, json, r.error)) return r;
    return sceneFromJson(json, world, settings, ctx);
}

SceneResult loadSceneFile(const std::string& path, World& world, SceneSettings* settings, const SerializeContext& ctx) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        SceneResult r;
        r.error = "can't open '" + path + "'";
        return r;
    }
    std::stringstream text;
    text << file.rdbuf();
    SceneResult r = sceneFromString(text.str(), world, settings, ctx);
    if (!r) r.error = path + ": " + r.error;
    return r;
}

// --- Parts of a scene -----------------------------------------------------------------

Json entitiesToJson(const World& world, const std::vector<Entity>& roots, const SerializeContext& ctx) {
    // Children of every entity, built once.
    std::unordered_map<Entity, std::vector<Entity>> children;
    for (auto [e, p] : world.registry().view<Parent>().each()) children[p.value].push_back(e);

    std::vector<Entity> all;
    std::unordered_set<Entity> seen; // also stops a corrupt parent cycle
    std::vector<Entity> stack(roots.begin(), roots.end());
    while (!stack.empty()) {
        Entity e = stack.back();
        stack.pop_back();
        if (!world.valid(e) || !seen.insert(e).second) continue;
        all.push_back(e);
        if (auto it = children.find(e); it != children.end()) stack.insert(stack.end(), it->second.begin(), it->second.end());
    }

    Json j = Json::object();
    j["format"] = kEntitiesFormat;
    j["version"] = kVersion;
    j["entities"] = entitiesArray(world, std::move(all), ctx);
    return j;
}

std::string entitiesToString(const World& world, const std::vector<Entity>& roots, const SerializeContext& ctx) {
    return toPrettyString(entitiesToJson(world, roots, ctx));
}

SceneResult instantiate(World& world, const Json& json, const SerializeContext& ctx) {
    return guarded([&] { return loadEntities(json, world, ctx, OutsideRefs::KeepIfAlive); });
}

SceneResult instantiateFromString(World& world, const std::string& text, const SerializeContext& ctx) {
    Json json;
    SceneResult r;
    if (!parse(text, json, r.error)) return r;
    return instantiate(world, json, ctx);
}

} // namespace sd
