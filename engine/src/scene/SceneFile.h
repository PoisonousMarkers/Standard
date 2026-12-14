#pragma once
// Scene files: a World (every reflected component, see Reflection.h) plus the
// scene settings, as readable JSON.
//
//   SerializeContext ctx{.meshes = &meshLibrary};    // so MeshRef fields are saved by name
//
//   saveSceneFile("levels/cave.scene", world, {"LanternLevel", environment, camera}, ctx);
//
//   SceneSettings settings;
//   world.clear();
//   if (SceneResult r = loadSceneFile("levels/cave.scene", world, &settings, ctx); !r)
//       SD_ERROR("{}", r.error);
//
// Entity ids: loading into an EMPTY world gives every entity the id it was saved
// with, so a copy made for Play mode keeps all entity handles valid:
//   sceneFromJson(sceneToJson(editWorld, {}, ctx), playWorld, nullptr, ctx);
// Loading into a world that already has entities creates new ids and fixes up
// every Entity field (Parent and game components) to match.
//
// Duplicate / copy / paste work on an entity with all of its children:
//   std::string clip = entitiesToString(world, {selected}, ctx);
//   Entity copy = instantiateFromString(world, clip, ctx).roots[0];
//
// Nothing here throws; loading reports problems in SceneResult::error and
// changes nothing when the file as a whole is unusable.
#include "render/Camera.h"
#include "render/Renderer.h"
#include "scene/Reflection.h"
#include "scene/World.h"
#include <map>
#include <string>
#include <vector>

namespace sd {

// What a scene file stores besides the entities.
struct SceneSettings {
    std::string sceneType; // name given to registerScene (SceneRegistry.h), or ""
    Environment environment;
    Camera camera;
};

struct SceneResult {
    std::string error;            // empty = success
    std::vector<Entity> entities; // load: every entity created, in file order
    std::vector<Entity> roots;    // load: the ones whose parent wasn't in the JSON

    bool ok() const { return error.empty(); }
    explicit operator bool() const { return ok(); }
};

// Components a file contains but this build doesn't know (say, a scene from a
// game the editor wasn't built with). They are kept as raw JSON text and
// written back on save, so opening and re-saving a scene loses nothing.
// Entity ids inside them can't be fixed up when ids are remapped.
struct UnknownComponents {
    std::map<std::string, std::string> json; // component name -> its JSON
};

// --- Whole scenes -------------------------------------------------------------------
// Entities are written in id order; entities waiting for World::destroy are skipped.
Json sceneToJson(const World& world, const SceneSettings& settings = {}, const SerializeContext& ctx = {});
std::string sceneToString(const World& world, const SceneSettings& settings = {}, const SerializeContext& ctx = {});
SceneResult saveSceneFile(const std::string& path, const World& world, const SceneSettings& settings = {},
                          const SerializeContext& ctx = {});

// Adds the scene's entities to `world` (call world.clear() first to replace it).
// `settings`, if given, receives the file's settings (defaults for missing ones).
SceneResult sceneFromJson(const Json& json, World& world, SceneSettings* settings = nullptr,
                          const SerializeContext& ctx = {});
SceneResult sceneFromString(const std::string& text, World& world, SceneSettings* settings = nullptr,
                            const SerializeContext& ctx = {});
SceneResult loadSceneFile(const std::string& path, World& world, SceneSettings* settings = nullptr,
                          const SerializeContext& ctx = {});

// --- Parts of a scene (duplicate, copy / paste, prefabs) ----------------------------
// The given entities and all of their descendants.
Json entitiesToJson(const World& world, const std::vector<Entity>& roots, const SerializeContext& ctx = {});
std::string entitiesToString(const World& world, const std::vector<Entity>& roots, const SerializeContext& ctx = {});

// Creates new entities from entitiesToJson output (a whole scene works too).
// References between the copied entities point at the copies. References to
// other entities are kept while that entity exists in `world` - so a duplicate
// stays under the same parent - and cleared otherwise.
SceneResult instantiate(World& world, const Json& json, const SerializeContext& ctx = {});
SceneResult instantiateFromString(World& world, const std::string& text, const SerializeContext& ctx = {});

// The pretty-printer used for files: one line per field, short arrays inline.
std::string toPrettyString(const Json& json);

} // namespace sd
