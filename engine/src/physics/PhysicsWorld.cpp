#include "physics/JoltInternal.h"
#include "terrain/Terrain.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "assets/Assets.h"
#include "render/Mesh.h"
#include "render/MeshLibrary.h"
#include "render/Model.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/TransformedShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace sd {

using namespace jolt;

namespace {

constexpr JPH::uint kMaxBodies = 20000;
constexpr JPH::uint kMaxBodyPairs = 65536;
constexpr JPH::uint kMaxContactConstraints = 20480;
constexpr JPH::uint kTempAllocatorBytes = 8u * 1024u * 1024u;
constexpr float kMaxRayDistance = 1.0e6f;

void traceToLog(const char* format, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    SD_DEBUG("Jolt: {}", buffer);
}

#ifdef JPH_ENABLE_ASSERTS
bool assertToLog(const char* expression, const char* message, const char* file, JPH::uint line) {
    SD_ERROR("Jolt assert failed: {} {} ({}:{})", expression, message ? message : "", file, line);
    return false; // log and carry on; don't break into the debugger
}
#endif

// Scale magnitudes, kept away from zero so shapes stay valid.
vec3 shapeScale(const vec3& scale) { return glm::max(glm::abs(scale), vec3(1.0e-4f)); }

vec3 signedScale(const vec3& scale) {
    vec3 s = scale;
    for (int i = 0; i < 3; ++i)
        if (std::abs(s[i]) < 1.0e-4f) s[i] = 1.0e-4f;
    return s;
}

// The scale of a part that hangs on a turning one comes out of its world matrix, and its last digit with every turn
// another. Taken for a change, that made every body of every machine anew in every step.
bool sameScale(const vec3& a, const vec3& b) { return glm::all(glm::lessThanEqual(glm::abs(a - b), glm::abs(a) * 1.0e-4f)); }

// Changes that need a new body; everything else is applied in place.
bool needsRebuild(const BodyRecord& rec, const Transform& t, const RigidBody& rb, const CollisionShape& shape) {
    return rec.body.type != rb.type || rec.body.mass != rb.mass || rec.body.lockRotation != rb.lockRotation ||
           !sameScale(rec.scale, t.scale) || !(rec.shape == shape);
}

// Ray and character filter on the kLayer* bits.
class RayFilter final : public JPH::BodyFilter {
public:
    RayFilter(u32 mask, Entity ignore, bool sensors) : m_mask(mask), m_ignore(toUserData(ignore)), m_sensors(sensors) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        if (body.GetUserData() == 0 || body.GetUserData() == m_ignore) return false;
        if (body.IsSensor() && !m_sensors) return false;
        return (body.GetCollisionGroup().GetGroupID() & m_mask) != 0;
    }

private:
    u32 m_mask;
    JPH::uint64 m_ignore;
    bool m_sensors;
};

} // namespace

// --- Components ---------------------------------------------------------------------

CollisionShape CollisionShape::box(const vec3& halfExtents) {
    CollisionShape s;
    s.type = Type::Box;
    s.halfExtents = halfExtents;
    return s;
}

CollisionShape CollisionShape::sphere(float radius) {
    CollisionShape s;
    s.type = Type::Sphere;
    s.radius = radius;
    return s;
}

CollisionShape CollisionShape::capsule(float radius, float halfHeight) {
    CollisionShape s;
    s.type = Type::Capsule;
    s.radius = radius;
    s.halfHeight = halfHeight;
    return s;
}

CollisionShape CollisionShape::convexHull(std::vector<vec3> points) {
    auto geometry = std::make_shared<CollisionGeometry>();
    geometry->points = std::move(points);
    CollisionShape s;
    s.type = Type::ConvexHull;
    s.geometry = std::move(geometry);
    return s;
}

CollisionShape CollisionShape::convexHull(const MeshData& mesh) {
    std::vector<vec3> points;
    points.reserve(mesh.vertices.size());
    for (const Vertex& v : mesh.vertices) points.push_back(v.position);
    return convexHull(std::move(points));
}

CollisionShape CollisionShape::heightField(std::shared_ptr<const CollisionGeometry> geometry) {
    CollisionShape s;
    s.type = Type::HeightField;
    s.geometry = std::move(geometry);
    return s;
}

CollisionShape CollisionShape::mesh(const MeshData& mesh) {
    auto geometry = std::make_shared<CollisionGeometry>();
    geometry->points.reserve(mesh.vertices.size());
    for (const Vertex& v : mesh.vertices) geometry->points.push_back(v.position);
    geometry->indices = mesh.indices;
    CollisionShape s;
    s.type = Type::Mesh;
    s.geometry = std::move(geometry);
    return s;
}

