// Sandbox: exercises the engine foundations.
//   - a few hundred instanced cubes, spheres and a floor
//   - orbiting point lights plus a "lantern" light that follows the player sphere
//   - fixed-step movement with interpolation, runtime spawn/despawn
//   - follow camera, F1 free-fly camera, F3 debug overlay, Tab switches scenes
//   - key 2: first-person walk room (colliders, raycast interaction); 1 goes back
//   - tweens (pulsing lights, T pops the player) and music crossfades (C)
//   - key 3 (from the walk room) or SD_SANDBOX_SCENE=gfx: graphics showcase (GraphicsScene.cpp)
//   - key 3 (from the showcase) or SD_SANDBOX_SCENE=physics: rigid-body playground (PhysicsScene below)
//   - key 4 (from the showcase) or SD_SANDBOX_SCENE=anim: skeletal animation (AnimationScene.cpp)
//   - key 5 (from the showcase) or SD_SANDBOX_SCENE=script: Luau scripts (ScriptScene below, assets/scripts/)
//   - key 6 (from the showcase) or SD_SANDBOX_SCENE=particles: particle presets (ParticleScene.cpp)
//   - key 7 (from the showcase) or SD_SANDBOX_SCENE=nav: AI navigation, agents in a maze (NavScene.cpp)
//   - key 8 (from the showcase) or SD_SANDBOX_SCENE=audio: 3D audio, occlusion, doppler, reverb (AudioScene.cpp)
//   - key 9 (from the showcase) or SD_SANDBOX_SCENE=stream: world streaming over a 6x6 cell level (StreamScene.cpp)
//   - F6 (from the showcase) or SD_SANDBOX_SCENE=terrain: sculptable terrain with layers and foliage (TerrainScene.cpp)
//   - F7 (from the showcase) or SD_SANDBOX_SCENE=room: realistic reading room, ray tracing and DLSS (ReadingRoomScene.cpp)
//   - F8 (from the showcase) or SD_SANDBOX_SCENE=fluid: water, particle liquids, buoyancy (FluidScene.cpp)
//   - SD_SANDBOX_SCENE=storybook: the painted storybook look and paint flaking off made things (StorybookScene.cpp)
//   - SD_SANDBOX_SCENE=machines: machines and a gun built from parts that move, glow, break off and swap (MachineScene.cpp)
//   - key 0 (from the showcase) or SD_SANDBOX_SCENE=ui: game UI menus, HUD, dialogue, inventory (UiScene.cpp)
//
// Tool mode: sandbox --split-scene <scene> <outputDir> [cellSize] [name] splits a scene file
// into streaming cells plus a manifest (streaming/SceneSplitter.h) and exits.
#include <Standard.h>
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include "AnimationScene.h"
#include "AudioScene.h"
#include "FluidScene.h"
#include "GraphicsScene.h"
#include "NavScene.h"
#include "ParticleScene.h"
#include "StorybookScene.h"
#include "MachineScene.h"
#include "ReadingRoomScene.h"
#include "StreamScene.h"
#include "TerrainScene.h"
#include "UiScene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace sd;

namespace {

class TitleScene;
std::unique_ptr<Scene> makeAnimationScene(); // key 1 in it comes back to the showcase
std::unique_ptr<Scene> makeParticleScene();  // likewise
std::unique_ptr<Scene> makeNavScene();       // likewise
std::unique_ptr<Scene> makeAudioScene();     // likewise
std::unique_ptr<Scene> makeStreamScene();    // likewise
std::unique_ptr<Scene> makeTerrainScene();   // likewise
std::unique_ptr<Scene> makeReadingRoomScene(); // likewise
std::unique_ptr<Scene> makeFluidScene();     // likewise
std::unique_ptr<Scene> makeUiScene();        // likewise

// F5 quicksave / F9 quickload (save/SaveSystem.h) with a short toast. The save and
// load themselves run at the end of the frame (requestSave / requestLoad).
class QuickSaveKeys {
public:
    void update(Application& app, float dt) {
        SaveSystem& saves = app.saves();
        if (!m_init) m_seen = saves.messageSerial(); // no toast for what happened before this scene
        m_init = true;
        if (app.input().pressed(SDL_SCANCODE_F5)) saves.requestSave(SaveSystem::kQuickSlot);
        if (app.input().pressed(SDL_SCANCODE_F9)) saves.requestLoad(SaveSystem::kQuickSlot);
        if (saves.messageSerial() != m_seen) {
            m_seen = saves.messageSerial();
            m_text = saves.lastMessage();
            m_timer = 2.5f;
        }
        m_timer -= dt;
    }
    void draw(Overlay2D& ov, const vec2& screen) const {
        if (m_timer <= 0.0f || m_text.empty()) return;
        const float a = std::min(1.0f, m_timer / 0.4f);
        const vec2 ts = ov.measureText(m_text, 2.5f);
        const vec2 pos{(screen.x - ts.x) * 0.5f, 70.0f};
        ov.rect(pos - vec2(14.0f, 10.0f), ts + vec2(28.0f, 20.0f), {0.05f, 0.06f, 0.1f, 0.75f * a});
        ov.text(pos, m_text, vec4(1.0f, 0.86f, 0.6f, a), 2.5f);
    }

private:
    u64 m_seen = 0;
    bool m_init = false;
    float m_timer = 0.0f;
    std::string m_text;
};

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
        m_player = w.create(Transform{{0.0f, 0.6f, 0.0f}, quat(1, 0, 0, 0), vec3(kPlayerScale)}, "Player");
        w.add<MeshRenderer>(m_player, m_sphere, Material{vec4(1.0f, 0.85f, 0.5f, 1.0f), vec3(1.0f, 0.7f, 0.3f), false});
        w.add<PointLightComponent>(m_player, PointLightComponent{color::hex(0xffc27a), 2.5f, 9.0f, {0, 0.8f, 0}});

