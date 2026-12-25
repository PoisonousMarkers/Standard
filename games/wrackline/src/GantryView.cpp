#include "GantryView.h"
#include "Gantry.h"
#include "ThreatFx.h"

namespace wl {

namespace {
const vec3 kSear = color::hex(0xff5a2a); // between the red and the white of it
constexpr float kMouthRadius = 1.16f, kMouthDown = 0.12f; // m: it fills what the claws of the model leave free, under its muzzle
constexpr int kRuns = 8;        // pictures of the beam that follow each other
constexpr float kCools = 3.5f;  // s the ground goes on glowing after the beam
constexpr float kRunRate = 48.0f; // of them a second

ParticleEmitter steam() { // where it burns
    ParticleEmitter e = ParticleEmitter::preset("smoke");
    e.autoPlay = e.prewarm = false;
    e.texture = "fx/fx_gas_smoke.png";
    e.gas = e.blendFrames = e.mirror = true;
    e.flipbookColumns = e.flipbookRows = 8;
    e.lit = 1.0f;
    e.wind = {0.55f, 0.0f, 0.22f};
    e.rate = 26.0f;
    e.maxParticles = 80;
    e.lifetime = {1.2f, 2.8f};
    e.speed = {0.8f, 2.4f};
    e.radius = 1.9f;
    e.angle = 25.0f;
    e.drag = 1.2f;
    e.size = {1.1f, 1.9f};
    e.sizeOverLife = FloatCurve{{0.0f, 0.5f}, {1.0f, 2.6f}};
    e.softness = 0.4f;
    e.colorOverLife = ColorGradient{{0.0f, vec4(0.62f, 0.60f, 0.58f, 0.0f)}, {0.10f, vec4(0.62f, 0.60f, 0.58f, 0.62f)}, {0.5f, vec4(0.55f, 0.54f, 0.54f, 0.35f)}, {1.0f, vec4(0.55f, 0.55f, 0.55f, 0.0f)}};
    return e;
}

ParticleEmitter spatter() { // what it throws off the ground
    ParticleEmitter e = ParticleEmitter::preset("sparks");
    e.autoPlay = e.prewarm = false;
    e.burstCount = 0;
    e.rate = 170.0f;
    e.maxParticles = 260;
    e.lifetime = {0.35f, 0.95f};
    e.angle = 68.0f;
    e.speed = {3.0f, 9.5f};
    e.size = {0.02f, 0.045f};
    e.intensity = 9.0f;
    return e;
}
} // namespace

struct GantryView::Impl {
    World* world = nullptr;
    // Scar: what glows on after the beam. Floor: what burns.
    // Core, sheath and haze: the beam from the inside out.
    Entity mouth = kNullEntity, scar = kNullEntity, floor = kNullEntity, core = kNullEntity, sheath = kNullEntity, haze = kNullEntity, light = kNullEntity, smoke = kNullEntity,
           sparks = kNullEntity;
    std::array<MeshRef, kRuns> runs;
    float clock = 0.0f, glows = 0.0f; // glows: 1 while it burns, then down to nothing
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
        for (const Entity e : {floor, core, sheath, haze}) show(e, false);
        world->get<PointLightComponent>(light).enabled = false;
        burn(false);
    }
    void burn(bool on) {
        if (on == burning) return;
        for (const Entity e : {smoke, sparks}) on ? world->get<ParticleEmitter>(e).play() : world->get<ParticleEmitter>(e).stop();
        burning = on;
    }
};

void GantryView::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    const auto mesh = [&](const MeshData& d) { return art.make ? art.make(d) : nullptr; };
    const MeshRef flat = mesh(threatDecal());
    for (int i = 0; i < kRuns; ++i) b.runs[static_cast<size_t>(i)] = mesh(threatSheets(1.3f, -static_cast<float>(i) / kRuns));
    Material blades;
    blades.albedo = art.beamMouth;
    blades.emissiveMap = art.beamMouthGlow;
    blades.metallic = 0.5f;
    blades.roughness = 0.45f;
    blades.castShadows = false;
    b.mouth = b.thing(mesh(threatMouth(64)), blades);
    b.scar = b.thing(flat, threatPaint(art.beamGround, kSear, 1.0f));
    b.floor = b.thing(flat, threatPaint(art.beamGround, kSear, 1.0f));
    b.haze = b.thing(b.runs[0], threatPaint(art.beam, kThreat, 1.2f));
    b.sheath = b.thing(b.runs[0], threatPaint(art.beam, kSear, 5.0f));
    Material hot = threatPaint(nullptr, kThreatHot, 26.0f);
    hot.color = vec4(0, 0, 0, 1);
    b.core = b.thing(art.cylinder, hot);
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
    b.sparks = world.create(Transform{});
    world.add<NoInterpolation>(b.sparks);
    world.add<ParticleEmitter>(b.sparks, spatter());
}

void GantryView::clear() {
    if (!m) return;
    m->hide();
    m->show(m->mouth, false);
    m->show(m->scar, false);
    m->glows = 0.0f;
    for (const Entity e : {m->smoke, m->sparks}) m->world->get<ParticleEmitter>(e).stop(true);
}

