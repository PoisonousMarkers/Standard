#include "fluid/FluidCollision.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sd {

namespace {

vec3 closestOnTriangle(const vec3& p, const vec3& a, const vec3& b, const vec3& c) {
    // Ericson, Real-Time Collision Detection 5.1.5.
    const vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return a + ab * (d1 / (d1 - d3));
    const vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float denom = 1.0f / (va + vb + vc);
    return a + ab * (vb * denom) + ac * (vc * denom);
}

float distanceSquared(const AABB& box, const vec3& p) {
    const vec3 q = glm::clamp(p, box.min, box.max) - p;
    return glm::dot(q, q);
}

AABB rotatedBounds(const vec3& centre, const quat& rotation, const vec3& half) {
    const mat3 m = glm::mat3_cast(rotation);
    const vec3 e{std::abs(m[0][0]) * half.x + std::abs(m[1][0]) * half.y + std::abs(m[2][0]) * half.z,
                 std::abs(m[0][1]) * half.x + std::abs(m[1][1]) * half.y + std::abs(m[2][1]) * half.z,
                 std::abs(m[0][2]) * half.x + std::abs(m[1][2]) * half.y + std::abs(m[2][2]) * half.z};
    return AABB{centre - e, centre + e};
}

struct BuildTriangle {
    AABB box;
    vec3 centre;
    u32 index;
};

void buildNode(std::vector<FluidShapeData::Node>& nodes, std::vector<BuildTriangle>& tris, u32 self, u32 first, u32 count) {
    AABB box{vec3(std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::lowest())};
    AABB centres = box;
    for (u32 i = first; i < first + count; ++i) {
        box.min = glm::min(box.min, tris[i].box.min);
        box.max = glm::max(box.max, tris[i].box.max);
        centres.min = glm::min(centres.min, tris[i].centre);
        centres.max = glm::max(centres.max, tris[i].centre);
    }
    nodes[self].box = box;
    const vec3 extent = centres.max - centres.min;
    const int axis = extent.x >= extent.y && extent.x >= extent.z ? 0 : (extent.y >= extent.z ? 1 : 2);
    if (count <= 4 || extent[axis] <= 1e-6f) {
        nodes[self].left = first;
        nodes[self].count = count;
        return;
    }
    const u32 mid = first + count / 2;
    std::nth_element(tris.begin() + first, tris.begin() + mid, tris.begin() + first + count,
                     [axis](const BuildTriangle& a, const BuildTriangle& b) { return a.centre[axis] < b.centre[axis]; });
    const u32 left = static_cast<u32>(nodes.size()); // the two children sit next to each other
    nodes.emplace_back();
    nodes.emplace_back();
    nodes[self].left = left;
    nodes[self].count = 0;
    buildNode(nodes, tris, left, first, mid - first);
    buildNode(nodes, tris, left + 1, mid, first + count - mid);
}

} // namespace

std::shared_ptr<FluidShapeData> FluidShapeData::hull(std::span<const vec3> t) {
    auto data = std::make_shared<FluidShapeData>();
    data->bounds = AABB{vec3(std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::lowest())};
    for (size_t i = 0; i + 2 < t.size(); i += 3) {
        for (int k = 0; k < 3; ++k) {
            data->bounds.min = glm::min(data->bounds.min, t[i + k]);
            data->bounds.max = glm::max(data->bounds.max, t[i + k]);
        }
        vec3 n = glm::cross(t[i + 1] - t[i], t[i + 2] - t[i]);
        const float len = glm::length(n);
        if (len < 1e-10f) continue;
        n /= len;
        const float d = -glm::dot(n, t[i]);
        bool known = false;
        for (const vec4& p : data->planes)
            if (glm::dot(vec3(p), n) > 0.9995f && std::abs(p.w - d) < 1e-3f) {
                known = true;
                break;
            }
        if (!known) data->planes.push_back(vec4(n, d));
    }
    if (data->planes.empty()) data->bounds = AABB{};
    return data;
}

