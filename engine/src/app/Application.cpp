#include "app/Application.h"
#include "animation/Animator.h"
#include "app/Scene.h"
#include "assets/Assets.h"
#include "audio/Audio.h"
#include "audio/AudioComponents.h"
#include "cinematic/Cutscene.h"
#include "particles/Particles.h"
#include "assets/AsyncLoader.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Renderer.h"
#include "rhi/GpuDevice.h"
#include "save/SaveSystem.h"
#include "ui/UiContext.h"
#include "ui/UiDocument.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <optional>
#include <stdexcept>

namespace sd {

namespace {
int s_captureFrom = -1; // --capture-from: the first picture that is saved, -1 = only the last

MouseButton toMouseButton(Uint8 b) {
    switch (b) {
    case SDL_BUTTON_LEFT: return MouseButton::Left;
    case SDL_BUTTON_MIDDLE: return MouseButton::Middle;
    case SDL_BUTTON_RIGHT: return MouseButton::Right;
    case SDL_BUTTON_X1: return MouseButton::X1;
    default: return MouseButton::X2;
    }
}

// Command line overrides of the render settings.
struct RenderOptions {
    std::optional<bool> rayTracing;
    std::optional<u32> samples, bounces;
    std::optional<AntiAliasing> antiAliasing;
    std::optional<DlssMode> dlss;
    bool noReconstruction = false;

    bool any() const { return rayTracing || samples || bounces || antiAliasing || noReconstruction; }
    void apply(RenderSettings& s) const {
        if (rayTracing) s.rayTracing = *rayTracing;
        if (samples) s.rtSamples = *samples;
        if (bounces) s.rtBounces = *bounces;
        if (antiAliasing) s.antiAliasing = *antiAliasing;
        if (dlss) s.dlssMode = *dlss;
        if (noReconstruction) s.rayReconstruction = false;
    }
    void parseDlss(const std::string& mode) {
        static const std::pair<const char*, DlssMode> kModes[] = {{"dlaa", DlssMode::DLAA},
                                                                 {"quality", DlssMode::Quality},
                                                                 {"balanced", DlssMode::Balanced},
                                                                 {"performance", DlssMode::Performance},
                                                                 {"ultra", DlssMode::UltraPerformance}};
        if (mode == "off") {
            antiAliasing = AntiAliasing::TAA;
            return;
        }
        for (const auto& [name, value] : kModes)
            if (mode == name) {
                antiAliasing = AntiAliasing::DLSS;
                dlss = value;
                return;
            }
        SD_WARN("--dlss: '{}' is not off, dlaa, quality, balanced, performance or ultra", mode);
    }
};
} // namespace

Application::Application(AppConfig config, int argc, char** argv)
    : m_config(std::move(config)), m_timestep(1.0 / m_config.fixedHz) {
    log::init();

    RenderOptions render;
    bool gpuTiming = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) m_config.maxFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--capture") && i + 1 < argc) m_config.capturePath = argv[++i];
        else if (!std::strcmp(argv[i], "--capture-from") && i + 1 < argc) s_captureFrom = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--hidden")) m_config.window.hidden = true;
        else if (!std::strcmp(argv[i], "--novsync")) m_config.vsync = false;
        else if (!std::strcmp(argv[i], "--size") && i + 1 < argc) {
            // --size 1920x1080: window size in pixels (benchmarks at a fixed resolution).
            char* end = nullptr;
            const long w = std::strtol(argv[++i], &end, 10);
            const long h = (end && *end == 'x') ? std::strtol(end + 1, nullptr, 10) : 0;
            if (w > 0 && h > 0 && w <= 16384 && h <= 16384) {
                m_config.window.width = static_cast<int>(w);
                m_config.window.height = static_cast<int>(h);
            }
        }
        else if (!std::strcmp(argv[i], "--gpu-debug")) m_config.gpuDebug = true;
        else if (!std::strcmp(argv[i], "--rt")) render.rayTracing = true;
        else if (!std::strcmp(argv[i], "--no-rt")) render.rayTracing = false;
        else if (!std::strcmp(argv[i], "--rt-samples") && i + 1 < argc) render.samples = static_cast<u32>(std::clamp(std::atoi(argv[++i]), 1, 16));
        else if (!std::strcmp(argv[i], "--rt-bounces") && i + 1 < argc) render.bounces = static_cast<u32>(std::clamp(std::atoi(argv[++i]), 1, 8));
        else if (!std::strcmp(argv[i], "--dlss") && i + 1 < argc) render.parseDlss(argv[++i]);
        else if (!std::strcmp(argv[i], "--no-rr")) render.noReconstruction = true;
        else if (!std::strcmp(argv[i], "--benchmark") && i + 1 < argc) m_config.benchmarkSeconds = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--gpu-timing")) gpuTiming = true;
    }

    if (!m_config.assetsFolder.empty()) {
        const std::string& f = m_config.assetsFolder;
        const bool absolute = f[0] == '/' || f[0] == '\\' || (f.size() > 1 && f[1] == ':');
        assets::setRoot(absolute ? f : assets::baseDir() + f);
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SD_ERROR("SDL_Init failed: {}", SDL_GetError());
        throw std::runtime_error("SDL_Init failed");
    }
    int v = SDL_GetVersion();
    SD_INFO("Standard engine starting (SDL {}.{}.{}, platform {})", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v),
            SDL_VERSIONNUM_MICRO(v), SDL_GetPlatform());

    m_jobs = std::make_unique<JobSystem>(m_config.jobWorkers);
    m_window = std::make_unique<Window>(m_config.window);
    m_gpu = std::make_unique<GpuDevice>(*m_window, m_config.vsync, m_config.gpuDebug, m_config.srgbSwapchain);
    m_renderer = std::make_unique<Renderer>(*m_gpu);
    if (render.any()) m_renderer->setSettingsOverride([render](RenderSettings& s) { render.apply(s); });
    if (gpuTiming) m_renderer->setGpuTiming(true);
    m_renderer->setAssetWatcher(&m_assetWatcher);
    m_renderer->asyncLoader().setJobSystem(m_jobs.get());
    m_assetWatcher.setEnabled(m_config.hotReload);
    m_audio = std::make_unique<Audio>();
    m_saves = std::make_unique<SaveSystem>(m_config.orgName,
                                           m_config.appName.empty() ? m_config.window.title : m_config.appName);
    m_saves->setSerializeContext({.meshes = &m_renderer->meshes(),
                                  .loadModel = [this](const std::string& path) { return m_renderer->loadModel(path); }});
    m_saves->setThumbnailWriter([this](const std::string& path) { m_renderer->requestCapture(path, 256); });
    // UI documents (ui/UiDocument.h) load their images through the renderer.
    ui::setDefaultTextureLoader([this](const std::string& path) { return m_renderer->loadTexture(path); });
}

