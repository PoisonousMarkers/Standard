#include "particles/Particles.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "physics/PhysicsWorld.h"
#include "render/Color.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace sd {

// --- Curves ---------------------------------------------------------------------------

ColorGradient::ColorGradient(std::initializer_list<std::pair<float, vec4>> keys) {
    count = 0;
    for (const auto& [t, c] : keys) {
        if (count >= kMaxKeys) break;
        times[static_cast<size_t>(count)] = t;
        colors[static_cast<size_t>(count)] = c;
        ++count;
    }
    if (count == 0) *this = ColorGradient();
}

vec4 ColorGradient::evaluate(float t) const {
    const int n = std::clamp(count, 1, kMaxKeys);
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= times[0]) return colors[0];
    for (int i = 1; i < n; ++i) {
        const size_t k = static_cast<size_t>(i);
        if (t <= times[k]) {
            const float span = times[k] - times[k - 1];
            const float f = span > 1e-6f ? (t - times[k - 1]) / span : 1.0f;
            return glm::mix(colors[k - 1], colors[k], f);
        }
    }
    return colors[static_cast<size_t>(n - 1)];
}

FloatCurve::FloatCurve(std::initializer_list<vec2> points) {
    count = 0;
    for (const vec2& p : points) {
        if (count >= kMaxKeys) break;
        keys[static_cast<size_t>(count++)] = p;
    }
    if (count == 0) *this = FloatCurve();
}

float FloatCurve::evaluate(float t) const {
    const int n = std::clamp(count, 1, kMaxKeys);
    if (t <= keys[0].x) return keys[0].y;
    for (int i = 1; i < n; ++i) {
        const size_t k = static_cast<size_t>(i);
        if (t <= keys[k].x) {
            const float span = keys[k].x - keys[k - 1].x;
            const float f = span > 1e-6f ? (t - keys[k - 1].x) / span : 1.0f;
            return keys[k - 1].y + (keys[k].y - keys[k - 1].y) * f;
        }
    }
    return keys[static_cast<size_t>(n - 1)].y;
}

// --- Control --------------------------------------------------------------------------

void ParticleEmitter::play() {
    m_playRequested = true;
    m_stopRequested = false;
    if (m_started) {
        m_playing = true;
        m_time = 0.0f;
        m_emitAccumulator = 0.0;
    }
}

void ParticleEmitter::stop(bool clearParticles) {
    m_playing = false;
    m_playRequested = false;
    m_stopRequested = true;
    if (clearParticles) clear();
}

void ParticleEmitter::setCycleTime(float seconds) {
    m_time = std::clamp(seconds, 0.0f, std::max(duration, 0.0f));
    if (!m_started) m_resumeTime = m_time; // start() would reset it
}

void ParticleEmitter::emit(int count) {
    if (count > 0) m_pendingEmit += count;
}

void ParticleEmitter::emit(const ParticleSpray& spray) {
    if (spray.count > 0) m_sprays.push_back(spray);
}

void ParticleEmitter::clear() {
    m_count = 0;
    m_sprays.clear();
    m_bounds = AABB{};
}

// --- Random numbers: PCG-style hash of a counter, the same on every platform -----------
// (Braces where several are asked for at once: only there is their order the same for every compiler.)

u32 ParticleEmitter::nextRandom() {
    m_rng = m_rng * 747796405u + 2891336453u;
    u32 w = ((m_rng >> ((m_rng >> 28u) + 4u)) ^ m_rng) * 277803737u;
    return (w >> 22u) ^ w;
}

float ParticleEmitter::random01() { return static_cast<float>(nextRandom() >> 8) * (1.0f / 16777216.0f); }

// --- Simulation -----------------------------------------------------------------------

namespace {

constexpr float kGravity = 9.81f;
constexpr float kPrewarmStep = 1.0f / 30.0f;
constexpr float kMaxPrewarm = 10.0f; // seconds

vec3 anyPerpendicular(const vec3& v) {
    return std::abs(v.x) < 0.9f ? glm::normalize(glm::cross(v, vec3(1, 0, 0))) : glm::normalize(glm::cross(v, vec3(0, 1, 0)));
}

} // namespace

void ParticleEmitter::start(u32 entitySeed, const mat4& emitterWorld) {
    m_started = true;
    const u32 s = seed != 0 ? static_cast<u32>(seed) : entitySeed;
    m_rng = s * 2654435761u + 0x9e3779b9u;
    nextRandom();
    m_playing = (autoPlay || m_playRequested) && !m_stopRequested;
    m_time = m_resumeTime >= 0.0f ? m_resumeTime : 0.0f;
    m_resumeTime = -1.0f;
    m_emitAccumulator = 0.0;
    m_lastWorld = emitterWorld;
    m_haveLastWorld = true;
}

