#include "GadgetView.h"
#include "Effects.h" // ringMesh
#include "Props.h"
#include <algorithm>

namespace wl {

namespace {

const vec3 kAmberGlow = color::hex(0xffa326), kPale = color::hex(0xf2f4f5), kBrass = color::hex(0xc8963c), kDark = color::hex(0x26292b), kCloth = color::hex(0xe9e4d4);
constexpr float kFogFades = 1.5f; // s after the cloud is gone
constexpr int kDots = 40;
constexpr float kTicks[] = {0.0f, 0.3f, 0.55f, 0.75f, 0.875f, 0.95f}; // of the fuse: when Gadgets.cpp has the charge beep

quat upTo(const vec3& normal) {
    const vec3 n = glm::length(normal) > 1e-4f ? glm::normalize(normal) : math::kUp;
    if (n.y < -0.9999f) return glm::angleAxis(math::kPi, math::kRight);
    return glm::normalize(glm::rotation(math::kUp, n));
}

// The puffs of one cloud, in a ball of radius 1: the cloud's own size stretches it. They come and go all
// the time, so it seems to roll, but there are always the same number of them.
ParticleEmitter makeFog(int seed) {
    ParticleEmitter e = ParticleEmitter::preset("smoke");
    constexpr float kAlive = 170.0f; // half of them are under the ground and never drawn
    e.space = ParticleSpace::Local;
    e.shape = EmitterShape::Sphere;
    e.radius = 0.93f;
    e.speed = {0.0f, 0.02f};
    e.gravity = 0.0f;
    e.drag = 0.0f;
    e.lifetime = {4.0f, 6.5f};
    e.rate = kAlive / 5.25f;
    e.maxParticles = 220;
    e.duration = 7.0f; // and as long to fill it before it is first drawn
    e.prewarm = true;
    e.size = {0.62f, 1.05f};
    e.sizeOverLife = FloatCurve{};
    e.angularVelocity = {-9.0f, 9.0f};
    e.mirror = e.blendFrames = true;
    e.flipbookColumns = e.flipbookRows = 8; // the simulated smoke that Effects.cpp has
    e.gas = true;
    e.colorOverLife = ColorGradient{{0.0f, vec4(0.90f, 0.90f, 0.89f, 0.0f)}, {0.2f, vec4(0.90f, 0.90f, 0.89f, 1.0f)}, {0.75f, vec4(0.90f, 0.90f, 0.89f, 1.0f)}, {1.0f, vec4(0.90f, 0.90f, 0.89f, 0.0f)}};
    e.softness = 0.7f;
    e.lit = 1.0f;
    e.intensity = 1.15f; // pale: it must not pass for a wall
    e.seed = seed;
    return e;
}

} // namespace

struct GadgetView::Impl {
    // One of them, built from parts that are put in place every frame.
    struct Model {
        std::vector<Entity> parts;
        std::vector<Transform> rest;
        size_t lamp = 0;
        Entity light = kNullEntity;
        int id = 0;          // of the one it shows
        float turned = 0.0f; // radians, over and over in the air
    };
    struct Fog {
        Cloud cloud;
        ParticleEmitter puffs;
        float gone = -1.0f; // s since the cloud ended; below 0: it is there
        bool seen = false;
    };
    World* world = nullptr;
    PhysicsWorld* physics = nullptr;
    Art art;
    MeshRef dome;
    std::array<std::vector<Model>, kGadgetCount> models;
    std::vector<Entity> dots;
    Entity landing = kNullEntity, wide = kNullEntity, stick = kNullEntity, middle = kNullEntity;
    std::vector<Fog> fogs;
    TextureRef puff;
    int seed = 1;

