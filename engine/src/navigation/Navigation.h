#pragma once
// AI navigation (Recast & Detour behind our own types). Every Scene owns one:
//
//   NavMeshSettings s;                      // agent size, slope, cell size...
//   navigation().build(s);                  // from the static physics bodies
//   std::vector<vec3> path = navigation().findPath(from, to);
//
//   Entity npc = world().create(Transform{{0, 0, 0}});
//   world().add<NavAgent>(npc);             // walked by the crowd every fixed step
//   navigation().setDestination(npc, target);
//   if (navigation().arrived(npc)) ...
//
// Building: build() gathers the triangles of every entity with a Static (non-sensor)
// RigidBody + CollisionShape (box, sphere, capsule, hull, mesh: whatever the physics
// body is, see PhysicsWorld::bodyTriangles), plus the meshes of MeshRenderer entities
// tagged NavMeshSource, and runs Recast on a grid of tiles (NavMeshSettings::tileSize).
// It is synchronous: a few milliseconds for a small level, more for big ones (beginBuild /
// buildStep spread it over frames). Save
// the result with save() (next to the scene: pathForScene) and load() it at start-up
// instead of building.
//
// Changes after the build: tiles are rebuilt one by one, in step() (or updateTiles()):
//   - temporary obstacles (addBoxObstacle / addCylinderObstacle) carve their area
//     (grown by the agent radius) out of the tiles they touch until removed;
//   - with NavMeshSettings::trackStatics (default on), a static body that is added,
//     moved or removed rebuilds the tiles under its old and new bounds.
// Tiles only exist inside the bounds of the first build (or NavMeshSettings::bounds):
// geometry added outside them is not walkable until the next full build().
//
// Rising water: with NavMeshSettings::bandHeight the ground is split into level bands when
// it is built, and setFloodLevel() closes every band that lies below a height and opens it
// again when the level falls. Nothing is rebuilt, so it is cheap at any map size and the
// ground comes back exactly as it was. Closed ground does not exist for queries and agents.
//
// Agents: an entity with Transform + NavAgent joins the crowd (DetourCrowd) at the
// next step(). The crowd steers it along its path, avoids other agents and writes
// its Transform::position each step: the feet, snapped to the navmesh surface (and
// its rotation, to face where it goes, when NavAgent::faceMovement). Moving the
// Transform yourself teleports the agent. Agents do not use physics bodies: give an
// agent a Kinematic RigidBody if physics objects should be pushed by it. An agent's
// Transform is used as a world-space pose, so keep agents at the root of the hierarchy.
//
// The Application calls step() each fixed step, after Scene::fixedUpdate and the
// scripts' fixedUpdate and before the physics step. Nothing is allocated until the
// first build() / load(). Call everything from the main thread.
#include "core/Types.h"
#include "math/Geometry.h"
#include "render/DebugLine.h"
#include "scene/World.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

class MeshLibrary;
class PhysicsWorld;
class Renderer;

// Walks the entity over the navmesh (see the top of this file). Runtime state
// (path, velocity) lives in the Navigation; only the settings are saved.
struct NavAgent {
    float radius = 0.4f;           // m, used for avoidance (the navmesh keeps NavMeshSettings::agentRadius from walls)
    float height = 1.8f;           // m
    float maxSpeed = 3.5f;         // m/s
    float acceleration = 10.0f;    // m/s^2
    float stoppingDistance = 0.2f; // m: arrived when this close to the destination
    bool avoidance = true;         // steer around other agents (off: only pushed apart on contact)
    bool faceMovement = true;      // turn the Transform toward the walking direction

    friend bool operator==(const NavAgent&, const NavAgent&) = default;
};

// Tag for MeshRenderer entities whose mesh should be walkable geometry in build()
// (for level art without physics bodies). The CPU copy of the mesh comes from the
// MeshLibrary: by `mesh` name, or, when empty, by the name the MeshRenderer's mesh
// was registered under.
struct NavMeshSource {
    std::string mesh;
};

struct NavMeshSettings {
    float agentRadius = 0.4f;     // m: walls are kept this far away
    float agentHeight = 1.8f;     // m: lower ceilings are not walkable
    float maxClimb = 0.4f;        // m: tallest step walked up
    float maxSlopeDegrees = 45.0f;
    float cellSize = 0.2f;        // m, horizontal voxel size (smaller: more exact, slower)
    float cellHeight = 0.1f;      // m, vertical voxel size
    int tileSize = 48;            // cells per tile side
    float minRegionSize = 4.0f;   // cells (squared): smaller islands are dropped
    float edgeMaxError = 1.3f;    // contour simplification, in cells
    u32 layerMask = kLayerAll;    // static bodies on these layers are used
    bool includeMeshSources = true; // MeshRenderer + NavMeshSource entities
    bool trackStatics = true;     // rebuild tiles when static bodies change (see above)
    bool includeAllMeshes = false; // every visible MeshRenderer, tagged or not (not agents or moving bodies)
    int maxAgents = 128;
    // Area covered by tiles; empty (min == max) = the bounds of the geometry.
    AABB bounds{};
    // m: ground is split where it crosses a whole multiple of this height, for
    // setFloodLevel(). 0 = off. Heights are exact to about cellHeight. At most 62 bands
    // above the lowest ground: what is higher never floods.
    float bandHeight = 0.0f;
};