void ParticleEmitter::kill(size_t i) {
    const size_t last = m_count - 1;
    if (i != last) {
        m_particles.position[i] = m_particles.position[last];
        m_particles.velocity[i] = m_particles.velocity[last];
        m_particles.age[i] = m_particles.age[last];
        m_particles.lifetime[i] = m_particles.lifetime[last];
        m_particles.size[i] = m_particles.size[last];
        m_particles.rotation[i] = m_particles.rotation[last];
        m_particles.spin[i] = m_particles.spin[last];
        m_particles.picture[i] = m_particles.picture[last];
        m_particles.tint[i] = m_particles.tint[last];
        m_particles.ground[i] = m_particles.ground[last];
    }
    --m_count;
}

// Lets go of the n particles that have the smallest share of their life left.
void ParticleEmitter::makeRoom(size_t n) {
    for (; n > 0 && m_count > 0; --n) {
        size_t oldest = 0;
        for (size_t i = 1; i < m_count; ++i)
            if (m_particles.age[i] * m_particles.lifetime[oldest] > m_particles.age[oldest] * m_particles.lifetime[i]) oldest = i;
        kill(oldest);
    }
}

// Spawn n particles spread over the frame: particle i starts at fraction (i + 1) / n of
// the way from `from` to `to` and has already lived the rest of the frame, so a moving
// emitter leaves an even trail instead of clumps.
// A spray's are spread over its line instead, and all of them are new.
void ParticleEmitter::spawn(int n, const mat4& from, const mat4& to, const vec3& emitterVelocity, float dt, const ParticleSpray* spray) {
    const size_t cap = static_cast<size_t>(std::max(maxParticles, 0));
    if (n <= 0 || cap == 0) return;
    if (const size_t need = std::min(static_cast<size_t>(n), cap); recycle && m_count + need > cap) makeRoom(m_count + need - cap);
    if (m_count >= cap) return;
    const size_t want = std::min(static_cast<size_t>(n), cap - m_count);
    if (m_particles.position.size() < cap) {
        m_particles.position.resize(cap);
        m_particles.velocity.resize(cap);
        m_particles.age.resize(cap);
        m_particles.lifetime.resize(cap);
        m_particles.size.resize(cap);
        m_particles.rotation.resize(cap);
        m_particles.spin.resize(cap);
        m_particles.picture.resize(cap);
        m_particles.tint.resize(cap);
        m_particles.ground.resize(cap);
    }
    const bool local = space == ParticleSpace::Local;
    vec3 dir = glm::length(direction) > 1e-5f ? glm::normalize(direction) : vec3(0, 1, 0);
    const vec3 perpA = anyPerpendicular(dir);
    const vec3 perpB = glm::cross(dir, perpA);
    const float cosMax = std::cos(math::radians(std::clamp(angle, 0.0f, 180.0f)));
    const vec3 inherit = spray ? spray->velocity : emitterVelocity * inheritVelocity;
    const ParticleSpray plain;
    const ParticleSpray& factor = spray ? *spray : plain;

    for (size_t k = 0; k < want; ++k) {
        // Shape: a local position and direction.
        vec3 pos{0.0f};
        vec3 d = dir;
        auto coneDirection = [&]() {
            // Uniform over the spherical cap within `angle` of dir.
            const float z = cosMax + (1.0f - cosMax) * random01();
            const float phi = math::kTau * random01();
            const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
            return glm::normalize(dir * z + perpA * (r * std::cos(phi)) + perpB * (r * std::sin(phi)));
        };
        switch (shape) {
        case EmitterShape::Point: d = coneDirection(); break;
        case EmitterShape::Sphere: {
            vec3 u;
            do {
                u = vec3{random01(), random01(), random01()} * 2.0f - 1.0f;
            } while (glm::dot(u, u) > 1.0f || glm::dot(u, u) < 1e-6f);
            pos = u * radius;
            d = glm::normalize(u);
            break;
        }
        case EmitterShape::Box:
            pos = (vec3{random01(), random01(), random01()} - 0.5f) * boxSize;
            d = coneDirection();
            break;
        case EmitterShape::Cone: {
            const float r = radius * std::sqrt(random01());
            const float phi = math::kTau * random01();
            const vec3 offset = perpA * (r * std::cos(phi)) + perpB * (r * std::sin(phi));
            pos = offset;
            // Spread grows towards the rim, like a nozzle.
            const float rim = radius > 1e-5f ? r / radius : random01();
            const float tilt = math::radians(std::clamp(angle, 0.0f, 89.0f)) * rim;
            const vec3 outward = glm::length(offset) > 1e-6f ? glm::normalize(offset) : perpA;
            d = glm::normalize(dir * std::cos(tilt) + outward * std::sin(tilt));
            break;
        }
        }
        const float spd = randomRange(speed) * factor.speed;
        pos *= factor.radius;
        const float frac = static_cast<float>(k + 1) / static_cast<float>(want);
        const float preAge = spray ? 0.0f : (1.0f - frac) * dt;

        vec3 p, v;
        if (local) {
            p = pos;
            v = d * spd;
            if (glm::dot(inherit, inherit) > 0.0f) v += vec3(glm::inverse(to) * vec4(inherit, 0.0f));
        } else {
            // Interpolate the emitter position over the frame (rotation from `to`).
            const vec3 origin = glm::mix(vec3(from[3]), vec3(to[3]), frac);
            p = origin + vec3(to * vec4(pos, 0.0f));
            const vec3 wd = vec3(to * vec4(d, 0.0f));
            const float wl = glm::length(wd);
            v = (wl > 1e-6f ? wd / wl : d) * spd + inherit;
        }
        const size_t i = m_count++;
        m_particles.position[i] = p + v * preAge;
        m_particles.velocity[i] = v;
        m_particles.age[i] = preAge;
        m_particles.lifetime[i] = std::max(randomRange(lifetime) * factor.life, 1e-3f);
        m_particles.size[i] = std::max(randomRange(size) * factor.size, 0.0f);
        m_particles.rotation[i] = math::radians(randomRange(rotation));
        m_particles.spin[i] = math::radians(randomRange(angularVelocity));
        m_particles.picture[i] = randomFrame || mirror ? nextRandom() : 0u; // others keep their random sequence
        if (factor.frames > 0) {
            u32& bits = m_particles.picture[i];
            bits = (bits & 0xffff0000u) | (static_cast<u32>(factor.firstFrame) + (bits & 0xffffu) % static_cast<u32>(factor.frames));
        } else if (!randomFrame) {
            m_particles.picture[i] = (m_particles.picture[i] & 0xffff0000u) | (static_cast<u32>(factor.firstFrame) & 0xffffu);
        }
        m_particles.tint[i] = factor.tint;
        m_particles.ground[i] = factor.ground;
    }
}

