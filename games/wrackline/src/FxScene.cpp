#include "FxScene.h"
#include "GunParts.h"
#include "YardScene.h" // yardLook
#include <algorithm>
#include <cstdio>

namespace wl {

namespace {

constexpr float kStep = 1.0f / 60.0f;
const vec3 kPlace{-42.0f, 0.0f, 9.0f}; // open concrete, with nobody near
const vec3 kSilt{22.5f, 0.0f, 20.0f}, kTank{34.0f, Yard::kWater, 19.5f};

// What is played. The event comes at step 0, or the player does something the whole time.
struct Moment {
    const char* name;
    std::vector<int> at;      // steps the pictures are taken at
    vec3 eye{0.0f}, look{0.0f}; // from the place; all 0: through the game's camera
    float fov = 40.0f;
    Fx event = Fx::PlayerDown; // none
    vec3 place = kPlace, normal{0, 1, 0};
    int value = 0;
    float strength = 1.0f;
    // The player's part in it.
    int gun = -1;       // fires it until `fireFor`
    int fireFor = 40;
    bool aim = false;
    vec2 move{0.0f};
    bool sprint = false;
    vec3 stands{-50, 0, 9};
    float yaw = -0.5f * math::kPi;
    int press = 0; // 1 slide, 2 roll, 3 jump, at step 40
    enum class Also { None, Wall, Plate, Hurt, Dead, Rocket } also = Also::None;
};
using Also = Moment::Also;

const std::vector<Moment>& moments() {
    static const std::vector<Moment> all = [] {
        const std::vector<int> quick{1, 4, 10, 22, 45, 80}, blast{1, 6, 14, 24, 60, 130}, shots{1, 2, 8, 30, 44, 75};
        std::vector<Moment> m;
        m.push_back({.name = "halyard", .at = shots, .gun = kHalyard});
        m.push_back({.name = "halyard_aimed", .at = shots, .gun = kHalyard, .aim = true});
        m.push_back({.name = "scupper", .at = shots, .gun = kScupper});
        m.push_back({.name = "bodkin", .at = shots, .gun = kBodkin});
        m.push_back({.name = "halyard_side", .at = shots, .eye = {-6.9f, 1.6f, 2.4f}, .look = {-6.9f, 1.35f, 0}, .fov = 45.0f, .gun = kHalyard});
        m.push_back({.name = "scupper_side", .at = shots, .eye = {-6.9f, 1.6f, 2.4f}, .look = {-6.9f, 1.35f, 0}, .fov = 45.0f, .gun = kScupper});
        m.push_back({.name = "wall", .at = quick, .eye = {-1.6f, 1.6f, 1.4f}, .look = {-0.2f, 1.2f, 0}, .event = Fx::WallHit, .place = kPlace + vec3(0, 1.3f, 0), .normal = {-1, 0, 0}, .also = Also::Wall});
        m.push_back({.name = "floor", .at = quick, .eye = {-1.8f, 1.1f, 1.2f}, .look = {0, 0.25f, 0}, .event = Fx::WallHit});
        m.push_back({.name = "silt", .at = quick, .eye = {-1.8f, 1.1f, 1.2f}, .look = {0, 0.25f, 0}, .event = Fx::WallHit, .place = kSilt});
        m.push_back({.name = "plate", .at = {1, 3, 7, 14, 24, 40}, .eye = {-1.8f, 1.6f, 1.6f}, .look = {-0.2f, 1.1f, 0}, .event = Fx::PlateHit, .place = kPlace + vec3(0, 1.3f, 0), .normal = {-1, 0, 0}, .also = Also::Plate});
        m.push_back({.name = "weak", .at = {1, 3, 7, 14, 24, 40}, .eye = {-1.8f, 1.6f, 1.6f}, .look = {-0.2f, 1.1f, 0}, .event = Fx::WeakHit, .place = kPlace + vec3(0, 1.3f, 0), .normal = {-1, 0, 0}, .also = Also::Plate});
        m.push_back({.name = "platebreak", .at = {1, 3, 7, 14, 24, 40}, .eye = {-2.2f, 1.7f, 2.2f}, .look = {-0.2f, 1.1f, 0}, .event = Fx::PlateBreak, .place = kPlace + vec3(0, 1.3f, 0), .normal = {-1, 0, 0}, .also = Also::Plate});
        m.push_back({.name = "partbreak", .at = quick, .eye = {-2.2f, 1.7f, 2.2f}, .look = {-0.2f, 1.1f, 0}, .event = Fx::PartBreak, .place = kPlace + vec3(0, 1.3f, 0), .normal = {-1, 0, 0}, .also = Also::Plate});
        m.push_back({.name = "water_shot", .at = {1, 6, 12, 20, 32, 50}, .eye = {-2.4f, 1.3f, 0.6f}, .look = {0, 0.35f, 0}, .event = Fx::Splash, .place = kTank, .strength = 0.25f});
        m.push_back({.name = "water_fall", .at = {1, 6, 12, 20, 32, 50}, .eye = {-3.6f, 1.6f, 0.8f}, .look = {0, 0.6f, 0}, .event = Fx::Splash, .place = kTank, .strength = 1.0f});
        m.push_back({.name = "shell", .at = blast, .eye = {-9.0f, 1.9f, 3.0f}, .look = {0, 1.1f, 0}, .fov = 50.0f, .event = Fx::Shell, .strength = 3.0f});
        m.push_back({.name = "rocket_floor", .at = blast, .eye = {-6.0f, 1.8f, 2.0f}, .look = {0, 0.7f, 0}, .event = Fx::RocketBurst, .strength = 1.2f});
        m.push_back({.name = "rocket_wall", .at = blast, .eye = {-5.0f, 1.8f, 2.5f}, .look = {0, 1.0f, 0}, .event = Fx::RocketBurst, .place = kPlace + vec3(0, 1.1f, 0), .normal = {-1, 0, 0}, .strength = 1.2f, .also = Also::Wall});
        m.push_back({.name = "limpet", .at = blast, .eye = {-5.0f, 1.8f, 3.0f}, .look = {0, 1.0f, 0}, .event = Fx::LimpetBlast, .place = kPlace + vec3(0, 1.2f, 0), .normal = {-1, 0, 0}, .also = Also::Plate});
        m.push_back({.name = "robotfall", .at = blast, .eye = {-7.0f, 1.8f, 2.0f}, .look = {0, 0.8f, 0}, .event = Fx::RobotFall});
        m.push_back({.name = "drover_hurt", .at = {30, 90, 150, 240}, .eye = {-1, 1, 1}, .also = Also::Hurt});
        m.push_back({.name = "drover_dead", .at = {60, 150, 300, 480}, .eye = {-1, 1, 1}, .also = Also::Dead});
        m.push_back({.name = "wading", .at = {20, 45, 70, 100}, .move = {0, 1}, .stands = {30, -1.0f, 20}});
        m.push_back({.name = "sprint", .at = {40, 48, 56, 64, 72, 80}, .eye = {1.5f, 1.2f, 3.6f}, .look = {0, 0.6f, 0}, .move = {0, 1}, .sprint = true});
        m.push_back({.name = "slide", .at = {41, 48, 58, 70, 90}, .eye = {1.5f, 1.2f, 4.2f}, .look = {0, 0.5f, 0}, .move = {0, 1}, .sprint = true, .press = 1});
        m.push_back({.name = "roll", .at = {41, 48, 58, 70, 90}, .eye = {1.5f, 1.2f, 4.2f}, .look = {0, 0.5f, 0}, .move = {0, 1}, .press = 2});
        m.push_back({.name = "land", .at = quick, .eye = {-2.6f, 0.9f, 1.6f}, .look = {0, 0.3f, 0}, .event = Fx::Land, .strength = 0.8f});
        m.push_back({.name = "rocket", .at = {6, 14, 24, 40, 60, 90}, .eye = {-3, 1.9f, 4.5f}, .look = {2, 1.3f, 0}, .fov = 60.0f, .also = Also::Rocket});
        m.push_back({.name = "robot_gun", .at = {1, 2, 4, 10, 24, 50}, .eye = {-2.5f, 1.6f, 3.0f}, .look = {0, 1.2f, 0}, .event = Fx::RobotMuzzle, .place = kPlace + vec3(0, 1.3f, 0), .normal = {-1, 0, 0}});
        return m;
    }();
    return all;
}

} // namespace

void FxScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    yardLook(*this);
    loadTuning(m_tuning); // as shipped
    yardArt(r, m_art, false);
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, 1u);
    m_player.build(world(), m_art);
    m_effects.build(world(), m_art);
    m_effects.marks().build(world(), r);
    m_rocketView.build(world(), m_art);
    Material grey;
    grey.color = vec4(color::hex(0x7c7d7a), 1.0f);
    grey.roughness = 0.9f;
    m_wall = world().create(Transform{kPlace + vec3(0.25f, 1.25f, 0), quat(1, 0, 0, 0), vec3(0.5f, 2.5f, 4.0f)});
    world().add<MeshRenderer>(m_wall, m_art.cube, grey);
    Material plate;
    plate.color = vec4(color::hex(0xd6d3c8), 1.0f);
    plate.metallic = 0.3f;
    plate.roughness = 0.5f;
    m_plate = world().create(Transform{kPlace + vec3(0.25f, 1.0f, 0), quat(1, 0, 0, 0), vec3(0.5f, 1.4f, 1.8f)});
    world().add<MeshRenderer>(m_plate, m_art.cube, plate);
    m_part = static_cast<size_t>(std::max(m_only, 0));
    begin();
}

