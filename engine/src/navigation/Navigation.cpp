#include "navigation/Navigation.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/MeshLibrary.h"
#include "render/Renderer.h"
#include "terrain/Terrain.h"
#include <DetourAlloc.h>
#include <DetourCommon.h>
#include <DetourCrowd.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <DetourNode.h>
#include <Recast.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <set>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace sd {

namespace {

constexpr unsigned short kWalkFlag = 1;
constexpr int kMaxPathPolys = 512;
constexpr int kNodes = 4096;       // one search looks at no more polygons than this
constexpr int kFarPathPolys = 4096, kFarNodes = 32768; // and the ways right across a landscape
constexpr u32 kFileMagic = 0x4d4e4453; // "SDNM"
constexpr u32 kFileVersion = 3; // 2: NavMeshSettings::includeAllMeshes (in what was padding), 3: bandHeight at its end
constexpr int kMaxBands = 62;   // Recast areas 1..62 (0 is no ground, 63 its plain walkable)

// Recast reports problems through a context; only warnings and errors are logged.
class NavContext final : public rcContext {
public:
    NavContext() : rcContext(true) {}

protected:
    void doLog(const rcLogCategory category, const char* msg, const int) override {
        if (category == RC_LOG_ERROR) SD_ERROR("Navigation: {}", msg);
        else if (category == RC_LOG_WARNING) SD_WARN("Navigation: {}", msg);
    }
};

struct HeightfieldDeleter {
    void operator()(rcHeightfield* p) const { rcFreeHeightField(p); }
};
struct CompactDeleter {
    void operator()(rcCompactHeightfield* p) const { rcFreeCompactHeightfield(p); }
};
struct ContourDeleter {
    void operator()(rcContourSet* p) const { rcFreeContourSet(p); }
};
struct PolyMeshDeleter {
    void operator()(rcPolyMesh* p) const { rcFreePolyMesh(p); }
};
struct DetailDeleter {
    void operator()(rcPolyMeshDetail* p) const { rcFreePolyMeshDetail(p); }
};

// Detour's random queries take a plain function pointer: the state lives here for
// the duration of one call.
thread_local u32 t_rng = 1;
float navRandom() {
    t_rng ^= t_rng << 13;
    t_rng ^= t_rng >> 17;
    t_rng ^= t_rng << 5;
    return static_cast<float>(t_rng >> 8) / static_cast<float>(1u << 24);
}

float horizontalDistance(const vec3& a, const vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

bool overlapsXZ(const AABB& a, const AABB& b) {
    return a.min.x <= b.max.x && a.max.x >= b.min.x && a.min.z <= b.max.z && a.max.z >= b.min.z;
}

// How far beyond its edges a tile looks at the geometry.
int tileBorderCells(const NavMeshSettings& s) { return static_cast<int>(std::ceil(s.agentRadius / s.cellSize)) + 3; }
float tileBorder(const NavMeshSettings& s) { return static_cast<float>(tileBorderCells(s)) * s.cellSize; }

AABB unite(const AABB& a, const AABB& b) { return {glm::min(a.min, b.min), glm::max(a.max, b.max)}; }

dtCrowdAgentParams agentParams(const NavAgent& a) {
    dtCrowdAgentParams p{};
    p.radius = std::max(a.radius, 0.05f);
    p.height = std::max(a.height, 0.1f);
    p.maxAcceleration = std::max(a.acceleration, 0.01f);
    p.maxSpeed = std::max(a.maxSpeed, 0.0f);
    p.collisionQueryRange = p.radius * 12.0f;
    p.pathOptimizationRange = p.radius * 30.0f;
    p.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO;
    if (a.avoidance) p.updateFlags |= DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION;
    p.obstacleAvoidanceType = 3;
    p.separationWeight = 2.0f;
    p.queryFilterType = 0;
    return p;
}

} // namespace

struct Navigation::Impl {
    ~Impl() {
        dtFreeCrowd(crowd);
        dtFreeNavMeshQuery(query);
        dtFreeNavMeshQuery(farQuery);
        dtFreeNavMesh(mesh);
    }

    dtNavMesh* mesh = nullptr;
    dtNavMeshQuery* query = nullptr;
    dtNavMeshQuery* farQuery = nullptr; // made when the first way is too long for the other
    dtCrowd* crowd = nullptr;
    dtQueryFilter filter;

    // Tile grid (fixed by the first build or the loaded file).
    vec3 origin{0.0f};
    float tileWorld = 1.0f;
    int tilesX = 0;
    int tilesZ = 0;

    std::set<std::pair<int, int>> dirty;
    std::unordered_map<Entity, AABB> statics; // static bodies as of the last check
    u64 staticsRevision = 0;     // PhysicsWorld::staticsRevision() then; 0 = check again

    struct Agent {
        int idx = -1;            // in the crowd; -1 = not added yet
        NavAgent params;         // last given to the crowd
        bool hasTarget = false;  // walking to `target`
        bool requested = false;  // target handed to the crowd
        vec3 target{0.0f};       // snapped to the navmesh
        vec3 written{0.0f};      // Transform position written by the last step
    };
    std::unordered_map<Entity, Agent> agents;

    // Which level band a height is in, as a Recast / Detour area. Voxels sit up to one
    // cellHeight above the real surface and never below it, but for rounding.
    unsigned char bandArea(const NavMeshSettings& s, float y) const {
        const float band = std::floor((y + 0.25f * s.cellHeight) / s.bandHeight) - firstBand(s);
        return static_cast<unsigned char>(1.0f + std::clamp(band, 0.0f, static_cast<float>(kMaxBands - 1)));
    }
    float firstBand(const NavMeshSettings& s) const { return std::floor(origin.y / s.bandHeight); }
    // Bands with an area up to this one are under the flood level.
    int closedArea(const NavMeshSettings& s, float level) const {
        if (s.bandHeight <= 0.0f) return 0;
        return static_cast<int>(std::clamp(std::floor(level / s.bandHeight + 1.0e-4f) - firstBand(s), 0.0f, static_cast<float>(kMaxBands - 1)));
    }
    int closed = 0; // what the polygons' flags say now

    dtPolyRef nearest(const vec3& p, const vec3& extents, vec3* snapped) const {
        if (!query) return 0;
        dtPolyRef ref = 0;
        float out[3];
        if (dtStatusFailed(query->findNearestPoly(&p.x, &extents.x, &filter, &ref, out)) || !ref) return 0;
        if (snapped) *snapped = vec3(out[0], out[1], out[2]);
        return ref;
    }
};

// Triangles (nine floats each) listed by the tiles they may touch, so that building a tile
// doesn't go through all of the scene's.
struct Navigation::TriangleGrid {
    std::vector<float> verts;
    std::vector<u32> first; // per tile (row-major), where its part of `items` starts; one more at the end
    std::vector<u32> items; // triangle indices, ascending within a tile

