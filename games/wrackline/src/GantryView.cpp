#include "GantryView.h"
#include "Gantry.h"

namespace wl {

namespace {
const vec3 kThreat = color::hex(0xff2413), kHot = color::hex(0xffd9c4);

// Flat and one metre in radius, seen from both sides. inside 0: a disc.
MeshData flatRing(int sides, float inside) {
    MeshData m;
    for (int i = 0; i <= sides; ++i) {
        const float a = math::kTau * static_cast<float>(i) / static_cast<float>(sides);
        const vec3 d(std::cos(a), 0.0f, std::sin(a));
        m.vertices.push_back({d * inside, math::kUp, {0, 0}});
        m.vertices.push_back({d, math::kUp, {1, 0}});
    }
    for (u32 i = 0; i < static_cast<u32>(sides); ++i)
        for (const u32 k : {0u, 1u, 3u, 0u, 3u, 2u, 0u, 3u, 1u, 0u, 2u, 3u}) m.indices.push_back(i * 2 + k);
    return m;
}

ParticleEmitter steam() { // where it burns
    ParticleEmitter e = ParticleEmitter::preset("smoke");
    e.autoPlay = e.prewarm = false;
    e.rate = 45.0f;
    e.maxParticles = 160;
    e.lifetime = {0.8f, 1.8f};
    e.speed = {0.8f, 2.4f};
    e.radius = 1.9f;
    e.angle = 25.0f;
    e.drag = 1.2f;
    e.size = {0.5f, 0.9f};
    e.sizeOverLife = FloatCurve{{0.0f, 0.6f}, {1.0f, 2.4f}};
    e.softness = 0.4f;
    e.colorOverLife = ColorGradient{{0.0f, vec4(0.95f, 0.70f, 0.62f, 0.0f)}, {0.12f, vec4(0.90f, 0.72f, 0.66f, 0.30f)}, {1.0f, vec4(0.72f, 0.72f, 0.72f, 0.0f)}};
    return e;
}
} // namespace

struct GantryView::Impl {
    World* world = nullptr;
    // Ring: its edge. Closing: shrinks from the edge to the middle while it only warns. Floor: what burns.
    Entity ring = kNullEntity, closing = kNullEntity, floor = kNullEntity, core = kNullEntity, glow = kNullEntity, light = kNullEntity, smoke = kNullEntity;
    float clock = 0.0f;
    bool burning = false;

    Entity thing(const MeshRef& mesh, const Material& material) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, material).visible = false;
        return e;
    }
    void show(Entity e, bool on, float power = -1.0f) {
        auto* mr = world->tryGet<MeshRenderer>(e);
        if (!mr) return;
        mr->visible = on;
        if (power >= 0.0f) mr->material.emissiveIntensity = power;
    }
    void hide() {
        for (const Entity e : {ring, closing, floor, core, glow}) show(e, false);
        world->get<PointLightComponent>(light).enabled = false;
        if (burning) world->get<ParticleEmitter>(smoke).stop();
        burning = false;
    }
};

void GantryView::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    Material red;
    red.color = vec4(0.0f, 0.0f, 0.0f, 1.0f);
    red.unlit = true;
    red.castShadows = false;
    red.emissive = kThreat;
    red.emissiveIntensity = 7.0f;
    Material thin = red; // you can see the ground, and yourself, through it
    thin.color = vec4(0.30f, 0.02f, 0.01f, 0.30f);
    thin.emissiveIntensity = 1.0f;
    Material hot = red;
    hot.emissive = kHot;
    const auto mesh = [&](const MeshData& d) { return art.make ? art.make(d) : nullptr; };
    b.ring = b.thing(mesh(flatRing(96, 0.95f)), red);
    b.closing = b.thing(mesh(flatRing(96, 0.975f)), red);
    b.floor = b.thing(mesh(flatRing(64, 0.0f)), thin);
    b.core = b.thing(art.cylinder, hot);
    b.glow = b.thing(art.cone ? art.cone : art.cylinder, thin); // as wide as the ring at the ground
    b.light = world.create(Transform{});
    world.add<NoInterpolation>(b.light);
    PointLightComponent light;
    light.color = kThreat;
    light.radius = 14.0f;
    light.enabled = light.castShadows = false;
    world.add<PointLightComponent>(b.light, light);
    b.smoke = world.create(Transform{});
    world.add<NoInterpolation>(b.smoke);
    world.add<ParticleEmitter>(b.smoke, steam());
}