void ParticleEmitter::simulate(float dt, const mat4& emitterWorld, const World* world, PhysicsWorld* physics) {
    // Gravity in the simulation space.
    vec3 g = vec3(0.0f, -kGravity * gravity, 0.0f);
    vec3 air = wind;
    if (space == ParticleSpace::Local) {
        const mat4 inverse = glm::inverse(emitterWorld);
        g = vec3(inverse * vec4(g, 0.0f)), air = vec3(inverse * vec4(air, 0.0f));
    }
    const float damping = drag > 0.0f ? std::exp(-drag * dt) : 1.0f;
    const bool collide = collision != ParticleCollision::None && space == ParticleSpace::World;

    auto& P = m_particles;
    // Age and expire first (swap-remove keeps the arrays dense).
    for (size_t i = 0; i < m_count;) {
        P.age[i] += dt;
        if (P.age[i] >= P.lifetime[i]) kill(i);
        else ++i;
    }
    vec3* pos = P.position.data();
    vec3* vel = P.velocity.data();
    float* rot = P.rotation.data();
    const float* spin = P.spin.data();
    for (size_t i = 0; i < m_count; ++i) {
        vel[i] = air + (vel[i] + g * dt - air) * damping;
        rot[i] += spin[i] * dt;
    }
    if (!collide) {
        for (size_t i = 0; i < m_count; ++i) pos[i] += vel[i] * dt;
        return;
    }
    const float keepNormal = std::clamp(bounce, 0.0f, 1.0f);
    const float keepTangent = 1.0f - std::clamp(friction, 0.0f, 1.0f);
    for (size_t i = 0; i < m_count; ++i) {
        const vec3 from = pos[i];
        vec3 to = from + vel[i] * dt;
        if (collision == ParticleCollision::Ground) {
            const float ground = P.ground[i];
            if (to.y < ground && vel[i].y < 0.0f) {
                to.y = ground - (to.y - ground) * keepNormal;
                vel[i] = vec3(vel[i].x * keepTangent, -vel[i].y * keepNormal, vel[i].z * keepTangent);
            }
        } else {
            const vec3 step = to - from;
            const float len = glm::length(step);
            if (len > 1e-6f) {
                const Ray ray{from, step / len};
                RayHit hit;
                if (physics) hit = physics->raycast(ray, len);
                else if (world) hit = world->raycast(ray, len);
                if (hit) {
                    const vec3 n = hit.normal;
                    const float vn = glm::dot(vel[i], n);
                    if (vn < 0.0f) {
                        const vec3 vNormal = n * vn;
                        vel[i] = (vel[i] - vNormal) * keepTangent - vNormal * keepNormal;
                    }
                    to = hit.point + n * 0.01f;
                }
            }
        }
        pos[i] = to;
    }
}

