#include "OpeningReel.h"
#include "Containers.h"
#include "YardScene.h"
#include <cmath>
#include <cstdio>
#include <iterator>
#include <stdexcept>

namespace wl {

namespace {

constexpr int kSettle = 90, kPress = 12; // steps before the pictures; the step E is pressed

struct Part {
    const char* name;
    const char* what;     // "case", "bag", a machine, or a container: drawn as plain boxes
    vec2 from;            // metres from its nearest side: to its right as you stand before it, and out from its front
    float seconds;
    float walk = -1.0f;   // seconds in: walks off backwards
    float close = -1.0f;  // seconds in: closes the page
    float look = 0.0f;    // degrees the view is off
    bool leftShoulder = false;
    int gun = kHalyard;
};
const Part kParts[] = {
    {"Case, from the front", "case", {0.0f, 1.1f}, 4.6f, -1.0f, 4.0f},
    {"Case, from as far as it goes", "case", {-0.5f, 1.8f}, 2.4f},
    {"Case, from the side", "case", {1.35f, -0.35f}, 3.0f},
    {"Case, from behind", "case", {0.3f, -1.5f}, 2.6f},
    {"Case, close to it, at an angle", "case", {-0.4f, 0.4f}, 2.4f, -1.0f, -1.0f, 35.0f},
    {"Case, left shoulder, pistol", "case", {0.2f, 0.9f}, 2.4f, -1.0f, -1.0f, 0.0f, true, kBodkin},
    {"Case, off again half way", "case", {0.0f, 1.1f}, 1.8f, 0.85f},
    {"Case, off again while searching", "case", {0.0f, 1.1f}, 2.8f, 1.9f},
    {"Wreck of a Lark", "lark", {0.1f, 1.0f}, 3.2f},
    {"Wreck of a Drover", "drover", {0.2f, 1.1f}, 3.4f},
    {"Wreck of a Bulwark", "bulwark", {0.0f, 1.2f}, 3.8f},
    {"A lost pack", "bag", {0.1f, 0.9f}, 2.4f},
    {"Sealed case", "sealed_case", {0.1f, 1.1f}, 3.0f},
    {"Wooden crate", "wood_crate", {-0.1f, 1.1f}, 3.0f},
    {"Stores box", "stores_box", {0.0f, 1.1f}, 3.0f},
    {"Cargo box", "cargo_box", {0.3f, 1.3f}, 3.0f},
    {"Crew locker", "crew_locker", {0.0f, 1.1f}, 3.0f},
    {"Switch cabinet", "switch_cabinet", {0.0f, 1.2f}, 3.0f},
    {"Tool drawers", "tool_drawers", {0.0f, 1.1f}, 3.0f},
    {"Chart drawers", "chart_drawers", {0.0f, 1.2f}, 3.0f},
    {"Steel drum", "steel_drum", {0.0f, 1.0f}, 3.0f},
    {"Wall box", "wall_box", {0.1f, 1.1f}, 3.0f},
    {"Medicine cabinet", "medicine_box", {0.0f, 1.1f}, 3.0f},
    {"Ship's safe", "safe", {0.0f, 1.1f}, 3.0f},
    {"Crew locker, off again half way", "crew_locker", {0.0f, 1.1f}, 1.8f, 0.80f},
    {"Tool drawers, from the side", "tool_drawers", {1.15f, 0.1f}, 2.6f},
};

} // namespace

void OpeningReel::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    yardLook(*this);
    loadTuning(m_tuning);
    m_tuning.motion.fluid = !m_how.old;
    yardArt(r, m_art, false);
    std::string error;
    if (!m_data.load(&error)) throw std::runtime_error("the loot files: " + error);
    m_sim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, 1u);
    m_bare = m_art, m_bare.cube = nullptr, m_bare.props = nullptr;
    m_player.build(world(), m_art);
    m_parts.build(world(), m_art, m_player);
    begin(static_cast<size_t>(std::max(m_how.only, 0)));
}

