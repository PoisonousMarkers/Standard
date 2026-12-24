#pragma once
// Thin layer over the SDL GPU API: device creation, shader loading and
// buffer helpers. Everything above this (render/) talks to the GPU through
// here or through raw SDL_GPU handles, so a different backend could be
// slotted in later without touching gameplay code.
#include "core/Types.h"
#include <SDL3/SDL_gpu.h>
#include <string>
#include <vector>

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
    // Upload helper for static data (meshes). Not for per-frame data.
    void uploadBuffer(SDL_GPUBuffer* buffer, const void* data, u32 size, u32 offset = 0);

    // Meshes and textures that are made while a GpuUploads lives go to the card together, in one command buffer and
    // out of a few pieces of shared memory; making and submitting those for each of thousands is what takes the time.
    // Without one, each goes by itself. All of this on the main thread.
    struct Staged {
        SDL_GPUTransferBuffer* buffer = nullptr;
        u32 offset = 0; // a multiple of 512
        u8* memory = nullptr; // mapped until stagedDone()
    };
    Staged stage(u32 size);
    SDL_GPUCopyPass* stagedDone(const Staged& staged); // to record the copy in; good until the next call here
    SDL_GPUCommandBuffer* uploadCommands();            // outside any pass (for mips)
    // Submits what has been recorded so far. The Renderer does it before it draws.
    void flushUploads();

private:
    friend class GpuUploads;
    Window& m_window;
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUShaderFormat m_shaderFormat = SDL_GPU_SHADERFORMAT_INVALID;
    SDL_GPUTextureFormat m_depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    bool m_linearSwapchain = false;
    bool m_vsync = true;
    int m_uploads = 0; // GpuUploads alive
    SDL_GPUCommandBuffer* m_uploadCommands = nullptr;
    SDL_GPUCopyPass* m_uploadPass = nullptr;
    std::vector<SDL_GPUTransferBuffer*> m_uploadMemory; // the last one is being filled
    u32 m_uploadUsed = 0, m_uploadSize = 0;             // bytes of that one
    u64 m_uploadTotal = 0;
};

class GpuUploads {
public:
    explicit GpuUploads(GpuDevice& device) : m_device(device) { ++m_device.m_uploads; }
    ~GpuUploads() {
        if (--m_device.m_uploads == 0) m_device.flushUploads();
    }
    GpuUploads(const GpuUploads&) = delete;
    GpuUploads& operator=(const GpuUploads&) = delete;

private:
    GpuDevice& m_device;
};

} // namespace sd