void ParticleEmitter::update(const mat4& emitterWorld, float dt, const World* world, PhysicsWorld* physics,
                             u32 entitySeed) {
    if (!m_started) {
        start(entitySeed, emitterWorld);
        if (m_playing && prewarm && looping && duration > 0.0f) {
            // Run one whole cycle in coarse steps, with the emitter standing still.
            const float total = std::min(duration, kMaxPrewarm);
            for (float t = 0.0f; t < total; t += kPrewarmStep) update(emitterWorld, kPrewarmStep, world, physics, entitySeed);
        }
    }
    if (dt < 0.0f) dt = 0.0f;
    const mat4 from = m_haveLastWorld ? m_lastWorld : emitterWorld;
    const vec3 emitterVelocity = dt > 0.0f ? (vec3(emitterWorld[3]) - vec3(from[3])) / dt : vec3(0.0f);

    simulate(dt, emitterWorld, world, physics);

    // Emission.
    int n = m_pendingEmit;
    m_pendingEmit = 0;
    if (m_playing && dt > 0.0f) {
        const float cycle = std::max(duration, 1e-3f);
        const float t0 = m_time;
        float t1 = t0 + dt;
        if (!looping && t1 >= cycle) t1 = cycle; // the last stretch of a one-shot cycle

        m_emitAccumulator += static_cast<double>(std::max(rate, 0.0f)) * static_cast<double>(t1 - t0);
        const double whole = std::floor(m_emitAccumulator + 1e-6);
        n += static_cast<int>(whole);
        m_emitAccumulator = std::max(0.0, m_emitAccumulator - whole);

        // Bursts whose time falls in [t0, t1), wrapping around the cycle once at most.
        const int numBursts = std::clamp(burstCount, 0, kMaxBursts);
        auto burstsIn = [&](float begin, float end) {
            for (int k = 0; k < numBursts; ++k) {
                const ParticleBurst& burst = bursts[static_cast<size_t>(k)];
                if (burst.time >= begin && burst.time < end) n += std::max(burst.count, 0);
            }
        };
        if (looping && t1 >= cycle) {
            burstsIn(t0, cycle);
            burstsIn(0.0f, std::min(t1 - cycle, cycle));
        } else {
            burstsIn(t0, t1);
        }

        m_time = t1;
        if (m_time >= cycle) {
            if (looping) m_time = std::fmod(m_time, cycle);
            else m_playing = false;
        }
    }
    spawn(n, from, emitterWorld, emitterVelocity, dt);
    if (space == ParticleSpace::World) {
        for (const ParticleSpray& s : m_sprays) {
            const float length = glm::length(s.up);
            const vec3 up = length > 1e-5f ? s.up / length : math::kUp;
            const quat turn = up.y < -0.9999f ? glm::angleAxis(math::kPi, math::kRight) : glm::rotation(math::kUp, up);
            const mat4 begin = glm::translate(mat4(1.0f), s.from) * glm::mat4_cast(turn), end = glm::translate(mat4(1.0f), s.to) * glm::mat4_cast(turn);
            spawn(s.count, begin, end, vec3(0.0f), dt, &s);
        }
    }
    m_sprays.clear();
    m_lastWorld = emitterWorld;
    m_haveLastWorld = true;

    // Bounds of what is alive (sizes included, stretched quads grow along their velocity).
    if (m_count == 0) {
        m_bounds = AABB{};
        return;
    }
    vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    float maxSize = 0.0f, maxSpeed2 = 0.0f;
    for (size_t i = 0; i < m_count; ++i) {
        lo = glm::min(lo, m_particles.position[i]);
        hi = glm::max(hi, m_particles.position[i]);
        maxSize = std::max(maxSize, m_particles.size[i]);
        if (renderMode == ParticleRenderMode::Stretched)
            maxSpeed2 = std::max(maxSpeed2, glm::dot(m_particles.velocity[i], m_particles.velocity[i]));
    }
    float sizeScale = 0.0f;
    for (int k = 0; k < std::clamp(sizeOverLife.count, 1, FloatCurve::kMaxKeys); ++k)
        sizeScale = std::max(sizeScale, sizeOverLife.keys[static_cast<size_t>(k)].y);
    const float off = std::max(std::abs(pivot.x), std::abs(pivot.y)); // a quad that stands beside its particle
    const float pad = maxSize * sizeScale * (0.75f + 0.5f * off) + std::sqrt(maxSpeed2) * std::max(stretch, 0.0f) * 0.5f;
    m_bounds = AABB{lo - vec3(pad), hi + vec3(pad)};
}