// Result of Navigation::raycast.
struct NavRayHit {
    bool hit = false;   // false: the whole segment is on the navmesh
    float t = 1.0f;     // fraction of the segment walked before the edge
    vec3 point{0.0f};   // where it stopped (on the navmesh surface)
    vec3 normal{0.0f};  // normal of the navmesh edge it hit (horizontal)
    explicit operator bool() const { return hit; }
};

// Result of Navigation::nearestHighGround.
struct NavHighGround {
    vec3 point{0.0f};
    float distance = 0.0f;   // m to walk there, roughly
    bool highEnough = false; // false: nothing reachable was, and this is the highest there is
};

class Navigation {
public:
    Navigation(World& world, PhysicsWorld& physics);
    ~Navigation();
    Navigation(const Navigation&) = delete;
    Navigation& operator=(const Navigation&) = delete;

    // CPU meshes for NavMeshSource entities. The Scene sets the Application's; without
    // one only the built-ins ("cube", "sphere", "plane") resolve.
    void setMeshLibrary(MeshLibrary* meshes) { m_meshes = meshes; }

    // --- Building ---
    // Builds the navmesh from the scene (see the top of this file). Syncs the physics
    // first. Returns false (and keeps no navmesh) if nothing walkable was found.
    bool build(const NavMeshSettings& settings = {});
    void clear();
    bool hasNavMesh() const;
    const NavMeshSettings& settings() const { return m_settings; }
    // Rebuilds every tile overlapping `area` from the current scene now.
    void rebuildArea(const AABB& area);
    // Rebuilds tiles marked by obstacles and static changes; returns how many. step()
    // calls it; call it yourself to see the effect of an obstacle at once.
    // maxTiles > 0 rebuilds at most that many (the rest stay marked for later).
    int updateTiles(int maxTiles = 0);
    // Most tiles step() rebuilds per fixed step (0 = all, the default). Streamed levels
    // set a few, so a cell of static geometry arriving doesn't stall one frame.
    void setTileBudget(int tilesPerStep) { m_tileBudget = tilesPerStep; }
    int tileBudget() const { return m_tileBudget; }
    // Tiles marked for rebuilding and not rebuilt yet.
    size_t dirtyTileCount() const;
    size_t tileCount() const;   // tiles that have polygons
    size_t polygonCount() const;
    float lastBuildMs() const { return m_lastBuildMs; }

    // Time-sliced build, for tools and loading screens that must keep drawing frames:
    // beginBuild() gathers the geometry (as build() does) and lays out the tiles, then
    // each buildStep() builds tiles for about `budgetMs` and returns true once it is
    // done. Until then the previous navmesh stays in use; at the end the new one
    // replaces it (or, if nothing was walkable, there is none, as after a failed
    // build()). buildSucceeded() tells which. beginBuild() returns false (and clears the
    // navmesh) if there is no geometry. A new beginBuild / build / load / clear cancels it.
    bool beginBuild(const NavMeshSettings& settings = {});
    bool buildStep(float budgetMs);
    bool building() const { return m_pending != nullptr; }
    float buildProgress() const; // 0..1 while building, 1 otherwise
    void cancelBuild();
    bool buildSucceeded() const { return m_lastBuildOk; }

    // Binary file with the settings and every tile. load() replaces the navmesh (and
    // keeps the agents). The scene file "levels/a.scene" gets "levels/a.navmesh".
    bool save(const std::string& path) const;
    bool load(const std::string& path);
    static std::string pathForScene(const std::string& scenePath);

    // --- Queries (empty results without a navmesh) ---
    // Corner points of the shortest walkable path, from start to end, both snapped to
    // the navmesh. Empty if either point is off the navmesh, or if the end cannot be
    // reached (unless allowPartial: then the path to the closest reachable point).
    std::vector<vec3> findPath(const vec3& start, const vec3& end, bool allowPartial = false) const;
    bool isReachable(const vec3& start, const vec3& end) const;
    // Closest navmesh point within `extents` (half size of the box searched).
    std::optional<vec3> nearestPoint(const vec3& point, const vec3& extents = vec3(2.0f, 4.0f, 2.0f)) const;
    // A random point reachable from `center` no farther than `radius` from it (straight
    // line). nullopt if center is off the navmesh. Uses its own seeded generator.
    std::optional<vec3> randomPoint(const vec3& center, float radius);
    // A random point anywhere on the navmesh.
    std::optional<vec3> randomPoint();
    void setSeed(u32 seed) { m_rng = seed ? seed : 1u; }
    // Walks the straight segment start -> end along the navmesh surface and stops at
    // the first edge (wall, drop) in the way.
    NavRayHit raycast(const vec3& start, const vec3& end) const;

