#include "Effects.h"
#include <algorithm>

namespace wl {

namespace {

const vec3 kAmberGlow = color::hex(0xffa326), kColdGlow = color::hex(0xcfe2ff), kFlash = color::hex(0xffd9a0);

quat upTo(const vec3& normal) {
    const vec3 n = glm::length(normal) > 1e-4f ? glm::normalize(normal) : math::kUp;
    if (n.y < -0.9999f) return glm::angleAxis(math::kPi, math::kRight);
    return glm::normalize(glm::rotation(math::kUp, n));
}
quat forwardTo(const vec3& direction) {
    return math::fromYawPitch(std::atan2(-direction.x, -direction.z), std::asin(math::clamp(direction.y, -1.0f, 1.0f)));
}

enum Puff { kGreySparks, kAmberSparks, kChips, kDust, kSmoke, kSplash, kDrops, kGunSmoke, kPuffCount };
// Nine rockets a second leave and nine burst: enough emitters that none is taken back while its puff still shows.
constexpr std::array<int, kPuffCount> kPoolSize{4, 9, 9, 11, 3, 2, 2, 9};

// Codex's pictures (assets/fx, put there by tools/fx_pack.py). Smoke, dust, splash and drops are 16 frames that grow and
// fade by themselves; sparks and chips are four versions of one picture.
void sheet(ParticleEmitter& e, const char* file) {
    e.texture = file;
    e.flipbookColumns = e.flipbookRows = 4;
    e.blendFrames = true;
}
void versions(ParticleEmitter& e, const char* file) {
    e.texture = file;
    e.flipbookColumns = e.flipbookRows = 2;
    e.randomFrame = true;
}

ParticleEmitter makePuff(Puff kind) {
    ParticleEmitter e = ParticleEmitter::preset(kind == kGreySparks || kind == kAmberSparks ? "sparks" : "smoke");
    e.autoPlay = false; // emit() only
    e.prewarm = false;
    e.looping = false;
    e.rate = 0.0f;
    e.burstCount = 0;
    e.maxParticles = 48;
    if (kind == kGreySparks || kind == kAmberSparks) versions(e, "fx/fx_sparks.png");
    else if (kind == kChips) versions(e, "fx/fx_chips.png"), e.intensity = 2.0f; // the pictures are grey, the colours below are what it should look like
    else if (kind == kDust) sheet(e, "fx/fx_dust_sheet.png"), e.intensity = 1.7f;
    else if (kind == kSmoke || kind == kGunSmoke) sheet(e, "fx/fx_smoke_sheet.png");
    else if (kind == kDrops) sheet(e, "fx/fx_drops.png");
    else sheet(e, "fx/fx_splash_sheet.png");
    switch (kind) {
    case kGreySparks:
        e.lifetime = {0.15f, 0.40f};
        e.speed = {3.0f, 8.0f};
        e.angle = 65.0f;
        e.size = {0.018f, 0.038f};
        e.intensity = 3.5f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.95f, 0.96f, 1.0f, 1.0f)}, {0.5f, vec4(0.70f, 0.72f, 0.76f, 1.0f)}, {1.0f, vec4(0.4f, 0.4f, 0.42f, 0.0f)}};
        break;
    case kAmberSparks:
        e.lifetime = {0.25f, 0.75f};
        e.speed = {3.0f, 9.0f};
        e.angle = 75.0f;
        e.size = {0.03f, 0.065f};
        e.intensity = 5.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f, 0.74f, 0.28f, 1.0f)}, {0.4f, vec4(1.0f, 0.52f, 0.06f, 1.0f)}, {1.0f, vec4(0.85f, 0.22f, 0.02f, 0.0f)}};
        break;
    case kChips: // bits of wall
        e.shape = EmitterShape::Point;
        e.lifetime = {0.3f, 0.7f};
        e.speed = {1.5f, 4.5f};
        e.angle = 50.0f;
        e.gravity = 1.0f;
        e.drag = 0.4f;
        e.size = {0.02f, 0.06f};
        e.angularVelocity = {-600.0f, 600.0f};
        e.sizeOverLife = FloatCurve{{0.0f, 1.0f}, {1.0f, 0.7f}};
        e.softness = 0.0f;
        e.lit = 1.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.62f, 0.60f, 0.55f, 1.0f)}, {0.8f, vec4(0.55f, 0.53f, 0.49f, 1.0f)}, {1.0f, vec4(0.5f, 0.5f, 0.46f, 0.0f)}};
        break;
    case kDust:
        e.lifetime = {0.35f, 0.9f};
        e.speed = {0.4f, 1.6f};
        e.radius = 0.04f;
        e.angle = 35.0f;
        e.gravity = 0.02f;
        e.drag = 2.5f;
        e.size = {0.30f, 0.60f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.8f}, {1.0f, 1.3f}};
        e.softness = 0.15f;
        e.lit = 1.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.72f, 0.70f, 0.65f, 0.0f)}, {0.1f, vec4(0.70f, 0.68f, 0.63f, 0.55f)}, {1.0f, vec4(0.66f, 0.64f, 0.60f, 0.3f)}};
        break;
    case kSmoke:
        e.lifetime = {0.9f, 2.4f};
        e.speed = {0.3f, 1.4f};
        e.radius = 0.35f;
        e.angle = 60.0f;
        e.drag = 1.2f;
        e.size = {0.9f, 1.8f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.7f}, {1.0f, 1.5f}};
        e.lit = 1.0f;
        e.roundness = 1.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.34f, 0.34f, 0.35f, 0.0f)}, {0.1f, vec4(0.32f, 0.32f, 0.33f, 0.85f)}, {1.0f, vec4(0.40f, 0.40f, 0.41f, 0.5f)}};
        break;
    case kSplash: // one picture is a whole splash, seen from the side: it stands on the water and does not move
        e.lifetime = {0.55f, 0.75f};
        e.speed = {0.0f, 0.0f};
        e.radius = 0.0f;
        e.gravity = 0.0f;
        e.renderMode = ParticleRenderMode::Upright;
        e.pivot = {0.0f, -1.0f + 2.0f * 24.0f / 256.0f}; // the water line is 24 pixels above the bottom of a frame
        e.mirror = true;
        e.size = {0.85f, 1.15f};
        e.sizeOverLife = FloatCurve{};
        e.softness = 0.0f;
        e.lit = 1.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.80f, 0.84f, 0.85f, 0.9f)}, {1.0f, vec4(0.76f, 0.81f, 0.82f, 0.8f)}};
        break;
    case kDrops:
        // One picture is a burst of some fifty drops.
        e.lifetime = {0.45f, 0.75f};
        e.speed = {0.8f, 2.4f};
        e.radius = 0.12f;
        e.angle = 35.0f;
        e.gravity = 0.6f;
        e.drag = 0.2f;
        e.size = {0.6f, 1.0f};
        e.sizeOverLife = FloatCurve{};
        e.softness = 0.0f;
        e.lit = 1.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.80f, 0.84f, 0.85f, 0.9f)}, {1.0f, vec4(0.76f, 0.81f, 0.82f, 0.8f)}};
        break;
    case kGunSmoke:
        e.lifetime = {0.25f, 0.6f};
        e.speed = {0.3f, 1.4f};
        e.radius = 0.01f;
        e.angle = 14.0f;
        e.drag = 3.0f;
        e.size = {0.16f, 0.34f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.7f}, {1.0f, 1.5f}};
        e.softness = 0.1f;
        e.lit = 1.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.62f, 0.62f, 0.63f, 0.0f)}, {0.1f, vec4(0.60f, 0.60f, 0.61f, 0.40f)}, {1.0f, vec4(0.58f, 0.58f, 0.58f, 0.25f)}};
        break;
    default: break;
    }
    return e;
}

} // namespace

