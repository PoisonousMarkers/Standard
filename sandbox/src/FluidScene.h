#pragma once
// Fluid showcase for the sandbox (SD_SANDBOX_SCENE=fluid, or F8 from the showcase): a
// courtyard with the liquids the engine simulates.
//   - A pool (WaterVolume): waves, crates and balls that float, a block that sinks,
//     rings where things cross the surface.
//   - A tank where a wall of water (Fluid, about 6,000 particles) collapses over
//     pillars and pushes crates around: G lets it go again.
//   - A pipe (FluidEmitter) pouring down a channel into the pool, which takes the
//     stream in.
//   - A crucible filling with slow, glowing lava.
// You walk through it (the liquid parts around you). Left mouse throws a crate, right
// mouse a ball of water, E makes a splash where you look, Q cycles what the right
// mouse throws, F2 shows the fluid debug boxes.
#include <Standard.h>
#include <functional>
#include <memory>
#include <vector>

namespace sd::sandbox {

class FluidScene : public Scene {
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
    Entity addStatic(const char* name, const vec3& centre, const vec3& size, const vec4& tint, const quat& rotation = quat(1, 0, 0, 0));
    Entity addCrate(const vec3& centre, float size, float density, const vec4& tint);
    Entity addBall(const vec3& centre, float radius, float density, const vec4& tint);
    void buildPool();
    void buildTank();
    void buildStream();
    void buildCrucible();
    void releaseDam();
    void throwCrate();
    void throwLiquid();

    MeshRef m_cube, m_sphere;
    std::unique_ptr<CharacterController> m_player;
    float m_yaw = 0.0f, m_pitch = -0.16f;
    float m_lift = 0.0f; // SD_FLUID_VIEW's raised eye
    Entity m_pool = kNullEntity;
    Entity m_tankWater = kNullEntity;
    Entity m_stream = kNullEntity;
    Entity m_lava = kNullEntity;
    std::vector<Entity> m_thrownLiquids; // one Fluid per preset, made on first use
    std::vector<Entity> m_thrown;
    int m_preset = 0;
};

} // namespace sd::sandbox
