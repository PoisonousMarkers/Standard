#pragma once
// Splits one scene into streaming cells on a square XZ grid: every root entity goes
// to the cell its position falls in, together with all of its descendants, and each
// non-empty cell is written as a scene file next to a manifest for WorldStreamer.
//
//   SceneSplitOptions opts;
//   opts.cellSize = 32.0f;
//   opts.outputDir = "assets/levels/island";
//   opts.name = "island";                       // island_0_0.scene ..., island.streaming.json
//   SceneSplitResult r = splitSceneFile("assets/levels/island.scene", opts);
//   if (!r) SD_ERROR("{}", r.error);
//
// Works on the JSON, so components are copied exactly (nothing is loaded and no GPU
// is needed); entity ids are kept. A cell's bounds are its grid square in X and Z and
// the height range of its roots plus verticalMargin. The sandbox has a command line
// for it: sandbox --split-scene <scene> <outputDir> [cellSize] [name].
#include "math/Geometry.h"
#include "scene/Reflection.h"
#include "streaming/WorldStreamer.h"
#include <functional>
#include <string>
#include <vector>

namespace sd {

struct SceneSplitOptions {
    float cellSize = 32.0f;     // grid square side in metres
    vec2 origin{0.0f};          // grid corner (x, z)
    std::string outputDir;      // created if missing; "" = only fill in the result, write nothing
    std::string name = "level"; // file prefix: <name>_<ix>_<iz>.scene and <name>.streaming.json
    float loadRadius = 48.0f;
    float unloadRadius = 72.0f;
    float verticalMargin = 4.0f;
    // Optional: return false to leave a root (and its children) out of every cell
    // (for things that should always be loaded; keep them in a separate scene).
    std::function<bool(const Json& entity)> filter = {};
};

struct SceneSplitResult {
    std::string error;                 // empty = success
    StreamingManifest manifest;        // cell files relative to outputDir
    std::string manifestPath;          // "" when nothing was written
    std::vector<Json> cellScenes;      // the scene JSON of each cell, in manifest order
    size_t entities = 0;               // written to cells
    size_t skipped = 0;                // left out by the filter

    bool ok() const { return error.empty(); }
    explicit operator bool() const { return ok(); }
};

SceneSplitResult splitScene(const Json& scene, const SceneSplitOptions& options);
SceneSplitResult splitSceneFile(const std::string& scenePath, const SceneSplitOptions& options);
// The World as sceneToJson writes it.
SceneSplitResult splitWorld(const World& world, const SceneSplitOptions& options, const SerializeContext& ctx = {});

} // namespace sd