std::shared_ptr<const CollisionGeometry> CollisionShape::loadGeometry(const std::string& source, MeshLibrary* library) {
    // Model files are costly to parse: share the result while anything uses it.
    static std::mutex mutex;
    static std::unordered_map<std::string, std::weak_ptr<const CollisionGeometry>> models;
    auto geometry = std::make_shared<CollisionGeometry>();
    auto take = [&](const MeshData& data) {
        geometry->points.reserve(geometry->points.size() + data.vertices.size());
        for (const Vertex& v : data.vertices) geometry->points.push_back(v.position);
        geometry->indices = data.indices;
    };
    if (source.rfind("mesh:", 0) == 0) {
        const std::string name = source.substr(5);
        MeshLibrary builtIns; // no GPU needed for the CPU copies of the built-ins
        const MeshData* data = library ? library->data(name) : builtIns.data(name);
        if (!data) {
            SD_WARN("Physics: no CPU data for mesh '{}' (MeshLibrary::setData) for a collision shape", name);
            return nullptr;
        }
        take(*data);
    } else if (source.rfind("model:", 0) == 0) {
        const std::string path = source.substr(6);
        std::lock_guard lock(mutex);
        if (auto it = models.find(path); it != models.end())
            if (auto shared = it->second.lock()) return shared;
        auto model = gltf::parseFile(assets::path(path));
        if (!model || model->parts.empty()) {
            SD_WARN("Physics: could not load model '{}' for a collision shape", path);
            return nullptr;
        }
        MeshData merged;
        for (const ModelData::Part& part : model->parts) merged.append(part.mesh, part.transform);
        take(merged);
        geometry->source = source;
        models[path] = geometry;
        return geometry;
    } else {
        SD_WARN("Physics: unknown collision geometry source '{}'", source);
        return nullptr;
    }
    geometry->source = source;
    return geometry;
}

namespace {
CollisionShape geometryShape(std::shared_ptr<const CollisionGeometry> geometry, CollisionShape::Type type) {
    CollisionShape s;
    s.type = type == CollisionShape::Type::Mesh ? CollisionShape::Type::Mesh : CollisionShape::Type::ConvexHull;
    s.geometry = std::move(geometry);
    return s;
}
} // namespace

CollisionShape CollisionShape::fromMesh(MeshLibrary& library, const std::string& name, Type type) {
    return geometryShape(loadGeometry("mesh:" + name, &library), type);
}

CollisionShape CollisionShape::fromModel(const std::string& assetPath, Type type) {
    return geometryShape(loadGeometry("model:" + assetPath, nullptr), type);
}

// --- Jolt runtime -------------------------------------------------------------------

Runtime::Runtime() {
    JPH::RegisterDefaultAllocator();
    JPH::Trace = traceToLog;
#ifdef JPH_ENABLE_ASSERTS
    JPH::AssertFailed = assertToLog;
#endif
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
    // Leave a core for the main thread; more than a few workers doesn't help small scenes.
    const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
    const int workers = static_cast<int>(std::clamp(cores - 1u, 1u, 6u));
    jobs = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, workers);
}

