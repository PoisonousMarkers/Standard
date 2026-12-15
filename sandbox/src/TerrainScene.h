#pragma once
// Terrain showcase for the sandbox (SD_SANDBOX_SCENE=terrain, or F6 from the showcase):
// a 256 m valley generated from noise, five material layers painted by slope and height
// (grass, dirt, rock, forest floor, snow), grass, trees with colliders, bushes and
// rocks. You walk on it with the physics character controller; blue agents cross the
// valley on a navmesh built over the terrain. Left / right mouse raise / lower the
// ground under the crosshair (the collision and the navmesh follow), F smooths it.
#include <Standard.h>
#include <functional>
#include <memory>
#include <vector>

namespace sd::sandbox {

class TerrainScene : public Scene {
public:
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;

    // Key 1 switches to the scene this makes (the showcase lives in main.cpp).
    std::function<std::unique_ptr<Scene>()> makeShowcase;

private:
    Entity addAgent(const vec3& feet, const vec4& tint, float speed);
    void sculpt(float amount, bool smooth);

    MeshRef m_cube;
    Entity m_terrain = kNullEntity;
    std::unique_ptr<CharacterController> m_player;
    std::vector<Entity> m_agents;
    float m_yaw = 0.0f, m_pitch = -0.12f;
    bool m_hasAim = false;
    vec3 m_aim{0.0f};
    vec3 m_aimNormal{0.0f, 1.0f, 0.0f};
    float m_brushRadius = 5.0f;
};

} // namespace sd::sandbox