// --- World integration ----------------------------------------------------------------

void updateParticles(World& world, float dt, float alpha, PhysicsWorld* physics) {
    SD_PROFILE_SCOPE("Particles");
    for (auto [e, emitter] : world.view<ParticleEmitter>().each()) {
        if (world.pendingDestroy(e) || !world.has<Transform>(e)) continue;
        const mat4 m = world.interpolatedWorldMatrix(e, alpha);
        const u32 entitySeed = static_cast<u32>(entt::to_integral(e)) + 1u;
        emitter.update(m, dt, &world, physics, entitySeed);
    }
}

void buildParticleInstances(const ParticleEmitter& emitter, const mat4& emitterWorld, const vec3& cameraPosition,
                            const vec3& cameraForward, std::vector<ParticleInstance>& out) {
    out.clear();
    const size_t n = emitter.particleCount();
    if (n == 0) return;
    const auto& P = emitter.particles();
    const bool local = emitter.space == ParticleSpace::Local;

    // Colour and size over life as small lookup tables in linear space.
    constexpr int kLut = 64;
    std::array<vec4, kLut> colorLut;
    std::array<float, kLut> sizeLut;
    const float intensity = std::max(emitter.intensity, 0.0f);
    for (int i = 0; i < kLut; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kLut - 1);
        const vec4 c = emitter.colorOverLife.evaluate(t);
        colorLut[static_cast<size_t>(i)] = vec4(color::toLinear(vec3(c)) * intensity, std::clamp(c.a, 0.0f, 1.0f));
        sizeLut[static_cast<size_t>(i)] = std::max(emitter.sizeOverLife.evaluate(t), 0.0f);
    }
    const int frames = std::max(emitter.flipbookColumns, 1) * std::max(emitter.flipbookRows, 1);
    const float ease = std::max(emitter.flipbookEase, 0.05f);
    const auto played = [&](float life) { return ease == 1.0f ? life : std::pow(life, ease); };
    const float localScale = local ? std::max({glm::length(vec3(emitterWorld[0])), glm::length(vec3(emitterWorld[1])),
                                               glm::length(vec3(emitterWorld[2]))})
                                   : 1.0f;

    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const float life = P.age[i] / P.lifetime[i];
        const float x = std::clamp(life, 0.0f, 1.0f) * static_cast<float>(kLut - 1);
        const int i0 = static_cast<int>(x);
        const int i1 = std::min(i0 + 1, kLut - 1);
        const float f = x - static_cast<float>(i0);
        const vec4 c = glm::mix(colorLut[static_cast<size_t>(i0)], colorLut[static_cast<size_t>(i1)], f);
        const float s = sizeLut[static_cast<size_t>(i0)] + (sizeLut[static_cast<size_t>(i1)] - sizeLut[static_cast<size_t>(i0)]) * f;
        vec3 p = P.position[i];
        vec3 v = P.velocity[i];
        if (local) {
            p = vec3(emitterWorld * vec4(p, 1.0f));
            v = vec3(emitterWorld * vec4(v, 0.0f));
        }
        float frame = 0.0f, next = 0.0f, fade = 0.0f;
        if (frames > 1 && emitter.randomFrame) {
            frame = next = static_cast<float>((P.picture[i] & 0xffffu) % static_cast<u32>(frames));
        } else if (frames > 1 && emitter.blendFrames) {
            // Once over the life: the last frame is reached as it ends.
            const float end = static_cast<float>(frames - 1), begin = std::min(static_cast<float>(P.picture[i] & 0xffffu), end);
            const float at = begin + (emitter.flipbookFps > 0.0f ? P.age[i] * emitter.flipbookFps : played(std::clamp(life, 0.0f, 1.0f)) * (end - begin));
            frame = std::floor(at);
            next = emitter.flipbookFps > 0.0f ? frame + 1.0f : std::min(frame + 1.0f, static_cast<float>(frames - 1));
            fade = at - frame;
        } else if (frames > 1) {
            frame = emitter.flipbookFps > 0.0f ? std::floor(P.age[i] * emitter.flipbookFps)
                                               : std::min(std::floor(played(std::clamp(life, 0.0f, 1.0f)) * static_cast<float>(frames)), static_cast<float>(frames - 1));
        }
        ParticleInstance& g = out[i];
        g.positionSize = vec4(p, P.size[i] * s * localScale);
        g.color = c * P.tint[i];
        g.velocityRotation = vec4(v, P.rotation[i]);
        g.frame = vec4(frame, next, fade, emitter.mirror && (P.picture[i] >> 31u) != 0u ? 1.0f : 0.0f);
    }

    if (emitter.blend == ParticleBlend::Additive && emitter.splitDepth <= 0.0f) return; // order-independent
    // Back to front along the view direction.
    std::vector<float> depth(n);
    std::vector<u32> order(n);
    for (size_t i = 0; i < n; ++i) depth[i] = glm::dot(vec3(out[i].positionSize) - cameraPosition, cameraForward);
    std::iota(order.begin(), order.end(), 0u);
    std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return depth[a] > depth[b]; });
    std::vector<ParticleInstance> sorted(n);
    for (size_t i = 0; i < n; ++i) sorted[i] = out[order[i]];
    out.swap(sorted);
}