Runtime::~Runtime() {
    jobs.reset();
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

std::shared_ptr<Runtime> Runtime::acquire() {
    static std::mutex mutex;
    static std::weak_ptr<Runtime> shared;
    std::lock_guard lock(mutex);
    std::shared_ptr<Runtime> runtime = shared.lock();
    if (!runtime) {
        runtime = std::make_shared<Runtime>();
        shared = runtime;
    }
    return runtime;
}

// --- Contact events -----------------------------------------------------------------

u64 ContactCollector::key(const JPH::BodyID& a, const JPH::BodyID& b) {
    const u64 lo = std::min(a.GetIndexAndSequenceNumber(), b.GetIndexAndSequenceNumber());
    const u64 hi = std::max(a.GetIndexAndSequenceNumber(), b.GetIndexAndSequenceNumber());
    return (hi << 32) | lo;
}

void ContactCollector::OnContactAdded(const JPH::Body& body1, const JPH::Body& body2, const JPH::ContactManifold& manifold,
                                      JPH::ContactSettings&) {
    Entity a = toEntity(body1.GetUserData());
    Entity b = toEntity(body2.GetUserData());
    if (a == kNullEntity || b == kNullEntity) return;

    ContactEvent event;
    event.type = ContactEvent::Type::Begin;
    const JPH::RVec3 point = manifold.mRelativeContactPointsOn1.empty() ? manifold.mBaseOffset
                                                                         : manifold.GetWorldSpaceContactPointOn1(0);
    const JPH::Vec3 normal = manifold.mWorldSpaceNormal; // from body1 toward body2
    event.point = fromJolt(JPH::Vec3(point));
    event.normal = fromJolt(normal);
    event.speed = std::max(0.0f, (body1.GetPointVelocity(point) - body2.GetPointVelocity(point)).Dot(normal));
    if (static_cast<u32>(a) > static_cast<u32>(b)) {
        std::swap(a, b);
        event.normal = -event.normal;
    }
    event.a = a;
    event.b = b;

    if (recordPoints.load(std::memory_order_relaxed)) recordManifold(manifold);
    std::lock_guard lock(m_mutex);
    Pair& pair = m_pairs[key(body1.GetID(), body2.GetID())];
    if (pair.count++ == 0) {
        pair.a = a;
        pair.b = b;
        m_pending.push_back(event);
    }
}

void ContactCollector::OnContactPersisted(const JPH::Body&, const JPH::Body&, const JPH::ContactManifold& manifold,
                                          JPH::ContactSettings&) {
    if (recordPoints.load(std::memory_order_relaxed)) recordManifold(manifold);
}

void ContactCollector::recordManifold(const JPH::ContactManifold& manifold) {
    std::lock_guard lock(m_mutex);
    for (JPH::uint i = 0; i < manifold.mRelativeContactPointsOn1.size() && m_points.size() < 4096; ++i)
        m_points.push_back(fromJolt(JPH::Vec3(manifold.GetWorldSpaceContactPointOn1(i))));
}

void ContactCollector::drainPoints(std::vector<vec3>& out) {
    std::lock_guard lock(m_mutex);
    out.swap(m_points);
    m_points.clear();
}

JPH::ValidateResult ContactCollector::OnContactValidate(const JPH::Body& body1, const JPH::Body& body2, JPH::RVec3Arg,
                                                        const JPH::CollideShapeResult&) {
    // Only written between steps, so reading without the lock is safe here.
    if (!m_ignored.empty() && m_ignored.count(key(body1.GetID(), body2.GetID())))
        return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
    return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
}

void ContactCollector::ignorePair(const JPH::BodyID& a, const JPH::BodyID& b, bool ignore) {
    const u64 k = key(a, b);
    if (ignore) {
        ++m_ignored[k];
    } else if (auto it = m_ignored.find(k); it != m_ignored.end() && --it->second <= 0) {
        m_ignored.erase(it);
    }
}

void ContactCollector::OnContactRemoved(const JPH::SubShapeIDPair& subShapes) {
    std::lock_guard lock(m_mutex);
    auto it = m_pairs.find(key(subShapes.GetBody1ID(), subShapes.GetBody2ID()));
    if (it == m_pairs.end()) return;
    if (--it->second.count > 0) return;
    ContactEvent event;
    event.type = ContactEvent::Type::End;
    event.a = it->second.a;
    event.b = it->second.b;
    m_pending.push_back(event);
    m_pairs.erase(it);
}

void ContactCollector::drain(std::vector<ContactEvent>& out) {
    {
        std::lock_guard lock(m_mutex);
        out.swap(m_pending);
        m_pending.clear();
    }
    // Worker threads report in any order: sort so identical runs give identical lists.
    std::stable_sort(out.begin(), out.end(), [](const ContactEvent& x, const ContactEvent& y) {
        if (x.a != y.a) return static_cast<u32>(x.a) < static_cast<u32>(y.a);
        if (x.b != y.b) return static_cast<u32>(x.b) < static_cast<u32>(y.b);
        return x.type == ContactEvent::Type::End && y.type == ContactEvent::Type::Begin;
    });
}

bool ContactCollector::touching(Entity a, Entity b) const {
    std::lock_guard lock(m_mutex);
    for (const auto& [k, pair] : m_pairs) {
        (void)k;
        if ((pair.a == a && pair.b == b) || (pair.a == b && pair.b == a)) return true;
    }
    return false;
}

// --- Impl ---------------------------------------------------------------------------

PhysicsWorld::Impl::Impl(const vec3& gravity)
    : runtime(Runtime::acquire()), broadPhaseLayers(2, 2), layerPairs(2), tempAllocator(kTempAllocatorBytes),
      groupFilter(new LayerMaskFilter()) {
    broadPhaseLayers.MapObjectToBroadPhaseLayer(kStaticLayer, JPH::BroadPhaseLayer(0));
    broadPhaseLayers.MapObjectToBroadPhaseLayer(kMovingLayer, JPH::BroadPhaseLayer(1));
    layerPairs.EnableCollision(kStaticLayer, kMovingLayer);
    layerPairs.EnableCollision(kMovingLayer, kMovingLayer);
    layerVsBroadPhase.emplace(broadPhaseLayers, 2u, layerPairs, 2u);
    system.Init(kMaxBodies, 0, kMaxBodyPairs, kMaxContactConstraints, broadPhaseLayers, *layerVsBroadPhase, layerPairs);
    system.SetGravity(toJolt(gravity));
    system.SetContactListener(&contacts);
    system.SetBodyActivationListener(&sleepers);
}

PhysicsWorld::Impl::~Impl() = default;

JPH::RefConst<JPH::Shape> PhysicsWorld::Impl::geometryShape(const std::shared_ptr<const CollisionGeometry>& geometry, bool hull) {
    ShapeCache& cache = hull ? hullCache : meshCache;
    if (auto it = cache.shapes.find(geometry); it != cache.shapes.end()) return it->second;
    if (cache.shapes.size() >= cache.purgeAt) {
        std::erase_if(cache.shapes, [](const auto& entry) { return entry.first.use_count() == 1; });
        cache.purgeAt = std::max<size_t>(64, cache.shapes.size() * 2);
    }

    JPH::RefConst<JPH::Shape> shape;
    if (hull) {
        JPH::Array<JPH::Vec3> points;
        points.reserve(geometry->points.size());
        for (const vec3& p : geometry->points) points.push_back(toJolt(p));
        JPH::ConvexHullShapeSettings settings(points);
        settings.SetEmbedded();
        JPH::ShapeSettings::ShapeResult result = settings.Create();
        if (result.IsValid()) shape = result.Get();
        else SD_ERROR("Physics: convex hull failed ({} points): {}", geometry->points.size(), result.GetError().c_str());
    } else {
        JPH::VertexList vertices;
        vertices.reserve(geometry->points.size());
        for (const vec3& p : geometry->points) vertices.push_back(JPH::Float3(p.x, p.y, p.z));
        JPH::IndexedTriangleList triangles;
        triangles.reserve(geometry->indices.size() / 3);
        const size_t count = geometry->points.size();
        for (size_t i = 0; i + 2 < geometry->indices.size(); i += 3) {
            const u32 i0 = geometry->indices[i], i1 = geometry->indices[i + 1], i2 = geometry->indices[i + 2];
            if (i0 < count && i1 < count && i2 < count) triangles.push_back(JPH::IndexedTriangle(i0, i1, i2, 0));
        }
        if (!triangles.empty()) {
            JPH::MeshShapeSettings settings(std::move(vertices), std::move(triangles));
            settings.SetEmbedded();
            JPH::ShapeSettings::ShapeResult result = settings.Create();
            if (result.IsValid()) shape = result.Get();
            else SD_ERROR("Physics: triangle mesh failed: {}", result.GetError().c_str());
        } else {
            SD_ERROR("Physics: triangle mesh shape has no triangles");
        }
    }
    cache.shapes.emplace(geometry, shape);
    return shape;
}

JPH::RefConst<JPH::Shape> PhysicsWorld::Impl::makeShape(const CollisionShape& desc, const vec3& scale, bool dynamic) {
    const vec3 s = shapeScale(scale);
    JPH::RefConst<JPH::Shape> shape;
    switch (desc.type) {
    case CollisionShape::Type::Box: {
        const vec3 half = glm::max(glm::abs(desc.halfExtents) * s, vec3(1.0e-3f));
        const float rounding = std::min(JPH::cDefaultConvexRadius, 0.25f * std::min(half.x, std::min(half.y, half.z)));
        shape = new JPH::BoxShape(toJolt(half), rounding);
        break;
    }
    case CollisionShape::Type::Sphere:
        shape = new JPH::SphereShape(std::max(std::abs(desc.radius) * std::max(s.x, std::max(s.y, s.z)), 1.0e-3f));
        break;
    case CollisionShape::Type::Capsule: {
        const float radius = std::max(std::abs(desc.radius) * std::max(s.x, s.z), 1.0e-3f);
        const float halfHeight = std::abs(desc.halfHeight) * s.y;
        if (halfHeight > 1.0e-3f) shape = new JPH::CapsuleShape(halfHeight, radius);
        else shape = new JPH::SphereShape(radius);
        break;
    }
    case CollisionShape::Type::ConvexHull:
    case CollisionShape::Type::Mesh: {
        bool hull = desc.type == CollisionShape::Type::ConvexHull;
        if (!hull && dynamic) {
            SD_WARN("Physics: a Dynamic body cannot use a triangle mesh; using its convex hull");
            hull = true;
        }
        if (desc.geometry && !desc.geometry->points.empty()) shape = geometryShape(desc.geometry, hull);
        if (shape && signedScale(scale) != vec3(1.0f)) shape = new JPH::ScaledShape(shape, toJolt(signedScale(scale)));
        break;
    }
    case CollisionShape::Type::HeightField: {
        // Not cached: a terrain replaces its geometry whenever it is sculpted.
        const CollisionGeometry* g = desc.geometry.get();
        const int n = g ? g->heightSamples : 0;
        if (n < 4 || g->heights.size() < static_cast<size_t>(n) * static_cast<size_t>(n)) break;
        if (dynamic) SD_WARN("Physics: a height field must be Static");
        JPH::HeightFieldShapeSettings settings(g->heights.data(), JPH::Vec3::sZero(), JPH::Vec3(g->heightCell.x, 1.0f, g->heightCell.y),
                                               static_cast<JPH::uint32>(n));
        settings.mBlockSize = 4;
        settings.mBitsPerSample = 8;
        settings.SetEmbedded();
        JPH::ShapeSettings::ShapeResult result = settings.Create();
        if (!result.IsValid()) {
            SD_ERROR("Physics: height field failed: {}", result.GetError().c_str());
            break;
        }
        shape = result.Get();
        if (!g->capsules.empty()) {
            JPH::StaticCompoundShapeSettings compound;
            compound.SetEmbedded();
            compound.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), shape);
            for (const CollisionGeometry::Capsule& c : g->capsules) {
                const float radius = std::max(c.radius, 0.02f);
                const float halfHeight = std::max(c.height * 0.5f - radius, 0.01f);
                compound.AddShape(toJolt(c.base + vec3(0.0f, halfHeight + radius, 0.0f)), JPH::Quat::sIdentity(),
                                  new JPH::CapsuleShape(halfHeight, radius));
            }
            JPH::ShapeSettings::ShapeResult both = compound.Create();
            if (both.IsValid()) shape = both.Get();
            else SD_ERROR("Physics: terrain colliders failed: {}", both.GetError().c_str());
        }
        return shape; // no offset, no scale
    }
    }
    if (!shape) shape = new JPH::BoxShape(toJolt(vec3(0.5f) * s), 0.0f); // failed hull/mesh: stay usable
    const vec3 offset = desc.offset * scale;
    if (offset != vec3(0.0f)) shape = new JPH::RotatedTranslatedShape(toJolt(offset), JPH::Quat::sIdentity(), shape);
    return shape;
}

