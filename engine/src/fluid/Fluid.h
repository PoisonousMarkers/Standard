#pragma once
// Liquids. Two kinds, which work together:
//
//   Fluid        a simulated particle liquid: it pours, splashes, fills containers, flows
//                around and carries physics bodies. For anything up to a few tens of
//                thousands of particles: a fountain, a flooding room, a vat of acid, lava
//                running down steps.
//
//   WaterVolume  a box of standing water with waves: a pond, a pool, a lake, the sea. No
//                particles; bodies float and are dragged in it, things that touch the
//                surface leave ripples, and a Fluid pouring in joins it.
//
//   // A tank of water and a tap that keeps pouring.
//   Entity pool = world().create(Transform{{0, 0, 0}}, "Pool");
//   Fluid water = Fluid::preset("water");
//   water.fillSize = {2, 1, 2};          // a 2 x 1 x 2 m block of liquid to start with
//   water.fillOffset = {0, 0.5f, 0};
//   world().add<Fluid>(pool, water);
//
//   Entity tap = world().create(Transform{{0, 3, 0}}, "Tap");
//   FluidEmitter emitter;
//   emitter.fluid = pool;                // pours into that liquid
//   world().add<FluidEmitter>(tap, emitter);
//
//   // A lake.
//   Entity lake = world().create(Transform{{40, 2, 0}}, "Lake");   // the surface is at y = 2
//   WaterVolume w;
//   w.size = {60, 60};
//   w.depth = 8;
//   world().add<WaterVolume>(lake, w);
//
// The scene's FluidSystem (Scene::fluids(), fluid/FluidSystem.h) simulates both every
// fixed step, just before the physics, and World::render draws them. A Fluid collides
// with every RigidBody + CollisionShape (static level geometry, kinematic platforms,
// dynamic crates: those are pushed and float) and with plain Colliders. Runtime control
// and queries go through the system: fluids().spawnSphere(pool, ...), fluids().splash(...),
// fluids().sampleWater(position).
//
// Units: metres, seconds, kilograms. Colours are sRGB.
#include "core/Types.h"
#include "math/Math.h"
#include "render/Liquid.h"
#include "scene/World.h"
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct Fluid {
    // --- Simulation ---
    bool simulate = true;        // off: the liquid freezes where it is
    float particleRadius = 0.05f; // metres. Particles rest 2 radii apart: smaller = finer liquid, 8x the particles per litre at half
    int maxParticles = 20000;    // hard cap; filling and emitting stop there
    float viscosity = 0.05f;     // 0 thin (water) .. 1 thick (honey)
    float cohesion = 0.1f;       // 0 none .. 1: surface tension, the liquid holds together in blobs and strands
    float vorticity = 0.0f;      // 0 none .. 1: keeps swirls alive
    float friction = 0.1f;       // against surfaces: 0 slides .. 1 sticks
    float drag = 0.0f;           // share of the speed lost per second, everywhere (thick or airy liquids)
    float density = 1000.0f;     // kg/m3: how hard it pushes bodies, and what floats in it (water 1000)
    float gravityScale = 1.0f;   // multiple of the physics gravity
    int substeps = 2;            // solver passes per fixed step: more = steadier, slower
    int iterations = 3;          // density iterations per substep: more = less squashy
    bool allowSleep = true;      // a liquid at rest stops simulating until something disturbs it

    // --- Where the liquid starts and lives ---
    // A block of liquid placed when the scene starts: full extents in metres, centred on
    // the entity position + fillOffset, aligned to the world axes. Zero = starts empty.
    vec3 fillSize{0.0f};
    vec3 fillOffset{0.0f};
    // An invisible box that keeps the liquid in (same placement rules). Zero = none.
    vec3 boundsSize{0.0f};
    vec3 boundsOffset{0.0f};
    float lifetime = 0.0f;       // seconds a particle lives; 0 = for ever
    float killHeight = -100.0f;  // particles below this world Y are removed

    // --- Collision ---
    u32 collidesWith = kLayerAll; // layers of the bodies and colliders it touches
    bool pushBodies = true;       // dynamic bodies feel the liquid (get pushed, float); off: it only flows around them

    // --- Appearance ---
    bool visible = true;
    LiquidLook look;

    // "water", "oil", "honey", "slime", "lava", "milk", "mud", "blood" (case-insensitive).
    // Unknown names give water, with a warning.
    static Fluid preset(std::string_view name);
    static const std::vector<std::string>& presetNames();

    friend bool operator==(const Fluid&, const Fluid&) = default;
};

