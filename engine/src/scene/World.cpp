#include "scene/World.h"
#include "render/Renderer.h"
#include <algorithm>

namespace sd {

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

Entity World::parent(Entity e) const {
    if (const auto* p = m_registry.try_get<Parent>(e)) {
        if (m_registry.valid(p->value)) return p->value;
    }
    return kNullEntity;
}

bool World::isAncestor(Entity ancestor, Entity e) const {
    // Bounded walk, so a corrupt file with a cycle can't hang us.
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        e = parent(e);
        if (e == ancestor) return true;
    }
    return false;
}

bool World::setParent(Entity child, Entity newParent, bool keepWorldTransform) {
    if (!valid(child)) return false;
    if (newParent != kNullEntity && (!valid(newParent) || newParent == child || isAncestor(child, newParent))) return false;
    if (keepWorldTransform && m_registry.all_of<Transform>(child)) {
        mat4 world = worldMatrix(child);
        mat4 parentWorld = newParent != kNullEntity ? worldMatrix(newParent) : mat4(1.0f);
        Transform local = Transform::fromMatrix(glm::inverse(parentWorld) * world);
        setTransformImmediate(child, local);
    }
    if (newParent == kNullEntity) m_registry.remove<Parent>(child);
    else m_registry.emplace_or_replace<Parent>(child, Parent{newParent});
    return true;
}

std::vector<Entity> World::children(Entity e) {
    std::vector<Entity> out;
    for (auto [c, p] : m_registry.view<Parent>().each()) {
        if (p.value == e) out.push_back(c);
    }
    std::sort(out.begin(), out.end(), [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    return out;
}

mat4 World::worldMatrix(Entity e) const {
    mat4 m(1.0f);
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        if (const auto* t = m_registry.try_get<Transform>(e)) m = t->matrix() * m;
        e = parent(e);
    }
    return m;
}

void World::destroyWithChildren(Entity e) {
    if (!valid(e)) return;
    for (Entity c : children(e)) destroyWithChildren(c);
    destroy(e);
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

mat4 World::interpolatedWorldMatrix(Entity e, float alpha) const {
    mat4 m(1.0f);
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        if (const auto* t = m_registry.try_get<Transform>(e)) {
            const auto* prev = m_registry.try_get<PreviousTransform>(e);
            m = (prev ? Transform::lerp(prev->value, *t, alpha) : *t).matrix() * m;
        }
        e = parent(e);
    }
    return m;
}

void World::render(Renderer& renderer, float alpha) {
    // Interpolate each local transform, then apply the parent chain.
    for (auto [e, t, light] : m_registry.view<Transform, PointLightComponent>().each()) {
        if (!light.enabled || pendingDestroy(e)) continue;
        // The offset is rotated but not scaled by the entity, as before hierarchies.
        Transform wt = Transform::fromMatrix(interpolatedWorldMatrix(e, alpha));
        renderer.addPointLight({wt.position + wt.rotation * light.offset, light.color, light.intensity, light.radius});
    }

    for (auto [e, t, mr] : m_registry.view<Transform, MeshRenderer>().each()) {
        if (!mr.visible || !mr.mesh || pendingDestroy(e)) continue;
        renderer.drawMesh(*mr.mesh, interpolatedWorldMatrix(e, alpha), mr.material);
    }
}

} // namespace sd
