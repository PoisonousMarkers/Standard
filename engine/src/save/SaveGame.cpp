#include "save/SaveGame.h"
#include "animation/Animator.h"
#include "app/Scene.h"
#include "core/Log.h"
#include "core/WallClock.h"
#include "navigation/Navigation.h"
#include "particles/Particles.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "scene/SceneFile.h"
#include "scripting/ScriptEngine.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <limits>
#include <ctime>
#include <unordered_map>
#include <unordered_set>

namespace sd {

namespace {

constexpr const char* kSaveFormat = "standard.save";
using EntityId = std::underlying_type_t<Entity>;

std::string idKey(Entity e) { return std::to_string(entt::to_integral(e)); }

// "12" -> 12; nothing for text that is not a whole entity id (0 is a valid id).
std::optional<EntityId> parseId(const std::string& key) {
    EntityId raw = 0;
    const char* end = key.data() + key.size();
    auto [ptr, ec] = std::from_chars(key.data(), end, raw);
    if (key.empty() || ec != std::errc() || ptr != end) return std::nullopt;
    return raw;
}

template <typename T> void readValue(const Json& obj, const char* key, T& out) {
    auto it = obj.find(key);
    if (it == obj.end()) return;
    if constexpr (std::is_same_v<T, bool>) {
        if (it->is_boolean()) out = it->get<bool>();
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (it->is_string()) out = it->get<std::string>();
    } else if constexpr (std::is_same_v<T, int> || std::is_same_v<T, i64>) {
        if (it->is_number_integer()) out = it->get<T>();
    } else if constexpr (std::is_same_v<T, double>) {
        if (it->is_number()) out = it->get<double>();
    } else {
        fromJson(*it, out);
    }
}

// --- Runtime state that reflection doesn't cover --------------------------------------

Json animatorToJson(const Animator& a) {
    const Animator::State s = a.state();
    Json j = Json::object();
    j["clip"] = s.clip;
    j["time"] = toJson(s.time);
    j["loop"] = s.loop;
    if (s.fadeDuration > 0.0f) {
        j["fromClip"] = s.fromClip;
        j["fromTime"] = toJson(s.fromTime);
        j["fromLoop"] = s.fromLoop;
        j["fadeTime"] = toJson(s.fadeTime);
        j["fadeDuration"] = toJson(s.fadeDuration);
    }
    return j;
}

void animatorFromJson(Animator& a, const Json& j) {
    Animator::State s;
    readValue(j, "clip", s.clip);
    readValue(j, "time", s.time);
    readValue(j, "loop", s.loop);
    readValue(j, "fromClip", s.fromClip);
    readValue(j, "fromTime", s.fromTime);
    readValue(j, "fromLoop", s.fromLoop);
    readValue(j, "fadeTime", s.fadeTime);
    readValue(j, "fadeDuration", s.fadeDuration);
    a.setState(s);
}

Json runtimeToJson(Scene& scene) {
    World& world = scene.world();
    PhysicsWorld& physics = scene.physics();
    Navigation& nav = scene.navigation();
    Json runtime = Json::object();
    auto entry = [&](Entity e) -> Json& { return runtime[idKey(e)]; };

    for (auto [e, rb] : world.view<const RigidBody>().each()) {
        if (world.pendingDestroy(e) || rb.type == RigidBody::Type::Static || !physics.hasBody(e)) continue;
        Json b = Json::object();
        b["linear"] = toJson(physics.linearVelocity(e));
        b["angular"] = toJson(physics.angularVelocity(e));
        b["sleeping"] = physics.sleeping(e);
        entry(e)["body"] = std::move(b);
    }
    for (auto [e, a] : world.view<const Animator>().each())
        if (!world.pendingDestroy(e)) entry(e)["animator"] = animatorToJson(a);
    for (auto [e, p] : world.view<const ParticleEmitter>().each()) {
        if (world.pendingDestroy(e) || !p.started()) continue; // not started: autoPlay decides, as it would have
        Json j = Json::object();
        j["playing"] = p.playing();
        j["time"] = toJson(p.cycleTime());
        entry(e)["particles"] = std::move(j);
    }
    for (auto [e, agent] : world.view<const NavAgent>().each()) {
        (void)agent;
        if (world.pendingDestroy(e) || !nav.hasDestination(e)) continue;
        entry(e)["navDestination"] = toJson(nav.destination(e));
    }
    return runtime;
}

void applyRuntime(Scene& scene, const Json& runtime, const std::unordered_map<Entity, Entity>& ids) {
    World& world = scene.world();
    PhysicsWorld& physics = scene.physics();
    Navigation& nav = scene.navigation();

    // Bodies and joints are built now, at the restored poses; then the saved motion.
    physics.sync();
    for (auto [e, agent] : world.view<const NavAgent>().each()) {
        (void)agent;
        nav.stop(e); // forget destinations from before the load
    }
    if (!runtime.is_object()) return;
    for (auto it = runtime.begin(); it != runtime.end(); ++it) {
        const std::optional<EntityId> raw = parseId(it.key());
        if (!raw) continue;
        auto found = ids.find(static_cast<Entity>(*raw));
        if (found == ids.end() || !world.valid(found->second) || !it->is_object()) continue;
        const Entity e = found->second;
        const Json& j = *it;

        if (auto b = j.find("body"); b != j.end() && b->is_object() && physics.hasBody(e)) {
            vec3 linear(0.0f), angular(0.0f);
            bool sleeping = false;
            readValue(*b, "linear", linear);
            readValue(*b, "angular", angular);
            readValue(*b, "sleeping", sleeping);
            physics.setLinearVelocity(e, linear);
            physics.setAngularVelocity(e, angular);
            if (sleeping) physics.sleep(e);
            else physics.wake(e);
        }
        if (auto a = j.find("animator"); a != j.end() && a->is_object())
            if (Animator* animator = world.tryGet<Animator>(e)) animatorFromJson(*animator, *a);
        if (auto p = j.find("particles"); p != j.end() && p->is_object()) {
            if (ParticleEmitter* emitter = world.tryGet<ParticleEmitter>(e)) {
                bool playing = false;
                float time = 0.0f;
                readValue(*p, "playing", playing);
                readValue(*p, "time", time);
                if (playing) {
                    emitter->play();
                    emitter->setCycleTime(time);
                } else {
                    emitter->stop(true);
                }
            }
        }
        if (auto d = j.find("navDestination"); d != j.end()) {
            vec3 target;
            if (fromJson(*d, target) && world.has<NavAgent>(e)) nav.setDestination(e, target);
        }
    }
}

// Everything that can make a restore fail, checked before the scene is touched.
SaveResult validateWorld(const Json& w) {
    SaveResult r;
    if (!w.is_object()) {
        r.error = "the save has no world";
        return r;
    }
    auto list = w.find("entities");
    if (list == w.end() || !list->is_array()) {
        r.error = "the save's world has no entity list";
        return r;
    }
    std::unordered_set<EntityId> seen;
    for (const Json& item : *list) {
        auto id = item.is_object() ? item.find("id") : item.end();
        if (!item.is_object() || id == item.end() || !id->is_number_unsigned()) {
            r.error = "every saved entity needs an \"id\"";
            return r;
        }
        const EntityId raw = id->get<EntityId>();
        if (static_cast<Entity>(raw) == kNullEntity || !seen.insert(raw).second) {
            r.error = "saved entity id " + std::to_string(raw) + " is invalid or appears twice";
            return r;
        }
    }
    return r;
}

std::vector<Entity> liveEntities(World& world) {
    std::vector<Entity> out;
    for (Entity e : world.registry().view<Entity>())
        if (world.valid(e)) out.push_back(e);
    return out;
}

} // namespace

// --- SaveGlobals ---------------------------------------------------------------------

const SaveGlobals::Value* SaveGlobals::find(const std::string& key) const {
    auto it = m_values.find(key);
    return it != m_values.end() ? &it->second : nullptr;
}

bool SaveGlobals::getBool(const std::string& key, bool fallback) const {
    const Value* v = find(key);
    return v && std::holds_alternative<bool>(*v) ? std::get<bool>(*v) : fallback;
}

namespace {
// Any of the number types as a double.
bool numberOf(const SaveGlobals::Value* v, double& out) {
    if (!v) return false;
    if (const int* i = std::get_if<int>(v)) out = *i;
    else if (const float* f = std::get_if<float>(v)) out = *f;
    else if (const double* d = std::get_if<double>(v)) out = *d;
    else if (const BigNum* b = std::get_if<BigNum>(v)) out = b->toDouble();
    else return false;
    return true;
}
} // namespace

int SaveGlobals::getInt(const std::string& key, int fallback) const {
    const Value* v = find(key);
    if (v && std::holds_alternative<int>(*v)) return std::get<int>(*v);
    double d = 0.0;
    if (!numberOf(v, d) || !std::isfinite(d)) return fallback;
    return static_cast<int>(std::clamp(d, -2147483648.0, 2147483647.0));
}

float SaveGlobals::getFloat(const std::string& key, float fallback) const {
    double d = 0.0;
    return numberOf(find(key), d) ? static_cast<float>(d) : fallback;
}

double SaveGlobals::getDouble(const std::string& key, double fallback) const {
    double d = 0.0;
    return numberOf(find(key), d) ? d : fallback;
}

BigNum SaveGlobals::getBig(const std::string& key, const BigNum& fallback) const {
    const Value* v = find(key);
    if (v && std::holds_alternative<BigNum>(*v)) return std::get<BigNum>(*v);
    double d = 0.0;
    return numberOf(v, d) ? BigNum(d) : fallback;
}

Json SaveGlobals::getData(const std::string& key, const Json& fallback) const {
    const Value* v = find(key);
    return v && std::holds_alternative<Json>(*v) ? std::get<Json>(*v) : fallback;
}

std::string SaveGlobals::getString(const std::string& key, const std::string& fallback) const {
    const Value* v = find(key);
    return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : fallback;
}

vec3 SaveGlobals::getVec3(const std::string& key, const vec3& fallback) const {
    const Value* v = find(key);
    return v && std::holds_alternative<vec3>(*v) ? std::get<vec3>(*v) : fallback;
}

Json SaveGlobals::toJson() const {
    Json out = Json::object();
    for (const auto& [key, value] : m_values) {
        Json j = Json::object();
        std::visit(
            [&j](const auto& x) {
                using T = std::decay_t<decltype(x)>;
                if constexpr (std::is_same_v<T, bool>) j["bool"] = x;
                else if constexpr (std::is_same_v<T, int>) j["int"] = x;
                else if constexpr (std::is_same_v<T, float>) j["float"] = sd::toJson(x);
                else if constexpr (std::is_same_v<T, double>) {
                    if (std::isfinite(x)) j["double"] = x;
                    else j["double"] = std::isnan(x) ? "nan" : (x > 0.0 ? "inf" : "-inf"); // JSON has no inf
                } else if constexpr (std::is_same_v<T, BigNum>) j["big"] = x.toString();
                else if constexpr (std::is_same_v<T, std::string>) j["string"] = x;
                else if constexpr (std::is_same_v<T, Json>) j["data"] = x;
                else j["vec3"] = sd::toJson(x);
            },
            value);
        out[key] = std::move(j);
    }
    return out;
}

bool SaveGlobals::fromJson(const Json& j) {
    if (!j.is_object()) return false;
    m_values.clear();
    for (auto it = j.begin(); it != j.end(); ++it) {
        const Json& v = it.value();
        bool ok = v.is_object() && v.size() == 1;
        if (ok) {
            const auto first = v.begin();
            const std::string type = first.key();
            const Json& x = *first;
            float f = 0.0f;
            vec3 v3(0.0f);
            if (type == "bool" && x.is_boolean()) setBool(it.key(), x.get<bool>());
            else if (type == "int" && x.is_number_integer()) setInt(it.key(), x.get<int>());
            else if (type == "float" && sd::fromJson(x, f)) setFloat(it.key(), f);
            else if (type == "double" && x.is_number()) setDouble(it.key(), x.get<double>());
            else if (type == "double" && x.is_string() &&
                     (x == "inf" || x == "-inf" || x == "nan")) {
                const std::string t = x.get<std::string>();
                const double inf = std::numeric_limits<double>::infinity();
                setDouble(it.key(), t == "inf" ? inf : t == "-inf" ? -inf : std::numeric_limits<double>::quiet_NaN());
            }
            else if (type == "big" && x.is_string() && BigNum::parse(x.get<std::string>()))
                setBig(it.key(), *BigNum::parse(x.get<std::string>()));
            else if (type == "string" && x.is_string()) setString(it.key(), x.get<std::string>());
            else if (type == "vec3" && sd::fromJson(x, v3)) setVec3(it.key(), v3);
            else if (type == "data") setData(it.key(), x);
            else ok = false;
        }
        if (!ok) SD_WARN("Save load: global '{}' has an unknown type, skipped", it.key());
    }
    return true;
}

// --- Capture / restore --------------------------------------------------------------

SaveData captureScene(Scene& scene, const SerializeContext& ctx) {
    SaveData data;
    data.meta.sceneName = scene.name;
    data.meta.timestamp = wallClockSeconds();
    // Scripts first: their onSave(self) may still change the world.
    Json scripts = scene.hasScripts() ? scene.scripts().saveState() : Json::object();
    SceneSettings settings;
    settings.sceneType = scene.name;
    settings.environment = scene.environment;
    settings.camera = scene.camera;
    Json w = sceneToJson(scene.world(), settings, ctx);
    w["runtime"] = runtimeToJson(scene);
    w["scripts"] = std::move(scripts);
    data.world = std::move(w);
    scene.onSave(data);
    return data;
}

SaveData captureSceneData(Scene& scene) {
    SaveData data;
    data.meta.sceneName = scene.name;
    data.meta.timestamp = wallClockSeconds();
    data.meta.dataOnly = true;
    Json scripts = scene.hasScripts() ? scene.scripts().saveState() : Json::object();
    // Who each script belongs to, so a load can find the entity again in a rebuilt scene.
    Json keys = Json::object();
    World& world = scene.world();
    for (auto it = scripts.begin(); it != scripts.end(); ++it) {
        const std::optional<EntityId> raw = parseId(it.key());
        if (!raw) continue;
        const Entity e = static_cast<Entity>(*raw);
        if (!world.valid(e)) continue;
        Json key = Json::object();
        if (const Name* n = world.tryGet<Name>(e)) key["name"] = n->value;
        if (const Script* sc = world.tryGet<Script>(e)) key["script"] = sc->path;
        keys[it.key()] = std::move(key);
    }
    data.world = Json::object();
    data.world["scripts"] = std::move(scripts);
    data.world["scriptKeys"] = std::move(keys);
    scene.onSave(data);
    return data;
}

SaveResult restoreSceneData(Scene& scene, const SaveData& data) {
    SaveResult result;
    try {
        static const Json kEmpty = Json::object();
        auto scriptsIt = data.world.find("scripts");
        auto keysIt = data.world.find("scriptKeys");
        const Json& scripts = scriptsIt != data.world.end() && scriptsIt->is_object() ? *scriptsIt : kEmpty;
        const Json& keys = keysIt != data.world.end() && keysIt->is_object() ? *keysIt : kEmpty;
        World& world = scene.world();
        // Saved id -> entity now: same name and script file, else the same id with that file.
        std::vector<std::pair<Entity, std::string>> scripted; // entity, name
        for (auto [e, sc] : world.view<Script>().each()) {
            (void)sc;
            if (world.pendingDestroy(e)) continue;
            const Name* n = world.tryGet<Name>(e);
            scripted.emplace_back(e, n ? n->value : std::string());
        }
        Json remapped = Json::object();
        std::unordered_set<Entity> taken;
        for (auto it = scripts.begin(); it != scripts.end(); ++it) {
            std::string name, path;
            if (auto k = keys.find(it.key()); k != keys.end() && k->is_object()) {
                name = k->value("name", std::string());
                path = k->value("script", std::string());
            }
            Entity target = kNullEntity;
            int matches = 0;
            for (const auto& [e, n] : scripted) {
                if (taken.count(e) || (!path.empty() && world.get<Script>(e).path != path)) continue;
                if (!name.empty() && n == name) {
                    target = e;
                    matches++;
                }
            }
            if (matches != 1) {
                target = kNullEntity;
                const std::optional<EntityId> raw = parseId(it.key());
                const Entity same = raw ? static_cast<Entity>(*raw) : kNullEntity;
                if (raw && world.valid(same) && world.has<Script>(same) && !world.pendingDestroy(same) &&
                    !taken.count(same) && (path.empty() || world.get<Script>(same).path == path))
                    target = same;
            }
            if (target == kNullEntity) {
                SD_WARN("Save load: no entity for the script data of '{}' ({}), skipped", name, path);
                continue;
            }
            taken.insert(target);
            remapped[idKey(target)] = it.value();
        }
        // Everything that can fail is done: now the scene and the scripts see the save.
        scene.onLoad(data);
        auto view = world.view<Script>();
        if (scene.hasScripts() || view.begin() != view.end()) scene.scripts().loadState(remapped, /*keepInstances*/ true);
    } catch (const std::exception& ex) {
        result.error = std::string("restoring the save failed: ") + ex.what();
    }
    return result;
}

SaveResult restoreScene(Scene& scene, const SaveData& data, const SerializeContext& userCtx) {
    if (data.meta.dataOnly) return restoreSceneData(scene, data);
    SaveResult result = validateWorld(data.world);
    if (!result) return result;
    try {
        // Camera and environment through the scene file reader (an empty entity list).
        SceneSettings settings;
        {
            Json head = Json::object();
            for (const char* key : {"format", "version", "sceneType", "environment", "camera"})
                if (auto it = data.world.find(key); it != data.world.end()) head[key] = *it;
            head["entities"] = Json::array();
            World scratch;
            if (SceneResult r = sceneFromJson(head, scratch, &settings, userCtx); !r) {
                result.error = r.error;
                return result;
            }
        }

        World& world = scene.world();
        auto& reg = world.registry();
        const Json& list = data.world["entities"];

        // 1. Entities not in the save go (including those waiting for destroy).
        world.flushDestroyed();
        std::unordered_set<Entity> saved;
        for (const Json& item : list) saved.insert(static_cast<Entity>(item["id"].get<EntityId>()));
        for (Entity e : liveEntities(world))
            if (!saved.count(e)) world.destroyImmediate(e);

        // 2. Saved entities that are missing come back under their own id.
        std::unordered_map<Entity, Entity> ids; // saved id -> entity
        std::vector<Entity> entities;
        std::vector<bool> survived;
        for (const Json& item : list) {
            const Entity id = static_cast<Entity>(item["id"].get<EntityId>());
            Entity e = id;
            survived.push_back(reg.valid(id));
            if (!reg.valid(id)) {
                e = reg.create(id);
                if (e != id)
                    SD_WARN("Save load: entity {} came back as {} (references to it are fixed up)", entt::to_integral(id),
                            entt::to_integral(e));
            }
            ids[id] = e;
            entities.push_back(e);
        }
        SerializeContext ctx = userCtx;
        ctx.mapEntity = [&ids](Entity s) {
            auto it = ids.find(s);
            return it != ids.end() ? it->second : kNullEntity;
        };

        // 3. Every saved component replaces the entity's reflected ones. A component of a
        // surviving entity that saves exactly as it was saved is put back as it is (it may
        // hold what a file can't: a mesh made in code, collision points, live particles);
        // still removed and added again, so physics and the rest rebuild from it.
        const Entity scratch = reg.create(); // holds the kept components meanwhile
        for (size_t i = 0; i < list.size(); ++i) {
            const Entity e = entities[i];
            auto comps = list[i].find("components");
            const bool hasComps = comps != list[i].end() && comps->is_object();
            std::vector<const ComponentInfo*> kept;
            for (const ComponentInfo& info : components()) {
                if (!info.saved || !info.has(world, e)) continue;
                if (survived[i] && hasComps) {
                    if (auto it = comps->find(info.name); it != comps->end()) {
                        Json now = Json::object();
                        info.toJson(info.get(world, e), now, userCtx);
                        if (now == *it) {
                            info.copy(world, e, scratch);
                            kept.push_back(&info);
                        }
                    }
                }
                info.remove(world, e);
            }
            reg.remove<UnknownComponents>(e);
            if (!hasComps) continue;
            for (auto it = comps->begin(); it != comps->end(); ++it) {
                const ComponentInfo* info = components().find(it.key());
                if (!info) {
                    reg.get_or_emplace<UnknownComponents>(e).json[it.key()] = it.value().dump();
                    continue;
                }
                if (!info->saved) continue;
                if (std::find(kept.begin(), kept.end(), info) != kept.end()) {
                    info->copy(world, scratch, e);
                    info->remove(world, scratch);
                    continue;
                }
                try {
                    info->fromJson(info->add(world, e), it.value(), ctx);
                } catch (const std::exception& ex) {
                    SD_WARN("Save load: component '{}' failed to load: {}", it.key(), ex.what());
                }
            }
        }
        world.destroyImmediate(scratch);
        for (Entity e : entities) {
            const Transform& t = reg.get_or_emplace<Transform>(e);
            reg.emplace_or_replace<PreviousTransform>(e, PreviousTransform{t}); // no interpolation smear
            if (const Parent* p = reg.try_get<Parent>(e); p && (!reg.valid(p->value) || p->value == e)) reg.remove<Parent>(e);
        }

        scene.camera = settings.camera;
        scene.environment = settings.environment;

        // 4. Physics, animation, particles, navigation.
        static const Json kEmpty = Json::object();
        auto runtime = data.world.find("runtime");
        applyRuntime(scene, runtime != data.world.end() ? *runtime : kEmpty, ids);

        // 5. Game hooks, then the scripts' data and their onLoad(self).
        scene.onLoad(data);
        auto scripts = data.world.find("scripts");
        auto view = world.view<Script>();
        if (scene.hasScripts() || view.begin() != view.end())
            scene.scripts().loadState(scripts != data.world.end() ? *scripts : kEmpty);
    } catch (const std::exception& ex) {
        result.error = std::string("restoring the save failed: ") + ex.what();
    }
    return result;
}

// --- File form ----------------------------------------------------------------------

Json saveDataToJson(const SaveData& data) {
    Json meta = Json::object();
    meta["formatVersion"] = kSaveFormatVersion;
    meta["gameVersion"] = data.meta.gameVersion;
    meta["slot"] = data.meta.slot;
    meta["scene"] = data.meta.sceneName;
    meta["summary"] = data.meta.summary;
    meta["timestamp"] = data.meta.timestamp;
    meta["playTime"] = data.meta.playTime;
    meta["thumbnail"] = data.meta.thumbnail;
    if (data.meta.dataOnly) meta["dataOnly"] = true;
    Json j = Json::object();
    j["format"] = kSaveFormat;
    j["meta"] = std::move(meta);
    j["globals"] = data.globals.toJson();
    j["world"] = data.world;
    j["game"] = data.game;
    return j;
}

std::string saveDataToString(const SaveData& data) {
    return saveDataToJson(data).dump(-1, ' ', false, Json::error_handler_t::replace);
}

SaveResult saveMetaFromJson(const Json& j, SaveMeta& out) {
    SaveResult r;
    std::string format;
    if (j.is_object()) readValue(j, "format", format);
    if (format != kSaveFormat) {
        r.error = "not a save file";
        return r;
    }
    auto meta = j.find("meta");
    if (meta == j.end() || !meta->is_object()) {
        r.error = "the save has no \"meta\" section";
        return r;
    }
    SaveMeta m;
    m.formatVersion = 0;
    readValue(*meta, "formatVersion", m.formatVersion);
    if (m.formatVersion <= 0) {
        r.error = "the save has no format version";
        return r;
    }
    if (m.formatVersion > kSaveFormatVersion) {
        r.error = "the save was made by a newer version of the engine (save format " + std::to_string(m.formatVersion) +
                  ", this build reads up to " + std::to_string(kSaveFormatVersion) + ")";
        return r;
    }
    readValue(*meta, "gameVersion", m.gameVersion);
    readValue(*meta, "slot", m.slot);
    readValue(*meta, "scene", m.sceneName);
    readValue(*meta, "summary", m.summary);
    readValue(*meta, "timestamp", m.timestamp);
    readValue(*meta, "playTime", m.playTime);
    readValue(*meta, "thumbnail", m.thumbnail);
    readValue(*meta, "dataOnly", m.dataOnly);
    out = std::move(m);
    return r;
}

SaveResult saveDataFromJson(const Json& j, SaveData& out) {
    try {
        SaveData data;
        SaveResult r = saveMetaFromJson(j, data.meta);
        if (!r) return r;
        if (auto g = j.find("globals"); g != j.end() && !data.globals.fromJson(*g)) {
            r.error = "\"globals\" should be an object";
            return r;
        }
        auto w = j.find("world");
        if (data.meta.dataOnly) {
            if (w != j.end() && w->is_object()) data.world = *w;
        } else {
            if (w == j.end()) {
                r.error = "the save has no world";
                return r;
            }
            if (r = validateWorld(*w); !r) return r;
            data.world = *w;
        }
        if (auto g = j.find("game"); g != j.end()) data.game = *g;
        out = std::move(data);
        return r;
    } catch (const std::exception& ex) {
        SaveResult r;
        r.error = std::string("invalid save: ") + ex.what();
        return r;
    }
}

namespace {
// How deep the brackets of a JSON text go. The parser takes any depth, but copying what it
// returns is recursive, and no save comes near this limit.
constexpr int kMaxNesting = 256;
bool nestedTooDeep(const std::string& text) {
    int depth = 0;
    bool quoted = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '\\') ++i;
            else if (c == '"') quoted = false;
        } else if (c == '"') quoted = true;
        else if (c == '[' || c == '{') {
            if (++depth > kMaxNesting) return true;
        } else if (c == ']' || c == '}') --depth;
    }
    return false;
}
} // namespace

SaveResult saveDataFromString(const std::string& text, SaveData& out) {
    if (nestedTooDeep(text)) {
        SaveResult r;
        r.error = "the save is nested too deep (damaged file?)";
        return r;
    }
    Json j = Json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        SaveResult r;
        r.error = "the save is not valid JSON (damaged file?)";
        return r;
    }
    return saveDataFromJson(j, out);
}

} // namespace sd
