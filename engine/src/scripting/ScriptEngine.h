#pragma once
// Luau scripting: gameplay code in .luau files attached to entities with the Script
// component. Every Scene owns one ScriptEngine, created on first use
// (Scene::scripts(), or as soon as an entity with a Script exists).
//
//   -- assets/scripts/spinner.luau
//   local Spinner = {}
//   function Spinner.start(self)            self.angle = 0 end
//   function Spinner.fixedUpdate(self, dt)
//       self.angle += 90 * dt
//       self.entity:setEuler(vec3(0, self.angle, 0))
//   end
//   return Spinner
//
//   world.add<Script>(entity, "scripts/spinner.luau");
//
// A script file returns a table of optional functions:
//   start(self)                    once, before the entity's first update
//   fixedUpdate(self, dt)          every fixed step (60 Hz): gameplay
//   update(self, dt)               every rendered frame
//   onContact(self, other, event)  a physics contact of this entity began or ended;
//                                  event = {type = "begin" | "end", point, normal, speed}
//   destroy(self)                  the entity was destroyed or lost its Script
//   onSave(self)                   a save game is about to capture self (save/SaveGame.h)
//   onLoad(self)                   self was restored from a save game (start is not
//                                  called again for it)
//   onQuit(self)                   the app is about to close (window closed, Esc,
//                                  app.quit(), Application::quit): save here. save.save
//                                  requests made in it still run before the app exits
// `self` is a table that belongs to one entity (self.entity is its handle); store
// state in it. Functions of the returned table can be called as self:name(). The
// file itself runs once and is shared by every entity that uses it.
//
// When the Application calls what (see Application::run):
//   each fixed step: Scene::fixedUpdate (C++), then script fixedUpdate, then the
//   physics step, then onContact for that step's contact events. Scripts run after
//   the C++ gameplay so they see its results, and before physics so the velocities
//   and impulses they set apply in the same step.
//   each frame: Scene::update (C++), then script update.
//   end of frame, just before World::flushDestroyed: destroy(self) of entities
//   destroyed this frame (the entity is still valid inside the call).
// Nothing runs while the simulation is paused (the editor's edit mode).
//
// Safety: scripts are sandboxed (no file, process or module access beyond reading the
// assets folder through data.load and require; `print` goes to the log; the built-in
// libraries are read-only; every file has its own globals).
// An error in a script is logged as "file:line: message" and never crashes the
// engine; the instance that raised it is stopped until its file is reloaded. Each
// call into a script has a time budget (callBudget), so an endless loop becomes an
// error instead of a hang (a script may raise its own file's budget to at most 10 s
// with script.setBudget). Using a destroyed entity raises a script error.
//
// require(path) runs another .luau file under the assets folder ("scripts/econ.luau";
// the extension may be left out) once and returns what it returned, cached per
// engine. A file required again while it is still loading (a cycle) raises an error.
// When a required file changes on disk it loads again, and every file that required
// it (directly or through others) is reloaded too.
//
// Hot reload: with an AssetWatcher (the Application's is used automatically) every
// loaded file is watched. When one changes it is recompiled; if that fails, the
// error is logged and the old version keeps running. Otherwise every instance gets
// a new `self` that keeps the old one's data fields (everything but functions and
// coroutines), and start(self) runs again with the new code. So write
// `self.speed = self.speed or 2` in start for values that should survive a reload.
// destroy(self) is not called on reload.
//
// Save games keep the same data fields of every `self` (numbers, strings, booleans,
// vec3, quat, big, entity handles and tables of those; not functions, coroutines or
// module-level locals) and call onLoad(self) after restoring them.
//
// The script API (vec3, quat, world, entity methods, input, time, physics, nav,
// audio, particles, cutscene, terrain, save, ui, log, big, fmt, data, require, app,
// script, env) is listed in the README, sections "Scripting" and "UI".
#include "core/Types.h"
#include "scene/World.h"
#include "scripting/Script.h"
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace sd {

class AssetWatcher;
class Audio;
struct Environment;
class Input;
class MeshLibrary;
class Navigation;
class PhysicsWorld;
class SaveSystem;
class UiContext;
using Json = nlohmann::ordered_json; // as in scene/Reflection.h

class ScriptEngine {
public:
    ScriptEngine(World& world, PhysicsWorld& physics);
    // Calls destroy(self) on every live instance; puts the wall clock back if a script
    // moved it (time.setWallClockOffset).
    ~ScriptEngine();
    ScriptEngine(const ScriptEngine&) = delete;
    ScriptEngine& operator=(const ScriptEngine&) = delete;

    // Optional services behind the script API. The Scene sets them from its
    // Application; without one, the matching calls do nothing (input reads as "not
    // pressed", audio.play and entity:addMesh return false).
    void setInput(const Input* input);
    void setAudio(Audio* audio);
    void setMeshLibrary(MeshLibrary* meshes);
    // The `nav` library and entity:addNavAgent use it (the Scene sets its own);
    // without one they raise a script error.
    void setNavigation(Navigation* navigation);
    // Watches every loaded script file for hot reload. nullptr stops watching.
    void setAssetWatcher(AssetWatcher* watcher);
    // Behind the `save` library (save.get / set / quicksave / quickload); without
    // one those calls raise a script error.
    void setSaveSystem(SaveSystem* saves);
    // Behind the `ui` library (ui.panel{...}, ui.button{...}, ui.find, node:setText, ...);
    // the Scene sets its own UiContext. Without one those calls raise a script error.
    void setUi(UiContext* ui);
    // Behind the `env` library (env.get / env.set: sky colour, ambient light, fog, sun,
    // exposure, ...); the Scene sets its own Scene::environment. Without one those calls
    // raise a script error.
    void setEnvironment(Environment* environment);

    // Longest time one call into a script may take before it is stopped with an
    // error. Default 0.1 s; 0 = no limit (e.g. while stepping through bindings in a
    // debugger). A script's own script.setBudget(seconds) overrides it for its file.
    void setCallBudget(double seconds);
    double callBudget() const;

    // --- Driven by the Application for the active scene (call them yourself for a
    // World you step by hand). fixedUpdate and update first create the instances of
    // new Script components (running start), then call the hook on every instance.
    void fixedUpdate(float dt);
    void update(float dt);
    // onContact for the events of the last PhysicsWorld::step().
    void dispatchContacts();
    // destroy(self) for instances whose entity is destroyed, pending destroy, or has
    // lost or changed its Script. fixedUpdate and update do this too.
    void collectDestroyed();

    // Compile and run a piece of Luau in the sandbox (console commands, tests).
    // Returns false and logs the error if it does not compile or raises an error.
    bool run(std::string_view source, const std::string& chunkName = "chunk");

    // Calls function(self, arg) of the entity's script instance now (timeline events).
    // False if the entity has no running instance, its script has no such function, or
    // the call raised an error (logged; the instance is then stopped like any error).
    // An instance that has not started yet runs start(self) first.
    bool callFunction(Entity e, const std::string& function, const std::string& arg = {});

    // Recompile a script file now (what the watcher does when the file changes), and
    // reload the files that required it. False if the file is not in use, cannot be
    // read or does not compile; the old version then keeps running.
    bool reload(const std::string& path);

    // --- Lifecycle ---
    // Calls onQuit(self) on every started instance (the Application does it when the
    // app is about to close, before Scene::onQuit and the last save requests).
    void notifyQuit();
    // What app.quit(exitCode) calls (the Scene sets Application::quit). Without one the
    // request is only recorded in quitRequest().
    void setQuitHandler(std::function<void(int exitCode)> handler);
    std::optional<int> quitRequest() const;

    // --- Save games (save/SaveGame.h) ---
    // Calls onSave(self) on every started instance, then returns their data fields:
    // {"<entity id>": {field: value, ...}, ...}.
    Json saveState();
    // Forgets every instance (without destroy(self)), creates instances for the
    // Script components the world has now, fills the `self` of those named in
    // `state` (marked started, so start(self) is skipped) and calls their
    // onLoad(self). Instances without saved data start normally at the next update.
    // keepInstances (data-only loads, where the world is not rebuilt): the running
    // instances stay as they are; those named in `state` get the saved fields written
    // into their `self` (other fields keep their values) and onLoad(self). The others
    // are left alone (start(self) does not run again).
    void loadState(const Json& state, bool keepInstances = false);

    // --- Introspection ---
    size_t instanceCount() const;
    // True once the entity's script has an instance (start may have failed: see failed()).
    bool hasInstance(Entity e) const;
    // True if the entity's instance was stopped by an error (until its file reloads).
    bool failed(Entity e) const;
    // The script file is loaded (compiled and returned a table).
    bool loaded(const std::string& path) const;
    // The file was loaded with require() and its value is cached.
    bool required(const std::string& path) const;
    // Compiled bytecode of a loaded file, cached until it is reloaded ("" if not loaded).
    const std::string& bytecode(const std::string& path) const;
    // Errors (compile, load and runtime) since this engine was created, and the text
    // of the latest one, e.g. "scripts/door.luau:12: attempt to index nil with 'x'".
    size_t errorCount() const;
    const std::string& lastError() const;

    struct Impl; // Luau state, private to the engine

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace sd
