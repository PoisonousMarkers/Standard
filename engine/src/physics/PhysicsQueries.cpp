// PhysicsWorld queries beyond raycast (shape casts, overlaps, raycastAll) and debug drawing.
#include "physics/JoltInternal.h"
#include "render/Renderer.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/TransformedShape.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

#include <algorithm>
#include <cmath>

namespace sd {

using namespace jolt;

namespace {

constexpr float kMaxQueryDistance = 1.0e6f;

// Same rules as raycast: entity bodies only, layer mask, sensors on request.
class QueryFilter final : public JPH::BodyFilter {
public:
    QueryFilter(u32 mask, Entity ignore, bool sensors) : m_mask(mask), m_ignore(toUserData(ignore)), m_sensors(sensors) {}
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

vec3 normalizedOr(const vec3& v, const vec3& fallback) {
    const float len = glm::length(v);
    return len > 1e-6f ? v / len : fallback;
}

RayHit castShape(PhysicsWorld::Impl& im, const JPH::Shape& shape, const vec3& origin, const quat& rotation,
                 const vec3& direction, float maxDistance, u32 layerMask, Entity ignore, bool includeSensors) {
    RayHit out;
    if (!(maxDistance >= 0.0f)) return out;
    const vec3 dir = normalizedOr(direction, vec3(0.0f, -1.0f, 0.0f));
    const float length = std::min(maxDistance, kMaxQueryDistance);
    const JPH::RMat44 start = JPH::RMat44::sRotationTranslation(toJolt(rotation), JPH::RVec3(toJolt(origin)));
    const JPH::RShapeCast cast = JPH::RShapeCast::sFromWorldTransform(&shape, JPH::Vec3::sOne(), start, toJolt(dir * length));
    JPH::ShapeCastSettings settings;
    settings.mReturnDeepestPoint = true; // a start overlap reports a useful point and normal
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    settings.mBackFaceModeConvex = JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    const QueryFilter filter(layerMask, ignore, includeSensors);
    im.system.GetNarrowPhaseQueryNoLock().CastShape(cast, settings, JPH::RVec3::sZero(), collector, {}, {}, filter);
    if (!collector.HadHit()) return out;

    const JPH::ShapeCastResult& hit = collector.mHit;
    JPH::BodyLockRead lock(im.system.GetBodyLockInterfaceNoLock(), hit.mBodyID2);
    if (!lock.Succeeded()) return out;
    const JPH::Body& body = lock.GetBody();
    out.entity = toEntity(body.GetUserData());
    out.distance = std::max(0.0f, hit.mFraction) * length;
    out.point = fromJolt(hit.mContactPointOn2);
    out.normal = normalizedOr(-fromJolt(hit.mPenetrationAxis), -dir);
    out.layer = body.GetCollisionGroup().GetGroupID();
    return out;
}

std::vector<Entity> overlapShape(PhysicsWorld::Impl& im, const JPH::Shape& shape, const vec3& centre, const quat& rotation,
                                 u32 layerMask, bool includeSensors) {
    std::vector<Entity> out;
    const JPH::RMat44 transform = JPH::RMat44::sRotationTranslation(toJolt(rotation), JPH::RVec3(toJolt(centre)));
    JPH::CollideShapeSettings settings;
    settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
    const QueryFilter filter(layerMask, kNullEntity, includeSensors);
    im.system.GetNarrowPhaseQueryNoLock().CollideShape(&shape, JPH::Vec3::sOne(), transform, settings, JPH::RVec3::sZero(),
                                                       collector, {}, {}, filter);
    const JPH::BodyInterface& bi = im.bodyInterface();
    for (const JPH::CollideShapeResult& hit : collector.mHits) {
        const Entity e = toEntity(bi.GetUserData(hit.mBodyID2));
        if (e != kNullEntity) out.push_back(e);
    }
    std::sort(out.begin(), out.end(), [](Entity x, Entity y) { return static_cast<u32>(x) < static_cast<u32>(y); });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

JPH::BoxShape makeBox(const vec3& halfExtents) {
    const vec3 half = glm::max(glm::abs(halfExtents), vec3(1.0e-3f));
    const float rounding = std::min(JPH::cDefaultConvexRadius, 0.25f * std::min(half.x, std::min(half.y, half.z)));
    return JPH::BoxShape(toJolt(half), rounding);
}

} // namespace

std::vector<RayHit> PhysicsWorld::raycastAll(const Ray& ray, float maxDistance, u32 layerMask, Entity ignore,
                                             bool includeSensors) {
    if (m_dirty) sync();
    std::vector<RayHit> out;
    if (!m_impl || !(maxDistance > 0.0f)) return out;
    Impl& im = *m_impl;
    const float length = std::min(maxDistance, kMaxQueryDistance);
    const JPH::RRayCast cast(toJolt(ray.origin), toJolt(ray.direction * length));
    JPH::RayCastSettings settings; // convex shapes are solid: one entry hit each
    JPH::AllHitCollisionCollector<JPH::CastRayCollector> collector;
    const QueryFilter filter(layerMask, ignore, includeSensors);
    im.system.GetNarrowPhaseQueryNoLock().CastRay(cast, settings, collector, {}, {}, filter);
    collector.Sort();

    for (const JPH::RayCastResult& hit : collector.mHits) {
        JPH::BodyLockRead lock(im.system.GetBodyLockInterfaceNoLock(), hit.mBodyID);
        if (!lock.Succeeded()) continue;
        const JPH::Body& body = lock.GetBody();
        const Entity e = toEntity(body.GetUserData());
        if (e == kNullEntity) continue;
        bool seen = false; // a mesh may be hit several times: keep the nearest (hits are sorted)
        for (const RayHit& h : out) seen = seen || h.entity == e;
        if (seen) continue;
        RayHit r;
        r.entity = e;
        r.distance = hit.mFraction * length;
        r.point = ray.origin + ray.direction * r.distance;
        r.layer = body.GetCollisionGroup().GetGroupID();
        if (hit.mFraction <= 0.0f) r.normal = -ray.direction;
        else r.normal = fromJolt(body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, cast.GetPointOnRay(hit.mFraction)));
        out.push_back(r);
    }
    return out;
}

RayHit PhysicsWorld::sphereCast(const vec3& origin, float radius, const vec3& direction, float maxDistance, u32 layerMask,
                                Entity ignore, bool includeSensors) {
    if (m_dirty) sync();
    if (!m_impl) return {};
    JPH::SphereShape sphere(std::max(radius, 1.0e-3f));
    sphere.SetEmbedded();
    return castShape(*m_impl, sphere, origin, quat(1, 0, 0, 0), direction, maxDistance, layerMask, ignore, includeSensors);
}

RayHit PhysicsWorld::boxCast(const vec3& origin, const vec3& halfExtents, const quat& rotation, const vec3& direction,
                             float maxDistance, u32 layerMask, Entity ignore, bool includeSensors) {
    if (m_dirty) sync();
    if (!m_impl) return {};
    JPH::BoxShape box = makeBox(halfExtents);
    box.SetEmbedded();
    return castShape(*m_impl, box, origin, rotation, direction, maxDistance, layerMask, ignore, includeSensors);
}

RayHit PhysicsWorld::capsuleCast(const vec3& origin, float radius, float halfHeight, const quat& rotation,
                                 const vec3& direction, float maxDistance, u32 layerMask, Entity ignore,
                                 bool includeSensors) {
    if (m_dirty) sync();
    if (!m_impl) return {};
    const float r = std::max(radius, 1.0e-3f);
    if (halfHeight <= 1.0e-3f) return sphereCast(origin, r, direction, maxDistance, layerMask, ignore, includeSensors);
    JPH::CapsuleShape capsule(halfHeight, r);
    capsule.SetEmbedded();
    return castShape(*m_impl, capsule, origin, rotation, direction, maxDistance, layerMask, ignore, includeSensors);
}

std::vector<Entity> PhysicsWorld::overlapSphere(const vec3& centre, float radius, u32 layerMask, bool includeSensors) {
    if (m_dirty) sync();
    if (!m_impl) return {};
    JPH::SphereShape sphere(std::max(radius, 1.0e-3f));
    sphere.SetEmbedded();
    return overlapShape(*m_impl, sphere, centre, quat(1, 0, 0, 0), layerMask, includeSensors);
}

std::vector<Entity> PhysicsWorld::overlapBox(const vec3& centre, const vec3& halfExtents, const quat& rotation,
                                             u32 layerMask, bool includeSensors) {
    if (m_dirty) sync();
    if (!m_impl) return {};
    JPH::BoxShape box = makeBox(halfExtents);
    box.SetEmbedded();
    return overlapShape(*m_impl, box, centre, rotation, layerMask, includeSensors);
}

// --- Debug drawing ------------------------------------------------------------------

namespace {

struct LineSink {
    std::vector<DebugLine>& out;
    void line(const vec3& a, const vec3& b, const vec4& c) { out.push_back({a, b, c}); }
    void circle(const vec3& centre, const vec3& u, const vec3& v, float r, const vec4& c, int segments = 20,
                float from = 0.0f, float to = 6.2831853f) {
        vec3 prev = centre + (u * std::cos(from) + v * std::sin(from)) * r;
        for (int i = 1; i <= segments; ++i) {
            const float t = from + (to - from) * static_cast<float>(i) / static_cast<float>(segments);
            const vec3 p = centre + (u * std::cos(t) + v * std::sin(t)) * r;
            line(prev, p, c);
            prev = p;
        }
    }
    void cross(const vec3& p, float s, const vec4& c) {
        line(p - vec3(s, 0, 0), p + vec3(s, 0, 0), c);
        line(p - vec3(0, s, 0), p + vec3(0, s, 0), c);
        line(p - vec3(0, 0, s), p + vec3(0, 0, s), c);
    }
};

} // namespace

void PhysicsWorld::debugLines(std::vector<DebugLine>& out) const {
    if (!m_impl) return;
    Impl& im = *m_impl;
    LineSink sink{out};
    const vec4 kStatic(0.62f, 0.62f, 0.62f, 1.0f), kAwake(0.35f, 1.0f, 0.45f, 1.0f), kAsleep(0.35f, 0.55f, 1.0f, 1.0f),
        kKinematic(1.0f, 0.85f, 0.2f, 1.0f), kSensor(0.85f, 0.45f, 1.0f, 1.0f), kContact(1.0f, 0.2f, 0.2f, 1.0f),
        kAnchor(1.0f, 0.55f, 0.1f, 1.0f), kAxis(0.2f, 0.95f, 1.0f, 1.0f);
    JPH::BodyInterface& bi = im.bodyInterface();

    // Bodies, in entity order so the list is stable.
    std::vector<Entity> order;
    order.reserve(im.bodies.size());
    for (const auto& [e, rec] : im.bodies) order.push_back(e);
    std::sort(order.begin(), order.end(), [](Entity x, Entity y) { return static_cast<u32>(x) < static_cast<u32>(y); });
    for (Entity e : order) {
        const BodyRecord& rec = im.bodies.at(e);
        vec4 c = kStatic;
        if (rec.body.isSensor) c = kSensor;
        else if (rec.body.type == RigidBody::Type::Kinematic) c = kKinematic;
        else if (rec.body.type == RigidBody::Type::Dynamic) c = bi.IsActive(rec.id) ? kAwake : kAsleep;

        JPH::RVec3 posJ;
        JPH::Quat rotJ;
        bi.GetPositionAndRotation(rec.id, posJ, rotJ);
        const vec3 pos = fromJolt(JPH::Vec3(posJ));
        const quat rot = fromJolt(rotJ);
        const vec3 s = glm::max(glm::abs(rec.scale), vec3(1.0e-4f));
        const vec3 centre = pos + rot * (rec.shape.offset * rec.scale);
        const vec3 ax = rot * vec3(1, 0, 0), ay = rot * vec3(0, 1, 0), az = rot * vec3(0, 0, 1);
        const CollisionShape& shape = rec.shape;
        switch (shape.type) {
        case CollisionShape::Type::Box: {
            const vec3 h = glm::abs(shape.halfExtents) * s;
            vec3 corners[8];
            for (int i = 0; i < 8; ++i)
                corners[i] = centre + ax * (i & 1 ? h.x : -h.x) + ay * (i & 2 ? h.y : -h.y) + az * (i & 4 ? h.z : -h.z);
            for (int i = 0; i < 8; ++i)
                for (int bit = 1; bit < 8; bit <<= 1)
                    if (!(i & bit)) sink.line(corners[i], corners[i | bit], c);
            break;
        }
        case CollisionShape::Type::Sphere: {
            const float r = std::abs(shape.radius) * std::max(s.x, std::max(s.y, s.z));
            sink.circle(centre, ax, ay, r, c);
            sink.circle(centre, ay, az, r, c);
            sink.circle(centre, az, ax, r, c);
            break;
        }
        case CollisionShape::Type::Capsule: {
            const float r = std::abs(shape.radius) * std::max(s.x, s.z);
            const float hh = std::abs(shape.halfHeight) * s.y;
            const vec3 top = centre + ay * hh, bottom = centre - ay * hh;
            sink.circle(top, ax, az, r, c);
            sink.circle(bottom, ax, az, r, c);
            for (const vec3& side : {ax, -ax, az, -az}) sink.line(top + side * r, bottom + side * r, c);
            sink.circle(top, ax, ay, r, c, 10, 0.0f, 3.1415927f);
            sink.circle(top, az, ay, r, c, 10, 0.0f, 3.1415927f);
            sink.circle(bottom, ax, ay, r, c, 10, 3.1415927f, 6.2831853f);
            sink.circle(bottom, az, ay, r, c, 10, 3.1415927f, 6.2831853f);
            break;
        }
        case CollisionShape::Type::ConvexHull:
        case CollisionShape::Type::HeightField:
        case CollisionShape::Type::Mesh: {
            // The exact Jolt shape (hull faces or mesh triangles), capped for huge meshes.
            JPH::BodyLockRead lock(im.system.GetBodyLockInterfaceNoLock(), rec.id);
            if (!lock.Succeeded()) break;
            const JPH::Body& body = lock.GetBody();
            JPH::AllHitCollisionCollector<JPH::TransformedShapeCollector> leaves;
            body.GetTransformedShape().CollectTransformedShapes(JPH::AABox::sBiggest(), leaves);
            JPH::Float3 tri[3 * JPH::Shape::cGetTrianglesMinTrianglesRequested];
            int total = 0;
            for (const JPH::TransformedShape& leaf : leaves.mHits) {
                JPH::Shape::GetTrianglesContext ctx;
                leaf.GetTrianglesStart(ctx, JPH::AABox::sBiggest(), JPH::RVec3::sZero());
                for (;;) {
                    const int n = leaf.GetTrianglesNext(ctx, JPH::Shape::cGetTrianglesMinTrianglesRequested, tri);
                    if (n <= 0) break;
                    for (int i = 0; i < n; ++i) {
                        const vec3 a(tri[i * 3].x, tri[i * 3].y, tri[i * 3].z);
                        const vec3 b(tri[i * 3 + 1].x, tri[i * 3 + 1].y, tri[i * 3 + 1].z);
                        const vec3 d(tri[i * 3 + 2].x, tri[i * 3 + 2].y, tri[i * 3 + 2].z);
                        sink.line(a, b, c);
                        sink.line(b, d, c);
                        sink.line(d, a, c);
                    }
                    total += n;
                    if (total >= 4000) break;
                }
                if (total >= 4000) break;
            }
            break;
        }
        }
    }

    for (const vec3& p : im.contactPoints) sink.cross(p, 0.05f, kContact);

    std::vector<Entity> jointOrder;
    for (const auto& [e, rec] : im.joints) jointOrder.push_back(e);
    std::sort(jointOrder.begin(), jointOrder.end(), [](Entity x, Entity y) { return static_cast<u32>(x) < static_cast<u32>(y); });
    for (Entity e : jointOrder) {
        const JointRecord& rec = im.joints.at(e);
        JPH::RVec3 posJ;
        JPH::Quat rotJ;
        bi.GetPositionAndRotation(rec.self, posJ, rotJ);
        const vec3 anchor = fromJolt(JPH::Vec3(posJ)) + fromJolt(rotJ) * rec.localAnchor;
        vec3 otherAnchor = rec.otherAnchor;
        if (!rec.other.IsInvalid()) {
            bi.GetPositionAndRotation(rec.other, posJ, rotJ);
            otherAnchor = fromJolt(JPH::Vec3(posJ)) + fromJolt(rotJ) * rec.otherAnchor;
        }
        sink.cross(anchor, 0.08f, kAnchor);
        sink.cross(otherAnchor, 0.08f, kAnchor);
        sink.line(anchor, otherAnchor, kAnchor);
        const PhysicsJoint::Type t = rec.joint.type;
        if (t == PhysicsJoint::Type::Hinge || t == PhysicsJoint::Type::Slider || t == PhysicsJoint::Type::Cone) {
            bi.GetPositionAndRotation(rec.self, posJ, rotJ);
            const vec3 axis = fromJolt(rotJ) * rec.localAxis;
            sink.line(anchor - axis * 0.5f, anchor + axis * 0.5f, kAxis);
        }
    }
}

void PhysicsWorld::drawDebug(Renderer& renderer) const {
    std::vector<DebugLine> lines;
    debugLines(lines);
    renderer.drawLines(lines);
}

} // namespace sd
