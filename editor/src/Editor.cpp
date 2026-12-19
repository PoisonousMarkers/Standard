#include "Editor.h"
#include "AudioTools.h"
#include "FluidTools.h"
#include "NavigationTools.h"
#include "TerrainTools.h"
#include "LightingTools.h"
#include "AnimationPreview.h"
#include "BuildDialog.h"
#include "ProjectSettingsPanel.h"
#include "MaterialEditor.h"
#include "ScriptTools.h"
#include "ParticleWidgets.h"
#include "RemoteControl.h"
#include "Theme.h"
#include "Thumbnails.h"
#include "TimelinePanel.h"
#include "UiEditor.h"
#include "gameplay/GameplayComponents.h"
#include "rhi/GpuDevice.h"
#include "scene/SceneRegistry.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <ImGuizmo.h> // after imgui.h
#include <nlohmann/json.hpp>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include <imgui_internal.h> // DockBuilder
#include <imgui_stdlib.h>
#include <stb_image_write.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {
constexpr size_t kMaxUndo = 200;

std::string withSlash(std::string dir) {
    if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
    return dir;
}

bool isInputEvent(Uint32 type) {
    switch (type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_WHEEL: return true;
    default: return false;
    }
}
} // namespace

Editor::Editor(EditorOptions options) : m_options(std::move(options)) {}

Editor::~Editor() = default;

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void Editor::onAttach(Application& app) {
    m_app = &app;
    installLogCapture();

    if (m_options.projectDir.empty()) m_options.projectDir = assets::root();
    std::error_code ec;
    m_options.projectDir = withSlash(fs::absolute(m_options.projectDir, ec).generic_string());
    fs::create_directories(m_options.projectDir, ec);
    assets::setRoot(m_options.projectDir); // play mode loads sounds etc. from the project
    SD_INFO("Editor project folder: {}", m_options.projectDir);
    registerGameplayComponents();
    registerGameplayInspectors();
    registerParticleInspectors();
    registerScriptInspector();
    registerAnimationInspectors();
    registerMaterialInspector();
    registerAudioInspectors();
    registerFluidInspectors();
    registerTimelineInspector();
    registerLightingInspectors();
    reloadGameData();
    reloadProject(); // project.json: input map, physics, render defaults (applied to the app)

    IMGUI_CHECKVERSION();
    m_imgui = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    m_iniPath = assets::baseDir() + "editor_layout.ini";
    io.IniFilename = m_iniPath.c_str();
    m_firstLayout = !fs::exists(m_iniPath, ec);

    // Preferences (theme, scale, recent scenes...) live next to the layout.
    m_prefsPath = m_options.prefsPath.empty() ? assets::baseDir() + "editor_prefs.json" : m_options.prefsPath;
    m_prefs.load(m_prefsPath);
    if (m_prefs.layoutVersion != EditorPrefs::kCurrentLayoutVersion) {
        // Window ids changed since this layout was saved: start from the default layout.
        m_firstLayout = true;
        m_prefs.layoutVersion = EditorPrefs::kCurrentLayoutVersion;
        savePrefs();
    }
    m_view.moveSpeed = m_prefs.flySpeed;

    // Scale the UI with the display's content scale (high-DPI laptops), times the user's UI scale.
    float scale = SDL_GetWindowDisplayScale(app.window().handle());
    if (scale <= 0.0f) scale = 1.0f;
    m_dpiScale = scale;
    theme::loadFonts();
    setupStyle();
    registerCommands();
    m_thumbs = std::make_unique<Thumbnails>(*this);

    ImGui_ImplSDL3_InitForSDLGPU(app.window().handle());
    ImGui_ImplSDLGPU3_InitInfo info{};
    info.Device = app.gpu().handle();
    info.ColorTargetFormat = app.gpu().swapchainFormat();
    info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    ImGui_ImplSDLGPU3_Init(&info);
    m_imguiBackendsReady = true;

    app.renderer().setUiPass([this](SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* sc, u32 w, u32 h) { renderUi(cmd, sc, w, h); });
    app.renderer().setViewportSize({64, 64});
    app.setDebugOverlayVisible(false);
    app.setSimulationPaused(true);

    // The editor edits a plain scene of its own; whatever was running is replaced.
    app.replaceSceneNow(std::make_unique<Scene>());

    m_tabs[0].id = 1;
    bool restored = false;
    if (m_options.restoreTabs && !m_prefs.openScenes.empty()) {
        // The tabs that were open last time (those whose files still exist), in order.
        const std::vector<std::string> open = m_prefs.openScenes;
        const int active = m_prefs.activeScene;
        std::error_code exists;
        for (const std::string& path : open)
            if (fs::exists(path, exists) && openScene(path)) restored = true;
        if (restored && active >= 0 && active < static_cast<int>(open.size()))
            if (const int tab = findTab(open[static_cast<size_t>(active)]); tab >= 0) switchTab(tab);
        if (restored) SD_INFO("Reopened {} scene tab(s)", tabCount());
    }
    if (!restored) {
        if (m_options.openScene.empty() || !openScene(m_options.openScene)) doNew();
    }
    if (m_options.onStart) m_options.onStart(*this);
    updateAudioTools(*this); // Edit mode is silent from the first frame
    if (m_options.remotePort > 0) m_remote = std::make_unique<RemoteControl>(*this, m_options.remotePort);
    updateTitle();
}