        // Orbiting colored lights with small unlit spheres to show where they are.
        const vec3 colors[3] = {color::hex(0x4fa3ff), color::hex(0xff5a7a), color::hex(0x7aff9a)};
        for (int i = 0; i < 3; ++i) {
            m_orbiters[i] = w.create(Transform{{0, 2, 0}, quat(1, 0, 0, 0), vec3(0.25f)});
            w.add<MeshRenderer>(m_orbiters[i], m_sphere, Material{vec4(colors[i], 1.0f), vec3(0.0f), true});
            w.add<PointLightComponent>(m_orbiters[i], PointLightComponent{colors[i], 2.0f, 8.0f});
            // Pulse each light's intensity forever, back and forth, each at its own pace.
            // Components are looked up by entity: never hold a raw reference into the World.
            const float periods[3] = {0.9f, 1.4f, 2.2f};
            Entity orbiter = m_orbiters[i];
            tweens.custom(periods[i], [this, orbiter](float t) {
                if (auto* light = world().tryGet<PointLightComponent>(orbiter)) light->intensity = math::lerp(0.6f, 3.4f, t);
            }, ease::inOutSine).loops(-1).yoyo(true);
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
        m_drone = app().audio().load("sounds/drone_loop.wav");
        m_chord = makeChordLoop();
        app().audio().playMusic(m_drone, 0.35f, 2.0f);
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
        if (in.pressed(SDL_SCANCODE_2)) {
            app().window().setRelativeMouse(false);
            app().setScene(makeWalk());
        }
        if (in.pressed(SDL_SCANCODE_3)) {
            app().window().setRelativeMouse(false);
            app().setScene(makePhysics());
        }
        if (in.pressed(SDL_SCANCODE_4)) {
            app().window().setRelativeMouse(false);
            app().setScene(makeAnimationScene());
        }
        if (in.pressed(SDL_SCANCODE_5)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeScripts());
        }
        if (in.pressed(SDL_SCANCODE_6)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeParticleScene());
        }
        if (in.pressed(SDL_SCANCODE_7)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeNavScene());
        }
        if (in.pressed(SDL_SCANCODE_8)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeAudioScene());
        }
        if (in.pressed(SDL_SCANCODE_9)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeStreamScene());
        }
        if (in.pressed(SDL_SCANCODE_0)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeUiScene());
        }
        if (in.pressed(SDL_SCANCODE_F6)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeTerrainScene());
        }
        if (in.pressed(SDL_SCANCODE_F7)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeReadingRoomScene());
        }
        if (in.pressed(SDL_SCANCODE_F8)) {
            app().audio().stopMusic(0.5f);
            app().setScene(makeFluidScene());
        }
        if (in.pressed(SDL_SCANCODE_M)) {
            m_musicOn = !m_musicOn;
            app().audio().fadeMusicTo(m_musicOn ? 0.35f : 0.0f, 1.0f);
        }
        if (in.pressed(SDL_SCANCODE_C)) {
            // Toggle between the drone and the generated chord loop.
            m_droneCurrent = !m_droneCurrent;
            m_musicOn = true;
            app().audio().crossfadeMusic(m_droneCurrent ? m_drone : m_chord, 0.35f, 1.5f, 1.5f, 0.2f);
        }
        if (in.pressed(SDL_SCANCODE_T)) popPlayer();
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
                                     : "WASD move  Z/X lantern  Space spawn  T pop  M music  C track  F1 cam  F3 stats  2 walk  3 physics  Tab title  Esc";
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

    // T: grow the player sphere with an overshoot, then settle back (two chained tweens).
    void popPlayer() {
        tweens.cancel(m_popTween);
        auto setScale = [this](float s) {
            if (auto* t = world().tryGet<Transform>(m_player)) t->scale = vec3(s);
        };
        m_popTween = tweens.custom(0.35f, [setScale](float t) { setScale(math::lerp(kPlayerScale, 1.1f, t)); }, ease::outBack)
                         .onComplete([this, setScale] {
                             m_popTween = tweens.custom(0.5f, [setScale](float t) { setScale(math::lerp(1.1f, kPlayerScale, t)); },
                                                        ease::outBack);
                         });
    }

    // A 4 s seamless loop: every partial completes a whole number of cycles in 4 s
    // (frequencies are multiples of 0.25 Hz), so the end meets the start exactly.
    static SoundRef makeChordLoop() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
        const int n = spec.freq * 4;
        const float freqs[4] = {146.75f, 174.5f, 220.0f, 261.75f}; // D minor 7 (D3 F3 A3 C4)
        std::vector<u8> bytes(static_cast<size_t>(n) * sizeof(float));
        auto* out = reinterpret_cast<float*>(bytes.data());
        for (int i = 0; i < n; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(spec.freq);
            float v = 0.0f;
            for (int k = 0; k < 4; ++k) {
                // Each voice swells at 0.25 Hz or 0.5 Hz, staggered in phase.
                float swell = 0.6f + 0.4f * std::sin(math::kTau * (0.25f * static_cast<float>(1 + k % 2)) * t + static_cast<float>(k));
                v += swell * std::sin(math::kTau * freqs[k] * t);
            }
            out[i] = 0.12f * v;
        }
        return Audio::fromPcm(spec, std::move(bytes));
    }

    std::unique_ptr<Scene> makeTitle();
    std::unique_ptr<Scene> makeWalk();
    std::unique_ptr<Scene> makePhysics();
    std::unique_ptr<Scene> makeScripts();

    static constexpr float kPlayerScale = 0.6f;
    MeshRef m_cube, m_sphere, m_floor;
    SoundRef m_blip, m_drone, m_chord;
    bool m_musicOn = true;
    bool m_droneCurrent = true;
    TweenId m_popTween = kNullTween;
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

