#include "RocketView.h"
#include "Props.h"
#include "ThreatFx.h"
#include <algorithm>

namespace wl {

namespace {

constexpr size_t kMarks = 58, kRockets = 40; // a Locker's four salvos and two, and all of a Gantry's
constexpr float kLong = 0.45f, kThick = 0.09f, kTail = 0.55f, kStoppedRadius = 0.35f;
constexpr float kBigger = 1.45f; // a Gantry's missile, against a Locker's rocket
const vec3 kFlame = color::hex(0xffe6c8);

// Along `way`, with -Z in front.
quat along(const vec3& way) { return math::fromYawPitch(std::atan2(-way.x, -way.z), std::asin(math::clamp(way.y, -1.0f, 1.0f))); }

// The smoke of all of them is one emitter, so it is one draw. A puff every kPuffEvery metres, or fewer when so many fly
// that the smoke would run out: never more than kMostSmoke are alive.
constexpr float kPuffEvery = 0.45f, kSmokeLasts = 1.3f; // m; s on average
constexpr int kMostSmoke = 280;

ParticleEmitter smokeTrail() {
    ParticleEmitter e;
    e.autoPlay = e.looping = false; // emit() only
    e.rate = 0.0f;
    e.maxParticles = kMostSmoke;
    e.recycle = true;
    e.splitDepth = 5.0f;
    e.blend = ParticleBlend::Alpha;
    // Drawn out along the way it flies: the pieces lie in one another and make one thread, which frays as it widens.
    e.texture = "fx/fx_gas_smoke.png";
    e.gas = true;
    e.flipbookColumns = e.flipbookRows = 8;
    e.blendFrames = e.mirror = true;
    e.renderMode = ParticleRenderMode::Stretched;
    e.stretch = 4.5f;
    e.lifetime = {0.9f, 1.7f};
    e.speed = {0.22f, 0.34f};
    e.radius = 0.02f;
    e.angle = 7.0f;
    e.size = {0.30f, 0.42f};
    e.sizeOverLife = FloatCurve{{0.0f, 0.55f}, {0.25f, 1.1f}, {1.0f, 2.5f}};
    e.rotation = {0.0f, 0.0f};
    e.softness = 0.25f;
    e.lit = 1.0f;
    e.colorOverLife = ColorGradient{{0.0f, vec4(0.80f, 0.79f, 0.78f, 0.75f)}, {0.12f, vec4(0.76f, 0.76f, 0.75f, 0.62f)}, {0.5f, vec4(0.74f, 0.74f, 0.74f, 0.28f)}, {1.0f, vec4(0.72f, 0.72f, 0.72f, 0.0f)}};
    return e;
}

} // namespace

struct RocketView::Impl {
    struct Mark { Entity ring = kNullEntity, closing = kNullEntity; };
    struct Flyer {
        std::vector<Entity> small, big; // a Locker's rocket and a Gantry's missile, a mesh for each material
        Entity tail = kNullEntity;
        int salvo = -1, number = -1; // the rocket it draws
        bool flying = false, seen = false;
        vec3 at{0.0f}, lands{0.0f}, smoked{0.0f}; // smoked: how far its smoke has come
        u64 used = 0;
    };
    World* world = nullptr;
    std::vector<Mark> marks;
    std::vector<Flyer> flyers;
    Entity smoke = kNullEntity;
    u64 uses = 0;
    bool modelled = false; // else a cylinder stands in

    Entity thing(const MeshRef& mesh, const Material& material) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, material).visible = false;
        return e;
    }
    void show(Entity e, bool on) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->visible = on;
    }
    void hide(const Flyer& f) {
        for (const auto* body : {&f.small, &f.big})
            for (const Entity e : *body) show(e, false);
        show(f.tail, false);
    }
    void glow(Entity e, float power) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->material.emissiveIntensity = power;
    }

    // The one that draws this rocket, or the one that has been free longest.
    Flyer* flyer(const Rocket& r) {
        Flyer* best = nullptr;
        for (Flyer& f : flyers) {
            if (f.flying && f.salvo == r.salvo && f.number == r.number) return &f;
            if (!f.flying && (!best || f.used < best->used)) best = &f;
        }
        if (!best) return nullptr;
        best->salvo = r.salvo;
        best->number = r.number;
        best->flying = true;
        best->used = ++uses;
        best->at = best->smoked = r.from; // the mouth of the tube
        return best;
    }

    // Smoke along the way it went since the last puff.
    void trail(Flyer& f, const vec3& to, float every) {
        const vec3 way = to - f.smoked;
        const float length = glm::length(way);
        const int n = static_cast<int>(length / every);
        if (n <= 0 || length > 30.0f) return;
        ParticleSpray s;
        s.from = f.smoked;
        s.to = f.smoked + way * (every * static_cast<float>(n) / length);
        s.count = n;
        s.up = way / length;
        world->get<ParticleEmitter>(smoke).emit(s);
        f.smoked = s.to;
    }
};