void Editor::onDetach() {
    if (!m_app) return;
    restoreViewRender();
    m_remote.reset();
    shutdownBuild(); // a running build is cancelled
    if (m_projectSaveTimer >= 0.0f) saveProject(); // a change that hadn't been written yet
    m_app->renderer().setUiPass({});
    SDL_WaitForGPUIdle(m_app->gpu().handle());
    m_thumbs.reset();       // GPU textures
    shutdownUiEditor();     // canvas targets
    shutdownAssetBrowser(); // cached sounds
    shutdownAudioTools(*this); // sound preview, cached sounds
    shutdownNavigationTools(*this); // navmesh preview mesh
    shutdownTerrainTools();
    clearPrefabCache();     // prefab files loaded for comparing (their meshes)
    clearMaterialPreviews();  // preview textures
    stopAnimationPreview(*this); // the preview Animator holds a model
    if (m_imguiBackendsReady) {
        ImGui_ImplSDLGPU3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        m_imguiBackendsReady = false;
    }
    if (m_imgui) ImGui::DestroyContext(m_imgui);
    m_imgui = nullptr;
    m_editScene.reset();
}

void Editor::setupStyle() { theme::apply(m_prefs, m_dpiScale); }

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

World& Editor::world() { return m_app->scene()->world(); }

Environment& Editor::environment() {
    // Edit mode: the saved settings are the truth (the edit scene copies them
    // when rendering). Playing: the running game's environment.
    if (m_mode == Mode::Edit) return m_settings.environment;
    return m_app->scene()->environment;
}

MeshLibrary& Editor::meshes() { return m_app->renderer().meshes(); }

SerializeContext Editor::serializeContext() {
    SerializeContext ctx;
    ctx.meshes = &meshes();
    Renderer* r = &m_app->renderer();
    ctx.loadModel = [r](const std::string& path) { return r->loadModel(path); };
    ctx.loadTexture = [r](const std::string& path, bool srgb) { return r->loadTexture(path, srgb); };
    return ctx;
}

std::string Editor::entityLabel(Entity e) {
    if (auto* n = world().tryGet<Name>(e); n && !n->value.empty()) return n->value;
    return "Entity " + std::to_string(entt::to_integral(e));
}

std::string Editor::resolvePath(const std::string& path) const {
    fs::path p(path);
    if (p.is_relative()) p = fs::path(m_options.projectDir) / p;
    return p.lexically_normal().generic_string();
}


// ---------------------------------------------------------------------------
// Scene files
// ---------------------------------------------------------------------------

void Editor::newScene() { newSceneTab(); }

void Editor::doNew() {
    if (playing()) stop();
    ++m_sceneSerial;
    m_app->replaceSceneNow(std::make_unique<Scene>());
    m_settings = SceneSettings{};
    m_settings.environment.clearColor = color::hex(0x15171d);
    m_settings.environment.ambient = color::hex(0x2a2d38);
    m_settings.camera.position = {0.0f, 4.0f, 8.0f};
    m_settings.camera.lookAt({0.0f, 0.5f, 0.0f});

    // A small starter scene so there is something to look at.
    World& w = world();
    MeshLibrary& lib = meshes();
    Entity floor = w.create(Transform{{0, 0, 0}, quat(1, 0, 0, 0), vec3(20.0f, 1.0f, 20.0f)}, "Floor");
    w.add<MeshRenderer>(floor, lib.get("plane"), solidMaterial(color::hex(0x3a3f4f, 1.0f)));
    Entity cube = w.create(Transform{{0, 0.5f, 0}, quat(1, 0, 0, 0), vec3(1.0f)}, "Cube");
    w.add<MeshRenderer>(cube, lib.get("cube"), solidMaterial(color::hex(0xc98f5a, 1.0f)));
    Entity light = w.create(Transform{{2.0f, 3.0f, 2.0f}, quat(1, 0, 0, 0), vec3(1.0f)}, "Light");
    w.add<PointLightComponent>(light, PointLightComponent{color::hex(0xffe2b8), 2.5f, 14.0f});

    m_scenePath.clear();
    m_undo.clear();
    m_redo.clear();
    m_undoLabels.clear();
    m_redoLabels.clear();
    clearSelection();
    m_hidden.clear();
    m_locked.clear();
    m_dirty = false;
    ++m_changeSerial;
    m_savedState = snapshot();
    m_savedStep = -1; // never saved
    m_view.camera = m_settings.camera;
    m_view.camera.position = {4.0f, 4.0f, 7.0f};
    m_view.camera.lookAt({0.0f, 0.5f, 0.0f});
    m_view.flying = false;
    vec3 f = m_view.camera.forward();
    m_view.yaw = std::atan2(-f.x, -f.z);
    m_view.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
}

bool Editor::openScene(const std::string& path) {
    // Scene tabs (SceneTabs.cpp): a scene that is open already gets its tab back; a new one
    // gets a new tab, unless this tab is an untouched untitled scene (the one at start).
    const std::string full = resolvePath(path);
    const int open = findTab(full);
    if (open >= 0 && open != m_activeTab) return switchTab(open);
    const bool reuse = open == m_activeTab || (m_scenePath.empty() && !m_dirty && m_undo.empty() && m_redo.empty());
    if (!reuse) return openSceneInNewTab(full);
    if (m_dirty) {
        m_pendingOpen = path;
        m_askDiscard = true;
        return true;
    }
    doOpen(path);
    return !m_scenePath.empty() && resolvePath(path) == m_scenePath;
}