void OpeningReel::begin(size_t part) {
    if (part >= std::size(kParts)) {
        m_done = true;
        SD_INFO("reel: {} pictures", m_pictures);
        app().quit();
        return;
    }
    m_part = part, m_step = 0, m_settle = kSettle, m_looking = -1;
    const Part& p = kParts[part];
    SD_INFO("reel: picture {}  {}", m_pictures, p.name);
    m_sim->start(Area::Course);
    const std::string what = p.what;
    const Spot lane{{-46.0f, 0.0f, 8.0f}, 0.5f * math::kPi};
    const ContainerKind* boxes = containerKind(what);
    m_loot.reset();
    m_loot = std::make_unique<Loot>(world(), physics(), boxes ? m_bare : m_art, m_data, nullptr);
    if (boxes) m_loot->start(5, {{"yard", vec3(0.0f), {{lane, what, "", 3}}}});
    else m_loot->start(3, {{"yard", vec3(0.0f)}});
    vec3 half(0.6f, 0.4f, 0.4f);
    if (what == "case") m_case = 0;
    else if (boxes) m_case = 0, half = 0.5f * boxes->size;
    else if (what == "bag") m_case = m_loot->leaveBag("Your lost pack", lane, {{"copper_cable", 3}, {"medicine", 2}}), half = {0.275f, 0.17f, 0.19f};
    else {
        m_loot->machineBroke({what, what + " in the lane", lane.position, lane.yaw, true});
        m_case = static_cast<int>(m_loot->cases().size()) - 1, half = m_data.machines.at(what).half;
    }
    build(boxes, lane);
    const Spot& s = m_loot->cases()[static_cast<size_t>(m_case)].spot;
    // Seen from before it, right is its own -X.
    const vec3 front = yawForward(s.yaw), right = -yawRight(s.yaw), rim = s.position + front * half.z;
    const float beyond = p.from.x > 1.0f ? half.x - 0.6f : 0.0f;
    const vec3 feet = rim + right * (p.from.x + beyond) + front * p.from.y;
    m_sim->motor().teleport(feet);
    const vec3 to = s.position - feet;
    m_sim->setLook(std::atan2(-to.x, -to.z) + math::radians(p.look), -0.28f);
    if (p.leftShoulder) m_sim->swapShoulder();
    const vec3 way = glm::normalize(vec3(to.x, 0, to.z)), aside(-way.z, 0, way.x), middle = math::lerp(feet, s.position, 0.45f);
    m_eye = middle + aside * 3.1f - way * 0.5f + vec3(0, 1.55f, 0), m_look = middle + vec3(0, 0.72f, 0);
}

