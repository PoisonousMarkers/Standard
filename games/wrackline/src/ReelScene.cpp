#include "ReelScene.h"
#include "YardScene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace wl {

namespace {

constexpr int kSettle = 60; // steps standing still before the first picture and after the cut

enum Press { kNothing = 0, kSlide = 1, kRoll = 2, kJump = 4, kShoulder = 8, kSprint = 16, kAim = 32 }; // the first four at the start of the part, the others all through it

struct Part {
    const char* name;
    float seconds;
    vec2 move{0.0f};
    int keys = kNothing;
    float turn = 0.0f;  // degrees the view goes round, clockwise
    bool ramp = false;  // a cut: from here on at the foot of the ramp
};

const Part kParts[] = {
    {"Stand", 0.5f},
    {"Look right", 0.6f, {}, kNothing, 40.0f},
    {"Look left", 0.9f, {}, kNothing, -80.0f},
    {"Look ahead", 0.6f, {}, kNothing, 40.0f},
    {"Stand", 0.3f},
    {"Turn round 120", 0.6f, {}, kNothing, 120.0f},
    {"Stand", 0.4f},
    {"Turn back 120", 0.6f, {}, kNothing, -120.0f},
    {"Stand", 0.4f},
    {"Jog", 1.2f, {0, 1}},
    {"Stop", 0.6f},
    {"Jog", 0.8f, {0, 1}},
    {"Reverse", 0.8f, {0, -1}},
    {"Zigzag, right", 0.4f, {1, 1}},
    {"Zigzag, left", 0.4f, {-1, 1}},
    {"Zigzag, right", 0.4f, {1, 1}},
    {"Zigzag, left", 0.4f, {-1, 1}},
    {"Sprint", 1.3f, {0, 1}, kSprint},
    {"Slide", 1.0f, {0, 1}, kSlide | kSprint},
    {"Sprint", 0.7f, {0, 1}, kSprint},
    {"Roll", 0.8f, {0, 1}, kRoll | kSprint},
    {"Jump and land", 1.3f, {0, 1}, kJump},
    {"Other shoulder", 0.5f, {0, 1}, kShoulder},
    {"Shoulder back", 0.5f, {0, 1}, kShoulder},
    {"Aim, walking", 1.1f, {0, 1}, kAim},
    {"Stop, aiming", 0.4f, {}, kAim},
    {"Stop", 0.5f},
    {"Foot of the ramp", 0.3f, {}, kNothing, 0.0f, true},
    {"Up the ramp", 2.0f, {0, 1}},
    {"Stop on the ramp", 1.0f},
};

int steps(const Part& p) { return static_cast<int>(std::lround(p.seconds * 60.0f)); }

} // namespace

void ReelScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    yardLook(*this);
    loadTuning(m_tuning); // as shipped: nobody's own settings
    m_tuning.motion.fluid = !m_old;
    yardArt(r, m_art, false);
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, 1u);
    m_show.build(world(), m_art);
    m_player.build(world(), m_art);
    m_effects.build(world(), m_art);
    begin(0);
}

void ReelScene::begin(size_t part) {
    if (part >= std::size(kParts)) {
        m_done = true;
        SD_INFO("reel: {} pictures, {:.2f} s", m_pictures, static_cast<double>(m_pictures) / 60.0);
        app().quit();
        return;
    }
    m_part = part;
    m_step = 0;
    const Part& p = kParts[part];
    SD_INFO("reel: {:6.2f} s  {}", static_cast<double>(m_pictures) / 60.0, p.name);
    if (part > 0 && !p.ramp) return;
    m_sim->start(Area::Course);
    // All of it lies in the course's area, where no robot is awake.
    const vec3 at = p.ramp ? vec3(17.6f, 0, 29) : vec3(-50, 0, 9);
    m_sim->motor().teleport(at);
    m_sim->setLook(p.ramp ? 0.5f * math::kPi : -0.5f * math::kPi, 0.0f);
    m_watched = {at.y, at.z};
    m_effects.clear();
    m_settle = kSettle;
}

