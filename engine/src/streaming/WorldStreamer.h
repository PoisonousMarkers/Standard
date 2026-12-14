#pragma once
// World streaming: a level bigger than one scene, split into cells that are loaded
// around the player and unloaded behind them.
//
// A cell is an ordinary scene file (scene/SceneFile.h) plus its bounds; a manifest
// (JSON, see StreamingManifest) lists the cells and the load / unload radii:
//
//   class OpenWorld : public Scene {
//       std::unique_ptr<WorldStreamer> m_streamer;
//       u32 m_player = 0;
//       void onEnter() override {
//           Renderer& r = app().renderer();
//           m_streamer = std::make_unique<WorldStreamer>(world(), &app().jobs(), SerializeContext{
//               .meshes = &r.meshes(),
//               .loadModel = [&r](const std::string& p) { return r.loadModelAsync(p); },
//               .loadTexture = [&r](const std::string& p, bool srgb) { return r.loadTextureAsync(p, srgb); }});
//           m_streamer->loadManifest(assets::path("levels/island/island.streaming.json"));
//           m_player = m_streamer->addSource(camera.position);
//       }
//       void update(float) override {
//           m_streamer->setSource(m_player, camera.position);
//           m_streamer->update();
//       }
//       void onSave(SaveData& d) override { d.game["streaming"] = m_streamer->saveState(); }
//       void onLoad(const SaveData& d) override { m_streamer->restoreState(d.game.value("streaming", Json())); }
//   };
//
// Each update():
//   1. Cells farther than unloadRadius from every source are unloaded: their entities
//      (all entities tagged StreamedCell with the cell's id, and their children) are
//      destroyed, and loads still in flight for them are dropped. Unload > load radius
//      gives hysteresis, so walking along a cell border doesn't thrash.
//   2. Cells within loadRadius of a source start loading, highest priority first, then
//      nearest first, at most maxConcurrentLoads at a time. A worker reads and parses
//      the file and lists the models it uses; the main thread then requests those
//      models (SerializeContext::loadModel, ideally Renderer::loadModelAsync) and waits
//      until they are uploaded (waitForAssets), so a cell appears complete.
//   3. Ready cells are instantiated on the main thread, in the same order, while the
//      frame's instantiation budget lasts (instantiateBudgetMs, at least one cell per
//      update). A cell is created in one go, so keep cells to a few hundred entities.
// Every entity of a cell gets StreamedCell{cellId}. Give an entity you spawn the tag
// too and it is saved and unloaded with that cell.
//
// Physics bodies come and go with the entities (PhysicsWorld builds bodies for new
// entities and removes them with destroyed ones). Navigation with
// NavMeshSettings::trackStatics rebuilds the tiles under static bodies that appear or
// disappear; build the navmesh with NavMeshSettings::bounds covering the whole level
// (tiles only exist inside the first build's bounds) and spread the rebuilds with
// Navigation::setTileBudget.
//
// Changed cells (trackChanges, on by default): when a cell finishes loading, a hash of
// its serialized entities is kept; when it unloads, the entities are serialized again
// and, if anything differs (a crate was pushed, a door opened, an entity destroyed
// or a tagged one spawned), the whole serialized cell is kept in memory and used
// instead of the file the next time the cell loads. So a box you moved stays moved.
//
// Save games: captureScene saves the entities of loaded cells like any other (with
// their StreamedCell tag). saveState() returns what the World doesn't hold: the
// snapshots of changed cells that are unloaded and the load hashes of loaded cells.
// After restoreScene, restoreState() marks the cells whose entities came back as
// loaded, forgets loads in flight and takes the saved snapshots; the next update()
// streams in and out from there. A saved loaded cell thus keeps its exact state, an
// unloaded changed cell its snapshot, and every other cell loads from its file.
//
// Everything here runs on the main thread except the file read and parse.
#include "core/Jobs.h"
#include "core/Types.h"
#include "math/Geometry.h"
#include "render/DebugLine.h"
#include "scene/Reflection.h"
#include "scene/World.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sd {

struct Model;
class Texture;

// Tags an entity as belonging to a streamed cell (saved with scenes and save games).
struct StreamedCell {
    std::string cell;
};
// Registers StreamedCell with the reflection registry. WorldStreamer does it; call it
// yourself before loading saves or scenes that contain tags without a streamer.
void registerStreamingComponents();

struct StreamingCell {
    std::string id;   // unique within the manifest
    std::string file; // scene file, relative to the manifest's folder (or absolute)
    AABB bounds;      // what the distance to a source is measured to
    int priority = 0; // higher loads first among the cells in range
};

struct StreamingManifest {
    std::vector<StreamingCell> cells;
    float loadRadius = 64.0f;   // a cell starts loading when a source is this close to its bounds
    float unloadRadius = 96.0f; // and unloads when every source is farther than this

    const StreamingCell* find(const std::string& id) const;
    // {"format": "standard.streaming", "version": 1, "loadRadius": .., "unloadRadius": ..,
    //  "cells": [{"id": .., "file": .., "min": [x,y,z], "max": [x,y,z], "priority": 0}, ...]}
    Json toJson() const;
    // False (and `error` set) for anything that isn't a valid manifest; `out` is then unchanged.
    static bool fromJson(const Json& json, StreamingManifest& out, std::string* error = nullptr);
};