// Every side of it a board, every part that moves its own.
void OpeningReel::build(const ContainerKind* kind, const Spot& where) {
    for (const Board& b : m_boards) world().destroy(b.entity);
    m_boards.clear();
    m_kind = kind;
    if (!kind) return;
    const Opening& o = kind->how;
    m_root = glm::translate(mat4(1.0f), where.position) * glm::mat4_cast(glm::angleAxis(where.yaw, math::kUp));
    const auto board = [&](int part, const vec3& from, const vec3& to, u32 colour, float metallic = 0.0f) {
        const vec3 low = glm::min(from, to), size = glm::max(glm::max(from, to) - low, vec3(0.004f));
        const mat4 rest = glm::translate(mat4(1.0f), low + 0.5f * size) * glm::scale(mat4(1.0f), size);
        const Entity e = world().create(Transform::fromMatrix(m_root * rest));
        world().add<NoInterpolation>(e);
        Material m;
        m.color = vec4(color::hex(colour), 1.0f), m.roughness = 0.6f, m.metallic = metallic;
        world().add<MeshRenderer>(e, m_art.cube, m);
        m_boards.push_back({e, part, rest});
    };
    constexpr u32 kShell = 0x8f9a94, kMoves = 0xb9b39a, kGrip = 0x23272a;
    constexpr float kThick = 0.025f;
    const vec3 h = 0.5f * kind->size;
    const float low = kind->mount, high = low + kind->size.y;
    const bool swings = std::abs(o.parts[0].axis.y) > 0.7f && o.parts[0].angle != 0.0f, drawer = o.parts[0].angle == 0.0f;
    const float rim = swings ? high : drawer ? o.inside.y - o.insideHalf.y - 0.02f : o.rim.y - 0.01f;
    board(-1, {-h.x, low, -h.z}, {h.x, low + kThick, h.z}, kShell);
    board(-1, {-h.x, low, h.z - kThick}, {h.x, rim, h.z}, kShell);
    for (const float x : {-1.0f, 1.0f}) board(-1, {x * h.x, low, -h.z}, {x * (h.x - kThick), rim, h.z}, kShell);
    if (!swings) board(-1, {-h.x, low, -h.z}, {h.x, rim, -h.z + kThick}, kShell);
    if (swings) board(-1, {-h.x, high - kThick, -h.z}, {h.x, high, h.z}, kShell);
    if (drawer) { // what is over the drawer, and beside it
        const float top = o.inside.y + o.insideHalf.y + 0.01f;
        board(-1, {-h.x, top, -h.z}, {h.x, high, h.z}, kShell);
        for (const float x : {-1.0f, 1.0f}) board(-1, {x * h.x, rim, -h.z}, {x * (o.insideHalf.x + 0.03f), top, h.z}, kShell);
    }
    for (size_t i = 0; i < o.parts.size(); ++i) {
        const Opening::Part& p = o.parts[i];
        const int n = static_cast<int>(i);
        if (p.angle == 0.0f) { // a tray
            const vec3 c = o.inside - p.slide, half = o.insideHalf + vec3(0.02f, 0.0f, 0.02f);
            const vec3 a = c - half, b = c + half;
            board(n, a, {b.x, a.y + 0.01f, b.z}, kMoves);
            board(n, {a.x, a.y, -h.z - 0.012f}, {b.x, b.y, -h.z + 0.012f}, kMoves);
            for (const float x : {a.x, b.x}) board(n, {x - 0.006f, a.y, -h.z}, {x + 0.006f, b.y - 0.02f, b.z}, kMoves);
            continue;
        }
        if (n > 0) { // a lever from its axis to the hand; a latch
            vec3 end = p.hinge + vec3(0.0f, -0.08f, 0.0f);
            for (const Opening::Grip& g : o.grips)
                if (g.on == n) end = g.at - g.off * 0.03f;
            board(n, glm::min(p.hinge, end) - 0.014f, glm::max(p.hinge, end) + 0.014f, kGrip, 0.4f);
            continue;
        }
        if (std::abs(p.axis.y) > 0.7f) {
            const float hinge = p.hinge.x, away = o.inside.x < hinge ? -1.0f : 1.0f;
            board(n, {hinge, low + 0.03f, -h.z - 0.012f}, {math::clamp(o.inside.x + away * (o.insideHalf.x + 0.05f), -h.x, h.x), high - 0.03f, -h.z + 0.012f}, kMoves);
        } else if (glm::length(p.slide) > 0.1f) board(n, {-h.x - 0.01f, high - 0.03f, -h.z - 0.01f}, {h.x + 0.01f, high, h.z + 0.01f}, kMoves);
        else board(n, {-h.x - 0.01f, o.rim.y, -h.z - 0.015f}, {h.x + 0.01f, std::max(high, o.rim.y + 0.03f), h.z}, kMoves);
    }
    for (const Opening::Grip& g : o.grips) {
        const vec3 at = g.at - g.off * 0.022f, half = glm::abs(g.along) * 0.06f + vec3(0.011f);
        board(g.on, at - half, at + half, kGrip, 0.4f);
    }
}

