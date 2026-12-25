#include "LockerScene.h"
#include "YardScene.h" // gridTexture
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

// Where a camera's place is measured from. x right, y up, z back, all in metres.
enum class On {
    Line, // the Locker, looking at you
    Body, // the Locker, looking where its turret points
    You,  // your feet, looking at the Locker
    World
};
struct Picture {
    vec3 you; // where you stand
    On on;
    vec3 from, to; // the camera, and what it looks at
    float fov;
};
// The open west end, z -90 to -42, has no cover: all nine marks lie free. The Locker starts at (-53.5, 0, -66).
const vec3 kOpenEnd{-52.5f, 0.0f, -45.0f}, kNearer{-52.5f, 0.0f, -49.5f};
const Picture kPictures[] = {
    {kNearer, On::Line, {2.4f, 3.7f, 4.4f}, {-0.5f, 0.0f, -7.5f}, 40.0f},              // 1 the warning, over its raised pod
    {kNearer, On::You, {4.6f, 3.0f, 3.6f}, {-1.4f, 0.3f, -4.5f}, 60.0f},               // 2 the sweep, from beside you
    {kOpenEnd, On::Body, {-2.6f, 1.7f, 5.2f}, {0.25f, 0.65f, 0.6f}, 42.0f},            // 3 it reloads, you behind it
    {kOpenEnd, On::Body, {-2.3f, 1.5f, -3.1f}, {0.0f, 0.25f, 0.0f}, 36.0f},            // 4 the wreck
    {kNearer, On::You, {1.1f, 2.3f, 4.2f}, {-0.2f, 0.4f, -5.0f}, 58.0f},               // 5 the warning from your end
    {kOpenEnd, On::Body, {-3.9f, 2.4f, -4.4f}, {-0.6f, 0.2f, -0.3f}, 46.0f},          // 6 a pod shot off
    {kOpenEnd, On::Body, {-2.9f, 2.1f, 3.9f}, {0.0f, 0.2f, 0.0f}, 48.0f},              // 7 the wreck after a kill through the core
    {{-36.0f, 0.0f, -66.0f}, On::World, {-34.0f, 60.0f, -62.0f}, {-34.0f, 0.0f, -65.5f}, 50.0f}, // 8 the ground from above
    {{-39.2f, 0.0f, -68.0f}, On::You, {4.2f, 1.9f, 0.6f}, {0.0f, 0.7f, -1.2f}, 50.0f}, // 9 rockets stopped by cover of 1.2 m
};
constexpr int kWake = 20; // a stray shot, once it stands

const Picture& picture(int n) { return kPictures[static_cast<size_t>(std::clamp(n, 1, static_cast<int>(std::size(kPictures))) - 1)]; }

vec3 flatWay(const vec3& d) {
    const vec3 f(d.x, 0.0f, d.z);
    return glm::length(f) > 1e-3f ? glm::normalize(f) : math::kForward;
}
vec3 placed(const vec3& at, const vec3& ahead, const vec3& p) { return at + glm::cross(ahead, math::kUp) * p.x + math::kUp * p.y - ahead * p.z; }

} // namespace

// The yard's own light: YardScene::look().
void LockerScene::look() {
    camera.nearPlane = 0.05f;
    camera.farPlane = 400.0f;
    Environment& e = environment;
    e.sky = e.sun = e.sunShadows = true;
    e.sunDirection = glm::normalize(vec3(-0.45f, -0.72f, -0.38f));
    e.sunColor = vec3(1.0f, 0.93f, 0.82f);
    e.sunIntensity = 2.6f;
    e.ambient = vec3(0.52f, 0.58f, 0.66f);
    e.skyHaze = 2.2f;
    e.fog = true;
    e.fogColor = vec3(0.62f, 0.66f, 0.70f);
    e.fogStart = 40.0f;
    e.fogEnd = 420.0f;
    e.fogNoise = 0.0f;
    e.sunVolumetric = 0.2f;
    e.shadowDistance = 70.0f;
    e.probeFollowsCamera = false;
    e.probePosition = vec3(-50.0f, 6.0f, -56.0f); // over the ground it is about
    PostProcess& p = e.post;
    p.tonemapper = Tonemapper::AgX;
    p.exposure = 1.05f;
    p.bloomIntensity = 0.08f;
    p.vignette = p.filmGrain = p.chromaticAberration = 0.0f;
}

void LockerScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    r.settings().motionBlur = false;
    look();
    loadTuning(m_tuning);
    m_art.make = [&r](const MeshData& d) { return r.createMesh(d); };
    m_art.grid = gridTexture(r);
    m_art.cube = r.createMesh(primitives::cube());
    m_art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
    m_art.cylinder = r.createMesh(Art::tube(0.5f, 20));
    m_art.wheel = r.createMesh(Art::tyre(20));
    m_art.cone = r.createMesh(Art::tube(0.0f, 20));
    m_art.loadModels(r, m_pass02);
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, 1u);
    m_player.build(world(), m_art);
    m_effects.build(world(), m_art);
    m_effects.marks().build(world(), app().renderer());
    m_rocketView.build(world(), m_art);
    m_signs.build(r);

    m_sim->start(Area::Locker);
    m_sim->motor().teleport(picture(m_picture).you);
    m_input.aim = true;
    facesIt();
    // Whatever leads up to the picture runs now, the way the Application would step it.
    constexpr float kStep = 1.0f / 60.0f;
    while (!begins()) {
        if (m_steps >= 60 * 60) {
            SD_WARN("--locker {}: it did not come to it within a minute", m_picture);
            break;
        }
        world().snapshotTransforms();
        step(kStep);
        navigation().step(kStep);
        physics().step(kStep);
        world().flushDestroyed();
    }
    m_fx.clear();
    m_bursts = m_near = 0;
    m_shows = true;
    stage();
    view();
}

void LockerScene::onExit() { app().setTimeScale(1.0f); }

Robot* LockerScene::robot() const {
    for (const auto& r : m_sim->robots())
        if (r->kind() == RobotKind::Locker) return r.get();
    return nullptr;
}

void LockerScene::facesIt() {
    const Robot* r = robot();
    if (!r) return;
    const vec3 d = r->position() + vec3(0, 0.6f, 0) - (m_sim->motor().feet() + vec3(0, 1.45f, 0));
    m_sim->setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
}

void LockerScene::shoot(const char* part, float damage, const vec3& from) {
    Robot* r = robot();
    if (!r) return;
    const int index = r->body().find(part);
    if (index < 0) {
        SD_WARN("--locker: it has no '{}'", part);
        return;
    }
    const vec3 middle = r->position() + vec3(0, 0.6f, 0), at = placed(r->position(), r->facing(), from);
    r->hit(m_sim->context(), kNullEntity, index, damage, 1.0f, at, glm::normalize(middle - at));
}

bool LockerScene::begins() const {
    const Robot* r = robot();
    const Locker* l = r ? r->locker() : nullptr;
    if (!l) return true;
    const bool warns = l->stage() == Locker::Stage::Warn;
    switch (m_picture) {
    case 2:
    case 9: return warns && l->stageTime() > m_tuning.locker.warning - 0.2f;
    case 3: return l->stage() == Locker::Stage::Reload;
    case 4:
    case 7: return m_steps >= 30;
    case 6: return warns && l->stageTime() > 0.5f;
    default: return warns;
    }
}

void LockerScene::stage() {
    const Robot* r = robot();
    if (!r) return;
    switch (m_picture) {
    case 3: m_sim->motor().teleport(placed(r->position(), flatWay(r->facing()), {1.3f, 0.0f, 3.2f})); break; // you came round
    case 4: shoot(r->body().parts.front().name.c_str(), 1000.0f, {-0.5f, 0.6f, -0.5f}); break;
    case 6: shoot("part_pod_L", m_tuning.locker.pod + 5.0f, {-0.9f, 0.7f, -1.4f}); break;
    case 7: shoot("weak_core", 1000.0f, {0.0f, 0.6f, 0.5f}); break;
    case 9: m_input.crouchPressed = true; break; // its marks are out: down
    default: break;
    }
}

