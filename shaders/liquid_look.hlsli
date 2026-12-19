// How a liquid looks, as the shaders get it. Must match LiquidLookGpu in
// engine/src/render/FluidRenderer.cpp.
#ifndef SD_LIQUID_LOOK_HLSLI
#define SD_LIQUID_LOOK_HLSLI

struct LiquidLook {
    float4 tint;      // rgb linear colour, a tint distance (m)
    float4 params;    // x opacity, y roughness, z refraction, w foam
    float4 emissive;  // rgb linear * intensity
};

#endif
