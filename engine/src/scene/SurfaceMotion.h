#pragma once
#include "scene/World.h"

namespace sd {

// Tag for scenery rooted in the world, even when a pool reuses one entity for different plants.
struct WorldSurface {};

// Puddles and the tide belong to the ground. Brush strokes follow an object once it moves.
class SurfaceMotion {
    struct Rest {
        mat4 at;
        bool moved = false;
    };

public:
    SurfaceMotion(entt::registry& registry, bool enabled)
        : m_ground(registry.storage<WorldSurface>()), m_rest(registry.storage<Rest>()), m_enabled(enabled) {}

    bool moves(Entity e, const mat4& now) {
        if (!m_enabled || m_ground.contains(e)) return false;
        if (!m_rest.contains(e)) {
            m_rest.emplace(e, now, false);
            return false;
        }
        Rest& rest = m_rest.get(e);
        for (int c = 0; c < 4 && !rest.moved; ++c) rest.moved = glm::any(glm::greaterThan(glm::abs(now[c] - rest.at[c]), vec4(1e-3f)));
        return rest.moved;
    }

private:
    const entt::registry::storage_for_type<WorldSurface>& m_ground;
    entt::registry::storage_for_type<Rest>& m_rest;
    bool m_enabled;
};

} // namespace sd