void Editor::doOpen(const std::string& path) {
    std::string full = resolvePath(path);
    auto scene = std::make_unique<Scene>();
    SceneSettings settings;
    SceneResult r = loadSceneFile(full, scene->world(), &settings, serializeContext());
    if (!r) {
        SD_ERROR("Could not open scene {}: {}", full, r.error);
        notify("Could not open " + fs::path(full).filename().string() + ": " + r.error, NotifyKind::Error);
        return;
    }
    if (playing()) stop();
    m_app->replaceSceneNow(std::move(scene));
    ++m_sceneSerial;
    m_settings = settings;
    m_scenePath = full;
    m_undo.clear();
    m_redo.clear();
    m_undoLabels.clear();
    m_redoLabels.clear();
    clearSelection();
    m_hidden.clear();
    m_locked.clear();
    // Prefab instances take their contents from the prefab files as they are now
    // (each keeps its root's Transform and Name).
    if (const int refreshed = refreshPrefabInstances(); refreshed > 0) SD_INFO("Refreshed {} prefab instance(s)", refreshed);
    m_dirty = false;
    ++m_changeSerial;
    m_savedState = snapshot();
    m_savedStep = 0;
    m_view.camera = m_settings.camera;
    vec3 f = m_view.camera.forward();
    m_view.yaw = std::atan2(-f.x, -f.z);
    m_view.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
    SD_INFO("Opened scene {} ({} entities)", full, r.entities.size());
    m_autosaveTimer = 0.0f;
    m_prefs.addRecent(full);
    savePrefs();
    notify("Opened " + fs::path(full).filename().string(), NotifyKind::Info);
}

bool Editor::saveScene() {
    if (m_scenePath.empty()) {
        requestSaveAs();
        return false;
    }
    return saveSceneAs(m_scenePath);
}

bool Editor::saveSceneAs(const std::string& path) {
    std::string full = resolvePath(path);
    std::error_code ec;
    fs::create_directories(fs::path(full).parent_path(), ec);
    // Always save the edit world, even while playing.
    World& editWorld = m_editScene ? m_editScene->world() : world();
    capturePrefabOverrides(editWorld);
    saveTerrains(*this, editWorld); // sidecar files first: this may give a new terrain its path
    SceneResult r = saveSceneFile(full, editWorld, m_settings, serializeContext());
    if (!r) {
        SD_ERROR("Could not save scene {}: {}", full, r.error);
        notify("Could not save " + fs::path(full).filename().string() + ": " + r.error, NotifyKind::Error);
        return false;
    }
    m_scenePath = full;
    SD_INFO("Saved scene {}", full);
    if (!saveGameData()) { // stays dirty: the data still needs saving
        notify("Saved the scene, but the game data could not be written", NotifyKind::Error);
        return false;
    }
    m_dirty = false;
    m_autosaveTimer = 0.0f;
    fs::remove(autosavePath(), ec); // the backup is older than what was just saved
    m_prefs.addRecent(full);
    savePrefs();
    notify("Saved " + fs::path(full).filename().string(), NotifyKind::Success);
    m_savedState = snapshot();
    m_savedStep = historyPosition();
    saveOpenTabsToPrefs(); // the tab may have a new path
    return true;
}

// ---------------------------------------------------------------------------
// Game data
// ---------------------------------------------------------------------------

std::string Editor::dataJson() const {
    Json j;
    m_data.toJson(j);
    return j.dump();
}

bool Editor::reloadGameData() {
    std::vector<std::string> errors;
    GameData data;
    bool ok = data.load(m_options.projectDir, &errors);
    for (const std::string& e : errors) SD_ERROR("Game data: {}", e);
    m_data = std::move(data);
    m_dataSaved = dataJson();
    SD_INFO("Game data: {} items, {} npcs, {} sequences", m_data.items.size(), m_data.npcs.size(), m_data.sequences.size());
    for (const std::string& problem : m_data.lint()) SD_WARN("Game data: {}", problem);
    return ok;
}

bool Editor::gameDataChanged() const { return dataJson() != m_dataSaved; }

bool Editor::saveGameData() {
    std::string now = dataJson();
    if (now == m_dataSaved) return true;
    if (!m_data.save(m_options.projectDir)) {
        SD_ERROR("Could not save game data to {}data", m_options.projectDir);
        return false;
    }
    m_dataSaved = std::move(now);
    SD_INFO("Saved game data to {}data", m_options.projectDir);
    return true;
}

// ---------------------------------------------------------------------------
// Undo
// ---------------------------------------------------------------------------

std::string Editor::snapshot() {
    World& editWorld = m_editScene ? m_editScene->world() : world();
    capturePrefabOverrides(editWorld); // so the step (and a saved scene) has the overrides as they are
    Json j = Json::object();
    j["scene"] = sceneToJson(editWorld, m_settings, serializeContext());
    Json data;
    m_data.toJson(data);
    j["data"] = std::move(data);
    terrainSnapshotTags(editWorld, j); // which state each terrain's heights are in (TerrainTools.cpp)
    return j.dump();
}