namespace {
const vec3 kThreat = color::hex(0xff2413);
} // namespace

MeshData ringMesh(int sides, float inside) {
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

struct Effects::Impl {
    struct Emitter {
        Entity entity = kNullEntity;
        float used = -100.0f;
    };
    struct Flash {
        Entity light = kNullEntity;
        std::array<Entity, 2> petals{kNullEntity, kNullEntity};
        float left = 0.0f, length = 0.05f, power = 0.0f;
    };
    struct Mark {
        Entity entity = kNullEntity;
        float age = -1.0f; // below 0: not in use
        vec3 size{0.0f};
    };
    World* world = nullptr;
    std::array<ParticleEmitter, kPuffCount> looks;
    std::array<std::vector<Emitter>, kPuffCount> pools;
    std::array<Flash, 5> flashes;
    std::array<Mark, 72> marks;
    std::vector<Entity> tracers, lines;
    struct Landing { Entity ring = kNullEntity, closing = kNullEntity, shell = kNullEntity; };
    std::vector<Landing> landings;
    Entity beam = kNullEntity;
    float beamLeft = 0.0f;
    size_t nextFlash = 0, nextMark = 0;
    float clock = 0.0f;
    u32 seed = 7;

    float random() { // 0..1
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    }

    Entity thing(const MeshRef& mesh, const Material& look) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, look).visible = false;
        return e;
    }
    void show(Entity e, bool on) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->visible = on;
    }

    // One puff: the emitter of this kind that has been quiet longest.
    void puff(Puff kind, const vec3& at, const vec3& direction, int count, float size = 1.0f) {
        auto& pool = pools[kind];
        Emitter* best = &pool.front();
        for (Emitter& e : pool)
            if (e.used < best->used) best = &e;
        best->used = clock;
        world->setTransformImmediate(best->entity, Transform{at, upTo(direction)});
        // A fresh emitter, so nothing trails from where it was used before.
        ParticleEmitter& e = world->get<ParticleEmitter>(best->entity);
        e = looks[kind];
        e.seed = static_cast<int>(1.0f + random() * 100000.0f);
        e.size *= size;
        e.emit(count);
    }

    void flash(const vec3& at, const vec3& direction, float size, float power, const vec3& colour, float seconds) {
        Flash& f = flashes[nextFlash];
        nextFlash = (nextFlash + 1) % flashes.size();
        f.left = f.length = seconds;
        f.power = power;
        world->setTransformImmediate(f.light, Transform{at + direction * 0.1f});
        auto& light = world->get<PointLightComponent>(f.light);
        light.color = colour;
        light.intensity = power;
        light.enabled = true;
        const float roll = random() * math::kTau;
        for (size_t i = 0; i < f.petals.size(); ++i) {
            const float length = size * (i == 0 ? 2.6f : 1.0f), wide = size * (i == 0 ? 0.55f : 1.15f);
            Transform& t = world->get<Transform>(f.petals[i]);
            t.position = at + direction * (length * 0.45f);
            t.rotation = forwardTo(direction) * glm::angleAxis(roll + static_cast<float>(i) * 0.8f, vec3(0, 0, 1));
            t.scale = vec3(wide, wide, length);
            show(f.petals[i], true);
        }
    }

    void mark(const vec3& at, const vec3& normal, float size) {
        Mark& k = marks[nextMark];
        nextMark = (nextMark + 1) % marks.size();
        k.age = 0.0f;
        k.size = vec3(size, 0.004f, size * (0.8f + 0.4f * random()));
        Transform& t = world->get<Transform>(k.entity);
        t.position = at + normal * 0.002f;
        t.rotation = upTo(normal) * glm::angleAxis(random() * math::kTau, math::kUp);
        t.scale = k.size;
        show(k.entity, true);
    }
};

