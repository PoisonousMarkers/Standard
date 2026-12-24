#pragma once
// Simulates the liquids of one scene (fluid/Fluid.h has the components and an overview).
// Every Scene owns one: Scene::fluids().
//
// How it runs: the Application calls step() once per fixed step, after the scripts and
// the navigation and right before the physics step. step()
//   1. gives every new Fluid its particles (the initial fill) and forgets removed ones,
//   2. turns the scene's solid things into colliders: every RigidBody + CollisionShape
//      that is not a sensor, every enabled non-trigger Collider, and colliders() below,
//   3. runs the emitters and drains, then steps each liquid's solver; what the liquid
//      pushed against dynamic bodies is handed to the physics as impulses,
//   4. moves the water volumes on: ripples spread, floating bodies get buoyancy and drag,
//      particle liquid that fell in is absorbed.
// Nothing is allocated and step() returns at once while the scene has no Fluid,
// FluidEmitter or WaterVolume. Call everything from the main thread.
//
// Not saved: particle positions are runtime state. A scene file stores the components,
// so a loaded scene (or save game) starts its liquids again from their initial fill.
#include "core/Types.h"
#include "fluid/Fluid.h"
#include "fluid/FluidCollision.h"
#include "fluid/FluidSolver.h"
#include "fluid/Water.h"
#include "math/Geometry.h"
#include "render/DebugLine.h"
#include "scene/World.h"
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

namespace sd {

class JobSystem;
class PhysicsWorld;
class Renderer;

// What sampleWater found at a point.
struct WaterSample {
    Entity volume = kNullEntity; // the WaterVolume
    float surfaceHeight = 0.0f;  // world Y of the water surface above / below the point (waves included)
    float depth = 0.0f;          // metres the point is under the surface; negative above it
    vec3 normal{0.0f, 1.0f, 0.0f}; // of the surface there
    vec3 flow{0.0f};             // the volume's current, m/s
    bool submerged() const { return depth > 0.0f; }
    explicit operator bool() const { return volume != kNullEntity; }
};

class FluidSystem {
public:
    FluidSystem(World& world, PhysicsWorld& physics);
    ~FluidSystem();
    FluidSystem(const FluidSystem&) = delete;
    FluidSystem& operator=(const FluidSystem&) = delete;

    // Worker threads for the solvers (the Application passes its JobSystem). Results do
    // not depend on it.
    void setJobSystem(JobSystem* jobs) { m_jobs = jobs; }

    // Advance by dt seconds (see the top of this file). The Application does this for the
    // active scene; call it yourself only for a World you step by hand (tests, tools).
    void step(float dt);
    // Create the particles of new Fluids now instead of at the next step() (drawing does
    // this, so an edited scene shows its initial fill without running).
    void sync();
    // For a scene that is shown but not run (the editor's edit mode): moves only the
    // clock of the waves on, so water volumes look alive. Nothing is simulated.
    void advancePreview(float dt);
    // Put every liquid back to its initial fill and calm all water.
    void reset();
    // Seconds simulated so far: the clock the waves run on.
    float time() const { return m_time; }