void Editor::restoreSnapshot(const std::string& text) {
    World& w = world();
    TerrainRestoreScope terrains(w); // the heights live outside the snapshot (TerrainTools.cpp)
    w.clear();
    Json json = Json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object() || !json.contains("scene")) {
        SD_ERROR("Undo failed: broken snapshot");
        return;
    }
    SceneResult r = sceneFromJson(json["scene"], w, &m_settings, serializeContext());
    if (!r) SD_ERROR("Undo failed: {}", r.error);
    terrains.apply(w, json);
    ++m_changeSerial;
    if (auto it = json.find("data"); it != json.end()) {
        std::vector<std::string> errors;
        GameData data;
        data.fromJson(*it, &errors);
        for (const std::string& e : errors) SD_WARN("Undo: game data: {}", e);
        m_data = std::move(data);
    }
    pruneSelection();
    // Undoing (or redoing) back to what is on disk leaves nothing to save.
    m_dirty = text != m_savedState || gameDataChanged();
}

void Editor::recordUndo(const std::string& label, const std::string& mergeKey) {
    if (playing()) return;
    if (!mergeKey.empty() && mergeKey == m_undoMergeKey) return;
    m_undoMergeKey = mergeKey;
    if (m_savedStep > historyPosition()) m_savedStep = -1; // the saved state was a redo step, dropped below
    m_undo.push_back(snapshot());
    m_undoLabels.push_back(label);
    if (m_undo.size() > kMaxUndo) {
        m_undo.erase(m_undo.begin());
        m_undoLabels.erase(m_undoLabels.begin());
        if (m_savedStep >= 0) --m_savedStep; // -1 once the saved state itself is dropped
    }
    m_redo.clear();
    m_redoLabels.clear();
}

void Editor::undo() {
    if (playing() || m_undo.empty()) return;
    m_redo.push_back(snapshot());
    m_redoLabels.push_back(m_undoLabels.back());
    std::string s = std::move(m_undo.back());
    SD_INFO("Undo: {}", m_undoLabels.back());
    m_undo.pop_back();
    m_undoLabels.pop_back();
    m_undoMergeKey.clear();
    restoreSnapshot(s);
}

void Editor::redo() {
    if (playing() || m_redo.empty()) return;
    m_undo.push_back(snapshot());
    m_undoLabels.push_back(m_redoLabels.back());
    std::string s = std::move(m_redo.back());
    SD_INFO("Redo: {}", m_redoLabels.back());
    m_redo.pop_back();
    m_redoLabels.pop_back();
    m_undoMergeKey.clear();
    restoreSnapshot(s);
}

// ---------------------------------------------------------------------------
// Entity commands
// ---------------------------------------------------------------------------

Entity Editor::createEntity(const std::string& preset, Entity parent) {
    recordUndo("Create " + preset);
    World& w = world();
    std::string name = preset == "empty"              ? "Entity"
                       : preset == "light"            ? "Point Light"
                       : preset == "spotLight"        ? "Spot Light"
                       : preset == "reflectionProbe"  ? "Reflection Probe"
                       : preset == "lightProbeVolume" ? "Light Probe Volume"
                                                      : preset;
    if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));

    Transform t;
    if (parent == kNullEntity || !w.valid(parent)) {
        // Drop it where the camera looks: on the ground plane, or 6 m ahead.
        const Camera& cam = m_view.camera;
        vec3 f = cam.forward();
        float dist = 6.0f;
        if (f.y < -0.05f) dist = math::clamp(-cam.position.y / f.y, 1.0f, 30.0f);
        t.position = cam.position + f * dist;
        t.position = glm::round(t.position * 2.0f) / 2.0f;
        if (preset == "cube" || preset == "sphere") t.position.y = std::max(t.position.y, 0.5f);
        if (preset == "light" || preset == "spotLight") t.position.y = std::max(t.position.y, 2.0f);
        if (preset == "spotLight") t.position.y = std::max(t.position.y, 4.0f); // looking down (rotation below)
        if (preset == "reflectionProbe" || preset == "lightProbeVolume") t.position.y = std::max(t.position.y, 2.0f);
    }
    if (preset == "spotLight") t.rotation = glm::angleAxis(math::radians(-90.0f), vec3(1.0f, 0.0f, 0.0f)); // shine down
    Entity e = w.create(t, name);
    if (preset == "cube" || preset == "sphere" || preset == "plane") {
        w.add<MeshRenderer>(e, meshes().get(preset), solidMaterial(vec4(0.8f, 0.8f, 0.8f, 1.0f)));
    } else if (preset == "light") {
        w.add<PointLightComponent>(e, PointLightComponent{vec3(1.0f, 0.9f, 0.75f), 2.0f, 10.0f});
    } else if (preset == "spotLight") {
        PointLightComponent light{vec3(1.0f, 0.9f, 0.75f), 4.0f, 12.0f};
        light.spotAngle = 45.0f;
        w.add<PointLightComponent>(e, light);
    } else if (preset == "reflectionProbe") {
        w.add<ReflectionProbe>(e, ReflectionProbe{});
    } else if (preset == "lightProbeVolume") {
        w.add<LightProbeVolume>(e, LightProbeVolume{});
    }
    if (parent != kNullEntity && w.valid(parent)) w.setParent(e, parent, false);
    select(e);
    markDirty();
    return e;
}

Entity Editor::duplicate(Entity e) {
    World& w = world();
    if (!w.valid(e)) return kNullEntity;
    recordUndo("Duplicate");
    SerializeContext ctx = serializeContext();
    SceneResult r = instantiate(w, entitiesToJson(w, {e}, ctx), ctx);
    if (!r || r.roots.empty()) {
        SD_ERROR("Duplicate failed: {}", r.error);
        return kNullEntity;
    }
    Entity copy = r.roots.front();
    if (auto* n = w.tryGet<Name>(copy)) n->value += " (copy)";
    select(copy);
    markDirty();
    return copy;
}