// First-person room: walk with WASD + mouse, collide with walls and props,
// look at the cube and press E. Key 1 returns to the showcase.
class WalkScene : public Scene {
public:
    void onEnter() override {
        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 32, 16));
        m_floor = r.createMesh(primitives::plane(kRoomX, kRoomZ, 1));
        // Named, so entities that a quickload brings back find their meshes.
        r.meshes().add("walk.cube", m_cube);
        r.meshes().add("walk.sphere", m_sphere);
        r.meshes().add("walk.floor", m_floor);

        environment.clearColor = color::hex(0x05060a);
        environment.ambient = color::hex(0x20222c);

        World& w = world();
        w.add<MeshRenderer>(w.create("Floor"), m_floor, Material{color::hex(0x4a4640, 1.0f)});

        const vec4 wallColor = color::hex(0x8a8474, 1.0f);
        const float hx = kRoomX * 0.5f, hz = kRoomZ * 0.5f, t = 0.3f;
        addBox("Wall N", {0.0f, kWallH * 0.5f, -hz - t * 0.5f}, {kRoomX + 2 * t, kWallH, t}, wallColor, kLayerWall);
        addBox("Wall S", {0.0f, kWallH * 0.5f, hz + t * 0.5f}, {kRoomX + 2 * t, kWallH, t}, wallColor, kLayerWall);
        addBox("Wall W", {-hx - t * 0.5f, kWallH * 0.5f, 0.0f}, {t, kWallH, kRoomZ}, wallColor, kLayerWall);
        addBox("Wall E", {hx + t * 0.5f, kWallH * 0.5f, 0.0f}, {t, kWallH, kRoomZ}, wallColor, kLayerWall);
        // Thin 0.1 m partition: the controller must not tunnel through it.
        addBox("Partition", {-2.0f, kWallH * 0.5f, -1.0f}, {0.1f, kWallH, 3.0f}, color::hex(0x6f7f8a, 1.0f), kLayerWall);

        const vec3 pillars[3] = {{2.5f, 0.0f, -2.0f}, {2.5f, 0.0f, 1.5f}, {-3.5f, 0.0f, 2.0f}};
        for (const vec3& p : pillars)
            addBox("Pillar", p + vec3(0.0f, kWallH * 0.5f, 0.0f), {0.5f, kWallH, 0.5f}, color::hex(0x9a7f62, 1.0f), kLayerWall);

        Entity ball = w.create(Transform{{1.4f, 0.6f, -2.8f}, quat(1, 0, 0, 0), vec3(1.2f)}, "Ball");
        w.add<MeshRenderer>(ball, m_sphere, Material{color::hex(0x5f8fd0, 1.0f)});
        w.add<Collider>(ball, Collider::sphere(0.5f)); // radius scales with the entity: 0.6 m

        m_prop = addBox("Strange Cube", {0.0f, 0.9f, -3.4f}, vec3(0.5f), kPropColors[0], kLayerInteractable);
        // A pedestal under it, so the cube sits at eye level-ish.
        addBox("Pedestal", {0.0f, 0.325f, -3.4f}, {0.6f, 0.65f, 0.6f}, color::hex(0x55504a, 1.0f), kLayerWall);

        w.add<PointLightComponent>(w.create(Transform{{-2.5f, 2.4f, 2.0f}}), PointLightComponent{color::hex(0xffc27a), 2.2f, 9.0f});
        w.add<PointLightComponent>(w.create(Transform{{2.0f, 2.4f, -2.5f}}), PointLightComponent{color::hex(0x9fc4ff), 2.0f, 9.0f});

        m_player.setPosition({0.0f, 0.0f, 2.5f});
        m_player.lookAt({0.0f, 1.0f, -3.4f});
        m_player.applyToCamera(camera, 1.0f);
    }

    void onExit() override { app().window().setRelativeMouse(false); }

    void fixedUpdate(float dt) override { m_player.fixedUpdate(world(), app().input(), dt); }

    void update(float dt) override {
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
        if (in.pressed(SDL_SCANCODE_1)) app().setScene(std::make_unique<ShowcaseScene>());
        if (in.pressed(SDL_SCANCODE_3)) app().setScene(std::make_unique<sandbox::GraphicsScene>());
        if (in.pressed(SDL_SCANCODE_L)) m_player.setLocked(!m_player.locked());
        m_quickSave.update(app(), dt);

        m_player.update(in, app().window(), dt);

        m_hover = m_player.probe(world()).entity;
        if (m_hover != kNullEntity && !m_player.locked() && in.pressed(SDL_SCANCODE_E)) {
            m_propColor = (m_propColor + 1) % 2;
            world().get<MeshRenderer>(m_prop).material.color = kPropColors[m_propColor];
        }
    }

    void render(Renderer& renderer, float alpha) override {
        m_player.applyToCamera(camera, alpha);
        Scene::render(renderer, alpha);
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        vec2 size = vec2(r.frameSize());
        vec2 centre = size * 0.5f;

        // Crosshair dot; brighter when something can be used.
        bool hot = m_hover != kNullEntity;
        ov.rect(centre - vec2(3.0f), vec2(6.0f), {0, 0, 0, 0.5f});
        ov.rect(centre - vec2(2.0f), vec2(4.0f), hot ? color::hex(0xffc27a, 1.0f) : vec4(1, 1, 1, 0.8f));

        if (hot) {
            std::string label = "E: ";
            if (const Name* n = world().tryGet<Name>(m_hover)) label += n->value;
            vec2 ls = ov.measureText(label, 2.0f);
            ov.text({centre.x - ls.x * 0.5f, centre.y + 24.0f}, label, vec4(1.0f), 2.0f);
        }
        if (m_player.locked()) {
            const char* locked = "LOCKED";
            vec2 ls = ov.measureText(locked, 3.0f);
            ov.text({centre.x - ls.x * 0.5f, 48.0f}, locked, color::hex(0xff6a6a, 1.0f), 3.0f);
        }

        m_quickSave.draw(ov, size);
        const char* help = "WASD walk  Shift run  Mouse look  E use  L lock  F5 save  F9 load  1 showcase  Esc quit";
        vec2 ts = ov.measureText(help, 2.0f);
        ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
        ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
    }

    void onSave(SaveData& data) override {
        data.game["feet"] = toJson(m_player.feet());
        data.game["yaw"] = m_player.yaw();
        data.game["pitch"] = m_player.pitch();
        data.game["propColor"] = m_propColor;
    }
    void onLoad(const SaveData& data) override {
        vec3 feet = m_player.feet();
        if (data.game.contains("feet")) fromJson(data.game["feet"], feet);
        m_player.setPosition(feet);
        m_player.setYawPitch(data.game.value("yaw", m_player.yaw()), data.game.value("pitch", m_player.pitch()));
        m_propColor = data.game.value("propColor", 0) % 2;
    }

