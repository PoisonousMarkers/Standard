#include "terrain/Terrain.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "physics/PhysicsComponents.h"
#include "scene/Reflection.h"
#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>

namespace sd {

TerrainLayer TerrainLayer::builtin(const std::string& kind, float tiling) {
    TerrainLayer l;
    l.name = kind;
    if (!l.name.empty()) l.name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(l.name[0])));
    l.albedo = "builtin:" + kind;
    l.normal = "builtin:" + kind;
    l.tiling = tiling;
    l.roughness = kind == "rock" ? 0.8f : kind == "snow" ? 0.6f : 0.95f;
    l.heightBlend = kind == "rock" ? 0.8f : 0.5f;
    return l;
}

TerrainData& Terrain::ensureData() {
    resolution = TerrainData::validResolution(resolution);
    size = glm::max(size, vec2(1.0f));
    heightScale = std::max(heightScale, 0.01f);
    if (!data) data = std::make_shared<TerrainData>(resolution, size, heightScale);
    if (data->resolution() != resolution) data->setResolution(resolution);
    if (data->size() != size || data->heightScale() != heightScale) data->setDimensions(size, heightScale);
    return *data;
}

bool Terrain::load() {
    if (path.empty()) return false;
    auto loaded = std::make_shared<TerrainData>(TerrainData::validResolution(resolution), size, heightScale);
    if (!loaded->load(assets::path(path))) return false;
    // The file knows the sample count; the component's size and height scale win (ensureData).
    resolution = loaded->resolution();
    data = std::move(loaded);
    ensureData();
    return true;
}

bool Terrain::save() const {
    if (path.empty() || !data) return false;
    return data->save(assets::path(path));
}