void Editor::destroy(Entity e) {
    World& w = world();
    if (!w.valid(e)) return;
    recordUndo("Delete " + entityLabel(e));
    w.destroyWithChildren(e);
    pruneSelection(); // the entity and its children are pending destroy now
    markDirty();
}

void Editor::paste() {
    std::string text = m_clipboard;
    if (char* clip = SDL_GetClipboardText()) {
        if (std::string(clip).find("standard.entities") != std::string::npos) text = clip;
        SDL_free(clip);
    }
    if (text.empty()) return;
    recordUndo("Paste");
    SceneResult r = instantiateFromString(world(), text, serializeContext());
    if (!r) {
        SD_WARN("Paste failed: {}", r.error);
        return;
    }
    if (!r.roots.empty()) setSelection(r.roots, r.roots.front());
    markDirty();
}

bool Editor::reparent(Entity child, Entity newParent) {
    World& w = world();
    if (!w.valid(child)) return false;
    if (newParent != kNullEntity && (newParent == child || !w.valid(newParent) || w.isAncestor(child, newParent))) return false;
    if (w.parent(child) == newParent) return true;
    recordUndo("Reparent");
    bool ok = w.setParent(child, newParent, true);
    markDirty();
    return ok;
}

// ---------------------------------------------------------------------------
// Play mode
// ---------------------------------------------------------------------------

void Editor::play() {
    if (m_mode == Mode::Paused) {
        pause(false);
        return;
    }
    if (playing()) return;
    stopAnimationPreview(*this); // editor-only previews never reach the game
    if (m_prefs.consoleClearOnPlay) clearLog();
    std::unique_ptr<Scene> scene;
    if (!m_settings.sceneType.empty()) {
        scene = createScene(m_settings.sceneType);
        if (!scene) SD_WARN("Scene type '{}' isn't registered in this build; playing as a plain scene", m_settings.sceneType);
    }
    if (!scene) scene = std::make_unique<Scene>();

    // Copy the edit world into the play scene with the same entity ids.
    SerializeContext ctx = serializeContext();
    SceneSettings settings;
    TerrainPlayScope terrains(world()); // the game gets copies of the (unsaved) terrain heights
    SceneResult r = sceneFromJson(sceneToJson(world(), m_settings, ctx), scene->world(), &settings, ctx);
    if (!r) {
        SD_ERROR("Play failed: {}", r.error);
        notify("Play failed: " + r.error, NotifyKind::Error);
        return;
    }
    scene->environment = settings.environment;
    scene->camera = settings.camera;
    if (m_playFromHere) preparePlayFromHere(*scene); // camera and PlayerStart at the view, before onEnter
    carryNavMeshIntoPlay(*this, *scene); // the baked navmesh (NavigationTools.cpp), before onEnter
    carryBakedLightingIntoPlay(*this, *scene); // baked probes (LightingTools.cpp)

    m_mode = Mode::Play;
    m_undoMergeKey.clear();
    m_keep.clear();
    m_app->setSimulationPaused(false);
    m_app->setTimeScale(m_timeScale);
    m_playStartSteps = m_app->timing().fixedSteps;
    m_editScene = m_app->replaceSceneNow(std::move(scene)); // runs the game's onEnter
    SD_INFO("Play ({}{})", m_settings.sceneType.empty() ? "plain scene" : m_settings.sceneType, m_playFromHere ? ", from the view" : "");
    if (ImGui::GetCurrentContext()->WithinFrameScope) ImGui::SetWindowFocus(kViewportWindow);
}

void Editor::pause(bool paused) {
    if (!playing()) return;
    m_mode = paused ? Mode::Paused : Mode::Play;
    m_app->setSimulationPaused(paused);
}

void Editor::step() {
    if (!playing()) return;
    pause(true);
    m_app->stepOnce();
}

void Editor::stop() {
    if (!playing() || !m_editScene) return;
    m_app->audio().stopAllSounds();
    m_app->audio().stopMusic(0.0f);
    m_app->window().setRelativeMouse(false);
    const std::vector<KeptValues> kept = captureKeptChanges(); // Keep Changes: values as the game left them
    m_app->replaceSceneNow(std::move(m_editScene)); // runs the game's onExit
    m_mode = Mode::Edit;
    m_app->setSimulationPaused(true);
    m_app->setTimeScale(1.0f);
    m_keep.clear();
    pruneSelection();
    SD_INFO("Stop");
    applyKeptChanges(kept); // one undo step
}

