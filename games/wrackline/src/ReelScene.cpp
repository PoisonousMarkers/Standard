#include "ReelScene.h"
#include "YardScene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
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

// The reloads. Each part starts afresh, with the gun in the hands and so many rounds left in it.
struct ReloadPart {
    const char* name;
    int gun;
    int left;           // rounds in the gun when the pictures start; all of them are fired
    bool key;           // press the reload key, else the gun is empty and does it by itself
    float seconds;
    vec2 move{0.0f};
    bool aim = false, leftShoulder = false;
    float roll = -1.0f; // seconds in: roll, which breaks the reload off
};
const ReloadPart kReloads[] = {
    {"Halyard, some rounds left", kHalyard, 12, true, 3.0f},
    {"Halyard, from empty", kHalyard, 3, false, 3.5f},
    {"Scupper, from empty", kScupper, 1, false, 3.2f},
    {"Bodkin, from empty", kBodkin, 1, false, 2.0f},
    {"Halyard, jogging", kHalyard, 12, true, 2.8f, {0, 1}},
    {"Halyard, a roll in the middle", kHalyard, 12, true, 4.0f, {0, 1}, false, false, 1.75f},
    {"Scupper, left shoulder", kScupper, 1, false, 3.2f, {}, false, true},
};

struct Lab { // PRIVATE
    const char* name; int gun; float seconds; vec3 at; float yaw; std::function<void(PlayerInput&, Sim&, int)> play;
};
const float kE = -0.5f * math::kPi;
bool at(int n, float t) { return n == static_cast<int>(t * 60.0f); }
const Lab kLabs[] = {
    {"idle", kHalyard, 8.0f, {-50, 0, 9}, kE, [](PlayerInput&, Sim&, int) {}},                                                                    // 0
    {"jog", kHalyard, 2.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}; }},                                              // 1
    {"sprint", kHalyard, 2.2f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}, in.sprint = true; }},                         // 2
    {"sprint scupper", kScupper, 2.2f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}, in.sprint = true; }},                 // 3
    {"sprint bodkin", kBodkin, 2.2f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}, in.sprint = true; }},                   // 4
    {"jog aim", kHalyard, 2.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}, in.aim = true; }},                           // 5
    {"aim scupper", kScupper, 2.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}, in.aim = true; }},                       // 6
    {"aim bodkin", kBodkin, 2.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}, in.aim = true; }},                         // 7
    {"slide", kHalyard, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, 1}, in.sprint = true, in.crouchPressed = at(n, 1.0f); }}, // 8
    {"slide aimed", kHalyard, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, 1}, in.sprint = n < 60, in.crouchPressed = at(n, 1.0f), in.aim = n > 66; }}, // 9
    {"jump", kHalyard, 2.6f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { static const float x = std::getenv("JUMP") ? (float)std::atof(std::getenv("JUMP")) : 0.8f; in.move = {0, 1}, in.jumpPressed = in.jumpHeld = at(n, x); }}, // 10
    {"crouch", kHalyard, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.crouchPressed = at(n, 0.1f), in.move = {0, n > 70 ? 1.0f : 0.0f}; }}, // 11
    {"bandage", kHalyard, 5.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim& s, int n) { if (at(n, 0.1f)) s.setHealth(40.0f); in.healPressed = at(n, 0.2f); }}, // 12
    {"climb", kHalyard, 3.0f, {-45, 0, 17}, kE, [](PlayerInput& in, Sim& s, int) { const float x = s.motor().feet().x; in.move = {0, 1}, in.jumpHeld = true, in.jumpPressed = x > -42.2f && x < -41.6f && s.motor().state() == MoveState::Ground; }}, // 13
    {"swim", kHalyard, 5.0f, {42, 0.5f, 19.5f}, kE, [](PlayerInput& in, Sim&, int) { in.move = {0, 1}; }},                                       // 14
    {"swaps", kHalyard, 5.5f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { if (at(n, 0.3f)) in.selectWeapon = kScupper; if (at(n, 2.0f)) in.selectWeapon = kBodkin; if (at(n, 3.6f)) in.selectWeapon = kHalyard; }}, // 15
    {"pistol, two on the back", kBodkin, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, n > 40 ? 1.0f : 0.0f}, in.sprint = n > 110; }}, // 16
    {"jog, left shoulder", kHalyard, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim& s, int n) { if (n == 0) s.swapShoulder(); in.move = {0, n > 40 ? 1.0f : 0.0f}, in.sprint = n > 110; }}, // 17
    {"roll", kHalyard, 2.4f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, 1}, in.rollPressed = at(n, 0.8f); }}, // 18
    {"sprint, two on the back", kBodkin, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, 1}, in.sprint = true, in.crouchPressed = at(n, 1.2f); }}, // 19
    // 20: every gun: stands 0.5, jogs to 1.2, sprints to 2.0, aims and walks to 2.8 with shots from 2.4, stands and aims with shots to 3.4, down to 3.9
    {"tour", kHalyard, 3.9f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim& s, int n) { const float t = n / 60.0f; if (t >= 0.5f && t < 2.8f) in.move = {0, 1}; in.sprint = t >= 1.2f && t < 2.0f; in.aim = t >= 2.0f && t < 3.4f; const bool f = t >= 2.4f && t < 3.2f; in.fireHeld = f; in.firePressed = f && (n % 24 == 0 || (s.guns().weapon().automatic && at(n, 2.4f))); }},
    // 21: reload with rounds left, standing. 22: from empty. 23: jogging
    {"reload", kHalyard, 5.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.fireHeld = n < 20; in.firePressed = at(n, 0.05f); in.reloadPressed = at(n, 0.5f); }},
    {"reload empty", kHalyard, 5.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim& s, int n) { if (n == 0) for (int i = 0; i < 2400 && s.guns().ammo() > 1; ++i) { PlayerInput q; q.fireHeld = true; q.firePressed = !s.guns().weapon().automatic || i == 0; s.step(q, 1.0f / 60.0f); s.setLook(kE, 0.0f); s.fx.clear(); } in.fireHeld = n > 30; in.firePressed = n > 30 && s.guns().ammo() > 0; }},
    {"reload jog", kHalyard, 5.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, 1}; in.fireHeld = n < 20; in.firePressed = at(n, 0.05f); in.reloadPressed = at(n, 0.5f); }},
    // 24: shoulders changed standing, jogging, aimed
    {"shoulders", kHalyard, 4.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim& s, int n) { if (at(n, 0.3f) || at(n, 1.0f) || at(n, 1.7f) || at(n, 2.4f) || at(n, 3.0f) || at(n, 3.5f)) s.swapShoulder(); in.move = {0, n > 90 ? 1.0f : 0.0f}; in.aim = n > 130; }},
    // 25: on the back: it holds the other one; stands, jogs, sprints, slides
    {"other out", kBodkin, 3.6f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, n > 30 ? 1.0f : 0.0f}, in.sprint = n > 70, in.crouchPressed = at(n, 2.2f); }},
    // 26: fires right out of a sprint, again after a slide; 27: reload broken off by a roll, taken up, gun changed in the middle, all on the way
    {"sprint and fire", kHalyard, 3.6f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { const float t = n / 60.0f; in.move = {0, 1}; const bool f = (t > 0.9f && t < 1.3f) || (t > 2.9f && t < 3.2f); in.sprint = !f; in.crouchPressed = at(n, 2.1f); in.fireHeld = f; in.firePressed = f && n % 12 == 0; }},
    {"broken off", kHalyard, 5.5f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { in.move = {0, 1}; in.fireHeld = n < 20; in.firePressed = at(n, 0.05f); in.reloadPressed = at(n, 0.4f) || at(n, 2.2f); in.rollPressed = at(n, 1.1f); if (at(n, 2.9f)) in.selectWeapon = kScupper; if (at(n, 3.05f)) in.selectWeapon = kBodkin; if (at(n, 3.9f)) in.selectWeapon = kHalyard; in.sprint = n > 270; }},
    {"stand, stay", kHalyard, 0.4f, {-50, 0, 9}, kE, [](PlayerInput&, Sim&, int) {}}, // 28
    {"bursts", kHalyard, 2.6f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim& s, int n) { const float t = n / 60.0f; in.aim = t < 1.6f; in.fireHeld = (t > 0.5f && t < 1.0f) || (t > 1.8f && t < 2.2f); in.firePressed = in.fireHeld && (n % 20 == 0 || (s.guns().weapon().automatic && (at(n, 0.52f) || at(n, 1.82f)))); }}, // 29
    {"stop", kHalyard, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { static const float x = std::getenv("STOP") ? (float)std::atof(std::getenv("STOP")) : 1.0f; in.move = {0, n < x * 60 ? 1.0f : 0.0f}; }}, // 30
    {"stop aimed", kHalyard, 3.0f, {-50, 0, 9}, kE, [](PlayerInput& in, Sim&, int n) { static const float x = std::getenv("STOP") ? (float)std::atof(std::getenv("STOP")) : 1.0f; in.aim = true; in.move = {0, n < x * 60 ? 1.0f : 0.0f}; }}, // 31
    {"stop ramp", kHalyard, 3.4f, {17.6f, 0, 29}, -kE, [](PlayerInput& in, Sim&, int n) { static const float x = std::getenv("STOP") ? (float)std::atof(std::getenv("STOP")) : 1.4f; in.move = {0, n < x * 60 ? 1.0f : 0.0f}; }}, // 32
};
int labGun(int own) { static const int n = std::getenv("REEL_GUN") ? std::atoi(std::getenv("REEL_GUN")) : -1; return n < 0 ? own : n; }
int lab() { static const int n = std::getenv("REEL_LAB") ? std::atoi(std::getenv("REEL_LAB")) : -1; return n; }
int steps(const Part& p) { return static_cast<int>(std::lround(p.seconds * 60.0f)); }

} // namespace

void ReelScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    yardLook(*this);
    loadTuning(m_tuning); // as shipped: nobody's own settings
    if (!m_reloads) m_tuning.motion.fluid = !m_old;
    else if (m_old) {
        m_tuning.reload.fresh = false;
        WeaponTuning& s = m_tuning.weapons[kScupper];
        s.magazine = 5, s.reload = s.reloadEmpty = 0.55f, s.shellByShell = true;
    }
    yardArt(r, m_art, false);
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, 1u);
    GunModCatalog catalog;
    if (parseGunMods(catalog, assets::readText("data/gun_mods.json").value_or(std::string()))) m_sim->setGunMods(std::move(catalog));
    for (size_t at = 0; at < m_mods.size();) {
        const size_t end = std::min(m_mods.find(',', at), m_mods.size());
        if (const std::string id = m_mods.substr(at, end - at); !m_sim->startWith(id)) SD_WARN("--mods: there is no gun mod '{}'", id);
        at = end + 1;
    }
    m_show.build(world(), m_art);
    m_player.build(world(), m_art);
    m_parts.build(world(), m_art, m_player);
    m_effects.build(world(), m_art);
    m_effects.marks().build(world(), app().renderer());
    begin(static_cast<size_t>(std::max(m_only, 0)));
}

void ReelScene::beginReload(size_t part) {
    const ReloadPart& p = kReloads[part];
    SD_INFO("reel: {:6.2f} s  {}", static_cast<double>(m_pictures * m_every) / 60.0, p.name);
    m_sim->start(Area::Course);
    m_sim->motor().teleport({-50, 0, 9});
    m_sim->setLook(-0.5f * math::kPi, 0.0f);
    if (p.leftShoulder) m_sim->swapShoulder();
    // Off the record: the gun up, and fired until it has as many rounds as it should.
    PlayerInput in;
    in.selectWeapon = p.gun;
    for (int i = 0; i < 2400; ++i) {
        const GunRack& guns = m_sim->guns();
        const bool fire = i > 60 && guns.current() == p.gun && guns.ammo() > p.left;
        in.fireHeld = fire;
        in.firePressed = fire && (guns.weapon().automatic ? guns.ammo() == guns.weapon().magazine : true);
        m_sim->step(in, 1.0f / 60.0f);
        in.selectWeapon = -1;
        if (i > 60 && guns.ammo() <= p.left) break;
    }
    m_sim->setLook(-0.5f * math::kPi, 0.0f); // the kick of all those shots
    m_sim->fx.clear();
    m_sim->marks.clear();
    m_effects.clear();
    m_settle = kSettle + 60;
}

