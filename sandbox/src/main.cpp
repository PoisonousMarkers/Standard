// Sandbox: exercises the engine foundations.
//   - a few hundred instanced cubes, spheres and a floor
//   - orbiting point lights plus a "lantern" light that follows the player sphere
//   - fixed-step movement with interpolation, runtime spawn/despawn
//   - follow camera, F1 free-fly camera, F3 debug overlay, Tab switches scenes
#include <Standard.h>
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

using namespace sd;

namespace {

class TitleScene;

class ShowcaseScene : public Scene {
public:
    void onEnter() override {
        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 32, 16));
        m_floor = r.createMesh(primitives::plane(60.0f, 60.0f, 1));

        environment.clearColor = color::hex(0x0b0d14);
        environment.ambient = color::hex(0x1a1d2a);
        environment.fog = true;
        environment.fogColor = color::hex(0x0b0d14);
        environment.fogStart = 12.0f;
        environment.fogEnd = 45.0f;

        World& w = world();
        Entity floor = w.create("Floor");
        w.add<MeshRenderer>(floor, m_floor, Material{color::hex(0x3a3f4f, 1.0f)});

        // Grid of pillars: 20 x 20 = 400 instances, drawn in one batch.
        for (int z = 0; z < 20; ++z) {
            for (int x = 0; x < 20; ++x) {
                float h = 0.4f + 1.6f * (0.5f + 0.5f * std::sin(x * 0.7f) * std::cos(z * 0.5f));
                Transform t;
                t.position = {(x - 9.5f) * 2.2f, h * 0.5f, (z - 9.5f) * 2.2f};
                t.scale = {0.8f, h, 0.8f};
                if ((x + z) % 7 == 0) continue; // leave some gaps
                Entity e = w.create(t);
                vec3 c = glm::mix(color::hex(0x6d7a99), color::hex(0xa58e6f), (x * 13 + z * 7) % 10 / 10.0f);
                w.add<MeshRenderer>(e, m_cube, Material{vec4(c, 1.0f)});
            }
        }

        // Player: a glowing sphere carrying the lantern light.
        m_player = w.create(Transform{{0.0f, 0.6f, 0.0f}, quat(1, 0, 0, 0), vec3(0.6f)}, "Player");
        w.add<MeshRenderer>(m_player, m_sphere, Material{vec4(1.0f, 0.85f, 0.5f, 1.0f), vec3(1.0f, 0.7f, 0.3f), false});
        w.add<PointLightComponent>(m_player, PointLightComponent{color::hex(0xffc27a), 2.5f, 9.0f, {0, 0.8f, 0}});

        // Orbiting colored lights with small unlit spheres to show where they are.
        const vec3 colors[3] = {color::hex(0x4fa3ff), color::hex(0xff5a7a), color::hex(0x7aff9a)};
        for (int i = 0; i < 3; ++i) {
            m_orbiters[i] = w.create(Transform{{0, 2, 0}, quat(1, 0, 0, 0), vec3(0.25f)});
            w.add<MeshRenderer>(m_orbiters[i], m_sphere, Material{vec4(colors[i], 1.0f), vec3(0.0f), true});
            w.add<PointLightComponent>(m_orbiters[i], PointLightComponent{colors[i], 2.0f, 8.0f});
        }

        // Models loaded from glTF (crate.glb stands in for a Blender export).
        if (ModelRef crate = app().renderer().loadModel("models/crate.glb")) {
            const vec3 spots[3] = {{-3.0f, 0.5f, 2.0f}, {-4.2f, 0.5f, 2.6f}, {-3.6f, 1.5f, 2.3f}};
            for (int i = 0; i < 3; ++i) {
                Transform t{spots[i], glm::angleAxis(0.4f * i, math::kUp), vec3(1.0f)};
                world().add<ModelRenderer>(world().create(t, "Crate"), ModelRenderer{crate});
            }
        }

        // A transparent cube to show blending.
        Entity glass = w.create(Transform{{3.0f, 1.0f, 3.0f}, quat(1, 0, 0, 0), vec3(1.5f)}, "Glass");
        w.add<MeshRenderer>(glass, m_cube, Material{vec4(0.5f, 0.8f, 1.0f, 0.35f)});

        camera.position = {0.0f, 7.0f, 10.0f};
        camera.lookAt({0, 0, 0});