std::shared_ptr<FluidShapeData> FluidShapeData::mesh(std::span<const vec3> points, std::span<const u32> indices) {
    auto data = std::make_shared<FluidShapeData>();
    data->vertices.assign(points.begin(), points.end());
    std::vector<BuildTriangle> tris;
    tris.reserve(indices.size() / 3);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const u32 ia = indices[i], ib = indices[i + 1], ic = indices[i + 2];
        if (ia >= points.size() || ib >= points.size() || ic >= points.size()) continue;
        const vec3& a = points[ia];
        const vec3& b = points[ib];
        const vec3& c = points[ic];
        if (glm::length(glm::cross(b - a, c - a)) < 1e-10f) continue; // degenerate
        BuildTriangle t;
        t.box = AABB{glm::min(a, glm::min(b, c)), glm::max(a, glm::max(b, c))};
        t.centre = (a + b + c) / 3.0f;
        t.index = static_cast<u32>(data->indices.size() / 3);
        data->indices.insert(data->indices.end(), {ia, ib, ic});
        tris.push_back(t);
    }
    if (tris.empty()) return data;
    data->nodes.emplace_back();
    buildNode(data->nodes, tris, 0, 0, static_cast<u32>(tris.size()));
    data->triangles.reserve(tris.size());
    for (const BuildTriangle& t : tris) data->triangles.push_back(t.index);
    data->bounds = data->nodes[0].box;
    return data;
}

std::shared_ptr<FluidShapeData> FluidShapeData::heightField(std::vector<float> heights, int samples, vec2 cell) {
    auto data = std::make_shared<FluidShapeData>();
    if (samples < 2 || heights.size() < static_cast<size_t>(samples) * static_cast<size_t>(samples)) return data;
    data->heights = std::move(heights);
    data->samples = samples;
    data->cell = glm::max(cell, vec2(1e-4f));
    float lo = std::numeric_limits<float>::max(), hi = std::numeric_limits<float>::lowest();
    for (float h : data->heights) {
        lo = std::min(lo, h);
        hi = std::max(hi, h);
    }
    const float span = static_cast<float>(samples - 1);
    data->bounds = AABB{{0.0f, lo, 0.0f}, {span * data->cell.x, hi, span * data->cell.y}};
    return data;
}

bool FluidShapeData::closestTriangle(const vec3& p, float maxDistance, vec3& closest, vec3& triangleNormal) const {
    if (nodes.empty()) return false;
    float best = maxDistance * maxDistance;
    bool found = false;
    u32 stack[64];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node& node = nodes[stack[--top]];
        if (distanceSquared(node.box, p) > best) continue;
        if (node.count > 0) {
            for (u32 i = node.left; i < node.left + node.count; ++i) {
                const u32 t = triangles[i] * 3;
                const vec3& a = vertices[indices[t]];
                const vec3& b = vertices[indices[t + 1]];
                const vec3& c = vertices[indices[t + 2]];
                const vec3 q = closestOnTriangle(p, a, b, c);
                const vec3 d = p - q;
                const float d2 = glm::dot(d, d);
                if (d2 <= best) {
                    best = d2;
                    closest = q;
                    triangleNormal = glm::normalize(glm::cross(b - a, c - a));
                    found = true;
                }
            }
        } else if (top + 2 <= 64) {
            // Nearer child last, so it is popped first and tightens `best` sooner.
            const float dl = distanceSquared(nodes[node.left].box, p);
            const float dr = distanceSquared(nodes[node.left + 1].box, p);
            if (dl < dr) {
                stack[top++] = node.left + 1;
                stack[top++] = node.left;
            } else {
                stack[top++] = node.left;
                stack[top++] = node.left + 1;
            }
        }
    }
    return found;
}

bool FluidShapeData::heightAt(float x, float z, float& height, vec3& normal) const {
    if (samples < 2) return false;
    const float fx = x / cell.x, fz = z / cell.y;
    const float last = static_cast<float>(samples - 1);
    if (fx < 0.0f || fz < 0.0f || fx > last || fz > last) return false;
    const int ix = std::min(static_cast<int>(fx), samples - 2);
    const int iz = std::min(static_cast<int>(fz), samples - 2);
    const float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
    const size_t row = static_cast<size_t>(iz) * static_cast<size_t>(samples) + static_cast<size_t>(ix);
    const float h00 = heights[row], h10 = heights[row + 1];
    const float h01 = heights[row + static_cast<size_t>(samples)], h11 = heights[row + static_cast<size_t>(samples) + 1];
    const float hx0 = h00 + (h10 - h00) * tx, hx1 = h01 + (h11 - h01) * tx;
    height = hx0 + (hx1 - hx0) * tz;
    const float dhdx = ((h10 - h00) * (1.0f - tz) + (h11 - h01) * tz) / cell.x;
    const float dhdz = (hx1 - hx0) / cell.y;
    normal = glm::normalize(vec3(-dhdx, 1.0f, -dhdz));
    return true;
}

