#include "Viewer.h"
#include <Theme.h>
#include <rhi/GpuDevice.h>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace sd;

namespace viewer {

namespace {

constexpr float kFrameRate = 30.0f; // what a "frame" is when stepping, as in Blender's exports
constexpr float kPersonHeight = 1.7f;

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string utf8(const fs::path& p) {
    const auto s = p.generic_u8string();
    return std::string(s.begin(), s.end());
}
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

// --- Setup ---------------------------------------------------------------------------------

void Viewer::onAttach(Application& app) {
    m_app = &app;
    IMGUI_CHECKVERSION();
    m_imgui = ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; // fixed layout
    m_scale = SDL_GetWindowDisplayScale(app.window().handle());
    if (m_scale <= 0.0f) m_scale = 1.0f;
    editor::theme::loadFonts();
    editor::theme::apply(editor::EditorPrefs{}, m_scale);
    ImGui_ImplSDL3_InitForSDLGPU(app.window().handle());
    ImGui_ImplSDLGPU3_InitInfo info{};
    info.Device = app.gpu().handle();
    info.ColorTargetFormat = app.gpu().swapchainFormat();
    info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    ImGui_ImplSDLGPU3_Init(&info);

    app.renderer().setViewportSize(m_viewSize);
    app.renderer().setUiPass([](SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32, u32) {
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
    });
    app.setDebugOverlayVisible(false);
    app.setSimulationPaused(true); // the viewer advances the Animator itself
    app.replaceSceneNow(std::make_unique<Scene>());

    World& world = app.scene()->world();
    m_ground = world.create("Ground");
    world.add<MeshRenderer>(m_ground, app.renderer().createMesh(primitives::plane(400.0f, 400.0f)), Material{});
    m_person = world.create("Person");
    Material grey;
    grey.color = vec4(0.45f, 0.47f, 0.5f, 0.45f); // see-through: it often stands in front of the model
    grey.roughness = 0.9f;
    grey.castShadows = false;
    world.add<MeshRenderer>(m_person, app.renderer().createMesh(primitives::box({0.22f, kPersonHeight * 0.5f, 0.13f})), grey);
    m_showBones = m_opt.bones;

    // The last folder and model, then the projects next to the program or in the repository.
    std::string model = m_opt.model, folder = m_opt.folder;
    if (char* dir = SDL_GetPrefPath("Standard", "ModelViewer")) {
        m_prefsPath = std::string(dir) + "viewer.json";
        SDL_free(dir);
    }
    if (m_opt.remember && folder.empty()) {
        std::ifstream in(fromUtf8(m_prefsPath));
        const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
        std::error_code ec;
        if (j.is_object() && j.contains("folder") && j["folder"].is_string() && fs::is_directory(fromUtf8(j["folder"].get<std::string>()), ec)) {
            folder = j["folder"].get<std::string>();
            if (model.empty() && j.contains("model") && j["model"].is_string()) model = j["model"].get<std::string>();
        }
    }
    // The repository this was built from, and any checkout the program sits in (it may have been
    // built from another one, or moved to another machine).
    std::vector<std::string> repos{SD_REPO_DIR};
    fs::path dir = fromUtf8(assets::baseDir()).parent_path();
    for (int up = 0; up < 8 && dir.has_relative_path(); ++up, dir = dir.parent_path()) repos.push_back(utf8(dir));
    for (const std::string& repo : repos)
        for (const Project& p : findProjects(repo))
            if (std::none_of(m_projects.begin(), m_projects.end(), [&](const Project& q) { return q.name == p.name; })) m_projects.push_back(p);
    std::stable_partition(m_projects.begin(), m_projects.end(), [](const Project& p) { return p.game; });
    if (folder.empty() && !m_projects.empty()) folder = m_projects.front().folder;
    if (!folder.empty()) openFolder(folder, model);
}

void Viewer::onDetach() {
    if (!m_app) return;
    savePrefs();
    m_app->renderer().setUiPass({});
    SDL_WaitForGPUIdle(m_app->gpu().handle());
    m_model.reset();
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(m_imgui);
    m_imgui = nullptr;
}

void Viewer::savePrefs() const {
    if (!m_opt.remember || m_prefsPath.empty() || m_folder.empty()) return;
    nlohmann::json j;
    j["folder"] = m_folder;
    if (m_selected >= 0) j["model"] = m_files[static_cast<size_t>(m_selected)].path;
    std::ofstream(fromUtf8(m_prefsPath)) << j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
}

// --- Models --------------------------------------------------------------------------------

void Viewer::openFolder(const std::string& folder, const std::string& wanted) {
    std::string full = utf8(fs::absolute(fromUtf8(folder)).lexically_normal());
    while (full.size() > 1 && full.back() == '/') full.pop_back();
    m_folder = full;
    assets::setRoot(m_folder + "/"); // models load by their path in this folder
    m_files = scanModels(m_folder);
    m_selected = -1;
    clearModel(); // also so that a model with the same path here isn't taken for the one in the last folder
    m_problem.clear();
    SD_INFO("{}: {} models", m_folder, m_files.size());

    int index = -1;
    const std::string part = lower(wanted);
    for (size_t i = 0; i < m_files.size() && !part.empty(); ++i) { // the exact path or name, else the first that contains it
        const std::string path = lower(m_files[i].path);
        if (path == part || lower(m_files[i].name) == part) {
            index = static_cast<int>(i);
            break;
        }
        if (index < 0 && path.find(part) != std::string::npos) index = static_cast<int>(i);
    }
    if (index < 0 && !part.empty()) SD_WARN("No model matches '{}'", wanted);
    // Otherwise something that moves, if there is anything.
    for (size_t i = 0; i < m_files.size() && index < 0; ++i)
        if (m_files[i].animated()) index = static_cast<int>(i);
    if (index < 0 && !m_files.empty()) index = 0;
    if (index >= 0) {
        if (!listed(m_files[static_cast<size_t>(index)])) {
            m_search.clear();
            m_animatedOnly = false;
        }
        select(index);
    }
}

void Viewer::openDropped(const std::string& path) {
    std::error_code ec;
    const fs::path p = fromUtf8(path);
    if (fs::is_directory(p, ec)) return openFolder(path);
    const std::string ext = lower(utf8(p.extension()));
    if (ext == ".glb" || ext == ".gltf") openFolder(utf8(p.parent_path()), utf8(p.filename()));
}

void Viewer::select(int index) {
    if (index < 0 || index >= static_cast<int>(m_files.size())) return;
    m_selected = index;
    m_scrollToSelected = true;
    m_problem.clear();
    if (const ModelRef model = m_app->renderer().loadModel(m_files[static_cast<size_t>(index)].path)) showModel(model);
    else m_problem = "This file could not be loaded.";
}

bool Viewer::listed(const ModelFile& file) const {
    if (m_animatedOnly && !file.animated()) return false;
    return m_search.empty() || lower(file.path).find(lower(m_search)) != std::string::npos;
}

void Viewer::selectNext(int step) {
    const int count = static_cast<int>(m_files.size());
    for (int i = m_selected + step; i >= 0 && i < count; i += step)
        if (listed(m_files[static_cast<size_t>(i)])) return select(i);
}

// A model exported again while it is on screen: the engine has swapped it in place.
void Viewer::followReload() {
    if (!m_model || m_model->revision == m_revision) return;
    m_revision = m_model->revision;
    if (m_selected >= 0) {
        ModelFile& file = m_files[static_cast<size_t>(m_selected)];
        file.clips.clear();
        for (const AnimationClip& c : m_model->animations) file.clips.push_back(c.name);
        file.skinned = m_model->skinned();
    }
    World& world = m_app->scene()->world();
    if (m_model->skinned() && !world.has<Animator>(m_entity)) world.add<Animator>(m_entity, Animator(m_model));
    if (!m_model->skinned() && world.has<Animator>(m_entity)) world.remove<Animator>(m_entity);
    if (Animator* a = animator()) {
        if (!m_model->findAnimation(a->clip()) && !m_model->animations.empty()) a->play(m_model->animations.front().name, 0.0f, m_loop);
        a->evaluate();
    }
    placeScenery();
}

void Viewer::clearModel() {
    if (m_entity != kNullEntity) m_app->scene()->world().destroyImmediate(m_entity);
    m_entity = kNullEntity;
    m_model.reset();
}

void Viewer::showModel(const ModelRef& model) {
    World& world = m_app->scene()->world();
    clearModel();
    m_model = model;
    m_revision = model->revision;
    m_entity = world.create("Model");
    world.add<ModelRenderer>(m_entity, ModelRenderer{model});
    if (model->skinned()) {
        world.add<Animator>(m_entity, Animator(model));
        m_playing = true;
        m_scrubbing = false;
        if (!model->animations.empty()) {
            const AnimationClip* first = model->findAnimation(m_opt.clip);
            animator()->play(first ? first->name : model->animations.front().name, 0.0f, m_loop);
        }
        if (m_opt.time >= 0.0f) scrub(m_opt.time);
        animator()->evaluate();
    }
    placeScenery();
    frameModel();
    m_app->renderer().resetHistory();
}

void Viewer::placeScenery() {
    if (!m_model) return;
    const AABB& b = m_model->bounds;
    World& world = m_app->scene()->world();
    // The model stays at its own origin; the ground drops to it if it reaches below zero.
    const float ground = std::min(0.0f, b.min.y);
    world.get<Transform>(m_ground).position.y = ground - 0.001f; // no flicker with flat undersides
    world.get<Transform>(m_person).position = vec3(b.max.x + 0.35f + 0.22f, ground + kPersonHeight * 0.5f, b.center().z);
    m_modelRadius = std::max(glm::length(b.halfExtents()), 0.01f);
}

void Viewer::frameModel() {
    if (!m_model) return;
    AABB b = m_model->bounds;
    if (m_showPerson) {
        const vec3 p = m_app->scene()->world().get<Transform>(m_person).position;
        b.min = glm::min(b.min, p - vec3(0.22f, kPersonHeight * 0.5f, 0.13f));
        b.max = glm::max(b.max, p + vec3(0.22f, kPersonHeight * 0.5f, 0.13f));
    }
    const Camera cam = camera();
    const float aspect = static_cast<float>(m_viewSize.x) / static_cast<float>(std::max(m_viewSize.y, 1));
    const float halfV = cam.fovY * 0.5f, halfH = std::atan(std::tan(halfV) * aspect);
    m_target = b.center();
    m_distance = std::max(glm::length(b.halfExtents()), 0.01f) * 1.08f / std::sin(std::min(halfV, halfH));
}

// --- Playback ------------------------------------------------------------------------------

Animator* Viewer::animator() { return m_entity == kNullEntity ? nullptr : m_app->scene()->world().tryGet<Animator>(m_entity); }

void Viewer::playClip(const std::string& name) {
    Animator* a = animator();
    if (!a) return;
    a->speed = m_speed; // decides which end a one-shot starts from
    a->play(name, m_playing ? m_blend : 0.0f, m_loop);
    a->evaluate();
    m_playing = true;
}

void Viewer::togglePlay() {
    Animator* a = animator();
    if (!a || a->duration() <= 0.0f) return;
    m_playing = !m_playing;
    if (m_playing && a->finished()) a->play(a->clip(), 0.0f, m_loop); // from the start again
}

void Viewer::setLoop(bool loop) {
    m_loop = loop;
    if (Animator* a = animator()) {
        Animator::State s = a->state();
        s.loop = loop;
        a->setState(s); // keeps its place, unlike play()
    }
}

void Viewer::scrub(float seconds) {
    Animator* a = animator();
    if (!a) return;
    m_playing = false;
    // The very end of a looping clip is its start; hold its last pose instead.
    a->setTime(std::clamp(seconds, 0.0f, std::max(0.0f, a->duration() - (m_loop ? 1e-4f : 0.0f))));
    a->evaluate();
}

void Viewer::stepFrame(int frames) {
    Animator* a = animator();
    if (!a || a->duration() <= 0.0f) return;
    const float t = (std::round(a->time() * kFrameRate) + static_cast<float>(frames)) / kFrameRate;
    if (m_loop && t < 0.0f) scrub(a->duration());
    else if (m_loop && t >= a->duration()) scrub(0.0f);
    else scrub(t);
}

void Viewer::stepClip(int step) {
    Animator* a = animator();
    if (!a || m_model->animations.empty()) return;
    const int count = static_cast<int>(m_model->animations.size());
    int current = step > 0 ? -1 : 0;
    for (int i = 0; i < count; ++i)
        if (m_model->animations[static_cast<size_t>(i)].name == a->clip()) current = i;
    playClip(m_model->animations[static_cast<size_t>((current + step + count) % count)].name);
}

void Viewer::updatePlayback(float dt) {
    Animator* a = animator();
    if (!a || !m_playing) return;
    a->speed = m_speed;
    a->update(std::min(dt, 0.1f));
    if (a->finished() && !a->fading()) m_playing = false; // a one-shot holds its last pose
}

// --- Frame ---------------------------------------------------------------------------------

bool Viewer::onEvent(SDL_Event& ev) {
    ImGui_ImplSDL3_ProcessEvent(&ev);
    switch (ev.type) {
    case SDL_EVENT_DROP_FILE:
        if (ev.drop.data) openDropped(ev.drop.data);
        return true;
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

void Viewer::onFrame(float dt) {
    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    std::string picked;
    {
        const std::lock_guard lock(m_pickedMutex);
        picked.swap(m_picked);
    }
    if (!picked.empty()) openFolder(picked);
    if (m_opt.selfTest && m_frame == 2) runSelfTest();
    followReload();
    handleKeys();
    updatePlayback(dt);
    if (m_turntable) m_yaw += dt * 0.5f;

    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float left = std::round(270.0f * m_scale), right = std::round(300.0f * m_scale);
    const float centre = std::max(size.x - left - right, 64.0f);
    const float player = m_model && m_model->skinned() && !m_model->animations.empty() ? std::round(128.0f * m_scale) : 0.0f;
    drawModelList(left, size.y);
    drawView(left, centre, std::max(size.y - player, 64.0f));
    if (player > 0.0f) drawPlayer(left, size.y - player, centre, player);
    drawDetails(left + centre, right, size.y);

    // The scene follows the options.
    World& world = m_app->scene()->world();
    MeshRenderer& ground = world.get<MeshRenderer>(m_ground);
    ground.visible = m_showGround;
    ground.material.color = vec4(m_opt.look == Look::Painted ? color::hex(0x8a9a6a) : color::hex(0x6a6e74), 1.0f);
    ground.material.roughness = 0.95f;
    world.get<MeshRenderer>(m_person).visible = m_showPerson && m_model;
    ImGui::Render();
    m_app->renderer().setViewportSize(m_viewSize);

    if (m_opt.selfTest && m_frame == 6) m_app->quit();
    ++m_frame;
}

Camera Viewer::camera() const {
    Camera cam;
    cam.fovY = glm::radians(40.0f);
    cam.rotation = math::fromYawPitch(m_yaw, m_pitch);
    cam.position = m_target - cam.forward() * m_distance;
    cam.nearPlane = std::clamp(m_distance * 0.02f, 0.002f, 0.1f);
    cam.farPlane = 1600.0f;
    return cam;
}

bool Viewer::onRender(Renderer& renderer, float) {
    RenderSettings& s = renderer.settings();
    static constexpr RenderSettings::Debug views[] = {RenderSettings::Debug::None, RenderSettings::Debug::Albedo, RenderSettings::Debug::Normals,
                                                      RenderSettings::Debug::Roughness, RenderSettings::Debug::Lighting, RenderSettings::Debug::None};
    s.debugView = views[m_shading];
    s.wireframe = m_shading == 5;
    s.painterly = m_shading == 0; // the buffers as they are
    renderer.beginFrame(camera(), makeLook(m_opt.look, m_opt.season, m_opt.hour));
    m_app->scene()->world().render(renderer, 1.0f);
    if (m_showGrid) drawGrid(renderer);
    return true;
}

// Lines every metre, or every 10 cm around something small.
void Viewer::drawGrid(Renderer& renderer) const {
    const float step = m_modelRadius < 0.5f ? 0.1f : 1.0f;
    const int count = std::clamp(static_cast<int>(std::ceil(m_modelRadius * 2.0f / step)), 5, 40);
    const float y = m_app->scene()->world().get<Transform>(m_ground).position.y + 0.002f, extent = static_cast<float>(count) * step;
    std::vector<DebugLine> lines;
    for (int i = -count; i <= count; ++i) {
        const float p = static_cast<float>(i) * step;
        const vec4 line = vec4(vec3(0.1f), i % 10 == 0 ? 0.6f : 0.25f);
        const vec4 zAxis = i == 0 ? vec4(0.25f, 0.45f, 0.9f, 0.9f) : line, xAxis = i == 0 ? vec4(0.85f, 0.25f, 0.2f, 0.9f) : line;
        for (float a = -extent; a < extent - step * 0.5f; a += step) { // in squares: one long line would run behind the camera
            lines.push_back({{p, y, a}, {p, y, a + step}, zAxis});
            lines.push_back({{a, y, p}, {a + step, y, p}, xAxis});
        }
    }
    renderer.drawLines(lines);
}

// --- Self-test -----------------------------------------------------------------------------

void Viewer::runSelfTest() {
    auto check = [this](bool ok, const char* what) {
        if (ok) SD_INFO("ok      {}", what);
        else SD_ERROR("FAILED  {}", what);
        m_failed = m_failed || !ok;
    };
    auto load = [this](const char* name) {
        for (size_t i = 0; i < m_files.size(); ++i)
            if (m_files[i].name == name) {
                select(static_cast<int>(i));
                return m_model && m_problem.empty() && m_model->name == m_files[i].path;
            }
        return false;
    };
    openFolder(std::string(SD_REPO_DIR) + "/editor/assets");
    check(m_selected >= 0 && m_files[static_cast<size_t>(m_selected)].name == "figure", "the model that moves opens first");
    check(m_selected >= 0 && m_files[static_cast<size_t>(m_selected)].clips.size() == 3, "its three clips are listed before it loads");
    check(load("figure") && animator() && m_playing, "a skinned model loads and plays");
    if (m_failed) return;

    m_blend = 0.0f;
    playClip("walk");
    const std::vector<Transform> before = animator()->pose().joints;
    updatePlayback(0.1f);
    float moved = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) moved += glm::length(vec4(before[i].rotation.x - animator()->pose().joints[i].rotation.x,
                                                                        before[i].rotation.y - animator()->pose().joints[i].rotation.y,
                                                                        before[i].rotation.z - animator()->pose().joints[i].rotation.z,
                                                                        before[i].rotation.w - animator()->pose().joints[i].rotation.w));
    check(moved > 1e-3f, "playing moves the joints");
    const float length = animator()->duration();
    scrub(length * 0.5f);
    check(!m_playing && std::abs(animator()->time() - length * 0.5f) < 1e-3f, "scrubbing holds that time");
    updatePlayback(0.1f);
    check(std::abs(animator()->time() - length * 0.5f) < 1e-3f, "and it stays there while paused");
    scrub(length);
    check(animator()->time() > length * 0.9f, "the end of a looping clip shows its last pose");
    stepFrame(1);
    check(animator()->time() < 1e-3f, "stepping past the end goes round to the start");
    stepFrame(1);
    check(std::abs(animator()->time() - 1.0f / kFrameRate) < 1e-3f, "one step is one frame");

    setLoop(false);
    togglePlay();
    for (int i = 0; i < 1000 && m_playing; ++i) updatePlayback(0.05f);
    check(!m_playing && animator()->finished(), "without Loop the clip stops at its end");
    togglePlay();
    check(m_playing && animator()->time() < 1e-3f, "Play then starts it again");
    m_speed = -1.0f;
    playClip("walk");
    updatePlayback(0.1f);
    check(animator()->time() > length * 0.5f, "a negative speed plays backwards from the end");
    m_speed = 1.0f;
    setLoop(true);
    m_blend = 0.25f;
    const std::string clip = animator()->clip();
    stepClip(1);
    check(animator()->clip() != clip && animator()->fading(), "the next clip blends in");
    stepClip(-1);
    check(animator()->clip() == clip, "and the previous one comes back");

    m_search = "FIG";
    check(std::count_if(m_files.begin(), m_files.end(), [this](const ModelFile& f) { return listed(f); }) == 1, "the search ignores case");
    m_search.clear();

    // Every example model in the repository opens; those without a skeleton have no player.
    for (const char* dir : {"editor", "sandbox"}) {
        openFolder(std::string(SD_REPO_DIR) + "/" + dir + "/assets");
        bool all = !m_files.empty(), players = true;
        for (size_t i = 0; i < m_files.size(); ++i) {
            const std::string name = m_files[i].name;
            const bool ok = load(name.c_str());
            if (!ok) SD_ERROR("could not open {}", name);
            all = all && ok;
            players = players && (animator() != nullptr) == m_files[static_cast<size_t>(m_selected)].skinned;
        }
        check(all, dir);
        check(players, "only skinned models get a player");
    }
    m_showBones = m_showGrid = m_showPerson = true; // drawn for the last frames
    openFolder(std::string(SD_REPO_DIR) + "/editor/assets");
    load("figure");
    SD_INFO("model viewer self-test: {}", m_failed ? "FAILED" : "passed");
}

} // namespace viewer
