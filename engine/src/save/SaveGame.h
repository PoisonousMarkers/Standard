#pragma once
// Save games: a snapshot of the running Scene that can be written to a file and
// restored later (checkpoints, quicksave, save slots). Separate from scene files,
// which hold what the editor placed; a save holds the play state on top of it.
//
//   SaveData data = captureScene(scene, ctx);        // calls scene.onSave(data)
//   std::string text = saveDataToString(data);
//   ...
//   SaveData loaded;
//   if (SaveResult r = saveDataFromString(text, loaded); r) restoreScene(scene, loaded, ctx);
//
// Most games use SaveSystem (save/SaveSystem.h), which adds slots on disk, the
// globals store, play time and thumbnails.
//
// What a save holds:
//   - every entity with its reflected components (scene/Reflection.h), under its
//     entity id; references between entities (Parent, PhysicsJoint::other, Entity
//     fields of game components, entities held in script `self` tables) keep working
//     because restoreScene gives every entity back the exact id it had
//   - the scene camera and environment
//   - physics: linear and angular velocity and sleep state of every body
//   - Animator clip, time, loop and cross-fade; ParticleEmitter play state (not the
//     particles); NavAgent destinations
//   - the plain data fields of every script `self` (like hot reload keeps them)
//   - SaveData::globals (typed key/value store) and SaveData::game (free-form JSON
//     written by Scene::onSave)
//
// How restoreScene works ("in place"): the scene keeps running and is changed to
// match the save. Entities that are not in the save are destroyed (so whatever was
// destroyed since the level started stays destroyed), entities that are in it are
// created again with their saved id when missing (spawned ones come back), and
// every reflected component of a saved entity is replaced by the saved one.
// Components that aren't reflected (or are notSaved) stay as they are on entities
// that survive, so code-built scenes keep their C++-only data. Physics bodies and
// joints are rebuilt at the saved poses and the saved velocities are applied, so
// nothing jumps. Then Scene::onLoad(data) runs, then onLoad(self) of every script
// that had saved data (start(self) is not called again for those).
//
// Load into the same kind of scene the save came from (SaveMeta::sceneName names it
// when the scene was made by createScene; SaveSystem switches scenes for you). The
// scene should build its level the same way every time, so entity ids match: loading
// a scene file does that, and so does code that creates entities in a fixed order.
//
// Data-only saves (SaveOptions::world = false, Luau save.save(slot, summary, {world = false}))
// hold only the globals, the scripts' `self` data and SaveData::game: no entities, camera
// or physics. Use them when the scene is built by code (or a scene file) that may change
// between versions of the game: loading one (restoreSceneData) leaves the world alone and
// gives each script's data to the entity that now has the same name and script file
// (else the same id): its running `self` gets the saved fields and onLoad(self).
// Entity handles stored in `self` are not remapped.
//
// Not saved: tweens and timers, sounds that are playing, live particles, script
// module-level locals, and C++ state of the Scene class (write it in onSave).
// Joints are rebuilt from the restored pose, so hinge and slider limits are measured
// from where the bodies were at save time.
#include "core/Types.h"
#include "math/BigNum.h"
#include "scene/Reflection.h"
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <variant>
#include <vector>

namespace sd {

class Scene;

// Bump when the save layout changes; older files are read, newer ones refused.
inline constexpr int kSaveFormatVersion = 1;

// Typed key/value store for game-wide flags (quest stages, opened doors, coins).
// Reading with another type than was written returns the fallback, except that the
// number types (int, float, double, BigNum) convert to each other.
// `data` values are free-form JSON: tables from Luau's save.set (arrays and maps of
// numbers, strings, booleans, big numbers, vec3...), written with the same markers as
// script `self` data ({"$big": "1.5e400"}, {"$vec3": [x, y, z]}).
class SaveGlobals {
public:
    using Value = std::variant<bool, int, float, std::string, vec3, double, BigNum, Json>;

    void setBool(const std::string& key, bool value) { m_values[key] = value; }
    void setInt(const std::string& key, int value) { m_values[key] = value; }
    void setFloat(const std::string& key, float value) { m_values[key] = value; }
    void setDouble(const std::string& key, double value) { m_values[key] = value; }
    void setBig(const std::string& key, const BigNum& value) { m_values[key] = value; }
    void setString(const std::string& key, std::string value) { m_values[key] = std::move(value); }
    void setVec3(const std::string& key, const vec3& value) { m_values[key] = value; }
    void setData(const std::string& key, Json value) { m_values[key] = std::move(value); }
    void set(const std::string& key, Value value) { m_values[key] = std::move(value); }

