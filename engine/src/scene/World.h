#pragma once
// Entity world: a thin wrapper over an EnTT registry.
//
//   Entity e = world.create("Player");
//   world.get<Transform>(e).position = {0, 1, 0};
//   world.add<MeshRenderer>(e, cubeMesh, Material{...});
//   for (auto [e, t, mr] : world.view<Transform, MeshRenderer>().each()) { ... }
//   world.destroy(e);   // deferred until the end of the frame, so it's safe mid-iteration
#include "core/Types.h"
#include "math/Geometry.h"
#include "scene/Components.h"
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace sd {

using Entity = entt::entity;
inline constexpr Entity kNullEntity = entt::null;

class Renderer;

// Result of World::raycast. Converts to false when nothing was hit.
struct RayHit {
    Entity entity = kNullEntity;
    float distance = 0.0f;
    vec3 point{0.0f};
    vec3 normal{0.0f}; // surface normal at the hit, pointing back toward the ray origin side
    explicit operator bool() const { return entity != kNullEntity; }
};

class World {
public:
    // Every entity gets a Transform and PreviousTransform; a name if given.
    Entity create(const std::string& name = {});
    Entity create(const Transform& transform, const std::string& name = {});

    // Marks an entity for destruction; it is removed at flushDestroyed().
    void destroy(Entity e);
    // Destroy now. Don't call while iterating a view that contains the entity.
    void destroyImmediate(Entity e);
    void flushDestroyed();
    void clear();

    bool valid(Entity e) const { return m_registry.valid(e); }
    bool pendingDestroy(Entity e) const;
    size_t size() const;

    template <typename T, typename... Args> T& add(Entity e, Args&&... args) {
        return m_registry.emplace_or_replace<T>(e, std::forward<Args>(args)...);
    }
    template <typename T> void remove(Entity e) { m_registry.remove<T>(e); }
    template <typename T> bool has(Entity e) const { return m_registry.all_of<T>(e); }
    template <typename T> T& get(Entity e) { return m_registry.get<T>(e); }
    template <typename T> const T& get(Entity e) const { return m_registry.get<T>(e); }
    template <typename T> T* tryGet(Entity e) { return m_registry.try_get<T>(e); }

    template <typename... T> auto view() { return m_registry.view<T...>(); }
    // Read-only view; name the components const: world.view<const Transform>().
    template <typename... T> auto view() const { return m_registry.view<T...>(); }

    Entity findByName(const std::string& name);

    // Called by the app before each fixed step so rendering can interpolate.
    void snapshotTransforms();

    // Teleport without interpolation (otherwise it smears for one frame).
    void setTransformImmediate(Entity e, const Transform& t);

    // Submit every visible MeshRenderer and enabled light, interpolating by alpha.
    void render(Renderer& renderer, float alpha);

    // Show/hide an entity as a whole: sets MeshRenderer::visible, ModelRenderer::visible,
    // PointLightComponent::enabled and Collider::enabled (whichever it has).
    void setActive(Entity e, bool active);

    // --- Collision queries (linear scans over Collider components) ---
    // Disabled colliders and entities pending destroy are never returned.

    // Nearest collider hit within maxDistance whose layer intersects layerMask.
    // ray.direction must be normalized. Triggers are skipped unless includeTriggers.
    // The normal is the box face the ray enters through, or the sphere normal at the
    // hit point. A ray that starts inside a shape reports distance 0, point = origin
    // and normal = -ray.direction.
    RayHit raycast(const Ray& ray, float maxDistance, u32 layerMask = kLayerAll, Entity ignore = kNullEntity,
                   bool includeTriggers = false) const;

    // Every collider touching the sphere (unordered).
    std::vector<Entity> overlapSphere(const Sphere& s, u32 layerMask = kLayerAll, bool includeTriggers = true) const;

    // World-space bounds of an entity's collider (for a sphere: the box around it).
    // Returns an empty box at the origin if the entity has no Collider.
    AABB colliderBounds(Entity e) const;

    entt::registry& registry() { return m_registry; }

private:
    entt::registry m_registry;
    std::vector<Entity> m_pendingDestroy;
};

} // namespace sd