void GantryView::draw(Sim& sim, float dt) {
    const Gantry* g = nullptr; // there is one in a raid
    for (const auto& r : sim.robots())
        if (r->gantry() && !r->dead()) g = r->gantry();
    draw(g, sim.context(), dt);
}

void GantryView::draw(const Gantry* g, RobotContext& c, float dt) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    const GantryTuning& t = c.tuning->gantry;
    b.show(b.mouth, g != nullptr);
    if (g) {
        // The mouth of its beam: barely alight until it burns. Its blades turn before that.
        const float fills = g->stage() == Gantry::Stage::Ring ? math::saturate(g->stageTime() / std::max(t.ringWarning, 0.01f)) : 0.0f;
        if (auto* mr = world.tryGet<MeshRenderer>(b.mouth)) {
            mr->material.emissive = g->burns() ? kSear : kThreat;
            mr->material.emissiveIntensity = g->burns() ? 16.0f : 0.9f;
        }
        const mat4 mount = g->mouth(world);
        world.get<Transform>(b.mouth) = Transform{vec3(mount[3]) - vec3(mount[1]) * kMouthDown, glm::normalize(glm::quat_cast(mat3(mount)) * glm::angleAxis(1.3f * fills, math::kUp)), vec3(kMouthRadius, 1.0f, kMouthRadius)};
    }
    if (!g || !g->burns()) { // the ground cools: from the red of the beam to dark
        b.glows = std::max(b.glows - dt / kCools, 0.0f);
        b.show(b.scar, b.glows > 0.0f, 3.0f * b.glows * b.glows);
        if (auto* mr = world.tryGet<MeshRenderer>(b.scar)) {
            mr->material.emissive = glm::mix(kThreat, kSear, b.glows);
            mr->material.color.a = 0.9f * std::sqrt(b.glows);
        }
    }
    if (!g || !g->burns()) { // where it will stand nothing says
        b.hide();
        return;
    }
    b.clock += dt;
    const float radius = 0.5f * t.ring;
    // It lies on the slope, not in it.
    const vec3 at = g->ring();
    const auto rise = [&](const vec3& way) { return (c.groundAt(at + way, at.y) - c.groundAt(at - way, at.y)) / (2.0f * glm::length(way)); };
    const vec3 slope = glm::normalize(vec3(-rise({1.5f, 0, 0}), 1.0f, -rise({0, 0, 1.5f})));
    const quat lies = at.y > c.water() + 0.01f && slope.y > 0.8f ? glm::rotation(math::kUp, slope) : quat(1, 0, 0, 0);
    // Two beats that never meet: it boils, and doesn't tick.
    const float boil = 0.5f + 0.27f * std::sin(b.clock * 47.0f) + 0.23f * std::sin(b.clock * 29.3f + 1.3f);
    world.get<Transform>(b.floor) = Transform{at + vec3(0, 0.045f, 0), lies, vec3(radius, 1.0f, radius)};
    b.show(b.floor, true, 5.0f + 1.5f * boil);
    if (auto* mr = world.tryGet<MeshRenderer>(b.floor)) mr->material.color.a = 0.95f;
    b.show(b.core, true, 20.0f + 14.0f * boil);
    b.show(b.sheath, true, 5.0f + 4.0f * boil);
    b.show(b.haze, true, 1.5f + 0.8f * boil);
    PointLightComponent& light = world.get<PointLightComponent>(b.light);
    light.enabled = true;
    light.intensity = 50.0f + 40.0f * boil;
    world.get<Transform>(b.light).position = at + vec3(0, 1.0f, 0);
    b.burn(true);
    // From the muzzle to the ring, or to what stops it: a white-hot thread in a sheath that runs down it, and haze.
    const vec3 from = g->muzzle(world), to = g->beamEnd(), way = to - from;
    const float length = std::max(glm::length(way), 0.1f);
    const quat along = glm::rotation(math::kUp, -way / length);
    const auto down = [&](Entity e, float wide, float turn) { world.get<Transform>(e) = Transform{0.5f * (from + to), along * glm::angleAxis(turn, math::kUp), vec3(wide, length, wide)}; };
    const int run = static_cast<int>(b.clock * kRunRate) % kRuns;
    if (auto* mr = world.tryGet<MeshRenderer>(b.sheath)) mr->mesh = b.runs[static_cast<size_t>(run)];
    if (auto* mr = world.tryGet<MeshRenderer>(b.haze)) mr->mesh = b.runs[static_cast<size_t>(kRuns - 1 - run)];
    down(b.core, 0.27f + 0.12f * boil, 0.0f);
    down(b.sheath, 1.75f + 0.35f * boil, b.clock * 2.1f);
    down(b.haze, 1.25f * radius, -b.clock * 0.7f);
    b.glows = 1.0f;
    world.get<Transform>(b.scar) = Transform{to + vec3(0, 0.04f, 0), lies, vec3(0.62f * radius, 1.0f, 0.62f * radius)};
    for (const Entity e : {b.smoke, b.sparks}) world.get<Transform>(e).position = to + vec3(0, 0.1f, 0);
}

} // namespace wl