    // --- Particle liquids (entities with a Fluid) ---
    size_t particleCount(Entity fluid) const;
    size_t totalParticles() const;
    // Add liquid. Returns how many particles were added (fewer when the Fluid's
    // maxParticles is reached, 0 for an entity without a Fluid).
    size_t spawnBox(Entity fluid, const AABB& box, const vec3& velocity = vec3(0.0f));
    size_t spawnSphere(Entity fluid, const vec3& centre, float radius, const vec3& velocity = vec3(0.0f));
    // Remove all of a liquid's particles (it stays empty: the initial fill is not repeated).
    void clear(Entity fluid);
    // Particles of one liquid (or of all, with kNullEntity) inside a box / sphere: is the
    // cup full, did the acid reach the door.
    size_t countInBox(const AABB& box, Entity fluid = kNullEntity) const;
    size_t countInSphere(const vec3& centre, float radius, Entity fluid = kNullEntity) const;
    // Litres of liquid in the box (count * the volume one particle stands for).
    float litresInBox(const AABB& box, Entity fluid = kNullEntity) const;
    // Push the liquid around `centre`: adds `velocity`, fading out to nothing at `radius`
    // (an explosion, a paddle, wind).
    void addVelocity(const vec3& centre, float radius, const vec3& velocity, Entity fluid = kNullEntity);
    // Same, away from the centre at up to `speed` m/s.
    void addBlast(const vec3& centre, float radius, float speed, Entity fluid = kNullEntity);
    // True when particle liquid is within `radius` of the point.
    bool wet(const vec3& point, float radius = 0.1f) const { return countInSphere(point, radius) > 0; }
    // The solver itself, for anything not covered here; nullptr without a Fluid.
    FluidSolver* solver(Entity fluid);
    const FluidSolver* solver(Entity fluid) const;
    bool asleep(Entity fluid) const;
    // Total particles a FluidDrain has removed / a FluidEmitter has added so far.
    size_t drained(Entity drain) const;
    size_t emitted(Entity emitter) const;

    // Colliders that are not physics bodies (a character capsule, a moving wall made in
    // code): yours to fill, move and clear. Every Fluid collides with them.
    std::vector<FluidCollider>& colliders() { return m_userColliders; }

    // --- Water volumes (entities with a WaterVolume) ---
    // The water at a world point: the volume whose box (in X and Z) contains it and whose
    // surface is nearest above or below. False (a default sample) when there is none or
    // the point is below the volume's bed.
    WaterSample sampleWater(const vec3& point) const;
    // Shorthands: is the point under water / how deep (0 when not).
    bool underwater(const vec3& point) const { return sampleWater(point).submerged(); }
    float waterDepth(const vec3& point) const;
    // Disturb the surface at (x, z) of the point: rings spread from it. `strength` is the
    // depth of the dent in metres (0.05 a footstep, 0.3 a big splash), `radius` its size.
    void splash(const vec3& point, float strength = 0.1f, float radius = 0.4f);
    // White water that stays on the surface at (x, z) for `seconds`, spreads a little and falls apart.
    void froth(const vec3& point, float radius, float seconds);
    // Where the interactive ripples of large volumes are kept (they follow this point).
    // World::render sets it to the camera every frame.
    void setRippleFocus(const vec3& point) { m_rippleFocus = point; }

    // --- Drawing ---
    // Submits every visible Fluid and WaterVolume to the renderer, blending particle
    // positions between the last two steps by alpha. World::render calls it.
    void render(Renderer& renderer, float alpha);

    // --- Debug drawing ---
    // When on, the Application draws the bounds, fill boxes, emitters, drains and water
    // boxes as lines after the scene.
    void setDebugDraw(bool on) { m_debugDraw = on; }
    bool debugDraw() const { return m_debugDraw; }
    // The lines themselves, of every liquid or of one entity (the editor draws those of the selection).
    void debugLines(std::vector<DebugLine>& out, Entity only = kNullEntity) const;
    void drawDebug(Renderer& renderer) const;

    // --- Stats ---
    float lastStepMs() const { return m_lastStepMs; } // wall time of the last step()
    size_t colliderCount() const { return m_colliders.size(); } // gathered in the last step()
    size_t fluidCount() const { return m_fluids.size(); }
    size_t waterVolumeCount() const { return m_waters.size(); }
    size_t floatingBodies() const { return m_floating; } // bodies that got buoyancy in the last step()

