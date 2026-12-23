#include "RocketView.h"
#include <algorithm>

namespace wl {

namespace {

constexpr size_t kMarks = 36, kRockets = 18; // four salvos and two
constexpr float kLong = 0.45f, kThick = 0.09f, kTail = 0.55f, kStoppedRadius = 0.35f;
const vec3 kThreat = color::hex(0xff2413), kHot = color::hex(0xffc27a);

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

// Along `way`, with -Z in front.
quat along(const vec3& way) { return math::fromYawPitch(std::atan2(-way.x, -way.z), std::asin(math::clamp(way.y, -1.0f, 1.0f))); }

ParticleEmitter smokeTrail() {
    ParticleEmitter e = ParticleEmitter::preset("smoke");
    e.autoPlay = e.prewarm = false;
    e.rate = 150.0f; // a puff every 0.3 m at 45 m/s
    e.maxParticles = 200;
    e.lifetime = {0.55f, 1.15f};
    e.speed = {0.05f, 0.35f};
    e.radius = 0.03f;
    e.angle = 80.0f;
    e.drag = 1.5f;
    // Codex's smoke: 16 frames that grow and fade by themselves.
    e.texture = "fx/fx_smoke_sheet.png";
    e.flipbookColumns = e.flipbookRows = 4;
    e.blendFrames = true;
    e.size = {0.42f, 0.66f};
    e.sizeOverLife = FloatCurve{{0.0f, 0.8f}, {1.0f, 1.3f}};
    e.softness = 0.1f;
    e.lit = 1.0f;
    e.roundness = 1.0f;
    e.colorOverLife = ColorGradient{{0.0f, vec4(0.72f, 0.71f, 0.69f, 0.0f)}, {0.06f, vec4(0.68f, 0.67f, 0.66f, 0.85f)}, {0.5f, vec4(0.62f, 0.62f, 0.62f, 0.6f)}, {1.0f, vec4(0.60f, 0.60f, 0.60f, 0.4f)}};
    return e;
}

} // namespace

struct RocketView::Impl {
    struct Mark { Entity ring = kNullEntity, closing = kNullEntity, centre = kNullEntity; };
    struct Flyer {
        Entity body = kNullEntity, tail = kNullEntity, smoke = kNullEntity;
        int salvo = -1, number = -1; // the rocket it draws
        bool flying = false, ends = false, seen = false; // ends: the last stretch of smoke is still to come
        vec3 at{0.0f}, lands{0.0f};
        u64 used = 0;
    };
    World* world = nullptr;
    std::vector<Mark> marks;
    std::vector<Flyer> flyers;
    ParticleEmitter look;
    u64 uses = 0;

    Entity thing(const MeshRef& mesh, const Material& material) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, material).visible = false;
        return e;
    }
    void show(Entity e, bool on) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->visible = on;
    }
    void glow(Entity e, float power) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->material.emissiveIntensity = power;
    }

    // The one that draws this rocket, or the one that has been free longest.
    Flyer* flyer(const Rocket& r) {
        Flyer* best = nullptr;
        for (Flyer& f : flyers) {
            if (f.flying && f.salvo == r.salvo && f.number == r.number) return &f;
            if (!f.flying && !f.ends && (!best || f.used < best->used)) best = &f;
        }
        if (!best) return nullptr;
        best->salvo = r.salvo;
        best->number = r.number;
        best->flying = true;
        best->used = ++uses;
        // A fresh emitter at the mouth of the tube, so nothing trails from where it was used before.
        best->at = r.from;
        world->setTransformImmediate(best->smoke, Transform{r.from});
        ParticleEmitter& e = world->get<ParticleEmitter>(best->smoke);
        e = look;
        e.seed = static_cast<int>(1 + uses % 100000);
        e.play();
        return best;
    }
};

void RocketView::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    b.look = smokeTrail();
    Material red;
    red.color = vec4(0.0f, 0.0f, 0.0f, 1.0f);
    red.unlit = true;
    red.castShadows = false;
    red.emissive = kThreat;
    red.emissiveIntensity = 7.0f;
    // Thin: nine of them overlap.
    const MeshRef ring = art.make ? art.make(flatRing(56, 0.965f)) : nullptr, closing = art.make ? art.make(flatRing(48, 0.95f)) : nullptr,
                  disc = art.make ? art.make(flatRing(20, 0.0f)) : nullptr;
    for (size_t i = 0; i < kMarks; ++i) b.marks.push_back({b.thing(ring, red), b.thing(closing, red), b.thing(disc, red)});
    Material dark;
    dark.color = vec4(0.06f, 0.06f, 0.065f, 1.0f);
    dark.roughness = 0.6f;
    Material hot = red;
    hot.emissive = kHot;
    hot.emissiveIntensity = 26.0f;
    for (size_t i = 0; i < kRockets; ++i) {
        Impl::Flyer f;
        f.body = b.thing(art.cylinder, dark);
        f.tail = b.thing(art.sphere, hot);
        f.smoke = world.create(Transform{});
        world.add<NoInterpolation>(f.smoke);
        world.add<ParticleEmitter>(f.smoke, b.look);
        b.flyers.push_back(f);
    }
}