    // pad: how far beyond its edges a tile looks.
    void bin(const Impl& im, float pad) {
        const size_t count = verts.size() / 9;
        const auto cell = [&](float v, float origin, int tiles) { // any float is fine, NaN too
            const float c = std::floor((v - origin) / im.tileWorld);
            return c > -1.0f ? static_cast<int>(std::min(c, static_cast<float>(tiles))) : -1;
        };
        const auto forTiles = [&](size_t t, auto&& fn) {
            const float* v = &verts[t * 9];
            const float slack = pad + im.tileWorld * 1e-3f; // buildTile has the exact test
            const int x0 = std::max(0, cell(std::min({v[0], v[3], v[6]}) - slack, im.origin.x, im.tilesX));
            const int x1 = std::min(im.tilesX - 1, cell(std::max({v[0], v[3], v[6]}) + slack, im.origin.x, im.tilesX));
            const int z0 = std::max(0, cell(std::min({v[2], v[5], v[8]}) - slack, im.origin.z, im.tilesZ));
            const int z1 = std::min(im.tilesZ - 1, cell(std::max({v[2], v[5], v[8]}) + slack, im.origin.z, im.tilesZ));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) fn(static_cast<size_t>(z) * static_cast<size_t>(im.tilesX) + static_cast<size_t>(x));
        };
        first.assign(static_cast<size_t>(im.tilesX) * static_cast<size_t>(im.tilesZ) + 1, 0);
        for (size_t t = 0; t < count; ++t) forTiles(t, [&](size_t tile) { ++first[tile + 1]; });
        for (size_t i = 1; i < first.size(); ++i) first[i] += first[i - 1];
        items.resize(first.back());
        std::vector<u32> at(first.begin(), first.end() - 1);
        for (size_t t = 0; t < count; ++t) forTiles(t, [&](size_t tile) { items[at[tile]++] = static_cast<u32>(t); });
    }
};

struct Navigation::PendingBuild {
    std::unique_ptr<Impl> impl; // the new navmesh, tiles added as they are built
    NavMeshSettings settings;
    TriangleGrid triangles;     // the scene's, gathered by beginBuild
    std::vector<AABB> changed;  // since then: these areas are rebuilt after the build
    int next = 0;               // next tile (row-major)
    float workMs = 0.0f;
};

AABB Navigation::Obstacle::bounds() const {
    if (cylinder) return {center - vec3(radius, 0.0f, radius), center + vec3(radius, height, radius)};
    const float c = std::abs(std::cos(yaw)), s = std::abs(std::sin(yaw));
    const vec3 h{halfExtents.x * c + halfExtents.z * s, halfExtents.y, halfExtents.x * s + halfExtents.z * c};
    return {center - h, center + h};
}

Navigation::Navigation(World& world, PhysicsWorld& physics) : m_world(&world), m_physics(&physics) {}
Navigation::~Navigation() = default;

bool Navigation::hasNavMesh() const { return m_impl && m_impl->mesh; }

void Navigation::clear() {
    m_pending.reset();
    m_impl.reset();
}

std::string Navigation::pathForScene(const std::string& scenePath) {
    std::string base = scenePath;
    for (const char* ext : {".json", ".scene"}) {
        const size_t n = std::strlen(ext);
        if (base.size() > n && base.compare(base.size() - n, n, ext) == 0) base.resize(base.size() - n);
    }
    return base + ".navmesh";
}

// --- Geometry --------------------------------------------------------------------

void Navigation::gatherGeometry(const NavMeshSettings& s, const AABB* area, std::vector<float>& verts) const {
    std::vector<vec3> tris;
    for (auto [e, rb, shape] : m_world->view<const RigidBody, const CollisionShape>().each()) {
        (void)shape;
        if (rb.type != RigidBody::Type::Static || rb.isSensor || !(rb.layer & s.layerMask)) continue;
        if (m_world->pendingDestroy(e)) continue;
        if (area && !geom::overlaps(m_physics->bodyBounds(e), *area)) continue;
        m_physics->bodyTriangles(e, tris, area);
    }
    if (s.includeMeshSources || s.includeAllMeshes) {
        MeshLibrary builtIns; // CPU copies of "cube", "sphere", "plane" without a GPU
        for (auto [e, mr] : m_world->view<const MeshRenderer>().each()) {
            const NavMeshSource* tagged = m_world->tryGet<NavMeshSource>(e);
            if (tagged ? !s.includeMeshSources : !s.includeAllMeshes) continue;
            if (!tagged) {
                // Untagged meshes: level art only (no agents, nothing that moves, nothing hidden).
                if (!mr.visible || !mr.mesh || m_world->pendingDestroy(e) || m_world->has<NavAgent>(e)) continue;
                if (const RigidBody* rb = m_world->tryGet<RigidBody>(e); rb && (rb->type != RigidBody::Type::Static || rb->isSensor)) continue;
                if (m_world->has<RigidBody>(e) && m_world->has<CollisionShape>(e)) continue; // its body is in already
            }
            std::string name = tagged ? tagged->mesh : std::string();
            if (name.empty() && m_meshes && mr.mesh) name = m_meshes->nameOf(mr.mesh.get());
            const MeshData* data = m_meshes ? m_meshes->data(name) : nullptr;
            if (!data) data = builtIns.data(name);
            if (!data) {
                if (tagged) SD_WARN("Navigation: no CPU mesh data for NavMeshSource '{}'", name);
                continue;
            }
            const mat4 m = m_world->worldMatrix(e);
            const size_t first = tris.size();
            for (u32 index : data->indices) tris.push_back(vec3(m * vec4(data->vertices[index].position, 1.0f)));
            if (area) {
                AABB b{vec3(1e30f), vec3(-1e30f)};
                for (size_t i = first; i < tris.size(); ++i) b = {glm::min(b.min, tris[i]), glm::max(b.max, tris[i])};
                if (!geom::overlaps(b, *area)) tris.resize(first);
            }
        }
    }
    verts.reserve(verts.size() + tris.size() * 3);
    for (const vec3& p : tris) {
        verts.push_back(p.x);
        verts.push_back(p.y);
        verts.push_back(p.z);
    }
}

