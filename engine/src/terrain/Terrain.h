#pragma once
// Terrain component: a sculptable heightmap with painted material layers and foliage.
//
//   Entity e = world.create(Transform{{-100, 0, -100}}, "Terrain");   // the terrain's corner
//   Terrain& t = world.add<Terrain>(e);
//   t.size = {200, 200};  t.heightScale = 40;  t.resolution = 257;
//   t.layers = {TerrainLayer::builtin("grass"), TerrainLayer::builtin("rock")};
//   TerrainData& data = t.ensureData();
//   terrain::generateFbm(data, {.seed = 7});                 // terrain/TerrainTools.h
//   terrain::autoPaint(data, {{.layer = 1, .minSlope = 30}});
//
// The entity's position is the terrain's corner: it covers x 0..size.x and z 0..size.y
// from there, y up. Rotation and scale of the entity are ignored. World::render draws it,
// the scene's PhysicsWorld gives it a static height field body (the component adds a
// RigidBody and a CollisionShape to its entity for that; set friction and layer there)
// and the Navigation builds its navmesh over it like over any static body.
//
// The heights, weights and foliage live in a TerrainData (terrain/TerrainData.h), saved in
// a sidecar file `path` (relative to the assets folder, e.g. "scenes/valley.terrain") so
// the scene file stays small. Loading a scene loads the sidecar; save() writes it.
//
// World streaming: use one Terrain per streaming cell, each sized to the cell and placed
// at the cell's corner; terrain::matchEdges() makes neighbouring tiles meet (see README).
#include "core/Types.h"
#include "math/Geometry.h"
#include "scene/World.h"
#include "terrain/TerrainData.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sd {

// One paintable material. Textures are asset paths ("" = none), or "builtin:<kind>" for
// the engine's procedural ones: grass, dirt, rock, sand, snow, forest.
struct TerrainLayer {
    std::string name = "Layer";
    std::string albedo = "builtin:grass"; // sRGB; alpha = height, for height blending
    std::string normal;                   // tangent-space (+Y up); alpha = roughness (optional)
    vec3 color{1.0f};                     // sRGB tint
    float tiling = 4.0f;                  // metres per repeat
    float roughness = 0.9f;
    float normalStrength = 1.0f;
    float heightBlend = 0.5f;             // 0 = plain cross-fade .. 1 = the higher material wins sharply

    static TerrainLayer builtin(const std::string& kind, float tiling = 4.0f);
    friend bool operator==(const TerrainLayer&, const TerrainLayer&) = default;
};

// One kind of foliage scattered over the terrain. Instances live in the TerrainData.
struct FoliageLayer {
    std::string name = "Grass";
    // "builtin:grass" (blades with wind sway, drawn instanced), "builtin:tree", "builtin:bush",
    // "builtin:rock", "mesh:<MeshLibrary name>", or a model asset path ("models/pine.glb").
    std::string mesh = "builtin:grass";
    float density = 2.0f;           // instances per square metre at full brush strength
    vec2 scale{0.8f, 1.2f};         // random between x and y
    bool randomRotation = true;
    vec2 slope{0.0f, 35.0f};        // degrees: only on ground between x and y
    vec2 height{-1.0e6f, 1.0e6f};   // local metres: only between x and y
    u32 layerMask = 0xFF;           // bit i: allowed where material layer i dominates
    float cullDistance = 60.0f;     // not drawn beyond this (shrinks away over the last fifth)
    vec3 color{1.0f};               // sRGB tint
    float colorVariation = 0.2f;    // random darkening per instance
    float wind = 1.0f;              // sway strength (grass)
    bool castShadows = true;        // mesh kinds only
    bool collider = false;          // trees: an upright capsule in the terrain's body
    float colliderRadius = 0.3f;    // metres at scale 1
    float colliderHeight = 3.0f;

    bool isGrass() const { return mesh == "builtin:grass"; }
    friend bool operator==(const FoliageLayer&, const FoliageLayer&) = default;
};

struct Terrain {
    vec2 size{100.0f};          // metres (x, z)
    float heightScale = 20.0f;  // metres: the height of a white heightmap pixel
    int resolution = 129;       // samples per side: 33, 65, 129, 257, 513, 1025
    std::string path;           // sidecar file, relative to the assets folder
    std::vector<TerrainLayer> layers = {TerrainLayer{}};
    std::vector<FoliageLayer> foliage;
    bool visible = true;
    bool castShadows = true;
    bool collision = true;       // static height field body (and tree colliders)
    float lodDistance = 1.0f;    // > 1 keeps detail further away
    float triplanar = 1.0f;      // 0 off .. 1: steep slopes are textured from the side
    float antiTiling = 0.5f;     // 0 off .. 1: breaks up the repetition of the layer textures
    float macroVariation = 0.3f; // 0 off .. 1: large-scale colour variation
    int textureSize = 512;       // layer textures are resized to this (128..2048)

    // The data, shared with the renderer; created (flat) on first use. size, heightScale
    // and resolution are applied to it by ensureData(), which every consumer calls.
    std::shared_ptr<TerrainData> data;
    TerrainData& ensureData();
    const TerrainData* dataIfAny() const { return data.get(); }

    // Reads / writes the sidecar `path`. load() returns false when the file is missing or damaged.
    bool load();
    bool save() const;

    // Runtime: what the collision shape was last built from, and world-space areas whose
    // height changed since the navmesh last looked (Navigation takes them).
    u64 collisionRevision = 0;
    u64 collisionHeightRevision = 0;
    u64 collisionFoliageRevision = 0;
    std::vector<AABB> navDirty;
};

namespace terrain {

// Result of the world-space queries below.
struct TerrainHit {
    Entity entity = kNullEntity;
    vec3 point{0.0f};
    vec3 normal{0.0f, 1.0f, 0.0f};
    float distance = 0.0f;
    explicit operator bool() const { return entity != kNullEntity; }
};

// The terrain under a world position (kNullEntity if none), and its corner.
Entity findAt(World& world, float x, float z);
vec3 origin(const World& world, Entity terrainEntity);
// Ground height (world y) under a world position; `fallback` where there is no terrain.
float height(World& world, float x, float z, float fallback = 0.0f);
// Surface normal under a world position; +Y where there is no terrain.
vec3 normal(World& world, float x, float z);
// Nearest terrain a world-space ray hits (CPU, exact to the heightmap; no physics needed).
TerrainHit raycast(World& world, const Ray& ray, float maxDistance);

// Gives every Terrain with `collision` a static body matching its current heights
// (RigidBody + CollisionShape on the entity) and removes it when collision is off. The
// PhysicsWorld calls it before each step; waits while TerrainData::editing().
void syncColliders(World& world);

// Makes two neighbouring tiles of the same resolution meet: the shared border samples of
// `a` and `b` are set to their average. `bSide`: 0 = b is at +X of a, 1 = b is at +Z of a.
void matchEdges(TerrainData& a, TerrainData& b, int bSide);

// When a Terrain is read from a scene, the source (if set) is asked for its data before
// the sidecar file is: the editor hands out its unsaved working copy this way. Return
// nullptr to fall back to the file. Pass {} to remove the source.
using DataSource = std::function<std::shared_ptr<TerrainData>(const Terrain&)>;
void setDataSource(DataSource source);

// Registers the Terrain component with the reflection system (scene files, inspector).
void registerComponents();

} // namespace terrain

} // namespace sd
