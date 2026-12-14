#include "AudioScene.h"
#include <cmath>
#include <cstdio>

namespace sd::sandbox {

namespace {
constexpr float kEyeHeight = 1.6f;
const vec3 kStart{0.0f, 0.0f, 12.0f};
const vec3 kDroneCentre{0.0f, 2.0f, -1.0f};
constexpr float kDroneRadius = 7.0f;
constexpr float kDroneSpeed = 16.0f; // m/s: a clear doppler swing
} // namespace

Entity AudioScene::addBlock(const vec3& centre, const vec3& size, const vec4& tint) {
    Entity e = world().create(Transform{centre, quat(1, 0, 0, 0), size}, "Block");
    world().add<MeshRenderer>(e, m_cube, Material{tint});
    world().add<RigidBody>(e, RigidBody::fixed());
    world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    return e;
}

Entity AudioScene::addEmitter(const char* name, const vec3& position, const AudioSource& source, const vec4& tint,
                              float size) {
    Entity e = world().create(Transform{position, quat(1, 0, 0, 0), vec3(size)}, name);
    world().add<MeshRenderer>(e, m_sphere, Material{tint, vec3(tint) * 1.5f, true});
    world().add<AudioSource>(e, source);
    return e;
}

void AudioScene::onEnter() {
    m_cube = app().renderer().createMesh(primitives::cube());
    m_sphere = app().renderer().createMesh(primitives::sphere(0.5f, 24, 12));
    environment.clearColor = color::hex(0x101521);
    environment.ambient = color::hex(0x2a3142);
    environment.sun = true;
    environment.sunDirection = glm::normalize(vec3(-0.3f, -0.9f, -0.35f));
    environment.sunIntensity = 0.9f;
    environment.fog = true;
    environment.fogColor = color::hex(0x101521);
    environment.fogStart = 18.0f;
    environment.fogEnd = 60.0f;

    const vec4 ground = color::hex(0x4a5040, 1.0f);
    const vec4 rock = color::hex(0x6b6660, 1.0f);
    const vec4 wall = color::hex(0x9a8f7c, 1.0f);
    addBlock({0.0f, -0.5f, 0.0f}, {60.0f, 1.0f, 60.0f}, ground);

    // The ears ride on the camera (AudioListener); without it the camera would be used anyway.
    m_ears = world().create("Ears");
    world().add<AudioListener>(m_ears);

    // Campfire: crackle, a flickering light and flames.
    AudioSource fire;
    fire.sound = "sounds/fire_loop.wav";
    fire.loop = true;
    fire.volume = 0.9f;
    fire.minDistance = 1.5f;
    fire.maxDistance = 30.0f;
    fire.occlusion = true;
    Entity campfire = addEmitter("Campfire", {-7.0f, 0.3f, 3.0f}, fire, color::hex(0xff8a3a, 1.0f), 0.6f);
    world().add<PointLightComponent>(campfire, PointLightComponent{color::hex(0xff9a4a), 3.0f, 9.0f, {0, 0.8f, 0}});
    world().add<ParticleEmitter>(campfire, ParticleEmitter::preset("fire"));

    // Wind chimes: a wide, gentle source.
    AudioSource chimes;
    chimes.sound = "sounds/chimes_loop.wav";
    chimes.loop = true;
    chimes.volume = 0.5f;
    chimes.minDistance = 2.0f;
    chimes.maxDistance = 35.0f;
    chimes.spread = 0.3f;
    addEmitter("Chimes", {9.0f, 2.6f, 6.0f}, chimes, color::hex(0xd8e6ff, 1.0f), 0.35f);

    // Generator behind a wall: muffled until you walk around the wall.
    AudioSource hum;
    hum.sound = "sounds/hum_loop.wav";
    hum.loop = true;
    hum.volume = 0.8f;
    hum.minDistance = 2.0f;
    hum.maxDistance = 30.0f;
    hum.rolloff = Rolloff::Linear;
    hum.occlusion = true;
    Entity generator = world().create(Transform{{10.0f, 0.6f, -12.0f}, quat(1, 0, 0, 0), {1.4f, 1.2f, 1.0f}}, "Generator");
    world().add<MeshRenderer>(generator, m_cube, Material{color::hex(0x5d7a52, 1.0f)});
    world().add<AudioSource>(generator, hum);
    addBlock({10.0f, 1.5f, -8.5f}, {9.0f, 3.0f, 0.5f}, wall);

    // Drone circling fast: doppler.
    AudioSource buzz;
    buzz.sound = "sounds/buzz_loop.wav";
    buzz.loop = true;
    buzz.volume = 0.55f;
    buzz.minDistance = 1.0f;
    buzz.maxDistance = 40.0f;
    buzz.dopplerFactor = 1.5f;
    m_drone = addEmitter("Drone", kDroneCentre + vec3(kDroneRadius, 0, 0), buzz, color::hex(0x7ac8ff, 1.0f), 0.45f);
    world().add<PointLightComponent>(m_drone, PointLightComponent{color::hex(0x7ac8ff), 1.5f, 5.0f});

    // Cave: three walls and a roof, open toward +Z, with a reverb zone and dripping water.
    const vec3 cave{-10.0f, 0.0f, -18.0f};
    addBlock(cave + vec3(0.0f, 2.5f, -6.25f), {11.0f, 5.0f, 0.5f}, rock);   // back
    addBlock(cave + vec3(-5.25f, 2.5f, 0.0f), {0.5f, 5.0f, 12.0f}, rock);   // left
    addBlock(cave + vec3(5.25f, 2.5f, 0.0f), {0.5f, 5.0f, 12.0f}, rock);    // right
    addBlock(cave + vec3(0.0f, 5.25f, 0.0f), {11.0f, 0.5f, 13.0f}, rock);   // roof
    Entity zone = world().create(Transform{cave + vec3(0.0f, 2.5f, 0.0f)}, "Cave Reverb");
    ReverbZone rz;
    rz.size = {10.0f, 5.0f, 12.0f};
    rz.blendDistance = 2.5f;
    rz.decay = 3.8f;
    rz.wet = 0.55f;
    rz.damping = 0.35f;
    world().add<ReverbZone>(zone, rz);
    AudioSource drips;
    drips.sound = "sounds/drips_loop.wav";
    drips.loop = true;
    drips.volume = 0.7f;
    drips.minDistance = 1.0f;
    drips.maxDistance = 25.0f;
    drips.occlusion = true;
    drips.pitchVariation = 0.05f;
    addEmitter("Drips", cave + vec3(1.5f, 3.5f, -3.0f), drips, color::hex(0x6fd0d8, 1.0f), 0.25f);
    world().add<PointLightComponent>(world().findByName("Drips"), PointLightComponent{color::hex(0x6fd0d8), 1.2f, 6.0f});

    Audio& audio = app().audio();
    for (const char* path : {"sounds/clap_1.wav", "sounds/clap_2.wav", "sounds/clap_3.wav"})
        if (SoundRef s = audio.loadCached(path)) m_claps.variants.push_back(std::move(s));
    audio.playAmbience(audio.loadCached("sounds/drone_loop.wav"), 0.12f, 2.0f);

    m_player = std::make_unique<CharacterController>(physics(), kStart);
    camera.position = kStart + vec3(0.0f, kEyeHeight, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
}

void AudioScene::onExit() {
    app().window().setRelativeMouse(false);
    app().audio().stopAmbience(0.5f);
    app().audio().setMasterVolume(1.0f);
    app().audio().setBusMuted(Bus::Sfx, false);
    app().audio().setBusMuted(Bus::Ambience, false);
}

void AudioScene::fixedUpdate(float dt) {
    Input& in = app().input();
    const vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
    const vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    vec3 wish = right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
    if (glm::dot(wish, wish) > 0.0f) wish = glm::normalize(wish) * (in.held(SDL_SCANCODE_LSHIFT) ? 6.5f : 4.0f);
    m_player->fixedUpdate(wish, in.pressedSinceLastStep(SDL_SCANCODE_SPACE), dt);

    m_droneAngle += dt * kDroneSpeed / kDroneRadius;
    Transform& t = world().get<Transform>(m_drone);
    t.position = kDroneCentre + vec3(std::cos(m_droneAngle) * kDroneRadius, 0.6f * std::sin(m_droneAngle * 2.0f),
                                     std::sin(m_droneAngle) * kDroneRadius);

    if (in.pressedSinceLastStep(SDL_SCANCODE_F)) {
        PlayParams p;
        p.volume = 0.9f;
        p.pitchVariation = 0.08f;
        p.volumeVariation = 0.1f;
        p.cooldown = 0.08f;
        p.minDistance = 1.0f;
        p.maxDistance = 30.0f;
        app().audio().play3D(m_claps, m_player->feet() + vec3(0.0f, 1.0f, 0.0f), p);
    }
}

void AudioScene::update(float dt) {
    (void)dt;
    Input& in = app().input();
    Audio& audio = app().audio();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) {
        app().setScene(makeShowcase());
        return;
    }
    if (in.pressed(SDL_SCANCODE_M)) audio.setBusMuted(Bus::Sfx, !audio.busMuted(Bus::Sfx));
    if (in.pressed(SDL_SCANCODE_B)) audio.setBusMuted(Bus::Ambience, !audio.busMuted(Bus::Ambience));
    if (in.pressed(SDL_SCANCODE_LEFTBRACKET)) m_master = math::clamp(m_master - 0.1f, 0.0f, 1.5f);
    if (in.pressed(SDL_SCANCODE_RIGHTBRACKET)) m_master = math::clamp(m_master + 0.1f, 0.0f, 1.5f);
    if (in.pressed(SDL_SCANCODE_F2)) m_showMarkers = !m_showMarkers;
    audio.setBusVolume(Bus::Master, m_master, 0.15f);

    if (!app().window().relativeMouse()) app().window().setRelativeMouse(true);
    const vec2 d = in.mouseDelta();
    m_yaw -= d.x * 0.0022f;
    m_pitch = math::clamp(m_pitch - d.y * 0.0022f, -1.45f, 1.45f);

    // The listener follows the head (updateAudio reads it right after this).
    Transform& ears = world().get<Transform>(m_ears);
    ears.position = m_player->feet() + vec3(0.0f, kEyeHeight, 0.0f);
    ears.rotation = math::fromYawPitch(m_yaw, m_pitch);
    camera.position = ears.position;
    camera.rotation = ears.rotation;
}

void AudioScene::render(Renderer& renderer, float alpha) {
    camera.position = m_player->interpolatedFeet(alpha) + vec3(0.0f, kEyeHeight, 0.0f);
    camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
    Scene::render(renderer, alpha);
    if (!m_showMarkers) return;
    // Each emitter: a ring at its max distance on the ground, coloured by occlusion.
    std::vector<DebugLine> lines;
    const Audio& audio = app().audio();
    for (auto [e, t, src] : world().view<Transform, AudioSource>().each()) {
        const VoiceInfo info = audio.voiceInfo(src.voice());
        const vec4 c = info.valid ? glm::mix(color::hex(0x7dff9a, 0.8f), color::hex(0xff6a5a, 0.8f), info.occlusion)
                                  : color::hex(0x808080, 0.5f);
        const vec3 centre{t.position.x, 0.05f, t.position.z};
        const float r = src.maxDistance;
        constexpr int kSegments = 48;
        for (int i = 0; i < kSegments; ++i) {
            const float a0 = math::kTau * static_cast<float>(i) / kSegments;
            const float a1 = math::kTau * static_cast<float>(i + 1) / kSegments;
            lines.push_back({centre + vec3(std::cos(a0) * r, 0, std::sin(a0) * r),
                             centre + vec3(std::cos(a1) * r, 0, std::sin(a1) * r), c * vec4(1, 1, 1, 0.35f)});
        }
        lines.push_back({centre, t.position, c});
    }
    renderer.drawLines(lines);
}

void AudioScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    const vec2 centre = size * 0.5f;
    ov.rect(centre - vec2(3.0f), vec2(6.0f), {0, 0, 0, 0.5f});
    ov.rect(centre - vec2(2.0f), vec2(4.0f), {1, 1, 1, 0.8f});