void Effects::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    for (int k = 0; k < kPuffCount; ++k) {
        const size_t i = static_cast<size_t>(k);
        b.looks[i] = makePuff(static_cast<Puff>(k));
        for (int n = 0; n < kPoolSize[i]; ++n) {
            const Entity e = world.create(Transform{});
            world.add<NoInterpolation>(e);
            world.add<ParticleEmitter>(e, b.looks[i]);
            b.pools[i].push_back({e});
        }
    }
    Material glow;
    glow.color = vec4(0.0f, 0.0f, 0.0f, 1.0f);
    glow.unlit = true;
    glow.castShadows = false;
    glow.emissive = kFlash;
    glow.emissiveIntensity = 14.0f;
    for (Impl::Flash& f : b.flashes) {
        f.light = world.create(Transform{});
        world.add<NoInterpolation>(f.light);
        PointLightComponent light;
        light.radius = 9.0f;
        light.castShadows = false;
        light.enabled = false;
        light.sourceRadius = 0.08f;
        world.add<PointLightComponent>(f.light, light);
        for (Entity& e : f.petals) e = b.thing(art.sphere, glow);
    }
    Material hole;
    hole.color = vec4(0.055f, 0.055f, 0.06f, 1.0f);
    hole.roughness = 0.95f;
    hole.castShadows = false;
    for (Impl::Mark& k : b.marks) k.entity = b.thing(art.cylinder, hole);
    glow.emissiveIntensity = 7.0f;
    for (int i = 0; i < 64; ++i) b.tracers.push_back(b.thing(art.cube, glow));
    glow.emissive = kThreat;
    const MeshRef ring = art.make ? art.make(ringMesh(48, 0.94f)) : nullptr;
    for (int i = 0; i < 2; ++i) b.lines.push_back(b.thing(art.cube, glow));
    for (int i = 0; i < 6; ++i) b.landings.push_back({b.thing(ring, glow), b.thing(ring, glow), b.thing(art.sphere, hole)});
    glow.emissive = kColdGlow;
    glow.emissiveIntensity = 30.0f;
    b.beam = b.thing(art.cube, glow);
}

