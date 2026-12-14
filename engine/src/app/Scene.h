#pragma once
// A scene is one game state (menu, level, game over...). The Application runs
// exactly one active scene and can switch to another at the end of a frame.
#include "core/Tween.h"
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
    virtual void fixedUpdate(float dt) { (void)dt; }
    // Once per rendered frame with the real frame time. Cameras, UI, effects.
    virtual void update(float dt) { (void)dt; }
    // Draw. alpha in [0,1) blends between the last two fixed steps.
    // The default draws every entity in the world with the scene camera.
    virtual void render(Renderer& renderer, float alpha);
    // Optional HUD on top of the default render.
    virtual void renderOverlay(Renderer& renderer) { (void)renderer; }

    World& world() { return m_world; }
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
    Application* m_app = nullptr;
};

} // namespace sd