    const Audio& audio = app().audio();
    const AudioStats st = audio.stats();
    const float scale = 2.0f;
    const float lineH = ov.measureText("Ag", scale).y + 6.0f;
    // Buses and voices, bottom left (above the help line; the stats overlay owns the top left).
    const float panelH = lineH * 7.0f + 12.0f;
    const float helpH = ov.measureText("Ag", scale).y + 16.0f;
    vec2 pos{16.0f, size.y - helpH - panelH - 4.0f};
    ov.rect({8.0f, pos.y - 8.0f}, {600.0f, panelH}, {0, 0, 0, 0.5f});
    char buf[160];
    const vec4 head = color::hex(0x9fd3ff, 1.0f);
    std::snprintf(buf, sizeof(buf), "Voices %d  real %d  virtual %d   peak %.2f  limiter %.2f", st.voices, st.realVoices,
                  st.virtualVoices, static_cast<double>(st.peak), static_cast<double>(st.limiterGain));
    ov.text(pos, buf, head, scale);
    pos.y += lineH;
    std::snprintf(buf, sizeof(buf), "Reverb wet %.2f  decay %.1f s  damping %.2f", static_cast<double>(st.reverb.wet),
                  static_cast<double>(st.reverb.decay), static_cast<double>(st.reverb.damping));
    ov.text(pos, buf, head, scale);
    pos.y += lineH;
    for (int b = 0; b < kBusCount; ++b) {
        const Bus bus = static_cast<Bus>(b);
        const float v = audio.busVolume(bus);
        const bool muted = audio.busMuted(bus);
        std::snprintf(buf, sizeof(buf), "%-8s %4.2f%s", busName(bus), static_cast<double>(v), muted ? " muted" : "");
        ov.text(pos, buf, muted ? vec4(1, 0.5f, 0.4f, 1) : vec4(1, 1, 1, 0.9f), scale);
        const vec2 bar{pos.x + 260.0f, pos.y + 2.0f};
        ov.rect(bar, {200.0f, lineH - 10.0f}, {1, 1, 1, 0.15f});
        ov.rect(bar, {200.0f * math::saturate(muted ? 0.0f : v / 1.5f), lineH - 10.0f}, color::hex(0x7dff9a, 0.8f));
        pos.y += lineH;
    }