bool PhysicsWorld::Impl::createBody(Entity e, const Transform& t, const RigidBody& rb, const CollisionShape& shapeDesc) {
    const bool isStatic = rb.type == RigidBody::Type::Static;
    const bool isDynamic = rb.type == RigidBody::Type::Dynamic;
    JPH::RefConst<JPH::Shape> shape = makeShape(shapeDesc, t.scale, isDynamic);

    const JPH::EMotionType motion = isStatic ? JPH::EMotionType::Static
                                             : isDynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Kinematic;
    JPH::BodyCreationSettings settings(shape, toJolt(t.position), toJolt(t.rotation), motion,
                                       isStatic ? kStaticLayer : kMovingLayer);
    settings.mUserData = toUserData(e);
    settings.mFriction = std::max(0.0f, rb.friction);
    settings.mRestitution = std::clamp(rb.restitution, 0.0f, 1.0f);
    settings.mLinearDamping = std::max(0.0f, rb.linearDamping);
    settings.mAngularDamping = std::max(0.0f, rb.angularDamping);
    settings.mGravityFactor = rb.gravityScale;
    settings.mIsSensor = rb.isSensor;
    settings.mAllowSleeping = rb.allowSleep;
    settings.mMotionQuality = rb.continuous && isDynamic ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
    settings.mCollisionGroup = group(rb.layer, rb.collidesWith);
    if (isDynamic && rb.mass > 0.0f) {
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = rb.mass;
    } else if (!isStatic && shape->MustBeStatic()) {
        // A kinematic triangle mesh has no volume to take a mass from; it needs none.
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        settings.mMassPropertiesOverride.mMass = 1.0f;
        settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
    }
    if (isDynamic && rb.lockRotation)
        settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;

    const JPH::BodyID id = bodyInterface().CreateAndAddBody(settings, isStatic ? JPH::EActivation::DontActivate
                                                                              : JPH::EActivation::Activate);
    if (id.IsInvalid()) {
        if (!warnedFull) SD_ERROR("Physics: out of bodies (limit {}); new RigidBody entities are ignored", kMaxBodies);
        warnedFull = true;
        return false;
    }
    BodyRecord& rec = bodies[e];
    rec.id = id;
    rec.body = rb;
    rec.shape = shapeDesc;
    rec.scale = t.scale;
    rec.position = t.position;
    rec.rotation = t.rotation;
    rec.kinematicMoving = false;
    noteStatic(rb.type);
    return true;
}