bool Navigation::buildTile(Impl& im, const NavMeshSettings& s, int tx, int tz, const TriangleGrid& triangles) {
    // Whatever was there goes; an empty result leaves a hole.
    if (const dtTileRef old = im.mesh->getTileRefAt(tx, tz, 0)) im.mesh->removeTile(old, nullptr, nullptr);

    rcConfig cfg{};
    cfg.cs = s.cellSize;
    cfg.ch = s.cellHeight;
    cfg.walkableSlopeAngle = s.maxSlopeDegrees;
    cfg.walkableHeight = static_cast<int>(std::ceil(s.agentHeight / cfg.ch));
    cfg.walkableClimb = static_cast<int>(std::floor(s.maxClimb / cfg.ch));
    cfg.walkableRadius = static_cast<int>(std::ceil(s.agentRadius / cfg.cs));
    cfg.maxEdgeLen = static_cast<int>(12.0f / cfg.cs);
    cfg.maxSimplificationError = s.edgeMaxError;
    cfg.minRegionArea = static_cast<int>(s.minRegionSize * s.minRegionSize);
    cfg.mergeRegionArea = 20 * 20;
    cfg.maxVertsPerPoly = 6;
    cfg.tileSize = s.tileSize;
    cfg.borderSize = tileBorderCells(s);
    cfg.width = cfg.tileSize + cfg.borderSize * 2;
    cfg.height = cfg.tileSize + cfg.borderSize * 2;
    cfg.detailSampleDist = cfg.cs * 6.0f;
    cfg.detailSampleMaxError = cfg.ch;

    const float pad = tileBorder(s);
    AABB tile;
    tile.min = im.origin + vec3(static_cast<float>(tx) * im.tileWorld, 0.0f, static_cast<float>(tz) * im.tileWorld);
    tile.max = tile.min + vec3(im.tileWorld, 0.0f, im.tileWorld);
    tile.min -= vec3(pad, 0.0f, pad);
    tile.max += vec3(pad, 0.0f, pad);

    // Triangles touching the tile (with its border), and their height range.
    std::vector<float> local;
    float ymin = 1e30f, ymax = -1e30f;
    const size_t tileIndex = static_cast<size_t>(tz) * static_cast<size_t>(im.tilesX) + static_cast<size_t>(tx);
    for (u32 k = triangles.first[tileIndex]; k < triangles.first[tileIndex + 1]; ++k) {
        const float* v = &triangles.verts[static_cast<size_t>(triangles.items[k]) * 9];
        const float minX = std::min({v[0], v[3], v[6]}), maxX = std::max({v[0], v[3], v[6]});
        const float minZ = std::min({v[2], v[5], v[8]}), maxZ = std::max({v[2], v[5], v[8]});
        if (maxX < tile.min.x || minX > tile.max.x || maxZ < tile.min.z || minZ > tile.max.z) continue;
        local.insert(local.end(), v, v + 9);
        ymin = std::min({ymin, v[1], v[4], v[7]});
        ymax = std::max({ymax, v[1], v[4], v[7]});
    }
    if (local.empty()) return false;
    tile.min.y = ymin - 1.0f;
    tile.max.y = ymax + s.agentHeight + 1.0f;
    rcVcopy(cfg.bmin, &tile.min.x);
    rcVcopy(cfg.bmax, &tile.max.x);

    const int numVerts = static_cast<int>(local.size() / 3);
    const int numTris = numVerts / 3;
    std::vector<int> indices(static_cast<size_t>(numVerts));
    for (int i = 0; i < numVerts; ++i) indices[static_cast<size_t>(i)] = i;
    std::vector<unsigned char> areas(static_cast<size_t>(numTris), 0);

    NavContext ctx;
    std::unique_ptr<rcHeightfield, HeightfieldDeleter> hf(rcAllocHeightfield());
    if (!hf || !rcCreateHeightfield(&ctx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) return false;
    rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, local.data(), numVerts, indices.data(), numTris, areas.data());
    if (!rcRasterizeTriangles(&ctx, local.data(), numVerts, indices.data(), areas.data(), numTris, *hf, cfg.walkableClimb))
        return false;
    rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *hf);
    rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf);
    rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *hf);

    std::unique_ptr<rcCompactHeightfield, CompactDeleter> chf(rcAllocCompactHeightfield());
    if (!chf || !rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf)) return false;
    hf.reset();
    if (!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf)) return false;

    if (s.bandHeight > 0.0f)
        for (int i = 0; i < chf->spanCount; ++i)
            if (chf->areas[i] == RC_WALKABLE_AREA) chf->areas[i] = im.bandArea(s, chf->bmin[1] + static_cast<float>(chf->spans[i].y) * chf->ch);

    // Obstacles, grown by the agent radius (the area is already eroded).
    for (const Obstacle& o : m_obstacles) {
        if (!overlapsXZ(o.bounds(), tile)) continue;
        if (o.cylinder) {
            const vec3 base = o.center - vec3(0.0f, s.maxClimb, 0.0f);
            rcMarkCylinderArea(&ctx, &base.x, o.radius + s.agentRadius, o.height + s.maxClimb, RC_NULL_AREA, *chf);
        } else {
            const float c = std::cos(o.yaw), sn = std::sin(o.yaw);
            const float hx = o.halfExtents.x + s.agentRadius, hz = o.halfExtents.z + s.agentRadius;
            float poly[12];
            const float corners[4][2] = {{-hx, -hz}, {hx, -hz}, {hx, hz}, {-hx, hz}};
            for (int i = 0; i < 4; ++i) {
                // Yaw around +Y: x' = x cos + z sin, z' = -x sin + z cos.
                poly[i * 3 + 0] = o.center.x + corners[i][0] * c + corners[i][1] * sn;
                poly[i * 3 + 1] = o.center.y;
                poly[i * 3 + 2] = o.center.z - corners[i][0] * sn + corners[i][1] * c;
            }
            rcMarkConvexPolyArea(&ctx, poly, 4, o.center.y - o.halfExtents.y - s.maxClimb, o.center.y + o.halfExtents.y,
                                 RC_NULL_AREA, *chf);
        }
    }

    if (!rcBuildDistanceField(&ctx, *chf)) return false;
    if (!rcBuildRegions(&ctx, *chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea)) return false;
    std::unique_ptr<rcContourSet, ContourDeleter> cset(rcAllocContourSet());
    if (!cset || !rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset)) return false;
    if (cset->nconts == 0) return false;
    std::unique_ptr<rcPolyMesh, PolyMeshDeleter> pmesh(rcAllocPolyMesh());
    if (!pmesh || !rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh)) return false;
    std::unique_ptr<rcPolyMeshDetail, DetailDeleter> dmesh(rcAllocPolyMeshDetail());
    if (!dmesh || !rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dmesh))
        return false;
    if (pmesh->npolys == 0) return false;
    if (pmesh->nverts >= 0xffff) {
        SD_WARN("Navigation: tile ({}, {}) has too many vertices; use a smaller tileSize", tx, tz);
        return false;
    }
    for (int i = 0; i < pmesh->npolys; ++i) {
        if (pmesh->areas[i] == RC_WALKABLE_AREA) pmesh->areas[i] = 0;
        pmesh->flags[i] = pmesh->areas[i] == 0 || (s.bandHeight > 0.0f && pmesh->areas[i] > im.closed) ? kWalkFlag : 0;
    }

    dtNavMeshCreateParams params{};
    params.verts = pmesh->verts;
    params.vertCount = pmesh->nverts;
    params.polys = pmesh->polys;
    params.polyAreas = pmesh->areas;
    params.polyFlags = pmesh->flags;
    params.polyCount = pmesh->npolys;
    params.nvp = pmesh->nvp;
    params.detailMeshes = dmesh->meshes;
    params.detailVerts = dmesh->verts;
    params.detailVertsCount = dmesh->nverts;
    params.detailTris = dmesh->tris;
    params.detailTriCount = dmesh->ntris;
    params.walkableHeight = s.agentHeight;
    params.walkableRadius = s.agentRadius;
    params.walkableClimb = s.maxClimb;
    params.tileX = tx;
    params.tileY = tz;
    params.tileLayer = 0;
    rcVcopy(params.bmin, pmesh->bmin);
    rcVcopy(params.bmax, pmesh->bmax);
    params.cs = cfg.cs;
    params.ch = cfg.ch;
    params.buildBvTree = true;
    unsigned char* data = nullptr;
    int dataSize = 0;
    if (!dtCreateNavMeshData(&params, &data, &dataSize)) return false;
    if (dtStatusFailed(im.mesh->addTile(data, dataSize, DT_TILE_FREE_DATA, 0, nullptr))) {
        dtFree(data);
        return false;
    }
    return true;
}

bool Navigation::build(const NavMeshSettings& settings) {
    SD_PROFILE_SCOPE("Navigation build");
    if (!beginBuild(settings)) return false;
    while (!buildStep(1e30f)) {}
    return m_lastBuildOk;
}