    // Emitters, top right.
    float y = 16.0f;
    for (auto [e, src] : world().view<AudioSource>().each()) {
        const VoiceInfo info = audio.voiceInfo(src.voice());
        const Name* name = world().tryGet<Name>(e);
        if (info.valid)
            std::snprintf(buf, sizeof(buf), "%-10s %5.1f m  gain %.2f  occ %.2f  doppler %.2f%s",
                          name ? name->value.c_str() : "?", static_cast<double>(info.distance),
                          static_cast<double>(info.gain), static_cast<double>(info.occlusion),
                          static_cast<double>(info.doppler), info.isVirtual ? "  virtual" : "");
        else
            std::snprintf(buf, sizeof(buf), "%-10s (silent)", name ? name->value.c_str() : "?");
        const vec2 ts = ov.measureText(buf, scale);
        ov.rect({size.x - ts.x - 24.0f, y - 6.0f}, {ts.x + 16.0f, lineH}, {0, 0, 0, 0.45f});
        ov.text({size.x - ts.x - 16.0f, y}, buf, info.isVirtual ? vec4(0.7f, 0.7f, 0.7f, 1) : vec4(1, 1, 1, 0.95f), scale);
        y += lineH;
    }

    const char* help = "WASD walk  Mouse look  F clap  M mute SFX  B mute ambience  [ ] master  F2 rings  1 showcase";
    const vec2 ts = ov.measureText(help, scale);
    ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, scale);
}

} // namespace sd::sandbox