void FxScene::begin() {
    if (m_part >= moments().size()) {
        m_done = true;
        app().quit();
        return;
    }
    const Moment& p = moments()[m_part];
    m_step = -30;
    m_taken = 0;
    m_effects.clear();
    m_rocketView.clear();
    m_rockets.clear();
    m_shown.clear();
    const bool pen = p.also == Also::Hurt || p.also == Also::Dead;
    m_sim->start(pen ? Area::Pen : Area::Course);
    if (!pen) {
        m_sim->motor().teleport(p.stands);
        m_sim->setLook(p.yaw, 0.0f);
    }
    world().get<MeshRenderer>(m_wall).visible = p.also == Also::Wall;
    world().get<MeshRenderer>(m_plate).visible = p.also == Also::Plate;
}

void FxScene::look(const vec3& eye, const vec3& at, float fov) {
    camera.position = eye;
    camera.lookAt(at);
    camera.fovY = math::radians(fov);
}

void FxScene::fixedUpdate(float dt) {
    if (m_done) return;
    const Moment& p = moments()[m_part];
    m_input = {};
    if (p.gun >= 0) {
        if (m_step == -30) m_input.selectWeapon = p.gun;
        m_input.aim = p.aim;
        m_input.fireHeld = m_step >= 0 && m_step < p.fireFor;
        m_input.firePressed = m_input.fireHeld && (m_step == 0 || !m_sim->guns().weapon().automatic);
    }
    if (m_step >= 0) m_input.move = p.move, m_input.sprint = p.sprint;
    if (m_step == 40) m_input.crouchPressed = p.press == 1, m_input.rollPressed = p.press == 2;
    m_sim->step(m_input, dt);
    if (m_step >= 0) m_shown.insert(m_shown.end(), m_sim->fx.begin(), m_sim->fx.end());
    m_sim->fx.clear();
    m_sim->marks.clear();
    if (m_step == 0 && p.event != Fx::PlayerDown) m_shown.push_back({p.event, p.place, p.normal, p.value, p.strength});
    if (p.also == Also::Hurt || p.also == Also::Dead) {
        for (const auto& r : m_sim->robots()) {
            if (r->kind() != RobotKind::Drover) continue;
            // Shot into its core from the side: a third of its health is left, or none.
            const Body& body = r->body();
            const auto core = std::find_if(body.parts.begin(), body.parts.end(), [](const BodyPart& b) { return b.kind == PartKind::Core; });
            if (m_step == 0 && core != body.parts.end()) {
                for (int n = 0; n < 400 && !r->dead(); ++n) {
                    if (p.also == Also::Hurt && body.core < 0.3f * body.maxCore) break;
                    r->hit(m_sim->context(), r->root(), static_cast<int>(core - body.parts.begin()), 10.0f, 1.0f, r->position() + vec3(0, 0.9f, 0), {0, 0, -1});
                }
                m_sim->fx.clear();
            }
        }
    }
    if (p.also == Also::Rocket) { // a salvo flies by
        RobotContext& c = m_sim->context();
        for (int i = 0; i < 9; ++i) {
            const vec3 from = kPlace + vec3(-7.0f, 1.6f, -1.0f + 0.25f * static_cast<float>(i)), to = kPlace + vec3(17.0f, 0, -2.0f + 0.5f * static_cast<float>(i));
            if (m_step == -20) m_rockets.mark(c, 1, i, from, to, 0.0f, 0.5f);
            if (m_step == 6 * i) m_rockets.launch(c, 1, i, from);
        }
        m_rockets.step(c, dt);
        m_sim->fx.clear();
    }
    ++m_step;
}

