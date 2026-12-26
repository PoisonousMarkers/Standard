#include "SiteMesh.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace wl {

using namespace sd;

namespace {

using Part = ModelData::Part;

// What has to be the same for two parts to be one draw call.
bool sameLook(const Part& a, const Part& b) {
    const Material &m = a.material, &n = b.material;
    return a.albedoImage == b.albedoImage && a.normalImage == b.normalImage && a.metallicRoughnessImage == b.metallicRoughnessImage && a.occlusionImage == b.occlusionImage &&
           a.emissiveImage == b.emissiveImage && m.color == n.color && m.emissive == n.emissive && m.emissiveIntensity == n.emissiveIntensity && m.unlit == n.unlit &&
           m.metallic == n.metallic && m.roughness == n.roughness && m.normalScale == n.normalScale && m.occlusionStrength == n.occlusionStrength && m.glass == n.glass;
}

// Only where things are, each place once: a third of the size.
MeshData plain(const MeshData& mesh) {
    struct Hash {
        size_t operator()(const vec3& p) const {
            u32 b[3];
            std::memcpy(b, &p, sizeof b);
            return (b[0] * 73856093u) ^ (b[1] * 19349663u) ^ (b[2] * 83492791u);
        }
    };
    MeshData out;
    std::unordered_map<vec3, u32, Hash> known;
    known.reserve(mesh.vertices.size() / 2);
    out.indices.reserve(mesh.indices.size());
    for (const u32 i : mesh.indices) {
        const vec3 p = mesh.vertices[i].position;
        const auto [it, fresh] = known.try_emplace(p, static_cast<u32>(out.vertices.size()));
        if (fresh) out.vertices.push_back({p, vec3(0.0f, 1.0f, 0.0f), vec2(0.0f)});
        out.indices.push_back(it->second);
    }
    return out;
}

std::string nameOf(const char* what, float cell) { return cell > 0.0f ? std::string(what) + "-" + std::to_string(static_cast<int>(std::lround(cell * 1000.0f))) : what; }

u64 mixed(u64 h, i64 v) {
    h = (h ^ static_cast<u64>(v)) * 1099511628211ull;
    return h ^ (h >> 29);
}

void merge(ModelData& model, float piece, float shadow, float cell, bool (*casts)(const std::string& material) = SiteMesh::casts) {
    using Piece = std::tuple<bool, int, int>; // small things, x, z
    const auto pieceOf = [](bool near, const vec3& middle, float size) { return Piece{near, static_cast<int>(std::floor(middle.x / size)), static_cast<int>(std::floor(middle.z / size))}; };
    std::map<Piece, std::vector<Part>> seen;
    std::map<Piece, MeshData> dark;
    for (Part& p : model.parts) {
        const bool near = p.name.starts_with("n");
        if (near && cell > 0.0f) continue;
        const std::string material = SiteMesh::materialOf(p.name);
        MeshData mesh;
        mesh.append(p.mesh, p.transform);
        p.mesh = {};
        const vec3 middle = mesh.bounds().center();
        if (cell <= 0.0f && casts(material)) dark[pieceOf(near, middle, shadow)].append(mesh);
        std::vector<Part>& parts = seen[pieceOf(near, middle, near ? SiteMesh::kNear : piece)];
        const auto same = std::find_if(parts.begin(), parts.end(), [&](const Part& q) { return q.name == material && sameLook(q, p); });
        if (same != parts.end()) {
            same->mesh.append(mesh);
            continue;
        }
        Part q = p;
        q.name = material;
        q.mesh = std::move(mesh);
        q.transform = mat4(1.0f);
        parts.push_back(std::move(q));
    }
    model.parts.clear();
    int number = 0;
    const auto name = [&](const Piece& at, const std::string& material) { return (std::get<0>(at) ? "n_" : "c_") + std::to_string(number) + "_" + material; };
    for (auto& [at, parts] : seen) {
        for (Part& p : parts) {
            p.name = name(at, p.name);
            if (cell > 0.0f) p.mesh = SiteMesh::coarse(p.mesh, cell);
            model.parts.push_back(std::move(p));
        }
        ++number;
    }
    for (auto& [at, mesh] : dark) {
        Part p;
        p.name = name(at, "shadow");
        p.mesh = plain(mesh);
        mesh = {};
        model.parts.push_back(std::move(p));
        ++number;
    }
}

} // namespace

