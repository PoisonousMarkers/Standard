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
#include "core/FixedTimestep.h"
#include "core/Tween.h"
#include "core/Types.h"
#include "input/Input.h"
#include "platform/Window.h"
#include <functional>
#include <memory>
#include <string>

namespace sd {

class GpuDevice;
class Renderer;
class Scene;
class Audio;

struct AppConfig {
    WindowDesc window;
    double fixedHz = 60.0;
    bool vsync = true;
    bool gpuDebug = false;
    // Command line options override these:
    //   --frames N        quit after N rendered frames (for tests)
    //   --capture FILE    save the last frame as PNG (with --frames)
    //   --hidden          start with the window hidden
    //   --novsync
    int maxFrames = 0;
    std::string capturePath;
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

    int run();
    void quit() { m_running = false; }

    // Switches at the end of the current frame (onExit old, onEnter new).
    void setScene(std::unique_ptr<Scene> scene);
    Scene* scene() const { return m_scene.get(); }

    Window& window() { return *m_window; }
    Input& input() { return m_input; }
    Renderer& renderer() { return *m_renderer; }
    GpuDevice& gpu() { return *m_gpu; }
    Audio& audio() { return *m_audio; }
    // Tweens and timers that outlive scenes (e.g. a screen fade across a scene
    // switch). Per frame: Scene::update, then the scene's tweens, then these, then
    // render. Cleared at shutdown after the last scene exits.
    Tweens& tweens() { return m_tweens; }
    const FrameTiming& timing() const { return m_timing; }
    double fixedStep() const { return m_timestep.stepSeconds(); }

    // F3 toggles it; it shows FPS and renderer stats.
    bool debugOverlayVisible() const { return m_showDebug; }
    void setDebugOverlayVisible(bool v) { m_showDebug = v; }

private:
    void pumpEvents();
    void applyPendingScene();
    void drawDebugOverlay();

    AppConfig m_config;
    std::unique_ptr<Window> m_window;
    std::unique_ptr<GpuDevice> m_gpu;
    std::unique_ptr<Renderer> m_renderer;
    std::unique_ptr<Audio> m_audio;
    Input m_input;
    FixedTimestep m_timestep;
    FrameTiming m_timing;
    Tweens m_tweens;

    std::unique_ptr<Scene> m_scene;
    std::unique_ptr<Scene> m_pendingScene;
    bool m_running = false;
    bool m_showDebug = true;
};

} // namespace sd