Application::~Application() {
    for (auto it = m_layers.rbegin(); it != m_layers.rend(); ++it) (*it)->onDetach();
    m_layers.clear();
    if (m_scene) m_scene->onExit();
    m_scene.reset();          // scenes own meshes, release them before the renderer
    m_saves.reset();
    m_pendingScene.reset();
    m_tweens.cancelAll();     // drop callbacks (and anything they captured) before the subsystems go
    m_audio.reset();
    m_jobs->shutdown();       // drops queued jobs and continuations (they may refer to anything)
    m_assetWatcher.clear();   // reload callbacks refer to the renderer
    ui::setDefaultTextureLoader(nullptr);
    m_renderer->setAssetWatcher(nullptr);
    m_renderer.reset();
    m_gpu.reset();
    m_window.reset();
    SDL_Quit();
    SD_INFO("Shutdown complete");
}

void Application::setScene(std::unique_ptr<Scene> scene) {
    if (scene) scene->m_app = this;
    if (!m_running && !m_scene) {
        m_scene = std::move(scene);
        if (m_scene) {
            applyScenePhysics(*m_scene);
            m_scene->onEnter();
        }
    } else {
        m_pendingScene = std::move(scene);
    }
}

void Application::quit() {
    for (auto& layer : m_layers)
        if (layer->onQuitRequested()) return;
    m_running = false;
}

void Application::quit(int exitCode) {
    for (auto& layer : m_layers)
        if (layer->onQuitRequested()) return;
    m_exitCode = exitCode;
    m_running = false;
}

AppLayer* Application::attachLayer(std::unique_ptr<AppLayer> layer) {
    AppLayer* raw = layer.get();
    m_layers.push_back(std::move(layer));
    raw->onAttach(*this);
    return raw;
}

