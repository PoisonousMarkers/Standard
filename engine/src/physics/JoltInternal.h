#pragma once
// Engine-private: the Jolt side of PhysicsWorld, shared by the files in physics/.
// Game code must not include this (Jolt is not on its include path).
#include "physics/PhysicsWorld.h"
#include <array>

#ifdef _MSC_VER
#pragma warning(disable : 4324) // structure was padded due to alignment specifier (SIMD members)
#endif

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

namespace sd::jolt {

inline JPH::Vec3 toJolt(const vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
inline JPH::Quat toJolt(const quat& q) {
    const float len = glm::length(q);
    if (!(len > 1e-6f)) return JPH::Quat::sIdentity();
    return JPH::Quat(q.x / len, q.y / len, q.z / len, q.w / len);
}
inline vec3 fromJolt(JPH::Vec3Arg v) { return vec3(v.GetX(), v.GetY(), v.GetZ()); }
inline quat fromJolt(JPH::QuatArg q) { return quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()); }

// Body user data: entity id + 1, so Jolt's default of 0 means "no entity".
inline JPH::uint64 toUserData(Entity e) { return e == kNullEntity ? 0u : static_cast<JPH::uint64>(static_cast<u32>(e)) + 1u; }
inline Entity toEntity(JPH::uint64 userData) {
    return userData == 0 ? kNullEntity : static_cast<Entity>(static_cast<u32>(userData - 1u));
}

// Object layers only separate what moves from what doesn't (static bodies never
// test against each other). The kLayer* bits are filtered by LayerMaskFilter.
inline constexpr JPH::ObjectLayer kStaticLayer = 0;
inline constexpr JPH::ObjectLayer kMovingLayer = 1;

// Collision group = {layer bits, collidesWith mask}. Bodies without a group
// (none in practice) collide with everything.
// On top of the bodies' own masks, the world's layer collision matrix (project
// settings) must let some layer of one meet some layer of the other.
class LayerMaskFilter final : public JPH::GroupFilter {
public:
    LayerMaskFilter() { matrix.fill(~0u); }
    bool CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const override {
        if ((a.GetGroupID() & b.GetSubGroupID()) == 0 || (b.GetGroupID() & a.GetSubGroupID()) == 0) return false;
        u32 allowed = 0;
        for (u32 bits = a.GetGroupID(), i = 0; bits != 0 && i < 32; bits >>= 1, ++i)
            if (bits & 1u) allowed |= matrix[i];
        return (allowed & b.GetGroupID()) != 0;
    }
    std::array<u32, 32> matrix; // bit j of [i]: layer i meets layer j
};

// Process-wide Jolt setup (allocator, type registry, worker threads), shared by
// every PhysicsWorld and released with the last one.
struct Runtime {
    Runtime();
    ~Runtime();
    std::unique_ptr<JPH::JobSystemThreadPool> jobs;
    static std::shared_ptr<Runtime> acquire();
};

// Turns Jolt's per-sub-shape callbacks (worker threads) into one Begin and one
// End event per pair of entities.
class ContactCollector final : public JPH::ContactListener {
public:
    void OnContactAdded(const JPH::Body& body1, const JPH::Body& body2, const JPH::ContactManifold& manifold,
                        JPH::ContactSettings& settings) override;
    void OnContactPersisted(const JPH::Body& body1, const JPH::Body& body2, const JPH::ContactManifold& manifold,
                            JPH::ContactSettings& settings) override;
    void OnContactRemoved(const JPH::SubShapeIDPair& pair) override;
    // Rejects pairs joined by a PhysicsJoint that doesn't collideConnected.
    JPH::ValidateResult OnContactValidate(const JPH::Body& body1, const JPH::Body& body2, JPH::RVec3Arg baseOffset,
                                          const JPH::CollideShapeResult& result) override;

    // Moves the events gathered since the last call into `out`, sorted.
    void drain(std::vector<ContactEvent>& out);
    bool touching(Entity a, Entity b) const;

    // Body pairs that must not collide (count per pair: several joints may join two
    // bodies). Changed on the main thread only, between steps.
    void ignorePair(const JPH::BodyID& a, const JPH::BodyID& b, bool ignore);
    // Debug draw: collect every contact point of the next steps into `points`.
    std::atomic<bool> recordPoints{false};
    void drainPoints(std::vector<vec3>& out);

    static u64 key(const JPH::BodyID& a, const JPH::BodyID& b);

private:
    struct Pair {
        int count = 0; // touching sub-shape pairs
        Entity a = kNullEntity;
        Entity b = kNullEntity;
    };
    void recordManifold(const JPH::ContactManifold& manifold);

