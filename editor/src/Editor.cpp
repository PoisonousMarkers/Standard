#include "Editor.h"
#include "RemoteControl.h"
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
    reloadGameData();

    IMGUI_CHECKVERSION();
    m_imgui = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    m_iniPath = assets::baseDir() + "editor_layout.ini";
    io.IniFilename = m_iniPath.c_str();
    m_firstLayout = !fs::exists(m_iniPath, ec);

    // Scale the UI with the display's content scale (high-DPI laptops).
    float scale = SDL_GetWindowDisplayScale(app.window().handle());
    if (scale <= 0.0f) scale = 1.0f;
    setupStyle();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui::GetStyle().FontScaleDpi = scale;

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

    if (!m_options.openScene.empty()) {
        if (!openScene(m_options.openScene)) doNew();
    } else {
        doNew();
    }
    if (m_options.onStart) m_options.onStart(*this);
    if (m_options.remotePort > 0) m_remote = std::make_unique<RemoteControl>(*this, m_options.remotePort);
    updateTitle();
}

void Editor::onDetach() {
    if (!m_app) return;
    m_remote.reset();
    m_app->renderer().setUiPass({});
    SDL_WaitForGPUIdle(m_app->gpu().handle());
    if (m_imguiBackendsReady) {
        ImGui_ImplSDLGPU3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        m_imguiBackendsReady = false;
    }
    if (m_imgui) ImGui::DestroyContext(m_imgui);
    m_imgui = nullptr;
    m_editScene.reset();
}

void Editor::setupStyle() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 4.0f;
    s.FrameRounding = 3.0f;
    s.GrabRounding = 3.0f;
    s.TabRounding = 3.0f;
    s.WindowBorderSize = 1.0f;
    s.FramePadding = ImVec2(6, 4);
    s.ItemSpacing = ImVec2(8, 5);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.11f, 0.115f, 0.13f, 1.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.10f, 0.105f, 0.12f, 1.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.12f, 0.125f, 0.145f, 0.98f);
    c[ImGuiCol_FrameBg] = ImVec4(0.17f, 0.18f, 0.21f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.22f, 0.24f, 0.28f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.28f, 0.33f, 1.0f);
    c[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.095f, 0.11f, 1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.12f, 0.13f, 0.155f, 1.0f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.09f, 0.095f, 0.11f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.20f, 0.25f, 0.34f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.33f, 0.46f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.39f, 0.55f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.19f, 0.21f, 0.25f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.27f, 0.32f, 0.42f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.32f, 0.40f, 0.55f, 1.0f);
    c[ImGuiCol_Tab] = ImVec4(0.12f, 0.13f, 0.155f, 1.0f);
    c[ImGuiCol_TabHovered] = ImVec4(0.27f, 0.33f, 0.46f, 1.0f);
    c[ImGuiCol_TabSelected] = ImVec4(0.19f, 0.22f, 0.29f, 1.0f);
    c[ImGuiCol_TabDimmed] = ImVec4(0.10f, 0.105f, 0.12f, 1.0f);
    c[ImGuiCol_TabDimmedSelected] = ImVec4(0.15f, 0.165f, 0.20f, 1.0f);
    c[ImGuiCol_DockingPreview] = ImVec4(0.35f, 0.55f, 0.95f, 0.6f);
    c[ImGuiCol_CheckMark] = ImVec4(0.55f, 0.75f, 1.0f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.45f, 0.6f, 0.9f, 1.0f);
}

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
    return ctx;
}

