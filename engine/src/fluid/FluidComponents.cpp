// Presets and editor / scene-file registration of the fluid components.
#include "core/Log.h"
#include "fluid/Fluid.h"
#include "scene/Reflection.h"
#include <algorithm>
#include <cctype>

namespace sd {

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

LiquidLook makeLook(vec3 color, float tintDistance, float opacity, float roughness, float refraction, float foam) {
    LiquidLook l;
    l.color = color;
    l.tintDistance = tintDistance;
    l.opacity = opacity;
    l.roughness = roughness;
    l.refraction = refraction;
    l.foam = foam;
    return l;
}

} // namespace

const std::vector<std::string>& Fluid::presetNames() {
    static const std::vector<std::string> names = {"water", "oil", "honey", "slime", "lava", "milk", "mud", "blood"};
    return names;
}

Fluid Fluid::preset(std::string_view name) {
    const std::string key = lower(name);
    Fluid f;
    // Water is the default-constructed Fluid with a look that reads in small amounts.
    f.look = makeLook({0.10f, 0.50f, 0.72f}, 0.7f, 0.03f, 0.05f, 1.0f, 0.6f);
    if (key == "water") return f;
    if (key == "oil") {
        f.viscosity = 0.35f;
        f.cohesion = 0.25f;
        f.friction = 0.25f;
        f.density = 900.0f;
        f.look = makeLook({0.20f, 0.13f, 0.03f}, 0.15f, 0.35f, 0.12f, 0.6f, 0.0f);
    } else if (key == "honey") {
        f.viscosity = 1.0f;
        f.cohesion = 0.6f;
        f.friction = 0.7f;
        f.drag = 1.5f;
        f.density = 1400.0f;
        f.look = makeLook({0.92f, 0.56f, 0.06f}, 0.25f, 0.25f, 0.1f, 0.8f, 0.0f);
    } else if (key == "slime") {
        f.viscosity = 0.9f;
        f.cohesion = 1.0f;
        f.friction = 0.6f;
        f.drag = 0.8f;
        f.density = 1100.0f;
        f.look = makeLook({0.28f, 0.85f, 0.18f}, 0.2f, 0.45f, 0.18f, 0.5f, 0.0f);
    } else if (key == "lava") {
        f.viscosity = 1.0f;
        f.cohesion = 0.4f;
        f.friction = 0.8f;
        f.drag = 2.0f;
        f.density = 2600.0f;
        f.look = makeLook({0.20f, 0.05f, 0.02f}, 0.1f, 1.0f, 0.95f, 0.0f, 0.0f);
        f.look.emissive = {1.0f, 0.45f, 0.04f};
        f.look.emissiveIntensity = 1.6f;
    } else if (key == "milk") {
        f.viscosity = 0.1f;
        f.look = makeLook({0.95f, 0.94f, 0.90f}, 0.1f, 0.95f, 0.2f, 0.0f, 0.0f);
    } else if (key == "mud") {
        f.viscosity = 0.8f;
        f.cohesion = 0.3f;
        f.friction = 0.8f;
        f.drag = 1.2f;
        f.density = 1700.0f;
        f.look = makeLook({0.30f, 0.20f, 0.11f}, 0.1f, 1.0f, 0.5f, 0.0f, 0.0f);
    } else if (key == "blood") {
        f.viscosity = 0.3f;
        f.cohesion = 0.4f;
        f.friction = 0.3f;
        f.density = 1060.0f;
        f.look = makeLook({0.50f, 0.02f, 0.02f}, 0.08f, 0.8f, 0.12f, 0.2f, 0.0f);
    } else {
        SD_WARN("Fluid: no preset named '{}'; using water", std::string(name));
    }
    return f;
}

