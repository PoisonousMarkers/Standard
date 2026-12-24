#pragma once
// Application: owns the window, GPU device, renderer and input, and runs the
// main loop with a fixed simulation timestep and variable-rate rendering.
//
//   int main(int argc, char** argv) {
//       sd::AppConfig cfg; cfg.window.title = "My Game";
//       sd::Application app(cfg, argc, argv);
//       app.setScene(std::make_unique<MyScene>());
//       return app.run();
//   }
#include "assets/AssetWatcher.h"
#include "core/FixedTimestep.h"
#include "core/Tween.h"
#include "core/Types.h"
#include "app/ProjectSettings.h"
#include "input/Input.h"
#include "input/InputMap.h"
#include "platform/Window.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

union SDL_Event;

namespace sd {

class GpuDevice;
class Renderer;
class Scene;
class Audio;
class Application;
class SaveSystem;
class JobSystem;

// A tool that runs alongside the active scene, such as the editor. Attach with
// Application::attachLayer. All hooks are optional.
class AppLayer {
public:
    virtual ~AppLayer() = default;
    virtual void onAttach(Application& app) { (void)app; }
    virtual void onDetach() {}
    // Sees every SDL event first and may rewrite it (e.g. mouse coordinates into
    // a viewport). Return true to keep it from Input. Key and mouse-button
    // releases always reach Input anyway, so nothing gets stuck held.
    virtual bool onEvent(SDL_Event& event) { (void)event; return false; }
    // Once per frame after the scene's update and before rendering.
    virtual void onFrame(float dt) { (void)dt; }
    // Return true if the layer rendered the frame itself (Scene::render is
    // then skipped). It must call renderer.beginFrame / draw / leave endFrame
    // to the app.
    virtual bool onRender(Renderer& renderer, float alpha) { (void)renderer; (void)alpha; return false; }
    // Application::quit() was called (e.g. a game's Esc key). Return true to
    // refuse; the editor uses this to stop Play instead of closing.
    virtual bool onQuitRequested() { return false; }
};

struct AppConfig {
    WindowDesc window;
    double fixedHz = 60.0;
    bool vsync = true;
    bool gpuDebug = false;
    // Use an sRGB swapchain when the platform has one. Tools that draw their
    // own UI straight to the swapchain (the editor) turn this off.
    bool srgbSwapchain = true;
    // Command line options override these:
    //   --frames N        quit after N rendered frames (for tests)
    //   --capture FILE    save the last frame as PNG (with --frames)
    //   --hidden          start with the window hidden
    //   --novsync
    //   --rt / --no-rt    ray tracing on / off, whatever the game's settings say
    //   --rt-samples N, --rt-bounces N
    //   --dlss MODE       off, dlaa, quality, balanced, performance or ultra (performance)
    //   --no-rr           denoise without DLSS Ray Reconstruction
    //   --benchmark S     run for S seconds after a 3 s warm-up, log the frame rate (and GPU pass
    //                     times with --gpu-timing), then quit; --capture saves its last frame
    int maxFrames = 0;
    std::string capturePath;
    double benchmarkSeconds = 0.0;
    // Save games go to SDL_GetPrefPath(orgName, appName)/saves (Application::saves()).
    // An empty appName uses the window title.
    // The app's assets folder, relative to the executable's folder (assets::setRoot). Every
    // app builds into the same bin/ folder, so give each game its own (copy them there with
    // sd_add_assets in CMake, cmake/Assets.cmake). "" keeps the default <exe dir>/assets/
    // (or a root set with assets::setRoot before the Application is made).
    std::string assetsFolder;
    // Background jobs (core/Jobs.h): worker threads (-1 = cores - 2, at least 1) and
    // the time per frame for main-thread continuations of finished jobs.
    int jobWorkers = -1;
    double jobContinuationBudgetMs = 2.0;
    std::string orgName = "Standard";
    std::string appName;
    // Asset hot reload (see assets/AssetWatcher.h): on in Debug builds, off in
    // Release. Toggle at runtime with assetWatcher().setEnabled().
#ifdef NDEBUG
    bool hotReload = false;
#else
    bool hotReload = true;
#endif
};

struct FrameTiming {
    double frameSeconds = 0.0;  // real time of the last frame
    double fps = 0.0;           // smoothed
    double timeSeconds = 0.0;   // since start
    u64 frameIndex = 0;
    u64 fixedSteps = 0;
};

class Application {
public:
    Application(AppConfig config, int argc = 0, char** argv = nullptr);
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Runs the main loop until quit; returns the exit code (quit(exitCode), default 0).
    // Before it returns: scripts' onQuit(self), Scene::onQuit, then pending save requests.
    //
    // While the window is unfocused the loop keeps running at full speed (vsync paces
    // it). While it is minimised nothing is drawn and the loop sleeps ~16 ms a frame, but
    // the simulation keeps running in real time. A frame longer than 0.25 s (the OS
    // suspended the process, a debugger break) adds only 0.25 s of fixed steps; update(dt)
    // gets the real time. Idle games should measure time away with the wall clock
    // (os.time, core/WallClock.h), not by counting frames.
    int run();
    void quit();
    void quit(int exitCode); // quit() that makes run() return exitCode (ignored if a layer refuses)
    int exitCode() const { return m_exitCode; }