    World& world() { return *m_world; }

private:
    struct FluidState {
        FluidSolver solver;
        Fluid settings;          // as of the last sync, to notice edits
        vec3 anchor{0.0f};       // entity position the fill was placed at
        bool stepped = false;    // false: still the untouched initial fill (edits re-place it)
        bool asleep = false;
        int calmSteps = 0;
        size_t lastCount = 0;
        size_t colliderSignature = 0; // of the colliders near it in the last step
        std::vector<FluidCollider> colliders; // this step's, near the liquid
        std::vector<u32> colliderSource;      // index into m_colliders
        std::vector<FluidParticle> drawn;     // interpolated, for the renderer
        float stepMs = 0.0f;
    };
    struct EmitterState {
        float travelled = 0.0f;  // metres of stream since the last layer of particles
        size_t emitted = 0;
        u32 random = 1;
    };
    struct Froth {
        vec2 at{0.0f};
        float radius = 1.0f, born = 0.0f, seconds = 1.0f;
    };
    struct WaterState {
        WaterVolume settings;
        WaterWaves waves;        // world space
        RippleGrid ripples;
        std::vector<Froth> froth; // the oldest first
    };
    struct Floater {             // a body's shape as points, for buoyancy
        std::vector<vec3> points; // local to the body (rotation and position taken out, scale left in)
        float cell = 0.1f;       // metres each point stands for, along every axis
        float volume = 0.0f;     // m3 in total
        size_t key = 0;          // what it was built from
        u64 lastUsed = 0;
    };
    struct ShapeKey {
        const void* geometry;
        int type;
        vec3 scale;
        bool operator==(const ShapeKey& o) const { return geometry == o.geometry && type == o.type && scale == o.scale; }
    };
    struct ShapeKeyHash {
        size_t operator()(const ShapeKey& k) const;
    };
    struct CachedShape {
        std::shared_ptr<const void> keepAlive; // the CollisionGeometry, so its address is not reused
        std::shared_ptr<const FluidShapeData> data;
        u64 lastUsed = 0;
    };

    bool anything() const;
    void syncFluids();
    void syncWaters();
    void seed(Entity e, FluidState& state, const Fluid& fluid);
    void applySettings(FluidState& state, const Fluid& fluid) const;
    void gatherColliders();
    void runEmitters(float dt);
    void runDrains();
    void stepFluid(Entity e, FluidState& state, const Fluid& fluid, float dt);
    void stepWater(Entity e, WaterState& state, const WaterVolume& water, float dt);
    bool waterAt(const WaterState& state, Entity e, const vec3& point, WaterSample& out) const;
    const Floater& floater(Entity e, const FluidCollider& shape);
    Entity defaultFluid() const;
    template <typename Fn> void forEachFluid(Entity only, Fn&& fn);
    template <typename Fn> void forEachFluid(Entity only, Fn&& fn) const;

    World* m_world;
    PhysicsWorld* m_physics;
    JobSystem* m_jobs = nullptr;
    float m_time = 0.0f;
    float m_lastDt = 0.0f;
    u64 m_step = 0;
    std::unordered_map<Entity, std::unique_ptr<FluidState>> m_fluids;
    std::unordered_map<Entity, EmitterState> m_emitters;
    std::unordered_map<Entity, size_t> m_drained;
    std::unordered_map<Entity, std::unique_ptr<WaterState>> m_waters;
    std::unordered_map<Entity, Floater> m_floaters;
    std::unordered_map<ShapeKey, CachedShape, ShapeKeyHash> m_shapes;

    // This step's colliders (bodies, Colliders, then the user's) and whose they are.
    std::vector<FluidCollider> m_colliders;
    struct ColliderOwner {
        Entity entity = kNullEntity;
        float mass = 0.0f;   // kg; 0 = not a dynamic body
        bool body = false;   // has a physics body
    };
    std::vector<ColliderOwner> m_owners;
    std::vector<FluidCollider> m_userColliders;
    std::vector<float> m_shares; // scratch: how far under water each point of a body is

    vec3 m_rippleFocus{0.0f};
    bool m_debugDraw = false;
    float m_lastStepMs = 0.0f;
    size_t m_floating = 0;
};

} // namespace sd