// Pours liquid into a Fluid from the entity's position: a round nozzle, like a tap or a
// pipe end. Turn `enabled` on and off to control it.
struct FluidEmitter {
    Entity fluid = kNullEntity; // the Fluid it feeds; null = the first Fluid in the scene
    bool enabled = true;
    float radius = 0.12f;       // metres, of the nozzle
    float speed = 2.5f;         // m/s the liquid leaves with
    vec3 direction{0.0f, -1.0f, 0.0f}; // in the entity's space
    float spread = 0.0f;        // degrees the stream fans out by
    int limit = 0;              // particles it may add in total; 0 = no limit

    friend bool operator==(const FluidEmitter&, const FluidEmitter&) = default;
};

// Removes the liquid that enters a box around the entity (a plughole, an overflow, the
// edge of the level). The box follows the entity's rotation and scale.
struct FluidDrain {
    Entity fluid = kNullEntity; // only this Fluid; null = every liquid
    bool enabled = true;
    vec3 size{1.0f};            // full extents in the entity's space

    friend bool operator==(const FluidDrain&, const FluidDrain&) = default;
};

// A box of water. The entity position is the centre of the resting surface; the box
// reaches size.x by size.y metres along the entity's X and Z (the entity's rotation
// around Y turns it, its scale multiplies the size) and `depth` metres down.
struct WaterVolume {
    vec2 size{20.0f, 20.0f};
    float depth = 4.0f;

    // --- Waves ---
    float waveHeight = 0.12f;  // metres from the resting surface to the highest crests; 0 = flat
    float waveLength = 7.0f;   // metres between the longest waves' crests
    float waveSpeed = 1.0f;    // 1 = as real water moves
    float windAngle = 20.0f;   // degrees around Y the waves travel toward (0 = +X, 90 = +Z)
    float detail = 1.0f;       // 0..1 strength of the small surface ripples
    // Open water: m/s of wind over it. Short waves out of a spectrum, gusts, silt that hides the ground, foam
    // along the shore. 0 = a pool, with the small ripples above instead.
    float wind = 0.0f;
    // Interactive ripples from bodies, splashes and pouring liquid.
    bool ripples = true;
    float rippleCell = 0.12f;  // metres per ripple cell; the ripple area follows the camera on large water

    // --- Physics ---
    bool buoyancy = true;      // dynamic bodies float (or sink) by their mass and size
    float density = 1000.0f;   // kg/m3
    float linearDrag = 1.5f;   // share of a submerged body's speed through the water lost per second
    vec3 flow{0.0f};           // m/s current: carries floating bodies and drifts the surface ripples
    u32 affects = kLayerAll;   // layers of the bodies it acts on
    bool absorbFluid = true;   // particle liquid that falls in becomes part of the volume (with a splash)

    // --- Appearance ---
    bool visible = true;
    LiquidLook look;
    // The ground under open water (not in scene files); without one it is `depth` deep everywhere.
    std::shared_ptr<const WaterBed> bed;

    friend bool operator==(const WaterVolume&, const WaterVolume&) = default;
};

namespace fluid {
// Registers the components above for the editor and scene files (scene/Reflection.h).
// Called by sd::registerBuiltinComponents.
void registerComponents();
} // namespace fluid

} // namespace sd
