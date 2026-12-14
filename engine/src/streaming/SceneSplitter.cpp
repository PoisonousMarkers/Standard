#include "streaming/SceneSplitter.h"
#include "scene/SceneFile.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unordered_map>

namespace sd {

namespace {

using EntityId = std::underlying_type_t<Entity>;

bool entityId(const Json& e, EntityId& out) {
    auto it = e.find("id");
    if (it == e.end() || !it->is_number_unsigned()) return false;
    out = it->get<EntityId>();
    return true;
}

bool parentId(const Json& e, EntityId& out) {
    auto comps = e.find("components");
    if (comps == e.end() || !comps->is_object()) return false;
    auto p = comps->find("Parent");
    if (p == comps->end() || !p->is_object()) return false;
    auto v = p->find("Entity");
    if (v == p->end() || !v->is_number_unsigned()) return false;
    out = v->get<EntityId>();
    return true;
}

vec3 position(const Json& e) {
    vec3 p{0.0f};
    auto comps = e.find("components");
    if (comps == e.end() || !comps->is_object()) return p;
    auto t = comps->find("Transform");
    if (t == comps->end() || !t->is_object()) return p;
    if (auto pos = t->find("Position"); pos != t->end()) fromJson(*pos, p);
    return p;
}

} // namespace

SceneSplitResult splitScene(const Json& scene, const SceneSplitOptions& opts) {
    SceneSplitResult result;
    if (!(opts.cellSize > 0.0f)) {
        result.error = "cellSize must be positive";
        return result;
    }
    if (!scene.is_object() || !scene.contains("entities") || !scene["entities"].is_array()) {
        result.error = "not a scene: expected an object with an \"entities\" array";
        return result;
    }
    const Json& list = scene["entities"];

    // Hierarchy by id.
    std::unordered_map<EntityId, size_t> index;
    for (size_t i = 0; i < list.size(); ++i) {
        EntityId id;
        if (entityId(list[i], id)) index.emplace(id, i);
    }
    std::vector<std::vector<size_t>> children(list.size());
    std::vector<size_t> roots;
    for (size_t i = 0; i < list.size(); ++i) {
        EntityId parent;
        EntityId self = 0;
        const bool hasSelf = entityId(list[i], self);
        if (parentId(list[i], parent) && index.count(parent) && !(hasSelf && parent == self))
            children[index[parent]].push_back(i);
        else
            roots.push_back(i);
    }

    struct CellData {
        int ix = 0, iz = 0;
        std::vector<size_t> entities;
        float minY = 1e30f, maxY = -1e30f;
    };
    std::map<std::pair<int, int>, CellData> cells;
    std::vector<bool> placed(list.size(), false);
    for (size_t root : roots) {
        if (opts.filter && !opts.filter(list[root])) {
            result.skipped++;
            continue;
        }
        const vec3 p = position(list[root]);
        const int ix = static_cast<int>(std::floor((p.x - opts.origin.x) / opts.cellSize));
        const int iz = static_cast<int>(std::floor((p.z - opts.origin.y) / opts.cellSize));
        CellData& cell = cells[{ix, iz}];
        cell.ix = ix;
        cell.iz = iz;
        cell.minY = std::min(cell.minY, p.y);
        cell.maxY = std::max(cell.maxY, p.y);
        // The root and every descendant (guarding against corrupt cycles).
        std::vector<size_t> stack{root};
        while (!stack.empty()) {
            const size_t i = stack.back();
            stack.pop_back();
            if (placed[i]) continue;
            placed[i] = true;
            cell.entities.push_back(i);
            stack.insert(stack.end(), children[i].begin(), children[i].end());
        }
    }

    for (auto& [key, cell] : cells) {
        std::sort(cell.entities.begin(), cell.entities.end());
        StreamingCell def;
        def.id = opts.name + "_" + std::to_string(cell.ix) + "_" + std::to_string(cell.iz);
        def.file = def.id + ".scene";
        const float x0 = opts.origin.x + static_cast<float>(cell.ix) * opts.cellSize;
        const float z0 = opts.origin.y + static_cast<float>(cell.iz) * opts.cellSize;
        def.bounds.min = {x0, cell.minY - opts.verticalMargin, z0};
        def.bounds.max = {x0 + opts.cellSize, cell.maxY + opts.verticalMargin, z0 + opts.cellSize};
        result.manifest.cells.push_back(def);

        Json out = Json::object();
        out["format"] = "standard.scene";
        out["version"] = 1;
        Json arr = Json::array();
        for (size_t i : cell.entities) arr.push_back(list[i]);
        out["entities"] = std::move(arr);
        result.entities += cell.entities.size();
        result.cellScenes.push_back(std::move(out));
    }
    result.manifest.loadRadius = opts.loadRadius;
    result.manifest.unloadRadius = std::max(opts.unloadRadius, opts.loadRadius);

    if (opts.outputDir.empty()) return result;
    std::error_code ec;
    std::filesystem::create_directories(opts.outputDir, ec);
    const std::filesystem::path dir(opts.outputDir);
    for (size_t i = 0; i < result.manifest.cells.size(); ++i) {
        const std::string path = (dir / result.manifest.cells[i].file).string();
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        const std::string text = toPrettyString(result.cellScenes[i]);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!file) {
            result.error = "can't write '" + path + "'";
            return result;
        }
    }
    result.manifestPath = (dir / (opts.name + ".streaming.json")).string();
    std::string error;
    if (!saveStreamingManifest(result.manifestPath, result.manifest, &error)) {
        result.error = error;
        result.manifestPath.clear();
    }
    return result;
}

SceneSplitResult splitSceneFile(const std::string& scenePath, const SceneSplitOptions& options) {
    std::ifstream file(scenePath, std::ios::binary);
    if (!file) {
        SceneSplitResult r;
        r.error = "can't open '" + scenePath + "'";
        return r;
    }
    std::stringstream text;
    text << file.rdbuf();
    Json json = Json::parse(text.str(), nullptr, false);
    if (json.is_discarded()) {
        SceneSplitResult r;
        r.error = scenePath + ": invalid JSON";
        return r;
    }
    return splitScene(json, options);
}

SceneSplitResult splitWorld(const World& world, const SceneSplitOptions& options, const SerializeContext& ctx) {
    return splitScene(sceneToJson(world, {}, ctx), options);
}

} // namespace sd