void GantryView::clear() {
    if (!m) return;
    m->hide();
    m->world->get<ParticleEmitter>(m->smoke).stop(true);
}

void GantryView::draw(Sim& sim, float dt) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    const Gantry* g = nullptr; // there is one in a raid
    for (const auto& r : sim.robots())
        if (r->gantry() && !r->dead() && r->gantry()->ringLit()) g = r->gantry();
    if (!g) {
        b.hide();
        return;
    }
    b.clock += dt;
    const GantryTuning& t = sim.tuning().gantry;
    const float radius = 0.5f * t.ring, left = g->burns() ? 0.0f : 1.0f - math::saturate(g->stageTime() / std::max(t.ringWarning, 0.01f));
    // It lies on the slope, not in it.
    RobotContext& c = sim.context();
    const vec3 at = g->ring();
    const auto rise = [&](const vec3& way) { return (c.groundAt(at + way, at.y) - c.groundAt(at - way, at.y)) / (2.0f * glm::length(way)); };
    const vec3 slope = glm::normalize(vec3(-rise({1.5f, 0, 0}), 1.0f, -rise({0, 0, 1.5f})));
    const quat lies = at.y > c.water() + 0.01f && slope.y > 0.8f ? glm::rotation(math::kUp, slope) : quat(1, 0, 0, 0);
    const auto flat = [&](Entity e, float up, float across) { world.get<Transform>(e) = Transform{at + vec3(0, up, 0), lies, vec3(across, 1.0f, across)}; };
    const float beat = 0.5f + 0.5f * std::sin(b.clock * (g->burns() ? 40.0f : 14.0f));
    flat(b.ring, 0.05f, radius);
    b.show(b.ring, true, g->burns() ? 14.0f : 7.0f + 4.0f * beat);
    flat(b.closing, 0.055f, std::max(radius * left, 0.02f));
    b.show(b.closing, left > 0.0f, 12.0f);
    flat(b.floor, 0.045f, radius);
    b.show(b.floor, true, g->burns() ? 2.2f + 0.5f * beat : 0.5f + 1.0f * (1.0f - left));

    const bool burns = g->burns();
    b.show(b.core, burns, 24.0f + 6.0f * beat);
    b.show(b.glow, burns, 1.5f + 0.4f * beat);
    PointLightComponent& light = world.get<PointLightComponent>(b.light);
    light.enabled = true;
    light.intensity = burns ? 60.0f + 15.0f * beat : 6.0f + 10.0f * (1.0f - left);
    world.get<Transform>(b.light).position = at + vec3(0, 1.0f, 0);
    if (!burns) {
        if (b.burning) world.get<ParticleEmitter>(b.smoke).stop();
        b.burning = false;
        return;
    }
    // From the muzzle to the ring, or to what stops it: a hot core, and a cone as wide as what it burns.
    const vec3 from = g->muzzle(world), to = g->beamEnd(), way = to - from;
    const float length = std::max(glm::length(way), 0.1f), whole = std::max(glm::length(at - from), 0.1f), wide = 2.0f * radius * math::saturate(length / whole);
    const quat along = glm::rotation(math::kUp, -way / length);
    world.get<Transform>(b.core) = Transform{0.5f * (from + to), along, vec3(0.45f + 0.10f * beat, length, 0.45f + 0.10f * beat)};
    world.get<Transform>(b.glow) = Transform{0.5f * (from + to), along, vec3(wide, length, wide)};
    world.get<Transform>(b.smoke).position = to + vec3(0, 0.1f, 0);
    if (!b.burning) world.get<ParticleEmitter>(b.smoke).play();
    b.burning = true;
}

} // namespace wl