private:
    static constexpr float kRoomX = 10.0f;
    static constexpr float kRoomZ = 8.0f;
    static constexpr float kWallH = 3.0f;
    static inline const vec4 kPropColors[2] = {color::hex(0xd05f5f, 1.0f), color::hex(0x5fd08a, 1.0f)};

    // Unit cube scaled to `size`, with a matching box collider on `layer`.
    Entity addBox(const char* name, const vec3& centre, const vec3& size, const vec4& tint, u32 layer) {
        Entity e = world().create(Transform{centre, quat(1, 0, 0, 0), size}, name);
        world().add<MeshRenderer>(e, m_cube, Material{tint});
        world().add<Collider>(e, Collider::box(vec3(0.5f), layer));
        return e;
    }

    MeshRef m_cube, m_sphere, m_floor;
    FirstPersonController m_player;
    Entity m_prop = kNullEntity;
    Entity m_hover = kNullEntity;
    int m_propColor = 0;
    QuickSaveKeys m_quickSave;
};

// Physics playground (Jolt behind sd::PhysicsWorld): walk around with a
// CharacterController, climb the ramp and stairs, ride the lift, throw balls at a
// pyramid of boxes, swing the door, pull the chain, ride the turntable and carry
// things (hold E). F2 shows the physics shapes. Key 1 returns to the showcase.
class PhysicsScene : public Scene {
public:
    void onEnter() override {
        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 24, 12));
        r.meshes().add("physics.cube", m_cube); // named: quickload brings thrown balls back with them
        r.meshes().add("physics.sphere", m_sphere);
        m_blip = app().audio().load("sounds/blip.wav");

        environment.clearColor = color::hex(0x9db8d6);
        environment.ambient = color::hex(0x66707c);
        environment.sun = true;
        environment.sunDirection = glm::normalize(vec3(-0.45f, -0.8f, -0.35f));
        environment.sunIntensity = 2.5f;

        const vec4 ground = color::hex(0x6f7468, 1.0f);
        const vec4 stone = color::hex(0x9a9488, 1.0f);
        addStatic("Floor", {0.0f, -0.5f, 0.0f}, {60.0f, 1.0f, 60.0f}, ground);

        // A 20 degree ramp up to a 2 m platform, and stairs down its other side.
        const float x0 = -14.0f, zc = -8.0f, top = 2.0f;
        const float angle = math::radians(20.0f);
        const float run = top / std::tan(angle);  // 5.5 m
        const float length = top / std::sin(angle);
        const vec3 slopeNormal{-std::sin(angle), std::cos(angle), 0.0f};
        addStatic("Ramp", vec3(x0 + run * 0.5f, top * 0.5f, zc) - slopeNormal * 0.15f, {length, 0.3f, 4.0f}, stone,
                  glm::angleAxis(angle, vec3(0.0f, 0.0f, 1.0f)));
        const float platformX = x0 + run;
        addStatic("Platform", {platformX + 2.0f, top * 0.5f, zc}, {4.0f, top, 4.0f}, stone);
        for (int i = 0; i < 7; ++i) {
            const float h = top - 0.25f * static_cast<float>(i + 1);
            addStatic("Stair", {platformX + 4.0f + 0.4f * static_cast<float>(i) + 0.2f, h * 0.5f, zc}, {0.4f, h, 4.0f},
                      color::hex(0x8a8474, 1.0f));
        }
        // A steeper slope for things to slide and roll down.
        addStatic("Slide", {11.0f, 1.25f, -9.0f}, {4.0f, 0.3f, 6.0f}, stone, glm::angleAxis(math::radians(32.0f), vec3(1.0f, 0.0f, 0.0f)));

        // Pyramid: 10 + 9 + ... + 1 = 55 boxes.
        const float box = 0.6f;
        for (int row = 0; row < 10; ++row) {
            for (int i = 0; i < 10 - row; ++i) {
                const float x = 3.0f + (static_cast<float>(i) - 0.5f * static_cast<float>(9 - row)) * (box + 0.02f);
                const vec3 tint = glm::mix(color::hex(0xc98a4b), color::hex(0x7a4a2a), static_cast<float>((i * 7 + row * 3) % 5) / 4.0f);
                Entity e = world().create(Transform{{x, box * 0.5f + static_cast<float>(row) * box, -3.0f}, quat(1, 0, 0, 0), vec3(box)}, "Box");
                world().add<MeshRenderer>(e, m_cube, Material{vec4(tint, 1.0f)});
                world().add<RigidBody>(e, RigidBody::dynamic(4.0f));
                world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f))); // scales with the entity: 0.3 m half extents
            }
        }

        // Spheres: some on the ramp (they roll down at once), some on the platform and the slide.
        const vec3 spots[9] = {{x0 + 2.0f, 1.3f, zc - 1.0f}, {x0 + 3.0f, 1.7f, zc}, {x0 + 4.0f, 2.1f, zc + 1.0f},
                               {platformX + 1.0f, 2.4f, zc - 1.0f}, {platformX + 2.0f, 2.4f, zc + 1.0f}, {platformX + 3.0f, 2.4f, zc},
                               {10.0f, 3.5f, -10.5f}, {11.0f, 3.6f, -10.5f}, {12.0f, 3.7f, -10.5f}};
        for (int i = 0; i < 9; ++i) {
            const float radius = 0.25f + 0.05f * static_cast<float>(i % 3);
            RigidBody rb = RigidBody::dynamic(6.0f);
            rb.restitution = 0.45f;
            addBall(spots[i], radius, rb, color::hex(i % 2 ? 0x4f8fd0 : 0xd05f6f, 1.0f));
        }

        // A kinematic lift: gameplay moves its Transform, physics carries what stands on it.
        m_lift = world().create(Transform{{-4.0f, 0.1f, 4.0f}, quat(1, 0, 0, 0), {2.5f, 0.2f, 2.5f}}, "Lift");
        world().add<MeshRenderer>(m_lift, m_cube, Material{color::hex(0xd8b04a, 1.0f)});
        world().add<RigidBody>(m_lift, RigidBody::kinematic());
        world().add<CollisionShape>(m_lift, CollisionShape::box(vec3(0.5f)));

        buildJointToys();

        m_player = std::make_unique<CharacterController>(physics(), vec3(0.0f, 0.0f, 8.0f));

        // Thrown balls click when they hit something hard enough.
        physics().setContactCallback([this](const ContactEvent& ev) {
            if (ev.type != ContactEvent::Type::Begin || ev.speed < 2.5f || m_soundCooldown > 0.0f) return;
            if (!world().has<Thrown>(ev.a) && !world().has<Thrown>(ev.b)) return;
            app().audio().play(m_blip, math::clamp(ev.speed / 20.0f, 0.15f, 0.8f), 0.6f + 0.02f * std::min(ev.speed, 20.0f));
            m_soundCooldown = 0.06f;
        });

        m_pitch = -0.12f;
        updateCamera(1.0f);
    }

    void onExit() override { app().window().setRelativeMouse(false); }

    void fixedUpdate(float dt) override {
        Input& in = app().input();
        m_time += dt;
        m_soundCooldown -= dt;

        world().get<Transform>(m_lift).position.y = 0.1f + 1.4f * (1.0f - std::cos(m_time * 0.8f));

        vec3 wish(0.0f);
        bool jump = false;
        if (!m_freeCam) {
            const vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
            const vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
            wish = right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
            if (glm::dot(wish, wish) > 0.0f) wish = glm::normalize(wish) * (in.held(SDL_SCANCODE_LSHIFT) ? 6.5f : 4.0f);
            jump = in.pressedSinceLastStep(SDL_SCANCODE_F) || m_jumpQueued;
        }
        m_jumpQueued = false;
        m_player->fixedUpdate(wish, jump, dt);

        if (in.pressedSinceLastStep(SDL_SCANCODE_SPACE) || m_throwQueued) throwBall();
        m_throwQueued = false;
        updateGrab(in.held(SDL_SCANCODE_E));
    }

    void update(float dt) override {
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
        if (in.pressed(SDL_SCANCODE_1)) app().setScene(makeShowcase());
        if (in.pressed(SDL_SCANCODE_R)) app().setScene(std::make_unique<PhysicsScene>());
        if (in.pressed(SDL_SCANCODE_F2)) physics().setDebugDraw(!physics().debugDraw());
        m_quickSave.update(app(), dt);
        if (in.pressed(SDL_SCANCODE_F1)) {
            m_freeCam = !m_freeCam;
            if (m_freeCam) m_freeController.syncFrom(camera);
            app().window().setRelativeMouse(false);
        }
        // Mouse buttons have no fixed-step latch: remember them for fixedUpdate.
        if (in.pressed(MouseButton::Left)) m_throwQueued = true;

        if (m_freeCam) {
            m_freeController.update(camera, in, app().window(), dt);
        } else {
            if (in.pressed(MouseButton::Right)) m_jumpQueued = true;
            if (!app().window().relativeMouse()) app().window().setRelativeMouse(true);
            const vec2 d = in.mouseDelta();
            m_yaw -= d.x * 0.0022f;
            m_pitch = math::clamp(m_pitch - d.y * 0.0022f, -1.45f, 1.45f);
        }
        m_stepMs = math::lerp(m_stepMs, physics().lastStepMs(), 0.1f);
    }

    void render(Renderer& renderer, float alpha) override {
        if (!m_freeCam) updateCamera(alpha);
        Scene::render(renderer, alpha);
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        vec2 size = vec2(r.frameSize());
        vec2 centre = size * 0.5f;
        ov.rect(centre - vec2(3.0f), vec2(6.0f), {0, 0, 0, 0.5f});
        ov.rect(centre - vec2(2.0f), vec2(4.0f), {1, 1, 1, 0.8f});

        char buf[96];
        std::snprintf(buf, sizeof(buf), "Bodies %zu (awake %zu)  Physics step %.2f ms", physics().bodyCount(),
                      physics().activeBodyCount(), static_cast<double>(m_stepMs));
        vec2 bs = ov.measureText(buf, 2.0f);
        ov.rect({size.x - bs.x - 20.0f, 6.0f}, {bs.x + 16.0f, bs.y + 12.0f}, {0, 0, 0, 0.45f});
        ov.text({size.x - bs.x - 12.0f, 12.0f}, buf, color::hex(0xffc27a, 1.0f), 2.0f);

        m_quickSave.draw(ov, size);
        const char* help = m_freeCam ? "FREE CAMERA  RMB look, WASD/QE move, Shift fast, F1 walk  Space/LMB throw  E grab  F2 shapes  F5/F9 save/load  R reset  1 showcase"
                                     : "WASD walk  Shift run  Mouse look  F/RMB jump  Space/LMB throw  E hold to grab  F2 shapes  F5/F9 save/load  R reset  F1 free cam  1 showcase";
        vec2 ts = ov.measureText(help, 2.0f);
        ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
        ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
    }

    // Quicksave: the world is saved by the engine; the player and the lift clock here.
    void onSave(SaveData& data) override {
        data.game["feet"] = toJson(m_player->feet());
        data.game["yaw"] = m_yaw;
        data.game["pitch"] = m_pitch;
        data.game["time"] = m_time;
    }
    void onLoad(const SaveData& data) override {
        vec3 feet = m_player->feet();
        if (data.game.contains("feet")) fromJson(data.game["feet"], feet);
        m_player->setFeet(feet);
        m_yaw = data.game.value("yaw", m_yaw);
        m_pitch = data.game.value("pitch", m_pitch);
        m_time = data.game.value("time", m_time);
        // Entity handles kept here may name entities the load removed.
        std::erase_if(m_thrown, [this](Entity e) { return !world().valid(e); });
        if (!world().valid(m_grabAnchor)) m_grabAnchor = kNullEntity;
    }