bool Navigation::beginBuild(const NavMeshSettings& settings) {
    const auto t0 = std::chrono::steady_clock::now();
    m_pending.reset();
    NavMeshSettings s = settings;
    s.cellSize = std::max(s.cellSize, 0.01f);
    s.cellHeight = std::max(s.cellHeight, 0.01f);
    s.tileSize = std::clamp(s.tileSize, 8, 256);
    m_physics->sync();
    // What the build starts from; finishBuild() looks for changes since.
    if (m_impl && m_settings.trackStatics) trackStatics();
    else
        for (auto [e, terrain] : m_world->view<Terrain>().each()) terrain.navDirty.clear();
    auto fail = [&] {
        m_impl.reset();
        m_settings = s;
        m_lastBuildOk = false;
        return false;
    };

    std::vector<float> verts;
    gatherGeometry(s, nullptr, verts);
    AABB bounds = s.bounds;
    if (bounds.min == bounds.max) {
        if (verts.empty()) {
            SD_WARN("Navigation: nothing to build a navmesh from (no static bodies or NavMeshSource meshes)");
            return fail();
        }
        bounds = {vec3(1e30f), vec3(-1e30f)};
        for (size_t i = 0; i < verts.size(); i += 3) {
            const vec3 p(verts[i], verts[i + 1], verts[i + 2]);
            bounds = {glm::min(bounds.min, p), glm::max(bounds.max, p)};
        }
    }

    auto impl = std::make_unique<Impl>();
    impl->origin = bounds.min;
    impl->closed = impl->closedArea(s, m_floodLevel);
    impl->tileWorld = static_cast<float>(s.tileSize) * s.cellSize;
    impl->tilesX = std::max(1, static_cast<int>(std::ceil((bounds.max.x - bounds.min.x) / impl->tileWorld)));
    impl->tilesZ = std::max(1, static_cast<int>(std::ceil((bounds.max.z - bounds.min.z) / impl->tileWorld)));
    const unsigned tiles = dtNextPow2(static_cast<unsigned>(impl->tilesX * impl->tilesZ));
    const int tileBits = std::min(static_cast<int>(dtIlog2(tiles)), 14);
    if (impl->tilesX * impl->tilesZ > (1 << tileBits))
        SD_WARN("Navigation: {} tiles is too many; raise NavMeshSettings::tileSize or cellSize", impl->tilesX * impl->tilesZ);
    dtNavMeshParams params{};
    rcVcopy(params.orig, &bounds.min.x);
    params.tileWidth = impl->tileWorld;
    params.tileHeight = impl->tileWorld;
    params.maxTiles = 1 << tileBits;
    params.maxPolys = 1 << (22 - tileBits);
    impl->mesh = dtAllocNavMesh();
    if (!impl->mesh || dtStatusFailed(impl->mesh->init(&params))) {
        SD_ERROR("Navigation: could not create the navmesh");
        return fail();
    }
    m_pending = std::make_unique<PendingBuild>();
    m_pending->impl = std::move(impl);
    m_pending->settings = s;
    m_pending->triangles.verts = std::move(verts);
    m_pending->triangles.bin(*m_pending->impl, tileBorder(s));
    m_pending->impl->statics = staticBodies(s.layerMask);
    m_pending->workMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return true;
}

bool Navigation::buildStep(float budgetMs) {
    if (!m_pending) return true;
    PendingBuild& p = *m_pending;
    const auto t0 = std::chrono::steady_clock::now();
    const int total = p.impl->tilesX * p.impl->tilesZ;
    while (p.next < total) {
        buildTile(*p.impl, p.settings, p.next % p.impl->tilesX, p.next / p.impl->tilesX, p.triangles);
        ++p.next;
        if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() >= budgetMs) break;
    }
    p.workMs += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (p.next < total) return false;
    finishBuild();
    return true;
}

float Navigation::buildProgress() const {
    if (!m_pending) return 1.0f;
    const int total = std::max(1, m_pending->impl->tilesX * m_pending->impl->tilesZ);
    return static_cast<float>(m_pending->next) / static_cast<float>(total);
}

void Navigation::cancelBuild() { m_pending.reset(); }

void Navigation::finishBuild() {
    std::unique_ptr<PendingBuild> p = std::move(m_pending);
    std::unordered_map<Entity, Impl::Agent> agents;
    if (m_impl) agents = std::move(m_impl->agents);
    m_impl = std::move(p->impl);
    m_settings = p->settings;
    m_impl->agents = std::move(agents);
    applyFlood(*m_impl, m_settings); // the water may have moved during a time-sliced build
    if (polygonCount() == 0) {
        SD_WARN("Navigation: the scene has no walkable area for these agent settings");
        m_impl.reset();
        m_lastBuildOk = false;
        return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    recreateCrowd();
    trackStatics(); // whatever changed while the build was spread over frames is still to do
    if (!m_settings.trackStatics) m_impl->dirty.clear();
    for (const AABB& area : p->changed) markDirty(area);
    m_lastBuildMs = p->workMs + std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_lastBuildOk = true;
    SD_INFO("Navigation: built {} tiles, {} polygons in {:.1f} ms", tileCount(), polygonCount(), m_lastBuildMs);
}

void Navigation::recreateCrowd() {
    Impl& im = *m_impl;
    dtFreeNavMeshQuery(im.query);
    dtFreeNavMeshQuery(im.farQuery);
    dtFreeCrowd(im.crowd);
    im.farQuery = nullptr;
    im.query = dtAllocNavMeshQuery();
    im.query->init(im.mesh, kNodes);
    im.filter.setIncludeFlags(kWalkFlag);
    im.filter.setExcludeFlags(0);
    float maxRadius = m_settings.agentRadius * 2.0f;
    for (auto [e, a] : m_world->view<const NavAgent>().each()) {
        (void)e;
        maxRadius = std::max(maxRadius, a.radius);
    }
    im.crowd = dtAllocCrowd();
    im.crowd->init(std::max(m_settings.maxAgents, 1), maxRadius, im.mesh);
    im.crowd->getEditableFilter(0)->setIncludeFlags(kWalkFlag);
    // Avoidance quality: the Detour sample's "high" preset.
    dtObstacleAvoidanceParams avoid = *im.crowd->getObstacleAvoidanceParams(0);
    avoid.adaptiveDivs = 7;
    avoid.adaptiveRings = 3;
    avoid.adaptiveDepth = 3;
    im.crowd->setObstacleAvoidanceParams(3, &avoid);
    for (auto& [e, a] : im.agents) {
        a.idx = -1;
        a.requested = false;
    }
}

// --- Rising water ----------------------------------------------------------------

void Navigation::setFloodLevel(float y) {
    m_floodLevel = y;
    if (hasNavMesh()) applyFlood(*m_impl, m_settings);
}

void Navigation::applyFlood(Impl& im, const NavMeshSettings& s) const {
    const int closed = im.closedArea(s, m_floodLevel);
    if (closed == im.closed) return;
    im.closed = closed;
    if (s.bandHeight <= 0.0f) return;
    for (int i = 0; i < im.mesh->getMaxTiles(); ++i) {
        const dtMeshTile* tile = std::as_const(*im.mesh).getTile(i);
        if (!tile || !tile->header) continue;
        const dtPolyRef base = im.mesh->getPolyRefBase(tile);
        for (int p = 0; p < tile->header->polyCount; ++p)
            im.mesh->setPolyFlags(base | static_cast<dtPolyRef>(p), tile->polys[p].getArea() > closed ? kWalkFlag : 0);
    }
}

size_t Navigation::floodedPolygonCount() const {
    if (!hasNavMesh() || m_impl->closed == 0) return 0;
    const dtNavMesh* mesh = m_impl->mesh;
    size_t n = 0;
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* tile = mesh->getTile(i);
        if (!tile || !tile->header) continue;
        for (int p = 0; p < tile->header->polyCount; ++p) n += tile->polys[p].flags & kWalkFlag ? 0 : 1;
    }
    return n;
}

size_t Navigation::tileCount() const {
    if (!hasNavMesh()) return 0;
    const dtNavMesh* mesh = m_impl->mesh;
    size_t n = 0;
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* t = mesh->getTile(i);
        if (t && t->header && t->header->polyCount > 0) ++n;
    }
    return n;
}

