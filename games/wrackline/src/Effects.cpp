#include "Effects.h"
#include "GunKinds.h"
#include "ThreatFx.h"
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

ParticleEmitter makePuff(Puff kind) {
    ParticleEmitter e = ParticleEmitter::preset(kind == kGreySparks || kind == kAmberSparks ? "sparks" : "smoke");
    e.autoPlay = false; // emit() only
    e.prewarm = false;
    e.looping = false;
    e.rate = 0.0f;
    e.burstCount = 0;
    e.maxParticles = 48;
    switch (kind) {
    case kGreySparks:
        e.lifetime = {0.15f, 0.40f};
        e.speed = {3.0f, 8.0f};
        e.angle = 65.0f;
        e.size = {0.012f, 0.026f};
        e.intensity = 3.5f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.95f, 0.96f, 1.0f, 1.0f)}, {0.5f, vec4(0.70f, 0.72f, 0.76f, 1.0f)}, {1.0f, vec4(0.4f, 0.4f, 0.42f, 0.0f)}};
        break;
    case kAmberSparks:
        e.lifetime = {0.25f, 0.75f};
        e.speed = {3.0f, 9.0f};
        e.angle = 75.0f;
        e.size = {0.02f, 0.045f};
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
        e.size = {0.012f, 0.035f};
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
        e.size = {0.10f, 0.20f};
        e.softness = 0.15f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.72f, 0.70f, 0.65f, 0.0f)}, {0.1f, vec4(0.70f, 0.68f, 0.63f, 0.42f)}, {1.0f, vec4(0.66f, 0.64f, 0.60f, 0.0f)}};
        break;
    case kSmoke:
        e.lifetime = {0.9f, 2.4f};
        e.speed = {0.3f, 1.4f};
        e.radius = 0.35f;
        e.angle = 60.0f;
        e.drag = 1.2f;
        e.size = {0.30f, 0.60f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.34f, 0.34f, 0.35f, 0.0f)}, {0.1f, vec4(0.32f, 0.32f, 0.33f, 0.55f)}, {1.0f, vec4(0.40f, 0.40f, 0.41f, 0.0f)}};
        break;
    case kSplash: // the white puff
        e.lifetime = {0.3f, 0.7f};
        e.speed = {0.6f, 2.0f};
        e.radius = 0.18f;
        e.angle = 45.0f;
        e.gravity = 0.4f;
        e.drag = 1.5f;
        e.size = {0.10f, 0.24f};
        e.softness = 0.1f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.86f, 0.92f, 0.94f, 0.0f)}, {0.1f, vec4(0.86f, 0.92f, 0.94f, 0.55f)}, {1.0f, vec4(0.80f, 0.88f, 0.90f, 0.0f)}};
        break;
    case kDrops:
        e.lifetime = {0.4f, 0.8f};
        e.speed = {1.8f, 4.0f};
        e.radius = 0.12f;
        e.angle = 35.0f;
        e.gravity = 1.0f;
        e.drag = 0.2f;
        e.size = {0.02f, 0.05f};
        e.sizeOverLife = FloatCurve{};
        e.softness = 0.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.88f, 0.95f, 0.98f, 0.9f)}, {0.8f, vec4(0.80f, 0.90f, 0.94f, 0.8f)}, {1.0f, vec4(0.8f, 0.9f, 0.94f, 0.0f)}};
        break;
    case kGunSmoke:
        e.lifetime = {0.25f, 0.6f};
        e.speed = {0.3f, 1.4f};
        e.radius = 0.01f;
        e.angle = 14.0f;
        e.drag = 3.0f;
        e.size = {0.05f, 0.10f};
        e.softness = 0.1f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.75f, 0.75f, 0.76f, 0.0f)}, {0.1f, vec4(0.72f, 0.72f, 0.73f, 0.22f)}, {1.0f, vec4(0.7f, 0.7f, 0.7f, 0.0f)}};
        break;
    default: break;
    }
    return e;
}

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
        Entity star = kNullEntity, jet = kNullEntity; // seen from the front, or from anywhere; from the side
        float left = 0.0f, length = 0.05f, power = 0.0f;
        bool own = false; // stays at the player's muzzle
        vec3 at{0.0f}, direction{0.0f};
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
    MeshRef flat, burst;
    std::array<TextureRef, 12> stars;
    std::array<TextureRef, 3> jets;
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
    void puff(Puff kind, const vec3& at, const vec3& direction, int count) {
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
        e.emit(count);
    }

    // From a muzzle the star is square to the barrel and a flame stands out of it; anything else bursts every way.
    Flash& flash(const vec3& at, const vec3& direction, float size, float power, const vec3& colour, float seconds, bool muzzle = false) {
        Flash& f = flashes[nextFlash];
        nextFlash = (nextFlash + 1) % flashes.size();
        f.left = f.length = seconds;
        f.power = power;
        f.own = false;
        f.at = at;
        f.direction = direction;
        world->setTransformImmediate(f.light, Transform{at + direction * 0.1f});
        auto& light = world->get<PointLightComponent>(f.light);
        light.color = colour;
        light.intensity = power;
        light.enabled = true;
        const float roll = random() * math::kTau;
        const auto paint = [&](Entity e, const MeshRef& mesh, const TextureRef& picture, const Transform& where) {
            world->get<Transform>(e) = where;
            auto* mr = world->tryGet<MeshRenderer>(e);
            if (!mr) return;
            if (mesh) mr->mesh = mesh;
            mr->material.albedo = picture;
            mr->material.emissive = colour;
            mr->visible = true;
        };
        const quat way = forwardTo(direction);
        const size_t kind = size < 0.10f ? 0 : size < 0.145f ? 1 : 2; // the picture's own middle is wider from one to the next
        const float across = size * (kind == 0 ? 5.2f : kind == 1 ? 4.4f : 2.9f);
        paint(f.star, muzzle ? flat : burst, stars[4 * kind + static_cast<size_t>(random() * 3.99f)],
              {at + direction * (muzzle ? 0.12f * size : 0.3f * size), way * glm::angleAxis(roll, vec3(0, 0, 1)), vec3(across)});
        if (!muzzle) return f;
        const float length = size * (2.1f + 1.3f * random());
        paint(f.jet, nullptr, jets[static_cast<size_t>(random() * 2.99f)],
              {at + direction * (0.5f * length), way * glm::angleAxis(roll, vec3(0, 0, 1)) * glm::angleAxis(-0.5f * math::kPi, math::kRight), vec3(1.5f * size, length, 1.5f * size)});
        return f;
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
    b.flat = art.make ? art.make(threatStar(false)) : nullptr;
    b.burst = art.make ? art.make(threatStar(true)) : nullptr;
    const MeshRef jet = art.make ? art.make(threatSheets(1.0f, 0.0f)) : nullptr;
    b.stars = art.muzzleStars;
    b.jets = art.muzzleJets;
    for (Impl::Flash& f : b.flashes) {
        f.light = world.create(Transform{});
        world.add<NoInterpolation>(f.light);
        PointLightComponent light;
        light.radius = 9.0f;
        light.castShadows = false;
        light.enabled = false;
        light.sourceRadius = 0.08f;
        world.add<PointLightComponent>(f.light, light);
        f.star = b.thing(b.burst, threatPaint(b.stars[0], kFlash, 16.0f));
        f.jet = b.thing(jet, threatPaint(b.jets[0], kFlash, 11.0f));
    }
    Material hole;
    hole.color = vec4(0.055f, 0.055f, 0.06f, 1.0f);
    hole.roughness = 0.95f;
    hole.castShadows = false;
    for (Impl::Mark& k : b.marks) k.entity = b.thing(art.cylinder, hole);
    glow.emissiveIntensity = 7.0f;
    for (int i = 0; i < 64; ++i) b.tracers.push_back(b.thing(art.cube, glow));
    glow.emissive = kThreat;
    const MeshRef decal = art.make ? art.make(threatDecal()) : nullptr;
    for (int i = 0; i < 2; ++i) b.lines.push_back(b.thing(art.cube, glow));
    for (int i = 0; i < 6; ++i) b.landings.push_back({b.thing(decal, threatPaint(art.warnRing, kThreat, 2.6f)), b.thing(decal, threatPaint(art.warnClose, kThreat, 3.0f)), b.thing(art.sphere, hole)});
    glow.emissive = kColdGlow;
    glow.emissiveIntensity = 30.0f;
    b.beam = b.thing(art.cube, glow);
}

