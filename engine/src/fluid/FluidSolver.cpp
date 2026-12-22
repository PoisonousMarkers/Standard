// Position Based Fluids. Lengths inside the density solve are in kernel radii (a
// particle's neighbourhood has radius 1) and every particle has mass 1, so the constants
// below do not depend on the particle size.
#include "fluid/FluidSolver.h"
#include "core/Jobs.h"
#include "core/Profile.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#endif

namespace sd {

namespace {

constexpr float kPoly6 = 315.0f / (64.0f * math::kPi); // W(q) = kPoly6 (1 - q^2)^3
constexpr float kSpiky = 45.0f / math::kPi;            // |grad W(q)| = kSpiky (1 - q)^2
constexpr float kRelaxation = 0.3f;      // softens the density constraint (share of the rest lattice's gradient sum)
constexpr float kTensile = 0.02f;        // short-range repulsion that keeps particles from clumping
constexpr float kTensileRange = 0.3f;    // ... measured against the kernel at this distance
constexpr float kCohesionAccel = 45.0f;  // m/s^2 of pull at cohesion 1
constexpr float kFrictionRate = 30.0f;   // tangential speed lost per second at friction 1
constexpr int kContactsPerParticle = 3;      // a corner has three walls
constexpr float kNeighbourMargin = 1.15f;   // neighbour lists are built once per step, this much wider than the kernel
constexpr u32 kParallelMin = 2048;       // below this many particles a loop stays on the calling thread

float poly6(float q2) {
    const float a = 1.0f - q2;
    return kPoly6 * a * a * a;
}

// Density a particle gets from a wall of liquid at rest beyond a plane `x` kernel radii
// away (0..1), per unit of rest density, and its derivative over x. The kernel integrated
// over the part of its ball that lies beyond the plane.
float boundaryDensity(float x) {
    auto F = [](float t) {
        const float t2 = t * t, t3 = t2 * t;
        return t - 4.0f * t3 / 3.0f + 6.0f * t3 * t2 / 5.0f - 4.0f * t3 * t2 * t2 / 7.0f + t3 * t3 * t3 / 9.0f;
    };
    return (315.0f / 256.0f) * (F(1.0f) - F(x));
}
float boundaryDensityDerivative(float x) {
    const float a = 1.0f - x * x;
    const float a2 = a * a;
    return -(315.0f / 256.0f) * a2 * a2;
}

// Four floats at a time for the loops over a particle's neighbours. SSE2 where there is
// one (every x86-64), plain arrays elsewhere; both give the same results on every thread
// count, because the lanes are always summed in the same order.
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
struct f4 {
    __m128 v;
    f4() : v(_mm_setzero_ps()) {}
    explicit f4(float x) : v(_mm_set1_ps(x)) {}
    explicit f4(__m128 x) : v(x) {}
    static f4 load(const float* p) { return f4(_mm_loadu_ps(p)); }
    float sum() const {
        alignas(16) float lanes[4];
        _mm_store_ps(lanes, v);
        return (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
    }
};
inline f4 operator+(f4 a, f4 b) { return f4(_mm_add_ps(a.v, b.v)); }
inline f4 operator-(f4 a, f4 b) { return f4(_mm_sub_ps(a.v, b.v)); }
inline f4 operator*(f4 a, f4 b) { return f4(_mm_mul_ps(a.v, b.v)); }
inline f4 operator/(f4 a, f4 b) { return f4(_mm_div_ps(a.v, b.v)); }
inline f4 max(f4 a, f4 b) { return f4(_mm_max_ps(a.v, b.v)); }
inline f4 sqrt(f4 a) { return f4(_mm_sqrt_ps(a.v)); }
// value where a <= b, else 0
inline f4 whereLessEqual(f4 a, f4 b, f4 value) { return f4(_mm_and_ps(_mm_cmple_ps(a.v, b.v), value.v)); }
#else
struct f4 {
    float v[4];
    f4() : v{0.0f, 0.0f, 0.0f, 0.0f} {}
    explicit f4(float x) : v{x, x, x, x} {}
    static f4 load(const float* p) {
        f4 r;
        for (int i = 0; i < 4; ++i) r.v[i] = p[i];
        return r;
    }
    float sum() const { return (v[0] + v[1]) + (v[2] + v[3]); }
};
#define SD_F4_OP(name, expr)                                  \
    inline f4 name(f4 a, f4 b) {                              \
        f4 r;                                                 \
        for (int i = 0; i < 4; ++i) r.v[i] = expr;            \
        return r;                                             \
    }
SD_F4_OP(operator+, a.v[i] + b.v[i])
SD_F4_OP(operator-, a.v[i] - b.v[i])
SD_F4_OP(operator*, a.v[i] * b.v[i])
SD_F4_OP(operator/, a.v[i] / b.v[i])
SD_F4_OP(max, a.v[i] > b.v[i] ? a.v[i] : b.v[i])
#undef SD_F4_OP
inline f4 sqrt(f4 a) {
    f4 r;
    for (int i = 0; i < 4; ++i) r.v[i] = std::sqrt(a.v[i]);
    return r;
}
inline f4 whereLessEqual(f4 a, f4 b, f4 value) {
    f4 r;
    for (int i = 0; i < 4; ++i) r.v[i] = a.v[i] <= b.v[i] ? value.v[i] : 0.0f;
    return r;
}
#endif
inline f4& operator+=(f4& a, f4 b) { return a = a + b; }
inline f4& operator-=(f4& a, f4 b) { return a = a - b; }

// The offsets from a particle's neighbours to it, in kernel radii, padded to a multiple of
// four with entries out of reach (they add nothing to any sum).
struct Near {
    float x[FluidSolver::kMaxNeighbours], y[FluidSolver::kMaxNeighbours], z[FluidSolver::kMaxNeighbours];
    u32 padded = 0;
};
inline void gatherNear(Near& near, const vec3* predicted, const u32* row, u32 count, u32 self, const vec3& p, float invRadius) {
    for (u32 k = 0; k < count; ++k) {
        const u32 j = row[k];
        vec3 r = (p - predicted[j]) * invRadius;
        // Two particles on one spot: apart along a fixed direction.
        if (glm::dot(r, r) < 1e-10f) r = (self < j ? 1.0f : -1.0f) * vec3(1e-3f, 2e-3f, 0.5e-3f);
        near.x[k] = r.x;
        near.y[k] = r.y;
        near.z[k] = r.z;
    }
    const u32 padded = (count + 3u) & ~3u;
    for (u32 k = count; k < padded; ++k) {
        near.x[k] = 2.0f;
        near.y[k] = 0.0f;
        near.z[k] = 0.0f;
    }
    near.padded = padded;
}

// False for NaN, infinity and anything too far away to be part of a scene.
bool usable(const vec3& v) { return std::abs(v.x) < 1e7f && std::abs(v.y) < 1e7f && std::abs(v.z) < 1e7f; }

template <typename T> void permute(std::vector<T>& values, const std::vector<u32>& order, std::vector<T>& scratch) {
    scratch.resize(values.size());
    for (size_t i = 0; i < order.size(); ++i) scratch[i] = values[order[i]];
    values.swap(scratch);
}

} // namespace

template <typename Fn> void FluidSolver::parallel(u32 n, Fn&& fn) {
    const u32 workers = m_jobs ? static_cast<u32>(m_jobs->workerCount()) : 0u;
    if (workers == 0 || n < kParallelMin) {
        fn(0u, n);
        return;
    }
    // One chunk per thread (the caller takes one). Each index is computed on its own, so
    // the split never changes a result.
    const u32 chunks = std::min<u32>(std::min<u32>(workers + 1, n / (kParallelMin / 4)), 32u);
    std::array<JobHandle, 32> handles;
    const u32 per = (n + chunks - 1) / chunks;
    for (u32 c = 1; c < chunks; ++c) {
        const u32 begin = c * per, end = std::min(n, begin + per);
        if (begin >= end) continue;
        handles[c] = m_jobs->submit([&fn, begin, end] { fn(begin, end); });
    }
    fn(0u, std::min(n, per));
    for (u32 c = 1; c < chunks; ++c) m_jobs->wait(handles[c]);
}

void FluidSolver::ensureConstants() {
    if (m_constantsFor == kSupport) return;
    m_constantsFor = kSupport;
    // A cubic lattice at rest spacing: its density is the rest density.
    const float s = 1.0f / kSupport; // rest spacing in kernel radii
    const int reach = static_cast<int>(std::ceil(kSupport));
    float density = 0.0f, gradients = 0.0f;
    for (int z = -reach; z <= reach; ++z)
        for (int y = -reach; y <= reach; ++y)
            for (int x = -reach; x <= reach; ++x) {
                const float q2 = (static_cast<float>(x * x + y * y + z * z)) * s * s;
                if (q2 >= 1.0f) continue;
                density += poly6(q2);
                if (q2 > 0.0f) {
                    const float q = std::sqrt(q2);
                    const float g = kSpiky * (1.0f - q) * (1.0f - q);
                    gradients += g * g;
                }
            }
    m_restDensity = density;
    m_gradientScale = gradients / (density * density);
}

void FluidSolver::resizeScratch() {
    const size_t n = m_position.size();
    m_predicted.resize(n);
    m_delta.resize(n);
    m_push.resize(n);
    m_lambda.resize(n);
    m_neighbours.resize(n * kMaxNeighbours);
    m_neighbourCount.resize(n);
    m_cellOf.resize(n);
    m_order.resize(n);
    m_contactNormal.resize(n * kContactsPerParticle);
    m_contactPoint.resize(n * kContactsPerParticle);
    m_contactDistance.resize(n * kContactsPerParticle);
    m_contactCollider.resize(n * kContactsPerParticle);
}

bool FluidSolver::add(const vec3& position, const vec3& velocity, size_t limit) {
    if (limit > 0 && m_position.size() >= limit) return false;
    if (!usable(position) || !usable(velocity)) return false; // an emitter that isn't anywhere
    if (m_position.empty()) m_bounds = AABB{position, position};
    else {
        m_bounds.min = glm::min(m_bounds.min, position);
        m_bounds.max = glm::max(m_bounds.max, position);
    }
    m_position.push_back(position);
    m_velocity.push_back(velocity);
    m_previous.push_back(position);
    m_age.push_back(0.0f);
    m_density.push_back(1.0f);
    return true;
}

size_t FluidSolver::addBox(const AABB& box, const vec3& velocity, size_t limit, float jitter) {
    const float d = spacing();
    const vec3 size = box.max - box.min;
    if (size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f) return 0;
    // As many particles as fit, centred in the box.
    const ivec3 n = glm::max(ivec3(glm::floor(size / d + 0.5f)), ivec3(1));
    const vec3 start = (box.min + box.max) * 0.5f - (vec3(n) - 1.0f) * 0.5f * d;
    size_t added = 0;
    u32 rng = 0x9e3779b9u;
    auto random = [&]() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float>(rng & 0xffffff) / static_cast<float>(0xffffff) - 0.5f;
    };
    for (int y = 0; y < n.y; ++y)
        for (int z = 0; z < n.z; ++z)
            for (int x = 0; x < n.x; ++x) {
                vec3 p = start + vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) * d;
                if (jitter > 0.0f) p += vec3(random(), random(), random()) * (d * 0.5f * jitter);
                if (!add(p, velocity, limit)) return added;
                ++added;
            }
    return added;
}

