#pragma once
// A scene is one game state (menu, level, game over...). The Application runs
// exactly one active scene and can switch to another at the end of a frame.
#include "core/Tween.h"
#include "fluid/FluidSystem.h"
#include "navigation/Navigation.h"
#include "physics/PhysicsWorld.h"
#include "scene/World.h"
#include <memory>
#include <string>

namespace sd {

class Application;
class Renderer;
class ScriptEngine;
class UiContext;
struct SaveData;

class Scene {
public:
    Scene();
    virtual ~Scene();

    virtual void onEnter() {}
    virtual void onExit() {}
    // The app is about to close (window closed, Application::quit, app.quit from a script,
    // the end of a --frames run). Runs after the scripts' onQuit(self) and before the
    // save requests still pending (save.save from onQuit) and onExit. Not called when the
    // scene is only replaced by another.
    virtual void onQuit() {}
    // Fixed-rate simulation step (default 60 Hz). Gameplay and collision go here.
    // Script fixedUpdate hooks run right after it and physics() is stepped after those,
    // so velocities and forces set here apply at once.
    virtual void fixedUpdate(float dt) { (void)dt; }
    // Once per rendered frame with the real frame time. Cameras, UI, effects.
    // Animators have already been advanced for this frame when it runs.
    virtual void update(float dt) { (void)dt; }
    // Draw. alpha in [0,1) blends between the last two fixed steps.
    // The default draws every entity in the world with the scene camera.
    virtual void render(Renderer& renderer, float alpha);
    // Optional HUD on top of the default render.
    virtual void renderOverlay(Renderer& renderer) { (void)renderer; }
    // Save games (save/SaveGame.h): write game state that isn't in the World (the
    // player controller, timers, ...) into data.game, and read it back in onLoad,
    // which runs after the world, physics and script data have been restored.
    virtual void onSave(SaveData& data) { (void)data; }
    virtual void onLoad(const SaveData& data) { (void)data; }

    World& world() { return m_world; }
    // Rigid-body physics for this scene's world (physics/PhysicsWorld.h). The
    // Application steps it after each fixedUpdate; it costs nothing until an
    // entity has a RigidBody + CollisionShape.
    PhysicsWorld& physics() { return m_physics; }
    // AI navigation for this scene's world (navigation/Navigation.h): navmesh, path
    // queries and NavAgent crowds. The Application steps it before the physics; it
    // costs nothing until build() or load().
    Navigation& navigation() { return m_navigation; }
    // Liquids of this scene's world (fluid/Fluid.h): particle liquids and water volumes.
    // The Application steps it right before the physics; it costs nothing until an
    // entity has a Fluid or a WaterVolume.
    FluidSystem& fluids() { return m_fluids; }
    // Luau scripts of this scene's world (scripting/ScriptEngine.h). Created on first
    // use: by this call, or by the Application once an entity has a Script component.
    ScriptEngine& scripts();
    bool hasScripts() const { return m_scripts != nullptr; }
    // Game UI of this scene (ui/UiContext.h): menus, HUD, dialogue. Created on first
    // use. The Application feeds it input before the fixed steps (so it can eat the
    // clicks and keys it uses) and draws it after render(), on top of the overlay.
    UiContext& ui();
    bool hasUi() const { return m_ui != nullptr; }
    Application& app() { return *m_app; }

    // Script hooks. The Application calls them for the active scene, in this order
    // (call them yourself only for a scene you step by hand):
    //   each fixed step: fixedUpdate(dt), scriptFixedUpdate(dt), navigation().step(dt),
    //                    fluids().step(dt), physics().step(dt), scriptContacts()
    //   each frame:      update(dt), scriptUpdate(dt) ... scriptCollectDestroyed(),
    //                    world().flushDestroyed()
    // They do nothing (and create nothing) while no entity has a Script.
    void scriptFixedUpdate(float dt);
    void scriptContacts();
    void scriptUpdate(float dt);
    void scriptCollectDestroyed();
    void scriptQuit(); // onQuit(self) of every script

    // Registered name (SceneRegistry.h), set by createScene; saves record it so that
    // loading one can switch to the right scene. Empty for scenes made directly.
    std::string name;
    Camera camera;
    Environment environment;
    // Baked reflection probes and light probe volume (render/BakedLighting.h), e.g.
    //   bakedLighting = BakedLighting::loadShared(BakedLighting::pathForScene(scenePath));
    // The Application hands it to the renderer every frame (nullptr = nothing baked).
    std::shared_ptr<const BakedLighting> bakedLighting;
    // Tweens and timers that die with this scene (recommended for gameplay). The
    // Application updates them once per rendered frame with the real frame time,
    // right after update() and before render(); then it updates Application::tweens().
    Tweens tweens;

private:
    friend class Application;
    World m_world;
    PhysicsWorld m_physics{m_world}; // after m_world: destroyed first
    Navigation m_navigation{m_world, m_physics};
    FluidSystem m_fluids{m_world, m_physics};
    std::unique_ptr<ScriptEngine> m_scripts; // after both: destroyed before them
    std::unique_ptr<UiContext> m_ui;         // ~Scene ends the scripts before it: destroy hooks may use it
    ScriptEngine* activeScripts(); // nullptr while the scene has no Script component
    Application* m_app = nullptr;
};

} // namespace sd