void Effects::play(const FxEvent& e, const vec3& muzzle) {
    if (!m) return;
    Impl& b = *m;
    const vec3 n = glm::length(e.normal) > 1e-4f ? glm::normalize(e.normal) : math::kUp;
    const vec3 at = e.position;
    switch (e.type) {
    case Fx::MuzzleFlash: { // normal: the way the gun points
        const float size = e.value == kScupper ? 0.19f : e.value == kBodkin ? 0.085f : 0.12f;
        b.flash(muzzle, n, size, e.value == kScupper ? 22.0f : e.value == kBodkin ? 7.0f : 12.0f, kFlash, 0.045f);
        b.puff(kGunSmoke, muzzle + n * 0.05f, n, e.value == kScupper ? 14 : 4);
        break;
    }
    case Fx::RobotMuzzle:
        b.flash(at, n, 0.16f, 14.0f, kColdGlow, 0.05f);
        b.puff(kGunSmoke, at, n, 4);
        break;
    case Fx::Rail: {
        const float length = std::max(e.strength, 0.01f);
        b.world->get<Transform>(b.beam) = Transform{at + n * (0.5f * length), forwardTo(n), vec3(0.16f, 0.16f, length)};
        b.show(b.beam, true);
        b.beamLeft = 0.18f;
        b.flash(at, n, 0.5f, 40.0f, kColdGlow, 0.12f);
        b.puff(kGunSmoke, at, n, 14);
        break;
    }
    case Fx::Lob:
        b.flash(at, math::kUp, 0.25f, 14.0f, kFlash, 0.08f);
        b.puff(kGunSmoke, at, math::kUp, 12);
        break;
    case Fx::Shell:
        b.flash(at + vec3(0, 0.4f, 0), math::kUp, 0.9f, 45.0f, kFlash, 0.14f);
        b.puff(kDust, at + vec3(0, 0.1f, 0), math::kUp, 30);
        b.puff(kChips, at + vec3(0, 0.1f, 0), math::kUp, 30);
        b.puff(kAmberSparks, at + vec3(0, 0.2f, 0), math::kUp, 24);
        b.mark(at, math::kUp, 1.2f);
        break;
    case Fx::PodUp: // the dust of the yard off its hinge
        b.puff(kDust, at, math::kUp, 5);
        break;
    case Fx::Rocket: // normal: the way it leaves the tube
        b.flash(at, n, 0.20f, 14.0f, kFlash, 0.06f);
        b.puff(kGunSmoke, at + n * 0.05f, n, 12);
        break;
    case Fx::RocketBurst:
        b.flash(at + n * 0.12f, n, 0.30f, 22.0f, kFlash, 0.08f);
        b.puff(kDust, at + n * 0.08f, n, 11);
        b.puff(kChips, at + n * 0.06f, n, 9);
        b.puff(kAmberSparks, at + n * 0.10f, n, 9);
        // 1: it burst on you. On a wall lower and smaller: rockets come in just under the edge of low cover.
        if (e.value != 1) n.y > 0.7f ? b.mark(at, n, 0.45f) : b.mark(at - math::kUp * 0.2f, n, 0.30f);
        break;
    case Fx::RobotPulse: b.flash(at, n, 0.20f, 16.0f, kColdGlow, 0.07f); break;
    case Fx::WallHit:
        b.puff(kDust, at + n * 0.03f, n, 7);
        b.puff(kChips, at + n * 0.02f, n, 8);
        b.mark(at, n, 0.075f);
        break;
    case Fx::PlateHit: b.puff(kGreySparks, at + n * 0.02f, n, 14); break;
    case Fx::PlateBreak:
        b.puff(kGreySparks, at + n * 0.03f, n, 38);
        b.puff(kAmberSparks, at + n * 0.03f, n, 14);
        b.puff(kDust, at, n, 8);
        b.flash(at + n * 0.1f, n, 0.10f, 9.0f, kAmberGlow, 0.09f);
        break;
    case Fx::CoreHit: b.puff(kGreySparks, at + n * 0.02f, n, 7); break;
    case Fx::WeakHit:
        b.puff(kAmberSparks, at + n * 0.02f, n, 24);
        b.flash(at + n * 0.08f, n, 0.05f, 5.0f, kAmberGlow, 0.06f);
        break;
    case Fx::PartBreak:
        b.puff(kAmberSparks, at + n * 0.02f, n, 42);
        b.puff(kSmoke, at, n, 5);
        b.flash(at + n * 0.1f, n, 0.12f, 12.0f, kAmberGlow, 0.10f);
        break;
    case Fx::Tear:
        b.puff(kAmberSparks, at, n, 5 + static_cast<int>(12.0f * e.strength));
        b.puff(kGreySparks, at, n, 6);
        break;
    case Fx::RobotDown: b.puff(kAmberSparks, at, math::kUp, 16); break;
    case Fx::RobotFall:
        b.puff(kSmoke, at + vec3(0, 0.5f, 0), math::kUp, 16);
        b.puff(kDust, at + vec3(0, 0.1f, 0), math::kUp, 16);
        break;
    case Fx::PlayerHit: b.puff(kDust, at, n, 4); break;
    case Fx::Melee: b.puff(kDust, vec3(at.x, at.y - 0.4f, at.z), n, 4); break;
    case Fx::Splash: {
        const float s = math::saturate(e.strength);
        b.puff(kSplash, at, math::kUp, 1, 0.45f + 1.3f * s);
        b.puff(kDrops, at, math::kUp, 1 + static_cast<int>(3.0f * s), 0.5f + 0.7f * s);
        break;
    }
    case Fx::Stroke: b.puff(kSplash, at, math::kUp, 1, 0.6f); break;
    case Fx::Land:
        if (e.strength > 0.25f) b.puff(kDust, at + vec3(0, 0.05f, 0), math::kUp, 3 + static_cast<int>(9.0f * math::saturate(e.strength)));
        break;
    case Fx::Slide: b.puff(kDust, at + vec3(0, 0.08f, 0), math::kUp, 10); break;
    case Fx::Roll: b.puff(kDust, at + vec3(0, 0.05f, 0), math::kUp, 6); break;
    case Fx::BoardDown: b.puff(kDust, vec3(at.x, at.y * 0.5f, at.z), math::kUp, 6); break;
    case Fx::GadgetLand: b.puff(kDust, at + n * 0.03f, n, 5); break;
    case Fx::BellStroke: b.flash(at + vec3(0, 0.3f, 0), math::kUp, 0.02f, 1.5f, kAmberGlow, 0.08f); break;
    case Fx::FogBurst: // the cloud itself is GadgetView's
        b.puff(kGunSmoke, at + vec3(0, 0.15f, 0), math::kUp, 40, 1.6f);
        break;
    case Fx::LimpetPlace: b.puff(kGreySparks, at + n * 0.03f, n, 6); break;
    case Fx::LimpetTick: b.flash(at + n * 0.06f, n, 0.03f, 2.0f, kAmberGlow, 0.05f); break;
    case Fx::LimpetBlast: // all of it goes into what it sat on
        b.flash(at + n * 0.05f, n, 0.30f, 26.0f, kFlash, 0.09f);
        b.flash(at + n * 0.05f, n, 0.18f, 12.0f, kAmberGlow, 0.16f);
        b.puff(kAmberSparks, at + n * 0.05f, n, 42);
        b.puff(kGreySparks, at + n * 0.05f, n, 30);
        b.puff(kDust, at + n * 0.05f, n, 14);
        b.puff(kSmoke, at + n * 0.1f, n, 4);
        break;
    case Fx::CableCut:
        b.puff(kGreySparks, at + vec3(0, 1.65f, 0), math::kUp, 26); // where it hangs
        b.puff(kAmberSparks, at + vec3(0, 1.65f, 0), math::kUp, 16);
        b.flash(at + vec3(0, 1.65f, 0), math::kUp, 0.10f, 9.0f, kColdGlow, 0.08f);
        break;
    case Fx::CrateTip:
        for (int i = 0; i < 3; ++i) { // from under it, on every side: inside it nobody would see any
            const float a = math::kTau * static_cast<float>(i) / 3.0f + 0.5f;
            const vec3 out(std::sin(a), 0.0f, std::cos(a));
            b.puff(kDust, at + out * 0.6f + vec3(0, 0.08f, 0), out + 0.5f * math::kUp, 34);
            b.puff(kSmoke, at + out * 0.6f + vec3(0, 0.1f, 0), out, 9);
        }
        b.puff(kChips, at + vec3(0, 1.6f, 0), math::kUp, 20); // off its lid
        break;
    default: break; // sounds and screen marks only
    }
}

