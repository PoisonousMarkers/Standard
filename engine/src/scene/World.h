#pragma once
// Entity world: a thin wrapper over an EnTT registry.
//
//   Entity e = world.create("Player");
//   world.get<Transform>(e).position = {0, 1, 0};
//   world.add<MeshRenderer>(e, cubeMesh, Material{...});
//   for (auto [e, t, mr] : world.view<Transform, MeshRenderer>().each()) { ... }
//   world.destroy(e);   // deferred until the end of the frame, so it's safe mid-iteration
#include "core/Types.h"
#include "scene/Components.h"
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace sd {

using Entity = entt::entity;
inline constexpr Entity kNullEntity = entt::null;

class Renderer;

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

    Entity findByName(const std::string& name);

    // Called by the app before each fixed step so rendering can interpolate.
    void snapshotTransforms();

    // Teleport without interpolation (otherwise it smears for one frame).
    void setTransformImmediate(Entity e, const Transform& t);

    // Submit every visible MeshRenderer and enabled light, interpolating by alpha.
    void render(Renderer& renderer, float alpha);

    entt::registry& registry() { return m_registry; }

private:
    entt::registry m_registry;
    std::vector<Entity> m_pendingDestroy;
};

} // namespace sd
