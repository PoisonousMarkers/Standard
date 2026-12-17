#pragma once
// Particle liquid solver: Position Based Fluids (Macklin & Mueller 2013) on plain arrays,
// with no World, physics or renderer behind it. The FluidSystem owns one per Fluid
// component; tests and tools can run one on their own:
//
//   FluidSolver solver;
//   solver.params.radius = 0.05f;                       // particles rest 10 cm apart
//   solver.addBox({{-0.5f, 0, -0.5f}, {0.5f, 1, 0.5f}}); // a block of liquid
//   FluidCollider floor = FluidCollider::box({0, -0.5f, 0}, quat(1, 0, 0, 0), {5, 0.5f, 5});
//   for (int i = 0; i < 120; ++i) solver.step(1.0f / 60.0f, {&floor, 1});
//
// One step: every particle is moved by gravity, then the solver shifts particles until no
// place holds more liquid than its rest density allows (so the liquid keeps its volume),
// pushes them out of the colliders, and derives the new velocities from how far they got.
// Viscosity, surface tension and vorticity are applied to the velocities afterwards.
//
// Particles are kept sorted by grid cell, so their order changes every step: an index
// only means something until the next step().
#include "core/Types.h"
#include "fluid/FluidCollision.h"
#include "math/Geometry.h"
#include "math/Math.h"
#include <span>
#include <vector>

namespace sd {

class JobSystem;

struct FluidSolverParams {
    float radius = 0.05f;      // metres; particles rest 2 * radius apart
    float viscosity = 0.05f;   // 0 thin (water) .. 1 thick (honey)
    float cohesion = 0.1f;     // 0 none .. 1: neighbours pull together (surface tension, droplets)
    float vorticity = 0.0f;    // 0 none .. 1: puts back swirl the solver damps away
    float friction = 0.1f;     // against colliders: 0 slides freely .. 1 sticks
    float drag = 0.0f;         // share of the velocity lost per second (air resistance, thick liquids)
    vec3 gravity{0.0f, -9.81f, 0.0f};
    int substeps = 2;          // solver passes per step(); more = stiffer and steadier
    int iterations = 3;        // density iterations per substep
    float maxSpeed = 40.0f;    // m/s cap, so a bad frame cannot blow the liquid apart
    float density = 1000.0f;   // kg/m3: how hard the liquid pushes bodies (water 1000)
};

class FluidSolver {
public:
    FluidSolverParams params;

    // Worker threads for the heavy loops (nullptr: everything on the calling thread).
    // Results do not depend on the number of threads.
    void setJobSystem(JobSystem* jobs) { m_jobs = jobs; }

    // --- Particles ---
    size_t count() const { return m_position.size(); }
    bool empty() const { return m_position.empty(); }
    // Adds one particle; false when `limit` (if > 0) is reached.
    bool add(const vec3& position, const vec3& velocity = vec3(0.0f), size_t limit = 0);
    // Fills a box / sphere with particles at rest spacing. Returns how many were added
    // (fewer than fit when `limit` is reached). `jitter` (0..1) breaks up the lattice.
    size_t addBox(const AABB& box, const vec3& velocity = vec3(0.0f), size_t limit = 0, float jitter = 0.0f);
    size_t addSphere(const vec3& centre, float radius, const vec3& velocity = vec3(0.0f), size_t limit = 0);
    void clear();
    // Stop all motion where the liquid is (velocities to zero, nothing left to blend from).
    void rest();
    // Removes the particles for which pred(index) is true. Returns how many.
    template <typename Pred> size_t removeIf(Pred pred);

    std::span<const vec3> positions() const { return m_position; }
    std::span<const vec3> velocities() const { return m_velocity; }
    // Where each particle was before the last step() (same order as positions()): rendering
    // blends between the two.
    std::span<const vec3> previousPositions() const { return m_previous; }
    std::span<const float> ages() const { return m_age; }           // seconds since the particle was added
    // Density over rest density after the last step: about 1 inside the liquid, less at the
    // surface and in spray.
    std::span<const float> densities() const { return m_density; }
    std::span<vec3> mutableVelocities() { return m_velocity; }
    std::span<vec3> mutablePositions() { return m_position; }
    // Bounds of the particle centres (empty box at the origin when there are none).
    const AABB& bounds() const { return m_bounds; }