void Effects::drawBullets(const std::vector<Bullet>& bullets, float alpha, const vec3& muzzle) {
    if (!m) return;
    Impl& b = *m;
    size_t used = 0;
    for (const Bullet& bullet : bullets) {
        if (used >= b.tracers.size()) break;
        const vec3 head = math::lerp(bullet.previous, bullet.position, alpha);
        const vec3 direction = glm::length(bullet.velocity) > 1e-3f ? glm::normalize(bullet.velocity) : math::kForward;
        const float flown = glm::dot(head - bullet.origin, direction);
        const float full = bullet.pulse ? 0.22f : bullet.robot ? 1.3f : math::clamp(glm::length(bullet.velocity) * 0.012f, 1.2f, 5.0f);
        const float back = std::min(full, flown);
        if (back < 0.05f) continue;
        // Your own bullets start at the drawn barrel and join their true path within 12 metres.
        auto shown = [&](const vec3& p, float metres) {
            const float t = math::saturate(1.0f - metres / 12.0f);
            return bullet.robot ? p : p + (muzzle - bullet.origin) * (t * t);
        };
        const vec3 a = shown(head, flown), z = shown(head - direction * back, flown - back);
        const vec3 d = a - z;
        const float length = glm::length(d);
        if (length < 1e-3f) continue;
        const Entity e = b.tracers[used++];
        Transform& t = b.world->get<Transform>(e);
        t.position = (a + z) * 0.5f;
        t.rotation = forwardTo(d / length);
        const float wide = bullet.robot ? 0.045f : bullet.weapon == kScupper ? 0.014f : 0.020f;
        t.scale = bullet.pulse ? vec3(0.36f, 0.05f, length) : vec3(wide, wide, length);
        if (auto* mr = b.world->tryGet<MeshRenderer>(e)) {
            mr->visible = true;
            mr->material.emissive = bullet.robot ? kColdGlow : kFlash;
            mr->material.emissiveIntensity = bullet.robot ? 12.0f : 6.0f;
        }
    }
    for (size_t i = used; i < b.tracers.size(); ++i) b.show(b.tracers[i], false);
}