bool Editor::onQuitRequested() {
    if (m_exitRequested) return false;
    if (playing()) {
        m_stopRequested = true; // the game asked to quit: end Play instead
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

bool Editor::onEvent(SDL_Event& ev) {
    if (bindCaptureEvent(*this, ev)) return true; // Project Settings: "press to bind"
    ImGui_ImplSDL3_ProcessEvent(&ev);
    if (!isInputEvent(ev.type)) return false;

    if (ev.type == SDL_EVENT_MOUSE_MOTION && m_view.captured) {
        m_view.rawDelta += vec2(ev.motion.xrel, ev.motion.yrel);
        return true;
    }

    // While playing, the game gets input when the viewport has focus.
    if (playing() && m_view.focused && !ImGui::GetIO().WantTextInput) {
        if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == SDL_SCANCODE_F1 && (ev.key.mod & SDL_KMOD_SHIFT)) {
            m_view.releaseGame = true; // hand the mouse back to the editor (handled in onFrame)
            return true;
        }
        if (ev.type == SDL_EVENT_KEY_DOWN &&
            (ev.key.scancode == SDL_SCANCODE_F5 || ev.key.scancode == SDL_SCANCODE_F6 || ev.key.scancode == SDL_SCANCODE_F7 ||
             ((ev.key.scancode == SDL_SCANCODE_P || ev.key.scancode == SDL_SCANCODE_COMMA || ev.key.scancode == SDL_SCANCODE_PERIOD ||
               ev.key.scancode == SDL_SCANCODE_SLASH) &&
              (ev.key.mod & SDL_KMOD_ALT)))) {
            return true; // editor shortcut (play / pause / step / game speed), not for the game
        }
        if (ev.type == SDL_EVENT_MOUSE_MOTION) {
            ev.motion.x -= m_view.origin.x;
            ev.motion.y -= m_view.origin.y;
        }
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            ev.button.x -= m_view.origin.x;
            ev.button.y -= m_view.origin.y;
        }
        return false;
    }
    return true; // the editor owns the keyboard and mouse
}

void Editor::handleShortcuts() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    const bool gameHasKeys = playing() && m_view.focused;
    auto pressed = [&](ImGuiKeyChord chord, bool repeat) {
        if (chord == 0) return false;
        const ImGuiKey key = static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_);
        return (io.KeyMods & ImGuiMod_Mask_) == (chord & ImGuiMod_Mask_) && ImGui::IsKeyPressed(key, repeat);
    };
    // Collect first: a command may add commands while it runs.
    std::vector<std::string> fire;
    for (const Command& c : m_commands.all()) {
        if (gameHasKeys && !c.whileGameHasKeys) continue;
        if (pressed(c.chord, c.repeat) || pressed(c.chord2, c.repeat)) fire.push_back(c.id);
    }
    for (const std::string& id : fire) runCommand(id);
}

// While playing, a game may capture the mouse (relative mode) for mouse look. The editor
// takes it back when the viewport loses focus or on Shift+F1, and gives it back to the
// game when the viewport is clicked again.
void Editor::updatePlayMouse() {
    Window& win = m_app->window();
    if (!playing()) {
        m_gameMouseCaptured = false;
        if (win.relativeMouse() && !m_view.captured) win.setRelativeMouse(false); // a stopped game left it on
        return;
    }
    const bool release = m_view.releaseGame || !m_view.focused;
    if (m_view.releaseGame) {
        m_view.releaseGame = false;
        ImGui::SetWindowFocus(kHierarchyWindow);
        m_view.focused = false;
    }
    if (release && win.relativeMouse() && !m_view.captured) {
        m_gameMouseCaptured = true; // remember to restore it
        win.setRelativeMouse(false);
    } else if (!release && m_gameMouseCaptured) {
        m_gameMouseCaptured = false;
        win.setRelativeMouse(true);
    }
}

