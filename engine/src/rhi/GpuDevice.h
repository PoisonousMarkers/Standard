#pragma once
// Thin layer over the SDL GPU API: device creation, shader loading and
// buffer helpers. Everything above this (render/) talks to the GPU through
// here or through raw SDL_GPU handles, so a different backend could be
// slotted in later without touching gameplay code.
#include "core/Types.h"
#include <SDL3/SDL_gpu.h>
#include <string>

namespace sd {

class Window;

struct ShaderDesc {
    std::string name;            // e.g. "mesh" -> shaders/mesh.vert.{dxil,spv}
    SDL_GPUShaderStage stage = SDL_GPU_SHADERSTAGE_VERTEX;
    u32 samplers = 0;
    u32 uniformBuffers = 0;
    u32 storageBuffers = 0;
    u32 storageTextures = 0;
};

class GpuDevice {
public:
    // allowLinearSwapchain=false keeps a plain (non-sRGB) swapchain, which tools
    // that draw their own UI straight to it (Dear ImGui) expect.
    GpuDevice(Window& window, bool vsync, bool debug, bool allowLinearSwapchain = true);
    ~GpuDevice();
    GpuDevice(const GpuDevice&) = delete;
    GpuDevice& operator=(const GpuDevice&) = delete;

    SDL_GPUDevice* handle() const { return m_device; }
    Window& window() const { return m_window; }
    const char* backendName() const;

    SDL_GPUTextureFormat swapchainFormat() const;
    SDL_GPUTextureFormat depthFormat() const { return m_depthFormat; }
    bool linearSwapchain() const { return m_linearSwapchain; } // true when the swapchain is sRGB
    void setVsync(bool vsync);

    // Load a compiled shader from <exe dir>/shaders/. Returns nullptr on failure.
    SDL_GPUShader* loadShader(const ShaderDesc& desc);

    SDL_GPUBuffer* createBuffer(SDL_GPUBufferUsageFlags usage, u32 size);
    // Blocking upload helper for static data (meshes). Not for per-frame data.
    void uploadBuffer(SDL_GPUBuffer* buffer, const void* data, u32 size, u32 offset = 0);

private:
    Window& m_window;
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUShaderFormat m_shaderFormat = SDL_GPU_SHADERFORMAT_INVALID;
    SDL_GPUTextureFormat m_depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    bool m_linearSwapchain = false;
    bool m_vsync = true;
};

} // namespace sd
