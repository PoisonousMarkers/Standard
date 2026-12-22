// What the names in a model file mean (PartName), and the parts of loading that follow from it.
// No GPU.
#include "render/Model.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <tuple>

namespace sd {

namespace {
bool isDigits(std::string_view s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}
bool startsWith(std::string_view s, std::string_view lower) {
    if (s.size() < lower.size()) return false;
    for (size_t i = 0; i < lower.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(s[i])) != lower[i]) return false;
    return true;
}

// Hangs "plate_front.bolts" on "plate_front" wherever it is in the file, without moving it, so
// that it goes where its piece goes. Lights too. Bones stay where they are, and so does what sits on
// something the piece doesn't: "part_gun.barrels" on the bone "barrel" slides with that bone.
void hangOnPieces(ModelData& data) {
    std::vector<ModelNode>& nodes = data.nodes;
    std::vector<mat4> rest(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i)
        rest[i] = nodes[i].parent >= 0 ? rest[static_cast<size_t>(nodes[i].parent)] * nodes[i].local : nodes[i].local;
    bool changed = false;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const PartName name = parsePartName(nodes[i].name);
        if (!name.sub || nodes[i].joint >= 0) continue;
        int piece = -1;
        for (size_t n = 0; n < nodes.size(); ++n)
            if (nodes[n].name == name.piece && (piece < 0 || nodes[n].joint >= 0)) piece = static_cast<int>(n);
        if (piece < 0) continue;
        // An object that is skinned doesn't move; its bone does, and this is on that already.
        if (nodes[static_cast<size_t>(piece)].joint < 0 && std::any_of(data.parts.begin(), data.parts.end(), [&](const ModelData::Part& part) {
                return part.mesh.skinned() && part.name == name.piece;
            }))
            continue;
        const auto isUnder = [&](int n, int above) {
            while (n >= 0 && n != above) n = nodes[static_cast<size_t>(n)].parent;
            return n >= 0;
        };
        if (isUnder(static_cast<int>(i), piece) || isUnder(piece, static_cast<int>(i))) continue;
        int carrier = nodes[i].parent; // past other sub-parts, which only group things
        while (carrier >= 0 && nodes[static_cast<size_t>(carrier)].joint < 0 && parsePartName(nodes[static_cast<size_t>(carrier)].name).sub)
            carrier = nodes[static_cast<size_t>(carrier)].parent;
        if (carrier >= 0 && !isUnder(piece, carrier)) continue;
        nodes[i].parent = piece;
        nodes[i].local = glm::inverse(rest[static_cast<size_t>(piece)]) * rest[i];
        changed = true;
    }
    if (!changed) return;

    // Parents first again.
    std::vector<std::vector<size_t>> children(nodes.size());
    std::vector<size_t> open;
    for (size_t i = nodes.size(); i-- > 0;) {
        if (nodes[i].parent >= 0) children[static_cast<size_t>(nodes[i].parent)].push_back(i);
        else open.push_back(i);
    }
    std::vector<int> now(nodes.size(), -1);
    std::vector<ModelNode> sorted;
    while (!open.empty()) {
        const size_t i = open.back();
        open.pop_back();
        now[i] = static_cast<int>(sorted.size());
        sorted.push_back(std::move(nodes[i]));
        int& parent = sorted.back().parent;
        if (parent >= 0) parent = now[static_cast<size_t>(parent)];
        open.insert(open.end(), children[i].begin(), children[i].end());
    }
    nodes = std::move(sorted);
    const auto renumber = [&](int& n) {
        if (n >= 0) n = now[static_cast<size_t>(n)];
    };
    for (ModelData::Part& part : data.parts) renumber(part.node);
    for (ModelLight& light : data.lights) renumber(light.node);
    for (int& n : data.jointNodes) renumber(n);
}
} // namespace

PartName parsePartName(std::string_view name) {
    PartName out;
    out.piece = name;
    size_t dot = name.find('.');
    bool inPiece = true;
    while (dot != std::string_view::npos) {
        const size_t next = name.find('.', dot + 1);
        const std::string_view word = name.substr(dot + 1, next == std::string_view::npos ? next : next - dot - 1);
        if (inPiece && word.size() == 1 && (startsWith(word, "l") || startsWith(word, "r"))) {
            out.piece = name.substr(0, next);
        } else {
            if (inPiece) out.piece = name.substr(0, dot);
            inPiece = false;
            if (startsWith(word, "lod") && word.size() == 4 && isDigits(word.substr(3))) out.lod = word[3] - '0';
            else if (startsWith(word, "detail")) out.detail = true;
            if (!isDigits(word)) out.sub = true;
        }
        dot = next;
    }
    return out;
}