    void show(Entity e, bool on) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->visible = on;
    }
    void put(Entity e, const vec3& at, const quat& turn, const vec3& scale) {
        world->get<Transform>(e) = Transform{at, turn, scale};
        show(e, true);
    }
    Entity thing(const MeshRef& mesh, const Material& look) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, look).visible = false;
        return e;
    }
    static Material glowing(const vec3& colour, float power) {
        Material m;
        m.color = vec4(0.0f, 0.0f, 0.0f, 1.0f);
        m.unlit = true;
        m.castShadows = false;
        m.emissive = colour;
        m.emissiveIntensity = power;
        return m;
    }

    Model make(Gadget kind) {
        Model m;
        const auto part = [&](const MeshRef& mesh, const vec3& at, const vec3& size, const vec3& colour, float metallic, float roughness) {
            Material look;
            look.color = vec4(colour, 1.0f);
            look.metallic = metallic;
            look.roughness = roughness;
            m.parts.push_back(thing(mesh, look));
            m.rest.push_back(Transform{at, quat(1, 0, 0, 0), size});
        };
        const auto lamp = [&](const MeshRef& mesh, const vec3& at, const vec3& size) {
            m.lamp = m.parts.size();
            m.parts.push_back(thing(mesh, glowing(kAmberGlow, 0.0f)));
            m.rest.push_back(Transform{at, quat(1, 0, 0, 0), size});
        };
        // Up is away from what it lies on, and it touches that at 0.
        constexpr const char* kModels[kGadgetCount] = {"gadget_decoy_bell", "gadget_fog_pot", "gadget_limpet_charge", "item_rocket_motor", "item_pulse_emitter", "item_tinned_food"};
        const Prop* model = art.props ? art.props->find(kModels[static_cast<size_t>(kind)]) : nullptr;
        if (model)
            for (const PropPart& p : model->parts) {
                if (p.name == "lamp") lamp(p.mesh, vec3(p.rest[3]), vec3(1.0f));
                else m.parts.push_back(thing(p.mesh, p.material)), m.rest.push_back(Transform{vec3(p.rest[3])});
            }
        else switch (kind) {
        case Gadget::DecoyBell:
            part(art.cylinder, {0, 0.025f, 0}, {0.26f, 0.05f, 0.26f}, kDark, 0.3f, 0.6f);
            lamp(art.cylinder, {0, 0.06f, 0}, {0.235f, 0.024f, 0.235f}); // a band all round: seen from everywhere
            part(art.cylinder, {0, 0.085f, 0}, {0.25f, 0.03f, 0.25f}, kBrass, 0.75f, 0.32f);
            part(dome, {0, 0.15f, 0}, {0.22f, 0.11f, 0.22f}, kBrass, 0.75f, 0.32f);
            part(art.sphere, {0, 0.20f, 0}, {0.15f, 0.10f, 0.15f}, kBrass, 0.75f, 0.32f);
            part(art.cylinder, {0, 0.265f, 0}, {0.045f, 0.05f, 0.045f}, kDark, 0.3f, 0.6f);
            break;
        case Gadget::FogPot:
            part(art.cylinder, {0, 0.09f, 0}, {0.22f, 0.18f, 0.22f}, kDark, 0.35f, 0.55f);
            part(art.cylinder, {0, 0.10f, 0}, {0.226f, 0.055f, 0.226f}, kCloth, 0.0f, 0.7f);
            part(art.cylinder, {0, 0.19f, 0}, {0.17f, 0.03f, 0.17f}, kDark, 0.35f, 0.55f);
            part(art.cylinder, {0, 0.215f, 0}, {0.06f, 0.04f, 0.06f}, kCloth, 0.0f, 0.7f);
            break;
        case Gadget::LimpetCharge:
            part(art.cylinder, {0, 0.02f, 0}, {0.25f, 0.04f, 0.25f}, kDark, 0.4f, 0.5f);
            part(art.cylinder, {0, 0.045f, 0}, {0.18f, 0.02f, 0.18f}, color::hex(0x3a3f42), 0.4f, 0.5f);
            lamp(art.sphere, {0, 0.055f, 0}, {0.085f, 0.045f, 0.085f});
            break;
        case Gadget::RocketMotor:
            part(art.cylinder, {0, 0.16f, 0}, {0.12f, 0.32f, 0.12f}, kDark, 0.5f, 0.45f);
            break;
        case Gadget::PulseEmitter:
            part(art.cylinder, {0, 0.05f, 0}, {0.16f, 0.10f, 0.16f}, kCloth, 0.1f, 0.5f);
            break;
        case Gadget::Tin:
            part(art.cylinder, {0, 0.055f, 0}, {0.08f, 0.11f, 0.08f}, kPale, 0.7f, 0.35f);
            break;
        }
        if (kind != Gadget::FogPot && static_cast<int>(kind) < kMadeGadgets) { // a found thing has no lamp
            m.light = world->create(Transform{});
            world->add<NoInterpolation>(m.light);
            PointLightComponent light;
            light.color = kAmberGlow;
            light.radius = 3.0f;
            light.castShadows = false;
            light.enabled = false;
            light.sourceRadius = 0.08f;
            world->add<PointLightComponent>(m.light, light);
        }
        return m;
    }

    void glow(Model& m, float power, const vec3& at) { // 0: a dark lamp
        if (auto* mr = world->tryGet<MeshRenderer>(m.parts[m.lamp])) {
            mr->material.color = vec4(power > 0.0f ? vec3(0.0f) : color::hex(0x5a3c14), 1.0f);
            mr->material.unlit = power > 0.0f;
            mr->material.emissiveIntensity = power;
        }
        if (m.light == kNullEntity) return;
        world->get<Transform>(m.light).position = at;
        auto& light = world->get<PointLightComponent>(m.light);
        light.enabled = power > 0.0f;
        light.intensity = 0.1f * power;
    }
    void hide(Model& m) {
        for (const Entity e : m.parts) show(e, false);
        if (m.light != kNullEntity) world->get<PointLightComponent>(m.light).enabled = false;
    }

    void things(const Sim& sim, float alpha, float dt) {
        const GadgetTuning& t = sim.tuning().gadgets;
        std::array<size_t, kGadgetCount> used{};
        for (const GadgetThing& g : sim.gadgets().things()) {
            const auto kind = static_cast<size_t>(g.kind);
            auto& pool = models[kind];
            if (used[kind] == pool.size()) pool.push_back(make(g.kind));
            Model& m = pool[used[kind]++];
            const vec3 at = g.flying ? math::lerp(g.previous, g.position, alpha) : g.position;
            quat turn = upTo(g.normal);
            float power = 0.0f;
            if (m.id != g.id) m.turned = 0.0f;
            m.id = g.id;
            if (g.flying) { // over and over; rolling, as fast as it goes
                const vec3 flat(g.velocity.x, 0.0f, g.velocity.z);
                const float speed = glm::length(flat);
                m.turned += std::min(speed / 0.13f, 11.0f) * dt;
                turn = glm::angleAxis(m.turned, speed > 0.05f ? glm::cross(math::kUp, flat / speed) : math::kRight);
            }
            if (g.kind == Gadget::DecoyBell && g.working && g.time < t.bellTime) {
                const float since = std::fmod(g.time, 0.5f); // since the last stroke
                const float swing = std::exp(-5.0f * since);
                if (!g.flying) turn = turn * glm::angleAxis(0.20f * swing * std::sin(46.0f * since), glm::normalize(vec3(1.0f, 0.0f, 0.6f)));
                power = 1.5f + 12.0f * swing;
            } else if (g.kind == Gadget::LimpetCharge) {
                power = 1.5f; // never quite out, so you can see where it sits
                for (const float tick : kTicks)
                    if (const float since = g.time - tick * t.limpetFuse; since >= 0.0f && since < 0.09f) power = 14.0f;
            }
            // What was thrown is a small ball to the rules: its middle is that far above the ground.
            const vec3 centre(0.0f, g.flying ? 0.1f : g.kind == Gadget::LimpetCharge ? 0.0f : GadgetThing::kRadius, 0.0f);
            if (g.kind == Gadget::RocketMotor && g.working) // on its side, the nozzle behind it
                turn = glm::angleAxis(g.way, math::kUp) * glm::angleAxis(-0.5f * math::kPi, math::kRight);
            for (size_t i = 0; i < m.parts.size(); ++i) put(m.parts[i], at + turn * (m.rest[i].position - centre), turn, m.rest[i].scale);
            if (m.light != kNullEntity) glow(m, power, at + turn * vec3(0.0f, 0.25f, 0.0f));
        }
        for (size_t k = 0; k < models.size(); ++k)
            for (size_t i = used[k]; i < models[k].size(); ++i) hide(models[k][i]);
    }

    void aim(const Sim& sim) {
        size_t used = 0;
        bool lands = false, wideOn = false, sticks = false;
        if (sim.gadgets().aiming()) {
            const Hands hands = sim.hands();
            if (sim.gadgets().chosen() == Gadget::LimpetCharge) {
                const Gadgets::Spot s = sim.gadgets().spot(hands);
                if (s.found) {
                    sticks = true;
                    const vec3 at = s.at + s.normal * 0.02f;
                    for (const Entity e : {stick, middle}) {
                        const float size = e == stick ? 0.17f : 0.03f;
                        put(e, at, upTo(s.normal), vec3(size, 1.0f, size));
                        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->material.emissive = s.robot >= 0 ? kAmberGlow : kPale;
                    }
                }
            } else {
                const std::vector<vec3> way = sim.gadgets().path(hands, [&sim](const vec3& p) { return sim.waterAt(p); });
                float length = 0.0f;
                for (size_t i = 1; i < way.size(); ++i) length += glm::length(way[i] - way[i - 1]);
                const float gap = std::max(0.6f, length / static_cast<float>(kDots));
                float next = 1.2f, gone = 0.0f; // the first ones would be in the player's back
                for (size_t i = 1; i < way.size(); ++i) {
                    const vec3 d = way[i] - way[i - 1];
                    const float step = glm::length(d);
                    for (; next <= gone + step && used < dots.size() && next < length - 0.3f; next += gap) {
                        const vec3 at = way[i - 1] + d * ((next - gone) / std::max(step, 1e-5f));
                        // A little bigger further off, so the far end still shows.
                        put(dots[used++], at, quat(1, 0, 0, 0), vec3(0.035f + 0.004f * glm::length(at - hands.eye)));
                    }
                    gone += step;
                }
                if (way.size() > 1) {
                    lands = true;
                    // Flat on what it hits: the path only says where that is.
                    const vec3 from = way[way.size() - 2], last = way.back() - from;
                    const vec3 into = glm::length(last) > 1.0e-4f ? glm::normalize(last) : -math::kUp;
                    vec3 at = way.back(), n = math::kUp;
                    if (const RayHit hit = physics->sphereCast(from, 0.9f * GadgetThing::kRadius, into, glm::length(last) + 0.3f, kLayerWorld | kLayerRobotPart); hit && hit.distance > 0.0f) at = hit.point, n = hit.normal;
                    at += n * 0.03f;
                    const float away = glm::length(at - hands.eye);
                    const float size = 0.32f + 0.022f * away;
                    put(landing, at, upTo(n), vec3(size, 1.0f, size));
                    const Gadget chosen = sim.gadgets().chosen();
                    if (chosen == Gadget::FogPot || chosen == Gadget::PulseEmitter) { // how far it reaches
                        wideOn = true;
                        const float r = chosen == Gadget::FogPot ? 0.5f * sim.tuning().gadgets.fogWidth : sim.tuning().gadgets.pulseReach;
                        put(wide, way.back() + vec3(0.0f, 0.03f - GadgetThing::kRadius, 0.0f), quat(1, 0, 0, 0), vec3(r, 1.0f, r));
                    }
                }
            }
        }
        for (size_t i = used; i < dots.size(); ++i) show(dots[i], false);
        if (!lands) show(landing, false);
        if (!wideOn) show(wide, false);
        if (!sticks)
            for (const Entity e : {stick, middle}) show(e, false);
    }

    static mat4 ball(const Cloud& c) { return glm::translate(mat4(1.0f), c.at) * glm::scale(mat4(1.0f), vec3(std::max(c.radius(), 0.05f))); }

    void clouds(const Sim& sim, float dt) {
        for (Fog& f : fogs) f.seen = false;
        for (const Cloud& c : sim.smoke().clouds()) {
            Fog* mine = nullptr;
            for (Fog& f : fogs)
                if (!mine && !f.seen && f.gone < 0.0f && f.cloud.at == c.at && f.cloud.age <= c.age) mine = &f;
            if (!mine) {
                fogs.push_back({c, makeFog(seed++), -1.0f, true});
                mine = &fogs.back();
            }
            mine->cloud = c;
            mine->seen = true;
        }
        for (Fog& f : fogs) {
            if (!f.seen) f.gone = std::max(f.gone, 0.0f) + dt;
            if (f.gone < kFogFades) f.puffs.update(ball(f.cloud), dt);
        }
        std::erase_if(fogs, [](const Fog& f) { return f.gone >= kFogFades; });
    }
};