void Effects::drawThreats(const std::vector<RailLine>& lines, const std::vector<Shell>& shells) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    for (size_t i = 0; i < b.lines.size(); ++i) {
        const bool on = i < lines.size();
        b.show(b.lines[i], on);
        if (!on) continue;
        const vec3 d = lines[i].to - lines[i].from;
        const float length = std::max(glm::length(d), 0.01f), wide = lines[i].frozen ? 0.035f : 0.014f;
        world.get<Transform>(b.lines[i]) = Transform{0.5f * (lines[i].from + lines[i].to), forwardTo(d / length), vec3(wide, wide, length)};
        if (auto* mr = world.tryGet<MeshRenderer>(b.lines[i])) mr->material.emissiveIntensity = lines[i].frozen ? 16.0f : 6.0f;
    }
    for (size_t i = 0; i < b.landings.size(); ++i) {
        const Impl::Landing& l = b.landings[i];
        const bool on = i < shells.size();
        for (const Entity e : {l.ring, l.closing, l.shell}) b.show(e, on);
        if (!on) continue;
        const Shell& s = shells[i];
        const vec3 ground = s.to + vec3(0, 0.03f, 0);
        const float left = 1.0f - math::saturate(s.time / s.flight);
        world.get<Transform>(l.ring) = Transform{ground, quat(1, 0, 0, 0), vec3(s.radius, 1.0f, s.radius)};
        world.get<Transform>(l.closing) = Transform{ground, quat(1, 0, 0, 0), vec3(std::max(s.radius * left, 0.02f), 1.0f, std::max(s.radius * left, 0.02f))};
        world.get<Transform>(l.shell) = Transform{s.at(), quat(1, 0, 0, 0), vec3(0.18f)};
    }
}

