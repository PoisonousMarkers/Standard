#include "ReelScene.h"
#include "YardScene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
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

struct Priv { Part p; bool cut = false; vec3 at{0.0f}; float yaw = 0.0f; };
std::vector<Priv>& priv() {
    static std::vector<Priv> all = [] {
        std::vector<Priv> r;
        static std::vector<std::string> names; names.reserve(500);
        if (const char* f = std::getenv("REEL_PARTS")) {
            std::ifstream in(f); std::string line; bool cut = false; vec3 at(0); float yaw = 0;
            while (std::getline(in, line)) {
                std::istringstream s(line);
                if (line.empty() || line[0] == '#') continue;
                if (line[0] == '@') { char c; s >> c >> at.x >> at.y >> at.z >> yaw; cut = true; continue; }
                Priv q; std::string k, n; s >> q.p.seconds >> q.p.move.x >> q.p.move.y >> k >> q.p.turn; std::getline(s, n);
                names.push_back(n); q.p.name = names.back().c_str();
                for (char c : k) q.p.keys |= c == 'c' ? 1 : c == 'r' ? 2 : c == 'j' ? 4 : c == 'o' ? 8 : c == 's' ? 16 : c == 'a' ? 32 : 0;
                q.cut = cut; q.at = at; q.yaw = yaw; cut = false; r.push_back(q);
            }
        }
        return r;
    }();
    return all;
}

const Part kParts0[] = {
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

struct AllParts { size_t size() const { return priv().empty() ? std::size(kParts0) : priv().size(); } const Part& operator[](size_t i) const { return priv().empty() ? kParts0[i] : priv()[i].p; } } kParts;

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
    if (part >= (m_reloads ? std::size(kReloads) : kParts.size())) {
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
    const bool mine = !priv().empty();
    if (mine ? !priv()[part].cut : part > 0 && !p.ramp) return;
    m_sim->start(Area::Course);
    // All of it lies in the course's area, where no robot is awake.
    const vec3 at = mine ? priv()[part].at : p.ramp ? vec3(17.6f, 0, 29) : vec3(-50, 0, 9);
    m_sim->motor().teleport(at);
    m_sim->setLook(mine ? math::radians(priv()[part].yaw) : p.ramp ? 0.5f * math::kPi : -0.5f * math::kPi, 0.0f);
    m_watched = {at.y, at.z};
    m_effects.clear();
    m_settle = kSettle;
}

void ReelScene::fixedUpdate(float dt) {
    if (m_done) return;
    m_input = {};
    if (m_settle > 0) --m_settle;
    else {
        if (m_step >= (m_reloads ? static_cast<int>(kReloads[m_part].seconds * 60.0f) : steps(kParts[m_part]))) begin(m_only < 0 ? m_part + 1 : kParts.size());
        if (m_done) return;
    }
    if (m_settle == 0 && m_reloads) playReload(dt);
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
    static const float cam = std::getenv("REEL_CAM") ? math::radians(static_cast<float>(std::atof(std::getenv("REEL_CAM")))) : -9.0f; // private
    if (cam > -8.0f) {
        camera.position = {feet.x + 4.0f * std::sin(cam), m_watched.x + 0.9f, m_watched.y + 4.0f * std::cos(cam)};
        camera.lookAt({feet.x, m_watched.x + 0.92f, m_watched.y});
    }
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
    static const int from = std::getenv("REEL_FROM") ? std::atoi(std::getenv("REEL_FROM")) : 0; // private: pictures before it are only counted
    if (m_settle == 0 && !m_done && m_pictures < from) { ++m_pictures; return; }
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