void ReelScene::playReload(float dt) {
    const ReloadPart& p = kReloads[m_part];
    const GunRack& guns = m_sim->guns();
    const float t = static_cast<float>(m_step) / 60.0f;
    const bool fire = t >= 0.15f && t < 0.6f && guns.ammo() > (p.key ? p.left - 3 : 0) && !guns.reloading();
    m_input.move = p.move;
    m_input.aim = p.aim;
    m_input.fireHeld = fire;
    m_input.firePressed = fire && (!guns.weapon().automatic || t < 0.17f);
    m_input.reloadPressed = p.key && m_step == 36;
    m_input.rollPressed = p.roll > 0.0f && m_step == static_cast<int>(p.roll * 60.0f);
    m_sim->look({0.0f, 0.0f}, fire, dt);
    ++m_step;
}

void ReelScene::begin(size_t part) {
    if (part >= (m_reloads ? std::size(kReloads) : std::size(kParts))) {
        m_done = true;
        SD_INFO("reel: {} pictures, {:.2f} s", m_pictures, static_cast<double>(m_pictures * m_every) / 60.0);
        app().quit();
        return;
    }
    m_part = part;
    m_step = 0;
    if (m_reloads) return beginReload(part);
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
    if (lab() >= 0) {
        const Lab& l = kLabs[lab()];
        m_sim->motor().teleport(l.at), m_sim->setLook(l.yaw, 0.0f), m_watched = {l.at.y, l.at.z};
        Sim::Supplies all = m_sim->supplies();
        all.guns.guns.fill(false); all.guns.rounds.fill(999);
        const int gun = labGun(l.gun);
        all.guns.guns[static_cast<size_t>(gun)] = true;
        for (const int g : {kHalyard, kScupper, kBodkin}) if (std::getenv("REEL_THREE") || lab() == 15 || lab() == 27) all.guns.guns[static_cast<size_t>(g)] = true;
        if (const char* o = std::getenv("REEL_WITH")) all.guns.guns[static_cast<size_t>(std::atoi(o))] = true;
        m_sim->supply(all);
        if (std::getenv("REEL_LEFT")) m_sim->swapShoulder();
        PlayerInput in; in.selectWeapon = std::getenv("REEL_HOLD") ? std::atoi(std::getenv("REEL_HOLD")) : gun;
        for (int i = 0; i < 70; ++i) m_sim->step(in, 1.0f / 60.0f), in.selectWeapon = -1;
        m_sim->motor().teleport(l.at);
    }
}