void PhysicsWorld::Impl::removeBody(Entity e) {
    auto it = bodies.find(e);
    if (it == bodies.end()) return;
    removeJointsOf(e); // constraints first: they point at the body
    noteStatic(it->second.body.type);
    bodyInterface().RemoveBody(it->second.id);
    bodyInterface().DestroyBody(it->second.id);
    bodies.erase(it);
}

void PhysicsWorld::Impl::applySettings(BodyRecord& rec, const RigidBody& rb) {
    {
        JPH::BodyLockWrite lock(system.GetBodyLockInterfaceNoLock(), rec.id);
        if (!lock.Succeeded()) return;
        JPH::Body& body = lock.GetBody();
        body.SetFriction(std::max(0.0f, rb.friction));
        body.SetRestitution(std::clamp(rb.restitution, 0.0f, 1.0f));
        body.SetIsSensor(rb.isSensor);
        body.SetCollisionGroup(group(rb.layer, rb.collidesWith));
        if (!body.IsStatic()) {
            body.SetAllowSleeping(rb.allowSleep);
            JPH::MotionProperties* motion = body.GetMotionProperties();
            motion->SetLinearDamping(std::max(0.0f, rb.linearDamping));
            motion->SetAngularDamping(std::max(0.0f, rb.angularDamping));
            motion->SetGravityFactor(rb.gravityScale);
        }
    }
    if (rb.type == RigidBody::Type::Dynamic) {
        bodyInterface().SetMotionQuality(rec.id, rb.continuous ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete);
        bodyInterface().ActivateBody(rec.id);
    }
    rec.body = rb;
    noteStatic(rb.type); // a change of type makes a new body
}

// --- PhysicsWorld -------------------------------------------------------------------

PhysicsWorld::PhysicsWorld(World& world) : m_world(&world) {
    entt::registry& reg = world.registry();
    reg.on_construct<RigidBody>().connect<&PhysicsWorld::onComponentAdded>(*this);
    reg.on_construct<CollisionShape>().connect<&PhysicsWorld::onComponentAdded>(*this);
    reg.on_destroy<RigidBody>().connect<&PhysicsWorld::onComponentRemoved>(*this);
    reg.on_destroy<CollisionShape>().connect<&PhysicsWorld::onComponentRemoved>(*this);
    reg.on_destroy<Transform>().connect<&PhysicsWorld::onComponentRemoved>(*this);
    reg.on_construct<PhysicsJoint>().connect<&PhysicsWorld::onComponentAdded>(*this);
    reg.on_construct<Terrain>().connect<&PhysicsWorld::onComponentAdded>(*this); // gets a height field body at the next sync
    reg.on_destroy<PhysicsJoint>().connect<&PhysicsWorld::onJointRemoved>(*this);
}

PhysicsWorld::~PhysicsWorld() {
    entt::registry& reg = m_world->registry();
    reg.on_construct<RigidBody>().disconnect(this);
    reg.on_construct<CollisionShape>().disconnect(this);
    reg.on_construct<Terrain>().disconnect(this);
    reg.on_destroy<RigidBody>().disconnect(this);
    reg.on_destroy<CollisionShape>().disconnect(this);
    reg.on_destroy<Transform>().disconnect(this);
    reg.on_construct<PhysicsJoint>().disconnect(this);
    reg.on_destroy<PhysicsJoint>().disconnect(this);
}

void PhysicsWorld::onComponentAdded(entt::registry&, entt::entity) { m_dirty = true; }

void PhysicsWorld::onComponentRemoved(entt::registry&, entt::entity e) {
    if (m_impl) m_impl->removeBody(e);
}

void PhysicsWorld::onJointRemoved(entt::registry&, entt::entity e) {
    if (m_impl) m_impl->removeJoint(e);
}