    // Switches at the end of the current frame (onExit old, onEnter new).
    void setScene(std::unique_ptr<Scene> scene);
    Scene* scene() const { return m_scene.get(); }

    Window& window() { return *m_window; }
    Input& input() { return m_input; }
    // Named actions ("jump" -> Space, gamepad A). Filled by applyProjectSettings.
    InputMap& inputMap() { return m_inputMap; }
    Renderer& renderer() { return *m_renderer; }
    GpuDevice& gpu() { return *m_gpu; }
    Audio& audio() { return *m_audio; }
    // Tweens and timers that outlive scenes (e.g. a screen fade across a scene
    // switch). Per frame: Scene::update, then the scene's tweens, then these, then
    // render. Cleared at shutdown after the last scene exits.
    Tweens& tweens() { return m_tweens; }
    const FrameTiming& timing() const { return m_timing; }
    // The settings the app runs with (command line options applied).
    const AppConfig& config() const { return m_config; }
    // Watches loaded asset files and reloads them when they change; games can add
    // their own files with watch(path, callback). Updated once per frame, first.
    AssetWatcher& assetWatcher() { return m_assetWatcher; }
    double fixedStep() const { return m_timestep.stepSeconds(); }
    // Save slots, quicksave / quickload, autosave and the globals store
    // (save/SaveSystem.h). Requested saves and loads run at the end of the frame.
    SaveSystem& saves() { return *m_saves; }
    // Worker pool for background work (asset decoding, streaming). Each frame, right
    // after the asset watcher, the Application runs Renderer::asyncLoader().update()
    // (GPU uploads within its budget) and then the jobs' main-thread continuations.
    JobSystem& jobs() { return *m_jobs; }

    // Tools: attach a layer (the editor). Layers are detached before shutdown.
    AppLayer* attachLayer(std::unique_ptr<AppLayer> layer);
    // While paused, fixed updates and Scene::update don't run (editor edit mode).
    // Transforms are kept snapshotted so rendering shows exactly what was edited.
    void setSimulationPaused(bool paused) { m_paused = paused; }
    bool simulationPaused() const { return m_paused; }
    // Run exactly one fixed step on the next frame even while paused.
    void stepOnce() { m_stepOnce = true; }
    // Game time runs at this multiple of real time (fixed steps, Scene::update, animation,
    // particles, scene tweens). Audio, app tweens and layers keep real time. Clamped to 0..100.
    void setTimeScale(float scale);
    float timeScale() const { return m_timeScale; }

    // Project settings (project.json, see app/ProjectSettings.h): the input map, the fixed
    // timestep, the render defaults now, and gravity / the layer collision matrix for the
    // current scene and every scene entered after this.
    void applyProjectSettings(const ProjectSettings& settings);
    const ProjectSettings& projectSettings() const { return m_project; }
    // Loads <projectDir>/project.json if there is one and applies it. False if there is none.
    bool loadProjectSettings(const std::string& projectDir);
    // Switch scenes now instead of at the end of the frame (tools only; not from
    // inside the scene's own callbacks). Returns the old scene.
    std::unique_ptr<Scene> replaceSceneNow(std::unique_ptr<Scene> scene);

    // F3 toggles it; it shows FPS, renderer stats and the slowest profile scopes.
    bool debugOverlayVisible() const { return m_showDebug; }
    void setDebugOverlayVisible(bool v) { m_showDebug = v; }

private:
    void pumpEvents();
    void applyPendingScene();
    void enterScene();
    void drawDebugOverlay();
    void updateBenchmark(double frame); // --benchmark
    void updateUi(float dt);

    AppConfig m_config;
    std::unique_ptr<JobSystem> m_jobs; // first: outlives everything that submits jobs
    std::unique_ptr<Window> m_window;
    std::unique_ptr<GpuDevice> m_gpu;
    std::unique_ptr<Renderer> m_renderer;
    std::unique_ptr<Audio> m_audio;
    Input m_input;
    FixedTimestep m_timestep;
    FrameTiming m_timing;
    Tweens m_tweens;
    AssetWatcher m_assetWatcher;
    std::unique_ptr<SaveSystem> m_saves;

    std::vector<std::unique_ptr<AppLayer>> m_layers;
    bool m_paused = false;
    bool m_stepOnce = false;
    float m_timeScale = 1.0f;
    InputMap m_inputMap;
    ProjectSettings m_project;
    void applyScenePhysics(Scene& scene) const; // gravity and layers from m_project

    std::unique_ptr<Scene> m_scene;
    std::unique_ptr<Scene> m_pendingScene;
    bool m_running = false;
    bool m_showDebug = true;
    bool m_textInputOn = false;

    double m_benchmarkTime = 0.0;
    bool m_benchmarkLast = false; // the frame being drawn is the last one
    std::vector<float> m_benchmarkFrames; // ms
    std::vector<std::pair<std::string, double>> m_benchmarkPasses; // GPU ms, summed
    u64 m_benchmarkGpuFrames = 0, m_benchmarkGpuLast = 0;
    int m_exitCode = 0;
};

} // namespace sd