size_t Navigation::polygonCount() const {
    if (!hasNavMesh()) return 0;
    const dtNavMesh* mesh = m_impl->mesh;
    size_t n = 0;
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* t = mesh->getTile(i);
        if (t && t->header) n += static_cast<size_t>(t->header->polyCount);
    }
    return n;
}

// --- Incremental changes ---------------------------------------------------------

void Navigation::markDirty(const AABB& area) {
    if (m_pending) m_pending->changed.push_back(area);
    if (!hasNavMesh()) return;
    Impl& im = *m_impl;
    const float pad = m_settings.agentRadius + m_settings.cellSize;
    const int x0 = static_cast<int>(std::floor((area.min.x - pad - im.origin.x) / im.tileWorld));
    const int x1 = static_cast<int>(std::floor((area.max.x + pad - im.origin.x) / im.tileWorld));
    const int z0 = static_cast<int>(std::floor((area.min.z - pad - im.origin.z) / im.tileWorld));
    const int z1 = static_cast<int>(std::floor((area.max.z + pad - im.origin.z) / im.tileWorld));
    for (int z = std::max(z0, 0); z <= std::min(z1, im.tilesZ - 1); ++z)
        for (int x = std::max(x0, 0); x <= std::min(x1, im.tilesX - 1); ++x) im.dirty.insert({x, z});
}

void Navigation::rebuildArea(const AABB& area) {
    markDirty(area);
    updateTiles();
}

int Navigation::updateTiles(int maxTiles) {
    if (!hasNavMesh() || m_impl->dirty.empty()) return 0;
    SD_PROFILE_SCOPE("Navigation tiles");
    Impl& im = *m_impl;
    m_physics->sync();
    // The tiles to rebuild now: all, or the first maxTiles (the rest stay dirty).
    std::vector<std::pair<int, int>> batch;
    for (const auto& tile : im.dirty) {
        if (maxTiles > 0 && static_cast<int>(batch.size()) >= maxTiles) break;
        batch.push_back(tile);
    }
    AABB area{vec3(1e30f), vec3(-1e30f)};
    for (const auto& [x, z] : batch) {
        const vec3 lo = im.origin + vec3(static_cast<float>(x) * im.tileWorld, 0.0f, static_cast<float>(z) * im.tileWorld);
        area = unite(area, {lo, lo + vec3(im.tileWorld, 0.0f, im.tileWorld)});
    }
    const float pad = m_settings.cellSize * static_cast<float>(std::ceil(m_settings.agentRadius / m_settings.cellSize) + 4.0f);
    area.min -= vec3(pad, 1e6f, pad);
    area.max += vec3(pad, 1e6f, pad);
    TriangleGrid triangles;
    gatherGeometry(m_settings, &area, triangles.verts);
    triangles.bin(im, tileBorder(m_settings));
    int n = 0;
    for (const auto& tile : batch) {
        buildTile(im, m_settings, tile.first, tile.second, triangles);
        im.dirty.erase(tile);
        ++n;
    }
    return n;
}

size_t Navigation::dirtyTileCount() const { return m_impl ? m_impl->dirty.size() : 0; }

std::unordered_map<Entity, AABB> Navigation::staticBodies(u32 layerMask) const {
    std::unordered_map<Entity, AABB> out;
    for (auto [e, rb, shape] : m_world->view<const RigidBody, const CollisionShape>().each()) {
        (void)shape;
        if (rb.type != RigidBody::Type::Static || rb.isSensor || !(rb.layer & layerMask)) continue;
        if (!m_physics->hasBody(e) || m_world->pendingDestroy(e)) continue;
        out.emplace(e, m_physics->bodyBounds(e));
    }
    return out;
}

void Navigation::trackStatics() {
    Impl& im = *m_impl;
    // Entities about to be destroyed count as gone already, but their bodies aren't yet.
    const u64 revision = m_world->pendingDestroyCount() == 0 ? m_physics->staticsRevision() : 0;
    if (revision == 0 || revision != im.staticsRevision) {
        std::unordered_map<Entity, AABB> now = staticBodies(m_settings.layerMask);
        for (const auto& [e, b] : now) {
            auto it = im.statics.find(e);
            if (it == im.statics.end()) {
                markDirty(b);
            } else if (it->second.min != b.min || it->second.max != b.max) {
                markDirty(it->second);
                markDirty(b);
            }
        }
        for (const auto& [e, b] : im.statics)
            if (!now.count(e)) markDirty(b);
        im.statics = std::move(now);
        im.staticsRevision = revision;
    }
    // A sculpted terrain keeps its bounds: it reports the areas whose heights changed.
    for (auto [e, terrain] : m_world->view<Terrain>().each()) {
        (void)e;
        for (const AABB& area : terrain.navDirty) markDirty(area);
        terrain.navDirty.clear();
    }
}

u32 Navigation::addBoxObstacle(const vec3& center, const vec3& halfExtents, float yawRadians) {
    Obstacle o;
    o.id = m_nextObstacle++;
    o.center = center;
    o.halfExtents = glm::abs(halfExtents);
    o.yaw = yawRadians;
    m_obstacles.push_back(o);
    markDirty(o.bounds());
    return o.id;
}

u32 Navigation::addCylinderObstacle(const vec3& base, float radius, float height) {
    Obstacle o;
    o.id = m_nextObstacle++;
    o.cylinder = true;
    o.center = base;
    o.radius = std::abs(radius);
    o.height = std::abs(height);
    m_obstacles.push_back(o);
    markDirty(o.bounds());
    return o.id;
}

bool Navigation::removeObstacle(u32 id) {
    auto it = std::find_if(m_obstacles.begin(), m_obstacles.end(), [id](const Obstacle& o) { return o.id == id; });
    if (it == m_obstacles.end()) return false;
    markDirty(it->bounds());
    m_obstacles.erase(it);
    return true;
}

// --- Save / load -----------------------------------------------------------------

bool Navigation::save(const std::string& path) const {
    if (!hasNavMesh()) return false;
    static_assert(std::is_trivially_copyable_v<NavMeshSettings>);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        SD_WARN("Navigation: cannot write '{}'", path);
        return false;
    }
    const Impl& im = *m_impl;
    const dtNavMesh* mesh = im.mesh;
    bool ok = true;
    auto put = [&](const void* p, size_t n) { ok = ok && std::fwrite(p, 1, n, f) == n; };
    put(&kFileMagic, sizeof kFileMagic);
    put(&kFileVersion, sizeof kFileVersion);
    put(&m_settings, sizeof m_settings);
    put(&im.origin, sizeof im.origin);
    put(&im.tileWorld, sizeof im.tileWorld);
    put(&im.tilesX, sizeof im.tilesX);
    put(&im.tilesZ, sizeof im.tilesZ);
    put(mesh->getParams(), sizeof(dtNavMeshParams));
    int count = 0;
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* t = mesh->getTile(i);
        if (t && t->header && t->dataSize > 0) ++count;
    }
    put(&count, sizeof count);
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* t = mesh->getTile(i);
        if (!t || !t->header || t->dataSize <= 0) continue;
        const dtTileRef ref = mesh->getTileRef(t);
        put(&ref, sizeof ref);
        put(&t->dataSize, sizeof t->dataSize);
        put(t->data, static_cast<size_t>(t->dataSize));
    }
    std::fclose(f);
    if (!ok) SD_WARN("Navigation: failed writing '{}'", path);
    return ok;
}