bool Editor::isSelectedValid() {
    return m_selected != kNullEntity && world().valid(m_selected) && !world().pendingDestroy(m_selected);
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

void Editor::clearLog() {
    std::lock_guard lock(capturedLogMutex());
    capturedLog().clear();
}

// ---------------------------------------------------------------------------
// Scene files
// ---------------------------------------------------------------------------

void Editor::newScene() {
    if (m_dirty) {
        m_pendingNew = true;
        m_askDiscard = true;
        return;
    }
    doNew();
}

void Editor::doNew() {
    if (playing()) stop();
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
    m_selected = kNullEntity;
    m_dirty = false;
    m_savedState = snapshot();
    m_view.camera = m_settings.camera;
    m_view.camera.position = {4.0f, 4.0f, 7.0f};
    m_view.camera.lookAt({0.0f, 0.5f, 0.0f});
    m_view.flying = false;
    vec3 f = m_view.camera.forward();
    m_view.yaw = std::atan2(-f.x, -f.z);
    m_view.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
}

bool Editor::openScene(const std::string& path) {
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
        return;
    }
    if (playing()) stop();
    m_app->replaceSceneNow(std::move(scene));
    m_settings = settings;
    m_scenePath = full;
    m_undo.clear();
    m_redo.clear();
    m_undoLabels.clear();
    m_redoLabels.clear();
    m_selected = kNullEntity;
    m_dirty = false;
    m_savedState = snapshot();
    m_view.camera = m_settings.camera;
    vec3 f = m_view.camera.forward();
    m_view.yaw = std::atan2(-f.x, -f.z);
    m_view.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
    SD_INFO("Opened scene {} ({} entities)", full, r.entities.size());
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
    SceneResult r = saveSceneFile(full, editWorld, m_settings, serializeContext());
    if (!r) {
        SD_ERROR("Could not save scene {}: {}", full, r.error);
        return false;
    }
    m_scenePath = full;
    SD_INFO("Saved scene {}", full);
    if (!saveGameData()) return false; // stays dirty: the data still needs saving
    m_dirty = false;
    m_savedState = snapshot();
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
    Json j = Json::object();
    j["scene"] = sceneToJson(editWorld, m_settings, serializeContext());
    Json data;
    m_data.toJson(data);
    j["data"] = std::move(data);
    return j.dump();
}

void Editor::restoreSnapshot(const std::string& text) {
    World& w = world();
    w.clear();
    Json json = Json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object() || !json.contains("scene")) {
        SD_ERROR("Undo failed: broken snapshot");
        return;
    }
    SceneResult r = sceneFromJson(json["scene"], w, &m_settings, serializeContext());
    if (!r) SD_ERROR("Undo failed: {}", r.error);
    if (auto it = json.find("data"); it != json.end()) {
        std::vector<std::string> errors;
        GameData data;
        data.fromJson(*it, &errors);
        for (const std::string& e : errors) SD_WARN("Undo: game data: {}", e);
        m_data = std::move(data);
    }
    if (!isSelectedValid()) m_selected = kNullEntity;
    // Undoing (or redoing) back to what is on disk leaves nothing to save.
    m_dirty = text != m_savedState || gameDataChanged();
}

void Editor::recordUndo(const std::string& label, const std::string& mergeKey) {
    if (playing()) return;
    if (!mergeKey.empty() && mergeKey == m_undoMergeKey) return;
    m_undoMergeKey = mergeKey;
    m_undo.push_back(snapshot());
    m_undoLabels.push_back(label);
    if (m_undo.size() > kMaxUndo) {
        m_undo.erase(m_undo.begin());
        m_undoLabels.erase(m_undoLabels.begin());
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
    std::string name = preset == "empty" ? "Entity" : preset == "light" ? "Point Light" : preset;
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
        if (preset == "light") t.position.y = std::max(t.position.y, 2.0f);
    }
    Entity e = w.create(t, name);
    if (preset == "cube" || preset == "sphere" || preset == "plane") {
        w.add<MeshRenderer>(e, meshes().get(preset), solidMaterial(vec4(0.8f, 0.8f, 0.8f, 1.0f)));
    } else if (preset == "light") {
        w.add<PointLightComponent>(e, PointLightComponent{vec3(1.0f, 0.9f, 0.75f), 2.0f, 10.0f});
    }
    if (parent != kNullEntity && w.valid(parent)) w.setParent(e, parent, false);
    m_selected = e;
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
    m_selected = copy;
    markDirty();
    return copy;
}

void Editor::destroy(Entity e) {
    World& w = world();
    if (!w.valid(e)) return;
    recordUndo("Delete " + entityLabel(e));
    w.destroyWithChildren(e);
    if (m_selected == e || (m_selected != kNullEntity && w.isAncestor(e, m_selected))) m_selected = kNullEntity;
    markDirty();
}