FluidCollider FluidCollider::box(const vec3& centre, const quat& rotation, const vec3& halfExtents) {
    FluidCollider c;
    c.shape = Shape::Box;
    c.position = centre;
    c.rotation = rotation;
    c.halfExtents = glm::max(halfExtents, vec3(1e-4f));
    c.updateBounds();
    return c;
}

FluidCollider FluidCollider::sphere(const vec3& centre, float radius) {
    FluidCollider c;
    c.shape = Shape::Sphere;
    c.position = centre;
    c.radius = std::max(radius, 1e-4f);
    c.updateBounds();
    return c;
}

FluidCollider FluidCollider::capsule(const vec3& centre, const quat& rotation, float radius, float halfHeight) {
    FluidCollider c;
    c.shape = Shape::Capsule;
    c.position = centre;
    c.rotation = rotation;
    c.radius = std::max(radius, 1e-4f);
    c.halfHeight = std::max(halfHeight, 0.0f);
    c.updateBounds();
    return c;
}

FluidCollider FluidCollider::hull(const vec3& position, const quat& rotation, std::shared_ptr<const FluidShapeData> data) {
    FluidCollider c;
    c.shape = Shape::Hull;
    c.position = position;
    c.rotation = rotation;
    c.data = std::move(data);
    c.updateBounds();
    return c;
}

FluidCollider FluidCollider::mesh(const vec3& position, const quat& rotation, std::shared_ptr<const FluidShapeData> data) {
    FluidCollider c;
    c.shape = Shape::Mesh;
    c.position = position;
    c.rotation = rotation;
    c.data = std::move(data);
    c.updateBounds();
    return c;
}

FluidCollider FluidCollider::heightField(const vec3& corner, std::shared_ptr<const FluidShapeData> data) {
    FluidCollider c;
    c.shape = Shape::HeightField;
    c.position = corner;
    c.data = std::move(data);
    c.updateBounds();
    return c;
}

FluidCollider FluidCollider::container(const AABB& box) {
    return container((box.min + box.max) * 0.5f, quat(1.0f, 0.0f, 0.0f, 0.0f), (box.max - box.min) * 0.5f);
}

FluidCollider FluidCollider::container(const vec3& centre, const quat& rotation, const vec3& halfExtents) {
    FluidCollider c;
    c.shape = Shape::Container;
    c.position = centre;
    c.rotation = rotation;
    c.halfExtents = glm::max(halfExtents, vec3(1e-4f));
    c.updateBounds();
    return c;
}

void FluidCollider::updateBounds() {
    switch (shape) {
    case Shape::Box: bounds = rotatedBounds(position, rotation, halfExtents); break;
    case Shape::Sphere: bounds = AABB{position - vec3(radius), position + vec3(radius)}; break;
    case Shape::Capsule: bounds = rotatedBounds(position, rotation, vec3(radius, halfHeight + radius, radius)); break;
    case Shape::Hull:
    case Shape::Mesh:
        if (data) {
            const vec3 half = (data->bounds.max - data->bounds.min) * 0.5f;
            const vec3 centre = (data->bounds.max + data->bounds.min) * 0.5f;
            bounds = rotatedBounds(position + rotation * centre, rotation, half);
            if (shape == Shape::Mesh) { // the shell is solid `thickness` deep
                bounds.min -= vec3(data->thickness);
                bounds.max += vec3(data->thickness);
            }
        } else {
            bounds = AABB{position, position};
        }
        break;
    case Shape::HeightField:
        if (data) {
            bounds = AABB{position + data->bounds.min, position + data->bounds.max};
            bounds.min.y = -std::numeric_limits<float>::max(); // solid all the way down
        } else {
            bounds = AABB{position, position};
        }
        break;
    case Shape::Container:
        // Everything is "near" a container: its walls are checked for every particle.
        bounds = AABB{vec3(-std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::max())};
        break;
    }
}