std::string SiteMesh::materialOf(const std::string& part) {
    const size_t x = part.find('_'), z = x == std::string::npos ? x : part.find('_', x + 1);
    return z == std::string::npos ? part : part.substr(z + 1);
}

bool SiteMesh::casts(const std::string& material) {
    static constexpr const char* kNoShadow[] = {"silt", "sand", "deep", "road", "rim", "lamp", "seal", "blue"};
    return std::none_of(std::begin(kNoShadow), std::end(kNoShadow), [&](const char* m) { return material == m; });
}

bool SiteMesh::castsInTown(const std::string& material) {
    static constexpr const char* kNoShadow[] = {"rope", "brass", "zinc", "black", "leaf", "bulb", "day", "ember", "water", "signs", "mirror", "cloth_green", "cloth_blue", "cloth_red", "cloth_straw", "gunmetal", "light", "mark_light", "mark", "glass"};
    return casts(material) && std::none_of(std::begin(kNoShadow), std::end(kNoShadow), [&](const char* m) { return material == m; });
}

// A beam may be narrower than one cell but still run across dozens of pixels. Keep the ends
// of large faces in place, including copies of the same point on a UV seam or a hard edge.
MeshData SiteMesh::coarse(const MeshData& mesh, float cell, bool structure) {
    struct PositionHash {
        size_t operator()(const vec3& v) const {
            const std::hash<float> h;
            return h(v.x) ^ (h(v.y) << 1) ^ (h(v.z) << 2);
        }
    };
    std::unordered_set<vec3, PositionHash> fixed;
    if (structure) {
        constexpr float kMinArea = 4.0f; // PLACEHOLDER: square cells
        const float twice = 2.0f * kMinArea * cell * cell;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const u32* t = &mesh.indices[i];
            const vec3 a = mesh.vertices[t[0]].position, b = mesh.vertices[t[1]].position, c = mesh.vertices[t[2]].position;
            const vec3 area = glm::cross(b - a, c - a);
            if (glm::dot(area, area) < twice * twice) continue;
            fixed.insert(a);
            fixed.insert(b);
            fixed.insert(c);
        }
    }
    MeshData out;
    const bool skinned = mesh.skinned();
    std::unordered_map<u64, u32> cubes, corners;
    std::vector<vec3> places;
    std::vector<u32> cubeOf(mesh.vertices.size()), cornerOf(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        const Vertex& v = mesh.vertices[i];
        u64 key = 14695981039346656037ull;
        if (structure && fixed.contains(v.position)) {
            key = mixed(key, 1);
            for (int k = 0; k < 3; ++k) key = mixed(key, static_cast<i64>(std::hash<float>{}(v.position[k])));
        } else {
            for (int k = 0; k < 3; ++k) key = mixed(key, static_cast<i64>(std::floor(v.position[k] / cell)));
        }
        if (skinned) key = mixed(key, mesh.skin[i].joints[0]); // what moves by itself stays apart
        const auto [cube, first] = cubes.try_emplace(key, static_cast<u32>(places.size()));
        if (first) places.push_back(v.position);
        for (int k = 0; k < 3; ++k) key = mixed(key, std::lround(v.normal[k]));
        for (int k = 0; k < 2; ++k) key = mixed(key, static_cast<i64>(std::floor(v.uv[k] * 8.0f)));
        const auto [corner, fresh] = corners.try_emplace(key, static_cast<u32>(out.vertices.size()));
        if (fresh) {
            out.vertices.push_back({places[cube->second], v.normal, v.uv});
            if (skinned) out.skin.push_back(mesh.skin[i]);
        }
        cubeOf[i] = cube->second, cornerOf[i] = corner->second;
    }
    std::unordered_set<u64> known;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const u32* t = &mesh.indices[i];
        u32 at[3] = {cubeOf[t[0]], cubeOf[t[1]], cubeOf[t[2]]};
        if (at[0] == at[1] || at[1] == at[2] || at[2] == at[0]) continue;
        std::rotate(at, std::min_element(at, at + 3), at + 3);
        if (!known.insert(mixed(mixed(mixed(14695981039346656037ull, at[0]), at[1]), at[2])).second) continue; // it is there already
        for (int k = 0; k < 3; ++k) out.indices.push_back(cornerOf[t[k]]);
    }
    return out;
}