void ReelScene::fixedUpdate(float dt) {
    if (m_done) return;
    m_input = {};
    if (m_settle > 0) --m_settle;
    else {
        if (m_step >= (lab() >= 0 ? static_cast<int>(kLabs[lab()].seconds * 60.0f) : m_reloads ? static_cast<int>(kReloads[m_part].seconds * 60.0f) : steps(kParts[m_part]))) begin(m_only < 0 ? m_part + 1 : std::size(kParts));
        if (m_done) return;
    }
    if (m_settle == 0 && lab() >= 0) kLabs[lab()].play(m_input, *m_sim, m_step), m_sim->look({0.0f, 0.0f}, false, dt), ++m_step;
    else if (m_settle == 0 && m_reloads) playReload(dt);
    else if (m_settle == 0) {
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
    } else if (const char* cam = std::getenv("REEL_CAM")) {
        float v[7]{};
        std::sscanf(cam, "%f,%f,%f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6);
        const vec3 f = yawForward(m_sim->yaw()), r = yawRight(m_sim->yaw());
        camera.position = p.feet + r * v[0] + vec3(0, v[1], 0) + f * v[2];
        camera.lookAt(p.feet + r * v[3] + vec3(0, v[4], 0) + f * v[5]);
        camera.fovY = math::radians(v[6]);
    } else if (m_reloads) { // where both hands show, from chest height
        const float side = kReloads[m_part].leftShoulder ? 1.0f : -1.0f;
        const vec3 ahead = yawForward(m_sim->yaw()), right = yawRight(m_sim->yaw());
        camera.position = p.feet + ahead * 1.75f + right * (1.9f * side) + vec3(0, 1.45f, 0);
        camera.lookAt(p.feet + ahead * 0.22f + vec3(0, 1.12f, 0));
        camera.fovY = math::radians(38.0f);
    } else watch(p.feet, dt);
    m_player.pose(p, dt);
    m_parts.pose(m_player, m_sim->loadout());
    const vec3 muzzle = m_player.muzzle();
    m_effects.update(dt);
    for (const FxEvent& e : m_shown) m_effects.play(e, muzzle);
    m_shown.clear();
    if (m_settle == 0 && !m_done && m_frames++ % m_every) return; // left out
    if (m_every > 1 && m_settle > 8) return;
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha);
    m_effects.marks().draw(renderer, alpha);
    if (m_done || m_settle > 0) return;
    char name[32];
    std::snprintf(name, sizeof(name), "/%05d.png", m_pictures++);
    renderer.requestCapture(m_folder + name);
}

void ReelScene::renderOverlay(Renderer& renderer) {
    char line[64];
    std::snprintf(line, sizeof(line), "%5.2f s  %s", static_cast<double>(m_pictures * m_every) / 60.0, m_reloads ? kReloads[m_part].name : kParts[m_part].name);
    Overlay2D& o = renderer.overlay();
    const float scale = std::max(std::round(static_cast<float>(app().window().height()) / 270.0f), 1.0f);
    const vec2 size = o.measureText(line, scale), at(8.0f * scale, static_cast<float>(app().window().height()) - size.y - 8.0f * scale);
    o.rect(at - vec2(4.0f * scale), size + vec2(8.0f * scale, 6.0f * scale), {0, 0, 0, 0.6f});
    o.text(at, line, vec4(1.0f), scale);
}

} // namespace wl