    bool getBool(const std::string& key, bool fallback = false) const;
    int getInt(const std::string& key, int fallback = 0) const;
    float getFloat(const std::string& key, float fallback = 0.0f) const;
    double getDouble(const std::string& key, double fallback = 0.0) const;
    BigNum getBig(const std::string& key, const BigNum& fallback = {}) const;
    std::string getString(const std::string& key, const std::string& fallback = {}) const;
    vec3 getVec3(const std::string& key, const vec3& fallback = vec3(0.0f)) const;
    Json getData(const std::string& key, const Json& fallback = nullptr) const;
    const Value* find(const std::string& key) const;

    bool has(const std::string& key) const { return m_values.count(key) != 0; }
    void erase(const std::string& key) { m_values.erase(key); }
    void clear() { m_values.clear(); }
    size_t size() const { return m_values.size(); }
    const std::map<std::string, Value>& values() const { return m_values; }

    // {"key": {"int": 3}, "door": {"bool": true}, "gold": {"double": 0.1},
    //  "glow": {"big": "1.5e400"}, "owned": {"data": {...}}, ...}
    Json toJson() const;
    // Unknown types are skipped with a warning; false if `j` is not an object.
    bool fromJson(const Json& j);

private:
    std::map<std::string, Value> m_values;
};

// Shown in a load menu without restoring anything.
struct SaveMeta {
    int formatVersion = kSaveFormatVersion; // of the file layout (engine)
    int gameVersion = 0;     // the game's own data version (SaveSystem::setGameVersion)
    std::string slot;        // slot name, filled in by SaveSystem
    std::string sceneName;   // Scene::name: the registered scene type, or ""
    std::string summary;     // game-defined text ("Chapter 2 - The Mill")
    i64 timestamp = 0;       // seconds since the Unix epoch (UTC)
    double playTime = 0.0;   // seconds of play when saved
    std::string thumbnail;   // PNG file name next to the save, or ""
    bool dataOnly = false;   // no world snapshot (see "Data-only saves" above)
};

struct SaveOptions {
    // false: a data-only save (globals, script data and SaveData::game; no world).
    bool world = true;
    // false: no thumbnail (autosaves: no GPU read-back every few seconds). Saves made
    // while the app quits never get one (there is no next frame to capture).
    bool thumbnail = true;
};

struct SaveData {
    SaveMeta meta;
    SaveGlobals globals;
    Json world = Json::object(); // entities and runtime state (captureScene)
    Json game = Json::object();  // free-form, for Scene::onSave / onLoad
};

struct SaveResult {
    std::string error; // empty = success
    bool ok() const { return error.empty(); }
    explicit operator bool() const { return ok(); }
};

// Snapshot of the scene: world, camera, environment, runtime state and scripts.
// Calls the scripts' onSave(self) and then scene.onSave(data) last.
// Entities waiting for World::destroy are left out.
SaveData captureScene(Scene& scene, const SerializeContext& ctx = {});

// Puts the scene back into the saved state (see the top of this file). The save is
// checked before anything changes; on error the scene is untouched. A data-only save is
// handed to restoreSceneData.
SaveResult restoreScene(Scene& scene, const SaveData& data, const SerializeContext& ctx = {});

// Data-only: the scripts' onSave(self), their data and scene.onSave(data); meta.dataOnly set.
SaveData captureSceneData(Scene& scene);
// Data-only load: scene.onLoad(data), then every script whose entity matches a saved
// one (same name and script file, else same id and script file) gets its saved `self`
// fields written into its running `self` and onLoad(self). Entities, camera, physics
// and the other script instances are left as they are (nothing starts again).
SaveResult restoreSceneData(Scene& scene, const SaveData& data);

// File form: {"format": "standard.save", "meta": {...}, "globals": {...}, "world": {...}, "game": {...}}.
Json saveDataToJson(const SaveData& data);
std::string saveDataToString(const SaveData& data); // compact JSON
// Refuses (without throwing) files that aren't saves, are malformed, or come from
// a newer format version.
SaveResult saveDataFromJson(const Json& json, SaveData& out);
SaveResult saveDataFromString(const std::string& text, SaveData& out);
// Only the "meta" part (cheap enough for listing slots).
SaveResult saveMetaFromJson(const Json& json, SaveMeta& out);

} // namespace sd