void Editor::copySelection() {
    if (!isSelectedValid()) return;
    m_clipboard = entitiesToString(world(), {m_selected}, serializeContext());
    SDL_SetClipboardText(m_clipboard.c_str());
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
    if (!r.roots.empty()) m_selected = r.roots.front();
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
    std::unique_ptr<Scene> scene;
    if (!m_settings.sceneType.empty()) {
        scene = createScene(m_settings.sceneType);
        if (!scene) SD_WARN("Scene type '{}' isn't registered in this build; playing as a plain scene", m_settings.sceneType);
    }
    if (!scene) scene = std::make_unique<Scene>();

    // Copy the edit world into the play scene with the same entity ids.
    SerializeContext ctx = serializeContext();
    SceneSettings settings;
    SceneResult r = sceneFromJson(sceneToJson(world(), m_settings, ctx), scene->world(), &settings, ctx);
    if (!r) {
        SD_ERROR("Play failed: {}", r.error);
        return;
    }
    scene->environment = settings.environment;
    scene->camera = settings.camera;

    m_mode = Mode::Play;
    m_undoMergeKey.clear();
    m_app->setSimulationPaused(false);
    m_editScene = m_app->replaceSceneNow(std::move(scene)); // runs the game's onEnter
    SD_INFO("Play ({})", m_settings.sceneType.empty() ? "plain scene" : m_settings.sceneType);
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
    m_app->replaceSceneNow(std::move(m_editScene)); // runs the game's onExit
    m_mode = Mode::Edit;
    m_app->setSimulationPaused(true);
    if (!isSelectedValid()) m_selected = kNullEntity;
    SD_INFO("Stop");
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
        if (ev.type == SDL_EVENT_KEY_DOWN && (ev.key.scancode == SDL_SCANCODE_F5 ||
                                              (ev.key.scancode == SDL_SCANCODE_P && (ev.key.mod & SDL_KMOD_CTRL)))) {
            return true; // editor shortcut, not for the game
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
    const bool ctrl = io.KeyCtrl;
    const bool shift = io.KeyShift;
    const bool gameHasKeys = playing() && m_view.focused;

    if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
        if (playing() && !shift) stop();
        else if (!playing()) play();
        else stop();
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_P, false)) playing() ? stop() : play();
    if (gameHasKeys) return;

    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) shift ? requestSaveAs() : (void)saveScene();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_N, false)) newScene();
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_Z)) undo();
    if ((ctrl && ImGui::IsKeyPressed(ImGuiKey_Y)) || (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_Z))) redo();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false) && isSelectedValid()) duplicate(m_selected);
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) copySelection();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) paste();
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
    finishCapture();
    if (m_stopRequested) {
        m_stopRequested = false;
        stop();
    }
    if (m_remote) m_remote->poll();
    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();

    handleShortcuts();
    drawDockspace();
    drawViewport(*this);
    updateViewportCamera(dt);
    updatePlayMouse();
    if (panels().hierarchy) drawHierarchy(*this);
    if (panels().inspector) drawInspector(*this);
    if (panels().scene) drawSceneSettings(*this);
    if (panels().assets) drawAssets(*this);
    if (panels().console) drawConsole(*this);
    if (panels().stats) drawStats(*this);
    if (panels().render) drawRenderSettings(*this);
    if (panels().gameData) drawGameData(*this);
    if (panels().flags) drawFlags(*this);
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
            if (!name.empty()) ImGui::SetWindowFocus(name.c_str());
        }
    }
    if (m_showDemo) ImGui::ShowDemoWindow(&m_showDemo);
    drawSaveAsPopup();
    drawDiscardPopup();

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

    ImGui::Render();
    updateTitle();

    ++m_frames;
    if (m_options.autoPlayAfterFrames > 0 && m_frames == static_cast<u64>(m_options.autoPlayAfterFrames)) play();
    if (m_options.captureAfterFrames > 0 && m_frames == static_cast<u64>(m_options.captureAfterFrames)) m_captureNow = true;
    if (m_exitRequested) m_app->quit();
}