void Editor::onFrame(float dt) {
    SD_PROFILE_SCOPE("Editor UI");
    restoreViewRender(); // the viewport's shading overrides were for last frame's draw only
    finishCapture();
    if (m_stopRequested) {
        m_stopRequested = false;
        stop();
    }
    if (m_styleDirty) {
        m_styleDirty = false;
        setupStyle();
    }
    theme::setPlayTint(m_prefs, playing());
    if (!m_options.inputScript.empty()) runInputScript(m_options.inputScript, m_frames, m_app->window().handle());
    if (m_remote) m_remote->poll();
    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();

    pruneSelection();
    m_thumbs->update(); // makes a few asset thumbnails; before anything draws one
    handleShortcuts();
    // Edit mode: the particle preview of the selected emitters (ParticleWidgets.cpp).
    // Playing: the game's own physics shows its debug wireframes when the view asks for them.
    if (m_mode == Mode::Edit) updateParticleSimulation(*this, dt);
    else if (m_prefs.physicsDebug) m_app->scene()->physics().setDebugDraw(true);
    updateFluidPreview(*this, dt);     // water volumes keep their waves moving in Edit mode (FluidTools.cpp)
    updateAnimationPreview(*this, dt); // edit-mode clip preview (AnimationPreview.cpp); stops itself while playing
    updateTimelinePanel(*this, dt);    // timeline preview playback and sounds (TimelinePanel.cpp)
    updateScriptTools(*this);          // script checks on save, hot reload toasts (ScriptTools.cpp)
    drawDockspace();
    {
        SD_PROFILE_SCOPE("Viewport panel");
        drawViewport(*this);
    }
    updateViewportCamera(dt);
    updatePlayMouse();
    {
        SD_PROFILE_SCOPE("UI Editor panel");
        drawUiEditor(*this); // UiEditor.cpp: a tab beside the viewport
    }
    updateUiEditor(*this, dt); // its documents over the game in Play
    if (panels().hierarchy) {
        SD_PROFILE_SCOPE("Hierarchy panel");
        drawHierarchy(*this);
    }
    if (panels().inspector) {
        SD_PROFILE_SCOPE("Inspector panel");
        drawInspector(*this);
    }
    if (panels().scene) drawSceneSettings(*this);
    if (panels().assets) {
        SD_PROFILE_SCOPE("Assets panel");
        drawAssets(*this);
    }
    if (panels().console) {
        SD_PROFILE_SCOPE("Console panel");
        drawConsole(*this);
    }
    if (panels().stats) drawStats(*this);
    if (panels().render) drawRenderSettings(*this);
    if (panels().gameData) drawGameData(*this);
    if (panels().flags) drawFlags(*this);
    if (panels().history) drawHistory(*this);
    // GPU pass timings (render/GpuTimer.h) while something shows them: the Profiler, the
    // viewport's stats or the Stats panel.
    app().renderer().setGpuTiming(panels().profiler || viewport().showStats || panels().stats);
    drawProfiler(*this); // records while open (ProfilerPanel.cpp)
    drawTimelinePanel(*this); // TimelinePanel.cpp
    if (panels().audioMixer) drawAudioMixer(*this);
    updateNavigationTools(*this, dt); // background navmesh bake, loading the scene's baked navmesh
    if (panels().navigation) drawNavigationPanel(*this);
    updateTerrainTools(*this); // the Terrain panel (TerrainTools.cpp)
    updateLightingTools(*this); // a running lighting bake, loading the scene's baked lighting
    if (panels().lighting) drawLightingWindow(*this);
    drawProjectSettings(*this);
    updateBuild(*this); // streams a running build's output (the dialog may be closed)
    drawBuildDialog(*this);
    if (!m_options.focusWindow.empty() && m_frames >= 2) {
        // Comma-separated: one per frame, each brought to the front of its dock node.
        size_t index = static_cast<size_t>(m_frames - 2), start = 0;
        for (size_t i = 0; i < index && start != std::string::npos; ++i) {
            start = m_options.focusWindow.find(',', start);
            if (start != std::string::npos) ++start;
        }
        if (start != std::string::npos) {
            size_t comma = m_options.focusWindow.find(',', start);
            std::string name = m_options.focusWindow.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
            if (!name.empty()) ImGui::SetWindowFocus(panelWindow(name));
        }
    }
    if (m_showDemo) ImGui::ShowDemoWindow(&m_showDemo);
    drawSaveAsPopup();
    drawDiscardPopup();
    drawCloseTabPopup();
    drawPreferences();
    drawShortcuts();
    drawCommandPalette();
    drawNotifications();
    updateAutosave(dt);
    updateProjectAutosave(dt);

    // Edit mode renders with the saved settings; keep the scene in step so
    // anything reading scene->environment sees the same.
    if (m_mode == Mode::Edit) {
        m_app->scene()->environment = m_settings.environment;
        m_app->scene()->camera = m_settings.camera;
    }

    ImGuiIO& io = ImGui::GetIO();
    ivec2 px{static_cast<int>(m_view.size.x * io.DisplayFramebufferScale.x),
             static_cast<int>(m_view.size.y * io.DisplayFramebufferScale.y)};
    m_app->renderer().setViewportSize({std::max(px.x, 8), std::max(px.y, 8)});

    {
        SD_PROFILE_SCOPE("ImGui::Render");
        ImGui::Render();
    }
    updateTitle();

    ++m_frames;
    if (m_frameHook) {
        auto hook = std::move(m_frameHook); // the hook may set a new one while it runs
        m_frameHook = nullptr;
        if (hook(*this) && !m_frameHook) m_frameHook = std::move(hook);
    }
    updateAudioTools(*this); // after everything that may have added AudioSources this frame
    if (m_options.autoPlayAfterFrames > 0 && m_frames == static_cast<u64>(m_options.autoPlayAfterFrames)) play();
    if (m_options.captureAfterFrames > 0 && m_frames == static_cast<u64>(m_options.captureAfterFrames)) m_captureNow = true;
    if (m_exitRequested) m_app->quit();
}

bool Editor::onRender(Renderer& renderer, float alpha) {
    (void)alpha;
    if (m_mode != Mode::Edit) return false; // the game renders itself (into the viewport texture)
    const Camera* timelineCam = timelineViewCamera(*this); // looking through a timeline's Camera track
    const Camera& cam = timelineCam ? *timelineCam : m_view.gameCamera ? m_settings.camera : m_view.camera;
    Environment env = m_settings.environment;
    applyViewRender(renderer, env); // shading mode and view toggles, undone next frame
    renderer.beginFrame(cam, env);
    applyHidden(true); // editor-only visibility: switched off just for this draw
    applyTimelinePreview(*this, true);  // the timeline's pose at its playhead, for this draw only
    applyAnimationPreview(*this, true); // the previewed clip's pose, for this draw only
    world().render(renderer, 1.0f);
    applyAnimationPreview(*this, false);
    applyTimelinePreview(*this, false);
    applyHidden(false);
    drawNavMeshPreview(*this, renderer); // NavigationTools.cpp: the navmesh and the test path
    drawProbePreviews(*this, renderer);  // LightingTools.cpp: probe spheres
    if (m_prefs.physicsDebug) {
        // The edit world has no physics bodies: draw the shapes from the components.
        std::vector<DebugLine> lines;
        physicsShapeLines(world(), lines);
        if (!lines.empty()) renderer.drawLines(lines);
    }
    return true;
}

