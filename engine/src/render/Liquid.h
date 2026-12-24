#pragma once
// Liquids on screen. Two kinds, both drawn in the HDR pass after the opaque geometry and
// before the transparent meshes and particles:
//
//   Water volumes (WaterVolume, fluid/Fluid.h): a wave-displaced surface that refracts
//   and tints what is under it by depth, reflects the sky, the reflection probes and
//   (screen-space) the scene, takes the sun with its shadows, and foams at shores.
//
//   Particle liquids (Fluid): the simulated particles are drawn as spheres into a depth
//   and a thickness buffer, the depth is smoothed until the spheres melt into one
//   surface, and that surface is shaded like the water above (screen-space fluid
//   rendering).
//
// The fluid module submits both through Renderer::drawWater / drawFluid each frame
// (World::render does it for a Scene); nothing here costs anything in a frame without
// liquids. The structs below are what it hands over.
#include "core/Types.h"
#include "math/Geometry.h"
#include "math/Math.h"
#include <array>
#include <memory>
#include <span>
#include <vector>

namespace sd {

// How a liquid looks. Shared by Fluid and WaterVolume, editable in the inspector.
struct LiquidLook {
    vec3 color{0.10f, 0.46f, 0.62f}; // sRGB: the tint light has after `tintDistance` metres of the liquid
    float tintDistance = 1.5f;       // metres; shorter = stronger colour in shallow liquid
    float opacity = 0.05f;           // 0 clear (water) .. 1 nothing shows through (milk, mud, lava)
    float roughness = 0.06f;         // 0 mirror-smooth .. 1 dull
    float refraction = 1.0f;         // 0 none .. 1: how far the liquid bends what is seen through it
    float foam = 0.5f;               // 0 none .. 1: white water on fast, splashing liquid and at shores
    vec3 emissive{1.0f, 0.35f, 0.05f}; // sRGB glow colour (lava), scaled by emissiveIntensity
    float emissiveIntensity = 0.0f;  // 0 = does not glow

    friend bool operator==(const LiquidLook&, const LiquidLook&) = default;
};

// One sine wave train of a water surface: height = amplitude * sin(dot(direction, xz) *
// wavenumber - frequency * time + phase).
struct WaterWave {
    vec2 direction{1.0f, 0.0f}; // unit vector in the XZ plane
    float wavenumber = 1.0f;    // radians per metre (2 pi / wavelength)
    float frequency = 1.0f;     // radians per second
    float amplitude = 0.0f;     // metres
    float phase = 0.0f;         // radians
};
inline constexpr int kWaterWaveCount = 6;

// The ground under open water, as heights on an even grid: waves grow small and break where it comes up,
// and foam lies along the edge. Rows run along +Z. Make it once and share it.
struct WaterBed {
    vec2 origin{0.0f}; // world x, z of the first height
    float cell = 1.0f; // metres between two heights
    int width = 0, height = 0;
    std::vector<float> heights; // world Y
};

// A water volume for one frame.
struct WaterDraw {
    vec3 centre{0.0f};     // centre of the resting surface, world space
    float yaw = 0.0f;      // radians around Y
    vec2 size{10.0f};      // metres along the volume's X and Z
    float depth = 3.0f;    // metres of water below the surface (the bed, for the look only)
    float edgeFade = 1.0f; // metres from the border over which the waves fade to the flat rest level
    LiquidLook look;
    std::array<WaterWave, kWaterWaveCount> waves{}; // in world space (already rotated)
    float time = 0.0f;     // seconds, the waves' clock
    float detail = 1.0f;   // 0..1 strength of the small ripples (a scrolling normal map)
    vec2 flow{0.0f};       // m/s the small ripples drift with
    // Interactive ripples: `rippleResolution`^2 heights in metres, row by row along +Z,
    // `rippleCell` metres apart, the first one at world (rippleOrigin.x, rippleOrigin.y).
    // Empty = calm. `rippleRevision` changes whenever the heights do; `id` tells the
    // volumes apart from frame to frame (the renderer keeps one texture per id).
    std::span<const float> ripples;
    int rippleResolution = 0;
    vec2 rippleOrigin{0.0f};
    float rippleCell = 0.1f;
    u32 rippleRevision = 0;
    u64 id = 0;
    // Open water under a wind (WaterVolume::wind); 0 = what is above alone.
    float wind = 0.0f;
    float windAngle = 0.0f; // degrees round Y
    std::shared_ptr<const WaterBed> bed;
    // Foam that something left on open water: x, z, radius (m), share 0..1. The ones in use come first.
    static constexpr int kMaxFroth = 8;
    std::array<vec4, kMaxFroth> froth{};
};

// One particle of a liquid, as drawn.
struct FluidParticle {
    vec3 position{0.0f}; // world space
    u16 foam = 0;        // 0 none .. 65535 white water
    u16 size = 65535;    // share of the full drawn size: lone drops of spray are drawn smaller

    FluidParticle() = default;
    // foam and size 0..1.
    FluidParticle(const vec3& p, float foam01, float size01 = 1.0f)
        : position(p), foam(static_cast<u16>(glm::clamp(foam01, 0.0f, 1.0f) * 65535.0f + 0.5f)),
          size(static_cast<u16>(glm::clamp(size01, 0.0f, 1.0f) * 65535.0f + 0.5f)) {}
};
static_assert(sizeof(FluidParticle) == 16, "FluidParticle is read as a float4 by fluid_particle.vert.hlsl");

// A particle liquid for one frame. The particles are copied when it is submitted.
struct FluidDraw {
    std::span<const FluidParticle> particles;
    float radius = 0.05f; // the simulation's particle radius in metres (drawn larger so neighbours overlap)
    AABB bounds{};        // of the particle centres
    LiquidLook look;
};

// What a frame's liquids cost (Renderer::fluidStats).
struct FluidRenderStats {
    u32 waterVolumes = 0;   // drawn (on screen)
    u32 fluids = 0;         // particle liquids drawn
    u32 particles = 0;      // particles drawn
};

} // namespace sd