ModelEdit SiteMesh::site(bool land, float cell) {
    return {nameOf(land ? "land" : "site", cell), [land, cell](ModelData& m) { merge(m, land ? kLand : kSite, land ? kLandShadow : kShadow, cell); }};
}

ModelEdit SiteMesh::town() {
    return {"town", [](ModelData& m) { merge(m, kTown, kTownShadow, 0.0f, castsInTown); }};
}

ModelEdit SiteMesh::prop(float cell) {
    return {nameOf("prop", cell), [cell](ModelData& m) {
                std::vector<Part> parts;
                for (Part& p : m.parts) {
                    if (p.name.starts_with("col_")) continue;
                    const auto same = std::find_if(parts.begin(), parts.end(), [&](const Part& q) { return sameLook(q, p); });
                    if (same != parts.end()) {
                        same->mesh.append(p.mesh, p.transform);
                        continue;
                    }
                    MeshData mesh;
                    mesh.append(p.mesh, p.transform);
                    p.mesh = std::move(mesh);
                    p.transform = mat4(1.0f);
                    parts.push_back(std::move(p));
                }
                if (cell > 0.0f)
                    for (Part& p : parts) p.mesh = coarse(p.mesh, cell);
                if (parts.size() > 1) { // one for the shadow maps
                    Part dark{.name = "shadow"};
                    for (const Part& p : parts) dark.mesh.append(p.mesh);
                    dark.mesh = plain(dark.mesh);
                    parts.push_back(std::move(dark));
                }
                m.parts = std::move(parts);
            }};
}

ModelEdit SiteMesh::machine(float cell, bool one) {
    return {nameOf(one ? "one" : "machine", cell), [cell, one](ModelData& m) {
                std::vector<Part> parts;
                std::vector<size_t> large; // the triangles of the largest in each: with `one`, it says how it looks
                int number = 0;
                for (Part& p : m.parts) {
                    if (p.mesh.vertices.empty() || p.mesh.indices.empty()) continue; // it has no number in the model either
                    const std::string name = std::to_string(number++);
                    const bool glows = glm::length(p.material.emissive) > 1.0e-3f;
                    size_t to = 0;
                    while (to < parts.size() && (glows || glm::length(parts[to].material.emissive) > 1.0e-3f || !(one || sameLook(parts[to], p)))) ++to;
                    if (to == parts.size()) {
                        parts.push_back({.name = name, .mesh = {}, .material = p.material});
                        parts.back().albedoImage = p.albedoImage, parts.back().normalImage = p.normalImage, parts.back().metallicRoughnessImage = p.metallicRoughnessImage;
                        parts.back().occlusionImage = p.occlusionImage, parts.back().emissiveImage = p.emissiveImage;
                        large.push_back(0);
                    }
                    Part& q = parts[to];
                    if (p.mesh.indices.size() > large[to]) q.name = name, large[to] = p.mesh.indices.size();
                    const u32 base = static_cast<u32>(q.mesh.vertices.size());
                    q.mesh.vertices.insert(q.mesh.vertices.end(), p.mesh.vertices.begin(), p.mesh.vertices.end());
                    q.mesh.skin.insert(q.mesh.skin.end(), p.mesh.skin.begin(), p.mesh.skin.end());
                    for (const u32 i : p.mesh.indices) q.mesh.indices.push_back(base + i);
                }
                for (Part& p : parts) {
                    p.mesh = coarse(p.mesh, cell, false);
                    p.albedoImage = p.normalImage = p.metallicRoughnessImage = p.occlusionImage = p.emissiveImage = -1; // the model has them
                }
                m.parts = std::move(parts);
                m.images.clear();
                m.imageFiles.clear();
                m.animations.clear();
            },
            true};
}

} // namespace wl
