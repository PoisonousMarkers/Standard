#include "streaming/WorldStreamer.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Model.h"
#include "render/Renderer.h"
#include "scene/SceneFile.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <sstream>

namespace sd {

namespace {

constexpr const char* kManifestFormat = "standard.streaming";
constexpr int kManifestVersion = 1;

u64 fnv1a(const std::string& s) {
    u64 h = 1469598103934665603ull;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

float distanceToBox(const vec3& p, const AABB& b) {
    const vec3 d = glm::max(glm::max(b.min - p, p - b.max), vec3(0.0f));
    return glm::length(d);
}

double msSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::stringstream ss;
    ss << file.rdbuf();
    out = ss.str();
    return true;
}

// A string member of an object; empty if it is missing or something else (Json::value throws then).
std::string text(const Json& object, const char* key) {
    auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

} // namespace

// What a worker hands back for one cell.
struct WorldStreamer::LoadResult {
    std::string error;
    Json json;
    std::vector<std::string> models;
    std::vector<std::pair<std::string, bool>> textures; // path, srgb
};

void registerStreamingComponents() {
    if (components().find<StreamedCell>()) return;
    reflect<StreamedCell>("StreamedCell").hidden().notRemovable().field("Cell", &StreamedCell::cell);
}

// --- Manifest ------------------------------------------------------------------------

const StreamingCell* StreamingManifest::find(const std::string& id) const {
    for (const StreamingCell& c : cells)
        if (c.id == id) return &c;
    return nullptr;
}

Json StreamingManifest::toJson() const {
    Json j = Json::object();
    j["format"] = kManifestFormat;
    j["version"] = kManifestVersion;
    j["loadRadius"] = loadRadius;
    j["unloadRadius"] = unloadRadius;
    Json arr = Json::array();
    for (const StreamingCell& c : cells) {
        Json cj = Json::object();
        cj["id"] = c.id;
        cj["file"] = c.file;
        cj["min"] = sd::toJson(c.bounds.min);
        cj["max"] = sd::toJson(c.bounds.max);
        cj["priority"] = c.priority;
        arr.push_back(std::move(cj));
    }
    j["cells"] = std::move(arr);
    return j;
}

bool StreamingManifest::fromJson(const Json& j, StreamingManifest& out, std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };
    if (!j.is_object() || text(j, "format") != kManifestFormat)
        return fail(std::string("not a streaming manifest: \"format\" should be \"") + kManifestFormat + "\"");
    if (auto v = j.find("version"); v != j.end() && v->is_number() && v->get<double>() > kManifestVersion) return fail("the manifest was written by a newer engine");
    StreamingManifest m;
    if (auto it = j.find("loadRadius"); it != j.end() && it->is_number()) m.loadRadius = it->get<float>();
    if (auto it = j.find("unloadRadius"); it != j.end() && it->is_number()) m.unloadRadius = it->get<float>();
    m.unloadRadius = std::max(m.unloadRadius, m.loadRadius);
    auto cells = j.find("cells");
    if (cells == j.end() || !cells->is_array()) return fail("\"cells\" should be an array");
    for (const Json& cj : *cells) {
        if (!cj.is_object()) return fail("every cell should be an object");
        StreamingCell c;
        c.id = text(cj, "id");
        c.file = text(cj, "file");
        if (c.id.empty() || c.file.empty()) return fail("every cell needs an \"id\" and a \"file\"");
        if (m.find(c.id)) return fail("cell id '" + c.id + "' appears twice");
        auto mn = cj.find("min");
        auto mx = cj.find("max");
        if (mn == cj.end() || mx == cj.end() || !sd::fromJson(*mn, c.bounds.min) || !sd::fromJson(*mx, c.bounds.max))
            return fail("cell '" + c.id + "' needs \"min\" and \"max\" as [x, y, z]");
        if (auto p = cj.find("priority"); p != cj.end() && p->is_number_integer()) c.priority = p->get<int>();
        m.cells.push_back(std::move(c));
    }
    out = std::move(m);
    return true;
}

bool saveStreamingManifest(const std::string& path, const StreamingManifest& manifest, std::string* error) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    const std::string text = toPrettyString(manifest.toJson());
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file) {
        if (error) *error = "can't write '" + path + "'";
        return false;
    }
    return true;
}