std::unique_ptr<Scene> Application::replaceSceneNow(std::unique_ptr<Scene> scene) {
    m_pendingScene.reset();
    if (m_scene) m_scene->onExit();
    std::unique_ptr<Scene> old = std::move(m_scene);
    m_scene = std::move(scene);
    if (m_scene) {
        m_scene->m_app = this;
        applyScenePhysics(*m_scene);
        m_scene->onEnter();
    }
    return old;
}

void Application::setTimeScale(float scale) {
    m_timeScale = scale > 0.0f ? (scale < 100.0f ? scale : 100.0f) : 0.0f;
}

void Application::applyScenePhysics(Scene& scene) const {
    scene.physics().setGravity(m_project.gravity);
    scene.physics().setLayerCollisionMatrix(m_project.collisionMatrix());
}

void Application::applyProjectSettings(const ProjectSettings& settings) {
    m_project = settings;
    m_inputMap = settings.input;
    m_timestep.setStepSeconds(1.0 / (settings.fixedHz > 0.0 ? settings.fixedHz : 60.0));
    if (m_renderer) m_renderer->setSettings(settings.render);
    if (m_audio)
        for (size_t i = 0; i < settings.busVolumes.size() && i < static_cast<size_t>(kBusCount); ++i)
            m_audio->setBusVolume(static_cast<Bus>(i), settings.busVolumes[i]);
    if (m_scene) applyScenePhysics(*m_scene);
}

bool Application::loadProjectSettings(const std::string& projectDir) {
    ProjectSettings settings;
    std::vector<std::string> errors;
    const std::string path = ProjectSettings::pathIn(projectDir);
    const bool loaded = settings.load(path, &errors);
    for (const std::string& e : errors) SD_WARN("Project settings: {}", e);
    if (!loaded) return false;
    applyProjectSettings(settings);
    SD_INFO("Project settings: {} ('{}', {} input actions)", path, settings.name, settings.input.actions().size());
    return true;
}

void Application::applyPendingScene() {
    if (!m_pendingScene) return;
    const bool keysOnly = m_scene && m_scene->ui().focusVisible(); // came here without the mouse: shows where the focus is
    if (m_scene) m_scene->onExit();
    m_scene = std::move(m_pendingScene);
    m_scene->m_app = this;
    m_scene->ui().setFocusVisible(keysOnly);
    applyScenePhysics(*m_scene);
    m_scene->onEnter();
}