void GadgetView::build(World& world, PhysicsWorld& physics, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    b.physics = &physics;
    b.art = art;
    b.dome = art.make ? art.make(Art::tube(0.34f, 24)) : nullptr;
    for (int k = 0; k < kGadgetCount; ++k)
        for (int i = 0; i < 3; ++i) b.models[static_cast<size_t>(k)].push_back(b.make(static_cast<Gadget>(k)));
    const MeshRef ring = art.make ? art.make(ringMesh(48, 0.78f)) : nullptr, thin = art.make ? art.make(ringMesh(72, 0.985f)) : nullptr;
    const MeshRef disc = art.make ? art.make(ringMesh(24, 0.0f)) : nullptr;
    for (int i = 0; i < kDots; ++i) b.dots.push_back(b.thing(art.sphere, Impl::glowing(kPale, 2.0f)));
    b.landing = b.thing(ring, Impl::glowing(kAmberGlow, 4.0f));
    b.wide = b.thing(thin, Impl::glowing(kPale, 0.8f));
    b.stick = b.thing(ring, Impl::glowing(kAmberGlow, 4.0f));
    b.middle = b.thing(disc, Impl::glowing(kAmberGlow, 4.0f));
}

void GadgetView::update(const Sim& sim, float alpha, float dt) {
    if (!m) return;
    m->things(sim, alpha, dt);
    m->aim(sim);
    m->clouds(sim, dt);
}

