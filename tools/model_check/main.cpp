// Lists the pieces, draws, triangles, nodes and lights the engine finds in glTF models, and
// what will not work as intended. No window, no GPU. Exit code 1 if there is something to fix.
#include "render/Model.h"
#include "scene/ModelParts.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace sd;

namespace {

// What a machine can cost before a scene full of them gets slow. Not limits of the engine.
constexpr size_t kManyTriangles = 40000, kManyDraws = 60, kManyLights = 2, kNeedsSimpler = 5000;

struct Row {
    size_t draws = 0, triangles = 0;
    std::set<int> steps;
    std::string node;
    bool glows = false, bends = false;
};

int check(const char* path) {
    const auto data = gltf::parseFile(path);
    if (!data) {
        std::printf("%s: can't be loaded\n", path);
        return 1;
    }
    std::vector<std::string> order, wrong, hints;
    std::map<std::string, Row> rows;
    size_t draws = 0, triangles = 0;
    for (const ModelData::Part& part : data->parts) {
        const PartName name = parsePartName(part.name);
        const std::string piece(name.piece);
        if (!rows.contains(piece)) order.push_back(piece);
        Row& row = rows[piece];
        const size_t count = part.mesh.indices.size() / 3;
        row.steps.insert(name.lod);
        if (row.node.empty() && part.node >= 0) row.node = data->nodes[static_cast<size_t>(part.node)].name;
        if (glm::length(part.material.emissive) > 0.001f) row.glows = true;
        if (part.bends) row.bends = true;
        if (name.lod > 0) continue;
        ++row.draws;
        row.triangles += count;
        if (!piece.starts_with("scar_") && !piece.starts_with("wreck_")) {
            ++draws;
            triangles += count;
        }
    }
    std::printf("%s\n  %zu pieces, %zu draws, %zu triangles, %zu nodes, %zu lights, %zu textures\n", path, order.size(), draws, triangles, data->nodes.size(),
                data->lights.size(), data->images.size());
    std::printf("  %-26s %6s %10s  %-22s\n", "piece", "draws", "triangles", "carried by");
    for (const std::string& piece : order) {
        const Row& row = rows[piece];
        std::string notes;
        if (row.glows) notes += " glows";
        if (row.bends) notes += " bends";
        for (const int step : row.steps)
            if (step > 0) notes += " lod" + std::to_string(step);
        std::printf("  %-26s %6zu %10zu  %-22s%s\n", piece.c_str(), row.draws, row.triangles, row.node.c_str(), notes.c_str());

        if (piece.empty()) wrong.push_back("a mesh has no name");
        if (!row.steps.contains(0)) wrong.push_back("'" + piece + "' has only simpler versions (.lod1 and up)");
        if (piece.starts_with("scar_") && !rows.contains(piece.substr(5))) wrong.push_back("'" + piece + "' is never shown: there is no '" + piece.substr(5) + "'");
        if (row.bends) hints.push_back("'" + piece + "' is skinned to several bones, so every copy of it is a draw of its own");
        if (row.triangles > kNeedsSimpler && row.steps.size() == 1)
            hints.push_back("'" + piece + "' has " + std::to_string(row.triangles) + " triangles and no .lod1");
    }
    for (const ModelLight& light : data->lights) {
        const std::string piece(parsePartName(light.name).piece);
        std::printf("  light %-20s brightness %.2g at 1 m, reaches %.3g m%s\n", light.name.c_str(), static_cast<double>(light.light.intensity),
                    static_cast<double>(light.light.radius), light.light.spotAngle > 0.0f ? ", spot" : "");
        if (!rows.contains(piece)) wrong.push_back("light '" + light.name + "' belongs to no piece: name it '<piece>.light'");
        else if (!rows[piece].glows) hints.push_back("light '" + light.name + "': nothing on '" + piece + "' glows");
        if (light.light.intensity > 50.0f) hints.push_back("light '" + light.name + "' is very bright: export lights as Unitless, not Standard");
    }
    for (const ModelNode& node : data->nodes)
        if (node.name.starts_with("slot_")) std::printf("  slot  %s\n", node.name.substr(5).c_str());
    if (triangles > kManyTriangles) hints.push_back(std::to_string(triangles) + " triangles is a lot for one machine of many");
    if (draws > kManyDraws) hints.push_back(std::to_string(draws) + " draws is a lot: fewer materials per piece join into fewer");
    if (data->lights.size() > kManyLights) hints.push_back("a frame has room for 32 lights in all; more than two per machine uses them up");
    for (const std::string& s : wrong) std::printf("  FIX   %s\n", s.c_str());
    for (const std::string& s : hints) std::printf("  note  %s\n", s.c_str());
    return wrong.empty() ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("model_check <model.glb> ...\n");
        return 2;
    }
    int result = 0;
    for (int i = 1; i < argc; ++i) result = std::max(result, check(argv[i]));
    return result;
}
