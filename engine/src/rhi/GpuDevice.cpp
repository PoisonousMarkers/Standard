#include "rhi/GpuDevice.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "platform/Window.h"
#include <SDL3/SDL.h>
#include <cstring>
#include <stdexcept>

namespace sd {

namespace {
// Which compiled shader formats the build produced (set by CMake).
SDL_GPUShaderFormat builtShaderFormats() {
    SDL_GPUShaderFormat f = SDL_GPU_SHADERFORMAT_SPIRV;
#if SD_HAVE_DXIL
    f |= SDL_GPU_SHADERFORMAT_DXIL;
#endif
    return f;
}
} // namespace

GpuDevice::GpuDevice(Window& window, bool vsync, bool debug, bool allowLinearSwapchain)
    : m_window(window), m_vsync(vsync) {
    // Let the user force a backend: SD_GPU_DRIVER=vulkan|direct3d12|metal
    const char* forced = SDL_getenv("SD_GPU_DRIVER");
    m_device = SDL_CreateGPUDevice(builtShaderFormats(), debug, forced);
    if (!m_device) {
        SD_ERROR("SDL_CreateGPUDevice failed: {}", SDL_GetError());
        throw std::runtime_error("Failed to create GPU device");
    }
    if (!SDL_ClaimWindowForGPUDevice(m_device, window.handle())) {
        SD_ERROR("SDL_ClaimWindowForGPUDevice failed: {}", SDL_GetError());
        throw std::runtime_error("Failed to claim window for GPU device");
    }

    SDL_GPUShaderFormat available = SDL_GetGPUShaderFormats(m_device) & builtShaderFormats();
    m_shaderFormat = (available & SDL_GPU_SHADERFORMAT_DXIL) ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;

    m_linearSwapchain =
        allowLinearSwapchain &&
        SDL_WindowSupportsGPUSwapchainComposition(m_device, window.handle(), SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR);
    setVsync(vsync);

    if (SDL_GPUTextureSupportsFormat(m_device, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_2D,
                                     SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
        m_depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    } else {
        m_depthFormat = SDL_GPU_TEXTUREFORMAT_D24_UNORM;
    }

    SD_INFO("GPU device: backend={}, shaders={}, sRGB swapchain={}", backendName(),
            m_shaderFormat == SDL_GPU_SHADERFORMAT_DXIL ? "DXIL" : "SPIR-V", m_linearSwapchain);
}

GpuDevice::~GpuDevice() {
    if (m_device) {
        SDL_WaitForGPUIdle(m_device);
        SDL_ReleaseWindowFromGPUDevice(m_device, m_window.handle());
        SDL_DestroyGPUDevice(m_device);
    }
}

const char* GpuDevice::backendName() const { return SDL_GetGPUDeviceDriver(m_device); }

SDL_GPUTextureFormat GpuDevice::swapchainFormat() const {
    return SDL_GetGPUSwapchainTextureFormat(m_device, m_window.handle());
}

void GpuDevice::setVsync(bool vsync) {
    m_vsync = vsync;
    SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
    if (!vsync) {
        if (SDL_WindowSupportsGPUPresentMode(m_device, m_window.handle(), SDL_GPU_PRESENTMODE_MAILBOX))
            mode = SDL_GPU_PRESENTMODE_MAILBOX;
        else if (SDL_WindowSupportsGPUPresentMode(m_device, m_window.handle(), SDL_GPU_PRESENTMODE_IMMEDIATE))
            mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
    }
    auto composition = m_linearSwapchain ? SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    if (!SDL_SetGPUSwapchainParameters(m_device, m_window.handle(), composition, mode)) {
        SD_WARN("SDL_SetGPUSwapchainParameters failed: {}", SDL_GetError());
    }
}

SDL_GPUShader* GpuDevice::loadShader(const ShaderDesc& desc) {
    const bool vertex = desc.stage == SDL_GPU_SHADERSTAGE_VERTEX;
    const bool dxil = m_shaderFormat == SDL_GPU_SHADERFORMAT_DXIL;
    std::string file = assets::baseDir() + "shaders/" + desc.name + (vertex ? ".vert" : ".frag") + (dxil ? ".dxil" : ".spv");

    auto code = assets::readFileBytes(file);
    if (!code) {
        SD_ERROR("Shader not found: {}", file);
        return nullptr;
    }

    SDL_GPUShaderCreateInfo info{};
    info.code = code->data();
    info.code_size = code->size();
    info.entrypoint = "main";
    info.format = m_shaderFormat;
    info.stage = desc.stage;
    info.num_samplers = desc.samplers;
    info.num_uniform_buffers = desc.uniformBuffers;
    info.num_storage_buffers = desc.storageBuffers;
    info.num_storage_textures = desc.storageTextures;

    SDL_GPUShader* shader = SDL_CreateGPUShader(m_device, &info);
    if (!shader) SD_ERROR("SDL_CreateGPUShader({}) failed: {}", file, SDL_GetError());
    return shader;
}

SDL_GPUBuffer* GpuDevice::createBuffer(SDL_GPUBufferUsageFlags usage, u32 size) {
    SDL_GPUBufferCreateInfo info{};
    info.usage = usage;
    info.size = size;
    SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(m_device, &info);
    if (!buffer) SD_ERROR("SDL_CreateGPUBuffer failed: {}", SDL_GetError());
    return buffer;
}

void GpuDevice::uploadBuffer(SDL_GPUBuffer* buffer, const void* data, u32 size, u32 offset) {
    if (!buffer || !data || size == 0) return;
    SDL_GPUTransferBufferCreateInfo tinfo{};
    tinfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tinfo.size = size;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &tinfo);
    void* mapped = SDL_MapGPUTransferBuffer(m_device, transfer, false);
    std::memcpy(mapped, data, size);
    SDL_UnmapGPUTransferBuffer(m_device, transfer);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation src{transfer, 0};
    SDL_GPUBufferRegion dst{buffer, offset, size};
    SDL_UploadToGPUBuffer(copy, &src, &dst, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(m_device, transfer);
}

} // namespace sd
