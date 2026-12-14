#include "physics/CharacterController.h"
#include "physics/JoltInternal.h"

#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <algorithm>

namespace sd {

using namespace jolt;

namespace {

// Bodies the character collides with, by kLayer* bits (it never blocks on sensors).
class CharacterBodyFilter final : public JPH::BodyFilter {
public:
    CharacterBodyFilter(u32 layer, u32 mask) : m_layer(layer), m_mask(mask) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        const JPH::CollisionGroup& group = body.GetCollisionGroup();
        return (group.GetGroupID() & m_mask) != 0 && (group.GetSubGroupID() & m_layer) != 0;
    }

private:
    u32 m_layer;
    u32 m_mask;
};

} // namespace

struct CharacterController::State {
    std::shared_ptr<PhysicsWorld::Impl> physics; // keeps the Jolt world alive for the character
    JPH::Ref<JPH::CharacterVirtual> character;
};

CharacterController::CharacterController(PhysicsWorld& physics, const vec3& feet, const CharacterSettings& settings)
    : m_settings(settings), m_state(std::make_unique<State>()), m_prevFeet(feet) {
    m_state->physics = physics.sharedImpl();
    PhysicsWorld::Impl& im = *m_state->physics;

    // A capsule standing on the character position (the feet).
    const float radius = std::max(m_settings.radius, 0.05f);
    const float halfHeight = std::max(0.5f * m_settings.height - radius, 0.0f);
    JPH::RefConst<JPH::Shape> capsule;
    if (halfHeight > 1.0e-3f) capsule = new JPH::CapsuleShape(halfHeight, radius);
    else capsule = new JPH::SphereShape(radius);
    JPH::RefConst<JPH::Shape> shape =
        new JPH::RotatedTranslatedShape(JPH::Vec3(0.0f, halfHeight + radius, 0.0f), JPH::Quat::sIdentity(), capsule);

    JPH::CharacterVirtualSettings cs;
    cs.SetEmbedded();
    cs.mShape = shape;
    cs.mMaxSlopeAngle = math::radians(m_settings.maxSlopeDegrees);
    cs.mMass = m_settings.mass;
    cs.mMaxStrength = m_settings.pushForce;
    // Only contacts on the lower half-sphere count as ground.
    cs.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -radius);
    // A kinematic body that follows the character, so dynamic bodies bounce off it
    // and (with settings.entity) rays and sensors can see it.
    cs.mInnerBodyShape = shape;
    cs.mInnerBodyLayer = kMovingLayer;

    m_state->character = new JPH::CharacterVirtual(&cs, toJolt(feet), JPH::Quat::sIdentity(), toUserData(m_settings.entity),
                                                   &im.system);
    const JPH::BodyID inner = m_state->character->GetInnerBodyID();
    if (!inner.IsInvalid()) im.bodyInterface().SetCollisionGroup(inner, im.group(m_settings.layer, m_settings.collidesWith));
}

CharacterController::~CharacterController() = default;

void CharacterController::fixedUpdate(const vec3& moveVelocity, bool jump, float dt) {
    if (!(dt > 0.0f)) return;
    PhysicsWorld::Impl& im = *m_state->physics;
    JPH::CharacterVirtual& ch = *m_state->character;
    m_prevFeet = feet();

    ch.UpdateGroundVelocity();
    const vec3 current = fromJolt(ch.GetLinearVelocity());
    const vec3 ground = fromJolt(ch.GetGroundVelocity());
    const vec3 gravity = fromJolt(im.system.GetGravity()) * m_settings.gravityScale;
    const bool grounded = ch.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    // Standing (not already moving up and away, e.g. just after a jump).
    const bool standing = grounded && (current.y - ground.y) < 0.1f;

    // Horizontal: steer toward the wanted velocity, relative to the ground we stand on.
    const vec3 base = standing ? vec3(ground.x, 0.0f, ground.z) : vec3(0.0f);
    const vec3 horizontal = vec3(current.x, 0.0f, current.z) - base;
    const vec3 target(moveVelocity.x, 0.0f, moveVelocity.z);
    const float sharpness = m_settings.acceleration * (standing ? 1.0f : m_settings.airControl);
    vec3 velocity = base + math::damp(horizontal, target, sharpness, dt);

    // Vertical: ride the ground, or keep falling / rising.
    if (standing) {
        velocity.y = ground.y;
        if (jump) velocity.y += m_settings.jumpSpeed;
    } else {
        velocity.y = current.y;
    }
    velocity += gravity * dt;
    ch.SetLinearVelocity(toJolt(velocity));

    JPH::CharacterVirtual::ExtendedUpdateSettings update;
    update.mWalkStairsStepUp = JPH::Vec3(0.0f, std::max(m_settings.stepHeight, 0.0f), 0.0f);
    update.mStickToFloorStepDown = JPH::Vec3(0.0f, -std::max(m_settings.stepHeight, 0.1f), 0.0f);
    const CharacterBodyFilter bodyFilter(m_settings.layer, m_settings.collidesWith);
    const float beforeY = ch.GetPosition().GetY();
    ch.ExtendedUpdate(dt, toJolt(gravity), update, {}, {}, bodyFilter, {}, im.tempAllocator);

    // Bumped a ceiling: stop rising instead of hanging there until gravity wins.
    const float risen = (ch.GetPosition().GetY() - beforeY) / dt;
    if (velocity.y > 0.0f && risen < velocity.y - 0.5f) {
        velocity.y = std::max(risen, 0.0f);
        ch.SetLinearVelocity(toJolt(velocity));
    }
}

void CharacterController::setFeet(const vec3& feet) {
    PhysicsWorld::Impl& im = *m_state->physics;
    m_state->character->SetPosition(toJolt(feet));
    const CharacterBodyFilter bodyFilter(m_settings.layer, m_settings.collidesWith);
    m_state->character->RefreshContacts({}, {}, bodyFilter, {}, im.tempAllocator);
    m_prevFeet = feet;
}

vec3 CharacterController::feet() const { return fromJolt(JPH::Vec3(m_state->character->GetPosition())); }

vec3 CharacterController::interpolatedFeet(float alpha) const { return math::lerp(m_prevFeet, feet(), alpha); }

vec3 CharacterController::velocity() const { return fromJolt(m_state->character->GetLinearVelocity()); }

void CharacterController::setVelocity(const vec3& v) { m_state->character->SetLinearVelocity(toJolt(v)); }

bool CharacterController::onGround() const {
    return m_state->character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

vec3 CharacterController::groundNormal() const {
    return m_state->character->IsSupported() ? fromJolt(m_state->character->GetGroundNormal()) : vec3(0.0f);
}

Entity CharacterController::groundEntity() const {
    return m_state->character->IsSupported() ? toEntity(m_state->character->GetGroundUserData()) : kNullEntity;
}

} // namespace sd
