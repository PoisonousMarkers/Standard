// A water volume's constants and its waves, shared by water.vert.hlsl and water.frag.hlsl.
// The includer defines WATER_REGISTER (the cbuffer's register) first. The waves are the
// same sum of sine trains the CPU uses for buoyancy (engine/src/fluid/Water.cpp).
#ifndef SD_WATER_HLSLI
#define SD_WATER_HLSLI
#include "liquid_look.hlsli"

#define WATER_WAVES 6

// Must match WaterConstants in engine/src/render/FluidRenderer.cpp.
cbuffer WaterConstants : WATER_REGISTER {
    float4x4 WaterViewProj;
    float4 WaterCentre;           // xyz centre of the resting surface, w time (s)
    float4 WaterShape;            // half size x, half size z, depth, edge fade (m)
    float4 WaterTurn;             // cos yaw, sin yaw, grid cells along x, detail strength
    float4 WaveA[WATER_WAVES];    // direction x, direction z, wavenumber, frequency
    float4 WaveB[WATER_WAVES];    // amplitude, phase
    float4 Ripple;                // origin x, origin z, cell size (0 = none), cells per side
    float4 WaterFlow;             // xy drift of the small ripples (m/s), z grid cells along z
    LiquidLook WaterLook;
    float4 WaterGrid;             // centre x, centre z, cells before it along x and z
    float4 WaterGridCell;         // metres at the centre (0 = an even grid), even cells to either side, growth
    float4 SeaWind;               // xy unit vector the wind blows to, z spread of the short waves' slopes (0 = no open sea), w metres of
                                  // height that go with it
    float4 SeaBedAt;              // x, z of the bed picture's corner, 1 / its size
    float4 SeaBedHeight;          // lowest ground, range (0 = no picture)
    float4 Froth[8];              // foam left behind: x, z, radius (0 = no more), share
};

// World (x, z) to the volume's own axes.
float2 waterLocal(float2 xz) {
    float2 d = xz - WaterCentre.xz;
    return float2(d.x * WaterTurn.x - d.y * WaterTurn.y, d.x * WaterTurn.y + d.y * WaterTurn.x);
}
float2 waterWorld(float2 local) {
    return WaterCentre.xz + float2(local.x * WaterTurn.x + local.y * WaterTurn.y, -local.x * WaterTurn.y + local.y * WaterTurn.x);
}

// Waves die away towards the volume's edge: 0 on it, 1 inside.
float waterEdge(float2 local) {
    float2 d = WaterShape.xy - abs(local);
    return saturate(min(d.x, d.y) / max(WaterShape.w, 1e-3));
}

// Height above the resting surface at world (x, z) and its slope there. Trains shorter
// than minLength are left out (the vertex grid cannot show them; the pixels still do).
float waterWaves(float2 xz, float minLength, out float2 slope) {
    float h = 0.0;
    slope = 0.0;
    [unroll] for (int i = 0; i < WATER_WAVES; ++i) {
        float4 a = WaveA[i];
        float amplitude = WaveB[i].x;
        if (minLength > 0.0) amplitude *= saturate(6.2831853 / max(a.z, 1e-4) / minLength - 1.0);
        float phase = dot(a.xy, xz) * a.z - a.w * WaterCentre.w + WaveB[i].y;
        h += amplitude * sin(phase);
        slope += a.xy * (amplitude * a.z * cos(phase));
    }
    float edge = waterEdge(waterLocal(xz));
    slope *= edge;
    return h * edge;
}

// The slope alone, for a pixel that covers dx and dy of the surface: trains too short to
// show there are left out, or distant water would flicker. `lost` is their share of the
// slope's variance.
float2 waterSlope(float2 xz, float2 dx, float2 dy, out float lost) {
    float2 slope = 0.0;
    lost = 0.0;
    [unroll] for (int i = 0; i < WATER_WAVES; ++i) {
        float4 a = WaveA[i];
        float steepness = WaveB[i].x * a.z;
        float perPixel = (abs(dot(a.xy, dx)) + abs(dot(a.xy, dy))) * a.z;  // radians
        float keep = saturate(2.0 - perPixel / 1.5708);  // all of it at 4 pixels per wave, none at 2
        slope += a.xy * (steepness * keep * cos(dot(a.xy, xz) * a.z - a.w * WaterCentre.w + WaveB[i].y));
        lost += 0.5 * steepness * steepness * (1.0 - keep * keep);
    }
    float edge = waterEdge(waterLocal(xz));
    lost *= edge * edge;
    return slope * edge;
}

#endif