void OpeningReel::fixedUpdate(float dt) {
    if (m_done) return;
    m_input = {};
    LootInput in;
    if (m_settle > 0) {
        m_input.selectWeapon = m_settle == kSettle ? kParts[m_part].gun : -1;
        --m_settle;
    } else if (m_step >= static_cast<int>(kParts[m_part].seconds * 60.0f)) {
        begin(m_how.only < 0 ? m_part + 1 : std::size(kParts));
        if (m_done) return;
    } else {
        const Part& p = kParts[m_part];
        const float t = static_cast<float>(m_step) / 60.0f;
        in.use = m_step == kPress;
        if (p.walk > 0.0f && t >= p.walk) m_input.move = {0.35f, -1.0f}, m_looking = -1;
        if (p.close > 0.0f && t >= p.close) m_looking = -1;
        m_input.walkOnly = m_loot->opening() >= 0 || m_looking >= 0;
        ++m_step;
    }
    m_sim->step(m_input, dt);
    m_sim->fx.clear();
    m_sim->marks.clear();
    const CameraPose c = m_sim->camera(1.0f);
    in.feet = m_sim->motor().feet(), in.eye = c.eye, in.forward = c.forward(), in.looking = m_looking;
    in.able = m_looking < 0;
    m_loot->step(in, dt);
    m_sim->stepUp.at(*m_loot, in.looking, in.feet, physics(), dt);
    m_loot->noises.clear();
    for (const LootEvent& e : m_loot->events)
        if (e.type == LootEvent::Type::CaseOpened || e.type == LootEvent::Type::CaseLooked) m_looking = e.index;
    if (m_looking >= 0 && !m_loot->nearCase(m_looking)) m_looking = -1;
    m_loot->events.clear();
}

void OpeningReel::render(Renderer& renderer, float alpha) {
    const CameraPose c = m_sim->camera(alpha);
    PlayerPose p = playerPose(*m_sim, alpha);
    p.search = searchView(*m_loot, m_looking, alpha);
    if (m_kind)
        for (const Board& b : m_boards) world().get<Transform>(b.entity) = Transform::fromMatrix(m_root * m_kind->how.pose(b.part, m_loot->cases()[static_cast<size_t>(m_case)].lift) * b.rest);
    if (m_how.side) {
        camera.position = m_eye;
        camera.lookAt(m_look);
        camera.fovY = math::radians(38.0f);
    } else {
        camera.position = c.eye;
        camera.rotation = c.rotation();
        camera.fovY = math::radians(c.fov);
        p.cameraDistance = glm::length(c.eye - c.pivot);
        p.fadeDistance = m_tuning.camera.fadeDistance;
    }
    m_player.pose(p, 1.0f / 60.0f);
    m_parts.pose(m_player, m_sim->loadout());
    if (m_settle == 0 && !m_done && m_frames++ % m_how.every) return;
    if (m_how.every > 1 && m_settle > 8) return;
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha);
    if (m_done || m_settle > 0) return;
    char name[32];
    std::snprintf(name, sizeof(name), "/%05d.png", m_pictures++);
    renderer.requestCapture(m_folder + name);
}

void OpeningReel::renderOverlay(Renderer& renderer) {
    char line[80];
    std::snprintf(line, sizeof(line), "%4.2f s  %s", static_cast<double>(m_step) / 60.0, kParts[m_part < std::size(kParts) ? m_part : 0].name);
    Overlay2D& o = renderer.overlay();
    const float scale = std::max(std::round(static_cast<float>(app().window().height()) / 270.0f), 1.0f);
    const vec2 size = o.measureText(line, scale), at(8.0f * scale, static_cast<float>(app().window().height()) - size.y - 8.0f * scale);
    o.rect(at - vec2(4.0f * scale), size + vec2(8.0f * scale, 6.0f * scale), {0, 0, 0, 0.6f});
    o.text(at, line, vec4(1.0f), scale);
}

} // namespace wl
