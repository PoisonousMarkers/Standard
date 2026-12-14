// Standard Editor.
//
//   editor [--project DIR] [--scene FILE]
//
// --project  folder with the project's assets (default: editor/assets in the source tree)
// --scene    scene file to open, relative to the project folder
// Test options: --capture-ui FILE --frames N (save the whole editor window after
// N frames, then quit), --autoplay N (press Play after N frames).
//
// This app also registers a tiny example game so Play does something: entities
// with Spin rotate, Bob makes them float, and the entity named "Player" moves
// with WASD while playing. A real game registers its own components and scene
// type the same way (see registerExampleGame) and attaches the Editor.
#include <Standard.h>
#include "Editor.h"
#include "scene/SceneRegistry.h"
#include <SDL3/SDL_main.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cstring>

using namespace sd;

namespace {

struct Spin {
    vec3 axis{0.0f, 1.0f, 0.0f};
    float degreesPerSecond = 45.0f;
};

struct Bob {
    float height = 0.25f;
    float speed = 1.5f;
    float baseY = 0.0f; // runtime: set when play starts
};

class ExampleGame : public Scene {
public:
    void onEnter() override {
        for (auto [e, t, bob] : world().view<Transform, Bob>().each()) bob.baseY = t.position.y;
        m_player = world().findByName("Player");
        SD_INFO("ExampleGame started{}", m_player != kNullEntity ? " (WASD moves Player)" : "");
    }

    void fixedUpdate(float dt) override {
        m_time += dt;
        for (auto [e, t, spin] : world().view<Transform, Spin>().each()) {
            vec3 axis = glm::length(spin.axis) > 0.0f ? glm::normalize(spin.axis) : math::kUp;
            t.rotation = glm::normalize(glm::angleAxis(math::radians(spin.degreesPerSecond) * dt, axis) * t.rotation);
        }
        for (auto [e, t, bob] : world().view<Transform, Bob>().each())
            t.position.y = bob.baseY + std::sin(m_time * bob.speed * math::kTau) * bob.height;

        if (m_player != kNullEntity && world().valid(m_player)) {
            Input& in = app().input();
            vec3 move{in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D), 0.0f, in.axis(SDL_SCANCODE_W, SDL_SCANCODE_S)};
            if (glm::dot(move, move) > 0.0f) world().get<Transform>(m_player).position += glm::normalize(move) * 4.0f * dt;
        }
        if (app().input().pressedSinceLastStep(SDL_SCANCODE_ESCAPE)) app().quit(); // ends Play in the editor
    }

private:
    Entity m_player = kNullEntity;
    float m_time = 0.0f;
};

void registerExampleGame() {
    reflect<Spin>("Spin")
        .category("Example Game")
        .field("Axis", &Spin::axis)
        .field("Degrees Per Second", &Spin::degreesPerSecond, {.min = -720.0f, .max = 720.0f, .tooltip = "Rotation speed while playing"});
    reflect<Bob>("Bob")
        .category("Example Game")
        .field("Height", &Bob::height, {.min = 0.0f, .max = 5.0f, .speed = 0.01f})
        .field("Speed", &Bob::speed, {.min = 0.0f, .max = 10.0f, .speed = 0.01f, .tooltip = "Bobs per second"});
    registerScene<ExampleGame>("ExampleGame");
}