void RocketView::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    b.smoke = world.create(Transform{});
    world.add<NoInterpolation>(b.smoke);
    world.add<ParticleEmitter>(b.smoke, smokeTrail());
    const MeshRef flat = art.make ? art.make(threatDecal()) : nullptr;
    for (size_t i = 0; i < kMarks; ++i) b.marks.push_back({b.thing(flat, threatPaint(art.warnRing, kThreat, 2.0f)), b.thing(flat, threatPaint(art.warnClose, kThreat, 2.0f))});
    Material dark;
    dark.color = vec4(0.06f, 0.06f, 0.065f, 1.0f);
    dark.roughness = 0.6f;
    Material hot;
    hot.color = vec4(0, 0, 0, 1);
    hot.unlit = true;
    hot.castShadows = false;
    hot.emissive = kFlame;
    hot.emissiveIntensity = 22.0f;
    const auto bodies = [&](const char* name) {
        std::vector<Entity> out;
        if (const Prop* p = art.props ? art.props->find(name) : nullptr)
            for (const PropPart& part : p->parts) out.push_back(b.thing(part.mesh, part.material));
        if (out.empty()) out.push_back(b.thing(art.cylinder, dark));
        return out;
    };
    b.modelled = art.props && art.props->find("shot_rocket") && art.props->find("shot_missile");
    for (size_t i = 0; i < kRockets; ++i) {
        Impl::Flyer f;
        f.small = bodies("shot_rocket");
        f.big = bodies("shot_missile");
        f.tail = b.thing(art.sphere, hot);
        b.flyers.push_back(f);
    }
}

void RocketView::draw(const Rockets& rockets, float alpha) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;

    int flying = 0;
    for (const Rocket& r : rockets.all()) flying += r.state == Rocket::State::Flying;
    // They go 45 m in a second, each puff lasts kSmokeLasts.
    const float every = std::max(kPuffEvery, 45.0f * kSmokeLasts * static_cast<float>(flying) / static_cast<float>(kMostSmoke));
    for (Impl::Flyer& f : b.flyers) f.seen = false;

    size_t used = 0;
    for (const Rocket& r : rockets.all()) {
        // --- Its mark, until it bursts ---
        if (used < b.marks.size()) {
            const Impl::Mark& k = b.marks[used++];
            const float left = r.left(), radius = r.kind.radius, size = r.stopped ? std::min(kStoppedRadius, radius) : radius;
            // Each one a little higher than the one before, so they don't flicker where they cross.
            const vec3 ground = r.mark() + vec3(0, 0.022f + 0.003f * static_cast<float>(r.number) + 0.0015f * static_cast<float>(r.salvo % 2), 0);
            const quat lies = glm::rotation(math::kUp, r.up);
            const auto flat = [&](Entity e, float height, float across, float power) {
                world.get<Transform>(e) = Transform{ground + vec3(0, height, 0), lies, vec3(across, 1.0f, across)};
                b.glow(e, power);
                b.show(e, true);
            };
            flat(k.ring, 0.0f, size, math::lerp(3.4f, 1.6f, left)); // brighter as it comes
            flat(k.closing, 0.0005f, std::max(size * left, 0.04f), math::lerp(3.6f, 2.0f, left));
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
        const bool big = r.kind.arc >= 0.0f; // they come down from above
        const float size = big ? kBigger : 1.0f, end = 0.5f * kLong * size;
        for (const Entity e : big ? f->big : f->small) {
            world.get<Transform>(e) = b.modelled ? Transform{at, turn, vec3(1.0f)} : Transform{at, turn * glm::angleAxis(-0.5f * math::kPi, math::kRight), vec3(kThick * size, kLong * size, kThick * size)};
            b.show(e, true);
        }
        world.get<Transform>(f->tail) = Transform{at - way * (end + 0.35f * kTail * size), turn, vec3(0.7f * kThick * size, 0.7f * kThick * size, kTail * size)};
        b.show(f->tail, true);
        b.trail(*f, at - way * end, every);
    }
    for (size_t i = used; i < b.marks.size(); ++i)
        for (const Entity e : {b.marks[i].ring, b.marks[i].closing}) b.show(e, false);

    // --- Gone: its smoke goes on to where it burst, and stays ---
    for (Impl::Flyer& f : b.flyers) {
        if (!f.flying || f.seen) continue;
        f.flying = false;
        b.hide(f);
        if (glm::length(f.lands - f.at) < 6.0f) b.trail(f, f.lands, every); // else it did not get there: everything started over
    }
}

void RocketView::clear() {
    if (!m) return;
    Impl& b = *m;
    for (const Impl::Mark& k : b.marks)
        for (const Entity e : {k.ring, k.closing}) b.show(e, false);
    b.world->get<ParticleEmitter>(b.smoke).clear();
    for (Impl::Flyer& f : b.flyers) {
        b.hide(f);
        f.flying = f.seen = false;
        f.salvo = f.number = -1;
        f.used = 0;
    }
}

} // namespace wl