void ReelScene::fixedUpdate(float dt) {
    if (m_done) return;
    m_input = {};
    if (m_settle > 0) --m_settle;
    else {
        if (m_step >= steps(kParts[m_part])) begin(m_part + 1);
        if (m_done) return;
    }
    if (m_settle == 0) {
        const Part& p = kParts[m_part];
        const bool first = m_step == 0;
        m_input.move = glm::length(p.move) > 1.0f ? glm::normalize(p.move) : p.move;
        m_input.sprint = p.keys & kSprint;
        m_input.aim = p.keys & kAim;
        m_input.jumpHeld = p.keys & kJump;
        m_input.jumpPressed = first && p.keys & kJump;
        m_input.rollPressed = first && p.keys & kRoll;
        m_input.crouchPressed = first && p.keys & kSlide;
        if (first && p.keys & kShoulder) m_sim->swapShoulder();
        // A hand on a mouse: sets off and comes to rest softly.
        const float n = static_cast<float>(steps(p)), u = (static_cast<float>(m_step) + 0.5f) / n;
        m_sim->look({p.turn / n * (1.0f - std::cos(2.0f * math::kPi * u)), 0.0f}, false, dt);
        ++m_step;
    }
    m_sim->step(m_input, dt);
    m_shown.insert(m_shown.end(), m_sim->fx.begin(), m_sim->fx.end());
    m_sim->fx.clear();
    m_sim->marks.clear();
}

void ReelScene::watch(const vec3& feet, float dt) {
    // Level with the way the body goes; slow to follow it up and sideways, so a jump and a sway show.
    // Never so slow that the head or the feet leave the picture.
    m_watched = math::damp(m_watched, vec2(feet.y, feet.z), 4.0f, dt);
    m_watched.x = math::clamp(m_watched.x, feet.y - 0.3f, feet.y + 0.3f);
    camera.position = {feet.x, m_watched.x + 0.65f, m_watched.y + 4.0f};
    camera.lookAt({feet.x, m_watched.x + 0.92f, m_watched.y});
    camera.fovY = math::radians(36.0f);
}

void ReelScene::render(Renderer& renderer, float alpha) {
    constexpr float dt = 1.0f / 60.0f;
    const CameraPose c = m_sim->camera(alpha);
    PlayerPose p = playerPose(*m_sim, alpha);
    if (!m_side) {
        camera.position = c.eye;
        camera.rotation = c.rotation();
        camera.fovY = math::radians(c.fov);
        p.cameraDistance = glm::length(c.eye - c.pivot);
        p.fadeDistance = m_tuning.camera.fadeDistance;
    } else watch(p.feet, dt);
    m_player.pose(p, dt);
    m_effects.update(dt);
    for (const FxEvent& e : m_shown) m_effects.play(e, m_player.muzzle());
    m_shown.clear();
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha);
    if (m_done || m_settle > 0) return;
    char name[32];
    std::snprintf(name, sizeof(name), "/%05d.png", m_pictures++);
    renderer.requestCapture(m_folder + name);
}

void ReelScene::renderOverlay(Renderer& renderer) {
    char line[64];
    std::snprintf(line, sizeof(line), "%5.2f s  %s", static_cast<double>(m_pictures) / 60.0, kParts[m_part].name);
    Overlay2D& o = renderer.overlay();
    const float scale = std::max(std::round(static_cast<float>(app().window().height()) / 270.0f), 1.0f);
    const vec2 size = o.measureText(line, scale), at(8.0f * scale, static_cast<float>(app().window().height()) - size.y - 8.0f * scale);
    o.rect(at - vec2(4.0f * scale), size + vec2(8.0f * scale, 6.0f * scale), {0, 0, 0, 0.6f});
    o.text(at, line, vec4(1.0f), scale);
}

} // namespace wl