void Effects::follow(const Sim& sim, float water, float dt) { m_marks.follow(sim, water, dt); }
void Effects::setDetail(float share) { m_marks.setDetail(share); }

void Effects::update(float dt) {
    m_marks.update(dt);
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    b.clock += dt;
    for (Impl::Flash& f : b.flashes) {
        if (f.left <= 0.0f) continue;
        f.left -= dt;
        const bool on = f.left > 0.0f;
        const float t = math::saturate(f.left / f.length);
        auto& light = world.get<PointLightComponent>(f.light);
        light.intensity = f.power * t;
        light.enabled = on;
        for (const Entity e : f.petals) {
            if (!on) b.show(e, false);
            else world.get<Transform>(e).scale *= std::exp(-18.0f * dt);
        }
    }
    if (b.beamLeft > 0.0f) {
        b.beamLeft -= dt;
        Transform& t = world.get<Transform>(b.beam);
        t.scale.x = t.scale.y = 0.16f * math::saturate(b.beamLeft / 0.18f);
        b.show(b.beam, b.beamLeft > 0.0f);
    }
    constexpr float kMarkLife = 25.0f;
    for (Impl::Mark& k : b.marks) {
        if (k.age < 0.0f) continue;
        k.age += dt;
        const float left = math::saturate((kMarkLife - k.age) / 2.0f);
        world.get<Transform>(k.entity).scale = vec3(k.size.x * left, k.size.y, k.size.z * left) + vec3(1e-4f);
        if (left <= 0.0f) {
            k.age = -1.0f;
            b.show(k.entity, false);
        }
    }
    // Loose parts lie there for a while, then shrink away. By then they are at rest, so the
    // body goes first: a changing scale would rebuild its collision shape every frame.
    for (auto [e, debris, t] : world.view<Debris, Transform>().each()) {
        if (world.pendingDestroy(e)) continue;
        debris.life -= dt;
        if (debris.life <= 0.0f) {
            world.destroy(e);
        } else if (debris.life < 0.5f) {
            if (world.has<RigidBody>(e)) world.remove<RigidBody>(e);
            t.scale *= std::exp(-7.0f * dt);
        }
    }
}

void Effects::clear() {
    m_marks.clear();
    if (!m) return;
    Impl& b = *m;
    for (auto& pool : b.pools)
        for (Impl::Emitter& e : pool) {
            b.world->get<ParticleEmitter>(e.entity).stop(true);
            e.used = -100.0f;
        }
    for (Impl::Flash& f : b.flashes) {
        f.left = 0.0f;
        b.world->get<PointLightComponent>(f.light).enabled = false;
        for (const Entity e : f.petals) b.show(e, false);
    }
    for (Impl::Mark& k : b.marks) {
        k.age = -1.0f;
        b.show(k.entity, false);
    }
    for (const Entity e : b.tracers) b.show(e, false);
    for (const Entity e : b.lines) b.show(e, false);
    for (const Impl::Landing& l : b.landings)
        for (const Entity e : {l.ring, l.closing, l.shell}) b.show(e, false);
    b.beamLeft = 0.0f;
    b.show(b.beam, false);
    for (const Entity e : b.world->view<Debris>())
        if (!b.world->pendingDestroy(e)) b.world->destroy(e);
}

} // namespace wl