        m_blip = app().audio().load("sounds/blip.wav");
        app().audio().playMusic(app().audio().load("sounds/drone_loop.wav"), 0.35f, 2.0f);
    }

    void onExit() override { app().audio().stopMusic(); }

    void fixedUpdate(float dt) override {
        Input& in = app().input();
        m_time += dt;

        // Player movement (camera-relative on the XZ plane).
        if (!m_freeCam) {
            vec3 fwd = camera.forward();
            fwd.y = 0.0f;
            fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : vec3(0, 0, -1);
            vec3 right = glm::cross(fwd, math::kUp);
            vec3 move = right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
            if (glm::dot(move, move) > 0.0f) move = glm::normalize(move);
            auto& t = world().get<Transform>(m_player);
            t.position += move * 5.0f * dt;
            t.position.x = math::clamp(t.position.x, -25.0f, 25.0f);
            t.position.z = math::clamp(t.position.z, -25.0f, 25.0f);
        }

        // Lantern radius on Z / X.
        auto& lantern = world().get<PointLightComponent>(m_player);
        lantern.radius = math::clamp(lantern.radius + in.axis(SDL_SCANCODE_Z, SDL_SCANCODE_X) * 6.0f * dt, 2.0f, 30.0f);

        for (int i = 0; i < 3; ++i) {
            float a = m_time * (0.6f + 0.2f * i) + i * math::kTau / 3.0f;
            float r = 6.0f + 3.0f * i;
            world().get<Transform>(m_orbiters[i]).position = {std::cos(a) * r, 1.5f + 0.5f * std::sin(m_time + i), std::sin(a) * r};
        }

        // Space: spawn a sphere that rises, then is destroyed after 3 seconds.
        if (in.pressedSinceLastStep(SDL_SCANCODE_SPACE)) spawnBubble();
        for (auto [e, t, b] : world().view<Transform, Bubble>().each()) {
            b.age += dt;
            t.position.y += dt * 1.5f;
            if (b.age > 3.0f) world().destroy(e);
        }
    }

    void update(float dt) override {
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
        if (in.pressed(SDL_SCANCODE_TAB)) app().setScene(makeTitle());
        if (in.pressed(SDL_SCANCODE_M)) {
            m_musicOn = !m_musicOn;
            app().audio().fadeMusicTo(m_musicOn ? 0.35f : 0.0f, 1.0f);
        }
        if (in.pressed(SDL_SCANCODE_F1)) {
            m_freeCam = !m_freeCam;
            if (m_freeCam) m_freeController.syncFrom(camera);
            else app().window().setRelativeMouse(false);
        }

        if (m_freeCam) {
            m_freeController.update(camera, in, app().window(), dt);
        } else {
            // Smooth follow camera behind and above the player.
            const auto& t = world().get<Transform>(m_player);
            vec3 target = t.position + vec3(0.0f, 7.0f, 9.0f);
            camera.position = math::damp(camera.position, target, 5.0f, dt);
            camera.lookAt(t.position);
        }
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        const char* help = m_freeCam ? "FREE CAMERA  RMB look, WASD/QE move, Shift fast, F1 exit"
                                     : "WASD move  Z/X lantern radius  Space spawn  M music  F1 free cam  F3 stats  Tab scene  Esc quit";
        vec2 ts = ov.measureText(help, 2.0f);
        ov.rect({0, size.y - ts.y - 16.0f}, {static_cast<float>(size.x), ts.y + 16.0f}, {0, 0, 0, 0.5f});
        ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);

        char buf[64];
        std::snprintf(buf, sizeof(buf), "Lantern radius %.1f  Entities %zu", world().get<PointLightComponent>(m_player).radius,
                      world().size());
        vec2 bs = ov.measureText(buf, 2.0f);
        ov.text({size.x - bs.x - 12.0f, 12.0f}, buf, color::hex(0xffc27a, 1.0f), 2.0f);
    }

private:
    struct Bubble {
        float age = 0.0f;
    };

    void spawnBubble() {
        const auto& p = world().get<Transform>(m_player).position;
        Entity e = world().create(Transform{p + vec3(0, 0.8f, 0), quat(1, 0, 0, 0), vec3(0.3f)});
        app().audio().play(m_blip, 0.7f, 0.9f + 0.2f * static_cast<float>(world().size() % 5) / 4.0f);
        world().add<MeshRenderer>(e, m_sphere, Material{vec4(0.6f, 0.9f, 1.0f, 0.7f), vec3(0.1f, 0.3f, 0.5f)});
        world().add<Bubble>(e);
    }

    std::unique_ptr<Scene> makeTitle();

    MeshRef m_cube, m_sphere, m_floor;
    SoundRef m_blip;
    bool m_musicOn = true;
    Entity m_player = kNullEntity;
    Entity m_orbiters[3]{};
    float m_time = 0.0f;
    bool m_freeCam = false;
    FreeCameraController m_freeController;
};