bool Navigation::load(const std::string& path) {
    m_pending.reset();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    bool ok = true;
    auto get = [&](void* p, size_t n) { ok = ok && std::fread(p, 1, n, f) == n; };
    u32 magic = 0, version = 0;
    get(&magic, sizeof magic);
    get(&version, sizeof version);
    if (!ok || magic != kFileMagic || version < 1 || version > kFileVersion) {
        std::fclose(f);
        SD_WARN("Navigation: '{}' is not a navmesh file of this version", path);
        return false;
    }
    NavMeshSettings settings;
    auto impl = std::make_unique<Impl>();
    dtNavMeshParams params{};
    int count = 0;
    get(&settings, version < 3 ? offsetof(NavMeshSettings, bandHeight) : sizeof settings);
    if (version < 2) settings.includeAllMeshes = false;
    get(&impl->origin, sizeof impl->origin);
    get(&impl->tileWorld, sizeof impl->tileWorld);
    get(&impl->tilesX, sizeof impl->tilesX);
    get(&impl->tilesZ, sizeof impl->tilesZ);
    get(&params, sizeof params);
    get(&count, sizeof count);
    impl->mesh = dtAllocNavMesh();
    // A damaged file must not leave a grid that rebuilding tiles would divide by or index with.
    ok = ok && std::isfinite(impl->tileWorld) && impl->tileWorld > 0.0f && settings.cellSize > 0.0f && settings.cellHeight > 0.0f &&
         impl->tilesX > 0 && impl->tilesZ > 0 && static_cast<i64>(impl->tilesX) * impl->tilesZ <= (1 << 22);
    ok = ok && impl->mesh && dtStatusSucceed(impl->mesh->init(&params));
    for (int i = 0; ok && i < count; ++i) {
        dtTileRef ref = 0;
        int size = 0;
        get(&ref, sizeof ref);
        get(&size, sizeof size);
        if (!ok || size <= 0 || size > (64 << 20)) {
            ok = false;
            break;
        }
        auto* data = static_cast<unsigned char*>(dtAlloc(static_cast<size_t>(size), DT_ALLOC_PERM));
        get(data, static_cast<size_t>(size));
        if (!ok || dtStatusFailed(impl->mesh->addTile(data, size, DT_TILE_FREE_DATA, ref, nullptr))) {
            dtFree(data);
            ok = false;
        }
    }
    std::fclose(f);
    if (!ok) {
        SD_WARN("Navigation: could not read '{}'", path);
        return false;
    }
    impl->closed = -1; // the file has the flags of when it was saved
    if (m_impl) impl->agents = std::move(m_impl->agents);
    m_impl = std::move(impl);
    m_settings = settings;
    applyFlood(*m_impl, m_settings);
    recreateCrowd();
    m_physics->sync();
    trackStatics();
    m_impl->dirty.clear();
    for (const Obstacle& o : m_obstacles) markDirty(o.bounds());
    return true;
}

// --- Queries ---------------------------------------------------------------------

std::vector<vec3> Navigation::findPath(const vec3& start, const vec3& end, bool allowPartial) const {
    std::vector<vec3> out;
    if (!hasNavMesh()) return out;
    Impl& im = *m_impl;
    const vec3 extents(2.0f, 4.0f, 2.0f);
    vec3 sp, ep;
    const dtPolyRef startRef = im.nearest(start, extents, &sp);
    const dtPolyRef endRef = im.nearest(end, extents, &ep);
    if (!startRef || !endRef) return out;
    std::vector<dtPolyRef> polys(kMaxPathPolys);
    int n = 0;
    const dtStatus st = im.query->findPath(startRef, endRef, &sp.x, &ep.x, &im.filter, polys.data(), &n, kMaxPathPolys);
    // Given up, not looked at everywhere: "no way" would be wrong. Who takes a part of the way finds the rest later.
    if (!allowPartial && (dtStatusDetail(st, DT_OUT_OF_NODES) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL))) {
        if (!im.farQuery) {
            im.farQuery = dtAllocNavMeshQuery();
            im.farQuery->init(im.mesh, kFarNodes);
        }
        polys.resize(kFarPathPolys);
        im.farQuery->findPath(startRef, endRef, &sp.x, &ep.x, &im.filter, polys.data(), &n, kFarPathPolys);
    }
    if (n <= 0) return out;
    if (polys[static_cast<size_t>(n - 1)] != endRef) {
        if (!allowPartial) return out;
        float closest[3];
        im.query->closestPointOnPoly(polys[static_cast<size_t>(n - 1)], &ep.x, closest, nullptr);
        ep = vec3(closest[0], closest[1], closest[2]);
    }
    std::vector<float> straight(polys.size() * 3);
    int count = 0;
    im.query->findStraightPath(&sp.x, &ep.x, polys.data(), n, straight.data(), nullptr, nullptr, &count, static_cast<int>(polys.size()));
    out.reserve(static_cast<size_t>(count));
    for (size_t i = 0; i < static_cast<size_t>(count); ++i) out.emplace_back(straight[i * 3], straight[i * 3 + 1], straight[i * 3 + 2]);
    return out;
}

bool Navigation::isReachable(const vec3& start, const vec3& end) const { return !findPath(start, end).empty(); }

std::optional<vec3> Navigation::nearestPoint(const vec3& point, const vec3& extents) const {
    if (!hasNavMesh()) return std::nullopt;
    vec3 p;
    if (!m_impl->nearest(point, extents, &p)) return std::nullopt;
    return p;
}

std::optional<vec3> Navigation::randomPoint(const vec3& center, float radius) {
    if (!hasNavMesh()) return std::nullopt;
    Impl& im = *m_impl;
    vec3 c;
    const dtPolyRef startRef = im.nearest(center, vec3(2.0f, 4.0f, 2.0f), &c);
    if (!startRef) return std::nullopt;
    t_rng = m_rng;
    std::optional<vec3> result;
    // Detour picks a polygon the circle touches, so the point may lie a little outside
    // it: retry a few times, then settle for the centre.
    for (int attempt = 0; attempt < 16 && !result; ++attempt) {
        dtPolyRef ref = 0;
        float pt[3];
        if (dtStatusFailed(im.query->findRandomPointAroundCircle(startRef, &c.x, radius, &im.filter, navRandom, &ref, pt)))
            break;
        const vec3 p(pt[0], pt[1], pt[2]);
        if (horizontalDistance(p, center) <= radius) result = p;
    }
    m_rng = t_rng;
    return result ? result : std::optional<vec3>(c);
}

std::optional<vec3> Navigation::randomPoint() {
    if (!hasNavMesh()) return std::nullopt;
    t_rng = m_rng;
    dtPolyRef ref = 0;
    float pt[3];
    const dtStatus st = m_impl->query->findRandomPoint(&m_impl->filter, navRandom, &ref, pt);
    m_rng = t_rng;
    if (dtStatusFailed(st)) return std::nullopt;
    return vec3(pt[0], pt[1], pt[2]);
}