size_t FluidSolver::addSphere(const vec3& centre, float radius, const vec3& velocity, size_t limit) {
    const float d = spacing();
    const int n = std::max(static_cast<int>(std::floor(radius / d)), 0);
    size_t added = 0;
    for (int y = -n; y <= n; ++y)
        for (int z = -n; z <= n; ++z)
            for (int x = -n; x <= n; ++x) {
                const vec3 o = vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) * d;
                if (glm::dot(o, o) > radius * radius) continue;
                if (!add(centre + o, velocity, limit)) return added;
                ++added;
            }
    return added;
}

void FluidSolver::clear() {
    m_position.clear();
    m_velocity.clear();
    m_previous.clear();
    m_age.clear();
    m_density.clear();
    m_bounds = AABB{};
}

void FluidSolver::rest() {
    std::fill(m_velocity.begin(), m_velocity.end(), vec3(0.0f));
    m_previous = m_position;
}

void FluidSolver::updateBounds() {
    if (m_position.empty()) {
        m_bounds = AABB{};
        return;
    }
    vec3 lo(std::numeric_limits<float>::max()), hi(std::numeric_limits<float>::lowest());
    for (const vec3& p : m_position) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    m_bounds = AABB{lo, hi};
}

void FluidSolver::step(float dt, std::span<FluidCollider> colliders) {
    SD_PROFILE_SCOPE("Fluid solver");
    const auto start = std::chrono::steady_clock::now();
    m_stats = {};
    for (FluidCollider& c : colliders) {
        c.impulse = vec3(0.0f);
        c.angularImpulse = vec3(0.0f);
    }
    if (dt <= 0.0f) return;
    // A broken collider can throw a particle to infinity: it would stretch the grid without end.
    for (size_t i = 0; i < m_position.size();) {
        if (usable(m_position[i]) && usable(m_velocity[i])) {
            ++i;
            continue;
        }
        const auto drop = [i](auto& values) {
            values[i] = values.back();
            values.pop_back();
        };
        drop(m_position);
        drop(m_velocity);
        drop(m_previous);
        drop(m_age);
        drop(m_density);
    }
    if (m_position.empty()) return;
    ensureConstants();
    params.radius = std::max(params.radius, 1e-3f);
    m_previous = m_position;
    for (float& a : m_age) a += dt;

    resizeScratch();
    buildGrid(dt);
    findNeighbours();
    const int substeps = std::clamp(params.substeps, 1, 16);
    const float h = dt / static_cast<float>(substeps);
    for (int s = 0; s < substeps; ++s) substep(h, colliders);

    updateBounds();
    // Stats of the final state.
    double neighbours = 0.0, density = 0.0, speed2 = 0.0;
    u32 dense = 0;
    float maxDensity = 0.0f;
    for (size_t i = 0; i < m_position.size(); ++i) {
        speed2 += glm::dot(m_velocity[i], m_velocity[i]);
        neighbours += m_neighbourCount[i];
        maxDensity = std::max(maxDensity, m_density[i]);
        if (m_neighbourCount[i] >= 20) {
            density += m_density[i];
            ++dense;
        }
    }
    m_stats.neighbours = static_cast<float>(neighbours / static_cast<double>(m_position.size()));
    m_stats.maxDensity = maxDensity;
    m_stats.avgDensity = dense ? static_cast<float>(density / dense) : 0.0f;
    m_stats.contacts = m_contactCount;
    m_stats.meanSquareSpeed = static_cast<float>(speed2 / static_cast<double>(m_position.size()));
    m_stats.stepMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void FluidSolver::substep(float h, std::span<FluidCollider> colliders) {
    const u32 n = static_cast<u32>(m_position.size());

    // Predict: gravity, then where each particle would get to on its own.
    const vec3 gravity = params.gravity;
    const float maxSpeed = std::max(params.maxSpeed, 0.1f);
    parallel(n, [&](u32 begin, u32 end) {
        for (u32 i = begin; i < end; ++i) {
            vec3 v = m_velocity[i] + gravity * h;
            const float speed2 = glm::dot(v, v);
            if (speed2 > maxSpeed * maxSpeed) v *= maxSpeed / std::sqrt(speed2);
            m_velocity[i] = v;
            m_predicted[i] = m_position[i] + v * h;
        }
    });

    detectContacts(colliders, h);
    solveDensity(h);
    finishVelocities(h, colliders);
}

// Sorts the particles by grid cell (x fastest), so that the cells next to each other along
// x are next to each other in memory: a particle's neighbourhood is nine short runs. The
// grid covers the particles' bounds; with a huge spread the cells grow to keep the grid
// small (a far-flung droplet costs speed, never correctness).
void FluidSolver::buildGrid(float dt) {
    const float halfStep = dt * 0.5f;
    SD_PROFILE_SCOPE("Fluid: sort");
    const u32 n = static_cast<u32>(m_position.size());
    updateBounds();
    const float reach = kernelRadius() * kNeighbourMargin;
    const vec3 extent = m_bounds.max - m_bounds.min;
    float cell = reach;
    constexpr double kMaxCells = 1 << 20;
    for (;;) {
        const glm::dvec3 dims = glm::floor(glm::dvec3(extent) / static_cast<double>(cell)) + 1.0;
        if (dims.x * dims.y * dims.z <= kMaxCells) break;
        cell *= 1.26f;
    }
    m_gridCell = cell;
    m_gridOrigin = m_bounds.min;
    m_gridDims = ivec3(glm::floor(extent / cell)) + 1;
    const u32 cells = static_cast<u32>(m_gridDims.x) * static_cast<u32>(m_gridDims.y) * static_cast<u32>(m_gridDims.z);
    m_cellStart.assign(static_cast<size_t>(cells) + 1, 0u);
    const float invCell = 1.0f / cell;
    for (u32 i = 0; i < n; ++i) {
        const ivec3 c = glm::clamp(ivec3((m_position[i] - m_gridOrigin) * invCell), ivec3(0), m_gridDims - 1);
        const u32 key = (static_cast<u32>(c.z) * static_cast<u32>(m_gridDims.y) + static_cast<u32>(c.y)) * static_cast<u32>(m_gridDims.x) +
                        static_cast<u32>(c.x);
        m_cellOf[i] = key;
        m_cellStart[key + 1]++;
    }
    for (u32 k = 0; k < cells; ++k) m_cellStart[k + 1] += m_cellStart[k];
    // Counting sort (stable): order[slot] = the particle that goes there.
    m_cursor.assign(m_cellStart.begin(), m_cellStart.end() - 1);
    for (u32 i = 0; i < n; ++i) m_order[m_cursor[m_cellOf[i]]++] = i;

    permute(m_position, m_order, m_scratchVec);
    permute(m_velocity, m_order, m_scratchVec);
    permute(m_previous, m_order, m_scratchVec);
    permute(m_age, m_order, m_scratchFloat);
    permute(m_density, m_order, m_scratchFloat);
    // Coordinates on their own for the neighbour search's inner loop: where each particle
    // will be half way through the step if nothing stops it, so that the lists fit the
    // whole step as well as they can.
    m_sortedX.resize(n);
    m_sortedY.resize(n);
    m_sortedZ.resize(n);
    for (u32 i = 0; i < n; ++i) {
        const vec3 p = m_position[i] + m_velocity[i] * halfStep;
        m_sortedX[i] = p.x;
        m_sortedY[i] = p.y;
        m_sortedZ[i] = p.z;
    }
}

// Once per step, a little wider than the kernel so the lists stay good through the substeps.
void FluidSolver::findNeighbours() {
    SD_PROFILE_SCOPE("Fluid: neighbours");
    const u32 n = static_cast<u32>(m_position.size());
    const float reach = kernelRadius() * kNeighbourMargin;
    const float reach2 = reach * reach;
    const float invCell = 1.0f / m_gridCell;
    const ivec3 dims = m_gridDims;
    const float* sx = m_sortedX.data();
    const float* sy = m_sortedY.data();
    const float* sz = m_sortedZ.data();
    parallel(n, [&](u32 begin, u32 end) {
        constexpr u32 kChunk = 64;
        float d2[kChunk];
        u32 near[kChunk];
        for (u32 i = begin; i < end; ++i) {
            const float px = sx[i], py = sy[i], pz = sz[i];
            const ivec3 c = glm::clamp(ivec3((m_position[i] - m_gridOrigin) * invCell), ivec3(0), dims - 1);
            u32* row = &m_neighbours[static_cast<size_t>(i) * kMaxNeighbours];
            u32 count = 0;
            const int x0 = std::max(c.x - 1, 0), x1 = std::min(c.x + 1, dims.x - 1);
            for (int z = std::max(c.z - 1, 0); z <= std::min(c.z + 1, dims.z - 1); ++z)
                for (int y = std::max(c.y - 1, 0); y <= std::min(c.y + 1, dims.y - 1); ++y) {
                    const u32 line = (static_cast<u32>(z) * static_cast<u32>(dims.y) + static_cast<u32>(y)) * static_cast<u32>(dims.x);
                    const u32 last = m_cellStart[line + static_cast<u32>(x1) + 1];
                    for (u32 first = m_cellStart[line + static_cast<u32>(x0)]; first < last; first += kChunk) {
                        const u32 m = std::min(kChunk, last - first);
                        for (u32 k = 0; k < m; ++k) { // no branches: the compiler vectorises this
                            const float dx = px - sx[first + k], dy = py - sy[first + k], dz = pz - sz[first + k];
                            d2[k] = dx * dx + dy * dy + dz * dz;
                        }
                        u32 found = 0;
                        for (u32 k = 0; k < m; ++k) { // no branches here either
                            near[found] = first + k;
                            found += static_cast<u32>(d2[k] < reach2) & static_cast<u32>(first + k != i);
                        }
                        found = std::min(found, kMaxNeighbours - count);
                        for (u32 k = 0; k < found; ++k) row[count + k] = near[k];
                        count += found;
                    }
                }
            m_neighbourCount[i] = static_cast<u8>(count);
        }
    });
}

// For every particle: the nearest collider surfaces within reach (up to three: a corner),
// as planes. A particle that moved far this substep is swept along its path first, so that
// it cannot jump through a thin wall.
void FluidSolver::detectContacts(std::span<FluidCollider> colliders, float /*h*/) {
    SD_PROFILE_SCOPE("Fluid: contacts");
    const u32 n = static_cast<u32>(m_position.size());
    m_contactCount = 0;
    if (colliders.empty()) {
        std::fill(m_contactCollider.begin(), m_contactCollider.end(), -1);
        return;
    }
    const float reach = kernelRadius();
    const float skin = params.radius;
    parallel(n, [&](u32 begin, u32 end) {
        for (u32 i = begin; i < end; ++i) {
            const size_t slot = static_cast<size_t>(i) * kContactsPerParticle;
            for (int k = 0; k < kContactsPerParticle; ++k) m_contactCollider[slot + static_cast<size_t>(k)] = -1;
            int held = 0;
            const vec3 from = m_position[i];
            vec3 to = m_predicted[i];
            // Keeps the nearest surfaces, nearest first.
            auto keepContact = [&](float dist, const vec3& normal, size_t collider) {
                int place = held;
                while (place > 0 && dist < m_contactDistance[slot + static_cast<size_t>(place) - 1]) --place;
                if (place >= kContactsPerParticle) return;
                held = std::min(held + 1, kContactsPerParticle);
                for (int k = held - 1; k > place; --k) {
                    const size_t d = slot + static_cast<size_t>(k);
                    m_contactCollider[d] = m_contactCollider[d - 1];
                    m_contactNormal[d] = m_contactNormal[d - 1];
                    m_contactPoint[d] = m_contactPoint[d - 1];
                    m_contactDistance[d] = m_contactDistance[d - 1];
                }
                const size_t s = slot + static_cast<size_t>(place);
                m_contactCollider[s] = static_cast<i32>(collider);
                m_contactNormal[s] = normal;
                m_contactPoint[s] = to - normal * dist; // a point of the surface
                m_contactDistance[s] = dist;
            };
            const vec3 lo = glm::min(from, to) - vec3(reach), hi = glm::max(from, to) + vec3(reach);
            for (size_t c = 0; c < colliders.size(); ++c) {
                const FluidCollider& col = colliders[c];
                if (lo.x > col.bounds.max.x || hi.x < col.bounds.min.x || lo.y > col.bounds.max.y || hi.y < col.bounds.min.y ||
                    lo.z > col.bounds.max.z || hi.z < col.bounds.min.z)
                    continue;
                if (col.shape == FluidCollider::Shape::Container) {
                    // Every wall pair within reach is a surface of its own.
                    const vec3 local = glm::conjugate(col.rotation) * (to - col.position);
                    for (int axis = 0; axis < 3; ++axis) {
                        const float room = col.halfExtents[axis] - std::abs(local[axis]);
                        if (room > reach) continue;
                        vec3 normal(0.0f);
                        normal[axis] = local[axis] >= 0.0f ? -1.0f : 1.0f;
                        keepContact(room, col.rotation * normal, c);
                    }
                    continue;
                }
                float dist;
                vec3 normal;
                // Fast particle: walk the path in steps no longer than the gap to the surface.
                const vec3 move = to - from;
                const float length = glm::length(move);
                if (length > skin && col.shape != FluidCollider::Shape::HeightField) {
                    float d;
                    vec3 hitNormal;
                    if (col.distance(from, length + skin, d, hitNormal) && d > 0.0f) {
                        float t = 0.0f;
                        vec3 p = from;
                        bool hit = false;
                        for (int it = 0; it < 8; ++it) {
                            const float gap = d - skin;
                            if (gap < 1e-4f) {
                                hit = true;
                                break;
                            }
                            t += gap / length;
                            if (t >= 1.0f) break;
                            p = from + move * t;
                            if (!col.distance(p, length + skin, d, hitNormal)) break;
                        }
                        if (hit && t < 1.0f) {
                            // Stop at the surface and keep the part of the motion along it.
                            vec3 rest = to - p;
                            rest -= hitNormal * std::min(glm::dot(rest, hitNormal), 0.0f);
                            to = p + rest;
                            m_predicted[i] = to;
                        }
                    }
                }
                if (col.distance(to, reach, dist, normal)) keepContact(dist, normal, c);
            }
        }
    });
}

void FluidSolver::solveDensity(float h) {
    SD_PROFILE_SCOPE("Fluid: density");
    (void)h;
    const u32 n = static_cast<u32>(m_position.size());
    const float radius = kernelRadius();
    const float invRadius = 1.0f / radius;
    const float rest = m_restDensity;
    const float invRest = 1.0f / rest;
    const float epsilon = kRelaxation * m_gradientScale;
    const float tensile = kTensile / m_gradientScale;
    const float invTensileRef = 1.0f / poly6(kTensileRange * kTensileRange);
    const float skin = params.radius;
    std::fill(m_push.begin(), m_push.end(), vec3(0.0f));

    const int iterations = std::clamp(params.iterations, 1, 32);
    for (int iteration = 0; iteration < iterations; ++iteration) {
        // Density and the constraint multiplier of every particle.
        parallel(n, [&](u32 begin, u32 end) {
            Near near;
            const f4 one(1.0f), zero(0.0f), tiny(1e-5f);
            for (u32 i = begin; i < end; ++i) {
                const vec3 p = m_predicted[i];
                gatherNear(near, m_predicted.data(), &m_neighbours[static_cast<size_t>(i) * kMaxNeighbours], m_neighbourCount[i], i, p, invRadius);
                f4 sumW, gx, gy, gz, g2;
                for (u32 k = 0; k < near.padded; k += 4) {
                    const f4 rx = f4::load(near.x + k), ry = f4::load(near.y + k), rz = f4::load(near.z + k);
                    const f4 q2 = rx * rx + ry * ry + rz * rz;
                    const f4 a = max(one - q2, zero);
                    sumW += a * a * a;
                    const f4 q = sqrt(q2);
                    const f4 b = max(one - q, zero);
                    const f4 slope = b * b / max(q, tiny); // |grad W| / q, without the kernel constant
                    gx += rx * slope;
                    gy += ry * slope;
                    gz += rz * slope;
                    g2 += slope * slope * q2;
                }
                float density = kPoly6 * (1.0f + sumW.sum());
                vec3 gradient = vec3(gx.sum(), gy.sum(), gz.sum()) * -kSpiky;
                float gradient2 = g2.sum() * (kSpiky * kSpiky);
                const size_t slot = static_cast<size_t>(i) * kContactsPerParticle;
                if (m_contactCollider[slot] >= 0) {
                    const float x = glm::dot(p - m_contactPoint[slot], m_contactNormal[slot]) * invRadius;
                    if (x < 1.0f) {
                        const float xc = std::max(x, 0.0f);
                        density += rest * boundaryDensity(xc);
                        const vec3 g = m_contactNormal[slot] * (rest * boundaryDensityDerivative(xc));
                        gradient += g;
                        gradient2 += glm::dot(g, g);
                    }
                }
                const float ratio = density * invRest;
                m_density[i] = ratio;
                const float c = ratio - 1.0f;
                // Only squeezing is corrected: a liquid does not pull itself together to fill a gap.
                m_lambda[i] = c > 0.0f ? -c / ((gradient2 + glm::dot(gradient, gradient)) * invRest * invRest + epsilon) : 0.0f;
            }
        });

        // Position corrections.
        parallel(n, [&](u32 begin, u32 end) {
            Near near;
            float neighbourLambda[kMaxNeighbours];
            const f4 one(1.0f), zero(0.0f), tiny(1e-5f);
            const f4 tensileWeight(kPoly6 * invTensileRef), tensileScale(-tensile);
            for (u32 i = begin; i < end; ++i) {
                const vec3 p = m_predicted[i];
                const u32* row = &m_neighbours[static_cast<size_t>(i) * kMaxNeighbours];
                const u32 count = m_neighbourCount[i];
                const float lambda = m_lambda[i];
                gatherNear(near, m_predicted.data(), row, count, i, p, invRadius);
                for (u32 k = 0; k < count; ++k) neighbourLambda[k] = m_lambda[row[k]];
                for (u32 k = count; k < near.padded; ++k) neighbourLambda[k] = 0.0f;
                const f4 own(lambda);
                f4 dx, dy, dz;
                for (u32 k = 0; k < near.padded; k += 4) {
                    const f4 rx = f4::load(near.x + k), ry = f4::load(near.y + k), rz = f4::load(near.z + k);
                    const f4 q2 = rx * rx + ry * ry + rz * rz;
                    const f4 a = max(one - q2, zero);
                    f4 w = a * a * a * tensileWeight;
                    w = w * w;
                    const f4 q = sqrt(q2);
                    const f4 b = max(one - q, zero);
                    const f4 f = (own + f4::load(neighbourLambda + k) + w * w * tensileScale) * (b * b / max(q, tiny));
                    dx += rx * f;
                    dy += ry * f;
                    dz += rz * f;
                }
                const vec3 delta = vec3(dx.sum(), dy.sum(), dz.sum()) * -kSpiky;
                vec3 fromWall(0.0f);
                const size_t slot = static_cast<size_t>(i) * kContactsPerParticle;
                if (lambda != 0.0f && m_contactCollider[slot] >= 0) {
                    const float x = glm::dot(p - m_contactPoint[slot], m_contactNormal[slot]) * invRadius;
                    if (x < 1.0f)
                        fromWall = m_contactNormal[slot] * (lambda * rest * boundaryDensityDerivative(std::max(x, 0.0f)));
                }
                m_delta[i] = (delta + fromWall) * (invRest * radius);
                m_push[i] += fromWall * (invRest * radius);
            }
        });

        // Apply, then keep every particle outside its nearby surfaces.
        parallel(n, [&](u32 begin, u32 end) {
            for (u32 i = begin; i < end; ++i) {
                vec3 p = m_predicted[i] + m_delta[i];
                const size_t slot = static_cast<size_t>(i) * kContactsPerParticle;
                for (int k = 0; k < kContactsPerParticle; ++k) {
                    const size_t s = slot + static_cast<size_t>(k);
                    if (m_contactCollider[s] < 0) break;
                    const float dist = glm::dot(p - m_contactPoint[s], m_contactNormal[s]);
                    if (dist < skin) {
                        const vec3 out = m_contactNormal[s] * (skin - dist);
                        p += out;
                        if (k == 0) m_push[i] += out;
                    }
                }
                m_predicted[i] = p;
            }
        });
    }
}

void FluidSolver::finishVelocities(float h, std::span<FluidCollider> colliders) {
    SD_PROFILE_SCOPE("Fluid: velocities");
    const u32 n = static_cast<u32>(m_position.size());
    const float invH = 1.0f / h;
    const float radius = kernelRadius();
    const float invRadius = 1.0f / radius;
    const float invRest = 1.0f / m_restDensity;
    const float skin = params.radius;
    const float maxSpeed = std::max(params.maxSpeed, 0.1f);
    const float keep = std::exp(-std::max(params.drag, 0.0f) * h);

    // Velocity from the distance covered.
    parallel(n, [&](u32 begin, u32 end) {
        for (u32 i = begin; i < end; ++i) {
            vec3 v = (m_predicted[i] - m_position[i]) * invH * keep;
            const float speed2 = glm::dot(v, v);
            if (speed2 > maxSpeed * maxSpeed) v *= maxSpeed / std::sqrt(speed2);
            m_velocity[i] = v;
        }
    });

    // Vorticity confinement: find where the liquid spins and push along the spin's rim.
    const float vorticity = std::clamp(params.vorticity, 0.0f, 1.0f);
    if (vorticity > 0.0f) {
        std::vector<vec3>& curl = m_delta; // free after the density solve
        parallel(n, [&](u32 begin, u32 end) {
            for (u32 i = begin; i < end; ++i) {
                const vec3 p = m_predicted[i];
                const u32* row = &m_neighbours[static_cast<size_t>(i) * kMaxNeighbours];
                vec3 w(0.0f);
                for (u32 k = 0; k < m_neighbourCount[i]; ++k) {
                    const u32 j = row[k];
                    const vec3 r = (p - m_predicted[j]) * invRadius;
                    const float q2 = glm::dot(r, r);
                    if (q2 >= 1.0f || q2 < 1e-10f) continue;
                    const float q = std::sqrt(q2);
                    const vec3 g = r * (-kSpiky * (1.0f - q) * (1.0f - q) / q);
                    w += glm::cross(m_velocity[j] - m_velocity[i], g);
                }
                curl[i] = w * (invRest * invRadius);
            }
        });
        m_scratchVec.resize(n);
        parallel(n, [&](u32 begin, u32 end) {
            for (u32 i = begin; i < end; ++i) {
                const vec3 p = m_predicted[i];
                const u32* row = &m_neighbours[static_cast<size_t>(i) * kMaxNeighbours];
                const float own = glm::length(curl[i]);
                vec3 eta(0.0f);
                for (u32 k = 0; k < m_neighbourCount[i]; ++k) {
                    const u32 j = row[k];
                    const vec3 r = (p - m_predicted[j]) * invRadius;
                    const float q2 = glm::dot(r, r);
                    if (q2 >= 1.0f || q2 < 1e-10f) continue;
                    const float q = std::sqrt(q2);
                    eta += r * ((glm::length(curl[j]) - own) * (-kSpiky * (1.0f - q) * (1.0f - q) / q));
                }
                const float len = glm::length(eta);
                m_scratchVec[i] = len > 1e-6f ? glm::cross(eta / len, curl[i]) * (vorticity * 0.05f * radius * h) : vec3(0.0f);
            }
        });
        for (u32 i = 0; i < n; ++i) m_velocity[i] += m_scratchVec[i];
    }

    // Viscosity (neighbours share their velocity) and cohesion (neighbours pull together).
    const float viscosity = std::clamp(params.viscosity, 0.0f, 1.0f);
    const float cohesion = std::clamp(params.cohesion, 0.0f, 2.0f) * kCohesionAccel * h;
    if (viscosity > 0.0f || cohesion > 0.0f) {
        m_scratchVec.resize(n);
        parallel(n, [&](u32 begin, u32 end) {
            Near near;
            float vx[kMaxNeighbours], vy[kMaxNeighbours], vz[kMaxNeighbours];
            const f4 one(1.0f), zero(0.0f), tiny(1e-5f), half(0.5f);
            const f4 splineScale(32.0f / math::kPi), splineOffset(1.0f / 64.0f);
            for (u32 i = begin; i < end; ++i) {
                const vec3 p = m_predicted[i];
                const vec3 v = m_velocity[i];
                const u32* row = &m_neighbours[static_cast<size_t>(i) * kMaxNeighbours];
                const u32 count = m_neighbourCount[i];
                gatherNear(near, m_predicted.data(), row, count, i, p, invRadius);
                for (u32 k = 0; k < count; ++k) {
                    const vec3 other = m_velocity[row[k]];
                    vx[k] = other.x - v.x;
                    vy[k] = other.y - v.y;
                    vz[k] = other.z - v.z;
                }
                for (u32 k = count; k < near.padded; ++k) vx[k] = vy[k] = vz[k] = 0.0f;
                f4 sx, sy, sz, px, py, pz;
                for (u32 k = 0; k < near.padded; k += 4) {
                    const f4 rx = f4::load(near.x + k), ry = f4::load(near.y + k), rz = f4::load(near.z + k);
                    const f4 q2 = rx * rx + ry * ry + rz * rz;
                    const f4 a = max(one - q2, zero);
                    const f4 w = a * a * a;
                    sx += f4::load(vx + k) * w;
                    sy += f4::load(vy + k) * w;
                    sz += f4::load(vz + k) * w;
                    // Akinci et al. 2013 cohesion spline: pulls at mid range, pushes up close.
                    const f4 q = sqrt(q2);
                    const f4 c = max(one - q, zero) * q;
                    const f4 c3 = c * c * c;
                    const f4 f = splineScale * (c3 + whereLessEqual(q, half, c3 - splineOffset)) / max(q, tiny);
                    px -= rx * f;
                    py -= ry * f;
                    pz -= rz * f;
                }
                const vec3 shared = vec3(sx.sum(), sy.sum(), sz.sum()) * kPoly6;
                const vec3 pull(px.sum(), py.sum(), pz.sum());
                m_scratchVec[i] = v + shared * (viscosity * invRest) + pull * cohesion;
            }
        });
        m_velocity.swap(m_scratchVec);
    }

    // Surfaces: friction against (moving) colliders, and the push the liquid gave them.
    const float friction = std::clamp(params.friction, 0.0f, 1.0f);
    const float mass = particleMass();
    u32 contacts = 0;
    for (u32 i = 0; i < n; ++i) {
        const size_t slot = static_cast<size_t>(i) * kContactsPerParticle;
        const i32 ci = m_contactCollider[slot];
        if (ci < 0) continue;
        FluidCollider& col = colliders[static_cast<size_t>(ci)];
        const vec3 p = m_predicted[i];
        const vec3 normal = m_contactNormal[slot];
        const float dist = glm::dot(p - m_contactPoint[slot], normal);
        if (dist < skin * 1.5f) {
            ++contacts;
            const vec3 wall = col.velocityAt(p);
            const vec3 rel = m_velocity[i] - wall;
            const float vn = glm::dot(rel, normal);
            vec3 tangent = rel - normal * vn;
            tangent *= std::exp(-friction * col.friction * kFrictionRate * h);
            // A wall that moves into the liquid carries it along its normal.
            m_velocity[i] = wall + tangent + normal * std::max(vn, 0.0f);
        }
        if (col.dynamic) {
            const vec3 push = m_push[i];
            if (push.x != 0.0f || push.y != 0.0f || push.z != 0.0f) {
                // The particle gained mass * push / h of momentum from the body: the body loses it.
                const vec3 impulse = push * (-mass * invH);
                col.impulse += impulse;
                col.angularImpulse += glm::cross(p - col.position, impulse);
            }
        }
    }
    m_contactCount = contacts;

    m_position = m_predicted;
}

} // namespace sd
