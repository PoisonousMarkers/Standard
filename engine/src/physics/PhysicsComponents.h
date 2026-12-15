#pragma once
// Rigid-body components. An entity with Transform + RigidBody + CollisionShape gets
// a physics body in its Scene's PhysicsWorld (see physics/PhysicsWorld.h):
//
//   Entity crate = world.create(Transform{{0, 5, 0}});
//   world.add<RigidBody>(crate);                              // dynamic, 1 kg
//   world.add<CollisionShape>(crate, CollisionShape::box(vec3(0.5f)));
//
// PhysicsJoint (below) connects two bodies. (Named so to stay apart from the
// skeleton Joint in animation/Skeleton.h.)
//
// These are separate from Collider (scene/Components.h), which stays the simple
// axis-aligned shape used by World::raycast and FirstPersonController.
#include "core/Types.h"
#include "math/Math.h"
#include "scene/Components.h"
#include "scene/World.h"
#include <memory>
#include <string>
#include <vector>

namespace sd {

struct MeshData;
class MeshLibrary;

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
    // HeightField only: heightSamples x heightSamples heights in metres, row by row along
    // +Z, heightCell apart, starting at the entity position; plus upright capsules standing
    // on it (tree trunks). Built by the Terrain component (terrain/Terrain.h).
    std::vector<float> heights;
    int heightSamples = 0;
    vec2 heightCell{1.0f};
    struct Capsule {
        vec3 base{0.0f}; // local position of the foot
        float radius = 0.3f;
        float height = 2.0f;
    };
    std::vector<Capsule> capsules;
    // Where the points came from, so scene files can save a reference and rebuild
    // them on load: "mesh:<MeshLibrary name>" or "model:<asset path of a .glb/.gltf>".
    // Empty for points built in code, which are not saved.
    std::string source;
};

// Shape of a RigidBody, in the entity's local space: it moves, rotates and scales
// with the Transform (a sphere or capsule uses the largest scale component).
struct CollisionShape {
    enum class Type { Box, Sphere, Capsule, ConvexHull, Mesh, HeightField };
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
    // A height field (CollisionGeometry::heights), for Static bodies: what a Terrain uses.
    // The entity's scale is ignored.
    static CollisionShape heightField(std::shared_ptr<const CollisionGeometry> geometry);

    // The same from a named mesh or a model file. These remember where the points
    // came from (CollisionGeometry::source), so the shape survives a scene save/load.
    //   CollisionShape::fromMesh(renderer.meshes(), "rock", CollisionShape::Type::ConvexHull)
    //   CollisionShape::fromModel("models/cave.glb", CollisionShape::Type::Mesh)
    // The library needs the CPU copy of a custom mesh (MeshLibrary::setData);
    // built-ins ("cube", "sphere", "plane") always work. A model's parts are merged
    // with their node transforms. On failure the shape has no geometry (a warning is
    // logged; the body falls back to a unit box).
    static CollisionShape fromMesh(MeshLibrary& library, const std::string& name, Type type = Type::ConvexHull);
    static CollisionShape fromModel(const std::string& assetPath, Type type = Type::ConvexHull);
    // Points for a source string ("mesh:<name>" / "model:<path>"); nullptr if it
    // can't be resolved. Results are shared while in use. `library` may be null
    // (then only built-in mesh names resolve).
    static std::shared_ptr<const CollisionGeometry> loadGeometry(const std::string& source, MeshLibrary* library);

    friend bool operator==(const CollisionShape&, const CollisionShape&) = default;
};