    // The nearest ground, by walking, that is at least `minHeight` high (world y), within
    // `radius` of `from`; the highest one found when none is. `accept` can turn places down
    // (taken by someone else). Points are middles of navmesh polygons, so not the very first
    // step onto high ground. nullopt if `from` is off the navmesh or every place is refused.
    std::optional<NavHighGround> nearestHighGround(const vec3& from, float minHeight, float radius,
                                                   const std::function<bool(const vec3&)>& accept = {}) const;

    // --- Rising water (needs NavMeshSettings::bandHeight, see the top of this file) ---
    // Closes the bands whose top is at or below `y` and opens the others. Costs nothing
    // while no band changes, so call it every step. Kept across build() and load().
    void setFloodLevel(float y);
    float floodLevel() const { return m_floodLevel; }
    size_t floodedPolygonCount() const;

    // --- Agents (entities with a NavAgent) ---
    // Walk to the navmesh point nearest `target`. False if the entity has no NavAgent
    // or the target is off the navmesh. Can be called before the agent's first step.
    bool setDestination(Entity e, const vec3& target);
    // Stop where it is (decelerating) and forget the destination.
    void stop(Entity e);
    // True when the agent got within stoppingDistance of its destination (or as close
    // as the navmesh allows), and while it has none.
    bool arrived(Entity e) const;
    bool hasDestination(Entity e) const;
    vec3 destination(Entity e) const;
    vec3 velocity(Entity e) const;      // m/s, zero for no agent
    // Remaining corners of the agent's current path (for debugging or UI).
    std::vector<vec3> agentPath(Entity e) const;
    size_t agentCount() const;          // agents in the crowd

    // --- Temporary obstacles (see the top of this file) ---
    // Return an id for removeObstacle. Take effect at the next updateTiles() / step().
    u32 addBoxObstacle(const vec3& center, const vec3& halfExtents, float yawRadians = 0.0f);
    u32 addCylinderObstacle(const vec3& base, float radius, float height);
    bool removeObstacle(u32 id);
    size_t obstacleCount() const { return m_obstacles.size(); }

    // One fixed step: rebuilds changed tiles, adds / removes / updates crowd agents,
    // moves them and writes their Transforms. The Application calls it.
    void step(float dt);

    // --- Debug drawing ---
    // When on, the Application draws the navmesh polygons (blue, borders brighter),
    // obstacles (red) and each agent's path (yellow) with Renderer::drawLines.
    void setDebugDraw(bool on) { m_debugDraw = on; }
    bool debugDraw() const { return m_debugDraw; }
    void debugLines(std::vector<DebugLine>& out) const;
    // The navmesh surface as triangles (three points each, on the detail mesh), for
    // tools that draw it filled.
    void debugTriangles(std::vector<vec3>& out) const;
    void drawDebug(Renderer& renderer) const;

    World& world() { return *m_world; }

    struct Impl; // Detour state, private to the engine

private:
    struct Obstacle {
        u32 id = 0;
        bool cylinder = false;
        vec3 center{0.0f}; // box centre, or cylinder base
        vec3 halfExtents{0.0f};
        float yaw = 0.0f;
        float radius = 0.0f;
        float height = 0.0f;
        AABB bounds() const;
    };
    struct PendingBuild;
    struct TriangleGrid;
    void markDirty(const AABB& area);
    void trackStatics();
    std::unordered_map<Entity, AABB> staticBodies(u32 layerMask) const;
    void gatherGeometry(const NavMeshSettings& s, const AABB* area, std::vector<float>& verts) const;
    bool buildTile(Impl& im, const NavMeshSettings& s, int tx, int tz, const TriangleGrid& triangles);
    void finishBuild();
    void syncAgents();
    void applyFlood(Impl& im, const NavMeshSettings& s) const;
    void recreateCrowd();

    World* m_world;
    PhysicsWorld* m_physics;
    MeshLibrary* m_meshes = nullptr;
    std::unique_ptr<Impl> m_impl;
    std::unique_ptr<PendingBuild> m_pending;
    NavMeshSettings m_settings;
    std::vector<Obstacle> m_obstacles;
    u32 m_nextObstacle = 1;
    u32 m_rng = 0x9e3779b9u;
    float m_lastBuildMs = 0.0f;
    int m_tileBudget = 0;
    float m_floodLevel = -1.0e30f;
    bool m_lastBuildOk = false;
    bool m_debugDraw = false;
};

} // namespace sd
