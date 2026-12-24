#include "MachineScene.h"
#include "Machine.h"
#include "YardScene.h" // yardLook, yardArt
#include <algorithm>
#include <cstdio>
#include <sstream>

namespace wl {

std::vector<RobotKind> MachineScene::kindsIn(const std::string& names) {
    std::vector<RobotKind> out;
    std::istringstream in(names);
    for (std::string name; std::getline(in, name, ',');) {
        bool known = false;
        for (int k = 0; k <= static_cast<int>(RobotKind::Conger) && !known; ++k) {
            const RobotKind kind = static_cast<RobotKind>(k);
            std::string its = robotName(kind);
            if (its.size() != name.size() || !std::equal(its.begin(), its.end(), name.begin(), [](char a, char b) { return std::tolower(a) == std::tolower(b); })) continue;
            out.push_back(kind);
            known = true;
        }
        if (!known) SD_WARN("there is no robot '{}'", name);
    }
    return out;
}

void MachineScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    r.settings().motionBlur = false;
    yardLook(*this);
    loadTuning(m_tuning);
    yardArt(r, m_art, false);
    const std::vector<RobotKind> kinds = kindsIn(m_o.kinds);
    for (const RobotKind k : kinds)
        if (Machine::is(k)) m_art.loadMachine(r, Machine::fileOf(k));
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, 1u);
    m_sim->setGuests(kinds);
    m_show.build(world(), m_art);
    m_player.build(world(), m_art);
    m_effects.build(world(), m_art);
    m_effects.marks().build(world(), r);
    m_rocketView.build(world(), m_art);
    m_signs.build(r);
    m_sim->start(Area::Arena);
    m_sim->motor().teleport({26, 0, -10});
    m_sim->setLook(-0.5f * math::kPi, 0.0f);
    std::istringstream in(m_o.shoot);
    for (std::string one; std::getline(in, one, ';');) {
        std::istringstream s(one);
        std::string at, part, damage;
        if (std::getline(s, at, ':') && std::getline(s, part, ':') && std::getline(s, damage)) m_shots.push_back({std::stof(at), part, std::stof(damage)});
    }
}

const Robot* MachineScene::first() const {
    for (const auto& r : m_sim->robots())
        if (r->machine()) return r.get();
    return nullptr;
}

void MachineScene::fixedUpdate(float dt) {
    if (m_done) return;
    m_time += dt;
    const float before = m_sim->health();
    m_input = {};
    if (m_o.strafe) m_input.move = {std::sin(m_time * 1.1f) > 0.0f ? 1.0f : -1.0f, 0.0f}, m_input.sprint = false;
    m_input.aim = m_o.cam == "you";
    if (m_o.calm) m_sim->motor().teleport({-50, 0, 9});
    const Robot* r = first();
    if (r) {
        const vec3 d = r->position() + vec3(0, r->machine()->flies(r->kind()) ? 0.0f : 0.8f, 0) - (m_sim->motor().feet() + vec3(0, 1.5f, 0));
        m_sim->setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
        for (const Shot& s : m_shots)
            if (m_time >= s.at && m_time - dt < s.at) {
                const std::string name = s.part == "core" ? "body" : s.part;
                const int part = r->body().find(name);
                const vec3 at = r->position() + vec3(0, 0.5f, 0), way = glm::normalize(at - m_sim->motor().feet());
                if (part >= 0) const_cast<Robot*>(r)->hit(m_sim->context(), kNullEntity, part, s.damage, 1.0f, at, way);
                else SD_WARN("--shoot: it has no '{}'", name);
            }
    }
    m_sim->step(m_input, dt);
    if (const float lost = before - m_sim->health(); lost > 0.0f) m_hurt += lost;
    m_sim->setHealth(m_tuning.health.health); // whatever hits you
    m_shown.insert(m_shown.end(), m_sim->fx.begin(), m_sim->fx.end());
    m_sim->fx.clear();
    m_sim->marks.clear();
    if (r && std::floor(m_time) != std::floor(m_time - dt)) {
        const vec3 p = r->position();
        SD_INFO("fight {:5.1f} s  {} {} {}  at {:.1f} {:.1f} {:.1f}  core {:.0f}  bursts {}  hurt you {:.0f}{}{}", m_time, robotName(r->kind()), moodName(r->mood()), r->machine()->doing(), p.x, p.y, p.z, r->body().core, r->bursts(), m_hurt,
                r->threatens() ? "  WARNS" : "", r->dead() ? "  DEAD" : "");
    }
    if (m_time >= m_o.from + m_o.seconds) {
        m_done = true;
        SD_INFO("fight: {} pictures", m_pictures);
        app().quit();
    }
}

void MachineScene::view(float alpha) {
    const Robot* r = first();
    const CameraPose c = m_sim->camera(alpha);
    if (m_o.cam == "you" || !r) {
        camera.position = c.eye;
        camera.rotation = c.rotation();
        camera.fovY = math::radians(c.fov);
        return;
    }
    const bool flies = Machine::flies(r->kind());
    const vec3 at = r->position() + vec3(0, flies ? 0.0f : 0.75f, 0), you = m_sim->motor().feet();
    vec3 to = you - at;
    to.y = 0.0f;
    to = glm::normalize(to + vec3(0, 0, 1.0e-4f));
    const vec3 across = glm::cross(to, math::kUp);
    const float near = m_o.near > 0.0f ? m_o.near : flies ? 6.0f : 4.5f;
    vec3 eye = at + (m_o.cam == "side" ? across : m_o.cam == "top" ? glm::normalize(to * 0.5f + vec3(0, 1.4f, 0)) : glm::normalize(to * 0.75f + across * 0.65f + vec3(0, 0.10f, 0))) * near + vec3(0, m_o.cam == "top" ? 0.0f : flies ? -0.6f : 0.35f, 0);
    if (!m_seen) m_at = at, m_eye = eye, m_seen = true;
    constexpr float dt = 1.0f / 60.0f;
    m_at = math::damp(m_at, at, 9.0f, dt); // steady enough to see it move, never so slow that it gets out of the picture
    m_eye = math::damp(m_eye, eye, 3.0f, dt);
    const float far = glm::length(m_eye - at);
    if (far > 1.7f * near) m_eye = at + (m_eye - at) * (1.7f * near / far);
    camera.position = m_eye;
    camera.lookAt(m_at);
    camera.fovY = math::radians(46.0f);
}

void MachineScene::render(Renderer& renderer, float alpha) {
    constexpr float dt = 1.0f / 60.0f;
    view(alpha);
    PlayerPose p = playerPose(*m_sim, alpha);
    m_player.pose(p, dt);
    const vec3 muzzle = m_player.muzzle();
    m_effects.update(dt);
    m_effects.follow(*m_sim, -1.0e9f, dt);
    for (const FxEvent& e : m_shown) m_effects.play(e, muzzle);
    m_shown.clear();
    m_rocketView.draw(m_sim->rockets(), alpha);
    m_signs.update(*m_sim, world(), camera, alpha, dt);
    if (m_done || m_time < m_o.from || m_frames++ % std::max(m_o.every, 1)) return; // left out
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha);
    m_signs.draw(renderer, world(), alpha);
    m_effects.marks().draw(renderer, alpha);
    char name[32];
    std::snprintf(name, sizeof(name), "/%05d.png", m_pictures++);
    renderer.requestCapture(m_o.folder + name);
}

} // namespace wl