int Model::findNode(std::string_view nodeName) const {
    int found = -1;
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].name != nodeName) continue;
        if (nodes[i].joint >= 0) return static_cast<int>(i);
        if (found < 0) found = static_cast<int>(i);
    }
    return found;
}

void gltf::joinSubParts(ModelData& data) {
    using Part = ModelData::Part;
    hangOnPieces(data);
    // piece, distance step, detail, material, carrying node, skinned
    using Key = std::tuple<std::string, int, bool, int, int, bool>;
    // The node a sub-part hangs on: past the nodes that are only sub-parts themselves.
    const auto carrier = [&](const Part& part, mat4& toCarrier) {
        toCarrier = part.offset;
        int n = part.node;
        if (part.mesh.skinned()) return n;
        while (n >= 0 && data.nodes[static_cast<size_t>(n)].parent >= 0 && parsePartName(data.nodes[static_cast<size_t>(n)].name).sub) {
            toCarrier = data.nodes[static_cast<size_t>(n)].local * toCarrier;
            n = data.nodes[static_cast<size_t>(n)].parent;
        }
        return n;
    };
    const auto keyOf = [&](const Part& part, int node) {
        const PartName name = parsePartName(part.name);
        return Key(std::string(name.piece), name.lod, name.detail, part.materialIndex, node, part.mesh.skinned());
    };

    std::map<Key, std::vector<size_t>> groups;
    for (size_t i = 0; i < data.parts.size(); ++i) {
        const Part& part = data.parts[i];
        mat4 unused;
        const int node = carrier(part, unused);
        if (!part.bends && node >= 0) groups[keyOf(part, node)].push_back(i);
    }
    std::vector<bool> gone(data.parts.size(), false);
    for (const auto& [key, members] : groups) {
        const auto isSub = [&](size_t i) { return parsePartName(data.parts[i].name).sub; };
        if (members.size() < 2 || std::none_of(members.begin(), members.end(), isSub)) continue;
        // The piece itself keeps its name; without it the first sub-part does.
        const auto itself = std::find_if_not(members.begin(), members.end(), isSub);
        const size_t into = itself != members.end() ? *itself : members.front();
        Part& target = data.parts[into];
        MeshData joined;
        mat4 toCarrier(1.0f);
        const int node = carrier(target, toCarrier);
        for (const size_t i : members) {
            const Part& part = data.parts[i];
            mat4 place(1.0f);
            if (!part.mesh.skinned()) carrier(part, place);
            joined.append(part.mesh, place);
            joined.skin.insert(joined.skin.end(), part.mesh.skin.begin(), part.mesh.skin.end());
            gone[i] = i != into;
        }
        target.mesh = std::move(joined);
        target.sharedMesh = -1;
        if (!target.mesh.skinned()) {
            target.node = node;
            target.offset = mat4(1.0f);
            target.transform = mat4(1.0f);
            for (int n = node; n >= 0; n = data.nodes[static_cast<size_t>(n)].parent)
                target.transform = data.nodes[static_cast<size_t>(n)].local * target.transform;
        }
    }
    std::vector<Part> kept;
    kept.reserve(data.parts.size());
    for (size_t i = 0; i < data.parts.size(); ++i)
        if (!gone[i]) kept.push_back(std::move(data.parts[i]));
    data.parts = std::move(kept);
}

Model gltf::withoutGpu(const ModelData& data) {
    Model model;
    model.nodes = data.nodes;
    model.jointNodes = data.jointNodes;
    model.lights = data.lights;
    model.skeleton = data.skeleton;
    model.animations = data.animations;
    if (!model.skeleton.empty()) {
        computeJointMatrices(model.skeleton, model.skeleton.restPose(), model.restJointMatrices);
        computeSkinMatrices(model.skeleton, model.restJointMatrices, model.restSkinMatrices);
    }
    for (const ModelData::Part& part : data.parts) {
        if (part.mesh.vertices.empty() || part.mesh.indices.empty()) continue;
        ModelPart out;
        out.name = part.name;
        out.material = part.material;
        out.transform = part.transform;
        out.node = part.node;
        out.offset = part.offset;
        out.bends = part.bends;
        out.bounds = part.mesh.bounds();
        // In the rest pose; close enough for a part that bends.
        mat4 at = part.transform;
        if (part.mesh.skinned() && part.node >= 0) {
            at = part.offset;
            for (int n = part.node; n >= 0; n = data.nodes[static_cast<size_t>(n)].parent) at = data.nodes[static_cast<size_t>(n)].local * at;
        }
        const AABB b = geom::transformBounds(out.bounds, at);
        model.bounds = model.parts.empty() ? b : AABB{glm::min(model.bounds.min, b.min), glm::max(model.bounds.max, b.max)};
        model.parts.push_back(std::move(out));
    }
    return model;
}

} // namespace sd