// A constraint between this entity's body and another entity's body, or the world
// when `other` is null. Built by the PhysicsWorld sync pass (like bodies) once both
// bodies exist, from their poses at that moment: that pose is the joint's rest
// position (angle 0 / slider position 0). Edits to the component rebuild it, motor
// edits apply in place; it goes away with the component or with either body.
// One PhysicsJoint per entity: chain entities (each link to the previous one) for more.
//
//   Entity door = ...;                                  // dynamic box, scaled 1 x 2 x 0.1
//   PhysicsJoint hinge = PhysicsJoint::hinge(kNullEntity, {-0.5f, 0, 0}, {0, 1, 0});
//   hinge.limited = true; hinge.minLimit = -100; hinge.maxLimit = 100;
//   world.add<PhysicsJoint>(door, hinge);
//
// Units: angles in degrees, distances in metres, motor speed in degrees/s (Hinge)
// or m/s (Slider), motor force in N m (Hinge) or N (Slider).
struct PhysicsJoint {
    enum class Type {
        Fixed,    // glued in the current relative pose
        Hinge,    // rotates around `axis` through `anchor` (doors, wheels, turntables)
        Slider,   // moves along `axis`, no rotation (drawers, pistons, lifts)
        Distance, // keeps the anchors between minDistance and maxDistance (ropes, springs)
        Point,    // ball socket at `anchor` (chains, ragdoll shoulders)
        Cone,     // ball socket whose `axis` may swing at most coneAngle away (ragdoll joints)
    };
    Type type = Type::Point;
    Entity other = kNullEntity; // the other body; null = fixed to the world
    vec3 anchor{0.0f};          // pivot in this entity's local space (scaled with it, like CollisionShape::offset)
    vec3 axis{0.0f, 1.0f, 0.0f}; // Hinge / Slider / Cone axis in this entity's local space
    // Hinge (degrees, min in [-180, 0], max in [0, 180]) and Slider (metres, min <= 0 <= max)
    // limits, relative to the rest pose.
    bool limited = false;
    float minLimit = -45.0f;
    float maxLimit = 45.0f;
    // Hinge / Slider motor: drives toward motorSpeed with at most motorForce (0 = unlimited).
    bool motor = false;
    float motorSpeed = 0.0f;
    float motorForce = 0.0f;
    // Distance only: the rope's other end, in the other entity's local space (scaled),
    // or a world-space point when `other` is null. Other types share `anchor`.
    vec3 otherAnchor{0.0f};
    // Distance: negative = the distance between the anchors when the joint is built.
    float minDistance = -1.0f;
    float maxDistance = -1.0f;
    float springFrequency = 0.0f; // Distance: > 0 makes the limits a spring (Hz)
    float springDamping = 0.5f;   // Distance spring damping ratio (0 = bouncy, 1 = critical)
    float coneAngle = 45.0f;      // Cone: largest swing of the axis, in degrees
    // Breakable joints: when the force holding the bodies together exceeds this many
    // newtons in a step, the joint is switched off, `broken` is set and a
    // JointBreakEvent is reported (PhysicsWorld::jointBreaks). 0 = unbreakable.
    float breakForce = 0.0f;
    bool broken = false;          // set by the physics; clear it to rejoin (from the current pose)
    bool collideConnected = false; // let the two bodies collide with each other

    static PhysicsJoint fixed(Entity other = kNullEntity) {
        PhysicsJoint j;
        j.type = Type::Fixed;
        j.other = other;
        return j;
    }
    static PhysicsJoint hinge(Entity other, const vec3& anchor, const vec3& axis) {
        PhysicsJoint j;
        j.type = Type::Hinge;
        j.other = other;
        j.anchor = anchor;
        j.axis = axis;
        return j;
    }
    static PhysicsJoint slider(Entity other, const vec3& axis) {
        PhysicsJoint j;
        j.type = Type::Slider;
        j.other = other;
        j.axis = axis;
        return j;
    }
    static PhysicsJoint point(Entity other, const vec3& anchor) {
        PhysicsJoint j;
        j.type = Type::Point;
        j.other = other;
        j.anchor = anchor;
        return j;
    }
    // Rope / spring from this entity's `anchor` to `otherAnchor` on the other body (or
    // to the world point `otherAnchor` when other is null). Min 0 and max L: a slack rope.
    static PhysicsJoint distance(Entity other, float minDistance = -1.0f, float maxDistance = -1.0f,
                                 const vec3& anchor = vec3(0.0f), const vec3& otherAnchor = vec3(0.0f)) {
        PhysicsJoint j;
        j.type = Type::Distance;
        j.other = other;
        j.anchor = anchor;
        j.otherAnchor = otherAnchor;
        j.minDistance = minDistance;
        j.maxDistance = maxDistance;
        return j;
    }
    static PhysicsJoint cone(Entity other, const vec3& anchor, const vec3& axis, float coneAngleDegrees) {
        PhysicsJoint j;
        j.type = Type::Cone;
        j.other = other;
        j.anchor = anchor;
        j.axis = axis;
        j.coneAngle = coneAngleDegrees;
        return j;
    }

    friend bool operator==(const PhysicsJoint&, const PhysicsJoint&) = default;
};

} // namespace sd
