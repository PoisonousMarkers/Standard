#include "GantryScene.h"
#include "YardScene.h" // gridTexture
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
struct Picture {
    vec3 you;      // where you stand, from it: x right, z back
    vec3 from, to; // the camera and what it looks at, from it; for `yours` from you, looking at it
    bool yours = false;
    float fov = 50.0f;
};
const Picture kPictures[] = {
    {{70, 0, 40}, {17.0f, 4.0f, -21.0f}, {0.0f, 6.6f, 0.0f}, false, 50.0f},     // 1 on its round
    {{3.5f, 0, -8.0f}, {9.0f, 3.2f, -17.0f}, {0.5f, 4.6f, 0.0f}, false, 58.0f}, // 2 the ring
    {{5.0f, 0, -3.5f}, {12.0f, 3.0f, -13.5f}, {0.5f, 4.2f, 0.0f}, false, 58.0f}, // 3 the beam
    {{4.0f, 0, -7.0f}, {17.0f, 26.0f, -22.0f}, {0.0f, 2.5f, 0.0f}, false, 56.0f}, // 4 eighteen in the air
    {{2.0f, 0, 12.0f}, {5.0f, 2.3f, 17.5f}, {-0.3f, 4.4f, 0.0f}, false, 56.0f}, // 5 on its knees
    {{9.0f, 0, -14.0f}, {14.0f, 4.5f, -16.0f}, {0.0f, 2.6f, 0.0f}, false, 54.0f}, // 6 the wreck
    {{7.0f, 0, 14.0f}, {7.5f, 7.0f, -12.0f}, {0.0f, 4.6f, 0.0f}, false, 50.0f},   // 7 the wreck after a kill through the core
    {{6.0f, 0, -30.0f}, {-1.4f, 2.4f, 5.2f}, {0.0f, 1.8f, -6.0f}, true, 60.0f},  // 8 its far missiles
    {{0.8f, 0, 0.6f}, {1.6f, 1.5f, 5.5f}, {0.0f, 4.2f, -4.0f}, false, 74.0f},    // 9 under it
    {{1.0f, 0, -4.0f}, {0.9f, 1.9f, 3.2f}, {0.0f, 1.0f, -9.0f}, true, 70.0f},    // 10 from in the circle, looking under it
};
const Picture& picture(int n) { return kPictures[static_cast<size_t>(std::clamp(n, 1, static_cast<int>(std::size(kPictures))) - 1)]; }
vec3 placed(const vec3& at, const vec3& ahead, const vec3& p) { return at + glm::cross(ahead, math::kUp) * p.x + math::kUp * p.y - ahead * p.z; }
} // namespace

// The yard's own light, with shadows as far as 14 m high throws them.
void GantryScene::look() {
    camera.nearPlane = 0.05f;
    camera.farPlane = 600.0f;
    Environment& e = environment;
    e.sky = e.sun = e.sunShadows = true;
    e.sunDirection = glm::normalize(vec3(-0.45f, -0.72f, -0.38f));
    e.sunColor = vec3(1.0f, 0.93f, 0.82f);
    e.sunIntensity = 2.6f;
    e.ambient = vec3(0.52f, 0.58f, 0.66f);
    e.skyHaze = 2.2f;
    e.fog = true;
    e.fogColor = vec3(0.62f, 0.66f, 0.70f);
    e.fogStart = 60.0f;
    e.fogEnd = 420.0f;
    e.fogNoise = 0.0f;
    e.sunVolumetric = 0.2f;
    e.shadowDistance = 80.0f;
    e.probeFollowsCamera = false;
    e.probePosition = vec3(0.0f, RaidGround::height(-370.0f) + 24.0f, -370.0f);
    PostProcess& p = e.post;
    p.tonemapper = Tonemapper::AgX;
    p.exposure = 1.05f;
    p.bloomIntensity = 0.08f;
    p.vignette = p.filmGrain = p.chromaticAberration = 0.0f;
}

void GantryScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    r.settings().motionBlur = false;
    look();
    loadTuning(m_tuning);
    if (m_picture == 9) m_tuning.gantry.sees = m_tuning.gantry.senses = 0.0f; // or it would stop for you
    m_art.make = [&r](const MeshData& d) { return r.createMesh(d); };
    m_art.grid = gridTexture(r);
    m_art.cube = r.createMesh(primitives::cube());
    m_art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
    m_art.cylinder = r.createMesh(Art::tube(0.5f, 20));
    m_art.wheel = r.createMesh(Art::tyre(20));
    m_art.cone = r.createMesh(Art::tube(0.0f, 20));
    m_art.loadModels(r, false);
    wl::Field field = m_ground.field();
    std::erase_if(field.posts, [](const Post& p) { return p.kind != RobotKind::Gantry; });
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, field, 1u);
    m_player.build(world(), m_art);
    m_effects.build(world(), m_art);
    m_effects.marks().build(world(), r);
    m_rocketView.build(world(), m_art);
    m_gantryView.build(world(), m_art);
    m_signs.build(r);

    m_tide.set(m_tide.chart().at(6.0f));
    m_sim->setTide(m_tide, true);
    m_sim->start(Area::Raid);
    m_input.aim = true;
    // Whatever leads up to the picture runs now, the way the Application would step it.
    constexpr float kStep = 1.0f / 60.0f;
    while (!begins()) {
        if (m_steps >= 60 * 90) {
            SD_WARN("--gantry {}: it did not come to it within a minute and a half", m_picture);
            break;
        }
        world().snapshotTransforms();
        step(kStep);
        navigation().step(kStep);
        physics().step(kStep);
        world().flushDestroyed();
    }
    m_fx.clear();
    m_shows = true;
    stage();
    view();
}