// The machines see through the first metre and a half of a cloud and no further, so it has to look it: closed
// from edge to edge, and nothing outside the ball that would hide you when they still see you.
void GadgetView::drawFog(Renderer& renderer) {
    if (!m || m->fogs.empty()) return;
    if (!m->puff) m->puff = renderer.loadTexture("fx/fx_gas_smoke.png", false);
    const Camera& cam = renderer.camera();
    const vec3 ahead = cam.forward();
    std::vector<ParticleInstance> all, one;
    AABB bounds{vec3(1.0e9f), vec3(-1.0e9f)};
    for (const Impl::Fog& f : m->fogs) {
        const float r = std::max(f.cloud.radius(), 0.05f);
        const vec3 lo = f.cloud.at - vec3(r + 1.0f), hi = f.cloud.at + vec3(r + 1.0f);
        if (!renderer.inView(AABB{lo, hi})) continue;
        const float left = f.gone < 0.0f ? math::saturate(f.cloud.age / 0.2f) : 1.0f - f.gone / kFogFades;
        buildParticleInstances(f.puffs, Impl::ball(f.cloud), cam.position, ahead, one);
        const size_t before = all.size();
        for (ParticleInstance& p : one) {
            const vec3 at(p.positionSize), out = at - f.cloud.at;
            const float half = 0.5f * p.positionSize.w, off = glm::length(out);
            if (out.y < -0.6f * half) continue; // under the ground
            // Its edge is ragged and moves: tongues reach out of it, further along the ground, and never in, so that it
            // hides what the ball hides (Smoke.h).
            const float turn = std::atan2(out.z, out.x), high = math::saturate(out.y / r), t = f.cloud.age;
            const float tongue = 0.5f + 0.27f * std::sin(3.0f * turn + 0.31f * t) + 0.23f * std::sin(7.0f * turn - 0.47f * t + 5.0f * high);
            const float edge = r + 0.35f + tongue * math::lerp(1.1f, 0.35f, high) - 0.55f * half;
            float a = left * (1.0f - glm::smoothstep(edge - 0.6f, edge, off));
            // One right before your eyes would fill the picture and be gone with your next step. Those a few steps
            // off are thin too: inside a cloud you still see yourself and what is close. Across all of it nobody does.
            const float depth = glm::dot(at - cam.position, ahead);
            a *= glm::smoothstep(0.1f, 1.3f, depth) * math::lerp(0.18f, 1.0f, glm::smoothstep(1.5f, 5.0f, depth));
            if (a * p.color.a < 0.01f) continue;
            p.color.a *= a;
            // The cloud shades itself: what is deep in it and low gets less of the sky.
            p.color = vec4(vec3(p.color) * math::lerp(0.45f, 1.0f, math::saturate(0.35f + 0.65f * out.y / r + 0.35f * math::saturate(off / r - 0.6f))), p.color.a);
            all.push_back(p);
        }
        if (all.size() == before) continue;
        bounds.min = glm::min(bounds.min, lo);
        bounds.max = glm::max(bounds.max, hi);
    }
    if (all.empty()) return;
    // All in one go, the far ones first: where two clouds overlap neither is drawn over the other.
    std::stable_sort(all.begin(), all.end(), [&](const ParticleInstance& a, const ParticleInstance& b) {
        return glm::dot(vec3(a.positionSize) - cam.position, ahead) > glm::dot(vec3(b.positionSize) - cam.position, ahead);
    });
    const ParticleEmitter& look = m->fogs.front().puffs;
    ParticleDrawParams params;
    params.blend = look.blend;
    params.softness = look.softness;
    params.lit = look.lit;
    params.texture = m->puff;
    params.gas = true;
    params.flipbookColumns = look.flipbookColumns;
    params.flipbookRows = look.flipbookRows;
    params.blendFrames = true;
    params.bounds = bounds;
    renderer.drawParticles(all, params);
}

void GadgetView::clear() {
    if (!m) return;
    m->fogs.clear();
    for (auto& pool : m->models)
        for (Impl::Model& model : pool) m->hide(model);
    for (const Entity e : m->dots) m->show(e, false);
    for (const Entity e : {m->landing, m->wide, m->stick, m->middle}) m->show(e, false);
}

} // namespace wl
