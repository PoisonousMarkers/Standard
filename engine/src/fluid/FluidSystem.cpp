#include "fluid/FluidSystem.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/Renderer.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>

namespace sd {

namespace {

constexpr float kMaxBodyKick = 3.0f;     // m/s a liquid may add to a body in one step
constexpr float kSleepSpeed2 = 0.003f;   // mean speed^2 below which a liquid counts as calm
constexpr int kSleepSteps = 90;          // calm steps before it sleeps
constexpr u64 kCacheSteps = 600;         // unused cached shapes are dropped after this many steps
constexpr int kMaxRippleResolution = 256;

// World pose of an entity (through its parents).
Transform worldPose(const World& world, Entity e, const Transform& local) {
    if (world.has<Parent>(e)) return Transform::fromMatrix(world.worldMatrix(e));
    return local;
}

size_t hashBytes(size_t seed, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    size_t h = seed ^ 0xcbf29ce484222325ull;
    for (size_t i = 0; i < size; ++i) {
        h ^= bytes[i];
        h *= 0x100000001b3ull;
    }
    return h;
}
template <typename T> size_t hashValue(size_t seed, const T& value) { return hashBytes(seed, &value, sizeof(T)); }

float colliderVolume(const FluidCollider& c) {
    switch (c.shape) {
    case FluidCollider::Shape::Box: return 8.0f * c.halfExtents.x * c.halfExtents.y * c.halfExtents.z;
    case FluidCollider::Shape::Sphere: return 4.0f / 3.0f * math::kPi * c.radius * c.radius * c.radius;
    case FluidCollider::Shape::Capsule:
        return math::kPi * c.radius * c.radius * (2.0f * c.halfHeight) + 4.0f / 3.0f * math::kPi * c.radius * c.radius * c.radius;
    default: {
        if (!c.data) return 1.0f;
        const vec3 size = c.data->bounds.max - c.data->bounds.min;
        return 0.6f * size.x * size.y * size.z;
    }
    }
}

u32 nextRandom(u32& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
float randomSigned(u32& state) { return static_cast<float>(nextRandom(state) & 0xffffff) / static_cast<float>(0x800000) - 1.0f; }

// A WaterVolume placed in the world.
struct WaterFrame {
    vec3 centre{0.0f};
    float yaw = 0.0f;
    float cosYaw = 1.0f, sinYaw = 0.0f;
    vec2 half{1.0f};
    float depth = 1.0f;
    float fade = 1.0f; // metres from the border over which the waves die away

    // World point to the volume's own X / Z.
    vec2 toLocal(const vec3& p) const {
        const float dx = p.x - centre.x, dz = p.z - centre.z;
        return {dx * cosYaw - dz * sinYaw, dx * sinYaw + dz * cosYaw};
    }
    bool covers(const vec3& p) const {
        const vec2 l = toLocal(p);
        return std::abs(l.x) <= half.x && std::abs(l.y) <= half.y;
    }
    // The waves' strength at a world point: 0 on the volume's border, 1 inside (the
    // surface meets the shore at its resting level). The same as waterEdge in the shader.
    float edge(const vec3& p) const {
        const vec2 d = half - glm::abs(toLocal(p));
        return std::clamp(std::min(d.x, d.y) / fade, 0.0f, 1.0f);
    }
    // Half extents of the world-axis box around the (turned) volume.
    vec2 worldHalf() const {
        return {std::abs(cosYaw) * half.x + std::abs(sinYaw) * half.y, std::abs(sinYaw) * half.x + std::abs(cosYaw) * half.y};
    }
};

WaterFrame waterFrame(const World& world, Entity e, const Transform& local, const WaterVolume& water) {
    const Transform pose = worldPose(world, e, local);
    WaterFrame f;
    f.centre = pose.position;
    // Only the turn around Y counts: water stays level.
    const vec3 forward = pose.rotation * vec3(1.0f, 0.0f, 0.0f);
    f.yaw = std::atan2(-forward.z, forward.x);
    f.cosYaw = std::cos(f.yaw);
    f.sinYaw = std::sin(f.yaw);
    f.half = glm::max(glm::abs(water.size * vec2(pose.scale.x, pose.scale.z)) * 0.5f, vec2(0.01f));
    f.depth = std::max(std::abs(water.depth * pose.scale.y), 0.01f);
    f.fade = std::clamp(water.waveLength * 0.3f, 0.01f, std::max(std::min(f.half.x, f.half.y) * 0.5f, 0.01f));
    return f;
}

WaterWaves waterWaves(const WaterFrame& frame, const WaterVolume& water) {
    return WaterWaves::build(water.waveHeight, water.waveLength, water.waveSpeed, water.windAngle - glm::degrees(frame.yaw));
}

} // namespace

size_t FluidSystem::ShapeKeyHash::operator()(const ShapeKey& k) const {
    size_t h = hashValue(0, k.geometry);
    h = hashValue(h, k.type);
    return hashValue(h, k.scale);
}

FluidSystem::FluidSystem(World& world, PhysicsWorld& physics) : m_world(&world), m_physics(&physics) {
    // World::render finds the system of its world here.
    world.registry().ctx().emplace<FluidSystem*>(this);
}

FluidSystem::~FluidSystem() {
    if (FluidSystem** self = m_world->registry().ctx().find<FluidSystem*>(); self && *self == this) *self = nullptr;
}

bool FluidSystem::anything() const {
    const World& world = *m_world;
    auto fluids = world.view<const Fluid>();
    auto waters = world.view<const WaterVolume>();
    return fluids.begin() != fluids.end() || waters.begin() != waters.end() || !m_fluids.empty() || !m_waters.empty();
}

template <typename Fn> void FluidSystem::forEachFluid(Entity only, Fn&& fn) {
    if (only != kNullEntity) {
        if (auto it = m_fluids.find(only); it != m_fluids.end()) fn(it->first, *it->second);
        return;
    }
    for (auto& [e, state] : m_fluids) fn(e, *state);
}
template <typename Fn> void FluidSystem::forEachFluid(Entity only, Fn&& fn) const {
    if (only != kNullEntity) {
        if (auto it = m_fluids.find(only); it != m_fluids.end()) fn(it->first, *it->second);
        return;
    }
    for (const auto& [e, state] : m_fluids) fn(e, *state);
}

// ---------------------------------------------------------------------------------------
// Keeping the runtime state in step with the components
// ---------------------------------------------------------------------------------------

void FluidSystem::applySettings(FluidState& state, const Fluid& fluid) const {
    FluidSolverParams& p = state.solver.params;
    p.radius = std::clamp(fluid.particleRadius, 0.005f, 2.0f);
    p.viscosity = fluid.viscosity;
    p.cohesion = fluid.cohesion;
    p.vorticity = fluid.vorticity;
    p.friction = fluid.friction;
    p.drag = fluid.drag;
    p.density = std::max(fluid.density, 1.0f);
    p.gravity = m_physics->gravity() * fluid.gravityScale;
    p.substeps = fluid.substeps;
    p.iterations = fluid.iterations;
    state.solver.setJobSystem(m_jobs);
}

void FluidSystem::seed(Entity e, FluidState& state, const Fluid& fluid) {
    state.solver.clear();
    applySettings(state, fluid);
    state.anchor = vec3(m_world->worldMatrix(e)[3]);
    state.stepped = false;
    state.asleep = false;
    state.calmSteps = 0;
    const vec3 size = glm::abs(fluid.fillSize);
    if (size.x > 0.0f && size.y > 0.0f && size.z > 0.0f && fluid.maxParticles > 0) {
        const vec3 centre = state.anchor + fluid.fillOffset;
        state.solver.addBox(AABB::fromCenterHalf(centre, size * 0.5f), vec3(0.0f), static_cast<size_t>(fluid.maxParticles));
    }
    state.lastCount = state.solver.count();
}

void FluidSystem::syncFluids() {
    World& world = *m_world;
    for (auto [e, t, fluid] : world.view<Transform, Fluid>().each()) {
        if (world.pendingDestroy(e)) continue;
        std::unique_ptr<FluidState>& slot = m_fluids[e];
        if (!slot) {
            slot = std::make_unique<FluidState>();
            seed(e, *slot, fluid);
        } else {
            FluidState& state = *slot;
            const Fluid& old = state.settings;
            // The particle size cannot change under a liquid; an untouched fill follows
            // its settings and its entity (the editor moves and resizes it freely).
            const bool resized = old.particleRadius != fluid.particleRadius;
            const bool refill = !state.stepped && (old.fillSize != fluid.fillSize || old.fillOffset != fluid.fillOffset ||
                                                   old.maxParticles != fluid.maxParticles ||
                                                   vec3(world.worldMatrix(e)[3]) != state.anchor);
            if (resized || refill) seed(e, state, fluid);
            else if (!(old == fluid)) state.asleep = false; // any other edit: look again
        }
        slot->settings = fluid;
    }
    for (auto it = m_fluids.begin(); it != m_fluids.end();) {
        if (!world.valid(it->first) || world.pendingDestroy(it->first) || !world.has<Fluid>(it->first)) it = m_fluids.erase(it);
        else ++it;
    }
}

void FluidSystem::syncWaters() {
    World& world = *m_world;
    for (auto [e, t, water] : world.view<Transform, WaterVolume>().each()) {
        if (world.pendingDestroy(e)) continue;
        std::unique_ptr<WaterState>& slot = m_waters[e];
        if (!slot) slot = std::make_unique<WaterState>();
        slot->settings = water;
    }
    for (auto it = m_waters.begin(); it != m_waters.end();) {
        if (!world.valid(it->first) || world.pendingDestroy(it->first) || !world.has<WaterVolume>(it->first)) it = m_waters.erase(it);
        else ++it;
    }
}

void FluidSystem::sync() {
    if (!anything()) return;
    syncFluids();
    syncWaters();
}

void FluidSystem::advancePreview(float dt) {
    if (dt <= 0.0f || !anything()) return;
    m_time += dt;
    m_lastDt = 0.0f; // nothing to blend between: render() shows the clock as it is
}

void FluidSystem::reset() {
    m_fluids.clear();
    m_waters.clear();
    m_emitters.clear();
    m_drained.clear();
    m_floaters.clear();
    m_time = 0.0f;
    sync();
}

Entity FluidSystem::defaultFluid() const {
    // The lowest entity id, so the choice does not depend on the map's order.
    Entity best = kNullEntity;
    for (const auto& [e, state] : m_fluids)
        if (best == kNullEntity || entt::to_integral(e) < entt::to_integral(best)) best = e;
    return best;
}

// ---------------------------------------------------------------------------------------
// Colliders from the scene
// ---------------------------------------------------------------------------------------

void FluidSystem::gatherColliders() {
    SD_PROFILE_SCOPE("Fluid: colliders");
    World& world = *m_world;
    m_colliders.clear();
    m_owners.clear();

    // Water volumes only act on what floats. The rest is for particle liquid: without any,
    // a level's hundreds of static bodies are not worth a look every step.
    const bool solids = !m_fluids.empty();
    auto bodies = world.view<Transform, RigidBody, CollisionShape>();
    if (solids && bodies.begin() != bodies.end()) m_physics->sync(); // bodies of new entities exist from here on
    std::vector<vec3> triangles;
    const auto gather = [&](Entity e, const Transform& t, const RigidBody& rb, const CollisionShape& shape) {
        const bool dynamic = rb.type == RigidBody::Type::Dynamic;
        if (rb.isSensor || (!solids && !dynamic) || world.pendingDestroy(e)) return;
        const bool moves = rb.type != RigidBody::Type::Static;
        const vec3 velocity = moves ? m_physics->linearVelocity(e) : vec3(0.0f); // a new entity gets its body here at the latest
        const Transform pose = worldPose(world, e, t);
        const vec3 s = glm::abs(pose.scale);
        const vec3 centre = pose.position + pose.rotation * (shape.offset * pose.scale);
        FluidCollider c;
        bool made = false;
        switch (shape.type) {
        case CollisionShape::Type::Box:
            c = FluidCollider::box(centre, pose.rotation, glm::max(glm::abs(shape.halfExtents) * s, vec3(1e-3f)));
            made = true;
            break;
        case CollisionShape::Type::Sphere:
            c = FluidCollider::sphere(centre, std::max(std::abs(shape.radius) * std::max(s.x, std::max(s.y, s.z)), 1e-3f));
            made = true;
            break;
        case CollisionShape::Type::Capsule: {
            const float radius = std::max(std::abs(shape.radius) * std::max(s.x, s.z), 1e-3f);
            const float halfHeight = std::abs(shape.halfHeight) * s.y;
            c = halfHeight > 1e-3f ? FluidCollider::capsule(centre, pose.rotation, radius, halfHeight) : FluidCollider::sphere(centre, radius);
            made = true;
            break;
        }
        case CollisionShape::Type::ConvexHull:
        case CollisionShape::Type::Mesh: {
            // The triangles the physics body really has, in the body's own frame.
            const bool hull = shape.type == CollisionShape::Type::ConvexHull || dynamic;
            const ShapeKey key{shape.geometry.get(), hull ? 0 : 1, pose.scale};
            CachedShape& cached = m_shapes[key];
            if (!cached.data && shape.geometry) {
                triangles.clear();
                if (m_physics->bodyTriangles(e, triangles) && !triangles.empty()) {
                    const quat inverse = glm::conjugate(pose.rotation);
                    for (vec3& p : triangles) p = inverse * (p - pose.position);
                    if (hull) {
                        cached.data = FluidShapeData::hull(triangles);
                    } else {
                        std::vector<u32> indices(triangles.size());
                        for (size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<u32>(i);
                        cached.data = FluidShapeData::mesh(triangles, indices);
                    }
                    cached.keepAlive = shape.geometry;
                }
            }
            cached.lastUsed = m_step;
            if (cached.data) {
                c = hull ? FluidCollider::hull(pose.position, pose.rotation, cached.data) : FluidCollider::mesh(pose.position, pose.rotation, cached.data);
            } else {
                c = FluidCollider::box(centre, pose.rotation, vec3(0.5f) * s); // what the physics falls back to
            }
            made = true;
            break;
        }
        case CollisionShape::Type::HeightField: {
            const CollisionGeometry* g = shape.geometry.get();
            if (!g || g->heightSamples < 2 || g->heights.size() < static_cast<size_t>(g->heightSamples) * static_cast<size_t>(g->heightSamples)) break;
            const ShapeKey key{g, 2, vec3(1.0f)};
            CachedShape& cached = m_shapes[key];
            if (!cached.data) {
                cached.data = FluidShapeData::heightField(g->heights, g->heightSamples, g->heightCell);
                cached.keepAlive = shape.geometry;
            }
            cached.lastUsed = m_step;
            c = FluidCollider::heightField(pose.position, cached.data);
            made = true;
            // Tree trunks standing on it.
            for (const CollisionGeometry::Capsule& trunk : g->capsules) {
                const float radius = std::max(trunk.radius, 0.02f);
                const float halfHeight = std::max(trunk.height * 0.5f - radius, 0.01f);
                FluidCollider tc = FluidCollider::capsule(pose.position + trunk.base + vec3(0.0f, halfHeight + radius, 0.0f),
                                                          quat(1.0f, 0.0f, 0.0f, 0.0f), radius, halfHeight);
                tc.friction = rb.friction;
                tc.user = rb.layer;
                m_colliders.push_back(std::move(tc));
                m_owners.push_back({e, 0.0f, true});
            }
            break;
        }
        }
        if (!made) return;
        c.friction = rb.friction;
        c.user = rb.layer;
        ColliderOwner owner{e, 0.0f, true};
        if (moves) {
            c.linearVelocity = velocity;
            c.angularVelocity = m_physics->angularVelocity(e);
        }
        if (dynamic) {
            c.dynamic = true;
            owner.mass = rb.mass > 0.0f ? rb.mass : colliderVolume(c) * 1000.0f;
        }
        m_colliders.push_back(std::move(c));
        m_owners.push_back(owner);
    };
    if (solids) bodies.each(gather);
    else world.registry().view<Transform, RigidBody, CollisionShape>(entt::exclude<FixedInPlace>).each(gather); // those are thousands, and none floats

    if (solids) {
        // Plain Colliders on entities without a physics body: world-aligned boxes and spheres.
        world.forEachCollider([&](Entity e, const Collider& shape) {
            if (!shape.enabled || shape.isTrigger || world.pendingDestroy(e)) return;
            if (world.has<RigidBody>(e) && world.has<CollisionShape>(e)) return; // already there as a body
            const AABB box = world.colliderBounds(e, shape);
            FluidCollider c = shape.shape == Collider::Shape::Sphere
                                  ? FluidCollider::sphere(box.center(), box.halfExtents().x)
                                  : FluidCollider::box(box.center(), quat(1.0f, 0.0f, 0.0f, 0.0f), glm::max(box.halfExtents(), vec3(1e-3f)));
            c.user = shape.layer;
            m_colliders.push_back(std::move(c));
            m_owners.push_back({e, 0.0f, false});
        });

        for (FluidCollider c : m_userColliders) {
            c.updateBounds();
            c.dynamic = false; // nobody would take the push
            c.user = kLayerAll;
            m_colliders.push_back(std::move(c));
            m_owners.push_back({kNullEntity, 0.0f, false});
        }
    }

    if (m_step % 120 == 0) {
        for (auto it = m_shapes.begin(); it != m_shapes.end();) {
            if (m_step - it->second.lastUsed > kCacheSteps) it = m_shapes.erase(it);
            else ++it;
        }
        for (auto it = m_floaters.begin(); it != m_floaters.end();) {
            if (m_step - it->second.lastUsed > kCacheSteps) it = m_floaters.erase(it);
            else ++it;
        }
    }
}

// ---------------------------------------------------------------------------------------
// Emitters and drains
// ---------------------------------------------------------------------------------------

void FluidSystem::runEmitters(float dt) {
    World& world = *m_world;
    for (auto [e, t, emitter] : world.view<Transform, FluidEmitter>().each()) {
        if (world.pendingDestroy(e)) continue;
        EmitterState& es = m_emitters[e];
        Entity target = emitter.fluid;
        if (target == kNullEntity || !m_fluids.contains(target)) target = defaultFluid();
        auto found = m_fluids.find(target);
        if (!emitter.enabled || found == m_fluids.end()) {
            es.travelled = -1.0f; // the next time it is on, it pours at once
            continue;
        }
        FluidState& state = *found->second;
        if (!state.settings.simulate) continue;
        const float d = state.solver.spacing();
        const float speed = std::max(emitter.speed, 0.05f);
        if (es.travelled < 0.0f) es.travelled = d;
        else es.travelled += speed * dt;
        if (es.travelled < d) continue;

        const mat4 m = world.worldMatrix(e);
        const vec3 origin(m[3]);
        vec3 dir = mat3(m) * emitter.direction;
        const float len = glm::length(dir);
        dir = len > 1e-6f ? dir / len : vec3(0.0f, -1.0f, 0.0f);
        const vec3 other = std::abs(dir.y) < 0.9f ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f);
        const vec3 u = glm::normalize(glm::cross(dir, other));
        const vec3 v = glm::cross(dir, u);
        const float radius = std::max(emitter.radius, 0.0f);
        const int n = static_cast<int>(std::floor(radius / d));
        const float fan = std::tan(glm::radians(std::clamp(emitter.spread, 0.0f, 80.0f)));
        const size_t cap = static_cast<size_t>(std::max(state.settings.maxParticles, 0));
        if (es.random == 0) es.random = 1;
        bool full = false;
        // One disc of particles for every spacing the stream has moved on.
        while (es.travelled >= d && !full) {
            es.travelled -= d;
            const vec3 base = origin + dir * es.travelled;
            for (int j = -n; j <= n && !full; ++j)
                for (int i = -n; i <= n; ++i) {
                    const vec2 o(static_cast<float>(i) * d, static_cast<float>(j) * d);
                    if ((i != 0 || j != 0) && glm::length(o) > radius) continue;
                    if (emitter.limit > 0 && es.emitted >= static_cast<size_t>(emitter.limit)) {
                        full = true;
                        break;
                    }
                    // A little off the lattice, so the stream does not look combed.
                    const vec3 jitter = (u * randomSigned(es.random) + v * randomSigned(es.random) + dir * randomSigned(es.random)) * (d * 0.08f);
                    const vec3 outward = radius > 0.0f ? (u * o.x + v * o.y) / radius : vec3(0.0f);
                    const vec3 velocity = glm::normalize(dir + outward * fan) * speed;
                    if (!state.solver.add(base + u * o.x + v * o.y + jitter, velocity, cap)) {
                        full = true;
                        break;
                    }
                    ++es.emitted;
                }
        }
        if (full) es.travelled = std::min(es.travelled, d);
    }
    for (auto it = m_emitters.begin(); it != m_emitters.end();) {
        if (!world.valid(it->first) || !world.has<FluidEmitter>(it->first)) it = m_emitters.erase(it);
        else ++it;
    }
}

void FluidSystem::runDrains() {
    World& world = *m_world;
    for (auto [e, t, drain] : world.view<Transform, FluidDrain>().each()) {
        if (!drain.enabled || world.pendingDestroy(e)) continue;
        const mat4 m = world.worldMatrix(e);
        const mat4 inverse = glm::inverse(m);
        const vec3 half = glm::abs(drain.size) * 0.5f;
        // World box around the drain, to skip liquids that are nowhere near.
        AABB reach{vec3(std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::lowest())};
        for (int corner = 0; corner < 8; ++corner) {
            const vec3 local(corner & 1 ? half.x : -half.x, corner & 2 ? half.y : -half.y, corner & 4 ? half.z : -half.z);
            const vec3 p(m * vec4(local, 1.0f));
            reach.min = glm::min(reach.min, p);
            reach.max = glm::max(reach.max, p);
        }
        size_t removed = 0;
        forEachFluid(drain.fluid, [&](Entity, FluidState& state) {
            if (state.solver.empty() || !geom::overlaps(reach, state.solver.bounds())) return;
            const std::span<const vec3> positions = state.solver.positions();
            removed += state.solver.removeIf([&](size_t i) {
                const vec3 local(inverse * vec4(positions[i], 1.0f));
                return std::abs(local.x) <= half.x && std::abs(local.y) <= half.y && std::abs(local.z) <= half.z;
            });
        });
        if (removed) m_drained[e] += removed;
    }
}

// ---------------------------------------------------------------------------------------
// Stepping
// ---------------------------------------------------------------------------------------

void FluidSystem::stepFluid(Entity e, FluidState& state, const Fluid& fluid, float dt) {
    FluidSolver& solver = state.solver;
    applySettings(state, fluid);
    if (!fluid.simulate) {
        solver.rest();
        return;
    }

    // Old and fallen particles go first.
    if (!solver.empty() && (fluid.lifetime > 0.0f || solver.bounds().min.y < fluid.killHeight)) {
        const std::span<const float> ages = solver.ages();
        const std::span<const vec3> positions = solver.positions();
        const float lifetime = fluid.lifetime > 0.0f ? fluid.lifetime : std::numeric_limits<float>::max();
        solver.removeIf([&](size_t i) { return ages[i] > lifetime || positions[i].y < fluid.killHeight; });
    }
    if (solver.empty()) {
        state.lastCount = 0;
        state.stepMs = 0.0f;
        return;
    }

    // The colliders near the liquid, and whether any of them changed since the last step.
    state.colliders.clear();
    state.colliderSource.clear();
    AABB reach = solver.bounds();
    const float margin = solver.kernelRadius() + solver.params.maxSpeed * dt;
    reach.min -= vec3(margin);
    reach.max += vec3(margin);
    size_t signature = 0;
    for (size_t i = 0; i < m_colliders.size(); ++i) {
        const FluidCollider& c = m_colliders[i];
        if ((c.user & fluid.collidesWith) == 0 || !geom::overlaps(reach, c.bounds)) continue;
        state.colliders.push_back(c);
        state.colliders.back().dynamic = c.dynamic && fluid.pushBodies;
        state.colliderSource.push_back(static_cast<u32>(i));
        signature = hashValue(signature, c.position);
        signature = hashValue(signature, c.rotation);
        signature = hashValue(signature, c.halfExtents);
        signature = hashValue(signature, c.radius);
    }
    const vec3 boundsSize = glm::abs(fluid.boundsSize);
    if (boundsSize.x > 0.0f && boundsSize.y > 0.0f && boundsSize.z > 0.0f) {
        const vec3 centre = vec3(m_world->worldMatrix(e)[3]) + fluid.boundsOffset;
        state.colliders.push_back(FluidCollider::container(AABB::fromCenterHalf(centre, boundsSize * 0.5f)));
        state.colliderSource.push_back(std::numeric_limits<u32>::max());
        signature = hashValue(signature, centre);
        signature = hashValue(signature, boundsSize);
    }
    signature = hashValue(signature, solver.params.gravity);

    // Liquid that was just put inside something solid (a fill box over a rock, a spawn
    // through a wall) is dropped rather than shot out of it.
    {
        const std::span<const float> ages = solver.ages();
        const std::span<const vec3> positions = solver.positions();
        bool anyNew = false;
        for (const float age : ages) anyNew = anyNew || age == 0.0f;
        if (anyNew && !state.colliders.empty()) {
            const float skin = solver.params.radius * 0.5f;
            solver.removeIf([&](size_t i) {
                if (ages[i] != 0.0f) return false;
                for (const FluidCollider& c : state.colliders) {
                    if (c.shape == FluidCollider::Shape::Container || !c.bounds.contains(positions[i])) continue;
                    float distance = 0.0f;
                    vec3 normal;
                    if (c.distance(positions[i], 0.0f, distance, normal) && distance < -skin) return true;
                }
                return false;
            });
        }
    }

    const bool disturbed = solver.count() != state.lastCount || signature != state.colliderSignature;
    state.colliderSignature = signature;
    if (state.asleep && !disturbed) {
        state.stepMs = 0.0f;
        return;
    }
    state.asleep = false;

    solver.step(dt, state.colliders);
    state.stepped = true;
    state.stepMs = solver.stats().stepMs;
    state.lastCount = solver.count();

    // What the liquid pushed against the bodies goes to the physics.
    for (size_t i = 0; i < state.colliders.size(); ++i) {
        const FluidCollider& c = state.colliders[i];
        if (!c.dynamic || state.colliderSource[i] == std::numeric_limits<u32>::max()) continue;
        const ColliderOwner& owner = m_owners[state.colliderSource[i]];
        if (owner.mass <= 0.0f || owner.entity == kNullEntity) continue;
        vec3 impulse = c.impulse, angular = c.angularImpulse;
        const float size = glm::length(impulse);
        if (size <= 0.0f && glm::dot(angular, angular) <= 0.0f) continue;
        // A sleeping body is left alone by a liquid that only leans on it.
        if (m_physics->sleeping(owner.entity) && size < owner.mass * 0.05f) continue;
        const float limit = owner.mass * kMaxBodyKick;
        if (size > limit) {
            impulse *= limit / size;
            angular *= limit / size;
        }
        m_physics->addImpulseAt(owner.entity, impulse, c.position);
        m_physics->addAngularImpulse(owner.entity, angular);
    }

    state.calmSteps = solver.stats().meanSquareSpeed < kSleepSpeed2 && !disturbed ? state.calmSteps + 1 : 0;
    if (fluid.allowSleep && state.calmSteps > kSleepSteps) {
        state.asleep = true;
        state.calmSteps = 0;
        solver.rest();
    }
}

const FluidSystem::Floater& FluidSystem::floater(Entity e, const FluidCollider& shape) {
    size_t key = hashValue(0, shape.shape);
    key = hashValue(key, shape.halfExtents);
    key = hashValue(key, shape.radius);
    key = hashValue(key, shape.halfHeight);
    key = hashValue(key, shape.data.get());
    Floater& f = m_floaters[e];
    f.lastUsed = m_step;
    if (f.key == key && !f.points.empty()) return f;
    f.key = key;
    f.points.clear();
    // The shape at the origin, filled with a small lattice of points.
    FluidCollider local = shape;
    local.position = vec3(0.0f);
    local.rotation = quat(1.0f, 0.0f, 0.0f, 0.0f);
    local.updateBounds();
    const vec3 size = glm::max(local.bounds.max - local.bounds.min, vec3(1e-3f));
    const float longest = std::max(size.x, std::max(size.y, size.z));
    const float target = longest / 5.0f;
    const ivec3 n = glm::clamp(ivec3(glm::round(size / target)), ivec3(2), ivec3(6));
    const vec3 cell = size / vec3(n);
    for (int z = 0; z < n.z; ++z)
        for (int y = 0; y < n.y; ++y)
            for (int x = 0; x < n.x; ++x) {
                const vec3 p = local.bounds.min + (vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + 0.5f) * cell;
                float distance;
                vec3 normal;
                if (local.distance(p, 0.0f, distance, normal) && distance <= 0.0f) f.points.push_back(p);
            }
    if (f.points.empty()) f.points.push_back(local.bounds.center());
    const float pointVolume = cell.x * cell.y * cell.z;
    f.cell = std::cbrt(pointVolume);
    f.volume = pointVolume * static_cast<float>(f.points.size());
    return f;
}

void FluidSystem::stepWater(Entity e, WaterState& state, const WaterVolume& water, float dt) {
    World& world = *m_world;
    const WaterFrame frame = waterFrame(world, e, world.get<Transform>(e), water);
    state.waves = waterWaves(frame, water);
    const float crest = state.waves.maxHeight();

    // Ripples: a window of cells over the volume, following the focus point on big water.
    RippleGrid& ripples = state.ripples;
    if (water.ripples) {
        const float cell = std::clamp(water.rippleCell, 0.02f, 5.0f);
        const vec2 worldHalf = frame.worldHalf();
        const float span = 2.0f * std::max(worldHalf.x, worldHalf.y);
        const int resolution = std::clamp(static_cast<int>(std::ceil(span / cell)) + 2, 16, kMaxRippleResolution);
        ripples.configure(resolution, cell);
        const float windowHalf = 0.5f * static_cast<float>(resolution) * cell;
        vec2 centre(frame.centre.x, frame.centre.z);
        if (windowHalf < worldHalf.x) centre.x = std::clamp(m_rippleFocus.x, frame.centre.x - worldHalf.x + windowHalf, frame.centre.x + worldHalf.x - windowHalf);
        if (windowHalf < worldHalf.y) centre.y = std::clamp(m_rippleFocus.z, frame.centre.z - worldHalf.y + windowHalf, frame.centre.z + worldHalf.y - windowHalf);
        ripples.centreOn(centre);
    } else if (ripples.active()) {
        ripples.clear();
    }

    const AABB box{{frame.centre.x - frame.worldHalf().x, frame.centre.y - frame.depth, frame.centre.z - frame.worldHalf().y},
                   {frame.centre.x + frame.worldHalf().x, frame.centre.y + crest, frame.centre.z + frame.worldHalf().y}};

    // Bodies: buoyancy at each of the body's points that is under water, and drag there.
    if (water.buoyancy) {
        const vec3 gravity = m_physics->gravity();
        for (size_t i = 0; i < m_colliders.size(); ++i) {
            const FluidCollider& c = m_colliders[i];
            const ColliderOwner& owner = m_owners[i];
            if (!c.dynamic || owner.mass <= 0.0f || (c.user & water.affects) == 0 || !geom::overlaps(box, c.bounds)) continue;
            if (m_physics->sleeping(owner.entity)) continue;
            const Floater& f = floater(owner.entity, c);
            // A body whose mass comes from its volume weighs what the physics made of it;
            // ours is the same estimate.
            const float mass = owner.mass;
            const float pointMass = mass / static_cast<float>(f.points.size());
            const float pointVolume = f.volume / static_cast<float>(f.points.size());
            // How far each of the body's points is under the surface (0 dry .. 1 under).
            m_shares.resize(f.points.size());
            float under = 0.0f;
            bool atSurface = false;
            for (size_t k = 0; k < f.points.size(); ++k) {
                const vec3 p = c.position + c.rotation * f.points[k];
                float share = 0.0f;
                if (frame.covers(p)) {
                    const float surface = frame.centre.y + state.waves.height(p.x, p.z, m_time) * frame.edge(p);
                    const float depth = surface - p.y;
                    if (depth <= frame.depth + f.cell) share = std::clamp(depth / f.cell + 0.5f, 0.0f, 1.0f); // else: under the bed
                }
                m_shares[k] = share;
                under += share;
                atSurface = atSurface || (share > 0.0f && share < 1.0f);
            }
            if (under <= 0.0f) continue;
            // Drag. Two parts: the volume's Linear Drag, and the push of the water the body
            // has to shove aside, which grows with the square of its speed and does not
            // depend on its weight (it is what stops a light ball from shooting out of
            // the water). Both are applied as the share of the speed lost in this step,
            // so neither can overshoot.
            const float submerged = under / static_cast<float>(f.points.size());
            const float face = std::pow(std::max(f.volume, 1e-9f), 2.0f / 3.0f); // m2 the body shows the flow
            const float speed = glm::length(c.linearVelocity - water.flow);
            const float q = 0.5f * water.density * face * speed * dt / mass;   // per point under water
            const float viscous = 1.0f - std::exp(-std::max(water.linearDrag, 0.0f) * dt);
            const float pushed = std::min(q / (1.0f + q * submerged), 1.0f);
            const float dragShare = dt > 0.0f ? (viscous + pushed * (1.0f - viscous)) / dt : 0.0f;
            vec3 force(0.0f), torque(0.0f);
            for (size_t k = 0; k < f.points.size(); ++k) {
                const float share = m_shares[k];
                if (share <= 0.0f) continue;
                const vec3 p = c.position + c.rotation * f.points[k];
                vec3 push = -gravity * (water.density * pointVolume * share);
                const vec3 velocity = c.velocityAt(p) - water.flow;
                push -= velocity * (pointMass * share * dragShare);
                force += push;
                torque += glm::cross(p - c.position, push);
            }
            if (under <= 0.0f) continue;
            ++m_floating;
            m_physics->addForceAt(owner.entity, force, c.position);
            m_physics->addTorque(owner.entity, torque);
            // What crosses the surface leaves rings.
            if (water.ripples && atSurface) {
                const vec3 half = (c.bounds.max - c.bounds.min) * 0.5f;
                const float radius = std::max(0.5f * (half.x + half.z), ripples.cell() * 2.0f);
                const vec3 v = c.linearVelocity;
                // The dent is a share of what the body moved down by: the water it
                // pushes away mostly goes around it, not into a ring.
                const float sink = std::clamp(-v.y * dt * 0.3f, -0.015f, 0.015f);
                const float wake = std::min(glm::length(vec2(v.x, v.z)) * dt * 0.2f, 0.012f);
                if (std::abs(sink) > 2e-4f) ripples.disturb(vec2(c.position.x, c.position.z), radius, sink);
                if (wake > 2e-4f) {
                    const vec2 ahead = glm::normalize(vec2(v.x, v.z)) * radius * 0.6f;
                    ripples.disturb(vec2(c.position.x, c.position.z) + ahead, radius * 0.7f, -wake);
                    ripples.disturb(vec2(c.position.x, c.position.z) - ahead, radius * 0.7f, wake);
                }
            }
        }
    }

    // Particle liquid that fell in joins the water.
    if (water.absorbFluid) {
        for (auto& [fluidEntity, fluidState] : m_fluids) {
            FluidSolver& solver = fluidState->solver;
            if (solver.empty() || !geom::overlaps(box, solver.bounds())) continue;
            const std::span<const vec3> positions = solver.positions();
            const float d = solver.spacing();
            solver.removeIf([&](size_t i) {
                const vec3& p = positions[i];
                if (p.y > box.max.y || p.y < box.min.y || !frame.covers(p)) return false;
                const float surface = frame.centre.y + state.waves.height(p.x, p.z, m_time) * frame.edge(p);
                if (p.y > surface - d * 0.5f) return false;
                if (water.ripples) ripples.disturb(vec2(p.x, p.z), d * 2.5f, d * 0.12f);
                return true;
            });
            fluidState->lastCount = solver.count(); // not a disturbance of what is left
        }
    }

    if (water.ripples) ripples.step(dt);
}

void FluidSystem::step(float dt) {
    if (dt <= 0.0f || !anything()) return;
    SD_PROFILE_SCOPE("Fluids");
    const auto start = std::chrono::steady_clock::now();
    World& world = *m_world;
    ++m_step;
    m_time += dt;
    m_lastDt = dt;
    m_floating = 0;
    syncFluids();
    syncWaters();
    if (m_fluids.empty() && m_waters.empty()) {
        m_lastStepMs = 0.0f;
        return;
    }
    gatherColliders();
    runEmitters(dt);
    runDrains();
    // In entity order, so that the result does not depend on the map's order.
    std::vector<Entity> order;
    order.reserve(m_fluids.size());
    for (auto& [e, state] : m_fluids) order.push_back(e);
    std::sort(order.begin(), order.end(), [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    for (Entity e : order) stepFluid(e, *m_fluids[e], world.get<Fluid>(e), dt);
    order.clear();
    for (auto& [e, state] : m_waters) order.push_back(e);
    std::sort(order.begin(), order.end(), [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    for (Entity e : order) stepWater(e, *m_waters[e], world.get<WaterVolume>(e), dt);
    m_lastStepMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

// ---------------------------------------------------------------------------------------
// Particle liquid control and queries
// ---------------------------------------------------------------------------------------

size_t FluidSystem::particleCount(Entity fluid) const {
    auto it = m_fluids.find(fluid);
    return it == m_fluids.end() ? 0 : it->second->solver.count();
}

size_t FluidSystem::totalParticles() const {
    size_t total = 0;
    for (const auto& [e, state] : m_fluids) total += state->solver.count();
    return total;
}

FluidSolver* FluidSystem::solver(Entity fluid) {
    auto it = m_fluids.find(fluid);
    return it == m_fluids.end() ? nullptr : &it->second->solver;
}
const FluidSolver* FluidSystem::solver(Entity fluid) const {
    auto it = m_fluids.find(fluid);
    return it == m_fluids.end() ? nullptr : &it->second->solver;
}

bool FluidSystem::asleep(Entity fluid) const {
    auto it = m_fluids.find(fluid);
    return it != m_fluids.end() && it->second->asleep;
}

size_t FluidSystem::spawnBox(Entity fluid, const AABB& box, const vec3& velocity) {
    if (!m_world->valid(fluid) || !m_world->has<Fluid>(fluid)) return 0;
    if (!m_fluids.contains(fluid)) syncFluids();
    auto it = m_fluids.find(fluid);
    if (it == m_fluids.end()) return 0;
    it->second->asleep = false;
    return it->second->solver.addBox(box, velocity, static_cast<size_t>(std::max(it->second->settings.maxParticles, 0)), 0.1f);
}

size_t FluidSystem::spawnSphere(Entity fluid, const vec3& centre, float radius, const vec3& velocity) {
    if (!m_world->valid(fluid) || !m_world->has<Fluid>(fluid)) return 0;
    if (!m_fluids.contains(fluid)) syncFluids();
    auto it = m_fluids.find(fluid);
    if (it == m_fluids.end()) return 0;
    it->second->asleep = false;
    return it->second->solver.addSphere(centre, radius, velocity, static_cast<size_t>(std::max(it->second->settings.maxParticles, 0)));
}

void FluidSystem::clear(Entity fluid) {
    if (m_world->valid(fluid) && m_world->has<Fluid>(fluid) && !m_fluids.contains(fluid)) syncFluids();
    auto it = m_fluids.find(fluid);
    if (it == m_fluids.end()) return;
    it->second->solver.clear();
    it->second->stepped = true; // emptied on purpose: no refill
    it->second->lastCount = 0;
}

size_t FluidSystem::countInBox(const AABB& box, Entity fluid) const {
    size_t count = 0;
    forEachFluid(fluid, [&](Entity, const FluidState& state) {
        if (state.solver.empty() || !geom::overlaps(box, state.solver.bounds())) return;
        for (const vec3& p : state.solver.positions()) count += box.contains(p) ? 1 : 0;
    });
    return count;
}

size_t FluidSystem::countInSphere(const vec3& centre, float radius, Entity fluid) const {
    size_t count = 0;
    const AABB box{centre - vec3(radius), centre + vec3(radius)};
    forEachFluid(fluid, [&](Entity, const FluidState& state) {
        if (state.solver.empty() || !geom::overlaps(box, state.solver.bounds())) return;
        for (const vec3& p : state.solver.positions()) {
            const vec3 d = p - centre;
            count += glm::dot(d, d) <= radius * radius ? 1 : 0;
        }
    });
    return count;
}

float FluidSystem::litresInBox(const AABB& box, Entity fluid) const {
    float litres = 0.0f;
    forEachFluid(fluid, [&](Entity e, const FluidState& state) {
        litres += static_cast<float>(countInBox(box, e)) * state.solver.particleVolume() * 1000.0f;
    });
    return litres;
}

void FluidSystem::addVelocity(const vec3& centre, float radius, const vec3& velocity, Entity fluid) {
    if (radius <= 0.0f) return;
    const AABB box{centre - vec3(radius), centre + vec3(radius)};
    forEachFluid(fluid, [&](Entity, FluidState& state) {
        if (state.solver.empty() || !geom::overlaps(box, state.solver.bounds())) return;
        const std::span<const vec3> positions = state.solver.positions();
        const std::span<vec3> velocities = state.solver.mutableVelocities();
        bool any = false;
        for (size_t i = 0; i < positions.size(); ++i) {
            const float d = glm::length(positions[i] - centre) / radius;
            if (d >= 1.0f) continue;
            velocities[i] += velocity * (1.0f - d * d);
            any = true;
        }
        if (any) state.asleep = false;
    });
}

void FluidSystem::addBlast(const vec3& centre, float radius, float speed, Entity fluid) {
    if (radius <= 0.0f) return;
    const AABB box{centre - vec3(radius), centre + vec3(radius)};
    forEachFluid(fluid, [&](Entity, FluidState& state) {
        if (state.solver.empty() || !geom::overlaps(box, state.solver.bounds())) return;
        const std::span<const vec3> positions = state.solver.positions();
        const std::span<vec3> velocities = state.solver.mutableVelocities();
        bool any = false;
        for (size_t i = 0; i < positions.size(); ++i) {
            const vec3 offset = positions[i] - centre;
            const float length = glm::length(offset);
            const float d = length / radius;
            if (d >= 1.0f) continue;
            const vec3 away = length > 1e-5f ? offset / length : vec3(0.0f, 1.0f, 0.0f);
            velocities[i] += away * (speed * (1.0f - d * d));
            any = true;
        }
        if (any) state.asleep = false;
    });
}

size_t FluidSystem::drained(Entity drain) const {
    auto it = m_drained.find(drain);
    return it == m_drained.end() ? 0 : it->second;
}

size_t FluidSystem::emitted(Entity emitter) const {
    auto it = m_emitters.find(emitter);
    return it == m_emitters.end() ? 0 : it->second.emitted;
}

// ---------------------------------------------------------------------------------------
// Water queries
// ---------------------------------------------------------------------------------------

WaterSample FluidSystem::sampleWater(const vec3& point) const {
    const World& world = *m_world;
    WaterSample best;
    float bestGap = std::numeric_limits<float>::max();
    for (auto [e, t, water] : world.view<const Transform, const WaterVolume>().each()) {
        if (world.pendingDestroy(e)) continue;
        const WaterFrame frame = waterFrame(world, e, t, water);
        if (!frame.covers(point)) continue;
        const WaterWaves waves = waterWaves(frame, water);
        vec3 normal;
        const float edge = frame.edge(point);
        float surface = frame.centre.y + waves.sample(point.x, point.z, m_time, normal) * edge;
        normal = glm::normalize(vec3(normal.x * edge, normal.y, normal.z * edge));
        if (const auto it = m_waters.find(e); it != m_waters.end()) surface += it->second->ripples.height(vec2(point.x, point.z));
        const float depth = surface - point.y;
        if (depth > frame.depth) continue; // below the bed
        const float gap = std::abs(depth);
        if (gap >= bestGap) continue;
        bestGap = gap;
        best.volume = e;
        best.surfaceHeight = surface;
        best.depth = depth;
        best.normal = normal;
        best.flow = water.flow;
    }
    return best;
}

float FluidSystem::waterDepth(const vec3& point) const {
    const WaterSample s = sampleWater(point);
    return s && s.depth > 0.0f ? s.depth : 0.0f;
}

void FluidSystem::splash(const vec3& point, float strength, float radius) {
    if (m_waters.empty()) syncWaters();
    const World& world = *m_world;
    for (auto& [e, state] : m_waters) {
        if (!state->settings.ripples || !world.valid(e)) continue;
        const WaterFrame frame = waterFrame(world, e, world.get<Transform>(e), state->settings);
        if (!frame.covers(point) || std::abs(point.y - frame.centre.y) > frame.depth + 2.0f) continue;
        if (state->ripples.resolution() == 0) continue; // not stepped yet
        state->ripples.disturb(vec2(point.x, point.z), radius, strength);
    }
}

void FluidSystem::froth(const vec3& point, float radius, float seconds) {
    if (radius <= 0.0f || seconds <= 0.0f) return;
    if (m_waters.empty()) syncWaters();
    const World& world = *m_world;
    for (auto& [e, state] : m_waters) {
        if (!world.valid(e)) continue;
        const WaterFrame frame = waterFrame(world, e, world.get<Transform>(e), state->settings);
        if (!frame.covers(point) || std::abs(point.y - frame.centre.y) > frame.depth + 2.0f) continue;
        std::erase_if(state->froth, [&](const Froth& f) { return m_time < f.born || m_time - f.born >= f.seconds; });
        if (state->froth.size() >= WaterDraw::kMaxFroth) state->froth.erase(state->froth.begin());
        state->froth.push_back({vec2(point.x, point.z), radius, m_time, seconds});
    }
}

// ---------------------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------------------

void FluidSystem::render(Renderer& renderer, float alpha) {
    if (!anything()) return;
    SD_PROFILE_SCOPE("Fluids: draw");
    sync();
    World& world = *m_world;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    m_rippleFocus = renderer.camera().position;

    for (auto& [e, slot] : m_fluids) {
        FluidState& state = *slot;
        const Fluid& fluid = state.settings;
        const FluidSolver& solver = state.solver;
        if (!fluid.visible || solver.empty()) continue;
        AABB bounds = solver.bounds();
        bounds.min -= vec3(solver.kernelRadius());
        bounds.max += vec3(solver.kernelRadius());
        if (!renderer.inView(bounds)) continue;

        // Between the last two steps, like every transform. White water: liquid that is
        // fast and has air around it (spray, the front of a wave, a stream breaking up).
        const std::span<const vec3> now = solver.positions(), before = solver.previousPositions();
        const std::span<const vec3> velocities = solver.velocities();
        const std::span<const float> densities = solver.densities();
        const bool blend = alpha < 1.0f && !state.asleep && before.size() == now.size();
        const bool moving = !state.asleep;
        state.drawn.resize(now.size());
        for (size_t i = 0; i < now.size(); ++i) {
            const vec3 p = blend ? glm::mix(before[i], now[i], alpha) : now[i];
            // A drop on its own is drawn smaller than a particle inside the liquid, which
            // has to overlap its neighbours into one surface.
            const float rho = densities[i];
            const float size = rho <= 0.0f ? 1.0f : 0.5f + 0.5f * std::clamp((rho - 0.25f) / 0.4f, 0.0f, 1.0f); // 0 = not stepped yet
            float foam = 0.0f;
            if (moving) {
                const float speed = glm::length(velocities[i]);
                const float airy = std::clamp((0.9f - rho) / 0.4f, 0.0f, 1.0f);
                const float fast = std::clamp((speed - 1.2f) / 3.0f, 0.0f, 1.0f);
                foam = std::clamp(fast * (0.08f + 1.3f * airy), 0.0f, 1.0f);
            }
            state.drawn[i] = FluidParticle(p, foam, size);
        }
        FluidDraw draw;
        draw.particles = state.drawn;
        draw.radius = solver.params.radius;
        draw.bounds = solver.bounds();
        draw.look = fluid.look;
        renderer.drawFluid(draw);
    }

    // The waves' clock runs between the steps too.
    const float time = m_time - (1.0f - alpha) * m_lastDt;
    for (auto& [e, slot] : m_waters) {
        WaterState& state = *slot;
        const WaterVolume& water = state.settings;
        if (!water.visible || !world.valid(e)) continue;
        const WaterFrame frame = waterFrame(world, e, world.get<Transform>(e), water);
        state.waves = waterWaves(frame, water);
        const vec2 worldHalf = frame.worldHalf();
        const float crest = state.waves.maxHeight() + 0.1f;
        const AABB box{{frame.centre.x - worldHalf.x, frame.centre.y - frame.depth, frame.centre.z - worldHalf.y},
                       {frame.centre.x + worldHalf.x, frame.centre.y + crest, frame.centre.z + worldHalf.y}};
        if (!renderer.inView(box)) continue;
        WaterDraw draw;
        draw.centre = frame.centre;
        draw.yaw = frame.yaw;
        draw.size = frame.half * 2.0f;
        draw.depth = frame.depth;
        draw.edgeFade = frame.fade;
        draw.look = water.look;
        draw.waves = state.waves.waves;
        draw.time = time;
        draw.detail = water.detail;
        draw.flow = water.flow;
        if (water.ripples && state.ripples.active()) {
            draw.ripples = state.ripples.heights();
            draw.rippleResolution = state.ripples.resolution();
            draw.rippleOrigin = state.ripples.origin();
            draw.rippleCell = state.ripples.cell();
            draw.rippleRevision = state.ripples.revision();
        }
        draw.id = static_cast<u64>(entt::to_integral(e));
        draw.wind = std::max(water.wind, 0.0f);
        draw.windAngle = water.windAngle - glm::degrees(frame.yaw);
        draw.bed = water.bed;
        size_t shown = 0;
        for (const Froth& f : state.froth) {
            const float age = time - f.born, share = age / f.seconds;
            if (share < 0.0f || share >= 1.0f || shown == draw.froth.size()) continue;
            draw.froth[shown++] = vec4(f.at, f.radius * (0.55f + 0.75f * std::sqrt(share)), std::min(age * 4.0f, 1.0f) * (1.0f - share));
        }
        renderer.drawWater(draw);
    }
}

void FluidSystem::drawDebug(Renderer& renderer) const {
    std::vector<DebugLine> lines;
    debugLines(lines);
    if (!lines.empty()) renderer.drawLines(lines);
}

void FluidSystem::debugLines(std::vector<DebugLine>& out, Entity only) const {
    const World& world = *m_world;
    auto box = [&](const AABB& b, const vec4& color) {
        const vec3 c[8] = {{b.min.x, b.min.y, b.min.z}, {b.max.x, b.min.y, b.min.z}, {b.max.x, b.min.y, b.max.z}, {b.min.x, b.min.y, b.max.z},
                           {b.min.x, b.max.y, b.min.z}, {b.max.x, b.max.y, b.min.z}, {b.max.x, b.max.y, b.max.z}, {b.min.x, b.max.y, b.max.z}};
        for (int i = 0; i < 4; ++i) {
            out.push_back({c[i], c[(i + 1) % 4], color});
            out.push_back({c[i + 4], c[(i + 1) % 4 + 4], color});
            out.push_back({c[i], c[i + 4], color});
        }
    };
    auto orientedBox = [&](const mat4& m, const vec3& half, const vec4& color) {
        vec3 c[8];
        for (int i = 0; i < 8; ++i)
            c[i] = vec3(m * vec4(i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z, 1.0f));
        constexpr int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto& edge : edges) out.push_back({c[edge[0]], c[edge[1]], color});
    };
    const vec4 blue{0.25f, 0.6f, 1.0f, 1.0f}, faint{0.25f, 0.6f, 1.0f, 0.45f}, orange{1.0f, 0.6f, 0.15f, 1.0f}, red{1.0f, 0.3f, 0.25f, 1.0f};
    for (auto [e, t, fluid] : world.view<const Transform, const Fluid>().each()) {
        if (only != kNullEntity && e != only) continue;
        const vec3 anchor(world.worldMatrix(e)[3]);
        const vec3 bounds = glm::abs(fluid.boundsSize);
        if (bounds.x > 0.0f && bounds.y > 0.0f && bounds.z > 0.0f) box(AABB::fromCenterHalf(anchor + fluid.boundsOffset, bounds * 0.5f), blue);
        const vec3 fill = glm::abs(fluid.fillSize);
        if (fill.x > 0.0f && fill.y > 0.0f && fill.z > 0.0f) box(AABB::fromCenterHalf(anchor + fluid.fillOffset, fill * 0.5f), faint);
        if (auto it = m_fluids.find(e); it != m_fluids.end() && !it->second->solver.empty()) {
            AABB b = it->second->solver.bounds();
            b.min -= vec3(fluid.particleRadius);
            b.max += vec3(fluid.particleRadius);
            box(b, it->second->asleep ? vec4(0.4f, 0.45f, 0.8f, 0.6f) : vec4(0.3f, 0.9f, 1.0f, 0.6f));
        }
    }
    for (auto [e, t, emitter] : world.view<const Transform, const FluidEmitter>().each()) {
        if (only != kNullEntity && e != only) continue;
        const mat4 m = world.worldMatrix(e);
        const vec3 origin(m[3]);
        vec3 dir = mat3(m) * emitter.direction;
        const float len = glm::length(dir);
        dir = len > 1e-6f ? dir / len : vec3(0.0f, -1.0f, 0.0f);
        const vec3 other = std::abs(dir.y) < 0.9f ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f);
        const vec3 u = glm::normalize(glm::cross(dir, other)), v = glm::cross(dir, u);
        constexpr int kSegments = 20;
        for (int i = 0; i < kSegments; ++i) {
            const float a0 = math::kTau * static_cast<float>(i) / kSegments, a1 = math::kTau * static_cast<float>(i + 1) / kSegments;
            out.push_back({origin + (u * std::cos(a0) + v * std::sin(a0)) * emitter.radius,
                           origin + (u * std::cos(a1) + v * std::sin(a1)) * emitter.radius, orange});
        }
        out.push_back({origin, origin + dir * std::max(0.3f, emitter.speed * 0.2f), orange});
    }
    for (auto [e, t, drain] : world.view<const Transform, const FluidDrain>().each())
        if (only == kNullEntity || e == only) orientedBox(world.worldMatrix(e), glm::abs(drain.size) * 0.5f, red);
    for (auto [e, t, water] : world.view<const Transform, const WaterVolume>().each()) {
        if (only != kNullEntity && e != only) continue;
        const WaterFrame frame = waterFrame(world, e, t, water);
        mat4 m = glm::translate(mat4(1.0f), frame.centre - vec3(0.0f, frame.depth * 0.5f, 0.0f));
        m = glm::rotate(m, frame.yaw, vec3(0.0f, 1.0f, 0.0f));
        orientedBox(m, vec3(frame.half.x, frame.depth * 0.5f, frame.half.y), blue);
    }
}

} // namespace sd