void GantryScene::onExit() { app().setTimeScale(1.0f); }

Robot* GantryScene::robot() const {
    for (const auto& r : m_sim->robots())
        if (r->gantry()) return r.get();
    return nullptr;
}

vec3 GantryScene::beside(const vec3& p) const {
    const Robot* r = robot();
    if (!r) return p;
    const vec3 at = placed(r->position(), yawForward(r->yaw()), {p.x, 0.0f, p.z});
    return {at.x, RaidGround::height(at.x, at.z) + p.y, at.z};
}

void GantryScene::shoot(const char* part, float damage) {
    Robot* r = robot();
    if (!r) return;
    const vec3 at = r->position() + vec3(0, 5.0f, 0) + yawRight(r->yaw()) * 4.0f;
    r->hit(m_sim->context(), kNullEntity, r->body().find(part), damage, 1.0f, at, yawRight(r->yaw()) * -1.0f);
}

bool GantryScene::begins() const {
    const Robot* r = robot();
    if (!r) return true;
    const Gantry& g = *r->gantry();
    using Stage = Gantry::Stage;
    switch (m_picture) {
    case 1:
    case 9: return m_steps > 60 * 22 && glm::length(g.speed()) > 1.9f && !g.stands(1);
    case 2:
    case 4:
    case 10: return g.stage() == Stage::Ring;
    case 3: return g.stage() == Stage::Beam;
    case 8: return m_sim->rockets().all().size() == 4;
    default: return m_steps > 60 * 8;
    }
}

void GantryScene::stage() {
    switch (m_picture) {
    case 5: shoot("part_leg_FR", 901.0f); break;
    case 6: shoot("body", 2000.0f); break;
    case 7: shoot("weak_core", 2000.0f); break;
    default: break;
    }
}

bool GantryScene::moment() const {
    const Robot* r = robot();
    if (!r) return m_shown > 60;
    const Gantry& g = *r->gantry();
    switch (m_picture) {
    case 1:
    case 9: return m_shown >= 20;
    case 2: return g.stageTime() > 0.62f * m_tuning.gantry.ringWarning;
    case 3: return g.stageTime() > 1.0f;
    case 4: return g.stageTime() > 1.1f;
    case 10: return g.stageTime() > 0.55f;
    case 5: return g.stageTime() > 2.0f;
    case 8: return m_shown > 60;
    default: return r->finishedFor() > 1.0f;
    }
}

// Time stands still, for the particles too, and the picture settles.
void GantryScene::hold() {
    m_held = true;
    app().setTimeScale(0.0f);
    SD_INFO("--gantry {}: held after {} frames ({} steps in all)", m_picture, m_shown, m_steps);
}

void GantryScene::step(float dt) {
    ++m_steps;
    m_sim->setHealth(m_tuning.health.health); // whatever hits you
    const Robot* r = robot();
    // You stand where the picture wants you until it begins.
    if (r && !m_shows && (m_steps < 30 || r->gantry()->stage() == Gantry::Stage::Walks) && m_picture != 8) m_sim->motor().teleport(beside(picture(m_picture).you));
    if (m_picture == 8 && m_steps == 1) m_sim->motor().teleport(beside(picture(m_picture).you));
    if (r && m_steps == 20 && m_picture != 1 && m_picture != 9 && m_picture < 11 && (m_picture < 5 || m_picture == 8 || m_picture == 10)) shoot("body", 0.0f); // a stray shot wakes it
    if (r) {
        const vec3 d = r->position() + vec3(0, 6.0f, 0) - (m_sim->motor().feet() + vec3(0, 1.45f, 0));
        m_sim->setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
    }
    m_tide.step(dt);
    m_sim->setTide(m_tide);
    m_sim->step(m_input, dt);
    m_fx.insert(m_fx.end(), m_sim->fx.begin(), m_sim->fx.end());
    m_sim->fx.clear();
    m_sim->marks.clear();
}

void GantryScene::fixedUpdate(float dt) {
    if (m_held) return;
    ++m_shown;
    step(dt);
    const bool late = m_shown >= 15 * 60;
    if (late) SD_WARN("--gantry {}: its moment did not come", m_picture);
    if (late || (m_until > 0 ? m_shown >= m_until : moment())) hold();
}

void GantryScene::view() {
    const Picture& p = picture(m_picture);
    camera.fovY = math::radians(p.fov);
    const Robot* r = robot();
    if (p.yours && r) {
        const vec3 you = m_sim->motor().feet(), d = r->position() - you, ahead = glm::normalize(vec3(d.x, 0.0f, d.z) + vec3(0, 0, 1.0e-4f));
        camera.position = placed(you, ahead, p.from);
        camera.lookAt(placed(you, ahead, p.to));
        return;
    }
    camera.position = beside(p.from);
    camera.lookAt(beside(p.to));
}

void GantryScene::render(Renderer& renderer, float alpha) {
    const float dt = m_held ? 0.0f : math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
    if (!m_held) view();
    m_player.pose(playerPose(*m_sim, alpha), dt);
    const vec3 muzzle = m_player.muzzle();
    m_effects.update(dt);
    m_effects.follow(*m_sim, m_tide.water(), dt);
    for (const FxEvent& e : m_fx) m_effects.play(e, muzzle);
    m_fx.clear();
    m_rocketView.draw(m_sim->rockets(), alpha);
    m_gantryView.draw(*m_sim, dt);
    Scene::render(renderer, alpha);
    m_signs.update(*m_sim, world(), camera, alpha, dt);
    drawRobotModels(world(), renderer, alpha);
    m_signs.draw(renderer, world(), alpha);
    m_effects.marks().draw(renderer, alpha);
}

} // namespace wl