void Editor::renderUi(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32 width, u32 height) {
    ImDrawData* draw = ImGui::GetDrawData();
    if (draw) ImGui_ImplSDLGPU3_PrepareDrawData(draw, cmd);

    SDL_GPUColorTargetInfo target{};
    target.texture = swapchain;
    target.clear_color = {0.07f, 0.075f, 0.085f, 1.0f};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
    if (draw) ImGui_ImplSDLGPU3_RenderDrawData(draw, cmd, pass);
    SDL_EndGPURenderPass(pass);

    if (m_captureNow) {
        m_captureNow = false;
        captureUi(cmd, swapchain, width, height);
    }
}

// Headless screenshots for tests: draw the UI again into a texture we can read.
void Editor::captureUi(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32 width, u32 height) {
    (void)swapchain;
    SDL_GPUDevice* dev = m_app->gpu().handle();
    SDL_GPUTextureFormat format = m_app->gpu().swapchainFormat();
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = format;
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = width;
    ti.height = height;
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    SDL_GPUTexture* tex = SDL_CreateGPUTexture(dev, &ti);
    SDL_GPUTransferBufferCreateInfo bi{};
    bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    bi.size = width * height * 4;
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(dev, &bi);
    if (!tex || !download) {
        SD_ERROR("UI capture failed: {}", SDL_GetError());
        return;
    }

    SDL_GPUColorTargetInfo target{};
    target.texture = tex;
    target.clear_color = {0.07f, 0.075f, 0.085f, 1.0f};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
    if (ImDrawData* draw = ImGui::GetDrawData()) ImGui_ImplSDLGPU3_RenderDrawData(draw, cmd, pass);
    SDL_EndGPURenderPass(pass);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion region{};
    region.texture = tex;
    region.w = width;
    region.h = height;
    region.d = 1;
    SDL_GPUTextureTransferInfo dst{};
    dst.transfer_buffer = download;
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);

    // The renderer submits this command buffer right after we return; the
    // pixels are read on the next frame (finishCapture).
    m_capture.dev = dev;
    m_capture.tex = tex;
    m_capture.buf = download;
    m_capture.w = width;
    m_capture.h = height;
    m_capture.bgra = format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM || format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
}

void Editor::finishCapture() {
    if (!m_capture.buf) return;
    SDL_WaitForGPUIdle(m_capture.dev);
    const bool remoteCapture = !m_uiCapturePath.empty();
    std::string path = remoteCapture ? m_uiCapturePath : m_options.capturePath.empty() ? std::string("editor.png") : m_options.capturePath;
    m_uiCapturePath.clear();
    if (auto* px = static_cast<u8*>(SDL_MapGPUTransferBuffer(m_capture.dev, m_capture.buf, false))) {
        for (u32 i = 0; i < m_capture.w * m_capture.h; ++i) {
            if (m_capture.bgra) std::swap(px[i * 4 + 0], px[i * 4 + 2]);
            px[i * 4 + 3] = 255;
        }
        if (stbi_write_png(path.c_str(), static_cast<int>(m_capture.w), static_cast<int>(m_capture.h), 4, px,
                           static_cast<int>(m_capture.w * 4)))
            SD_INFO("Saved editor capture to {}", path);
        else
            SD_ERROR("Could not write {}", path);
        SDL_UnmapGPUTransferBuffer(m_capture.dev, m_capture.buf);
    }
    SDL_ReleaseGPUTransferBuffer(m_capture.dev, m_capture.buf);
    SDL_ReleaseGPUTexture(m_capture.dev, m_capture.tex);
    m_capture = {};
    if (!remoteCapture) m_exitRequested = true;
}

void Editor::updateTitle() {
    std::string name = m_scenePath.empty() ? "Untitled" : fs::path(m_scenePath).filename().string();
    std::string title = "Standard Editor - " + name + (m_dirty ? " *" : "");
    if (playing()) title += m_mode == Mode::Paused ? "  [Paused]" : "  [Playing]";
    if (title != m_lastTitle) {
        m_app->window().setTitle(title);
        m_lastTitle = title;
    }
}

void Editor::drawSaveAsPopup() {
    if (m_showSaveAs) {
        m_showSaveAs = false;
        if (m_scenePath.empty()) m_saveAsBuffer = "scenes/untitled.scene.json";
        else m_saveAsBuffer = fs::path(m_scenePath).lexically_relative(m_options.projectDir).generic_string();
        ImGui::OpenPopup("Save Scene As");
    }
    ImGui::SetNextWindowSize(ImVec2(520, 0), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Save Scene As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextDisabled("Path inside %s", m_options.projectDir.c_str());
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("##path", &m_saveAsBuffer, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        ImGui::TextDisabled("(.scene.json)");
        if (ImGui::Button("Save") || enter) {
            std::string p = m_saveAsBuffer;
            if (p.find(".scene") == std::string::npos) p += ".scene.json";
            if (saveSceneAs(p)) ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::drawDiscardPopup() {
    if (m_askDiscard) {
        m_askDiscard = false;
        ImGui::OpenPopup("Unsaved Changes");
    }
    if (ImGui::BeginPopupModal("Unsaved Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("The current scene has unsaved changes.");
        auto proceed = [this] {
            m_dirty = false;
            if (m_pendingNew) doNew();
            else if (!m_pendingOpen.empty()) doOpen(m_pendingOpen);
            m_pendingNew = false;
            m_pendingOpen.clear();
        };
        if (ImGui::Button("Save and continue")) {
            if (saveScene()) proceed();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard changes")) {
            if (gameDataChanged()) reloadGameData();
            proceed();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            m_pendingNew = false;
            m_pendingOpen.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace sd::editor