Transform PhysicsWorld::bodyTransform(Entity e, const Transform& local, bool* parented) const {
    if (parented) *parented = false;
    const Parent* p = m_world->registry().try_get<Parent>(e);
    if (!p || p->value == kNullEntity || !m_world->valid(p->value)) return local;
    if (parented) *parented = true;
    Transform t = Transform::fromMatrix(m_world->worldMatrix(e));
    t.rotation = glm::normalize(t.rotation);
    return t;
}

PhysicsWorld::Impl& PhysicsWorld::impl() {
    if (!m_impl) {
        m_impl = std::make_shared<Impl>(m_gravity);
        m_impl->groupFilter->matrix = m_layerMatrix;
    }
    return *m_impl;
}

std::shared_ptr<PhysicsWorld::Impl> PhysicsWorld::sharedImpl() {
    impl();
    return m_impl;
}

void PhysicsWorld::setGravity(const vec3& g) {
    m_gravity = g;
    if (m_impl) m_impl->system.SetGravity(toJolt(g));
}

void PhysicsWorld::setLayerCollisionMatrix(const std::array<u32, 32>& matrix) {
    m_layerMatrix = matrix;
    if (m_impl) m_impl->groupFilter->matrix = matrix; // the filter is asked at every contact: applies to existing bodies too
}

void PhysicsWorld::sync() { syncBodies(0.0f, false); }

void PhysicsWorld::syncBodies(float dt, bool full) {
    terrain::syncColliders(*m_world); // terrains keep their height field bodies up to date
    entt::registry& reg = m_world->registry();
    const bool fresh = std::exchange(m_dirty, false);
    // No physics in this world: stay unallocated.
    if (auto any = reg.view<Transform, RigidBody, CollisionShape>(); !m_impl && any.begin() == any.end()) return;
    Impl& im = impl();
    JPH::BodyInterface& bodies = im.bodyInterface();

    int added = 0;
    // What keeps its promise to stay as it is (FixedInPlace) only needs a body, once.
    if (fresh)
        for (auto [e, local, rb, shape] : reg.view<Transform, RigidBody, CollisionShape, FixedInPlace>().each()) {
            if (im.find(e)) continue;
            RigidBody layered = rb;
            if (rb.layer == kLayerDefault)
                if (const EntityLayer* layer = reg.try_get<EntityLayer>(e); layer && layer->index > 0) layered.layer = layer->bit();
            bool parented = false;
            if (im.createBody(e, bodyTransform(e, local, &parented), layered, shape)) {
                ++added;
                im.bodies[e].parented = parented;
            }
        }
    static thread_local WorldMatrices matrices;
    matrices.begin(*m_world);
    for (auto [e, local, rbComponent, shape] : reg.view<Transform, RigidBody, CollisionShape>(entt::exclude<FixedInPlace>).each()) {
        // A body left on the Default layer bit takes the entity's Layer (scene/Components.h).
        RigidBody rb = rbComponent;
        if (rb.layer == kLayerDefault)
            if (const EntityLayer* layer = m_world->registry().try_get<EntityLayer>(e); layer && layer->index > 0) rb.layer = layer->bit();
        bool parented = m_world->parent(e) != kNullEntity;
        Transform t = parented ? Transform::fromMatrix(matrices(e)) : local;
        if (parented && rb.type == RigidBody::Type::Dynamic) {
            // Simulated bodies live in world space: take it out of the hierarchy.
            SD_WARN("Physics: Dynamic body '{}' has a Parent; detaching it (world pose kept)",
                    m_world->has<Name>(e) ? m_world->get<Name>(e).value : std::to_string(entt::to_integral(e)));
            m_world->setParent(e, kNullEntity, true);
            t = local;
            parented = false;
        }
        BodyRecord* rec = im.find(e);
        if (rec && full && needsRebuild(*rec, t, rb, shape)) {
            im.removeBody(e);
            rec = nullptr;
        }
        if (!rec) {
            if (im.createBody(e, t, rb, shape)) {
                ++added;
                im.bodies[e].parented = parented;
            }
            continue;
        }
        rec->parented = parented;
        if (!full) continue;

        if (!(rec->body == rb)) im.applySettings(*rec, rb);
        if (t.position != rec->position || t.rotation != rec->rotation) {
            // Gameplay moved the Transform: a kinematic body sweeps there during the
            // step (pushing what's in the way); anything else is placed there.
            if (rb.type == RigidBody::Type::Kinematic && dt > 0.0f) {
                bodies.MoveKinematic(rec->id, toJolt(t.position), toJolt(t.rotation), dt);
                rec->kinematicMoving = true;
            } else {
                bodies.SetPositionAndRotation(rec->id, toJolt(t.position), toJolt(t.rotation),
                                              rb.type == RigidBody::Type::Static ? JPH::EActivation::DontActivate
                                                                                 : JPH::EActivation::Activate);
                im.noteStatic(rb.type);
            }
            rec->position = t.position;
            rec->rotation = t.rotation;
        } else if (rec->kinematicMoving) {
            // Arrived last step and not moved again: stop, or it would keep drifting.
            bodies.SetLinearAndAngularVelocity(rec->id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
            rec->kinematicMoving = false;
        }
    }
    // Many new bodies at once (a level load): rebuild the broad phase tree once.
    if (added >= 32) im.system.OptimizeBroadPhase();
    syncJoints(full);
}

void PhysicsWorld::step(float dt) {
    SD_PROFILE_SCOPE("Physics step");
    m_contacts.clear();
    m_jointBreaks.clear();
    m_lastStepMs = 0.0f;
    if (!(dt > 0.0f)) return;
    const auto start = std::chrono::steady_clock::now();

    syncBodies(dt, true);
    if (!m_impl) return;
    Impl& im = *m_impl;

    im.contacts.recordPoints.store(m_debugDraw, std::memory_order_relaxed);
    im.system.Update(dt, 1, &im.tempAllocator, im.runtime->jobs.get());
    im.contacts.drainPoints(im.contactPoints);

    // Write the simulated poses back: every awake body, plus those that fell asleep
    // during this step.
    JPH::BodyIDVector& ids = im.scratchIds;
    ids.clear();
    im.system.GetActiveBodies(JPH::EBodyType::RigidBody, ids);
    im.sleepers.drain(ids);
    const JPH::BodyInterface& bodies = im.bodyInterface();
    entt::registry& reg = m_world->registry();
    for (const JPH::BodyID& id : ids) {
        const Entity e = toEntity(bodies.GetUserData(id));
        BodyRecord* rec = e == kNullEntity ? nullptr : im.find(e);
        if (!rec || rec->id != id || rec->body.type == RigidBody::Type::Static) continue;
        if (rec->kinematicMoving || rec->parented) continue; // its Transform already is the target
        Transform* t = reg.try_get<Transform>(e);
        if (!t) continue;
        JPH::RVec3 position;
        JPH::Quat rotation;
        bodies.GetPositionAndRotation(id, position, rotation);
        t->position = fromJolt(JPH::Vec3(position));
        t->rotation = fromJolt(rotation);
        rec->position = t->position;
        rec->rotation = t->rotation;
    }

    im.contacts.drain(m_contacts);
    checkJointBreaks(dt);
    m_lastStepMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();

    if (m_contactCallback) {
        // By index: the callback may do anything except call step().
        for (size_t i = 0; i < m_contacts.size(); ++i) {
            const ContactEvent event = m_contacts[i];
            m_contactCallback(event);
        }
    }
    if (m_breakCallback) {
        for (size_t i = 0; i < m_jointBreaks.size(); ++i) {
            const JointBreakEvent event = m_jointBreaks[i];
            m_breakCallback(event);
        }
    }
}

RayHit PhysicsWorld::raycast(const Ray& ray, float maxDistance, u32 layerMask, Entity ignore, bool includeSensors) {
    if (m_dirty) sync();
    RayHit out;
    if (!m_impl || !(maxDistance > 0.0f)) return out;
    Impl& im = *m_impl;
    const float length = std::min(maxDistance, kMaxRayDistance);
    const JPH::RRayCast cast(toJolt(ray.origin), toJolt(ray.direction * length));
    JPH::RayCastResult hit;
    const RayFilter filter(layerMask, ignore, includeSensors);
    if (!im.system.GetNarrowPhaseQueryNoLock().CastRay(cast, hit, {}, {}, filter)) return out;

    JPH::BodyLockRead lock(im.system.GetBodyLockInterfaceNoLock(), hit.mBodyID);
    if (!lock.Succeeded()) return out;
    const JPH::Body& body = lock.GetBody();
    out.entity = toEntity(body.GetUserData());
    out.distance = hit.mFraction * length;
    out.point = ray.origin + ray.direction * out.distance;
    out.layer = body.GetCollisionGroup().GetGroupID();
    if (hit.mFraction <= 0.0f) out.normal = -ray.direction; // started inside the shape
    else out.normal = fromJolt(body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, cast.GetPointOnRay(hit.mFraction)));
    return out;
}

