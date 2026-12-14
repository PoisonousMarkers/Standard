#include "scene/World.h"
#include "render/Renderer.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sd {

namespace {

vec3 colliderCenter(const Transform& t, const Collider& c) { return t.position + c.offset; }

AABB colliderBox(const Transform& t, const Collider& c) {
    return AABB::fromCenterHalf(colliderCenter(t, c), c.halfExtents * glm::abs(t.scale));
}

Sphere colliderSphere(const Transform& t, const Collider& c) {
    vec3 s = glm::abs(t.scale);
    return Sphere{colliderCenter(t, c), c.radius * std::max(s.x, std::max(s.y, s.z))};
}

// Slab test that also reports the face of entry. Starting inside gives t = 0.
bool rayBox(const Ray& ray, const AABB& box, float& tOut, vec3& normalOut) {
    float tmin = 0.0f;
    float tmax = std::numeric_limits<float>::max();
    int axis = -1;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < 1e-8f) {
            if (ray.origin[i] < box.min[i] || ray.origin[i] > box.max[i]) return false;
            continue;
        }
        float inv = 1.0f / ray.direction[i];
        float t1 = (box.min[i] - ray.origin[i]) * inv;
        float t2 = (box.max[i] - ray.origin[i]) * inv;
        if (t1 > t2) std::swap(t1, t2);
        if (t1 > tmin) {
            tmin = t1;
            axis = i;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    tOut = tmin;
    if (axis < 0) {
        normalOut = -ray.direction; // origin inside the box
    } else {
        normalOut = vec3(0.0f);
        normalOut[axis] = ray.direction[axis] > 0.0f ? -1.0f : 1.0f;
    }
    return true;
}

} // namespace

Entity World::create(const std::string& name) { return create(Transform{}, name); }

Entity World::create(const Transform& transform, const std::string& name) {
    Entity e = m_registry.create();
    m_registry.emplace<Transform>(e, transform);
    m_registry.emplace<PreviousTransform>(e, PreviousTransform{transform});
    if (!name.empty()) m_registry.emplace<Name>(e, Name{name});
    return e;
}

void World::destroy(Entity e) {
    if (!valid(e) || pendingDestroy(e)) return;
    m_pendingDestroy.push_back(e);
}

bool World::pendingDestroy(Entity e) const {
    return std::find(m_pendingDestroy.begin(), m_pendingDestroy.end(), e) != m_pendingDestroy.end();
}

void World::destroyImmediate(Entity e) {
    if (valid(e)) m_registry.destroy(e);
}

void World::flushDestroyed() {
    for (Entity e : m_pendingDestroy) {
        if (m_registry.valid(e)) m_registry.destroy(e);
    }
    m_pendingDestroy.clear();
}

void World::clear() {
    m_registry.clear();
    m_pendingDestroy.clear();
}

size_t World::size() const {
    size_t n = 0;
    for (auto e : m_registry.view<Transform>()) {
        (void)e;
        ++n;
    }
    return n;
}

Entity World::findByName(const std::string& name) {
    for (auto [e, n] : m_registry.view<Name>().each()) {
        if (n.value == name) return e;
    }
    return kNullEntity;
}

void World::snapshotTransforms() {
    for (auto [e, t, prev] : m_registry.view<Transform, PreviousTransform>().each()) {
        prev.value = t;
    }
}

void World::setTransformImmediate(Entity e, const Transform& t) {
    m_registry.get<Transform>(e) = t;
    if (auto* prev = m_registry.try_get<PreviousTransform>(e)) prev->value = t;
}

void World::render(Renderer& renderer, float alpha) {
    auto blended = [&](Entity e, const Transform& t) {
        if (auto* prev = m_registry.try_get<PreviousTransform>(e)) return Transform::lerp(prev->value, t, alpha);
        return t;
    };

    for (auto [e, t, light] : m_registry.view<Transform, PointLightComponent>().each()) {
        if (!light.enabled || pendingDestroy(e)) continue;
        Transform bt = blended(e, t);
        renderer.addPointLight({bt.position + bt.rotation * light.offset, light.color, light.intensity, light.radius});
    }

    for (auto [e, t, mr] : m_registry.view<Transform, MeshRenderer>().each()) {
        if (!mr.visible || !mr.mesh || pendingDestroy(e)) continue;
        renderer.drawMesh(*mr.mesh, blended(e, t).matrix(), mr.material);
    }

    for (auto [e, t, mr] : m_registry.view<Transform, ModelRenderer>().each()) {
        if (!mr.visible || !mr.model || pendingDestroy(e)) continue;
        mat4 world = blended(e, t).matrix();
        for (const ModelPart& part : mr.model->parts) {
            Material m = part.material;
            m.color *= mr.tint;
            renderer.drawMesh(*part.mesh, world * part.transform, m);
        }
    }
}

void World::setActive(Entity e, bool active) {
    if (!valid(e)) return;
    if (auto* mr = m_registry.try_get<MeshRenderer>(e)) mr->visible = active;
    if (auto* model = m_registry.try_get<ModelRenderer>(e)) model->visible = active;
    if (auto* light = m_registry.try_get<PointLightComponent>(e)) light->enabled = active;
    if (auto* col = m_registry.try_get<Collider>(e)) col->enabled = active;
}

RayHit World::raycast(const Ray& ray, float maxDistance, u32 layerMask, Entity ignore, bool includeTriggers) const {
    RayHit best;
    float bestDistance = maxDistance;
    for (auto [e, t, c] : m_registry.view<const Transform, const Collider>().each()) {
        if (!c.enabled || (c.layer & layerMask) == 0 || e == ignore) continue;
        if (c.isTrigger && !includeTriggers) continue;
        if (pendingDestroy(e)) continue;

        float distance = 0.0f;
        vec3 normal{0.0f};
        if (c.shape == Collider::Shape::Box) {
            if (!rayBox(ray, colliderBox(t, c), distance, normal)) continue;
        } else {
            Sphere s = colliderSphere(t, c);
            auto hit = geom::raycast(ray, s);
            if (!hit) continue;
            distance = *hit;
            normal = distance > 0.0f ? (ray.origin + ray.direction * distance - s.center) / s.radius : -ray.direction;
        }
        if (distance > bestDistance || (best && distance >= bestDistance)) continue;
        bestDistance = distance;
        best.entity = e;
        best.distance = distance;
        best.point = ray.origin + ray.direction * distance;
        best.normal = normal;
    }
    return best;
}

std::vector<Entity> World::overlapSphere(const Sphere& s, u32 layerMask, bool includeTriggers) const {
    std::vector<Entity> result;
    for (auto [e, t, c] : m_registry.view<const Transform, const Collider>().each()) {
        if (!c.enabled || (c.layer & layerMask) == 0) continue;
        if (c.isTrigger && !includeTriggers) continue;
        if (pendingDestroy(e)) continue;
        bool hit = c.shape == Collider::Shape::Box ? geom::overlaps(s, colliderBox(t, c))
                                                   : geom::overlaps(s, colliderSphere(t, c));
        if (hit) result.push_back(e);
    }
    return result;
}

AABB World::colliderBounds(Entity e) const {
    if (!valid(e)) return {};
    const Collider* c = m_registry.try_get<Collider>(e);
    if (!c) return {};
    const Transform& t = m_registry.get<Transform>(e);
    if (c->shape == Collider::Shape::Box) return colliderBox(t, *c);
    Sphere s = colliderSphere(t, *c);
    return AABB::fromCenterHalf(s.center, vec3(s.radius));
}

} // namespace sd
