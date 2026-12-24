#include "math/Geometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sd::geom {

AABB transformBounds(const AABB& b, const mat4& m) {
    const vec3 c = vec3(m * vec4(b.center(), 1.0f));
    const vec3 e = b.halfExtents();
    vec3 r{0.0f};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r[i] += std::abs(m[j][i]) * e[j];
    return {c - r, c + r};
}

std::optional<Contact> contact(const Sphere& a, const Sphere& b) {
    vec3 d = a.center - b.center;
    float dist2 = glm::dot(d, d);
    float r = a.radius + b.radius;
    if (dist2 > r * r) return std::nullopt;
    float dist = std::sqrt(dist2);
    vec3 n = dist > 1e-6f ? d / dist : vec3(0.0f, 1.0f, 0.0f);
    return Contact{n, r - dist};
}

std::optional<Contact> contact(const Sphere& s, const AABB& box) {
    vec3 closest = box.closestPoint(s.center);
    vec3 d = s.center - closest;
    float dist2 = glm::dot(d, d);
    if (dist2 > s.radius * s.radius) return std::nullopt;

    if (dist2 > 1e-12f) {
        float dist = std::sqrt(dist2);
        return Contact{d / dist, s.radius - dist};
    }

    // Sphere center is inside the box: push out along the axis of least penetration.
    vec3 toMin = s.center - box.min;
    vec3 toMax = box.max - s.center;
    float best = toMin.x;
    vec3 n{-1, 0, 0};
    auto consider = [&](float v, vec3 axis) {
        if (v < best) {
            best = v;
            n = axis;
        }
    };
    consider(toMax.x, {1, 0, 0});
    consider(toMin.y, {0, -1, 0});
    consider(toMax.y, {0, 1, 0});
    consider(toMin.z, {0, 0, -1});
    consider(toMax.z, {0, 0, 1});
    return Contact{n, best + s.radius};
}

std::optional<Contact> contact(const AABB& a, const AABB& b) {
    if (!overlaps(a, b)) return std::nullopt;
    vec3 overlapMin = glm::min(a.max, b.max) - glm::max(a.min, b.min);
    vec3 dir = a.center() - b.center();
    Contact c;
    if (overlapMin.x <= overlapMin.y && overlapMin.x <= overlapMin.z) {
        c.normal = {dir.x < 0 ? -1.0f : 1.0f, 0, 0};
        c.depth = overlapMin.x;
    } else if (overlapMin.y <= overlapMin.z) {
        c.normal = {0, dir.y < 0 ? -1.0f : 1.0f, 0};
        c.depth = overlapMin.y;
    } else {
        c.normal = {0, 0, dir.z < 0 ? -1.0f : 1.0f};
        c.depth = overlapMin.z;
    }
    return c;
}

std::optional<float> raycast(const Ray& ray, const AABB& box) {
    float tmin = 0.0f;
    float tmax = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < 1e-8f) {
            if (ray.origin[i] < box.min[i] || ray.origin[i] > box.max[i]) return std::nullopt;
            continue;
        }
        float inv = 1.0f / ray.direction[i];
        float t1 = (box.min[i] - ray.origin[i]) * inv;
        float t2 = (box.max[i] - ray.origin[i]) * inv;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return std::nullopt;
    }
    return tmin;
}

std::optional<float> raycast(const Ray& ray, const Sphere& sphere) {
    vec3 m = ray.origin - sphere.center;
    float b = glm::dot(m, ray.direction);
    float c = glm::dot(m, m) - sphere.radius * sphere.radius;
    if (c > 0.0f && b > 0.0f) return std::nullopt;
    float disc = b * b - c;
    if (disc < 0.0f) return std::nullopt;
    float t = -b - std::sqrt(disc);
    return t < 0.0f ? 0.0f : t;
}

} // namespace sd::geom
