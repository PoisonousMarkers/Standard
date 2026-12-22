// PhysicsJoint components -> Jolt constraints (see PhysicsComponents.h).
#include "physics/JoltInternal.h"
#include "core/Log.h"

#include <Jolt/Physics/Constraints/ConeConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace sd {

using namespace jolt;

namespace {

vec3 safeAxis(const vec3& v) {
    const float len = glm::length(v);
    return len > 1e-6f ? v / len : vec3(0.0f, 1.0f, 0.0f);
}

// Any unit vector perpendicular to the unit vector n.
vec3 perpendicular(const vec3& n) {
    const vec3 helper = std::abs(n.x) < 0.9f ? vec3(1.0f, 0.0f, 0.0f) : vec3(0.0f, 1.0f, 0.0f);
    return glm::normalize(glm::cross(n, helper));
}

// Changes that need the constraint rebuilt; the rest is applied in place.
bool structuralChange(const PhysicsJoint& a, const PhysicsJoint& b) {
    return a.type != b.type || a.other != b.other || a.anchor != b.anchor || a.axis != b.axis ||
           a.otherAnchor != b.otherAnchor;
}

float limitOrMax(float v) { return v > 0.0f ? v : FLT_MAX; }

void applyLimits(JPH::TwoBodyConstraint& c, const PhysicsJoint& j) {
    switch (j.type) {
    case PhysicsJoint::Type::Hinge: {
        auto& h = static_cast<JPH::HingeConstraint&>(c);
        if (j.limited)
            h.SetLimits(glm::radians(std::clamp(j.minLimit, -180.0f, 0.0f)), glm::radians(std::clamp(j.maxLimit, 0.0f, 180.0f)));
        else h.SetLimits(-JPH::JPH_PI, JPH::JPH_PI);
        h.GetMotorSettings().SetTorqueLimit(limitOrMax(j.motorForce));
        h.SetMotorState(j.motor ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
        h.SetTargetAngularVelocity(glm::radians(j.motorSpeed));
        break;
    }
    case PhysicsJoint::Type::Slider: {
        auto& s = static_cast<JPH::SliderConstraint&>(c);
        if (j.limited) s.SetLimits(std::min(j.minLimit, 0.0f), std::max(j.maxLimit, 0.0f));
        else s.SetLimits(-FLT_MAX, FLT_MAX);
        s.GetMotorSettings().SetForceLimit(limitOrMax(j.motorForce));
        s.SetMotorState(j.motor ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
        s.SetTargetVelocity(j.motorSpeed);
        break;
    }
    case PhysicsJoint::Type::Distance: {
        auto& d = static_cast<JPH::DistanceConstraint&>(c);
        if (j.minDistance >= 0.0f || j.maxDistance >= 0.0f) {
            const float mn = j.minDistance >= 0.0f ? j.minDistance : d.GetMinDistance();
            const float mx = j.maxDistance >= 0.0f ? j.maxDistance : d.GetMaxDistance();
            d.SetDistance(std::min(mn, mx), std::max(mn, mx));
        }
        JPH::SpringSettings spring;
        spring.mFrequency = std::max(0.0f, j.springFrequency);
        spring.mDamping = std::max(0.0f, j.springDamping);
        d.SetLimitsSpringSettings(spring);
        break;
    }
    case PhysicsJoint::Type::Cone:
        static_cast<JPH::ConeConstraint&>(c).SetHalfConeAngle(glm::radians(std::clamp(j.coneAngle, 0.0f, 180.0f)));
        break;
    default: break;
    }
}

// Linear force (N) the constraint applied in the last step of length dt.
float constraintForce(const JPH::TwoBodyConstraint& c, PhysicsJoint::Type type, float dt) {
    float lambda = 0.0f;
    switch (type) {
    case PhysicsJoint::Type::Fixed: lambda = static_cast<const JPH::FixedConstraint&>(c).GetTotalLambdaPosition().Length(); break;
    case PhysicsJoint::Type::Hinge: lambda = static_cast<const JPH::HingeConstraint&>(c).GetTotalLambdaPosition().Length(); break;
    case PhysicsJoint::Type::Point: lambda = static_cast<const JPH::PointConstraint&>(c).GetTotalLambdaPosition().Length(); break;
    case PhysicsJoint::Type::Cone: lambda = static_cast<const JPH::ConeConstraint&>(c).GetTotalLambdaPosition().Length(); break;
    case PhysicsJoint::Type::Distance:
        lambda = std::abs(static_cast<const JPH::DistanceConstraint&>(c).GetTotalLambdaPosition());
        break;
    case PhysicsJoint::Type::Slider: {
        const auto& s = static_cast<const JPH::SliderConstraint&>(c);
        const JPH::Vector<2> p = s.GetTotalLambdaPosition();
        const float l = s.GetTotalLambdaPositionLimits();
        lambda = std::sqrt(p[0] * p[0] + p[1] * p[1] + l * l);
        break;
    }
    }
    return dt > 0.0f ? lambda / dt : 0.0f;
}

} // namespace

bool PhysicsWorld::Impl::createJoint(Entity e, const PhysicsJoint& j, World& world) {
    const BodyRecord* self = find(e);
    if (!self) return false;
    const BodyRecord* other = nullptr;
    if (j.other != kNullEntity) {
        if (j.other == e || !world.valid(j.other)) return false;
        other = find(j.other);
        if (!other) return false; // not built yet: try again at the next sync
    }
    const bool selfStatic = self->body.type == RigidBody::Type::Static;
    if (selfStatic && (!other || other->body.type == RigidBody::Type::Static)) return false; // nothing could move

    JPH::BodyInterface& bi = bodyInterface();
    JPH::RVec3 selfPosJ;
    JPH::Quat selfRotJ;
    bi.GetPositionAndRotation(self->id, selfPosJ, selfRotJ);
    const vec3 selfPos = fromJolt(JPH::Vec3(selfPosJ));
    const quat selfRot = fromJolt(selfRotJ);
    vec3 otherPos(0.0f);
    quat otherRot(1.0f, 0.0f, 0.0f, 0.0f);
    if (other) {
        JPH::RVec3 p;
        JPH::Quat q;
        bi.GetPositionAndRotation(other->id, p, q);
        otherPos = fromJolt(JPH::Vec3(p));
        otherRot = fromJolt(q);
    }

    const vec3 localAnchor = j.anchor * self->scale;
    const vec3 anchor = selfPos + selfRot * localAnchor;
    const vec3 localAxis = safeAxis(j.axis);
    const vec3 axis = glm::normalize(selfRot * localAxis);
    const vec3 normal = perpendicular(axis);
    const JPH::RVec3 anchorJ(toJolt(anchor));

    JPH::Ref<JPH::TwoBodyConstraintSettings> settings;
    vec3 otherPoint = anchor; // world space, for the record
    switch (j.type) {
    case PhysicsJoint::Type::Fixed: {
        auto* s = new JPH::FixedConstraintSettings();
        s->mPoint1 = s->mPoint2 = anchorJ; // world axes on both sides: keeps the current relative pose
        settings = s;
        break;
    }
    case PhysicsJoint::Type::Hinge: {
        auto* s = new JPH::HingeConstraintSettings();
        s->mPoint1 = s->mPoint2 = anchorJ;
        s->mHingeAxis1 = s->mHingeAxis2 = toJolt(axis);
        s->mNormalAxis1 = s->mNormalAxis2 = toJolt(normal);
        settings = s;
        break;
    }
    case PhysicsJoint::Type::Slider: {
        auto* s = new JPH::SliderConstraintSettings();
        s->mPoint1 = s->mPoint2 = anchorJ;
        s->SetSliderAxis(toJolt(axis));
        settings = s;
        break;
    }
    case PhysicsJoint::Type::Distance: {
        auto* s = new JPH::DistanceConstraintSettings();
        otherPoint = other ? otherPos + otherRot * (j.otherAnchor * other->scale) : j.otherAnchor;
        s->mPoint1 = JPH::RVec3(toJolt(otherPoint));
        s->mPoint2 = anchorJ;
        const float current = glm::length(otherPoint - anchor);
        const float mn = j.minDistance >= 0.0f ? j.minDistance : current;
        const float mx = j.maxDistance >= 0.0f ? j.maxDistance : current;
        s->mMinDistance = std::min(mn, mx);
        s->mMaxDistance = std::max(mn, mx);
        settings = s;
        break;
    }
    case PhysicsJoint::Type::Point: {
        auto* s = new JPH::PointConstraintSettings();
        s->mPoint1 = s->mPoint2 = anchorJ;
        settings = s;
        break;
    }
    case PhysicsJoint::Type::Cone: {
        auto* s = new JPH::ConeConstraintSettings();
        s->mPoint1 = s->mPoint2 = anchorJ;
        s->mTwistAxis1 = s->mTwistAxis2 = toJolt(axis);
        s->mHalfConeAngle = glm::radians(std::clamp(j.coneAngle, 0.0f, 180.0f));
        settings = s;
        break;
    }
    }
    if (j.type == PhysicsJoint::Type::Hinge || j.type == PhysicsJoint::Type::Slider) {
        // Velocity motors work without a spring; keep the defaults Jolt validates.
        auto& motor = j.type == PhysicsJoint::Type::Hinge ? static_cast<JPH::HingeConstraintSettings&>(*settings).mMotorSettings
                                                           : static_cast<JPH::SliderConstraintSettings&>(*settings).mMotorSettings;
        motor.SetForceLimit(limitOrMax(j.motorForce));
        motor.SetTorqueLimit(limitOrMax(j.motorForce));
    }

    JPH::TwoBodyConstraint* constraint = bi.CreateConstraint(settings, other ? other->id : JPH::BodyID(), self->id);
    if (!constraint) return false;
    applyLimits(*constraint, j);
    system.AddConstraint(constraint);
    bi.ActivateConstraint(constraint);

    JointRecord& rec = joints[e];
    rec.constraint = constraint;
    rec.joint = j;
    rec.self = self->id;
    rec.other = other ? other->id : JPH::BodyID();
    rec.otherEntity = other ? j.other : kNullEntity;
    rec.localAnchor = localAnchor;
    rec.otherAnchor = other ? glm::inverse(otherRot) * (otherPoint - otherPos) : otherPoint;
    rec.localAxis = localAxis;
    rec.lastForce = 0.0f;
    if (other && !j.collideConnected) contacts.ignorePair(rec.self, rec.other, true);
    return true;
}

void PhysicsWorld::Impl::removeJoint(Entity e) {
    auto it = joints.find(e);
    if (it == joints.end()) return;
    JointRecord& rec = it->second;
    system.RemoveConstraint(rec.constraint);
    if (!rec.other.IsInvalid() && !rec.joint.collideConnected) contacts.ignorePair(rec.self, rec.other, false);
    // Let the freed bodies react (a broken rope drops what hangs on it).
    if (bodyInterface().IsAdded(rec.self)) bodyInterface().ActivateBody(rec.self);
    if (!rec.other.IsInvalid() && bodyInterface().IsAdded(rec.other)) bodyInterface().ActivateBody(rec.other);
    joints.erase(it);
}

void PhysicsWorld::Impl::removeJointsOf(Entity body) {
    if (joints.empty()) return;
    std::vector<Entity> doomed;
    for (const auto& [e, rec] : joints)
        if (e == body || rec.otherEntity == body) doomed.push_back(e);
    for (Entity e : doomed) removeJoint(e);
}

void PhysicsWorld::syncJoints(bool full) {
    if (!m_impl) return;
    Impl& im = *m_impl;
    auto view = m_world->registry().view<PhysicsJoint>();
    for (auto [e, j] : view.each()) {
        JointRecord* rec = im.findJoint(e);
        if (j.broken) {
            if (rec) im.removeJoint(e);
            continue;
        }
        if (rec) {
            if (!full || rec->joint == j) continue;
            if (structuralChange(rec->joint, j)) {
                im.removeJoint(e);
                rec = nullptr;
            } else {
                applyLimits(*rec->constraint, j);
                if (rec->joint.collideConnected != j.collideConnected && !rec->other.IsInvalid())
                    im.contacts.ignorePair(rec->self, rec->other, !j.collideConnected);
                rec->joint = j;
                im.bodyInterface().ActivateConstraint(rec->constraint);
                continue;
            }
        }
        im.createJoint(e, j, *m_world);
    }
}

void PhysicsWorld::checkJointBreaks(float dt) {
    Impl& im = *m_impl;
    if (im.joints.empty()) return;
    std::vector<std::pair<Entity, float>> broken;
    for (auto& [e, rec] : im.joints) {
        rec.lastForce = constraintForce(*rec.constraint, rec.joint.type, dt);
        if (rec.joint.breakForce > 0.0f && rec.lastForce > rec.joint.breakForce) broken.emplace_back(e, rec.lastForce);
    }
    std::sort(broken.begin(), broken.end(),
              [](const auto& x, const auto& y) { return static_cast<u32>(x.first) < static_cast<u32>(y.first); });
    for (const auto& [e, force] : broken) {
        JointBreakEvent ev;
        ev.entity = e;
        ev.other = im.joints[e].otherEntity;
        ev.force = force;
        im.removeJoint(e);
        if (PhysicsJoint* j = m_world->tryGet<PhysicsJoint>(e)) j->broken = true;
        m_jointBreaks.push_back(ev);
    }
}

bool PhysicsWorld::hasJoint(Entity e) const { return m_impl && m_impl->joints.count(e) != 0; }
size_t PhysicsWorld::jointCount() const { return m_impl ? m_impl->joints.size() : 0; }

float PhysicsWorld::jointForce(Entity e) const {
    if (!m_impl) return 0.0f;
    auto it = m_impl->joints.find(e);
    return it == m_impl->joints.end() ? 0.0f : it->second.lastForce;
}

float PhysicsWorld::jointPosition(Entity e) const {
    if (!m_impl) return 0.0f;
    auto it = m_impl->joints.find(e);
    if (it == m_impl->joints.end()) return 0.0f;
    const JointRecord& rec = it->second;
    if (rec.joint.type == PhysicsJoint::Type::Hinge)
        return glm::degrees(static_cast<const JPH::HingeConstraint&>(*rec.constraint).GetCurrentAngle());
    if (rec.joint.type == PhysicsJoint::Type::Slider)
        return static_cast<const JPH::SliderConstraint&>(*rec.constraint).GetCurrentPosition();
    return 0.0f;
}

} // namespace sd
