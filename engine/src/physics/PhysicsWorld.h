#pragma once
// Rigid-body physics (Jolt Physics behind our own types). Every Scene owns one:
//
//   World& w = world();
//   Entity floor = w.create(Transform{{0, -0.5f, 0}});
//   w.add<RigidBody>(floor, RigidBody::fixed());
//   w.add<CollisionShape>(floor, CollisionShape::box({20, 0.5f, 20}));
//   Entity ball = w.create(Transform{{0, 4, 0}});
//   w.add<RigidBody>(ball);                                    // dynamic, 1 kg
//   w.add<CollisionShape>(ball, CollisionShape::sphere(0.5f));
//   physics().addImpulse(ball, {2, 0, 0});
//
// How it runs: the Application calls step() once per fixed step, right after
// Scene::fixedUpdate and the scripts' fixedUpdate, so gameplay sets velocities and
// forces first. step()
//   1. creates a body for every entity that has Transform + RigidBody + CollisionShape
//      and none yet, and picks up edits to those components (a Transform changed by
//      gameplay teleports a Dynamic/Static body and sweeps a Kinematic one there),
//   2. simulates dt,
//   3. writes the new position and rotation into the Transform of every moving body,
//   4. delivers the contact events of this step (see contacts()).
// A body is removed as soon as its entity is destroyed or loses RigidBody or
// CollisionShape. Transforms are world space: don't give a physics entity a Parent.
//
// Nothing is allocated and no thread is started until the first body or
// CharacterController exists, so scenes without physics pay nothing.
// Call everything from the main thread.
#include "core/Types.h"
#include "math/Geometry.h"
#include "physics/PhysicsComponents.h"
#include "scene/World.h"
#include <functional>
#include <memory>
#include <vector>

namespace sd {

// Two bodies started (Begin) or stopped (End) touching. Sensors report the bodies
// that enter and leave them the same way.
struct ContactEvent {
    enum class Type { Begin, End };
    Type type = Type::Begin;
    Entity a = kNullEntity; // a has the smaller entity id, so a pair always comes in one order
    Entity b = kNullEntity;
    // Begin only:
    vec3 point{0.0f};  // world-space contact point
    vec3 normal{0.0f}; // points from a toward b
    float speed = 0.0f; // closing speed along the normal in m/s (impact strength)
};

class PhysicsWorld {
public:
    explicit PhysicsWorld(World& world);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    void setGravity(const vec3& g);
    const vec3& gravity() const { return m_gravity; } // default {0, -9.81, 0}

    // Advance the simulation by dt seconds (see the top of this file). The
    // Application does this for the active scene; call it yourself only for a
    // World you step by hand (tests, tools).
    void step(float dt);
    // Create the bodies of new entities now instead of at the next step().
    // Body control and raycast do this on their own when needed.
    void sync();

    // --- Queries ---
    // Nearest body hit within maxDistance whose layer intersects layerMask.
    // ray.direction must be normalized. Sensors are skipped unless includeSensors.
    // RayHit::normal is the surface normal at the hit point. A ray that starts
    // inside a box, sphere, capsule or hull hits it at distance 0.
    RayHit raycast(const Ray& ray, float maxDistance, u32 layerMask = kLayerAll, Entity ignore = kNullEntity,
                   bool includeSensors = false);

    // --- Contact events ---
    // Contacts are collected while step() simulates (on worker threads) and handed
    // over on the calling thread at the end of step(), in a deterministic order:
    // contacts() holds the events of the last step() until the next one, and the
    // callback, if set, is called once per event before step() returns. End events
    // may name an entity that has been destroyed: check World::valid.
    const std::vector<ContactEvent>& contacts() const { return m_contacts; }
    void setContactCallback(std::function<void(const ContactEvent&)> callback) { m_contactCallback = std::move(callback); }
    // True if the two entities' bodies are touching as of the last step().
    bool touching(Entity a, Entity b) const;

    // --- Body control (no-ops, or zero, when the entity has no body) ---
    bool hasBody(Entity e) const;
    // Continuous push in newtons, applied over the next step only: call it every fixedUpdate.
    void addForce(Entity e, const vec3& force);
    void addForceAt(Entity e, const vec3& force, const vec3& worldPoint);
    void addTorque(Entity e, const vec3& torque);
    // Instant change of momentum in kg m/s (a kick, a jump, an explosion).
    void addImpulse(Entity e, const vec3& impulse);
    void addImpulseAt(Entity e, const vec3& impulse, const vec3& worldPoint);
    void addAngularImpulse(Entity e, const vec3& impulse);
    void setLinearVelocity(Entity e, const vec3& v);
    vec3 linearVelocity(Entity e) const;
    void setAngularVelocity(Entity e, const vec3& radiansPerSecond);
    vec3 angularVelocity(Entity e) const;
    // Move a body (any type) now, without sweeping or interpolation; scale is applied
    // to the Transform too. Velocity is kept: zero it yourself for a full reset.
    void teleport(Entity e, const Transform& t);
    // A resting body sleeps until touched; wake it after changing the world around it.
    void wake(Entity e);
    bool sleeping(Entity e) const;

    // --- Stats ---
    size_t bodyCount() const;       // bodies made from entities
    size_t activeBodyCount() const; // of which awake
    float lastStepMs() const { return m_lastStepMs; } // wall time of the last step()

    World& world() { return *m_world; }

    struct Impl; // Jolt state, private to the engine
private:
    friend class CharacterController;
    Impl& impl();                       // creates the Jolt world on first use
    std::shared_ptr<Impl> sharedImpl(); // keeps it alive for a CharacterController
    void syncBodies(float dt, bool full);
    void onComponentAdded(entt::registry& registry, entt::entity e);
    void onComponentRemoved(entt::registry& registry, entt::entity e);

    World* m_world;
    std::shared_ptr<Impl> m_impl;
    vec3 m_gravity{0.0f, -9.81f, 0.0f};
    std::vector<ContactEvent> m_contacts;
    std::function<void(const ContactEvent&)> m_contactCallback;
    float m_lastStepMs = 0.0f;
    bool m_dirty = false; // an entity gained RigidBody or CollisionShape since the last sync
};

} // namespace sd