bool loadStreamingManifest(const std::string& path, StreamingManifest& out, std::string* error) {
    std::string text;
    if (!readFile(path, text)) {
        if (error) *error = "can't open '" + path + "'";
        return false;
    }
    Json j = Json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        if (error) *error = path + ": invalid JSON";
        return false;
    }
    return StreamingManifest::fromJson(j, out, error);
}

// --- Streamer ------------------------------------------------------------------------

WorldStreamer::WorldStreamer(World& world, JobSystem* jobs, SerializeContext ctx)
    : m_world(world), m_jobs(jobs), m_ctx(std::move(ctx)) {
    registerStreamingComponents();
}

WorldStreamer::~WorldStreamer() = default; // jobs only touch their own LoadResult

void WorldStreamer::setManifest(StreamingManifest manifest, std::string baseDir) {
    m_manifest = std::move(manifest);
    m_baseDir = std::move(baseDir);
    // Forget cells that are gone; their entities stay until unloadAll / the World is cleared.
    for (auto it = m_cells.begin(); it != m_cells.end();) {
        if (!m_manifest.find(it->first)) it = m_cells.erase(it);
        else ++it;
    }
    for (const StreamingCell& c : m_manifest.cells) m_cells.try_emplace(c.id);
}

bool WorldStreamer::loadManifest(const std::string& path, std::string* error) {
    StreamingManifest m;
    if (!loadStreamingManifest(path, m, error)) return false;
    setManifest(std::move(m), std::filesystem::path(path).parent_path().string());
    return true;
}

std::string WorldStreamer::resolve(const std::string& file) const {
    std::filesystem::path p(file);
    if (p.is_absolute() || m_baseDir.empty()) return file;
    return (std::filesystem::path(m_baseDir) / p).string();
}

u32 WorldStreamer::addSource(const vec3& position) {
    const u32 id = m_nextSource++;
    m_sources[id] = position;
    return id;
}

void WorldStreamer::setSource(u32 id, const vec3& position) {
    if (auto it = m_sources.find(id); it != m_sources.end()) it->second = position;
}

void WorldStreamer::removeSource(u32 id) { m_sources.erase(id); }

float WorldStreamer::distanceToCell(const StreamingCell& cell) const {
    float best = std::numeric_limits<float>::infinity();
    for (const auto& [id, p] : m_sources) best = std::min(best, distanceToBox(p, cell.bounds));
    return best;
}

CellState WorldStreamer::state(const std::string& cellId) const {
    auto it = m_cells.find(cellId);
    return it == m_cells.end() ? CellState::Unloaded : it->second.state;
}

std::vector<std::string> WorldStreamer::loadedCells() const {
    std::vector<std::string> out;
    for (const StreamingCell& c : m_manifest.cells)
        if (state(c.id) == CellState::Loaded) out.push_back(c.id);
    return out;
}