void Application::pumpEvents() {
    SD_PROFILE_SCOPE("Events");
    m_input.beginFrame();
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        bool consumed = false;
        for (auto& layer : m_layers) consumed = layer->onEvent(ev) || consumed;
        const bool isRelease = ev.type == SDL_EVENT_KEY_UP || ev.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                               ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP || ev.type == SDL_EVENT_GAMEPAD_REMOVED;
        if (consumed && !isRelease && ev.type != SDL_EVENT_QUIT && ev.type != SDL_EVENT_WINDOW_FOCUS_LOST) continue;
        switch (ev.type) {
        case SDL_EVENT_QUIT: m_running = false; break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (!ev.key.repeat) m_input.onKey(ev.key.scancode, ev.type == SDL_EVENT_KEY_DOWN);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            m_input.onMouseButton(toMouseButton(ev.button.button), ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            m_input.onMouseMove({ev.motion.x, ev.motion.y}, {ev.motion.xrel, ev.motion.yrel});
            break;
        case SDL_EVENT_MOUSE_WHEEL: m_input.onMouseWheel(ev.wheel.y); break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: m_input.onFocusLost(); break;
        case SDL_EVENT_TEXT_INPUT: m_input.onTextInput(ev.text.text ? ev.text.text : ""); break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_GetGamepadFromID(ev.gdevice.which) != nullptr || SDL_OpenGamepad(ev.gdevice.which)) {
                const char* name = SDL_GetGamepadNameForID(ev.gdevice.which);
                SD_INFO("Gamepad connected: {}", name ? name : "?");
                m_input.onGamepadAdded(ev.gdevice.which);
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (SDL_Gamepad* pad = SDL_GetGamepadFromID(ev.gdevice.which)) SDL_CloseGamepad(pad);
            m_input.onGamepadRemoved(ev.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            m_input.onGamepadButton(ev.gbutton.which, static_cast<GamepadButton>(ev.gbutton.button),
                                    ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            m_input.onGamepadAxis(ev.gaxis.which, static_cast<GamepadAxis>(ev.gaxis.axis),
                                  static_cast<float>(ev.gaxis.value) / 32767.0f);
            break;
        default: break;
        }
    }
}

void Application::updateUi(float dt) {
    // The scene's UI sees input before gameplay, so it can eat the clicks and keys it uses.
    if (m_scene && m_scene->hasUi()) {
        // The renderer's output size (the editor viewport while it is set), else the window.
        const ivec2 fs = m_renderer->frameSize();
        const vec2 screen = fs.x > 0 && fs.y > 0 ? vec2(fs)
                                                 : vec2(static_cast<float>(m_window->width()), static_cast<float>(m_window->height()));
        m_scene->ui().update(m_input, screen, dt);
    }
    // Text fields ask for typed text; SDL only sends it between Start/StopTextInput.
    if (m_input.textInputWanted() != m_textInputOn) {
        m_textInputOn = m_input.textInputWanted();
        if (m_textInputOn) SDL_StartTextInput(m_window->handle());
        else SDL_StopTextInput(m_window->handle());
    }
}

void Application::drawDebugOverlay() {
    Overlay2D& ov = m_renderer->overlay();
    const RenderStats& s = m_renderer->stats();
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%.0f fps  %.2f ms\ndraws %u  instances %u  tris %u  lights %u\n%s",
                  m_timing.fps, m_timing.frameSeconds * 1000.0, s.drawCalls, s.instances, s.triangles, s.lights,
                  m_gpu->backendName());
    // The slowest profile scopes (per-frame totals averaged over ~2 s; nested scopes overlap).
    // Left out under --frames, whose output must be deterministic (golden-image tests): real timings never are.
    std::string text = buf;
    if (s.rayTracing) text += "\nray traced";
    if (s.dlss) {
        std::snprintf(buf, sizeof(buf), "\nDLSS%s  %dx%d -> %dx%d", s.rayReconstruction ? " Ray Reconstruction" : "", s.renderSize.x,
                      s.renderSize.y, m_renderer->frameSize().x, m_renderer->frameSize().y);
        text += buf;
    }
    if (m_config.maxFrames <= 0) {
        for (const ProfileStats::Entry& e : ProfileStats::global().top(6)) {
            std::snprintf(buf, sizeof(buf), "\n%5.2f ms  %s", e.averageMs, e.name);
            text += buf;
        }
    }
    vec2 size = ov.measureText(text, 2.0f);
    ov.rect({8, 8}, size + vec2(12, 8), {0, 0, 0, 0.55f});
    ov.text({14, 12}, text, {0.9f, 1.0f, 0.9f, 1.0f}, 2.0f);
}

void Application::updateBenchmark(double frame) {
    constexpr double kWarmUp = 3.0;
    if (m_config.benchmarkSeconds <= 0.0) return;
    m_benchmarkTime += frame;
    if (m_benchmarkTime < kWarmUp) return;
    m_benchmarkFrames.push_back(static_cast<float>(frame * 1000.0));
    const GpuFrameTiming& gpu = m_renderer->gpuFrameTiming();
    if (gpu.frame != 0 && gpu.frame != m_benchmarkGpuLast) {
        m_benchmarkGpuLast = gpu.frame;
        ++m_benchmarkGpuFrames;
        for (const auto& pass : gpu.passes) {
            auto it = std::find_if(m_benchmarkPasses.begin(), m_benchmarkPasses.end(), [&](const auto& p) { return p.first == pass.name; });
            if (it == m_benchmarkPasses.end()) m_benchmarkPasses.emplace_back(pass.name, pass.gpuMs);
            else it->second += pass.gpuMs;
        }
    }
    if (m_benchmarkLast) {
        std::vector<float> sorted = m_benchmarkFrames;
        std::sort(sorted.begin(), sorted.end());
        const double total = std::accumulate(sorted.begin(), sorted.end(), 0.0);
        const size_t slow = std::max<size_t>(1, sorted.size() / 100);
        const double slowTotal = std::accumulate(sorted.end() - static_cast<std::ptrdiff_t>(slow), sorted.end(), 0.0);
        const RenderStats& s = m_renderer->stats();
        SD_INFO("Benchmark: {:.1f} fps average, {:.1f} fps 1% low, {:.2f} ms median over {} frames ({}x{} rendered, {}x{} shown, ray tracing {}, DLSS {}, "
                "Ray Reconstruction {})",
                static_cast<double>(sorted.size()) * 1000.0 / total, static_cast<double>(slow) * 1000.0 / slowTotal, sorted[sorted.size() / 2],
                sorted.size(), s.renderSize.x, s.renderSize.y, m_renderer->frameSize().x, m_renderer->frameSize().y, s.rayTracing ? "on" : "off",
                s.dlss ? "on" : "off", s.rayReconstruction ? "on" : "off");
        SD_INFO("  {} draws, {} instances, {} triangles", s.drawCalls, s.instances, s.triangles);
        for (const auto& [name, ms] : m_benchmarkPasses) SD_INFO("  {:<26}{:7.3f} ms", name, ms / static_cast<double>(m_benchmarkGpuFrames));
        m_running = false;
    } else if (m_benchmarkTime >= kWarmUp + m_config.benchmarkSeconds) {
        m_benchmarkLast = true;
    }
}

int Application::run() {
    if (!m_scene && !m_pendingScene) {
        SD_ERROR("Application::run called without a scene");
        return 1;
    }
    m_running = true;
    applyPendingScene();

    const u64 freq = SDL_GetPerformanceFrequency();
    u64 last = SDL_GetPerformanceCounter();
    while (m_running) {
        const float fixedDt = static_cast<float>(m_timestep.stepSeconds()); // project settings may change it
        u64 now = SDL_GetPerformanceCounter();
        double frame = static_cast<double>(now - last) / static_cast<double>(freq);
        last = now;
        // Headless test runs step at exactly the fixed rate so output is reproducible.
        if (m_config.maxFrames > 0) frame = m_timestep.stepSeconds();

        m_timing.frameSeconds = frame;
        m_timing.timeSeconds += frame;
        if (frame > 0.0) m_timing.fps = m_timing.fps * 0.95 + (1.0 / frame) * 0.05;

        updateBenchmark(frame);
        SD_PROFILE_FRAME(); // closes the previous frame (Tracy frame mark, ProfileStats history)
        pumpEvents();
        if (!m_running) break;
        m_assetWatcher.update(frame); // reloads happen here, outside any render pass
        {
            SD_PROFILE_SCOPE("Async uploads + job continuations");
            m_renderer->asyncLoader().update();                         // GPU uploads within their budget
            m_jobs->runMainThreadTasks(m_config.jobContinuationBudgetMs); // e.g. streamed cells
        }
        if (m_input.pressed(SDL_SCANCODE_F3)) m_showDebug = !m_showDebug;
        updateUi(static_cast<float>(frame));

        const double simFrame = frame * static_cast<double>(m_timeScale); // game time (setTimeScale)
        if (!m_paused) {
            m_timestep.advance(simFrame);
            {
                SD_PROFILE_SCOPE("Fixed steps");
                while (m_timestep.step()) {
                    m_scene->world().snapshotTransforms();
                    m_scene->fixedUpdate(fixedDt);
                    m_scene->scriptFixedUpdate(fixedDt); // scripts see the C++ gameplay's results...
                    m_scene->navigation().step(fixedDt); // agents walk toward what gameplay asked for
                    m_scene->fluids().setJobSystem(m_jobs.get());
                    m_scene->fluids().step(fixedDt);     // liquids flow around the bodies and push them
                    m_scene->physics().step(fixedDt);    // ...and physics the velocities and forces of all three
                    m_scene->scriptContacts();           // onContact for this step's contact events
                    m_input.consumeStepEdges();
                    m_timing.fixedSteps++;
                }
            }
            // Before Scene::update, so it can read this frame's joints (jointWorldMatrix).
            updateAnimators(m_scene->world(), static_cast<float>(simFrame)); // profiled as "Animation"
            updateParticles(m_scene->world(), static_cast<float>(simFrame), static_cast<float>(m_timestep.alpha()),
                            &m_scene->physics()); // profiled as "Particles"
            SD_PROFILE_SCOPE("Scene update");
            m_scene->update(static_cast<float>(simFrame));
            m_scene->scriptUpdate(static_cast<float>(simFrame));
            // After the game's camera code, so a playing cutscene's camera wins.
            updateCutscenes(m_scene->world(), static_cast<float>(simFrame), &m_scene->camera, m_audio.get(),
                            m_scene->hasScripts() ? &m_scene->scripts() : nullptr);
            m_scene->tweens.update(static_cast<float>(simFrame));
            m_saves->addPlayTime(frame);
        } else {
            // Paused: no simulation, and no interpolation smear on edited transforms.
            m_scene->world().snapshotTransforms();
            if (m_stepOnce) {
                SD_PROFILE_SCOPE("Fixed steps");
                m_scene->fixedUpdate(fixedDt);
                m_scene->scriptFixedUpdate(fixedDt);
                m_scene->navigation().step(fixedDt);
                m_scene->fluids().setJobSystem(m_jobs.get());
                m_scene->fluids().step(fixedDt);
                m_scene->physics().step(fixedDt); // after gameplay set velocities and forces
                m_scene->scriptContacts();
                m_input.consumeStepEdges();
                m_timing.fixedSteps++;
            }
        }
        m_stepOnce = false;
        {
            SD_PROFILE_SCOPE("Tweens + audio + layers");
            m_tweens.update(static_cast<float>(frame));
            updateAudio(*m_audio, m_scene->world(), m_scene->camera, &m_scene->physics(), static_cast<float>(frame));
            m_audio->update(static_cast<float>(frame));
            for (auto& layer : m_layers) layer->onFrame(static_cast<float>(frame));
        }

        if (!m_window->minimized()) {
            bool lastFrame = m_config.maxFrames > 0 && m_timing.frameIndex + 1 >= static_cast<u64>(m_config.maxFrames);
            if ((lastFrame || m_benchmarkLast) && !m_config.capturePath.empty()) m_renderer->requestCapture(m_config.capturePath);
            else if (s_captureFrom >= 0 && m_timing.frameIndex >= static_cast<u64>(s_captureFrom) && !m_config.capturePath.empty()) {
                // --capture-from 200 --capture a.png: every picture from there on, a.00200.png and so on, to look for flicker.
                char number[16];
                std::snprintf(number, sizeof(number), ".%05llu", static_cast<unsigned long long>(m_timing.frameIndex));
                std::string path = m_config.capturePath;
                const size_t dot = path.rfind('.');
                m_renderer->requestCapture(path.insert(dot == std::string::npos ? path.size() : dot, number));
            }
            const float alpha = m_paused ? 1.0f : static_cast<float>(m_timestep.alpha());
            {
                SD_PROFILE_SCOPE("Scene render");
                bool drawn = false;
                m_renderer->setBakedLighting(m_scene->bakedLighting); // re-uploaded only when it changes
                for (auto& layer : m_layers) {
                    if (!drawn) drawn = layer->onRender(*m_renderer, alpha);
                }
                if (!drawn) m_scene->render(*m_renderer, alpha);
                if (m_scene->hasUi()) m_scene->ui().render(*m_renderer); // after the scene's own overlay
                if (m_scene->physics().debugDraw()) m_scene->physics().drawDebug(*m_renderer); // PhysicsWorld::setDebugDraw
                if (m_scene->navigation().debugDraw()) m_scene->navigation().drawDebug(*m_renderer); // Navigation::setDebugDraw
                if (m_scene->fluids().debugDraw()) m_scene->fluids().drawDebug(*m_renderer); // FluidSystem::setDebugDraw
                if (m_showDebug) drawDebugOverlay();
            }
            m_renderer->setFrameTime(static_cast<float>(frame)); // drives fog drift, grain, eye adaptation
            m_renderer->endFrame(); // profiled as "Renderer::endFrame"
        } else {
            SDL_Delay(16);
        }

        m_scene->scriptCollectDestroyed(); // destroy(self) while the entities are still valid
        m_scene->world().flushDestroyed();
        m_saves->processRequests(*this); // save.quicksave() / quickload() from scripts, requestSave / requestLoad
        applyPendingScene();

        m_timing.frameIndex++;
        if (m_config.maxFrames > 0 && m_timing.frameIndex >= static_cast<u64>(m_config.maxFrames)) m_running = false;
    }
    // Closing: the scripts and the scene may save (save.save in onQuit runs right here).
    if (m_scene) {
        m_scene->scriptQuit();
        m_scene->onQuit();
        m_saves->cancelLoadRequest();
        m_saves->setThumbnailsEnabled(false); // no frame follows to capture one
        m_saves->processRequests(*this);
        m_saves->setThumbnailsEnabled(true);
    }
    return m_exitCode;
}

} // namespace sd