class TitleScene : public Scene {
public:
    void onEnter() override {
        m_cube = app().renderer().createMesh(primitives::cube());
        environment.clearColor = color::hex(0x151827);
        environment.ambient = color::hex(0x303550);
        m_spinner = world().create();
        world().add<MeshRenderer>(m_spinner, m_cube, Material{color::hex(0xffc27a, 1.0f)});
        world().add<PointLightComponent>(world().create(Transform{{2, 2, 3}}), PointLightComponent{vec3(1.0f), 2.0f, 12.0f});
        camera.position = {0, 0.5f, 4};
        camera.lookAt({0, 0, 0});
        m_typewriter.start(kDialogue);
    }
    void fixedUpdate(float dt) override {
        auto& t = world().get<Transform>(m_spinner);
        t.rotation = glm::angleAxis(dt * 1.2f, glm::normalize(vec3(0.3f, 1.0f, 0.2f))) * t.rotation;
    }
    void update(float dt) override {
        if (app().input().pressed(SDL_SCANCODE_TAB) || app().input().pressed(SDL_SCANCODE_RETURN))
            app().setScene(std::make_unique<ShowcaseScene>());
        if (app().input().pressed(SDL_SCANCODE_ESCAPE)) app().quit();
        // Space skips the reveal, or replays it once the text is complete.
        if (app().input().pressed(SDL_SCANCODE_SPACE)) {
            if (m_typewriter.done()) m_typewriter.start(kDialogue);
            else m_typewriter.skip();
        }
        m_typewriter.update(dt);
        m_time += dt;
    }
    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 s = r.frameSize();
        const char* title = "STANDARD ENGINE";
        vec2 ts = ov.measureText(title, 5.0f);
        ov.text({(s.x - ts.x) * 0.5f, s.y * 0.18f}, title, vec4(1.0f), 5.0f);

        // Slow pulsing fade, recorded first but drawn above everything else.
        float pulse = 0.125f * (1.0f - std::cos(m_time * 2.0f * 3.14159265f / 4.0f));
        ov.fullscreenFade({0.02f, 0.03f, 0.08f, pulse});

        TextStyle centred;
        centred.color = {1, 1, 1, 0.7f};
        ov.textCentered({s.x * 0.5f, s.y * 0.64f}, "Press Enter or Tab to start", centred);

        // Dialogue box near the bottom, text revealed by the typewriter.
        const float margin = 40.0f, pad = 18.0f;
        const float boxW = std::min(900.0f, static_cast<float>(s.x) - 2.0f * margin);
        const float boxH = 170.0f;
        const vec2 boxPos{(s.x - boxW) * 0.5f, s.y - boxH - margin};
        ov.rect(boxPos, {boxW, boxH}, {0.05f, 0.06f, 0.12f, 0.78f});
        ov.rectOutline(boxPos, {boxW, boxH}, {1.0f, 0.76f, 0.48f, 0.9f}, 2.0f);
        TextStyle speaker;
        speaker.color = color::hex(0xffc27a, 1.0f);
        ov.textBlock(boxPos + vec2(pad, pad), "LANTERN KEEPER", 0.0f, speaker);
        TextStyle body;
        body.lineSpacing = 1.25f;
        body.shadowColor = {0, 0, 0, 0.8f};
        ov.textBlock(boxPos + vec2(pad, pad + 30.0f), m_typewriter.text(), boxW - 2.0f * pad, body,
                     m_typewriter.visibleChars());
        TextStyle hint;
        hint.color = {1, 1, 1, 0.5f};
        hint.align = TextAlign::Right;
        ov.textBlock(boxPos + vec2(boxW - pad, boxH - pad - 14.0f),
                     m_typewriter.done() ? "Space: replay" : "Space: skip >", 0.0f, hint);
    }

private:
    static constexpr const char* kDialogue =
        "Welcome, traveller. The lanterns along this road were lit long before the engine was "
        "written, and they will burn long after it ships. Mind the bubbles - they pop when you "
        "least expect it.";
    MeshRef m_cube;
    Entity m_spinner = kNullEntity;
    Typewriter m_typewriter;
    float m_time = 0.0f;
};

std::unique_ptr<Scene> ShowcaseScene::makeTitle() { return std::make_unique<TitleScene>(); }

} // namespace

int main(int argc, char** argv) {
    try {
        AppConfig cfg;
        cfg.window.title = "Standard Sandbox";
        cfg.window.width = 1280;
        cfg.window.height = 720;
        Application app(cfg, argc, argv);
        // SD_SANDBOX_SCENE picks the starting scene (default: showcase).
        const char* sceneEnv = SDL_getenv("SD_SANDBOX_SCENE");
        const std::string startScene = sceneEnv ? sceneEnv : "";
        if (startScene == "title") {
            app.setScene(std::make_unique<TitleScene>());
        } else {
            app.setScene(std::make_unique<ShowcaseScene>());
        }
        return app.run();
    } catch (const std::exception& e) {
        SD_ERROR("Fatal: {}", e.what());
        return 1;
    }
}