// What leaves the muzzle: metres across, light, puffs of smoke. In the order of WeaponId.
struct Blast {
    float size, light;
    int smoke;
};
static constexpr std::array<Blast, kWeaponCount> kBlasts{{
    {0.12f, 12.0f, 4},  // Halyard
    {0.19f, 22.0f, 14}, // Scupper
    {0.085f, 7.0f, 4},  // Bodkin
    {0.11f, 11.0f, 4},  // Gaff
    {0.075f, 6.0f, 3},  // Sprat
    {0.15f, 14.0f, 8},  // Fid
    {0.16f, 17.0f, 9},  // Longshore
    {0.18f, 19.0f, 9},  // Windlass
    {0.14f, 14.0f, 4},  // Donkey
    {0.15f, 16.0f, 6},  // Keelson
    {0.25f, 28.0f, 20}, // Bollard
    {0.03f, 1.2f, 5},   // Kedge: its tube swallows it
}};

void Effects::play(const FxEvent& e, const vec3& muzzle) {
    if (!m) return;
    Impl& b = *m;
    const vec3 n = glm::length(e.normal) > 1e-4f ? glm::normalize(e.normal) : math::kUp;
    const vec3 at = e.position;
    switch (e.type) {
    case Fx::MuzzleFlash: { // normal: the way the gun points
        const Blast& blast = kBlasts[static_cast<size_t>(math::clamp(e.value, 0, static_cast<int>(kWeaponCount) - 1))];
        b.flash(muzzle, n, blast.size, blast.light, kFlash, 0.045f, true).own = true;
        b.puff(kGunSmoke, muzzle + n * 0.05f, n, blast.smoke);
        break;
    }
    case Fx::RobotMuzzle:
        b.flash(at, n, 0.16f, 14.0f, kColdGlow, 0.05f, true);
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
        b.puff(kSplash, at, math::kUp, 5 + static_cast<int>(14.0f * s));
        b.puff(kDrops, at, math::kUp, 6 + static_cast<int>(26.0f * s));
        break;
    }
    case Fx::Stroke: b.puff(kSplash, at, math::kUp, 5); break;
    case Fx::Land:
        if (e.strength > 0.25f) b.puff(kDust, at + vec3(0, 0.05f, 0), math::kUp, 3 + static_cast<int>(9.0f * math::saturate(e.strength)));
        break;
    case Fx::Slide: b.puff(kDust, at + vec3(0, 0.08f, 0), math::kUp, 10); break;
    case Fx::Roll: b.puff(kDust, at + vec3(0, 0.05f, 0), math::kUp, 6); break;
    case Fx::BoardDown: b.puff(kDust, vec3(at.x, at.y * 0.5f, at.z), math::kUp, 6); break;
    case Fx::GadgetLand: b.puff(kDust, at + n * 0.03f, n, 5); break;
    case Fx::BellStroke: b.flash(at + vec3(0, 0.3f, 0), math::kUp, 0.02f, 1.5f, kAmberGlow, 0.08f); break;
    case Fx::FogBurst: // the cloud itself is GadgetView's
        b.puff(kSplash, at + vec3(0, 0.15f, 0), math::kUp, 24);
        b.puff(kGunSmoke, at + vec3(0, 0.2f, 0), math::kUp, 20);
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
        const float wide = bullet.robot ? 0.045f : gunLike(bullet.weapon) == kScupper ? 0.014f : 0.020f;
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

void Effects::update(float dt, const vec3* muzzle) {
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
        if (!on) {
            for (const Entity e : {f.star, f.jet}) b.show(e, false);
            continue;
        }
        const vec3 moved = f.own && muzzle ? *muzzle - f.at : vec3(0.0f);
        f.at += moved;
        const float less = std::exp(-18.0f * dt);
        Transform &star = world.get<Transform>(f.star), &jet = world.get<Transform>(f.jet);
        star.position += moved, star.scale *= less;
        jet.scale *= less;
        jet.position = f.at + f.direction * (0.5f * jet.scale.y); // its foot stays in the muzzle
        world.setTransformImmediate(f.light, Transform{f.at + f.direction * 0.1f});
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
        for (const Entity e : {f.star, f.jet}) b.show(e, false);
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
