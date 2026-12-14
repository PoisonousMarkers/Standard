#pragma once
// A scene is one game state (menu, level, game over...). The Application runs
// exactly one active scene and can switch to another at the end of a frame.
#include "core/Tween.h"
#include "physics/PhysicsWorld.h"
#include "scene/World.h"

namespace sd {

class Application;
class Renderer;

class Scene {
public:
    virtual ~Scene() = default;

    virtual void onEnter() {}
    virtual void onExit() {}
    // Fixed-rate simulation step (default 60 Hz). Gameplay and collision go here.
    // physics() is stepped right after it, so velocities and forces set here apply at once.
    virtual void fixedUpdate(float dt) { (void)dt; }
    // Once per rendered frame with the real frame time. Cameras, UI, effects.
    // Animators have already been advanced for this frame when it runs.
    virtual void update(float dt) { (void)dt; }
    // Draw. alpha in [0,1) blends between the last two fixed steps.
    // The default draws every entity in the world with the scene camera.
    virtual void render(Renderer& renderer, float alpha);
    // Optional HUD on top of the default render.
    virtual void renderOverlay(Renderer& renderer) { (void)renderer; }

    World& world() { return m_world; }
    // Rigid-body physics for this scene's world (physics/PhysicsWorld.h). The
    // Application steps it after each fixedUpdate; it costs nothing until an
    // entity has a RigidBody + CollisionShape.
    PhysicsWorld& physics() { return m_physics; }
    Application& app() { return *m_app; }

    Camera camera;
    Environment environment;
    // Tweens and timers that die with this scene (recommended for gameplay). The
    // Application updates them once per rendered frame with the real frame time,
    // right after update() and before render(); then it updates Application::tweens().
    Tweens tweens;

private:
    friend class Application;
    World m_world;
    PhysicsWorld m_physics{m_world}; // after m_world: destroyed first
    Application* m_app = nullptr;
};

} // namespace sd
