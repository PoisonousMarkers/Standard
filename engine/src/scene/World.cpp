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

} // namespace sd