std::optional<NavHighGround> Navigation::nearestHighGround(const vec3& from, float minHeight, float radius,
                                                          const std::function<bool(const vec3&)>& accept) const {
    if (!hasNavMesh()) return std::nullopt;
    const Impl& im = *m_impl;
    vec3 start;
    const dtPolyRef startRef = im.nearest(from, vec3(2.0f, 4.0f, 2.0f), &start);
    if (!startRef) return std::nullopt;
    // Everything that can be reached, nearest first. On a map too big for the query's node
    // pool the farthest ground is left out.
    std::vector<dtPolyRef> polys(static_cast<size_t>(im.query->getNodePool()->getMaxNodes()));
    std::vector<float> costs(polys.size());
    int n = 0;
    im.query->findPolysAroundCircle(startRef, &start.x, radius, &im.filter, polys.data(), nullptr, costs.data(), &n, static_cast<int>(polys.size()));
    std::optional<NavHighGround> best;
    for (int i = 0; i < n; ++i) {
        const dtMeshTile* tile = nullptr;
        const dtPoly* poly = nullptr;
        im.mesh->getTileAndPolyByRefUnsafe(polys[static_cast<size_t>(i)], &tile, &poly);
        vec3 middle(0.0f);
        for (int v = 0; v < poly->vertCount; ++v) {
            const float* p = &tile->verts[poly->verts[v] * 3];
            middle += vec3(p[0], p[1], p[2]) / static_cast<float>(poly->vertCount);
        }
        im.query->getPolyHeight(polys[static_cast<size_t>(i)], &middle.x, &middle.y);
        const bool enough = middle.y >= minHeight;
        if ((!enough && best && middle.y <= best->point.y) || (accept && !accept(middle))) continue;
        // To its middle: the search measures to the edge it came in by.
        best = NavHighGround{middle, std::max(costs[static_cast<size_t>(i)], horizontalDistance(start, middle)), enough};
        if (enough) break;
    }
    return best;
}

NavRayHit Navigation::raycast(const vec3& start, const vec3& end) const {
    NavRayHit hit;
    if (!hasNavMesh()) return hit;
    const Impl& im = *m_impl;
    vec3 sp;
    const dtPolyRef startRef = im.nearest(start, vec3(2.0f, 4.0f, 2.0f), &sp);
    if (!startRef) return hit;
    float t = 0.0f, normal[3] = {0, 0, 0};
    dtPolyRef polys[kMaxPathPolys];
    int n = 0;
    const vec3 ep(end.x, sp.y, end.z);
    if (dtStatusFailed(im.query->raycast(startRef, &sp.x, &ep.x, &im.filter, &t, normal, polys, &n, kMaxPathPolys)))
        return hit;
    hit.hit = t <= 1.0f;
    hit.t = std::min(t, 1.0f);
    hit.point = sp + (ep - sp) * hit.t;
    hit.normal = vec3(normal[0], normal[1], normal[2]);
    float h = 0.0f;
    if (n > 0 && dtStatusSucceed(im.query->getPolyHeight(polys[n - 1], &hit.point.x, &h))) hit.point.y = h;
    return hit;
}

// --- Agents ----------------------------------------------------------------------

bool Navigation::setDestination(Entity e, const vec3& target) {
    if (!hasNavMesh() || !m_world->valid(e) || !m_world->has<NavAgent>(e)) return false;
    vec3 snapped;
    if (!m_impl->nearest(target, vec3(2.0f, 4.0f, 2.0f), &snapped)) return false;
    Impl::Agent& a = m_impl->agents[e];
    a.hasTarget = true;
    a.requested = false;
    a.target = snapped;
    if (a.idx >= 0) {
        const dtPolyRef ref = m_impl->nearest(snapped, vec3(0.5f, 1.0f, 0.5f), nullptr);
        a.requested = ref && m_impl->crowd->requestMoveTarget(a.idx, ref, &snapped.x);
    }
    return true;
}

void Navigation::stop(Entity e) {
    if (!m_impl) return;
    auto it = m_impl->agents.find(e);
    if (it == m_impl->agents.end()) return;
    it->second.hasTarget = false;
    it->second.requested = false;
    if (it->second.idx >= 0) m_impl->crowd->resetMoveTarget(it->second.idx);
}

bool Navigation::arrived(Entity e) const {
    if (!m_impl) return true;
    auto it = m_impl->agents.find(e);
    return it == m_impl->agents.end() || !it->second.hasTarget;
}

bool Navigation::hasDestination(Entity e) const { return !arrived(e); }

vec3 Navigation::destination(Entity e) const {
    if (!m_impl) return vec3(0.0f);
    auto it = m_impl->agents.find(e);
    return it == m_impl->agents.end() ? vec3(0.0f) : it->second.target;
}

vec3 Navigation::velocity(Entity e) const {
    if (!m_impl || !m_impl->crowd) return vec3(0.0f);
    auto it = m_impl->agents.find(e);
    if (it == m_impl->agents.end() || it->second.idx < 0) return vec3(0.0f);
    const dtCrowdAgent* ag = m_impl->crowd->getAgent(it->second.idx);
    return ag ? vec3(ag->vel[0], ag->vel[1], ag->vel[2]) : vec3(0.0f);
}

std::vector<vec3> Navigation::agentPath(Entity e) const {
    std::vector<vec3> out;
    if (!m_impl || !m_impl->crowd) return out;
    auto it = m_impl->agents.find(e);
    if (it == m_impl->agents.end() || it->second.idx < 0 || !it->second.hasTarget) return out;
    const dtCrowdAgent* ag = m_impl->crowd->getAgent(it->second.idx);
    if (!ag || !ag->active) return out;
    out.emplace_back(ag->npos[0], ag->npos[1], ag->npos[2]);
    for (int i = 0; i < ag->ncorners; ++i)
        out.emplace_back(ag->cornerVerts[i * 3], ag->cornerVerts[i * 3 + 1], ag->cornerVerts[i * 3 + 2]);
    return out;
}

size_t Navigation::agentCount() const {
    if (!m_impl) return 0;
    size_t n = 0;
    for (const auto& [e, a] : m_impl->agents) n += a.idx >= 0 ? 1 : 0;
    return n;
}

void Navigation::syncAgents() {
    Impl& im = *m_impl;
    // Gone: destroyed entities and removed components.
    for (auto it = im.agents.begin(); it != im.agents.end();) {
        const Entity e = it->first;
        if (!m_world->valid(e) || !m_world->has<NavAgent>(e) || !m_world->has<Transform>(e) || m_world->pendingDestroy(e)) {
            if (it->second.idx >= 0) im.crowd->removeAgent(it->second.idx);
            it = im.agents.erase(it);
        } else {
            ++it;
        }
    }
    for (auto [e, agent, t] : m_world->view<const NavAgent, const Transform>().each()) {
        if (m_world->pendingDestroy(e)) continue;
        Impl::Agent& a = im.agents[e];
        // Moved by someone else: teleport (re-add where it is now).
        if (a.idx >= 0 && glm::distance(t.position, a.written) > 0.01f) {
            im.crowd->removeAgent(a.idx);
            a.idx = -1;
            a.requested = false;
        }
        if (a.idx < 0) {
            vec3 p;
            if (!im.nearest(t.position, vec3(agent.radius * 2.0f + 0.5f, agent.height, agent.radius * 2.0f + 0.5f), &p))
                continue; // off the navmesh: try again next step
            const dtCrowdAgentParams params = agentParams(agent);
            a.idx = im.crowd->addAgent(&p.x, &params);
            if (a.idx < 0) {
                SD_WARN("Navigation: crowd is full (NavMeshSettings::maxAgents = {})", m_settings.maxAgents);
                continue;
            }
            a.params = agent;
            a.written = t.position;
        } else if (!(a.params == agent)) {
            const dtCrowdAgentParams params = agentParams(agent);
            im.crowd->updateAgentParameters(a.idx, &params);
            a.params = agent;
        }
        if (a.hasTarget && !a.requested) {
            const dtPolyRef ref = im.nearest(a.target, vec3(0.5f, 1.0f, 0.5f), nullptr);
            a.requested = ref && im.crowd->requestMoveTarget(a.idx, ref, &a.target.x);
            if (!ref) a.hasTarget = false; // the target's polygon went away (an obstacle)
        }
    }
}

