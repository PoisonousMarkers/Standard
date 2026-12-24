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
#include <span>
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
    u32 layer = 0;     // layer of the shape that was hit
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
    // Removes every marked entity, and any that a component's on_destroy hook marks meanwhile.
    void flushDestroyed();
    void clear();

    bool valid(Entity e) const { return m_registry.valid(e); }
    bool pendingDestroy(Entity e) const {
        const size_t i = static_cast<size_t>(entt::to_entity(e));
        return i < m_pendingMarks.size() && m_pendingMarks[i] == e && e != kNullEntity;
    }
    size_t pendingDestroyCount() const { return m_pendingDestroy.size(); }
    size_t size() const;

    // Returns a reference to the component (void for empty tag types such as NoInterpolation).
    template <typename T, typename... Args> decltype(auto) add(Entity e, Args&&... args) {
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
    // Every entity whose EntityTag is `tag` (exact match), in no particular order.
    std::vector<Entity> findAllByTag(const std::string& tag);

    // --- Hierarchy (Parent component) ---
    // Returns false (and changes nothing) if it would make a cycle.
    // keepWorldTransform: adjust the local Transform so the entity doesn't move.
    bool setParent(Entity child, Entity parent, bool keepWorldTransform = true);
    Entity parent(Entity e) const;          // kNullEntity if none
    // Direct children in sibling order: by SiblingIndex where set, then the rest by id.
    std::vector<Entity> children(Entity e);
    // Entities without a (valid) parent, in sibling order. Pending destroys are included.
    std::vector<Entity> roots();
    // Position of e in children(parent(e)) / roots(); -1 if e isn't valid.
    int siblingIndex(Entity e);
    // Moves e to position `index` (clamped) among its siblings and numbers them all
    // 0..n-1 with a SiblingIndex component, so the order is saved with the scene.
    void setSiblingIndex(Entity e, int index);
    bool isAncestor(Entity ancestor, Entity e) const;
    // Local-to-world matrix including all parents (current transforms, no interpolation).
    mat4 worldMatrix(Entity e) const;
    // Destroy an entity and all of its descendants (deferred, like destroy()).
    void destroyWithChildren(Entity e);
    // The same for many entities at once. Each call walks the hierarchy once, so prefer it to a loop.
    void destroyWithChildren(std::span<const Entity> entities);

    // Called by the app before each fixed step so rendering can interpolate.
    void snapshotTransforms();

    // Teleport without interpolation (otherwise it smears for one frame).
    void setTransformImmediate(Entity e, const Transform& t);

    // Submit every visible MeshRenderer, ModelRenderer, enabled light and ParticleEmitter,
    // interpolating by alpha.
    void render(Renderer& renderer, float alpha);

    // Like worldMatrix, but blends each level between the last two fixed steps.
    mat4 interpolatedWorldMatrix(Entity e, float alpha) const;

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
    // World-space bounds of one shape of an entity (its Collider or an ExtraColliders entry).
    AABB colliderBounds(Entity e, const Collider& shape) const;

    // Calls fn(Entity, const Collider& shape) for every shape: each Collider and each
    // ExtraColliders entry. Includes disabled shapes and triggers; filter in fn.
    template <typename Fn> void forEachCollider(Fn&& fn) const {
        for (auto [e, c] : m_registry.view<const Collider>().each()) fn(e, c);
        for (auto [e, extra] : m_registry.view<const ExtraColliders>().each())
            for (const Collider& c : extra.shapes) fn(e, c);
    }

    entt::registry& registry() { return m_registry; }
    const entt::registry& registry() const { return m_registry; }

private:
    Transform colliderTransform(Entity e, const Transform& local) const;

    entt::registry m_registry;
    std::vector<Entity> m_pendingDestroy;     // in the order destroy() was called
    std::vector<Entity> m_pendingMarks;       // by entity index: the pending entity there, or null
};

// The world matrices of one moment, each worked out once: for code that asks for those of many entities that hang
// on one another, such as the parts of a machine. Keep one and call begin() each time; nothing may move until then.
class WorldMatrices {
public:
    void begin(const World& world, float alpha = -1.0f); // blended between the last two steps, or below 0: as they are now
    mat4 operator()(Entity e) { return world(e, 0); }

private:
    struct Slot {
        mat4 at{1.0f};
        u32 round = 0;
    };
    const mat4& world(Entity e, int depth);
    const World* m_world = nullptr;
    float m_alpha = -1.0f;
    u32 m_round = 0;
    std::vector<Slot> m_slots; // by the entity's number
    const mat4 m_none{1.0f};
};

} // namespace sd