void FxScene::render(Renderer& renderer, float alpha) {
    if (m_done) return;
    const Moment& p = moments()[m_part];
    const CameraPose c = m_sim->camera(alpha);
    PlayerPose pose = playerPose(*m_sim, alpha);
    const vec3 feet = pose.feet;
    if (p.eye == vec3(0.0f) && p.look == vec3(0.0f)) {
        camera.position = c.eye;
        camera.rotation = c.rotation();
        camera.fovY = math::radians(c.fov);
        pose.cameraDistance = glm::length(c.eye - c.pivot);
        pose.fadeDistance = m_tuning.camera.fadeDistance;
    } else if (p.also == Also::Hurt || p.also == Also::Dead) {
        vec3 at{0.0f};
        for (const auto& r : m_sim->robots())
            if (r->kind() == RobotKind::Drover) at = r->position();
        look(at + vec3(4.5f, 1.9f, 4.0f), at + vec3(0, 0.9f, 0), 45.0f);
    } else {
        const vec3 base = p.press || p.sprint ? feet : vec3(p.place.x, 0.0f, p.place.z);
        look(base + p.eye, base + p.look, p.fov);
    }
    m_player.pose(pose, kStep);
    m_effects.update(kStep);
    const vec3 muzzle = GunParts::muzzle(m_player, m_sim->loadout(), m_sim->guns().current());
    m_effects.seenFrom(camera.position);
    for (const FxEvent& e : m_shown) m_effects.play(e, muzzle);
    m_shown.clear();
    m_effects.follow(*m_sim, -1.0e9f, kStep);
    m_effects.drawBullets(m_sim->bullets(), alpha, muzzle);
    m_rocketView.draw(m_rockets, alpha);

    const int step = m_step - 1;
    const bool wanted = m_taken < p.at.size() && step >= p.at[m_taken];
    // Only what is kept is drawn, and the frame before it for what the renderer remembers.
    if (!wanted && !(m_taken < p.at.size() && step == p.at[m_taken] - 1) && step > -28) {
        if (m_taken >= p.at.size()) {
            if (m_only >= 0) m_part = moments().size();
            else ++m_part;
            begin();
        }
        return;
    }
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha);
    m_effects.marks().draw(renderer);
    if (!wanted) return;
    char name[96];
    std::snprintf(name, sizeof(name), "/%02d_%s_%04d.png", static_cast<int>(m_part), p.name, p.at[m_taken] * 1000 / 60);
    renderer.requestCapture(m_folder + name);
    ++m_taken;
}

} // namespace wl
