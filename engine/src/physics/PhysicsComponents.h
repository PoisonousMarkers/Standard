#pragma once
// Rigid-body components. An entity with Transform + RigidBody + CollisionShape gets
// a physics body in its Scene's PhysicsWorld (see physics/PhysicsWorld.h):
//
//   Entity crate = world.create(Transform{{0, 5, 0}});
//   world.add<RigidBody>(crate);                              // dynamic, 1 kg
//   world.add<CollisionShape>(crate, CollisionShape::box(vec3(0.5f)));
//
// These are separate from Collider (scene/Components.h), which stays the simple
// axis-aligned shape used by World::raycast and FirstPersonController.
#include "core/Types.h"
#include "math/Math.h"
#include "scene/Components.h"
#include <memory>
#include <vector>

namespace sd {

struct MeshData;

struct RigidBody {
    // Static: never moves (level geometry). Dynamic: simulated; its Transform is
    // written by the physics step. Kinematic: moved by gameplay through its
    // Transform (or setLinearVelocity); pushes dynamic bodies but is not pushed.
    enum class Type { Static, Dynamic, Kinematic };
    Type type = Type::Dynamic;
    float mass = 1.0f;           // kg, Dynamic only. 0 = from the shape volume (1000 kg/m3)
    float friction = 0.5f;
    float restitution = 0.1f;    // bounciness, 0..1
    float linearDamping = 0.05f;
    float angularDamping = 0.05f;
    bool isSensor = false;       // reports contacts but collides with nothing (trigger volume)
    u32 layer = kLayerDefault;   // kLayer* bit(s) this body is on
    u32 collidesWith = kLayerAll; // two bodies collide when each one's layer is in the other's mask
    float gravityScale = 1.0f;   // 0 = floats
    bool continuous = false;     // swept collision for small fast bodies (bullets, thrown balls)
    bool allowSleep = true;      // resting bodies stop simulating until something touches them
    bool lockRotation = false;   // Dynamic only: never rotates (simple characters, sliding crates)

    static RigidBody fixed(u32 layer = kLayerDefault) {
        RigidBody rb;
        rb.type = Type::Static;
        rb.layer = layer;
        return rb;
    }
    static RigidBody dynamic(float mass = 1.0f) {
        RigidBody rb;
        rb.mass = mass;
        return rb;
    }
    static RigidBody kinematic() {
        RigidBody rb;
        rb.type = Type::Kinematic;
        return rb;
    }
    static RigidBody sensor(u32 layer = kLayerTrigger) {
        RigidBody rb;
        rb.type = Type::Static;
        rb.isSensor = true;
        rb.layer = layer;
        return rb;
    }

    friend bool operator==(const RigidBody&, const RigidBody&) = default;
};

// Points (and triangles) of a ConvexHull or Mesh shape. Shared, so many entities
// can use one copy; build it with CollisionShape::convexHull / CollisionShape::mesh.
struct CollisionGeometry {
    std::vector<vec3> points;
    std::vector<u32> indices; // triangle list (Mesh only)
};

// Shape of a RigidBody, in the entity's local space: it moves, rotates and scales
// with the Transform (a sphere or capsule uses the largest scale component).
struct CollisionShape {
    enum class Type { Box, Sphere, Capsule, ConvexHull, Mesh };
    Type type = Type::Box;
    vec3 halfExtents{0.5f}; // Box (0.5 matches primitives::cube() at scale 1)
    float radius = 0.5f;    // Sphere, Capsule
    float halfHeight = 0.5f; // Capsule: half the height of the cylinder part, along local Y
    vec3 offset{0.0f};      // local offset of the shape centre from the entity position
    std::shared_ptr<const CollisionGeometry> geometry; // ConvexHull, Mesh

    static CollisionShape box(const vec3& halfExtents);
    static CollisionShape sphere(float radius);
    // Upright capsule; total height = 2 * (halfHeight + radius).
    static CollisionShape capsule(float radius, float halfHeight);
    // Convex hull around the points / mesh vertices (any body type).
    static CollisionShape convexHull(std::vector<vec3> points);
    static CollisionShape convexHull(const MeshData& mesh);
    // Exact triangles, for Static (or Kinematic) level geometry. A Dynamic body
    // cannot use a triangle mesh: it falls back to the convex hull, with a warning.
    static CollisionShape mesh(const MeshData& mesh);

    friend bool operator==(const CollisionShape&, const CollisionShape&) = default;
};

} // namespace sd
