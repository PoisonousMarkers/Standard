#include "ParticleScene.h"
#include <cmath>
#include <cstdio>

namespace sd::sandbox {

namespace {
const vec3 kCameraPos{0.0f, 3.2f, 10.5f};
const vec3 kCameraTarget{0.0f, 1.3f, 0.0f};
constexpr float kSpacing = 3.3f;
} // namespace

void ParticleScene::onEnter() {
    auto& r = app().renderer();
    m_cube = r.createMesh(primitives::cube());
    m_floor = r.createMesh(primitives::plane(60.0f, 60.0f, 1));

    environment.clearColor = color::hex(0x07080d);
    environment.ambient = color::hex(0x262c40);
    environment.fog = true;
    environment.fogColor = color::hex(0x0b0d14);
    environment.fogStart = 15.0f;
    environment.fogEnd = 120.0f;
    environment.fogNoise = 0.2f;

    world().add<MeshRenderer>(world().create("Floor"), m_floor, Material{color::hex(0x3a3d46, 1.0f)});

    const auto names = ParticleEmitter::presetNames();
    for (size_t i = 0; i < names.size() && i < 6; ++i) {
        const float x = (static_cast<float>(i) - 2.5f) * kSpacing;
        Entity pedestal = world().create(Transform{{x, 0.3f, 0.0f}, quat(1, 0, 0, 0), {1.0f, 0.6f, 1.0f}}, "Pedestal");
        world().add<MeshRenderer>(pedestal, m_cube, Material{color::hex(0x55565e, 1.0f)});

        Entity e = world().create(Transform{{x, 0.6f, 0.0f}}, names[i]);
        ParticleEmitter fx = ParticleEmitter::preset(names[i]);
        fx.seed = static_cast<int>(i) + 1; // fixed: the render test compares frames
        const std::string name = names[i];
        if (name == "smoke") {
        } else if (name == "dust") {
            fx.boxSize = {2.6f, 2.6f, 2.6f};
            world().get<Transform>(e).position.y = 1.9f;
        } else if (name == "rain") {
            fx.boxSize = {2.6f, 0.2f, 2.6f};
            fx.rate = 260.0f;
            fx.lifetime = {0.47f, 0.5f}; // falls from 4.5 m to the pedestal top
            world().get<Transform>(e).position.y = 4.5f;
        } else if (name == "magic") {
            world().get<Transform>(e).position.y = 1.5f;
            m_magic = e;
        } else if (name == "sparks") {
            world().get<Transform>(e).position.y = 0.65f;
        }
        world().add<ParticleEmitter>(e, fx);
        m_emitters[i] = e;
    }

    // The fire lights its surroundings, and the smoke next to it (smoke is lit).
    m_fireLight = world().create(Transform{{-2.5f * kSpacing, 1.3f, 0.4f}}, "Fire light");
    PointLightComponent fire;
    fire.color = color::hex(0xff9040);
    fire.intensity = 3.0f;
    fire.radius = 7.0f;
    fire.volumetric = 0.4f;
    world().add<PointLightComponent>(m_fireLight, fire);
    // A cold light over the dust and the rain.
    PointLightComponent moon;
    moon.color = color::hex(0x9fc4ff);
    moon.intensity = 2.0f;
    moon.radius = 9.0f;
    moon.volumetric = 0.25f;
    world().add<PointLightComponent>(world().create(Transform{{1.0f * kSpacing, 4.0f, 2.0f}}, "Cold light"), moon);

    camera.position = kCameraPos;
    camera.lookAt(kCameraTarget);
    app().window().setRelativeMouse(false);
}

void ParticleScene::fixedUpdate(float dt) {
    m_time += dt;
    // Flicker the fire light (deterministic: driven by simulated time).
    if (auto* light = world().tryGet<PointLightComponent>(m_fireLight))
        light->intensity = 2.6f + 0.5f * std::sin(m_time * 13.0f) + 0.3f * std::sin(m_time * 31.0f + 1.0f);
    // The magic emitter simulates in local space: its particles circle with the entity.
    if (world().valid(m_magic)) {
        auto& t = world().get<Transform>(m_magic);
        t.rotation = glm::angleAxis(m_time * 1.5f, math::kUp);
    }
}

void ParticleScene::update(float dt) {
    Input& in = app().input();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) app().setScene(makeShowcase());
    // Z..N toggle the six emitters (the number keys switch scenes).
    const SDL_Scancode keys[6] = {SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V, SDL_SCANCODE_B, SDL_SCANCODE_N};
    for (int i = 0; i < 6; ++i) {
        if (!in.pressed(keys[i])) continue;
        if (auto* fx = world().tryGet<ParticleEmitter>(m_emitters[i])) {
            if (fx->playing()) fx->stop();
            else fx->play();
        }
    }
    if (in.pressed(SDL_SCANCODE_SPACE))
        if (auto* fx = world().tryGet<ParticleEmitter>(m_emitters[2])) fx->emit(80); // a burst of sparks
    if (in.pressed(SDL_SCANCODE_F1)) {
        m_freeCam = !m_freeCam;
        if (m_freeCam) {
            m_freeController.syncFrom(camera);
        } else {
            camera.position = kCameraPos;
            camera.lookAt(kCameraTarget);
        }
    }
    if (m_freeCam) m_freeController.update(camera, in, app().window(), dt);
}

void ParticleScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    const mat4 viewProj = camera.viewProjection(size.x / std::max(size.y, 1.0f));

    // Name and particle count under each pedestal.
    for (Entity e : m_emitters) {
        const auto* fx = world().tryGet<ParticleEmitter>(e);
        const auto* name = world().tryGet<Name>(e);
        if (!fx || !name) continue;
        vec3 base = world().get<Transform>(e).position;
        base.y = -0.15f;
        const vec4 clip = viewProj * vec4(base, 1.0f);
        if (clip.w <= 0.0f) continue;
        const vec2 ndc = vec2(clip) / clip.w;
        const vec2 px{(ndc.x * 0.5f + 0.5f) * size.x, (0.5f - ndc.y * 0.5f) * size.y};
        TextStyle style;
        style.color = fx->playing() ? vec4(1, 1, 1, 0.85f) : vec4(1, 1, 1, 0.4f);
        ov.textCentered(px, name->value, style);
    }

    const char* help = m_freeCam ? "FREE CAMERA  RMB look, WASD/QE move, Shift fast, F1 back"
                                 : "Z X C V B N toggle emitters  Space spark burst  F1 free cam  F3 stats  1 showcase  Esc";
    const vec2 ts = ov.measureText(help, 2.0f);
    ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
}

} // namespace sd::sandbox