bool FluidCollider::distance(const vec3& p, float maxDistance, float& outDistance, vec3& outNormal) const {
    switch (shape) {
    case Shape::Sphere: {
        const vec3 d = p - position;
        const float len = glm::length(d);
        const float dist = len - radius;
        if (dist > maxDistance) return false;
        outDistance = dist;
        outNormal = len > 1e-6f ? d / len : vec3(0.0f, 1.0f, 0.0f);
        return true;
    }
    case Shape::Capsule: {
        const vec3 local = glm::conjugate(rotation) * (p - position);
        const vec3 onAxis{0.0f, std::clamp(local.y, -halfHeight, halfHeight), 0.0f};
        const vec3 d = local - onAxis;
        const float len = glm::length(d);
        const float dist = len - radius;
        if (dist > maxDistance) return false;
        outDistance = dist;
        outNormal = rotation * (len > 1e-6f ? d / len : vec3(1.0f, 0.0f, 0.0f));
        return true;
    }
    case Shape::Box: {
        const vec3 local = glm::conjugate(rotation) * (p - position);
        const vec3 q = glm::abs(local) - halfExtents;
        const vec3 outside = glm::max(q, vec3(0.0f));
        const float outLen = glm::length(outside);
        if (outLen > maxDistance) return false;
        vec3 n;
        float dist;
        if (outLen > 0.0f) {
            dist = outLen;
            n = outside / outLen * glm::sign(local);
        } else {
            // Inside: out through the nearest face.
            const int axis = q.x > q.y ? (q.x > q.z ? 0 : 2) : (q.y > q.z ? 1 : 2);
            dist = q[axis];
            n = vec3(0.0f);
            n[axis] = local[axis] >= 0.0f ? 1.0f : -1.0f;
        }
        outDistance = dist;
        outNormal = rotation * n;
        return true;
    }
    case Shape::Container: {
        const vec3 local = glm::conjugate(rotation) * (p - position);
        const vec3 room = halfExtents - glm::abs(local); // distance to each pair of walls, positive inside
        const int axis = room.x < room.y ? (room.x < room.z ? 0 : 2) : (room.y < room.z ? 1 : 2);
        if (room[axis] > maxDistance) return false;
        vec3 n(0.0f);
        n[axis] = local[axis] >= 0.0f ? -1.0f : 1.0f; // back towards the middle
        outDistance = room[axis];
        outNormal = rotation * n;
        return true;
    }
    case Shape::Hull: {
        if (!data || data->planes.empty()) return false;
        const vec3 local = glm::conjugate(rotation) * (p - position);
        float best = -std::numeric_limits<float>::max();
        vec3 n(0.0f, 1.0f, 0.0f);
        for (const vec4& plane : data->planes) {
            const float d = glm::dot(vec3(plane), local) + plane.w;
            if (d > best) {
                best = d;
                n = vec3(plane);
            }
            if (d > maxDistance) return false; // further than that from one face: far enough from the hull
        }
        outDistance = best;
        outNormal = rotation * n;
        return true;
    }
    case Shape::Mesh: {
        if (!data) return false;
        const vec3 local = glm::conjugate(rotation) * (p - position);
        vec3 closest, triNormal;
        const float reach = std::max(maxDistance, data->thickness);
        if (!data->closestTriangle(local, reach, closest, triNormal)) return false;
        const vec3 d = local - closest;
        const float len = glm::length(d);
        const float side = glm::dot(d, triNormal);
        if (side >= 0.0f) {
            if (len > maxDistance) return false;
            outDistance = len;
            outNormal = rotation * (len > 1e-6f ? d / len : triNormal);
        } else {
            // Behind the triangle, within the shell: inside. Out along the face.
            if (len > data->thickness) return false;
            outDistance = side;
            outNormal = rotation * triNormal;
        }
        return true;
    }
    case Shape::HeightField: {
        if (!data) return false;
        float h;
        vec3 n;
        if (!data->heightAt(p.x - position.x, p.z - position.z, h, n)) return false;
        // Vertical gap times the slope's cosine: the distance to the tangent plane.
        const float dist = (p.y - position.y - h) * n.y;
        if (dist > maxDistance) return false;
        outDistance = dist;
        outNormal = n;
        return true;
    }
    }
    return false;
}

} // namespace sd