bool PhysicsWorld::touching(Entity a, Entity b) const { return m_impl && m_impl->contacts.touching(a, b); }

// Body control. SD_PHYSICS_BODY finds the entity's body record, creating the body
// first when the entity got its components after the last step, and returns from
// the calling function when there is none.
#define SD_PHYSICS_BODY(rec, e)                                                                     \
    if (m_dirty) sync();                                                                            \
    BodyRecord* rec = m_impl ? m_impl->find(e) : nullptr;                                           \
    if (!rec) return

bool PhysicsWorld::hasBody(Entity e) const { return m_impl && m_impl->find(e) != nullptr; }

void PhysicsWorld::addForce(Entity e, const vec3& force) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Dynamic) m_impl->bodyInterface().AddForce(rec->id, toJolt(force));
}

void PhysicsWorld::addForceAt(Entity e, const vec3& force, const vec3& worldPoint) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Dynamic)
        m_impl->bodyInterface().AddForce(rec->id, toJolt(force), JPH::RVec3(toJolt(worldPoint)));
}

void PhysicsWorld::addTorque(Entity e, const vec3& torque) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Dynamic) m_impl->bodyInterface().AddTorque(rec->id, toJolt(torque));
}

void PhysicsWorld::addImpulse(Entity e, const vec3& impulse) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Dynamic) m_impl->bodyInterface().AddImpulse(rec->id, toJolt(impulse));
}

void PhysicsWorld::addImpulseAt(Entity e, const vec3& impulse, const vec3& worldPoint) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Dynamic)
        m_impl->bodyInterface().AddImpulse(rec->id, toJolt(impulse), JPH::RVec3(toJolt(worldPoint)));
}

