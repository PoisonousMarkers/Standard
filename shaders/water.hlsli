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
    float4 WaterTurn;             // cos yaw, sin yaw, grid cells per side, detail strength
    float4 WaveA[WATER_WAVES];    // direction x, direction z, wavenumber, frequency
    float4 WaveB[WATER_WAVES];    // amplitude, phase
    float4 Ripple;                // origin x, origin z, cell size (0 = none), cells per side
    float4 WaterFlow;             // xy drift of the small ripples (m/s)
    LiquidLook WaterLook;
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

#endif
