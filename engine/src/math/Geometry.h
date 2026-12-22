#pragma once
// Basic 3D shapes and overlap tests, enough for simple character-vs-level
// collision. A full physics engine (Jolt) can come later.
#include "math/Math.h"
#include <optional>

namespace sd {

struct AABB {
    vec3 min{0.0f};
    vec3 max{0.0f};

    static AABB fromCenterHalf(const vec3& c, const vec3& half) { return {c - half, c + half}; }
    vec3 center() const { return (min + max) * 0.5f; }
    vec3 halfExtents() const { return (max - min) * 0.5f; }
    bool contains(const vec3& p) const {
        return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y && p.z >= min.z && p.z <= max.z;
    }
    vec3 closestPoint(const vec3& p) const { return glm::clamp(p, min, max); }
};

struct Sphere {
    vec3 center{0.0f};
    float radius = 0.5f;
};

struct Ray {
    vec3 origin{0.0f};
    vec3 direction{0.0f, 0.0f, -1.0f}; // normalized
};

// Result of an overlap test: push `a` by `normal * depth` to separate it from `b`.
struct Contact {
    vec3 normal{0.0f};
    float depth = 0.0f;
};

namespace geom {

// The box around `b` moved by `m`.
AABB transformBounds(const AABB& b, const mat4& m);

inline bool overlaps(const AABB& a, const AABB& b) {
    return a.min.x <= b.max.x && a.max.x >= b.min.x && a.min.y <= b.max.y && a.max.y >= b.min.y &&
           a.min.z <= b.max.z && a.max.z >= b.min.z;
}

inline bool overlaps(const Sphere& a, const Sphere& b) {
    vec3 d = a.center - b.center;
    float r = a.radius + b.radius;
    return glm::dot(d, d) <= r * r;
}

inline bool overlaps(const Sphere& s, const AABB& b) {
    vec3 d = s.center - b.closestPoint(s.center);
    return glm::dot(d, d) <= s.radius * s.radius;
}

std::optional<Contact> contact(const Sphere& a, const Sphere& b);
std::optional<Contact> contact(const Sphere& s, const AABB& box);
std::optional<Contact> contact(const AABB& a, const AABB& b);

// Distance along the ray to the first hit, if any.
std::optional<float> raycast(const Ray& ray, const AABB& box);
std::optional<float> raycast(const Ray& ray, const Sphere& sphere);

// Remove the part of a velocity that pushes into a surface (for wall sliding).
inline vec3 slide(const vec3& velocity, const vec3& normal) {
    float into = glm::dot(velocity, normal);
    return into < 0.0f ? velocity - normal * into : velocity;
}

} // namespace geom
} // namespace sd
