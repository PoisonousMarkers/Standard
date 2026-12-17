#pragma once
// Engine-private: hardware ray tracing (DXR 1.1 ray queries) for the Renderer.
//
// The G-buffer prepass is the first hit. From it, rt_trace.comp.hlsl shoots shadow rays to
// every light in reach and bounces paths for indirect light and reflections; the result is
// either denoised here (after SVGF) or handed to DLSS Ray Reconstruction with its guides.
//
// Direct3D 12 only (rhi/D3D12Interop.h): create() returns nullptr everywhere else, and when
// the GPU or the build lacks what the compute shaders need.
#include "core/Types.h"
#include "math/Math.h"
#include <SDL3/SDL_gpu.h>
#include <memory>
#include <span>

namespace sd {

class GpuDevice;
class Mesh;

// One mesh in the ray traced scene.
struct RtInstance {
    static constexpr u32 kNotSkinned = ~0u;
    const Mesh* mesh = nullptr;
    mat4 model{1.0f};
    mat4 normalMatrix{1.0f};
    vec4 color{1.0f};     // linear
    vec4 emissive{0.0f};  // linear, w = 1 unlit
    float metallic = 0.0f;
    float roughness = 1.0f;
    SDL_GPUTexture* albedoMap = nullptr; // optional, like Material's
    SDL_GPUTexture* metalRoughMap = nullptr;
    SDL_GPUTexture* emissiveMap = nullptr;
    float ior = 0.0f;          // > 0: glass (Material::glass)
    float tintDistance = 0.05f;
    bool ground = false; // a terrain's stand-in
    bool castShadows = true;             // others are still seen in reflections and bounce light
    u32 firstJoint = kNotSkinned;        // into RtFrame::joints
};

struct RtFrame {
    std::span<const RtInstance> instances;
    std::span<const mat4> joints;
    const void* constants = nullptr; // FrameFS (shaders/frame.hlsli), at most 2048 bytes
    u32 constantsSize = 0;
    u32 width = 0, height = 0;       // render resolution
    // G-buffer (render resolution, SAMPLER usage).
    SDL_GPUTexture* depth = nullptr;
    SDL_GPUTexture* normals = nullptr;
    SDL_GPUTexture* albedo = nullptr;
    SDL_GPUTexture* emissive = nullptr;
    SDL_GPUTexture* motion = nullptr;
    SDL_GPUTexture* color = nullptr; // sky already in it; the lit scene goes over it (COMPUTE_STORAGE_WRITE)
    float fovY = 1.0f;               // radians
    bool sky = false;
    u32 samples = 1;                 // paths per pixel
    u32 bounces = 2;
    float maxRadiance = 50.0f;       // clamp per path
    u64 frameIndex = 0;
    bool guides = false;             // for Ray Reconstruction: write the guides, skip the denoiser
};

// What DLSS reads besides the colour (render resolution).
struct RtGuides {
    SDL_GPUTexture* motion = nullptr;         // RG16F, uv, this frame -> last frame
    SDL_GPUTexture* diffuseAlbedo = nullptr;
    SDL_GPUTexture* specularAlbedo = nullptr;
    SDL_GPUTexture* normalRoughness = nullptr;
    SDL_GPUTexture* hitDistance = nullptr;    // of the reflection rays
};

class RayTracer {
public:
    // Is there a native Direct3D 12 device to create one on? (Says nothing about its features.)
    static bool possible(GpuDevice& device);
    static std::unique_ptr<RayTracer> create(GpuDevice& device);
    virtual ~RayTracer() = default;

    virtual bool supportsRayTracing() const = 0; // false: only resolveMotion (DLSS without ray tracing)
    // Once per frame that uses anything below, before it.
    virtual void beginFrame(u32 width, u32 height) = 0;
    // Acceleration structures for this frame's meshes.
    virtual void buildScene(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) = 0;
    virtual void trace(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) = 0;
    // Denoiser (unless frame.guides) and composite into frame.color.
    virtual void resolve(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) = 0;
    // Motion vectors for DLSS, the sky included.
    virtual void resolveMotion(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) = 0;
    virtual const RtGuides& guides() const = 0;
};

} // namespace sd