void Navigation::step(float dt) {
    if (!hasNavMesh()) return;
    SD_PROFILE_SCOPE("Navigation");
    if (m_settings.trackStatics) trackStatics();
    updateTiles(m_tileBudget);
    Impl& im = *m_impl;
    syncAgents();
    if (im.agents.empty()) return;
    im.crowd->update(dt, nullptr);

    for (auto& [e, a] : im.agents) {
        if (a.idx < 0) continue;
        const dtCrowdAgent* ag = im.crowd->getAgent(a.idx);
        if (!ag || !ag->active) continue;
        // Nothing left to stand on (flooded): it stays where it is and joins again once there is.
        if (ag->state == DT_CROWDAGENT_STATE_INVALID) {
            im.crowd->removeAgent(a.idx);
            a.idx = -1;
            a.requested = false;
            continue;
        }
        const vec3 pos(ag->npos[0], ag->npos[1], ag->npos[2]);
        const vec3 vel(ag->vel[0], ag->vel[1], ag->vel[2]);
        const NavAgent& params = m_world->get<NavAgent>(e);
        Transform& t = m_world->get<Transform>(e);
        t.position = pos;
        a.written = pos;
        const float speed = std::sqrt(vel.x * vel.x + vel.z * vel.z);
        if (params.faceMovement && speed > 0.1f) {
            const quat facing = glm::angleAxis(std::atan2(-vel.x, -vel.z), vec3(0.0f, 1.0f, 0.0f));
            t.rotation = glm::slerp(t.rotation, facing, std::min(1.0f, dt * 12.0f));
        }
        if (a.hasTarget && a.requested && ag->targetState == DT_CROWDAGENT_TARGET_FAILED) {
            a.hasTarget = false; // no path at all: give up (arrived() turns true)
            a.requested = false;
        } else if (a.hasTarget && a.requested && ag->targetState == DT_CROWDAGENT_TARGET_NONE) {
            a.requested = false; // the ground there went away: syncAgents looks for it once more
        } else if (a.hasTarget && a.requested && ag->targetState == DT_CROWDAGENT_TARGET_VALID) {
            const float* end = ag->corridor.getTarget(); // the target, or the closest reachable point
            const vec3 goal(end[0], end[1], end[2]);
            const float reach = std::max(params.stoppingDistance, 0.05f);
            if (horizontalDistance(pos, goal) <= reach && std::abs(pos.y - goal.y) < params.height) {
                a.hasTarget = false;
                a.requested = false;
                im.crowd->resetMoveTarget(a.idx);
            }
        }
    }
}

// --- Debug drawing ---------------------------------------------------------------

void Navigation::debugLines(std::vector<DebugLine>& out) const {
    if (!hasNavMesh()) return;
    const dtNavMesh* mesh = m_impl->mesh;
    const vec4 border(0.15f, 0.65f, 1.0f, 0.95f);
    const vec4 inner(0.25f, 0.55f, 1.0f, 0.35f);
    const vec3 lift(0.0f, 0.05f, 0.0f);
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* tile = mesh->getTile(i);
        if (!tile || !tile->header) continue;
        for (int p = 0; p < tile->header->polyCount; ++p) {
            const dtPoly& poly = tile->polys[p];
            if (poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION || !(poly.flags & kWalkFlag)) continue;
            for (int j = 0; j < poly.vertCount; ++j) {
                const unsigned short nei = poly.neis[j];
                const bool edge = nei == 0;
                if (!edge && !(nei & DT_EXT_LINK) && static_cast<int>(nei) - 1 < p) continue; // shared edge: once
                const float* a = &tile->verts[poly.verts[j] * 3];
                const float* b = &tile->verts[poly.verts[(j + 1) % poly.vertCount] * 3];
                out.push_back({vec3(a[0], a[1], a[2]) + lift, vec3(b[0], b[1], b[2]) + lift, edge ? border : inner});
            }
        }
    }
    const vec4 red(1.0f, 0.3f, 0.25f, 0.9f);
    for (const Obstacle& o : m_obstacles) {
        if (o.cylinder) {
            constexpr int kSeg = 16;
            for (int i = 0; i < kSeg; ++i) {
                const float a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(kSeg);
                const float a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(kSeg);
                const vec3 p0 = o.center + vec3(std::cos(a0), 0.0f, std::sin(a0)) * o.radius;
                const vec3 p1 = o.center + vec3(std::cos(a1), 0.0f, std::sin(a1)) * o.radius;
                const vec3 up(0.0f, o.height, 0.0f);
                out.push_back({p0, p1, red});
                out.push_back({p0 + up, p1 + up, red});
                if (i % 4 == 0) out.push_back({p0, p0 + up, red});
            }
        } else {
            const float c = std::cos(o.yaw), s = std::sin(o.yaw);
            vec3 corner[4];
            const float hx = o.halfExtents.x, hz = o.halfExtents.z;
            const float local[4][2] = {{-hx, -hz}, {hx, -hz}, {hx, hz}, {-hx, hz}};
            for (int i = 0; i < 4; ++i)
                corner[i] = o.center + vec3(local[i][0] * c + local[i][1] * s, -o.halfExtents.y, -local[i][0] * s + local[i][1] * c);
            const vec3 up(0.0f, o.halfExtents.y * 2.0f, 0.0f);
            for (int i = 0; i < 4; ++i) {
                out.push_back({corner[i], corner[(i + 1) % 4], red});
                out.push_back({corner[i] + up, corner[(i + 1) % 4] + up, red});
                out.push_back({corner[i], corner[i] + up, red});
            }
        }
    }
    const vec4 yellow(1.0f, 0.85f, 0.2f, 1.0f);
    for (const auto& [e, a] : m_impl->agents) {
        const std::vector<vec3> path = agentPath(e);
        for (size_t i = 1; i < path.size(); ++i) out.push_back({path[i - 1] + lift * 2.0f, path[i] + lift * 2.0f, yellow});
        if (a.hasTarget) {
            const vec3 t = a.target + lift * 2.0f;
            out.push_back({t - vec3(0.2f, 0, 0), t + vec3(0.2f, 0, 0), yellow});
            out.push_back({t - vec3(0, 0, 0.2f), t + vec3(0, 0, 0.2f), yellow});
            out.push_back({t, t + vec3(0, 0.6f, 0), yellow});
        }
    }
}

void Navigation::debugTriangles(std::vector<vec3>& out) const {
    if (!hasNavMesh()) return;
    const dtNavMesh* mesh = m_impl->mesh;
    for (int i = 0; i < mesh->getMaxTiles(); ++i) {
        const dtMeshTile* tile = mesh->getTile(i);
        if (!tile || !tile->header) continue;
        for (int p = 0; p < tile->header->polyCount; ++p) {
            const dtPoly& poly = tile->polys[p];
            if (poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION || !(poly.flags & kWalkFlag)) continue;
            const dtPolyDetail& pd = tile->detailMeshes[p];
            for (int j = 0; j < pd.triCount; ++j) {
                const unsigned char* t = &tile->detailTris[(pd.triBase + static_cast<unsigned>(j)) * 4];
                for (int k = 0; k < 3; ++k) {
                    const float* v = t[k] < poly.vertCount ? &tile->verts[poly.verts[t[k]] * 3]
                                                           : &tile->detailVerts[(pd.vertBase + t[k] - poly.vertCount) * 3];
                    out.emplace_back(v[0], v[1], v[2]);
                }
            }
        }
    }
}

void Navigation::drawDebug(Renderer& renderer) const {
    std::vector<DebugLine> lines;
    debugLines(lines);
    if (!lines.empty()) renderer.drawLines(lines);
}

} // namespace sd