bool Editor::onRender(Renderer& renderer, float alpha) {
    (void)alpha;
    if (m_mode != Mode::Edit) return false; // the game renders itself (into the viewport texture)
    const Camera& cam = m_view.gameCamera ? m_settings.camera : m_view.camera;
    if (m_view.workLight && !m_view.gameCamera) {
        Environment env = m_settings.environment;
        env.fog = false;
        env.ambient = glm::max(env.ambient, vec3(0.45f));
        env.ambientIntensity = std::max(env.ambientIntensity, 1.0f);
        env.sun = true;
        env.sunDirection = glm::normalize(vec3(-0.4f, -0.8f, -0.3f));
        env.sunColor = vec3(1.0f);
        env.sunIntensity = 1.5f;
        env.sunShadows = false;
        env.sunVolumetric = 0.0f;
        env.post.autoExposure = false;
        env.post.exposure = 0.0f;
        env.post.vignette = 0.0f;
        renderer.beginFrame(cam, env);
    } else {
        renderer.beginFrame(cam, m_settings.environment);
    }
    world().render(renderer, 1.0f);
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

// ---------------------------------------------------------------------------
// Main window chrome
// ---------------------------------------------------------------------------

void Editor::drawDockspace() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##EditorRoot", nullptr, flags);
    ImGui::PopStyleVar(3);

    drawMenuBar();
    drawToolbar();

    ImGuiID dockId = ImGui::GetID("EditorDockspace");
    float statusHeight = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (m_firstLayout || ImGui::DockBuilderGetNode(dockId) == nullptr) {
        m_firstLayout = false;
        ImGui::DockBuilderRemoveNode(dockId);
        ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockId, ImVec2(avail.x, avail.y - statusHeight));
        ImGuiID main = dockId;
        ImGuiID left = ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.18f, nullptr, &main);
        ImGuiID right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.26f, nullptr, &main);
        ImGuiID bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.32f, nullptr, &main);
        ImGui::DockBuilderDockWindow(kHierarchyWindow, left);
        ImGui::DockBuilderDockWindow(kInspectorWindow, right);
        ImGui::DockBuilderDockWindow(kSceneWindow, right);
        ImGui::DockBuilderDockWindow(kRenderWindow, right);
        ImGui::DockBuilderDockWindow(kAssetsWindow, bottom);
        ImGui::DockBuilderDockWindow(kConsoleWindow, bottom);
        ImGui::DockBuilderDockWindow(kStatsWindow, bottom);
        ImGui::DockBuilderDockWindow(kGameDataWindow, bottom);
        ImGui::DockBuilderDockWindow(kFlagsWindow, right);
        ImGui::DockBuilderDockWindow(kViewportWindow, main);
        // Open with Inspector and Assets as the visible tabs (the node shows its last docked window otherwise).
        if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(right)) n->SelectedTabId = ImHashStr(kInspectorWindow);
        if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(bottom)) n->SelectedTabId = ImHashStr(kAssetsWindow);
        ImGui::DockBuilderFinish(dockId);
    }
    ImGui::DockSpace(dockId, ImVec2(0, avail.y - statusHeight), ImGuiDockNodeFlags_None);
    drawStatusBar();
    ImGui::End();
}