bool saveStreamingManifest(const std::string& path, const StreamingManifest& manifest, std::string* error = nullptr);
bool loadStreamingManifest(const std::string& path, StreamingManifest& out, std::string* error = nullptr);

enum class CellState {
    Unloaded,
    Loading,       // worker reading / parsing
    Prefetching,   // parsed; waiting for its models
    Ready,         // waiting for main-thread instantiation
    Loaded,
};

struct StreamingStats {
    size_t cells = 0;
    size_t loaded = 0;
    size_t loading = 0;   // Loading + Prefetching + Ready
    size_t changed = 0;   // unloaded cells kept as snapshots
    size_t entities = 0;  // entities of loaded cells (as of their load)
    size_t loadsStarted = 0, cellsLoaded = 0, cellsUnloaded = 0; // since construction
    double instantiateMsLastFrame = 0.0;
    double unloadMsLastFrame = 0.0;
};

class WorldStreamer {
public:
    // jobs == nullptr (or a JobSystem with 0 workers) reads and parses inside update().
    // ctx: mesh library and asset loaders for the cells' MeshRenderer / ModelRenderer.
    WorldStreamer(World& world, JobSystem* jobs, SerializeContext ctx = {});
    ~WorldStreamer(); // loads in flight are dropped; loaded entities stay in the World
    WorldStreamer(const WorldStreamer&) = delete;
    WorldStreamer& operator=(const WorldStreamer&) = delete;

    // Replaces the cell list (cells already loaded stay until update() decides).
    // Relative cell files are resolved against `baseDir`.
    void setManifest(StreamingManifest manifest, std::string baseDir = {});
    // Reads a manifest file; its folder becomes the base directory.
    bool loadManifest(const std::string& path, std::string* error = nullptr);
    const StreamingManifest& manifest() const { return m_manifest; }

    // --- Sources (players, cameras): cells load around every one of them ---
    u32 addSource(const vec3& position);
    void setSource(u32 id, const vec3& position);
    void removeSource(u32 id);

    // --- Tuning ---
    float instantiateBudgetMs = 3.0f; // main-thread time per update for creating entities
    int maxInstantiationsPerUpdate = 0; // 0 = only the time budget counts
    int maxConcurrentLoads = 4;       // cells in Loading at once
    bool waitForAssets = true;        // instantiate once the cell's models are uploaded
    bool trackChanges = true;         // keep snapshots of changed cells (see the top)

    // Main thread, once per frame (or fixed step).
    void update();
    // Loads every cell in range now and unloads the rest (blocking; level start, tests,
    // teleports behind a loading screen).
    void flush();
    // Unloads everything (snapshots kept) and forgets in-flight loads.
    void unloadAll();

    CellState state(const std::string& cellId) const;
    bool isLoaded(const std::string& cellId) const { return state(cellId) == CellState::Loaded; }
    std::vector<std::string> loadedCells() const; // manifest order
    // Entities tagged with the cell (live ones).
    std::vector<Entity> cellEntities(const std::string& cellId) const;
    // True if an unloaded cell will load from a snapshot instead of its file.
    bool hasSnapshot(const std::string& cellId) const { return m_snapshots.count(cellId) != 0; }
    // Drops a cell's snapshot so it loads from its file again.
    void discardSnapshot(const std::string& cellId) { m_snapshots.erase(cellId); }

    // Called after a cell's entities were created / before they are destroyed.
    std::function<void(const std::string& cellId, const std::vector<Entity>& entities)> onCellLoaded;
    std::function<void(const std::string& cellId)> onCellUnloading;

    // --- Save games (see the top of this file) ---
    Json saveState() const;
    void restoreState(const Json& state);

    StreamingStats stats() const;
    // Distance from the nearest source to the cell's bounds (infinity without sources).
    float distanceToCell(const StreamingCell& cell) const;
    // Lines around every cell (green loaded, yellow loading, grey unloaded) for Renderer::drawLines.
    void debugLines(std::vector<DebugLine>& out) const;

private:
    struct LoadResult;
    struct Cell {
        CellState state = CellState::Unloaded;
        JobHandle job;
        Ref<LoadResult> result;
        std::vector<Ref<Model>> models;     // held while prefetching
        std::vector<Ref<Texture>> textures;
        u64 hash = 0;                       // of the entities right after loading
        size_t entityCount = 0;
    };

    void startLoad(const StreamingCell& def, Cell& cell);
    void advance(Cell& cell); // Loading -> Prefetching -> Ready as far as it can go
    void unloadCell(const StreamingCell& def, Cell& cell);
    bool instantiate(const StreamingCell& def, Cell& cell);
    void cancel(Cell& cell);
    std::string resolve(const std::string& file) const;
    u64 hashEntities(const std::vector<Entity>& entities) const;

    World& m_world;
    JobSystem* m_jobs = nullptr;
    SerializeContext m_ctx;
    StreamingManifest m_manifest;
    std::string m_baseDir;
    std::map<std::string, Cell> m_cells;
    std::map<std::string, std::string> m_snapshots; // cell id -> serialized entities (changed, unloaded)
    std::map<u32, vec3> m_sources;
    u32 m_nextSource = 1;
    StreamingStats m_stats;
};

} // namespace sd
