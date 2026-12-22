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
// CollisionShape. PhysicsJoint components are built by the same pass, after the bodies.
//
// Parents: a Static or Kinematic body may sit under a Parent; its body follows the
// entity's world transform (computed from the hierarchy), so a kinematic platform
// carries its children and a static prop placed under a group stays where it is
// drawn. A Dynamic body is simulated in world space, so a Dynamic entity that has a
// Parent is detached from it (keeping its world pose) when its body is built, with a
// warning. Poses are never written back into a parented entity's Transform.
//
// Nothing is allocated and no thread is started until the first body or
// CharacterController exists, so scenes without physics pay nothing.
// Call everything from the main thread.
#include "core/Types.h"
#include "math/Geometry.h"
#include "physics/PhysicsComponents.h"
#include "render/DebugLine.h"
#include "scene/World.h"
#include <array>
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

// A PhysicsJoint broke this step (its force went over breakForce).
struct JointBreakEvent {
    Entity entity = kNullEntity; // the entity with the PhysicsJoint
    Entity other = kNullEntity;  // the other body, or null for the world
    float force = 0.0f;          // newtons, the force that broke it
};

class Renderer;

class PhysicsWorld {
public:
    explicit PhysicsWorld(World& world);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    void setGravity(const vec3& g);
    const vec3& gravity() const { return m_gravity; } // default {0, -9.81, 0}
    // Which layers meet at all, on top of each body's own layer / collidesWith masks:
    // bit j of matrix[i] lets bodies on layer bit i collide with bodies on layer bit j
    // (keep it symmetric). Default: everything. Project settings set it (ProjectSettings.h).
    void setLayerCollisionMatrix(const std::array<u32, 32>& matrix);
    const std::array<u32, 32>& layerCollisionMatrix() const { return m_layerMatrix; }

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
    // Every body the ray passes into, nearest first, one hit per body.
    std::vector<RayHit> raycastAll(const Ray& ray, float maxDistance, u32 layerMask = kLayerAll,
                                   Entity ignore = kNullEntity, bool includeSensors = false);

    // Shape casts: sweep a shape from `origin` along the normalized `direction` and
    // return the first body it touches (RayHit::distance is how far the shape's centre
    // got, point/normal are the contact on that body). A shape that already overlaps
    // something at the start hits it at distance 0. Filters as raycast.
    RayHit sphereCast(const vec3& origin, float radius, const vec3& direction, float maxDistance,
                      u32 layerMask = kLayerAll, Entity ignore = kNullEntity, bool includeSensors = false);
    RayHit boxCast(const vec3& origin, const vec3& halfExtents, const quat& rotation, const vec3& direction,
                   float maxDistance, u32 layerMask = kLayerAll, Entity ignore = kNullEntity, bool includeSensors = false);
    // Capsule along its local Y (like CollisionShape::capsule), rotated by `rotation`.
    RayHit capsuleCast(const vec3& origin, float radius, float halfHeight, const quat& rotation, const vec3& direction,
                       float maxDistance, u32 layerMask = kLayerAll, Entity ignore = kNullEntity,
                       bool includeSensors = false);

    // Overlap queries: every entity whose body touches the shape, sorted by entity id.
    // Unlike the casts these include sensors by default (pass false to skip them).
    std::vector<Entity> overlapSphere(const vec3& centre, float radius, u32 layerMask = kLayerAll,
                                      bool includeSensors = true);
    std::vector<Entity> overlapBox(const vec3& centre, const vec3& halfExtents, const quat& rotation = quat(1, 0, 0, 0),
                                   u32 layerMask = kLayerAll, bool includeSensors = true);

    // --- Joints (PhysicsJoint components) ---
    // Joints that broke in the last step(), and an optional callback called once per
    // break before step() returns (after the contact callback).
    const std::vector<JointBreakEvent>& jointBreaks() const { return m_jointBreaks; }
    void setJointBreakCallback(std::function<void(const JointBreakEvent&)> callback) { m_breakCallback = std::move(callback); }
    bool hasJoint(Entity e) const; // the entity's PhysicsJoint is built and active
    size_t jointCount() const;
    // Force (N) the joint applied to hold its bodies together in the last step.
    float jointForce(Entity e) const;
    // Current hinge angle (degrees) or slider position (metres) from the rest pose; 0 otherwise.
    float jointPosition(Entity e) const;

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
    // Put a body to sleep now (save games restore sleeping bodies this way).
    void sleep(Entity e);
    bool sleeping(Entity e) const;

    // --- Geometry (navmesh building, tools) ---
    // World-space triangles of the entity's body shape, three points per triangle,
    // counter-clockwise seen from outside (spheres and capsules are tessellated).
    // Appends to `out`; false (nothing added) when the entity has no body. With `area`, big
    // shapes (terrain, meshes) may leave out triangles that don't touch it.
    bool bodyTriangles(Entity e, std::vector<vec3>& out, const AABB* area = nullptr) const;
    // World-space bounds of the entity's body; an empty box at the origin without one.
    AABB bodyBounds(Entity e) const;
    // Changes whenever a static body is added, removed, moved or given other settings, so
    // whoever keeps something derived from them can tell that there is nothing to do.
    u64 staticsRevision() const;

    // --- Debug drawing ---
    // When on, the Application draws every body as wireframe (grey static, green
    // awake dynamic, blue sleeping, yellow kinematic, purple sensor), the contact
    // points of the last step (red) and joint frames (orange anchors, cyan axes) with
    // Renderer::drawLines after the scene. The editor can flip it the same way.
    void setDebugDraw(bool on) { m_debugDraw = on; }
    bool debugDraw() const { return m_debugDraw; }
    // The line list for the current state (also usable without a Renderer).
    void debugLines(std::vector<DebugLine>& out) const;
    // Adds debugLines() to the renderer's line batch (between beginFrame and endFrame).
    void drawDebug(Renderer& renderer) const;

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
    void onJointRemoved(entt::registry& registry, entt::entity e);
    void syncJoints(bool full);
    void checkJointBreaks(float dt);
    // World pose a body follows: the Transform itself, or for an entity with a Parent
    // the pose from the hierarchy (then *parented is set).
    Transform bodyTransform(Entity e, const Transform& local, bool* parented = nullptr) const;

    World* m_world;
    std::shared_ptr<Impl> m_impl;
    vec3 m_gravity{0.0f, -9.81f, 0.0f};
    std::array<u32, 32> m_layerMatrix = [] {
        std::array<u32, 32> m{};
        m.fill(~0u);
        return m;
    }();
    std::vector<ContactEvent> m_contacts;
    std::function<void(const ContactEvent&)> m_contactCallback;
    std::vector<JointBreakEvent> m_jointBreaks;
    std::function<void(const JointBreakEvent&)> m_breakCallback;
    bool m_debugDraw = false;
    float m_lastStepMs = 0.0f;
    bool m_dirty = false; // an entity gained RigidBody or CollisionShape since the last sync
};

} // namespace sd