bool LockerScene::moment() const {
    const Robot* r = robot();
    const Locker* l = r ? r->locker() : nullptr;
    if (!l) return m_shown > 60;
    switch (m_picture) {
    case 2: return m_bursts >= 2 && m_sinceBurst >= 2;
    case 3: return l->stageTime() > 1.2f && l->lift(0) < 0.02f && l->lift(1) < 0.02f;
    case 4:
    case 7: return r->finished();
    case 6: return m_shown >= 90;
    case 9: return m_near >= 1 && m_bursts >= 2 && m_sinceBurst >= 2;
    default: return l->lift(l->pod()) > 0.98f && l->stageTime() > 0.7f * m_tuning.locker.warning;
    }
}

// Time stands still, for the particles too, and the picture settles.
void LockerScene::hold() {
    m_held = true;
    app().setTimeScale(0.0f);
    SD_INFO("--locker {}: held after {} frames ({} steps in all)", m_picture, m_shown, m_steps);
}

void LockerScene::step(float dt) {
    ++m_steps;
    m_sim->setHealth(m_tuning.health.health); // whatever hits you
    Robot* r = robot();
    if (m_steps == kWake && r && m_picture != 4 && m_picture != 7) shoot(r->body().parts.front().name.c_str(), 0.0f, {0.0f, 0.6f, -0.5f});
    facesIt();
    m_sim->step(m_input, dt);
    m_input.crouchPressed = false;
    ++m_sinceBurst;
    for (const FxEvent& e : m_sim->fx) {
        if (e.type != Fx::RocketBurst) continue;
        const vec3 d = e.position - m_sim->motor().feet();
        ++m_bursts;
        m_sinceBurst = 0;
        if (glm::length(vec2(d.x, d.z)) < 2.4f) ++m_near;
    }
    m_fx.insert(m_fx.end(), m_sim->fx.begin(), m_sim->fx.end());
    m_sim->fx.clear();
    m_sim->marks.clear();
}

void LockerScene::fixedUpdate(float dt) {
    if (m_held) return;
    ++m_shown;
    step(dt);
    const bool late = m_shown >= 15 * 60;
    if (late) SD_WARN("--locker {}: its moment did not come", m_picture);
    if (late || (m_until > 0 ? m_shown >= m_until : moment())) hold();
}

void LockerScene::view() {
    const Picture& p = picture(m_picture);
    const Robot* r = robot();
    const vec3 you = m_sim->motor().feet(), it = r ? r->position() : vec3(0.0f);
    vec3 at(0.0f), ahead = math::kForward;
    if (p.on == On::Line) at = it, ahead = flatWay(you - it);
    if (p.on == On::Body) at = it, ahead = r ? flatWay(r->facing()) : ahead;
    if (p.on == On::You) at = you, ahead = flatWay(it - you);
    camera.fovY = math::radians(p.fov);
    camera.position = placed(at, ahead, p.from);
    camera.lookAt(placed(at, ahead, p.to));
}

void LockerScene::render(Renderer& renderer, float alpha) {
    const float dt = m_held ? 0.0f : math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
    if (!m_held) view();
    m_player.pose(playerPose(*m_sim, alpha), dt);
    const vec3 muzzle = m_player.muzzle();
    m_effects.update(dt);
    for (const FxEvent& e : m_fx) m_effects.play(e, muzzle);
    m_fx.clear();
    m_effects.drawBullets(m_sim->bullets(), alpha, m_player.muzzle());
    m_effects.drawThreats(m_sim->railLines(), m_sim->shells());
    m_rocketView.draw(m_sim->rockets(), alpha);
    Scene::render(renderer, alpha);
    m_signs.update(*m_sim, world(), camera, alpha, dt);
    drawRobotModels(world(), renderer, alpha);
    m_signs.draw(renderer, world(), alpha);
    m_effects.marks().draw(renderer, alpha);
}

} // namespace wl