    // --- Derived sizes ---
    float spacing() const { return 2.0f * params.radius; }           // rest distance between particles
    float kernelRadius() const { return kSupport * spacing(); }      // how far a particle feels its neighbours
    float particleMass() const { return params.density * spacing() * spacing() * spacing(); } // kg
    float particleVolume() const { return spacing() * spacing() * spacing(); }                // m3

    // --- Simulation ---
    // Advance by dt seconds against these colliders. Dynamic colliders receive the
    // liquid's push in their `impulse` / `angularImpulse` (kg m/s, summed over the step);
    // the caller hands those to the physics.
    void step(float dt, std::span<FluidCollider> colliders = {});

    struct Stats {
        float stepMs = 0.0f;       // wall time of the last step()
        float neighbours = 0.0f;   // average neighbours per particle
        float maxDensity = 0.0f;   // highest density / rest density
        float avgDensity = 0.0f;   // average over particles with at least a few neighbours
        u32 contacts = 0;          // particles touching a collider
        float meanSquareSpeed = 0.0f; // average of speed^2 over the particles, m2/s2
    };
    const Stats& stats() const { return m_stats; }

    // Kernel support in rest spacings.
    static constexpr float kSupport = 1.8f;
    static constexpr u32 kMaxNeighbours = 64;

private:
    void substep(float h, std::span<FluidCollider> colliders);
    void buildGrid(float dt);
    void findNeighbours();
    void detectContacts(std::span<FluidCollider> colliders, float h);
    void solveDensity(float h);
    void finishVelocities(float h, std::span<FluidCollider> colliders);
    void ensureConstants();
    void resizeScratch();
    void updateBounds();
    template <typename Fn> void parallel(u32 n, Fn&& fn);

    JobSystem* m_jobs = nullptr;

    // Particle state (sorted by cell after each substep).
    std::vector<vec3> m_position, m_velocity, m_previous;
    std::vector<float> m_age, m_density;
    AABB m_bounds{};

    // Scratch, sized to the particle count.
    std::vector<vec3> m_predicted, m_delta, m_scratchVec, m_push, m_contactNormal, m_contactPoint;
    std::vector<float> m_lambda, m_scratchFloat, m_contactDistance;
    std::vector<i32> m_contactCollider;
    std::vector<u32> m_neighbours;     // kMaxNeighbours per particle
    std::vector<u8> m_neighbourCount;
    std::vector<u32> m_cellStart, m_cellOf, m_order, m_cursor;
    std::vector<float> m_sortedX, m_sortedY, m_sortedZ; // mid-step positions, per axis
    vec3 m_gridOrigin{0.0f};
    ivec3 m_gridDims{1};
    float m_gridCell = 1.0f;

    // Constants derived from the radius (ensureConstants).
    float m_constantsFor = -1.0f;
    float m_restDensity = 1.0f;   // in kernel units (kernel radius 1, particle mass 1)
    float m_gradientScale = 1.0f; // sum of squared constraint gradients in the rest lattice

    Stats m_stats;
    u32 m_contactCount = 0;
};

template <typename Pred> size_t FluidSolver::removeIf(Pred pred) {
    size_t kept = 0;
    const size_t n = m_position.size();
    for (size_t i = 0; i < n; ++i) {
        if (pred(i)) continue;
        if (kept != i) {
            m_position[kept] = m_position[i];
            m_velocity[kept] = m_velocity[i];
            m_previous[kept] = m_previous[i];
            m_age[kept] = m_age[i];
            m_density[kept] = m_density[i];
        }
        ++kept;
    }
    m_position.resize(kept);
    m_velocity.resize(kept);
    m_previous.resize(kept);
    m_age.resize(kept);
    m_density.resize(kept);
    if (kept != n) updateBounds();
    return n - kept;
}

} // namespace sd
