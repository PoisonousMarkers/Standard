#pragma once
// Navigation showcase for the sandbox (SD_SANDBOX_SCENE=nav, or key 7 from the
// showcase): a small walled maze with a ramp, stairs, a raised deck and crates,
// built into a navmesh at start. Blue agents wander to random points, the orange one
// follows the player; LMB (or G) sends the wanderers to the point under the
// crosshair; B drops / lifts a temporary obstacle (a barrier across the west opening);
// F2 toggles the navmesh, obstacle and path lines (on at start).
#include <Standard.h>
#include <functional>
#include <memory>
#include <vector>

namespace sd::sandbox {

class NavScene : public Scene {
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
    Entity addBlock(const vec3& centre, const vec3& size, const vec4& tint, const quat& rotation = quat(1, 0, 0, 0));
    Entity addAgent(const vec3& feet, const vec4& tint, float speed);
    void sendTo(const vec3& point);
    void toggleBarrier();

    MeshRef m_cube;
    std::unique_ptr<CharacterController> m_player;
    std::vector<Entity> m_wanderers;
    Entity m_follower = kNullEntity;
    Entity m_barrier = kNullEntity;  // visual of the temporary obstacle
    u32 m_barrierId = 0;             // Navigation obstacle id, 0 = none
    float m_yaw = 0.35f, m_pitch = -0.3f;
    float m_followTimer = 0.0f;
    bool m_sendQueued = false;
    bool m_hasMarker = false;
    vec3 m_marker{0.0f};
};

} // namespace sd::sandbox