void RocketView::draw(const Rockets& rockets, float alpha, float radius) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    const quat level(1, 0, 0, 0);

    // --- Smoke of the ones that burst since the last frame ---
    for (Impl::Flyer& f : b.flyers) {
        f.seen = false;
        if (!f.ends) continue;
        world.get<ParticleEmitter>(f.smoke).stop();
        f.ends = false;
    }

    size_t used = 0;
    for (const Rocket& r : rockets.all()) {
        // --- Its mark, until it bursts ---
        if (used < b.marks.size()) {
            const Impl::Mark& k = b.marks[used++];
            const float left = r.left(), size = r.stopped ? std::min(kStoppedRadius, radius) : radius;
            // Each one a little higher than the one before, so they don't flicker where they cross.
            const vec3 ground = r.mark() + vec3(0, 0.022f + 0.003f * static_cast<float>(r.number) + 0.0015f * static_cast<float>(r.salvo % 2), 0);
            const auto flat = [&](Entity e, float height, float across, float power) {
                world.get<Transform>(e) = Transform{ground + vec3(0, height, 0), level, vec3(across, 1.0f, across)};
                b.glow(e, power);
                b.show(e, true);
            };
            flat(k.ring, 0.0f, size, 5.0f);
            flat(k.closing, 0.0005f, std::max(size * left, 0.02f), math::lerp(12.0f, 5.0f, left)); // brighter as it comes
            flat(k.centre, 0.001f, r.stopped ? 0.05f : 0.09f, math::lerp(12.0f, 5.0f, left));
        }
        if (r.state != Rocket::State::Flying) continue;
        // --- The rocket ---
        Impl::Flyer* f = b.flyer(r);
        if (!f) continue;
        const vec3 at = r.at(alpha), way = glm::length(r.way) > 1e-4f ? glm::normalize(r.way) : math::kForward;
        f->seen = true;
        f->at = at;
        f->lands = r.lands;
        const quat turn = along(way);
        world.get<Transform>(f->body) = Transform{at, turn * glm::angleAxis(-0.5f * math::kPi, math::kRight), vec3(kThick, kLong, kThick)};
        world.get<Transform>(f->tail) = Transform{at - way * (0.5f * kLong + 0.35f * kTail), turn, vec3(0.8f * kThick, 0.8f * kThick, kTail)};
        b.show(f->body, true);
        b.show(f->tail, true);
        // The emitter's first update has to find it at the tube: from there on it fills in the way between.
        if (world.get<ParticleEmitter>(f->smoke).started()) world.get<Transform>(f->smoke).position = at - way * (0.5f * kLong);
    }
    for (size_t i = used; i < b.marks.size(); ++i)
        for (const Entity e : {b.marks[i].ring, b.marks[i].closing, b.marks[i].centre}) b.show(e, false);

    // --- Gone: its smoke goes on to where it burst, and stays ---
    for (Impl::Flyer& f : b.flyers) {
        if (!f.flying || f.seen) continue;
        f.flying = false;
        b.show(f.body, false);
        b.show(f.tail, false);
        if (glm::length(f.lands - f.at) < 6.0f) { // else it did not get there: everything started over
            world.get<Transform>(f.smoke).position = f.lands;
            f.ends = true;
        } else {
            world.get<ParticleEmitter>(f.smoke).stop();
        }
    }
}

void RocketView::clear() {
    if (!m) return;
    Impl& b = *m;
    for (const Impl::Mark& k : b.marks)
        for (const Entity e : {k.ring, k.closing, k.centre}) b.show(e, false);
    for (Impl::Flyer& f : b.flyers) {
        b.world->get<ParticleEmitter>(f.smoke).stop(true);
        b.show(f.body, false);
        b.show(f.tail, false);
        f.flying = f.ends = f.seen = false;
        f.salvo = f.number = -1;
        f.used = 0;
    }
}

} // namespace wl