// The scene the editor opens on first run: a small courtyard that uses the
// example game's components. Saved to scenes/example.scene.json.
void buildExampleScene(editor::Editor& ed) {
    World& w = ed.world();
    w.clear();
    MeshLibrary& lib = ed.meshes();
    SceneSettings& s = ed.settings();
    s = SceneSettings{};
    s.sceneType = "ExampleGame";
    s.environment.clearColor = color::hex(0x0e1016);
    s.environment.ambient = color::hex(0x23262f);
    s.environment.fog = true;
    s.environment.fogColor = color::hex(0x0e1016);
    s.environment.fogStart = 14.0f;
    s.environment.fogEnd = 40.0f;
    s.camera.position = {0.0f, 7.0f, 11.0f};
    s.camera.lookAt({0.0f, 0.5f, 0.0f});

    auto box = [&](const char* name, vec3 pos, vec3 scale, u32 hex, Entity parent = kNullEntity) {
        Entity e = w.create(Transform{pos, quat(1, 0, 0, 0), scale}, name);
        w.add<MeshRenderer>(e, lib.get("cube"), editor::solidMaterial(color::hex(hex, 1.0f)));
        if (parent != kNullEntity) w.setParent(e, parent, false);
        return e;
    };
    Entity floor = w.create(Transform{{0, 0, 0}, quat(1, 0, 0, 0), vec3(24, 1, 24)}, "Floor");
    w.add<MeshRenderer>(floor, lib.get("plane"), editor::solidMaterial(color::hex(0x343a48, 1.0f)));

    Entity walls = w.create("Walls");
    for (int i = 0; i < 4; ++i) {
        float a = static_cast<float>(i) * math::kPi * 0.5f;
        vec3 p{std::sin(a) * 8.0f, 1.0f, std::cos(a) * 8.0f};
        vec3 sc = (i % 2 == 0) ? vec3(10, 2, 0.5f) : vec3(0.5f, 2, 10);
        box("Wall", p, sc, 0x59606f, walls);
    }
    Entity pillars = w.create("Pillars");
    for (int i = 0; i < 4; ++i) {
        float a = math::kPi * 0.25f + static_cast<float>(i) * math::kPi * 0.5f;
        box("Pillar", {std::sin(a) * 4.5f, 1.25f, std::cos(a) * 4.5f}, {0.6f, 2.5f, 0.6f}, 0x8a7a66, pillars);
    }

    Entity relic = w.create(Transform{{0, 1.2f, 0}, quat(1, 0, 0, 0), vec3(0.8f)}, "Relic");
    w.add<MeshRenderer>(relic, lib.get("cube"), editor::solidMaterial(vec4(0.95f, 0.75f, 0.4f, 1.0f), vec3(0.6f, 0.35f, 0.1f), false));
    w.add<Spin>(relic, Spin{{0.3f, 1.0f, 0.2f}, 60.0f});
    w.add<Bob>(relic, Bob{0.3f, 0.4f});
    Entity glow = w.create(Transform{{0, 0.8f, 0}, quat(1, 0, 0, 0), vec3(1)}, "Relic Glow");
    w.add<PointLightComponent>(glow, PointLightComponent{color::hex(0xffb35c), 3.0f, 9.0f});
    w.setParent(glow, relic, false);

    Entity player = w.create(Transform{{0, 0.5f, 4.0f}, quat(1, 0, 0, 0), vec3(0.7f)}, "Player");
    w.add<MeshRenderer>(player, lib.get("sphere"), editor::solidMaterial(vec4(0.55f, 0.75f, 1.0f, 1.0f), vec3(0.1f, 0.2f, 0.4f), false));
    Entity lantern = w.create(Transform{{0, 1.2f, 0}, quat(1, 0, 0, 0), vec3(1)}, "Lantern");
    w.add<PointLightComponent>(lantern, PointLightComponent{color::hex(0x9cc8ff), 2.0f, 7.0f});
    w.setParent(lantern, player, false);

    const u32 lampColors[2] = {0x6fa8ff, 0xff6f91};
    for (int i = 0; i < 2; ++i) {
        Entity lamp = w.create(Transform{{i == 0 ? -6.0f : 6.0f, 2.5f, -6.0f}, quat(1, 0, 0, 0), vec3(1)}, "Lamp");
        w.add<PointLightComponent>(lamp, PointLightComponent{color::hex(lampColors[i]), 2.0f, 10.0f});
    }
    ed.viewport().camera.position = {9.0f, 8.0f, 12.0f};
    ed.viewport().camera.lookAt({0.0f, 0.5f, 0.0f});
    vec3 f = ed.viewport().camera.forward();
    ed.viewport().yaw = std::atan2(-f.x, -f.z);
    ed.viewport().pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
    ed.saveSceneAs("scenes/example.scene.json");
}