void Editor::drawMenuBar() {
    if (!ImGui::BeginMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Scene", "Ctrl+N")) newScene();
        if (ImGui::MenuItem("Save", "Ctrl+S")) saveScene();
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) requestSaveAs();
        ImGui::Separator();
        ImGui::TextDisabled("Open scenes from the Assets panel");
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) requestExit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        std::string undoLabel = m_undoLabels.empty() ? "Undo" : "Undo " + m_undoLabels.back();
        std::string redoLabel = m_redoLabels.empty() ? "Redo" : "Redo " + m_redoLabels.back();
        if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, canUndo() && !playing())) undo();
        if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, canRedo() && !playing())) redo();
        ImGui::Separator();
        bool sel = isSelectedValid();
        if (ImGui::MenuItem("Copy", "Ctrl+C", false, sel)) copySelection();
        if (ImGui::MenuItem("Paste", "Ctrl+V")) paste();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, sel)) duplicate(m_selected);
        if (ImGui::MenuItem("Delete", "Del", false, sel)) destroy(m_selected);
        if (ImGui::MenuItem("Focus", "F", false, sel)) focus(m_selected);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Entity")) {
        Entity parent = isSelectedValid() ? m_selected : kNullEntity;
        if (ImGui::MenuItem("Empty")) createEntity("empty");
        if (ImGui::MenuItem("Cube")) createEntity("cube");
        if (ImGui::MenuItem("Sphere")) createEntity("sphere");
        if (ImGui::MenuItem("Plane")) createEntity("plane");
        if (ImGui::MenuItem("Point Light")) createEntity("light");
        ImGui::Separator();
        if (ImGui::MenuItem("Empty Child of Selection", nullptr, false, parent != kNullEntity)) createEntity("empty", parent);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        PanelVisibility& p = panels();
        ImGui::MenuItem(kHierarchyWindow, nullptr, &p.hierarchy);
        ImGui::MenuItem(kInspectorWindow, nullptr, &p.inspector);
        ImGui::MenuItem(kSceneWindow, nullptr, &p.scene);
        ImGui::MenuItem(kAssetsWindow, nullptr, &p.assets);
        ImGui::MenuItem(kConsoleWindow, nullptr, &p.console);
        ImGui::MenuItem(kStatsWindow, nullptr, &p.stats);
        ImGui::MenuItem(kRenderWindow, nullptr, &p.render);
        ImGui::MenuItem(kGameDataWindow, nullptr, &p.gameData);
        ImGui::MenuItem(kFlagsWindow, nullptr, &p.flags);
        ImGui::Separator();
        ImGui::MenuItem("Grid", nullptr, &m_view.showGrid);
        ImGui::MenuItem("Light Icons", nullptr, &m_view.showIcons);
        ImGui::MenuItem("Preview Game Camera", nullptr, &m_view.gameCamera);
        ImGui::Separator();
        if (ImGui::MenuItem("Reset Layout")) {
            m_firstLayout = true;
            p = PanelVisibility{};
        }
        ImGui::MenuItem("ImGui Demo", nullptr, &m_showDemo);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Play")) {
        if (ImGui::MenuItem(playing() ? "Stop" : "Play", "F5 / Ctrl+P")) playing() ? stop() : play();
        if (ImGui::MenuItem("Pause", nullptr, m_mode == Mode::Paused, playing())) pause(m_mode != Mode::Paused);
        if (ImGui::MenuItem("Step", nullptr, false, playing())) step();
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
}

void Editor::drawToolbar() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 4));
    ImGui::Dummy(ImVec2(0, 2));
    ImGui::SetCursorPosX(style.WindowPadding.x + 8);

    // Gizmo mode
    const char* ops[] = {"Move (W)", "Rotate (E)", "Scale (R)"};
    for (int i = 0; i < 3; ++i) {
        bool on = m_view.gizmoOperation == i;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_HeaderActive]);
        if (ImGui::Button(ops[i])) m_view.gizmoOperation = i;
        if (on) ImGui::PopStyleColor();
        ImGui::SameLine();
    }
    if (ImGui::Button(m_view.gizmoLocal ? "Local" : "World")) m_view.gizmoLocal = !m_view.gizmoLocal;
    ImGui::SameLine();
    ImGui::Checkbox("Snap", &m_view.snap);
    ImGui::SameLine();
    ImGui::Checkbox("Work light", &m_view.workLight);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Edit mode only: no fog, brighter ambient and a soft sun, so dark scenes are easy to work in.\nPlay always shows the real lighting.");

    // Play controls, centred
    float width = ImGui::CalcTextSize("Play").x + ImGui::CalcTextSize("Pause").x + ImGui::CalcTextSize("Step").x + 6 * 10 + 2 * style.ItemSpacing.x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 20.0f, (ImGui::GetWindowWidth() - width) * 0.5f));
    ImVec4 playColor = playing() ? ImVec4(0.75f, 0.28f, 0.25f, 1.0f) : ImVec4(0.22f, 0.55f, 0.32f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, playColor);
    if (ImGui::Button(playing() ? "Stop" : "Play")) playing() ? stop() : play();
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::BeginDisabled(!playing());
    if (ImGui::Button(m_mode == Mode::Paused ? "Resume" : "Pause")) pause(m_mode != Mode::Paused);
    ImGui::SameLine();
    if (ImGui::Button("Step")) step();
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 2));
}

void Editor::drawStatusBar() {
    ImGui::SetCursorPosX(ImGui::GetStyle().WindowPadding.x + 8);
    const char* mode = m_mode == Mode::Edit ? "Edit" : m_mode == Mode::Play ? "Playing" : "Paused";
    std::string scene = m_scenePath.empty() ? "Untitled scene" : m_scenePath;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s  |  %s%s  |  %zu entities  |  %.0f fps  |  %s", mode, scene.c_str(), m_dirty ? " (unsaved)" : "",
                        world().size(), m_app->timing().fps, m_app->gpu().backendName());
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