    mutable std::mutex m_mutex;
    std::unordered_map<u64, Pair> m_pairs;
    std::vector<ContactEvent> m_pending;
    std::unordered_map<u64, int> m_ignored;
    std::vector<vec3> m_points;
};

// Remembers which bodies fell asleep during a step, so their final pose is still
// written back to the Transform.
class SleepCollector final : public JPH::BodyActivationListener {
public:
    void OnBodyActivated(const JPH::BodyID&, JPH::uint64) override {}
    void OnBodyDeactivated(const JPH::BodyID& id, JPH::uint64) override {
        std::lock_guard lock(m_mutex);
        m_ids.push_back(id);
    }
    void drain(JPH::BodyIDVector& out) {
        std::lock_guard lock(m_mutex);
        out.insert(out.end(), m_ids.begin(), m_ids.end());
        m_ids.clear();
    }

private:
    std::mutex m_mutex;
    std::vector<JPH::BodyID> m_ids;
};

// What a body was built from, to notice edits to the components.
struct BodyRecord {
    JPH::BodyID id;
    RigidBody body;
    CollisionShape shape;
    vec3 scale{1.0f};
    vec3 position{0.0f}; // Transform values the body last agreed with
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    bool kinematicMoving = false; // swept toward its Transform in the last step
    bool parented = false;        // follows a hierarchy pose; never written back
};

// A built PhysicsJoint.
struct JointRecord {
    JPH::Ref<JPH::TwoBodyConstraint> constraint;
    PhysicsJoint joint;            // what it was built from
    JPH::BodyID self;              // body 2 of the constraint
    JPH::BodyID other;             // body 1; invalid = the world
    Entity otherEntity = kNullEntity;
    vec3 localAnchor{0.0f};        // in self's body space (scaled), for debug drawing
    vec3 otherAnchor{0.0f};        // in other's body space, or world space without one
    vec3 localAxis{0.0f, 1.0f, 0.0f};
    float lastForce = 0.0f;        // N, last step
};

} // namespace sd::jolt

namespace sd {

struct PhysicsWorld::Impl {
    explicit Impl(const vec3& gravity);
    ~Impl();

    jolt::BodyRecord* find(Entity e) {
        auto it = bodies.find(e);
        return it == bodies.end() ? nullptr : &it->second;
    }
    const jolt::BodyRecord* find(Entity e) const {
        auto it = bodies.find(e);
        return it == bodies.end() ? nullptr : &it->second;
    }
    JPH::BodyInterface& bodyInterface() { return system.GetBodyInterfaceNoLock(); }
    const JPH::BodyInterface& bodyInterface() const { return system.GetBodyInterfaceNoLock(); }

    JPH::RefConst<JPH::Shape> makeShape(const CollisionShape& shape, const vec3& scale, bool dynamic);
    JPH::RefConst<JPH::Shape> geometryShape(const std::shared_ptr<const CollisionGeometry>& geometry, bool hull);
    JPH::CollisionGroup group(u32 layer, u32 mask) const { return JPH::CollisionGroup(groupFilter, layer, mask); }
    bool createBody(Entity e, const Transform& t, const RigidBody& rb, const CollisionShape& shape);
    void removeBody(Entity e);
    bool createJoint(Entity e, const PhysicsJoint& joint, World& world);
    void removeJoint(Entity e);
    void removeJointsOf(Entity body); // joints on or to this entity
    jolt::JointRecord* findJoint(Entity e) {
        auto it = joints.find(e);
        return it == joints.end() ? nullptr : &it->second;
    }
    void applySettings(jolt::BodyRecord& rec, const RigidBody& rb);
    void noteStatic(RigidBody::Type type) { staticsRevision += type == RigidBody::Type::Static ? 1 : 0; }

    std::shared_ptr<jolt::Runtime> runtime; // first: everything below needs it alive
    JPH::BroadPhaseLayerInterfaceTable broadPhaseLayers;
    JPH::ObjectLayerPairFilterTable layerPairs;
    std::optional<JPH::ObjectVsBroadPhaseLayerFilterTable> layerVsBroadPhase; // built from the two tables above
    JPH::TempAllocatorImplWithMallocFallback tempAllocator;
    JPH::Ref<jolt::LayerMaskFilter> groupFilter;
    jolt::ContactCollector contacts;
    jolt::SleepCollector sleepers;
    JPH::PhysicsSystem system;
    std::unordered_map<Entity, jolt::BodyRecord> bodies;
    std::unordered_map<Entity, jolt::JointRecord> joints;
    std::vector<vec3> contactPoints; // last step, while debug drawing
    // Hull and mesh shapes are costly to build: one per geometry, shared by its bodies.
    struct ShapeCache {
        std::unordered_map<std::shared_ptr<const CollisionGeometry>, JPH::RefConst<JPH::Shape>> shapes;
        size_t purgeAt = 64; // size at which geometry that nothing else holds any more is dropped
    };
    ShapeCache hullCache;
    ShapeCache meshCache;
    u64 staticsRevision = 1;
    JPH::BodyIDVector scratchIds;
    bool warnedFull = false;
};

} // namespace sd
