// Per-frame constants shared by the lit passes (mesh lighting, SSAO, fog, TAA, camera FX).
// Must match FrameConstants in engine/src/render/RendererPasses.cpp.
#ifndef SD_FRAME_HLSLI
#define SD_FRAME_HLSLI
#include "common.hlsli"

#define MAX_DARK_ROOMS 6 // Environment::kMaxDarkRooms

// A vertex shader has its uniforms in space1 and says which one this is before it includes the file.
#ifndef SD_FRAME_REGISTER
#define SD_FRAME_REGISTER register(b0, space3)
#endif

cbuffer FrameFS : SD_FRAME_REGISTER {
    float4x4 ViewProj;        // jittered (what was rasterised)
    float4x4 InvViewProj;     // inverse of the jittered matrix
    float4x4 PrevViewProj;    // last frame, unjittered
    float4x4 ViewProjNoJitter;
    float4x4 View;
    float4 CameraPos;         // xyz, w = time in seconds
    float4 RenderSize;        // width, height, 1/width, 1/height (internal resolution)
    float4 Ambient;           // rgb linear * intensity, w = falloff mode (0 physical, 1 smooth)
    float4 FogColor;          // rgb linear, w = extinction per metre
    float4 FogParams;         // x start, y end, z mode (0 off, 1 analytic, 2 volumetric), w light count
    float4 FogParams2;        // x anisotropy g, y height falloff, z base height, w light scattering
    float4 FogNoise;          // xyz wind * time, w noise strength
    float4 Options;           // x ssao, y ssr, z shadows, w ssr steps
    float4 Options2;          // x shadow softness, y frame index, z debug view, w volumetric steps
    float4 Options3;          // x shadow resolution, y fog noise scale, z volumetric shadows, w ssao samples
    float4 Jitter;            // xy current jitter (uv), zw camera near/far
    float4 Temporal;          // x frames in the history (0 after a reset), y TAA on, z motion blur strength, w motion blur on
    float4 DepthOfField;      // x focus distance, y CoC scale (px per 1/m), z max CoC (px), w DoF on
    float4 Probe;             // xyz capture position, w highest mip (0 = no probe)
    float4 ProbeBoxMin;       // xyz room box for parallax correction, w 1 = box on
    float4 ProbeBoxMax;       // xyz, w unused
    float4 ProbeParams;       // x reflection intensity, y bounce light, z the most light a surface throws back (0 = no limit)
    float4 SunDirection;      // xyz towards the sun, w 1 = sun on
    float4 SunColor;          // rgb radiance (colour * intensity * pi), w volumetric strength
    float4 SunParams;         // x shadow cascades (0 = none), y cascade resolution, z angular radius (rad), w softness
    float4 CascadeSplits;     // view distance where each cascade ends
    float4 CascadeTexel;      // world size of one shadow texel, per cascade
    float4 CascadeDepth;      // 1 / depth range of each cascade (bias in metres -> depth)
    float4x4 CascadeMatrices[4];
    float4 SkyParams;         // x 1 = sky on, y intensity, z haze, w 1 = the sun casts shadows (ray tracing)
    float4 GroundColor;       // rgb linear albedo below the horizon
    float4 ContactParams;     // x 1 = contact shadows on, y ray length (m), z steps, w thickness (m)
    float4 CloudParams;       // x cover (0 = no clouds), y density, z 1 = drawn for the reflection probe, w strength of their shadows
    float4 CloudDrift;        // xy metres drifted, z 1 / size of the clumps, w how low the haze at the horizon stays
    float4 CloudColor;        // rgb linear, light under a thin cloud
    float4 WetParams;         // x wetness, y puddles, z rain (rings on water), w puddles per metre
    float4 WetLine;           // x height the sea has left wet, y soft edge (m), z wetness below it, w puddles below it
    float4 RoomParams;        // x rooms without sky
    float4 RoomMin[MAX_DARK_ROOMS]; // xyz, w how dark
    float4 RoomMax[MAX_DARK_ROOMS]; // xyz, w how far down pits in its floor go
    float4 SkyMapParams;      // x side of the sky map in texels (0: no map), y its last mip, zw metres the eye has moved under the clouds since it was drawn
    float4 SkyLight;          // x share of the ambient light that the sky map gives, y 1 = fog has the colour of the sky behind it,
                              // z how high over the horizon the cloud ends (tangent), w how open it is there
    float4 FogSun;            // rgb linear colour of the haze towards the sun, w how narrow (0 = off)
    float4 RoomGrid[MAX_DARK_ROOMS]; // points of its daylight along x, y, z (rooms.hlsli), w 1 = it has some
    float4 Sea;               // x world height of the open sea (far below everything: none)
    float4 StandOrigin;       // xyz corner of the terrain that things stand on, w its height scale (m)
    float4 StandGrid;         // xy 1 / size (m), z 1 / resolution, w 1 = there is one
    float4 StandHigh;         // rgb linear, its sand
    float4 StandLow;          // rgb linear, its silt
    Light Lights[MAX_POINT_LIGHTS];
};

float frameIndex() { return Options2.y; }
float timeSeconds() { return CameraPos.w; }

float linearDepth(float depth) {
    // View-space distance along -Z from a 0..1 perspective depth (RH, zero-to-one).
    float n = Jitter.z, f = Jitter.w;
    return n * f / (f - depth * (f - n));
}

#endif