std::vector<Entity> WorldStreamer::cellEntities(const std::string& cellId) const {
    std::vector<Entity> out;
    for (auto [e, tag] : m_world.view<const StreamedCell>().each())
        if (tag.cell == cellId && !m_world.pendingDestroy(e)) out.push_back(e);
    std::sort(out.begin(), out.end(), [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    return out;
}

u64 WorldStreamer::hashEntities(const std::vector<Entity>& entities) const {
    if (entities.empty()) return 0;
    return fnv1a(entitiesToJson(m_world, entities, m_ctx).dump());
}

void WorldStreamer::cancel(Cell& cell) {
    cell.job = {};
    cell.result.reset();
    cell.models.clear();
    cell.textures.clear();
    cell.state = CellState::Unloaded;
}

void WorldStreamer::startLoad(const StreamingCell& def, Cell& cell) {
    auto result = std::make_shared<LoadResult>();
    std::string snapshot;
    if (auto it = m_snapshots.find(def.id); it != m_snapshots.end()) snapshot = it->second;
    const std::string path = resolve(def.file);
    // Runs on a worker: touches nothing but its own copies and `result`.
    auto work = [result, path, snapshot = std::move(snapshot)] {
        SD_PROFILE_SCOPE("Stream cell read + parse");
        std::string text;
        if (!snapshot.empty()) text = snapshot;
        else if (!readFile(path, text)) {
            result->error = "can't open '" + path + "'";
            return;
        }
        result->json = Json::parse(text, nullptr, false);
        if (result->json.is_discarded() || !result->json.is_object()) {
            result->error = path + ": invalid JSON";
            result->json = Json();
            return;
        }
        // Assets to request before the entities are created.
        auto entities = result->json.find("entities");
        if (entities == result->json.end() || !entities->is_array()) return;
        for (const Json& e : *entities) {
            auto comps = e.find("components");
            if (comps == e.end() || !comps->is_object()) continue;
            if (auto mr = comps->find("ModelRenderer"); mr != comps->end() && mr->is_object()) {
                const std::string model = sd::text(*mr, "Model");
                if (!model.empty() && std::find(result->models.begin(), result->models.end(), model) == result->models.end())
                    result->models.push_back(model);
            }
            if (auto mesh = comps->find("MeshRenderer"); mesh != comps->end() && mesh->is_object()) {
                for (const MaterialMap& map : materialMaps()) {
                    auto t = mesh->find(map.key);
                    if (t == mesh->end() || !t->is_string() || t->get<std::string>().empty()) continue;
                    std::pair<std::string, bool> key{t->get<std::string>(), map.srgb};
                    if (std::find(result->textures.begin(), result->textures.end(), key) == result->textures.end())
                        result->textures.push_back(std::move(key));
                }
            }
        }
    };
    cell.result = result;
    cell.state = CellState::Loading;
    m_stats.loadsStarted++;
    if (m_jobs) cell.job = m_jobs->submit(std::move(work));
    else work(); // the handle stays empty, which counts as done
}

void WorldStreamer::advance(Cell& cell) {
    if (cell.state == CellState::Loading && cell.job.done()) {
        if (cell.job.cancelled()) {
            cancel(cell); // the JobSystem shut down; retried by a later update
            return;
        }
        cell.job = {};
        cell.state = CellState::Prefetching;
        if (cell.result && cell.result->error.empty()) {
            if (m_ctx.loadModel)
                for (const std::string& path : cell.result->models)
                    if (Ref<Model> m = m_ctx.loadModel(path)) cell.models.push_back(std::move(m));
            if (m_ctx.loadTexture)
                for (const auto& [path, srgb] : cell.result->textures)
                    if (Ref<Texture> t = m_ctx.loadTexture(path, srgb)) cell.textures.push_back(std::move(t));
        }
    }
    if (cell.state == CellState::Prefetching) {
        const bool assetsReady = !waitForAssets || std::none_of(cell.models.begin(), cell.models.end(),
                                                                [](const Ref<Model>& m) { return m->loading; });
        if (assetsReady) cell.state = CellState::Ready;
    }
}

bool WorldStreamer::instantiate(const StreamingCell& def, Cell& cell) {
    SD_PROFILE_SCOPE("Stream cell instantiate");
    Ref<LoadResult> result = std::move(cell.result);
    cell.models.clear();
    cell.textures.clear();
    cell.state = CellState::Loaded;
    cell.entityCount = 0;
    cell.hash = 0;
    if (!result || !result->error.empty()) {
        SD_ERROR("Streaming: cell '{}' failed to load: {}", def.id, result ? result->error : std::string("no data"));
        return false; // stays "loaded" with no entities, so it isn't retried every frame
    }
    SceneResult r = sceneFromJson(result->json, m_world, nullptr, m_ctx);
    if (!r) {
        SD_ERROR("Streaming: cell '{}': {}", def.id, r.error);
        return false;
    }
    for (Entity e : r.entities) m_world.add<StreamedCell>(e, StreamedCell{def.id});
    cell.entityCount = r.entities.size();
    if (trackChanges) cell.hash = hashEntities(r.entities);
    m_stats.cellsLoaded++;
    if (onCellLoaded) onCellLoaded(def.id, r.entities);
    return true;
}

void WorldStreamer::unloadCell(const StreamingCell& def, Cell& cell) {
    if (cell.state != CellState::Loaded) {
        cancel(cell);
        return;
    }
    SD_PROFILE_SCOPE("Stream cell unload");
    if (onCellUnloading) onCellUnloading(def.id);
    std::vector<Entity> entities = cellEntities(def.id);
    if (trackChanges) {
        // Only now is the cell serialized: unchanged cells cost one serialization and nothing else.
        std::string text = entities.empty() ? std::string() : entitiesToJson(m_world, entities, m_ctx).dump();
        const u64 hash = text.empty() ? 0 : fnv1a(text);
        if (hash != cell.hash) {
            if (text.empty()) {
                // Everything was destroyed: an empty entity list keeps it that way.
                Json empty = Json::object();
                empty["format"] = "standard.entities";
                empty["version"] = 1;
                empty["entities"] = Json::array();
                text = empty.dump();
            }
            m_snapshots[def.id] = std::move(text);
        }
    }
    m_world.destroyWithChildren(entities);
    cell.state = CellState::Unloaded;
    cell.entityCount = 0;
    cell.hash = 0;
    m_stats.cellsUnloaded++;
}

void WorldStreamer::update() {
    SD_PROFILE_SCOPE("World streaming");
    using clock = std::chrono::steady_clock;

    // 1. Unload (and cancel) what every source has left behind.
    const auto unloadStart = clock::now();
    for (const StreamingCell& def : m_manifest.cells) {
        Cell& cell = m_cells[def.id];
        if (cell.state == CellState::Unloaded) continue;
        if (distanceToCell(def) > m_manifest.unloadRadius) unloadCell(def, cell);
    }
    m_stats.unloadMsLastFrame = msSince(unloadStart);

    // Cells in range, highest priority first, then nearest.
    struct Candidate {
        const StreamingCell* def;
        float distance;
    };
    std::vector<Candidate> inRange;
    for (const StreamingCell& def : m_manifest.cells) {
        const float d = distanceToCell(def);
        if (d <= m_manifest.loadRadius) inRange.push_back({&def, d});
    }
    std::stable_sort(inRange.begin(), inRange.end(), [](const Candidate& a, const Candidate& b) {
        if (a.def->priority != b.def->priority) return a.def->priority > b.def->priority;
        return a.distance < b.distance;
    });

    // 2. Progress loads: parsed -> request assets -> ready.
    for (const StreamingCell& def : m_manifest.cells) advance(m_cells[def.id]);

    // 3. Start new loads.
    int loading = 0;
    for (const auto& [id, cell] : m_cells)
        if (cell.state == CellState::Loading) ++loading;
    for (const Candidate& c : inRange) {
        if (maxConcurrentLoads > 0 && loading >= maxConcurrentLoads) break;
        Cell& cell = m_cells[c.def->id];
        if (cell.state != CellState::Unloaded) continue;
        startLoad(*c.def, cell);
        ++loading;
        advance(cell); // without workers the parse has already happened
    }

    // 4. Instantiate ready cells within the budget.
    const auto start = clock::now();
    int made = 0;
    for (const Candidate& c : inRange) {
        Cell& cell = m_cells[c.def->id];
        if (cell.state != CellState::Ready) continue;
        if (made > 0) {
            if (maxInstantiationsPerUpdate > 0 && made >= maxInstantiationsPerUpdate) break;
            if (instantiateBudgetMs > 0.0f && msSince(start) >= static_cast<double>(instantiateBudgetMs)) break;
        }
        instantiate(*c.def, cell);
        ++made;
    }
    m_stats.instantiateMsLastFrame = msSince(start);
}

void WorldStreamer::flush() {
    const float savedBudget = instantiateBudgetMs;
    const int savedMax = maxInstantiationsPerUpdate;
    const bool savedWait = waitForAssets;
    const int savedConcurrent = maxConcurrentLoads;
    instantiateBudgetMs = 0.0f;
    maxInstantiationsPerUpdate = 0;
    waitForAssets = false;
    maxConcurrentLoads = 0;
    for (int guard = 0; guard < 1000; ++guard) {
        update();
        bool busy = false;
        for (const StreamingCell& def : m_manifest.cells) {
            Cell& cell = m_cells[def.id];
            if (cell.state == CellState::Loading || cell.state == CellState::Prefetching || cell.state == CellState::Ready) {
                busy = true;
                if (m_jobs && cell.state == CellState::Loading) m_jobs->wait(cell.job);
            }
        }
        if (!busy) break;
    }
    instantiateBudgetMs = savedBudget;
    maxInstantiationsPerUpdate = savedMax;
    waitForAssets = savedWait;
    maxConcurrentLoads = savedConcurrent;
}

void WorldStreamer::unloadAll() {
    for (const StreamingCell& def : m_manifest.cells) unloadCell(def, m_cells[def.id]);
}

StreamingStats WorldStreamer::stats() const {
    StreamingStats s = m_stats;
    s.cells = m_manifest.cells.size();
    s.loaded = s.loading = s.entities = 0;
    for (const auto& [id, cell] : m_cells) {
        if (cell.state == CellState::Loaded) {
            s.loaded++;
            s.entities += cell.entityCount;
        } else if (cell.state != CellState::Unloaded) {
            s.loading++;
        }
    }
    s.changed = 0;
    for (const auto& [id, text] : m_snapshots)
        if (state(id) != CellState::Loaded) s.changed++;
    return s;
}

// --- Save games ----------------------------------------------------------------------

Json WorldStreamer::saveState() const {
    Json j = Json::object();
    Json snaps = Json::object();
    for (const auto& [id, text] : m_snapshots) snaps[id] = text;
    j["snapshots"] = std::move(snaps);
    Json loaded = Json::object();
    for (const auto& [id, cell] : m_cells)
        if (cell.state == CellState::Loaded) loaded[id] = std::to_string(cell.hash); // as text: JSON numbers lose u64 bits in some readers
    j["loaded"] = std::move(loaded);
    return j;
}

void WorldStreamer::restoreState(const Json& state) {
    for (auto& [id, cell] : m_cells) {
        cancel(cell);
        cell.entityCount = 0;
        cell.hash = 0;
    }
    m_snapshots.clear();
    if (state.is_object()) {
        if (auto it = state.find("snapshots"); it != state.end() && it->is_object())
            for (auto s = it->begin(); s != it->end(); ++s)
                if (s->is_string() && m_manifest.find(s.key())) m_snapshots[s.key()] = s->get<std::string>();
    }
    // The entities restoreScene brought back say which cells are loaded.
    std::map<std::string, std::vector<Entity>> present;
    for (auto [e, tag] : m_world.view<const StreamedCell>().each())
        if (!m_world.pendingDestroy(e)) present[tag.cell].push_back(e);
    const Json* hashes = nullptr;
    if (state.is_object())
        if (auto it = state.find("loaded"); it != state.end() && it->is_object()) hashes = &*it;
    for (auto& [id, entities] : present) {
        auto cell = m_cells.find(id);
        if (cell == m_cells.end()) continue;
        cell->second.state = CellState::Loaded;
        cell->second.entityCount = entities.size();
        u64 hash = 0;
        bool haveHash = false;
        if (hashes)
            if (auto h = hashes->find(id); h != hashes->end() && h->is_string()) {
                hash = std::strtoull(h->get<std::string>().c_str(), nullptr, 10);
                haveHash = true;
            }
        if (!haveHash && trackChanges) {
            std::sort(entities.begin(), entities.end(),
                      [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
            hash = hashEntities(entities);
        }
        cell->second.hash = hash;
    }
}

// --- Debug ---------------------------------------------------------------------------

void WorldStreamer::debugLines(std::vector<DebugLine>& out) const {
    for (const StreamingCell& def : m_manifest.cells) {
        const CellState s = state(def.id);
        const vec4 color = s == CellState::Loaded     ? vec4(0.3f, 1.0f, 0.4f, 0.9f)
                           : s == CellState::Unloaded ? vec4(0.6f, 0.6f, 0.6f, 0.5f)
                                                      : vec4(1.0f, 0.85f, 0.2f, 0.9f);
        const vec3 a = def.bounds.min + vec3(0.05f);
        const vec3 b = def.bounds.max - vec3(0.05f);
        const vec3 c[8] = {{a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, a.y, b.z}, {a.x, a.y, b.z},
                           {a.x, b.y, a.z}, {b.x, b.y, a.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}};
        const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                  {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto& e : edges) out.push_back({c[e[0]], c[e[1]], color});
    }
}

} // namespace sd