// Scripted checks of the editor's commands (run with --self-test; exits 1 on failure).
void runSelfTest(editor::Editor& ed) {
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) ++failures;
        if (ok) SD_INFO("self-test ok: {}", what);
        else SD_ERROR("self-test FAILED: {}", what);
    };
    auto count = [&] {
        size_t n = 0;
        for (auto [e, t] : ed.world().view<Transform>().each()) {
            (void)t;
            if (!ed.world().pendingDestroy(e)) ++n;
        }
        return n;
    };
    const size_t start = count();
    Entity cube = ed.createEntity("cube");
    check(count() == start + 1 && ed.world().has<MeshRenderer>(cube), "create cube");
    ed.undo();
    check(count() == start, "undo create");
    ed.redo();
    check(count() == start + 1, "redo create");
    Entity relic = ed.world().findByName("Relic");
    Entity copy = ed.duplicate(relic);
    check(copy != kNullEntity && ed.world().children(relic).size() == 1 && ed.world().children(copy).size() == 1,
          "duplicate keeps children");
    check(ed.reparent(copy, ed.world().findByName("Player")), "reparent");
    check(!ed.reparent(ed.world().findByName("Player"), copy), "reparent refuses a cycle");
    const size_t beforePlay = count();
    const vec3 relicPos = ed.world().get<Transform>(relic).position;
    ed.play();
    check(ed.playing() && count() == beforePlay && ed.world().valid(relic), "play copies the world with the same ids");
    ed.world().get<Transform>(relic).position.y += 5.0f;
    ed.world().destroy(relic);
    ed.world().flushDestroyed();
    ed.stop();
    check(!ed.playing() && ed.world().valid(relic) && ed.world().get<Transform>(relic).position == relicPos,
          "stop restores the edit world");
    ed.destroy(copy);
    ed.world().flushDestroyed();
    check(count() == beforePlay - 2, "delete removes children");
    while (ed.canUndo()) ed.undo();
    check(count() == start, "undo everything");
    std::string tmp = ed.projectDir() + "selftest.scene.json";
    check(ed.saveSceneAs(tmp), "save");
    check(ed.openScene(tmp) && count() == start, "reopen");
    std::remove(tmp.c_str());
    SD_INFO("self-test {} ({} failures)", failures ? "FAILED" : "passed", failures);
    std::exit(failures ? 1 : 0);
}

} // namespace

int main(int argc, char** argv) {
    editor::EditorOptions options;
#ifdef SD_EDITOR_PROJECT_DIR
    options.projectDir = SD_EDITOR_PROJECT_DIR;
#endif
    options.openScene = "scenes/example.scene.json";
    bool sceneGiven = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--project") && i + 1 < argc) options.projectDir = argv[++i];
        else if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) { options.openScene = argv[++i]; sceneGiven = true; }
        else if (!std::strcmp(argv[i], "--capture-ui") && i + 1 < argc) options.capturePath = argv[++i];
        else if (!std::strcmp(argv[i], "--autoplay") && i + 1 < argc) options.autoPlayAfterFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--ui-frames") && i + 1 < argc) options.captureAfterFrames = std::atoi(argv[++i]);
    }
    // First run: there is no example scene yet; onStart builds it.
    if (!sceneGiven && !std::filesystem::exists(std::filesystem::path(options.projectDir) / options.openScene)) options.openScene.clear();
    bool selfTest = false;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--self-test")) selfTest = true;
    std::string selectName;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--select") && i + 1 < argc) selectName = argv[++i];
    options.onStart = [sceneGiven, selectName, selfTest](editor::Editor& ed) {
        // First run: the example scene doesn't exist yet, so build and save it.
        if (!sceneGiven && ed.scenePath().empty()) buildExampleScene(ed);
        if (!selectName.empty()) ed.select(ed.world().findByName(selectName));
        if (selfTest) runSelfTest(ed);
    };

    registerExampleGame();

    AppConfig cfg;
    cfg.window.title = "Standard Editor";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    cfg.srgbSwapchain = false; // ImGui draws straight to the swapchain
    Application app(cfg, argc, argv);
    app.setScene(std::make_unique<Scene>());
    app.attachLayer(std::make_unique<editor::Editor>(options));
    return app.run();
}