private:
    struct Thrown {}; // tag: a ball the player threw

    static constexpr float kEyeHeight = 1.6f;
    static constexpr size_t kMaxThrown = 40;

    // Unit cube scaled to `size` with a matching static box body.
    Entity addStatic(const char* name, const vec3& centre, const vec3& size, const vec4& tint, const quat& rotation = quat(1, 0, 0, 0)) {
        Entity e = world().create(Transform{centre, rotation, size}, name);
        world().add<MeshRenderer>(e, m_cube, Material{tint});
        world().add<RigidBody>(e, RigidBody::fixed());
        world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        return e;
    }

    Entity addBall(const vec3& centre, float radius, const RigidBody& rb, const vec4& tint) {
        Entity e = world().create(Transform{centre, quat(1, 0, 0, 0), vec3(radius * 2.0f)}, "Ball");
        world().add<MeshRenderer>(e, m_sphere, Material{tint});
        world().add<RigidBody>(e, rb);
        world().add<CollisionShape>(e, CollisionShape::sphere(0.5f)); // scales with the entity
        return e;
    }

    void throwBall() {
        RigidBody rb = RigidBody::dynamic(3.0f);
        rb.restitution = 0.4f;
        rb.continuous = true; // small and fast: don't tunnel through thin things
        const vec3 dir = camera.forward();
        Entity e = addBall(camera.position + dir * 0.7f, 0.18f, rb, color::hex(0xf2e9d0, 1.0f));
        world().add<Thrown>(e);
        physics().setLinearVelocity(e, dir * 22.0f + (m_freeCam ? vec3(0.0f) : m_player->velocity()));
        m_thrown.push_back(e);
        if (m_thrown.size() > kMaxThrown) {
            world().destroy(m_thrown.front());
            m_thrown.erase(m_thrown.begin());
        }
    }

    // Joint toys: a hinged door, a hanging chain and a motorised turntable.
    void buildJointToys() {
        const vec4 wood = color::hex(0x8b5a33, 1.0f);
        const vec4 metal = color::hex(0x5d6670, 1.0f);

        // Door in a frame: hinged to the world along its left edge, swings 100 degrees each way.
        const vec3 doorPos{-9.0f, 1.06f, 4.0f};
        addStatic("Door Post", doorPos + vec3(-0.62f, 0.0f, 0.0f), {0.12f, 2.12f, 0.2f}, metal);
        addStatic("Door Post", doorPos + vec3(0.62f, 0.0f, 0.0f), {0.12f, 2.12f, 0.2f}, metal);
        addStatic("Door Lintel", doorPos + vec3(0.0f, 1.12f, 0.0f), {1.36f, 0.12f, 0.2f}, metal);
        Entity door = world().create(Transform{doorPos, quat(1, 0, 0, 0), {1.1f, 2.1f, 0.08f}}, "Door");
        world().add<MeshRenderer>(door, m_cube, Material{wood});
        world().add<RigidBody>(door, RigidBody::dynamic(15.0f));
        world().add<CollisionShape>(door, CollisionShape::box(vec3(0.5f)));
        PhysicsJoint hinge = PhysicsJoint::hinge(kNullEntity, {-0.5f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
        hinge.limited = true;
        hinge.minLimit = -100.0f;
        hinge.maxLimit = 100.0f;
        world().add<PhysicsJoint>(door, hinge);

        // Chain: links hang from a beam, each one a ball socket to the one above.
        const vec3 top{0.0f, 4.6f, -8.0f};
        addStatic("Beam", top + vec3(0.0f, 0.1f, 0.0f), {2.0f, 0.2f, 0.3f}, metal);
        Entity above = kNullEntity;
        const float link = 0.32f;
        for (int i = 0; i < 9; ++i) {
            const vec3 centre = top - vec3(0.0f, link * (static_cast<float>(i) + 0.5f), 0.0f);
            Entity e = world().create(Transform{centre, quat(1, 0, 0, 0), {0.08f, link * 0.9f, 0.08f}}, "Chain Link");
            world().add<MeshRenderer>(e, m_cube, Material{metal});
            world().add<RigidBody>(e, RigidBody::dynamic(0.4f));
            world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
            world().add<PhysicsJoint>(e, PhysicsJoint::point(above, {0.0f, 0.5f / 0.9f, 0.0f})); // top end of the link
            above = e;
        }
        RigidBody weight = RigidBody::dynamic(3.0f);
        Entity ball = addBall(top - vec3(0.0f, link * 9.0f + 0.25f, 0.0f), 0.25f, weight, color::hex(0xc9a227, 1.0f));
        world().add<PhysicsJoint>(ball, PhysicsJoint::point(above, {0.0f, 0.5f, 0.0f}));

        // Turntable: a heavy disc on a motorised vertical hinge, with crates riding on it.
        const vec3 tablePos{8.0f, 0.2f, 3.0f};
        Entity table = world().create(Transform{tablePos, quat(1, 0, 0, 0), {3.0f, 0.2f, 3.0f}}, "Turntable");
        world().add<MeshRenderer>(table, m_cube, Material{color::hex(0x3f7f8f, 1.0f)});
        RigidBody heavy = RigidBody::dynamic(80.0f);
        heavy.allowSleep = false;
        world().add<RigidBody>(table, heavy);
        world().add<CollisionShape>(table, CollisionShape::box(vec3(0.5f)));
        PhysicsJoint spin = PhysicsJoint::hinge(kNullEntity, vec3(0.0f), {0.0f, 1.0f, 0.0f});
        spin.motor = true;
        spin.motorSpeed = 40.0f;   // degrees per second
        spin.motorForce = 4000.0f; // N m
        world().add<PhysicsJoint>(table, spin);
        for (int i = 0; i < 3; ++i) {
            const float a = static_cast<float>(i) * 2.094f;
            Entity crate = world().create(Transform{tablePos + vec3(std::cos(a) * 1.0f, 0.4f, std::sin(a) * 1.0f), quat(1, 0, 0, 0), vec3(0.5f)}, "Box");
            world().add<MeshRenderer>(crate, m_cube, Material{color::hex(0xc98a4b, 1.0f)});
            world().add<RigidBody>(crate, RigidBody::dynamic(4.0f));
            world().add<CollisionShape>(crate, CollisionShape::box(vec3(0.5f)));
        }
    }

    // Hold E: the dynamic body under the crosshair hangs from a kinematic anchor that
    // follows the camera, through a ball-socket joint (on the anchor, so a door keeps
    // its own hinge).
    void updateGrab(bool held) {
        if (!held) {
            if (m_grabAnchor != kNullEntity) world().destroy(m_grabAnchor);
            m_grabAnchor = kNullEntity;
            return;
        }
        const vec3 eye = camera.position, dir = camera.forward();
        if (m_grabAnchor == kNullEntity) {
            const RayHit hit = physics().raycast(Ray{eye, dir}, 4.0f);
            const RigidBody* rb = hit ? world().tryGet<RigidBody>(hit.entity) : nullptr;
            if (!rb || rb->type != RigidBody::Type::Dynamic) return;
            m_grabDistance = hit.distance;
            RigidBody anchor = RigidBody::kinematic();
            anchor.layer = 0;        // invisible to raycasts
            anchor.collidesWith = 0; // and touches nothing
            m_grabAnchor = world().create(Transform{hit.point}, "Grab Anchor");
            world().add<RigidBody>(m_grabAnchor, anchor);
            world().add<CollisionShape>(m_grabAnchor, CollisionShape::sphere(0.05f));
            world().add<PhysicsJoint>(m_grabAnchor, PhysicsJoint::point(hit.entity, vec3(0.0f)));
            return;
        }
        const PhysicsJoint& joint = world().get<PhysicsJoint>(m_grabAnchor);
        if (!world().valid(joint.other)) { // the held thing was destroyed
            world().destroy(m_grabAnchor);
            m_grabAnchor = kNullEntity;
            return;
        }
        world().get<Transform>(m_grabAnchor).position = eye + dir * m_grabDistance; // swept there by the step
    }

    void updateCamera(float alpha) {
        camera.position = m_player->interpolatedFeet(alpha) + vec3(0.0f, kEyeHeight, 0.0f);
        camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
    }

    std::unique_ptr<Scene> makeShowcase();

    MeshRef m_cube, m_sphere;
    SoundRef m_blip;
    std::unique_ptr<CharacterController> m_player;
    Entity m_lift = kNullEntity;
    Entity m_grabAnchor = kNullEntity; // kinematic body the held object hangs from
    float m_grabDistance = 2.0f;
    std::vector<Entity> m_thrown; // oldest first
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_time = 0.0f;
    float m_stepMs = 0.0f;
    float m_soundCooldown = 0.0f;
    bool m_throwQueued = false;
    bool m_jumpQueued = false;
    bool m_freeCam = false;
    FreeCameraController m_freeController;
    QuickSaveKeys m_quickSave;
};

// Luau scripting: everything that moves here is driven by a .luau file in
// assets/scripts (edit one while this runs and it reloads). The C++ side only
// builds the static set and attaches Script components. Key 1 returns to the showcase.
class ScriptScene : public Scene {
public:
    void onEnter() override {
        MeshLibrary& meshes = app().renderer().meshes();
        const MeshRef cube = meshes.get("cube");

        environment.clearColor = color::hex(0x9db8d6);
        environment.ambient = color::hex(0x66707c);
        environment.sun = true;
        environment.sunDirection = glm::normalize(vec3(-0.45f, -0.8f, -0.35f));
        environment.sunIntensity = 2.5f;

        World& w = world();
        auto block = [&](const char* name, const vec3& centre, const vec3& size, const vec4& tint) {
            Entity e = w.create(Transform{centre, quat(1, 0, 0, 0), size}, name);
            w.add<MeshRenderer>(e, cube, Material{tint});
            return e;
        };
        auto solid = [&](Entity e) {
            w.add<RigidBody>(e, RigidBody::fixed());
            w.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        };
        solid(block("Floor", {0.0f, -0.5f, 0.0f}, {40.0f, 1.0f, 40.0f}, color::hex(0x6f7468, 1.0f)));
        solid(block("Back Wall", {8.0f, 1.5f, 0.0f}, {0.5f, 3.0f, 10.0f}, color::hex(0x9a9488, 1.0f)));

        // spinner.luau: one file, three entities, each with its own state.
        const vec4 tints[3] = {color::hex(0xd05f6f, 1.0f), color::hex(0x4f8fd0, 1.0f), color::hex(0x6fbf73, 1.0f)};
        for (int i = 0; i < 3; ++i) {
            Entity e = block("Spinner", {-3.0f + 3.0f * static_cast<float>(i), 1.6f, -4.0f}, vec3(0.9f), tints[i]);
            w.add<Script>(e, Script{"scripts/spinner.luau"});
        }

        // spawner.luau: throws balls (which it creates, with ball.luau on each).
        Entity spawner = block("Spawner", {-6.0f, 1.0f, 0.0f}, {0.8f, 2.0f, 0.8f}, color::hex(0xd8b04a, 1.0f));
        w.add<Script>(spawner, Script{"scripts/spawner.luau"});

        // trigger_zone.luau: a sensor above the pad; it recolours the pad it finds by name.
        block("Pad", {2.0f, 0.03f, 0.0f}, {4.0f, 0.06f, 4.0f}, color::hex(0x404c66, 1.0f));
        Entity zone = w.create(Transform{{2.0f, 1.0f, 0.0f}}, "Zone");
        w.add<RigidBody>(zone, RigidBody::sensor());
        w.add<CollisionShape>(zone, CollisionShape::box({2.0f, 1.0f, 2.0f}));
        w.add<Script>(zone, Script{"scripts/trigger_zone.luau"});

        camera.position = {0.0f, 5.5f, 12.0f};
        camera.rotation = math::fromYawPitch(0.0f, -0.38f);
    }

    void update(float) override {
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
        if (in.pressed(SDL_SCANCODE_1)) app().setScene(makeShowcase());
        if (in.pressed(SDL_SCANCODE_R)) app().setScene(std::make_unique<ScriptScene>());
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        const vec2 size = vec2(r.frameSize());
        char buf[96];
        std::snprintf(buf, sizeof(buf), "Script instances %zu  errors %zu", scripts().instanceCount(), scripts().errorCount());
        const vec2 bs = ov.measureText(buf, 2.0f);
        ov.rect({size.x - bs.x - 20.0f, 6.0f}, {bs.x + 16.0f, bs.y + 12.0f}, {0, 0, 0, 0.45f});
        ov.text({size.x - bs.x - 12.0f, 12.0f}, buf, color::hex(0xffc27a, 1.0f), 2.0f);

        const char* help = "LUAU SCRIPTS (assets/scripts/*.luau, edit to hot reload)  Space throw a ball  R reset  1 showcase  Esc";
        const vec2 ts = ov.measureText(help, 2.0f);
        ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
        ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
    }

private:
    std::unique_ptr<Scene> makeShowcase();
};

std::unique_ptr<Scene> ShowcaseScene::makeScripts() { return std::make_unique<ScriptScene>(); }
std::unique_ptr<Scene> ScriptScene::makeShowcase() { return std::make_unique<ShowcaseScene>(); }
std::unique_ptr<Scene> ShowcaseScene::makeTitle() { return std::make_unique<TitleScene>(); }
std::unique_ptr<Scene> ShowcaseScene::makeWalk() { return std::make_unique<WalkScene>(); }
std::unique_ptr<Scene> ShowcaseScene::makePhysics() { return std::make_unique<PhysicsScene>(); }
std::unique_ptr<Scene> PhysicsScene::makeShowcase() { return std::make_unique<ShowcaseScene>(); }
std::unique_ptr<Scene> makeAnimationScene() {
    auto scene = std::make_unique<sandbox::AnimationScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}
std::unique_ptr<Scene> makeParticleScene() {
    auto scene = std::make_unique<sandbox::ParticleScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}
std::unique_ptr<Scene> makeNavScene() {
    auto scene = std::make_unique<sandbox::NavScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}
std::unique_ptr<Scene> makeAudioScene() {
    auto scene = std::make_unique<sandbox::AudioScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}
std::unique_ptr<Scene> makeUiScene() {
    auto scene = std::make_unique<sandbox::UiScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}

std::unique_ptr<Scene> makeStreamScene() {
    auto scene = std::make_unique<sandbox::StreamScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}

std::unique_ptr<Scene> makeTerrainScene() {
    auto scene = std::make_unique<sandbox::TerrainScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}

std::unique_ptr<Scene> makeReadingRoomScene() {
    auto scene = std::make_unique<sandbox::ReadingRoomScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}

std::unique_ptr<Scene> makeFluidScene() {
    auto scene = std::make_unique<sandbox::FluidScene>();
    scene->makeShowcase = [] { return std::unique_ptr<Scene>(std::make_unique<ShowcaseScene>()); };
    return scene;
}

// sandbox --split-scene <scene> <outputDir> [cellSize] [name]
int splitSceneTool(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: sandbox --split-scene <scene> <outputDir> [cellSize] [name]\n");
        return 2;
    }
    SceneSplitOptions opts;
    opts.outputDir = argv[3];
    if (argc > 4) opts.cellSize = static_cast<float>(std::atof(argv[4]));
    opts.name = argc > 5 ? argv[5] : std::filesystem::path(argv[2]).stem().string();
    SceneSplitResult r = splitSceneFile(argv[2], opts);
    if (!r) {
        std::fprintf(stderr, "split failed: %s\n", r.error.c_str());
        return 1;
    }
    std::printf("%zu entities in %zu cells -> %s\n", r.entities, r.manifest.cells.size(), r.manifestPath.c_str());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--split-scene") return splitSceneTool(argc, argv);
    try {
        AppConfig cfg;
        cfg.window.title = "Standard Sandbox";
        cfg.window.width = 1280;
        cfg.window.height = 720;
        Application app(cfg, argc, argv);
        // project.json next to the assets (input map, physics, render defaults), if the game ships one.
        app.loadProjectSettings(assets::root());
        // SD_SANDBOX_SCENE picks the starting scene (default: the showcase).
        const char* sceneEnv = SDL_getenv("SD_SANDBOX_SCENE");
        const std::string startScene = sceneEnv ? sceneEnv : "";
        if (startScene == "gfx") {
            app.setScene(std::make_unique<sandbox::GraphicsScene>());
        } else if (startScene == "anim") {
            app.setScene(makeAnimationScene());
        } else if (startScene == "physics") {
            app.setScene(std::make_unique<PhysicsScene>());
        } else if (startScene == "particles") {
            app.setScene(makeParticleScene());
        } else if (startScene == "nav") {
            app.setScene(makeNavScene());
        } else if (startScene == "audio") {
            app.setScene(makeAudioScene());
        } else if (startScene == "stream") {
            app.setScene(makeStreamScene());
        } else if (startScene == "terrain") {
            app.setScene(makeTerrainScene());
        } else if (startScene == "room") {
            app.setScene(makeReadingRoomScene());
        } else if (startScene == "fluid") {
            app.setScene(makeFluidScene());
        } else if (startScene == "storybook") {
            app.setScene(std::make_unique<sandbox::StorybookScene>());
        } else if (startScene == "machines") {
            app.setScene(std::make_unique<sandbox::MachineScene>());
        } else if (startScene == "ui") {
            app.setScene(makeUiScene());
        } else if (startScene == "script") {
            app.setScene(std::make_unique<ScriptScene>());
        } else if (startScene == "walk") {
            app.setScene(std::make_unique<WalkScene>());
        } else if (startScene == "title") {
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