void PhysicsWorld::addAngularImpulse(Entity e, const vec3& impulse) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Dynamic) m_impl->bodyInterface().AddAngularImpulse(rec->id, toJolt(impulse));
}

void PhysicsWorld::setLinearVelocity(Entity e, const vec3& v) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Static) return;
    rec->kinematicMoving = false; // velocity-driven from here on
    m_impl->bodyInterface().SetLinearVelocity(rec->id, toJolt(v));
}

void PhysicsWorld::setAngularVelocity(Entity e, const vec3& radiansPerSecond) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type == RigidBody::Type::Static) return;
    rec->kinematicMoving = false;
    m_impl->bodyInterface().SetAngularVelocity(rec->id, toJolt(radiansPerSecond));
}

void PhysicsWorld::teleport(Entity e, const Transform& t) {
    if (!m_world->valid(e)) return;
    m_world->setTransformImmediate(e, t);
    SD_PHYSICS_BODY(rec, e);
    const Transform w = bodyTransform(e, t);
    if (!sameScale(rec->scale, w.scale)) return; // the next step rebuilds the body at the new size
    m_impl->bodyInterface().SetPositionAndRotation(rec->id, toJolt(w.position), toJolt(w.rotation),
                                                   rec->body.type == RigidBody::Type::Static ? JPH::EActivation::DontActivate
                                                                                             : JPH::EActivation::Activate);
    m_impl->noteStatic(rec->body.type);
    rec->position = w.position;
    rec->rotation = w.rotation;
}

void PhysicsWorld::wake(Entity e) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type != RigidBody::Type::Static) m_impl->bodyInterface().ActivateBody(rec->id);
}

void PhysicsWorld::sleep(Entity e) {
    SD_PHYSICS_BODY(rec, e);
    if (rec->body.type != RigidBody::Type::Static) m_impl->bodyInterface().DeactivateBody(rec->id);
}

#undef SD_PHYSICS_BODY

vec3 PhysicsWorld::linearVelocity(Entity e) const {
    const BodyRecord* rec = m_impl ? m_impl->find(e) : nullptr;
    if (!rec || rec->body.type == RigidBody::Type::Static) return vec3(0.0f);
    return fromJolt(m_impl->bodyInterface().GetLinearVelocity(rec->id));
}

vec3 PhysicsWorld::angularVelocity(Entity e) const {
    const BodyRecord* rec = m_impl ? m_impl->find(e) : nullptr;
    if (!rec || rec->body.type == RigidBody::Type::Static) return vec3(0.0f);
    return fromJolt(m_impl->bodyInterface().GetAngularVelocity(rec->id));
}

bool PhysicsWorld::sleeping(Entity e) const {
    const BodyRecord* rec = m_impl ? m_impl->find(e) : nullptr;
    if (!rec) return false;
    return rec->body.type == RigidBody::Type::Static || !m_impl->bodyInterface().IsActive(rec->id);
}

u64 PhysicsWorld::staticsRevision() const { return m_impl ? m_impl->staticsRevision : 0; }

bool PhysicsWorld::bodyTriangles(Entity e, std::vector<vec3>& out, const AABB* area) const {
    const BodyRecord* rec = m_impl ? m_impl->find(e) : nullptr;
    if (!rec) return false;
    JPH::BodyLockRead lock(m_impl->system.GetBodyLockInterfaceNoLock(), rec->id);
    if (!lock.Succeeded()) return false;
    const JPH::Body& body = lock.GetBody();
    // Leaf shapes one by one: a compound (terrain plus tree trunks) cannot list its own triangles.
    const JPH::AABox box = area ? JPH::AABox(toJolt(area->min), toJolt(area->max)) : JPH::AABox::sBiggest();
    JPH::AllHitCollisionCollector<JPH::TransformedShapeCollector> leaves;
    body.GetTransformedShape().CollectTransformedShapes(box, leaves);
    constexpr int kBatch = JPH::Shape::cGetTrianglesMinTrianglesRequested * 4;
    std::vector<JPH::Float3> verts(static_cast<size_t>(kBatch) * 3);
    for (const JPH::TransformedShape& leaf : leaves.mHits) {
        JPH::Shape::GetTrianglesContext context;
        leaf.GetTrianglesStart(context, box, JPH::RVec3::sZero());
        for (;;) {
            const int n = leaf.GetTrianglesNext(context, kBatch, verts.data());
            if (n <= 0) break;
            for (size_t i = 0; i < static_cast<size_t>(n) * 3; ++i) out.emplace_back(verts[i].x, verts[i].y, verts[i].z);
        }
    }
    return true;
}

AABB PhysicsWorld::bodyBounds(Entity e) const {
    const BodyRecord* rec = m_impl ? m_impl->find(e) : nullptr;
    if (!rec) return {};
    const JPH::AABox box = m_impl->bodyInterface().GetTransformedShape(rec->id).GetWorldSpaceBounds();
    return {fromJolt(box.mMin), fromJolt(box.mMax)};
}

size_t PhysicsWorld::bodyCount() const { return m_impl ? m_impl->bodies.size() : 0; }

size_t PhysicsWorld::activeBodyCount() const {
    if (!m_impl) return 0;
    size_t active = 0;
    for (const auto& [e, rec] : m_impl->bodies) {
        (void)e;
        if (rec.body.type != RigidBody::Type::Static && m_impl->bodyInterface().IsActive(rec.id)) ++active;
    }
    return active;
}

} // namespace sd
