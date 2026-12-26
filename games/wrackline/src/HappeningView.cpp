#include "HappeningView.h"
#include "RaidGame.h"
#include <cmath>

namespace wl {

namespace {
constexpr const char* kBox = "cargo_box";
constexpr u32 kSteel = 0x3a4145, kRope = 0x23272a, kAmber = 0xd98a24, kWood = 0x5b4a38;
constexpr float kSling = 2.4f; // m from the lid to the rope
constexpr float kDeck = 0.14f; // m from the ground to the floor of what is on the sled

void visible(World& world, Entity e, bool on) {
    if (MeshRenderer* m = world.tryGet<MeshRenderer>(e)) m->visible = on;
    for (const Entity c : world.children(e)) visible(world, c, on);
}
// How a load hangs whose sling at the corner +X -Z has parted.
quat tilted() { return glm::angleAxis(0.30f, glm::normalize(glm::cross(vec3(1, 0, -1), vec3(0, -1, 0)))); }
} // namespace

HappeningView::Load HappeningView::made() {
    Load l;
    l.root = m_world->create(Transform{}, "Load");
    return l;
}

Entity HappeningView::piece(Load& l, const vec3& at, const vec3& size, u32 colour, const quat& turn) {
    const Entity e = m_world->create(Transform{at, turn, size});
    m_world->setParent(e, l.root, false);
    Material m;
    m.color = color::hex(colour, 1.0f);
    m.roughness = colour == kSteel ? 0.45f : 0.75f;
    m.metallic = colour == kSteel ? 0.6f : 0.0f;
    m_world->add<MeshRenderer>(e, m_art->cube, m);
    return e;
}

void HappeningView::beam(Load& l, const vec3& from, const vec3& to, float thick, u32 colour) {
    const vec3 d = to - from;
    piece(l, 0.5f * (from + to), {thick, glm::length(d), thick}, colour, glm::rotation(math::kUp, glm::normalize(d)));
}

void HappeningView::box(Load& l, const Container& kind) {
    l.view.build(*m_world, *m_art, kind, l.root);
    l.view.dress(*m_world, kind, 0.0f, true);
}

// Posts and rails along its edges, an eye at each upper corner, and an amber belt that you know it by from far away.
void HappeningView::frame(Load& l, const vec3& s) {
    constexpr float t = 0.08f;
    const float x = 0.5f * s.x + 0.01f, z = 0.5f * s.z + 0.01f;
    for (const float a : {-1.0f, 1.0f}) {
        for (const float b : {-1.0f, 1.0f}) {
            piece(l, {a * x, 0.5f * s.y, b * z}, {t, s.y + 0.04f, t}, kSteel);
            piece(l, {a * x, s.y + 0.06f, b * z}, {0.14f, 0.10f, 0.14f}, kAmber);
        }
        for (const float y : {0.04f, s.y}) {
            piece(l, {0.0f, y, a * z}, {s.x, t, t}, kSteel);
            piece(l, {a * x, y, 0.0f}, {t, t, s.z}, kSteel);
        }
        // The belts go over the lid and down its back, so its door is free.
        const float at = a * 0.34f * s.x;
        piece(l, {at, s.y + 0.035f, 0.0f}, {0.10f, 0.05f, s.z}, kAmber);
        piece(l, {at, 0.5f * s.y, z + 0.02f}, {0.10f, s.y, 0.06f}, kAmber);
        piece(l, {at, 0.5f * s.y, -z - 0.02f}, {0.10f, s.y, 0.06f}, kAmber);
    }
}

void HappeningView::build(World& world, const Art& art, const LootData& data) {
    m_world = &world;
    m_art = &art;
    const auto kind = std::find_if(data.containers.begin(), data.containers.end(), [](const Container& c) { return c.id == kBox; });
    if (!art.cube || kind == data.containers.end()) return void(m_world = nullptr);
    const vec3 s = kind->size;

    m_falls = made();
    box(m_falls, *kind);
    frame(m_falls, s);
    m_hangs = s.y + kSling + 0.25f;
    m_middle = 0.5f * s.y;
    // Three slings of four hold it, so that the corner of the fourth hangs low.
    m_slings = made();
    const vec3 hook(0.0f, s.y + kSling, 0.0f), middle(0.0f, m_middle, 0.0f);
    const auto corner = [&](float x, float z) { return middle + tilted() * vec3(0.5f * s.x * x, 0.5f * s.y + 0.08f, 0.5f * s.z * z); };
    for (const vec2 c : {vec2(-1, -1), vec2(-1, 1), vec2(1, 1)}) beam(m_slings, corner(c.x, c.y), hook, 0.04f, kRope);
    // Half of that hangs from the hook, half from its corner.
    beam(m_slings, hook, hook + vec3(0.10f, -0.75f, -0.12f), 0.04f, kRope);
    beam(m_slings, hook + vec3(0.10f, -0.75f, -0.12f), hook + vec3(0.34f, -1.25f, -0.10f), 0.04f, kRope);
    const vec3 low = corner(1.0f, -1.0f), out = low + vec3(0.16f, -0.35f, -0.16f);
    beam(m_slings, low, out, 0.04f, kRope);
    beam(m_slings, out, out + vec3(0.05f, -1.25f, -0.04f), 0.04f, kRope);
    piece(m_slings, hook + vec3(0.0f, 0.02f, 0.0f), {0.30f, 0.12f, 0.30f}, kAmber);
    piece(m_slings, hook + vec3(0.0f, 0.18f, 0.0f), {0.10f, 0.30f, 0.34f}, kSteel); // the clip round the cable, which goes along z
    show(m_slings, false);
    show(m_falls, false);

    m_rides = made();
    box(m_rides, *kind);
    frame(m_rides, s);
    show(m_rides, false);

    // Two runners beside the box, bent up in front, and planks between them.
    m_sled = made();
    const float side = 0.5f * s.z + 0.16f, front = -0.5f * s.x - 0.30f, back = 0.5f * s.x + 0.25f;
    for (const float x : {-side, side}) {
        beam(m_sled, {x, 0.07f, back}, {x, 0.07f, front}, 0.13f, kSteel);
        beam(m_sled, {x, 0.05f, front + 0.03f}, {x, 0.42f, front - 0.42f}, 0.12f, kSteel);
        for (const float z : {-0.5f * s.x, 0.5f * s.x}) beam(m_sled, {x, 0.08f, z}, {x, 0.55f, z}, 0.08f, kSteel);
    }
    beam(m_sled, {-side, 0.40f, front - 0.40f}, {side, 0.40f, front - 0.40f}, 0.09f, kSteel);
    for (const float z : {front + 0.10f, back - 0.10f}) piece(m_sled, {0.0f, 0.13f, z}, {2.0f * side, 0.05f, 0.18f}, kWood);
    show(m_sled, false);

    m_bar = made(); // one metre long, along -Z
    piece(m_bar, {0.0f, 0.0f, -0.5f}, {0.09f, 0.09f, 1.0f}, kSteel);
    show(m_bar, false);

    for (Load& l : m_down) {
        l = made();
        frame(l, s);
        // What is left of its slings lies over it and beside it, and a lamp stands on it, so that you find it in the fog.
        const float x = 0.5f * s.x, z = 0.5f * s.z, y = s.y + 0.09f;
        beam(l, {-x, y, z}, {-0.30f, y + 0.01f, 0.05f}, 0.04f, kRope);
        beam(l, {-0.30f, y + 0.01f, 0.05f}, {0.25f, y, -0.20f}, 0.04f, kRope);
        beam(l, {-x, y, -z}, {-x - 0.12f, 0.30f, -z - 0.05f}, 0.04f, kRope);
        beam(l, {-x - 0.12f, 0.30f, -z - 0.05f}, {-x - 0.95f, 0.03f, -z - 0.35f}, 0.04f, kRope);
        beam(l, {-x - 0.95f, 0.03f, -z - 0.35f}, {-x - 1.35f, 0.02f, 0.15f}, 0.04f, kRope);
        piece(l, {0.5f, s.y + 0.12f, 0.25f}, {0.16f, 0.14f, 0.16f}, kSteel);
        l.lamp = piece(l, {0.5f, s.y + 0.25f, 0.25f}, {0.12f, 0.12f, 0.12f}, kAmber);
        Material& m = m_world->get<MeshRenderer>(l.lamp).material;
        m.unlit = true, m.castShadows = false;
        PointLightComponent light;
        light.enabled = false;
        light.color = vec3(1.0f, 0.55f, 0.15f);
        light.intensity = 0.0f;
        light.radius = 7.0f;
        light.offset = vec3(0.0f, 0.3f, 0.0f);
        light.castShadows = false;
        m_world->add<PointLightComponent>(l.lamp, light);
        show(l, false);
    }
}

void HappeningView::show(Load& l, bool on) {
    if (l.shown == on) return;
    l.shown = on;
    visible(*m_world, l.root, on);
    l.view.light(*m_world, on);
    if (!on && l.lamp != kNullEntity) m_world->get<PointLightComponent>(l.lamp).enabled = false;
}

void HappeningView::put(Load& l, const Transform& to, bool jump) {
    if (jump || !l.shown) m_world->setTransformImmediate(l.root, to);
    else m_world->get<Transform>(l.root) = to;
    show(l, true);
}

void HappeningView::place(const RaidGame& game, bool jump) {
    if (!m_world) return;
    const Happenings& now = game.happenings();
    if (const auto f = now.falling()) {
        // Loose already, so it swings; once it has let go it tips a little on its way down.
        const float t = game.raid() ? static_cast<float>(std::fmod(game.raid()->seconds(), 1000.0)) : 0.0f, down = f->share;
        // In the last seconds it goes from side to side harder and harder.
        const float up = 1.0f - down, wild = up * (0.045f + 0.10f * f->soon);
        const quat turn = glm::angleAxis(f->yaw + 0.10f * std::sin(0.45f * t), math::kUp) * glm::angleAxis(wild * std::sin(1.75f * t), vec3(1, 0, 0)) * glm::angleAxis(0.5f * wild * std::sin(2.3f * t + 1.0f), vec3(0, 0, 1));
        const vec3 hangs = f->rope - turn * vec3(0.0f, m_hangs, 0.0f), at = glm::mix(hangs, f->at, down); // from the cable, so its clip stays there
        put(m_slings, Transform{at, turn}, jump);
        const quat leans = glm::slerp(tilted(), quat(1, 0, 0, 0), down * down); // it comes down flat
        const vec3 middle(0.0f, m_middle, 0.0f);
        put(m_falls, Transform{at + turn * (middle - leans * middle), turn * leans}, jump);
        m_fell = f->at, m_fellAt = game.raid() ? game.raid()->seconds() : 0.0, m_yaw = f->yaw;
    } else {
        // Its slings come down on top of it and to one side.
        show(m_falls, false);
        const float since = game.raid() ? static_cast<float>(game.raid()->seconds() - m_fellAt) : 1.0f, gone = since / 0.42f;
        if (since < 0.0f || gone >= 1.0f) show(m_slings, false);
        else {
            const float left = 1.0f - gone * gone, lid = 2.0f * m_middle;
            put(m_slings, Transform{m_fell + vec3(0.0f, lid * (1.0f - left), 0.0f), glm::angleAxis(m_yaw, math::kUp) * glm::angleAxis(0.35f * gone, vec3(0, 0, 1)), vec3(1.0f, left, 1.0f)}, jump);
        }
    }

    if (const auto s = now.sled()) {
        const RaidLand& land = game.ground();
        const vec3 ahead = yawForward(s->yaw), right = yawRight(s->yaw);
        const auto high = [&](const vec3& p) { return land.height(p.x, p.z); };
        // It lies on the ground at both ends and on both sides.
        const float f = high(s->at + ahead), b = high(s->at - ahead), l = high(s->at - right * 0.75f), r = high(s->at + right * 0.75f);
        const quat turn = glm::angleAxis(s->yaw, math::kUp) * glm::angleAxis(std::atan2(f - b, 2.0f), vec3(1, 0, 0)) * glm::angleAxis(std::atan2(r - l, 1.5f), vec3(0, 0, 1));
        const vec3 at(s->at.x, s->parked ? s->at.y : 0.25f * (f + b + l + r), s->at.z);
        put(m_sled, Transform{at, turn}, jump);
        if (s->parked) show(m_rides, false), show(m_bar, false);
        else {
            put(m_rides, Transform{at + turn * vec3(0.0f, kDeck, 0.0f), turn * glm::angleAxis(-0.5f * math::kPi, math::kUp)}, jump);
            const vec3 from = at + turn * vec3(0.0f, 0.40f, -1.75f), to = s->hitch + vec3(0.0f, 0.62f, 0.0f), d = to - from;
            if (const float far = glm::length(d); far > 0.05f) put(m_bar, Transform{from, math::lookRotation(d, math::kUp), vec3(1.0f, 1.0f, far)}, jump);
        }
    } else show(m_sled, false), show(m_rides, false), show(m_bar, false);

    size_t down = 0;
    const float clock = game.raid() ? static_cast<float>(std::fmod(game.raid()->seconds(), 1.6)) : 0.0f;
    const float glow = glm::smoothstep(0.0f, 0.15f, clock) * (1.0f - glm::smoothstep(0.35f, 0.75f, clock));
    for (const Loot::Case& c : game.loot().cases())
        if (c.site == Happenings::kLoadSite && down < m_down.size()) {
            Load& l = m_down[down++];
            put(l, Transform{c.spot.position, glm::angleAxis(c.spot.yaw, math::kUp)}, jump);
            const float lit = c.sealed ? glow : 0.0f; // out once it has been opened
            m_world->get<MeshRenderer>(l.lamp).material.color = vec4(math::lerp(vec3(0.16f, 0.09f, 0.03f), vec3(1.6f, 0.85f, 0.22f), lit), 1.0f);
            auto& light = m_world->get<PointLightComponent>(l.lamp);
            light.intensity = 2.2f * lit;
            light.enabled = lit > 0.0f;
        }
    for (; down < m_down.size(); ++down) show(m_down[down], false);
}

} // namespace wl