namespace terrain {

vec3 origin(const World& world, Entity e) {
    if (!world.valid(e)) return vec3(0.0f);
    return vec3(world.worldMatrix(e)[3]);
}

Entity findAt(World& world, float x, float z) {
    for (auto [e, t] : world.view<Terrain>().each()) {
        if (world.pendingDestroy(e)) continue;
        const vec3 o = origin(world, e);
        if (x >= o.x && z >= o.z && x <= o.x + t.size.x && z <= o.z + t.size.y) return e;
    }
    return kNullEntity;
}

float height(World& world, float x, float z, float fallback) {
    const Entity e = findAt(world, x, z);
    if (e == kNullEntity) return fallback;
    const vec3 o = origin(world, e);
    return o.y + world.get<Terrain>(e).ensureData().height(x - o.x, z - o.z);
}

vec3 normal(World& world, float x, float z) {
    const Entity e = findAt(world, x, z);
    if (e == kNullEntity) return vec3(0.0f, 1.0f, 0.0f);
    const vec3 o = origin(world, e);
    return world.get<Terrain>(e).ensureData().normal(x - o.x, z - o.z);
}

TerrainHit raycast(World& world, const Ray& ray, float maxDistance) {
    TerrainHit best;
    best.distance = maxDistance;
    for (auto [e, t] : world.view<Terrain>().each()) {
        if (world.pendingDestroy(e)) continue;
        const vec3 o = origin(world, e);
        float d = 0.0f;
        vec3 n{0.0f, 1.0f, 0.0f};
        if (!t.ensureData().raycast({ray.origin - o, ray.direction}, best.distance, d, &n)) continue;
        if (d > best.distance) continue;
        best.entity = e;
        best.distance = d;
        best.point = ray.origin + ray.direction * d;
        best.normal = n;
    }
    return best;
}

void syncColliders(World& world) {
    auto view = world.view<Terrain>();
    if (view.begin() == view.end()) return;
    // Collect first: adding components below must not disturb the iteration.
    std::vector<Entity> entities(view.begin(), view.end());
    for (Entity e : entities) {
        if (world.pendingDestroy(e)) continue;
        Terrain& t = world.get<Terrain>(e);
        const CollisionShape* existing = world.tryGet<CollisionShape>(e);
        const bool ours = existing && existing->type == CollisionShape::Type::HeightField;
        if (!t.collision) {
            if (ours) {
                world.remove<CollisionShape>(e);
                t.collisionRevision = 0;
            }
            continue;
        }
        if (existing && !ours) continue; // the entity has its own shape: leave it alone
        TerrainData& data = t.ensureData();
        if (data.editing() && ours && existing->geometry) continue; // mid-stroke: rebuilt when it ends
        bool colliders = false;
        for (const FoliageLayer& l : t.foliage) colliders = colliders || l.collider;
        const u64 heightRevision = data.revision(TerrainChannel::Height);
        const u64 key = heightRevision * 1000003ull + data.layoutRevision() * 8191ull +
                        (colliders ? data.revision(TerrainChannel::Foliage) * 131ull : 0ull) +
                        static_cast<u64>(reinterpret_cast<std::uintptr_t>(&data));
        if (ours && existing->geometry && key == t.collisionRevision) continue;

        // Tell the navmesh which part moved (everything, the first time).
        const vec3 o = origin(world, e);
        TerrainRect dirty = t.collisionRevision == 0 ? data.fullRect() : data.dirtySince(TerrainChannel::Height, t.collisionHeightRevision);
        if (colliders && t.collisionRevision != 0)
            dirty = dirty.merged(data.dirtySince(TerrainChannel::Foliage, t.collisionFoliageRevision));
        if (!dirty.empty()) {
            const vec2 cell = data.cellSize();
            const AABB b = data.bounds();
            AABB area{o + vec3(static_cast<float>(dirty.x0) * cell.x, b.min.y - 1.0f, static_cast<float>(dirty.z0) * cell.y),
                      o + vec3(static_cast<float>(dirty.x1) * cell.x, b.max.y + 4.0f, static_cast<float>(dirty.z1) * cell.y)};
            if (t.navDirty.size() >= 32) {
                for (const AABB& a : t.navDirty) area = {glm::min(area.min, a.min), glm::max(area.max, a.max)};
                t.navDirty.clear();
            }
            t.navDirty.push_back(area);
        }

        auto geometry = std::make_shared<CollisionGeometry>();
        geometry->heightSamples = data.resolution();
        geometry->heightCell = data.cellSize();
        const std::span<const u16> raw = data.rawHeights();
        geometry->heights.resize(raw.size());
        const float scale = data.heightScale() / 65535.0f;
        for (size_t i = 0; i < raw.size(); ++i) geometry->heights[i] = static_cast<float>(raw[i]) * scale;
        if (colliders)
            data.forEachFoliage([&](const FoliageInstance& f) {
                if (f.layer >= t.foliage.size() || !t.foliage[f.layer].collider) return;
                const FoliageLayer& l = t.foliage[f.layer];
                geometry->capsules.push_back({f.position, l.colliderRadius * f.scale, l.colliderHeight * f.scale});
            });
        if (!world.has<RigidBody>(e)) world.add<RigidBody>(e, RigidBody::fixed());
        world.add<CollisionShape>(e, CollisionShape::heightField(std::move(geometry)));
        Terrain& again = world.get<Terrain>(e);
        again.collisionRevision = key;
        again.collisionHeightRevision = heightRevision;
        again.collisionFoliageRevision = data.revision(TerrainChannel::Foliage);
    }
}

void matchEdges(TerrainData& a, TerrainData& b, int bSide) {
    if (a.resolution() != b.resolution()) {
        SD_WARN("Terrain: matchEdges needs tiles of the same resolution ({} and {})", a.resolution(), b.resolution());
        return;
    }
    const int n = a.resolution();
    // Compare in metres (the tiles may have different height scales), store per tile.
    std::vector<float> metres(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float ha = bSide == 0 ? a.sampleHeight(n - 1, i) : a.sampleHeight(i, n - 1);
        const float hb = bSide == 0 ? b.sampleHeight(0, i) : b.sampleHeight(i, 0);
        metres[static_cast<size_t>(i)] = 0.5f * (ha + hb);
    }
    const TerrainRect aRect = bSide == 0 ? TerrainRect{n - 1, 0, n, n} : TerrainRect{0, n - 1, n, n};
    const TerrainRect bRect = bSide == 0 ? TerrainRect{0, 0, 1, n} : TerrainRect{0, 0, n, 1};
    a.setHeights(aRect, metres);
    b.setHeights(bRect, metres);
}

namespace {
DataSource& dataSource() {
    static DataSource source;
    return source;
}
} // namespace

void setDataSource(DataSource source) { dataSource() = std::move(source); }

void registerComponents() {
    auto builder = reflect<Terrain>("Terrain");
    builder.category("Rendering")
        .field("Size", &Terrain::size, {.min = 1, .max = 16384, .speed = 0.5f, .tooltip = "Metres along X and Z, from the entity's position"})
        .field("Height Scale", &Terrain::heightScale, {.min = 0.01f, .max = 4096, .speed = 0.1f, .tooltip = "Metres: the highest the terrain can be"})
        .field("Resolution", &Terrain::resolution, {.min = 33, .max = 2049, .tooltip = "Samples per side: 33, 65, 129, 257, 513, 1025 or 2049. Changing it resamples the heights (lowering it loses detail)"})
        .field("Path", &Terrain::path, {.tooltip = "Sidecar file with the heights, relative to the assets folder (e.g. scenes/level.terrain)"})
        .field("Visible", &Terrain::visible)
        .field("Cast Shadows", &Terrain::castShadows)
        .field("Collision", &Terrain::collision, {.tooltip = "Static height field body, plus tree colliders"})
        .field("LOD Distance", &Terrain::lodDistance, {.min = 0.25f, .max = 8, .speed = 0.01f, .tooltip = "> 1 keeps detail further away"})
        .field("Triplanar", &Terrain::triplanar, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "Texture steep slopes from the side"})
        .field("Anti Tiling", &Terrain::antiTiling, {.min = 0, .max = 1, .speed = 0.01f})
        .field("Macro Variation", &Terrain::macroVariation, {.min = 0, .max = 1, .speed = 0.01f})
        .field("Texture Size", &Terrain::textureSize, {.min = 128, .max = 2048, .tooltip = "Layer textures are resized to this"});
    const ComponentInfo* info = &builder.info();
    builder.json(
        [info](const Terrain& t, Json& out, const SerializeContext& ctx) {
            fieldsToJson(*info, &t, out, ctx);
            Json layers = Json::array();
            for (const TerrainLayer& l : t.layers) {
                Json j;
                j["Name"] = l.name;
                j["Albedo"] = l.albedo;
                j["Normal"] = l.normal;
                j["Color"] = toJson(l.color);
                j["Tiling"] = toJson(l.tiling);
                j["Roughness"] = toJson(l.roughness);
                j["Normal Strength"] = toJson(l.normalStrength);
                j["Height Blend"] = toJson(l.heightBlend);
                layers.push_back(std::move(j));
            }
            out["Layers"] = std::move(layers);
            Json foliage = Json::array();
            for (const FoliageLayer& f : t.foliage) {
                Json j;
                j["Name"] = f.name;
                j["Mesh"] = f.mesh;
                j["Density"] = toJson(f.density);
                j["Scale"] = toJson(f.scale);
                j["Random Rotation"] = f.randomRotation;
                j["Slope"] = toJson(f.slope);
                j["Height"] = toJson(f.height);
                j["Layer Mask"] = f.layerMask;
                j["Cull Distance"] = toJson(f.cullDistance);
                j["Color"] = toJson(f.color);
                j["Color Variation"] = toJson(f.colorVariation);
                j["Wind"] = toJson(f.wind);
                j["Cast Shadows"] = f.castShadows;
                j["Collider"] = f.collider;
                j["Collider Radius"] = toJson(f.colliderRadius);
                j["Collider Height"] = toJson(f.colliderHeight);
                foliage.push_back(std::move(j));
            }
            out["Foliage"] = std::move(foliage);
        },
        [info](Terrain& t, const Json& in, const SerializeContext& ctx) {
            const std::string oldPath = t.path;
            fieldsFromJson(*info, &t, in, ctx);
            auto text = [](const Json& j, const char* key, std::string& out) {
                if (auto it = j.find(key); it != j.end() && it->is_string()) out = it->get<std::string>();
            };
            auto flag = [](const Json& j, const char* key, bool& out) {
                if (auto it = j.find(key); it != j.end() && it->is_boolean()) out = it->get<bool>();
            };
            auto number = [](const Json& j, const char* key, auto& out) {
                if (auto it = j.find(key); it != j.end()) fromJson(*it, out);
            };
            if (auto it = in.find("Layers"); it != in.end() && it->is_array()) {
                t.layers.clear();
                for (const Json& j : *it) {
                    if (!j.is_object() || t.layers.size() >= static_cast<size_t>(TerrainData::kMaxLayers)) continue;
                    TerrainLayer l;
                    text(j, "Name", l.name);
                    text(j, "Albedo", l.albedo);
                    text(j, "Normal", l.normal);
                    number(j, "Color", l.color);
                    number(j, "Tiling", l.tiling);
                    number(j, "Roughness", l.roughness);
                    number(j, "Normal Strength", l.normalStrength);
                    number(j, "Height Blend", l.heightBlend);
                    t.layers.push_back(std::move(l));
                }
            }
            if (auto it = in.find("Foliage"); it != in.end() && it->is_array()) {
                t.foliage.clear();
                for (const Json& j : *it) {
                    if (!j.is_object()) continue;
                    FoliageLayer f;
                    text(j, "Name", f.name);
                    text(j, "Mesh", f.mesh);
                    number(j, "Density", f.density);
                    number(j, "Scale", f.scale);
                    flag(j, "Random Rotation", f.randomRotation);
                    number(j, "Slope", f.slope);
                    number(j, "Height", f.height);
                    if (auto m = j.find("Layer Mask"); m != j.end() && m->is_number_unsigned()) f.layerMask = m->get<u32>();
                    number(j, "Cull Distance", f.cullDistance);
                    number(j, "Color", f.color);
                    number(j, "Color Variation", f.colorVariation);
                    number(j, "Wind", f.wind);
                    flag(j, "Cast Shadows", f.castShadows);
                    flag(j, "Collider", f.collider);
                    number(j, "Collider Radius", f.colliderRadius);
                    number(j, "Collider Height", f.colliderHeight);
                    t.foliage.push_back(std::move(f));
                }
            }
            // The heights come from the sidecar: read it when the component arrives from a
            // file (no data yet) or now points at another one. An edit of the other fields
            // (inspector, undo) keeps the data that is being worked on.
            if (!t.path.empty() && (!t.data || t.path != oldPath)) {
                std::shared_ptr<TerrainData> provided = dataSource() ? dataSource()(t) : nullptr;
                if (provided) t.data = std::move(provided); // the editor's working copy
                else if (!t.load() && !t.data) SD_WARN("Terrain: could not load '{}'; starting flat", t.path);
            }
            t.ensureData();
        });
}

} // namespace terrain

} // namespace sd