namespace fluid {

namespace {

// The LiquidLook fields of a component that has a `look` member.
template <typename T, typename Builder> void lookFields(Builder& builder) {
    builder
        .field("Color", [](T& c) -> vec3& { return c.look.color; },
               {.hint = Hint::Color, .tooltip = "The tint light has after Tint Distance metres of the liquid"})
        .field("Tint Distance", [](T& c) -> float& { return c.look.tintDistance; },
               {.min = 0.01f, .max = 100, .speed = 0.01f, .tooltip = "Metres; shorter = stronger colour in shallow liquid"})
        .field("Opacity", [](T& c) -> float& { return c.look.opacity; },
               {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "0 clear (water) .. 1 nothing shows through (milk, mud, lava)"})
        .field("Roughness", [](T& c) -> float& { return c.look.roughness; }, {.min = 0, .max = 1, .speed = 0.01f})
        .field("Refraction", [](T& c) -> float& { return c.look.refraction; },
               {.min = 0, .max = 2, .speed = 0.01f, .tooltip = "How far the liquid bends what is seen through it"})
        .field("Foam", [](T& c) -> float& { return c.look.foam; },
               {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "White water on fast, splashing liquid and at shores"})
        .field("Emissive", [](T& c) -> vec3& { return c.look.emissive; }, {.hint = Hint::Color, .tooltip = "Glow colour (lava)"})
        .field("Emissive Intensity", [](T& c) -> float& { return c.look.emissiveIntensity; },
               {.min = 0, .max = 100, .speed = 0.05f, .tooltip = "0 = does not glow"});
}

} // namespace

void registerComponents() {
    {
        auto builder = reflect<Fluid>("Fluid");
        builder.category("Fluids")
            .field("Simulate", &Fluid::simulate, {.tooltip = "Off: the liquid freezes where it is"})
            .field("Particle Radius", &Fluid::particleRadius,
                   {.min = 0.01f, .max = 1, .speed = 0.001f, .tooltip = "Metres. Smaller = finer liquid and many more particles. Changing it refills the liquid"})
            .field("Max Particles", &Fluid::maxParticles, {.min = 0, .max = 200000, .tooltip = "Filling and emitting stop at this many"})
            .field("Viscosity", &Fluid::viscosity, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "0 thin (water) .. 1 thick (honey)"})
            .field("Cohesion", &Fluid::cohesion, {.min = 0, .max = 2, .speed = 0.01f, .tooltip = "Surface tension: holds the liquid together in blobs and strands"})
            .field("Vorticity", &Fluid::vorticity, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "Keeps swirls alive"})
            .field("Friction", &Fluid::friction, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "Against surfaces: 0 slides .. 1 sticks"})
            .field("Drag", &Fluid::drag, {.min = 0, .max = 20, .speed = 0.01f, .tooltip = "Share of the speed lost per second, everywhere"})
            .field("Density", &Fluid::density, {.min = 1, .max = 20000, .speed = 1.0f, .tooltip = "kg/m3: how hard it pushes bodies and what floats in it (water 1000)"})
            .field("Gravity Scale", &Fluid::gravityScale, {.min = -4, .max = 4, .speed = 0.01f})
            .field("Substeps", &Fluid::substeps, {.min = 1, .max = 8, .tooltip = "Solver passes per fixed step: more = steadier, slower"})
            .field("Iterations", &Fluid::iterations, {.min = 1, .max = 16, .tooltip = "Density iterations per substep: more = less squashy"})
            .field("Allow Sleep", &Fluid::allowSleep, {.tooltip = "A liquid at rest stops simulating until something disturbs it"})
            .field("Fill Size", &Fluid::fillSize, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Block of liquid placed at the start, metres (world axes). 0 = starts empty"})
            .field("Fill Offset", &Fluid::fillOffset, {.speed = 0.01f, .tooltip = "Centre of the block, from the entity position"})
            .field("Bounds Size", &Fluid::boundsSize, {.min = 0, .max = 10000, .speed = 0.01f, .tooltip = "Invisible box that keeps the liquid in. 0 = none"})
            .field("Bounds Offset", &Fluid::boundsOffset, {.speed = 0.01f})
            .field("Lifetime", &Fluid::lifetime, {.min = 0, .max = 3600, .speed = 0.05f, .tooltip = "Seconds a particle lives; 0 = for ever"})
            .field("Kill Height", &Fluid::killHeight, {.speed = 0.1f, .tooltip = "Particles below this world Y are removed"})
            .field("Collides With", [](Fluid& f) -> int& { return reinterpret_cast<int&>(f.collidesWith); },
                   {.tooltip = "Layer bits of the bodies and colliders the liquid touches"})
            .field("Push Bodies", &Fluid::pushBodies, {.tooltip = "Dynamic bodies are pushed by the liquid and float in it"})
            .field("Visible", &Fluid::visible);
        lookFields<Fluid>(builder);
    }
    reflect<FluidEmitter>("FluidEmitter")
        .category("Fluids")
        .field("Fluid", &FluidEmitter::fluid, {.tooltip = "The Fluid it pours into; none = the first Fluid in the scene"})
        .field("Enabled", &FluidEmitter::enabled)
        .field("Radius", &FluidEmitter::radius, {.min = 0, .max = 10, .speed = 0.005f, .tooltip = "Metres, of the nozzle"})
        .field("Speed", &FluidEmitter::speed, {.min = 0.05f, .max = 40, .speed = 0.02f, .tooltip = "m/s the liquid leaves with"})
        .field("Direction", &FluidEmitter::direction, {.speed = 0.01f, .tooltip = "In the entity's space"})
        .field("Spread", &FluidEmitter::spread, {.min = 0, .max = 80, .speed = 0.2f, .tooltip = "Degrees the stream fans out by"})
        .field("Limit", &FluidEmitter::limit, {.min = 0, .max = 200000, .tooltip = "Particles it may add in total; 0 = no limit"});
    reflect<FluidDrain>("FluidDrain")
        .category("Fluids")
        .field("Fluid", &FluidDrain::fluid, {.tooltip = "Only this Fluid; none = every liquid"})
        .field("Enabled", &FluidDrain::enabled)
        .field("Size", &FluidDrain::size, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Box in the entity's space; liquid inside it is removed"});
    {
        auto builder = reflect<WaterVolume>("WaterVolume");
        builder.category("Fluids")
            .field("Size", &WaterVolume::size, {.min = 0.1f, .max = 100000, .speed = 0.05f, .tooltip = "Metres along the entity's X and Z; the entity sits at the centre of the surface"})
            .field("Depth", &WaterVolume::depth, {.min = 0.05f, .max = 10000, .speed = 0.02f, .tooltip = "Metres of water below the surface"})
            .field("Wave Height", &WaterVolume::waveHeight, {.min = 0, .max = 20, .speed = 0.005f, .tooltip = "Metres from the resting surface to the highest crests; 0 = flat"})
            .field("Wave Length", &WaterVolume::waveLength, {.min = 0.2f, .max = 500, .speed = 0.05f, .tooltip = "Metres between the longest waves' crests"})
            .field("Wave Speed", &WaterVolume::waveSpeed, {.min = 0, .max = 5, .speed = 0.01f, .tooltip = "1 = as real water moves"})
            .field("Wind Angle", &WaterVolume::windAngle, {.min = -360, .max = 360, .speed = 0.5f, .tooltip = "Degrees around Y the waves travel toward"})
            .field("Detail", &WaterVolume::detail, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "Strength of the small surface ripples"})
            .field("Wind", &WaterVolume::wind, {.min = 0, .max = 25, .speed = 0.05f, .tooltip = "Open water: m/s of wind over it; 0 = a pool"})
            .field("Ripples", &WaterVolume::ripples, {.tooltip = "Rings from bodies, splashes and pouring liquid"})
            .field("Ripple Cell", &WaterVolume::rippleCell, {.min = 0.02f, .max = 5, .speed = 0.005f, .tooltip = "Metres per ripple cell; the ripple area follows the camera on large water"})
            .field("Buoyancy", &WaterVolume::buoyancy, {.tooltip = "Dynamic bodies float or sink by their mass and size"})
            .field("Density", &WaterVolume::density, {.min = 1, .max = 20000, .speed = 1.0f, .tooltip = "kg/m3"})
            .field("Linear Drag", &WaterVolume::linearDrag, {.min = 0, .max = 30, .speed = 0.02f, .tooltip = "Share of a submerged body's speed lost per second"})
            .field("Flow", &WaterVolume::flow, {.speed = 0.01f, .tooltip = "m/s current: carries floating bodies"})
            .field("Affects", [](WaterVolume& w) -> int& { return reinterpret_cast<int&>(w.affects); }, {.tooltip = "Layer bits of the bodies it acts on"})
            .field("Absorb Fluid", &WaterVolume::absorbFluid, {.tooltip = "Particle liquid that falls in becomes part of the volume"})
            .field("Visible", &WaterVolume::visible);
        lookFields<WaterVolume>(builder);
    }
}

} // namespace fluid

} // namespace sd