std::vector<size_t> splitParticleInstances(std::span<const ParticleInstance> sorted, const vec3& cameraPosition,
                                           const vec3& cameraForward, float gap, int most) {
    std::vector<size_t> ends;
    if (sorted.empty()) return ends;
    std::vector<std::pair<float, size_t>> gaps; // how wide, and where the next piece begins
    const auto depth = [&](size_t i) { return glm::dot(vec3(sorted[i].positionSize) - cameraPosition, cameraForward); };
    for (size_t i = 1; i < sorted.size(); ++i)
        if (const float wide = depth(i - 1) - depth(i); wide > gap) gaps.push_back({wide, i});
    std::stable_sort(gaps.begin(), gaps.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (gaps.size() > static_cast<size_t>(std::max(most, 1) - 1)) gaps.resize(static_cast<size_t>(std::max(most, 1) - 1));
    for (const auto& g : gaps) ends.push_back(g.second);
    std::sort(ends.begin(), ends.end());
    ends.push_back(sorted.size());
    return ends;
}

void drawParticles(World& world, Renderer& renderer, float alpha) {
    auto view = world.view<ParticleEmitter>();
    if (view.begin() == view.end()) return;
    SD_PROFILE_SCOPE("Particles (submit)");
    const Camera& cam = renderer.camera();
    const vec3 forward = cam.forward();
    std::vector<ParticleInstance> instances;
    for (auto [e, emitter] : view.each()) {
        if (world.pendingDestroy(e) || !world.has<Transform>(e)) continue;
        if (emitter.texture != emitter.askedTexturePath) { // before there is anything to see: the first blast is no time to read files
            emitter.askedTexturePath = emitter.texture;
            emitter.loadedTexture = emitter.texture.empty() ? nullptr : renderer.loadTextureAsync(emitter.texture, !emitter.gas);
        }
        if (emitter.particleCount() == 0) continue;
        const mat4 m = world.interpolatedWorldMatrix(e, alpha);
        AABB bounds = emitter.bounds();
        if (emitter.space == ParticleSpace::Local) {
            // Transform the box's corners.
            vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
            for (int c = 0; c < 8; ++c) {
                const vec3 corner{(c & 1) ? bounds.max.x : bounds.min.x, (c & 2) ? bounds.max.y : bounds.min.y,
                                  (c & 4) ? bounds.max.z : bounds.min.z};
                const vec3 w = vec3(m * vec4(corner, 1.0f));
                lo = glm::min(lo, w);
                hi = glm::max(hi, w);
            }
            bounds = AABB{lo, hi};
        }
        if (!renderer.inView(bounds)) continue;

        if (emitter.texture != emitter.loadedTexturePath) {
            emitter.loadedTexturePath = emitter.texture;
            emitter.loadedTexture = emitter.texture.empty() ? nullptr : renderer.loadTexture(emitter.texture, !emitter.gas);
            if (!emitter.texture.empty() && !emitter.loadedTexture)
                SD_WARN("ParticleEmitter: could not load texture '{}'", emitter.texture);
        }
        buildParticleInstances(emitter, m, cam.position, forward, instances);
        ParticleDrawParams params;
        params.blend = emitter.blend;
        params.mode = emitter.renderMode;
        params.stretch = emitter.stretch;
        params.texture = emitter.loadedTexture;
        params.flipbookColumns = emitter.flipbookColumns;
        params.flipbookRows = emitter.flipbookRows;
        params.softness = emitter.softness;
        params.lit = emitter.lit;
        params.pivot = emitter.pivot;
        params.blendFrames = emitter.blendFrames || emitter.randomFrame; // either way no frame shows its neighbour
        params.roundness = emitter.roundness;
        params.gas = emitter.gas;
        params.glow = emitter.glow;
        params.bounds = bounds;
        if (emitter.splitDepth <= 0.0f) {
            renderer.drawParticles(instances, params);
            continue;
        }
        size_t first = 0;
        for (const size_t end : splitParticleInstances(instances, cam.position, forward, emitter.splitDepth, ParticleEmitter::kMaxSplits)) {
            const std::span<const ParticleInstance> piece(instances.data() + first, end - first);
            first = end;
            params.bounds = AABB{vec3(std::numeric_limits<float>::max()), vec3(-std::numeric_limits<float>::max())};
            for (const ParticleInstance& p : piece) {
                // Generous: a streak reaches as far as it flies, and a quad may stand on its edge.
                const float reach = 1.5f * p.positionSize.w + (emitter.renderMode == ParticleRenderMode::Stretched ? 0.5f * emitter.stretch * glm::length(vec3(p.velocityRotation)) : 0.0f);
                params.bounds.min = glm::min(params.bounds.min, vec3(p.positionSize) - vec3(reach));
                params.bounds.max = glm::max(params.bounds.max, vec3(p.positionSize) + vec3(reach));
            }
            if (renderer.inView(params.bounds)) renderer.drawParticles(piece, params);
        }
    }
}

// --- Presets --------------------------------------------------------------------------

namespace {
constexpr const char* kPresetNames[] = {"fire", "smoke", "sparks", "dust", "rain", "magic"};
}

std::span<const char* const> ParticleEmitter::presetNames() { return kPresetNames; }

ParticleEmitter ParticleEmitter::preset(std::string_view name) {
    ParticleEmitter e;
    if (name == "fire") {
        // Licking flames: fast-dying additive puffs rising and shrinking, white-yellow to deep red.
        e.rate = 110.0f;
        e.maxParticles = 300;
        e.lifetime = {0.5f, 0.9f};
        e.shape = EmitterShape::Cone;
        e.radius = 0.18f;
        e.angle = 12.0f;
        e.speed = {0.6f, 1.3f};
        e.gravity = -0.25f; // hot air rises
        e.drag = 1.0f;
        e.size = {0.35f, 0.55f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.6f}, {0.25f, 1.0f}, {1.0f, 0.2f}};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f, 0.95f, 0.7f, 0.0f)},
                                        {0.12f, vec4(1.0f, 0.75f, 0.3f, 0.9f)},
                                        {0.55f, vec4(1.0f, 0.35f, 0.08f, 0.6f)},
                                        {1.0f, vec4(0.5f, 0.06f, 0.02f, 0.0f)}};
        e.intensity = 5.0f;
        e.angularVelocity = {-90.0f, 90.0f};
        e.blend = ParticleBlend::Additive;
        e.softness = 0.2f;
    } else if (name == "smoke") {
        // Slow grey billows that grow and fade; alpha-blended and lit by the scene.
        e.rate = 14.0f;
        e.maxParticles = 200;
        e.lifetime = {3.0f, 5.0f};
        e.shape = EmitterShape::Cone;
        e.radius = 0.25f;
        e.angle = 15.0f;
        e.speed = {0.4f, 0.8f};
        e.gravity = -0.04f;
        e.drag = 0.3f;
        e.size = {0.5f, 0.8f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.5f}, {1.0f, 2.6f}};
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.6f, 0.6f, 0.62f, 0.0f)},
                                        {0.15f, vec4(0.55f, 0.55f, 0.57f, 0.5f)},
                                        {1.0f, vec4(0.45f, 0.45f, 0.47f, 0.0f)}};
        e.angularVelocity = {-25.0f, 25.0f};
        e.blend = ParticleBlend::Alpha;
        e.softness = 0.6f;
        e.lit = 0.7f;
        e.prewarm = true;
    } else if (name == "sparks") {
        // Bright streaks thrown out in bursts, falling and bouncing off the ground.
        e.rate = 25.0f;
        e.maxParticles = 400;
        e.duration = 1.5f;
        e.burstCount = 1;
        e.bursts[0] = {0.0f, 40};
        e.lifetime = {0.6f, 1.4f};
        e.shape = EmitterShape::Point;
        e.angle = 55.0f;
        e.speed = {2.5f, 5.5f};
        e.gravity = 1.0f;
        e.drag = 0.4f;
        e.size = {0.025f, 0.045f};
        e.sizeOverLife = FloatCurve{{0.0f, 1.0f}, {1.0f, 0.4f}};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f, 0.95f, 0.75f, 1.0f)},
                                        {0.4f, vec4(1.0f, 0.6f, 0.2f, 1.0f)},
                                        {1.0f, vec4(0.9f, 0.2f, 0.05f, 0.0f)}};
        e.intensity = 8.0f;
        e.rotation = {0.0f, 0.0f};
        e.blend = ParticleBlend::Additive;
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 0.04f;
        e.softness = 0.0f;
        e.collision = ParticleCollision::Ground;
        e.bounce = 0.35f;
        e.friction = 0.3f;
    } else if (name == "dust") {
        // Motes drifting in the light: tiny, slow, long-lived, in a box around the entity.
        e.rate = 12.0f;
        e.maxParticles = 150;
        e.lifetime = {6.0f, 10.0f};
        e.shape = EmitterShape::Box;
        e.boxSize = {4.0f, 2.5f, 4.0f};
        e.angle = 180.0f;
        e.speed = {0.02f, 0.08f};
        e.gravity = 0.002f;
        e.size = {0.02f, 0.04f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f, 0.95f, 0.85f, 0.0f)},
                                        {0.2f, vec4(1.0f, 0.95f, 0.85f, 0.7f)},
                                        {0.8f, vec4(1.0f, 0.95f, 0.85f, 0.7f)},
                                        {1.0f, vec4(1.0f, 0.95f, 0.85f, 0.0f)}};
        e.intensity = 1.5f;
        e.blend = ParticleBlend::Additive;
        e.softness = 0.0f;
        e.lit = 0.6f;
        e.prewarm = true;
    } else if (name == "rain") {
        // Streaks falling from a wide box above the entity.
        e.rate = 600.0f;
        e.maxParticles = 1500;
        e.lifetime = {1.0f, 1.2f};
        e.shape = EmitterShape::Box;
        e.boxSize = {10.0f, 0.2f, 10.0f};
        e.direction = {0.05f, -1.0f, 0.02f};
        e.angle = 2.0f;
        e.speed = {7.0f, 8.0f};
        e.gravity = 0.3f;
        e.size = {0.02f, 0.03f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.8f, 0.86f, 0.95f, 0.55f)}, {1.0f, vec4(0.8f, 0.86f, 0.95f, 0.55f)}};
        e.rotation = {0.0f, 0.0f};
        e.blend = ParticleBlend::Alpha;
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 0.04f;
        e.softness = 0.0f;
        e.lit = 0.5f;
        e.prewarm = true;
    } else if (name == "magic") {
        // A swirl of glowing motes around the entity, violet to cyan, drifting up.
        e.rate = 50.0f;
        e.maxParticles = 300;
        e.lifetime = {1.2f, 2.2f};
        e.shape = EmitterShape::Sphere;
        e.radius = 0.5f;
        e.speed = {0.1f, 0.4f};
        e.gravity = -0.08f;
        e.drag = 0.5f;
        e.size = {0.06f, 0.14f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.0f}, {0.2f, 1.0f}, {1.0f, 0.0f}};
        e.colorOverLife = ColorGradient{{0.0f, vec4(0.7f, 0.4f, 1.0f, 1.0f)},
                                        {0.5f, vec4(0.4f, 0.6f, 1.0f, 1.0f)},
                                        {1.0f, vec4(0.3f, 1.0f, 0.95f, 0.0f)}};
        e.intensity = 6.0f;
        e.blend = ParticleBlend::Additive;
        e.softness = 0.1f;
        e.space = ParticleSpace::Local;
    } else if (!name.empty()) {
        SD_WARN("ParticleEmitter::preset: unknown preset '{}' (fire, smoke, sparks, dust, rain, magic)", name);
    }
    return e;
}

} // namespace sd
