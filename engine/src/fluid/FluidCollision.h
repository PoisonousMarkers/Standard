#pragma once
// What a liquid collides with: one FluidCollider per solid shape, as a signed distance
// (how far a point is from the surface, negative inside) with the surface normal there.
// The FluidSystem builds them from the scene's RigidBody + CollisionShape entities and
// Colliders each step; a FluidSolver used on its own takes any you make:
//
//   FluidCollider floor = FluidCollider::box({0, -0.5f, 0}, quat(1, 0, 0, 0), {5, 0.5f, 5});
//   FluidCollider tank = FluidCollider::container({{-1, 0, -1}, {1, 3, 1}});   // keeps the liquid in
//
// Box, sphere, capsule and convex hull are exact and solid all the way through. A
// triangle mesh is a one-sided shell: a particle up to FluidShapeData::thickness behind a
// triangle is pushed back out through its front, so level geometry needs outward-facing
// triangles (as the renderer does). A height field is solid below its surface.
#include "core/Types.h"
#include "math/Geometry.h"
#include "math/Math.h"
#include <memory>
#include <span>
#include <vector>

namespace sd {

// Geometry of a Hull, Mesh or HeightField collider, in the collider's local frame (already
// scaled). Shared between the colliders of every step; build it once.
struct FluidShapeData {
    // Hull: planes with outward normals; dot(n, p) + d is the distance of p from the plane.
    std::vector<vec4> planes;

    // Mesh: triangles and a bounding volume hierarchy over them.
    std::vector<vec3> vertices;
    std::vector<u32> indices;
    struct Node {
        AABB box;
        u32 left = 0;   // inner node: children left and left + 1. Leaf: first triangle
        u32 count = 0;  // 0 = inner node, else the number of triangles of the leaf
    };
    std::vector<Node> nodes;
    std::vector<u32> triangles; // triangle numbers in leaf order
    float thickness = 0.5f;     // metres behind a triangle that still count as inside

    // HeightField: samples x samples heights in metres, row by row along +Z, `cell` apart,
    // starting at the collider position.
    std::vector<float> heights;
    int samples = 0;
    vec2 cell{1.0f};

    AABB bounds{}; // local

    // Planes of the convex hull of a closed triangle list (three points per triangle,
    // counter-clockwise seen from outside): coplanar triangles share a plane.
    static std::shared_ptr<FluidShapeData> hull(std::span<const vec3> triangleList);
    // A triangle mesh (indices in threes into points).
    static std::shared_ptr<FluidShapeData> mesh(std::span<const vec3> points, std::span<const u32> indices);
    static std::shared_ptr<FluidShapeData> heightField(std::vector<float> heights, int samples, vec2 cell);

    // Mesh: the closest triangle point to p within maxDistance. False when there is none.
    bool closestTriangle(const vec3& p, float maxDistance, vec3& closest, vec3& triangleNormal) const;
    // HeightField: surface height and normal above / below (x, z); false outside the field.
    bool heightAt(float x, float z, float& height, vec3& normal) const;
};

struct FluidCollider {
    enum class Shape : u8 {
        Box,         // halfExtents
        Sphere,      // radius
        Capsule,     // radius, halfHeight of the cylinder part along local Y
        Hull,        // data->planes
        Mesh,        // data->vertices / indices
        HeightField, // data->heights
        Container,   // the inside of a box (halfExtents): keeps the liquid in
    };
    Shape shape = Shape::Box;
    vec3 position{0.0f};          // centre of the shape (corner of a height field), world space
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 halfExtents{0.5f};
    float radius = 0.5f;
    float halfHeight = 0.5f;
    std::shared_ptr<const FluidShapeData> data;

    // Motion: the liquid is carried along by moving colliders.
    vec3 linearVelocity{0.0f};
    vec3 angularVelocity{0.0f};   // radians per second, around `position`
    float friction = 0.5f;        // multiplied with the liquid's own friction
    // The liquid pushes back on dynamic colliders: the solver adds what it applied here.
    bool dynamic = false;
    vec3 impulse{0.0f};           // kg m/s
    vec3 angularImpulse{0.0f};    // kg m2/s, around `position`
    u32 user = 0;                 // the caller's tag (the FluidSystem stores the entity id)

    AABB bounds{};                // world space; set by the factories and updateBounds()

    static FluidCollider box(const vec3& centre, const quat& rotation, const vec3& halfExtents);
    static FluidCollider sphere(const vec3& centre, float radius);
    static FluidCollider capsule(const vec3& centre, const quat& rotation, float radius, float halfHeight);
    static FluidCollider hull(const vec3& position, const quat& rotation, std::shared_ptr<const FluidShapeData> data);
    static FluidCollider mesh(const vec3& position, const quat& rotation, std::shared_ptr<const FluidShapeData> data);
    static FluidCollider heightField(const vec3& corner, std::shared_ptr<const FluidShapeData> data);
    static FluidCollider container(const AABB& box);
    static FluidCollider container(const vec3& centre, const quat& rotation, const vec3& halfExtents);
    void updateBounds();

    // Signed distance of world point p from the surface (negative inside) and the surface
    // normal there, pointing away from the solid. False (outputs untouched) when p is
    // further than maxDistance outside.
    bool distance(const vec3& p, float maxDistance, float& outDistance, vec3& outNormal) const;
    // Velocity of the collider's material at world point p.
    vec3 velocityAt(const vec3& p) const { return linearVelocity + glm::cross(angularVelocity, p - position); }
};

} // namespace sd
