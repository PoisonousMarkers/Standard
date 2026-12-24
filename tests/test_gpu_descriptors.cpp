// A command buffer with far more textures than one Direct3D 12 sampler heap holds (2048). SDL 3.4.22 writes
// past the end of the heap there, which crashed WRACKLINE in the graphics driver; cmake/SdlInterop.cmake
// repairs it. Runs on whatever SDL picks here (Direct3D 12 on Windows), and says so if there is no GPU device.
#include <doctest/doctest.h>

#include <SDL3/SDL.h>
#include <array>
#include <cstring>
#include <string>
#include <vector>

#include "assets/Assets.h"

using namespace sd;

namespace {
constexpr Uint32 kTextures = 256, kSide = 64, kDraws = kSide * kSide, kSlots = 13;

SDL_GPUShader* loadShader(SDL_GPUDevice* dev, SDL_GPUShaderStage stage) {
    const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
    const bool dxil = (SDL_GetGPUShaderFormats(dev) & SDL_GPU_SHADERFORMAT_DXIL) != 0;
    const auto code = assets::readFileBytes(assets::baseDir() + "shaders/test_descriptors" + (vertex ? ".vert" : ".frag") +
                                            (dxil ? ".dxil" : ".spv"));
    if (!code) return nullptr;
    SDL_GPUShaderCreateInfo info{};
    info.code = reinterpret_cast<const Uint8*>(code->data());
    info.code_size = code->size();
    info.entrypoint = "main";
    info.format = dxil ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_samplers = vertex ? 0 : kSlots;
    info.num_storage_buffers = vertex ? 1 : 0;
    info.num_uniform_buffers = vertex ? 1 : 0;
    return SDL_CreateGPUShader(dev, &info);
}
} // namespace

TEST_CASE("gpu: thousands of draws with their own textures in one command buffer") {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        MESSAGE("not run: no video here (" << std::string(SDL_GetError()) << ")");
        return;
    }
    SDL_GPUDevice* dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    if (!dev) {
        MESSAGE("not run: no GPU device here (" << std::string(SDL_GetError()) << ")");
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return;
    }
    MESSAGE("driver: " << std::string(SDL_GetGPUDeviceDriver(dev)));

    SDL_GPUShader* vs = loadShader(dev, SDL_GPU_SHADERSTAGE_VERTEX);
    SDL_GPUShader* fs = loadShader(dev, SDL_GPU_SHADERSTAGE_FRAGMENT);
    REQUIRE(vs);
    REQUIRE(fs);
    SDL_GPUColorTargetDescription target{};
    target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    pi.target_info.color_target_descriptions = &target;
    pi.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    REQUIRE(pipeline);

    // Texture i is one texel of value i; number i of the buffer is i / 255.
    SDL_GPUTextureCreateInfo ti{};
    ti.format = target.format;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = ti.height = ti.layer_count_or_depth = ti.num_levels = 1;
    std::array<SDL_GPUTexture*, kTextures> textures{};
    for (SDL_GPUTexture*& t : textures) REQUIRE((t = SDL_CreateGPUTexture(dev, &ti)));
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ti.width = ti.height = kSide;
    SDL_GPUTexture* picture = SDL_CreateGPUTexture(dev, &ti);
    REQUIRE(picture);
    const SDL_GPUSamplerCreateInfo si{};
    SDL_GPUSampler* sampler = SDL_CreateGPUSampler(dev, &si);
    REQUIRE(sampler);
    SDL_GPUBufferCreateInfo bi{};
    bi.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    bi.size = kTextures * 16;
    SDL_GPUBuffer* numbers = SDL_CreateGPUBuffer(dev, &bi);
    REQUIRE(numbers);

    constexpr Uint32 kTexelStep = 256; // room for any alignment
    SDL_GPUTransferBufferCreateInfo tb{};
    tb.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tb.size = kTextures * (kTexelStep + 16);
    SDL_GPUTransferBuffer* up = SDL_CreateGPUTransferBuffer(dev, &tb);
    tb.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    tb.size = kDraws * 4;
    SDL_GPUTransferBuffer* down = SDL_CreateGPUTransferBuffer(dev, &tb);
    REQUIRE(up);
    REQUIRE(down);
    auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(dev, up, false));
    REQUIRE(mapped);
    for (Uint32 i = 0; i < kTextures; ++i) {
        std::memset(mapped + i * kTexelStep, static_cast<int>(i), 4);
        const float number[4] = {static_cast<float>(i) / 255.0f, 0.0f, 0.0f, 0.0f};
        std::memcpy(mapped + kTextures * kTexelStep + i * 16, number, 16);
    }
    SDL_UnmapGPUTransferBuffer(dev, up);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    for (Uint32 i = 0; i < kTextures; ++i) {
        const SDL_GPUTextureTransferInfo from{up, i * kTexelStep, 0, 0};
        const SDL_GPUTextureRegion to{textures[i], 0, 0, 0, 0, 0, 1, 1, 1};
        SDL_UploadToGPUTexture(copy, &from, &to, false);
    }
    const SDL_GPUTransferBufferLocation from{up, kTextures * kTexelStep};
    const SDL_GPUBufferRegion to{numbers, 0, kTextures * 16};
    SDL_UploadToGPUBuffer(copy, &from, &to, false);
    SDL_EndGPUCopyPass(copy);
    REQUIRE(SDL_SubmitGPUCommandBuffer(cmd));

    // The buffer is bound once, before the first draw: it has to outlive every change of heaps.
    for (Uint32 frame = 0; frame < 3; ++frame) {
        cmd = SDL_AcquireGPUCommandBuffer(dev);
        SDL_GPUColorTargetInfo ci{};
        ci.texture = picture;
        ci.load_op = SDL_GPU_LOADOP_CLEAR;
        ci.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &numbers, 1);
        for (Uint32 i = 0; i < kDraws; ++i) {
            std::array<SDL_GPUTextureSamplerBinding, kSlots> slots;
            for (Uint32 k = 0; k < kSlots; ++k) slots[k] = {textures[(i + frame + 7 * k) % kTextures], sampler};
            SDL_BindGPUFragmentSamplers(pass, 0, slots.data(), kSlots);
            const Uint32 cell[4] = {i, 0, 0, 0};
            SDL_PushGPUVertexUniformData(cmd, 0, cell, sizeof(cell));
            SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
        }
        SDL_EndGPURenderPass(pass);
        copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureRegion whole{picture, 0, 0, 0, 0, 0, kSide, kSide, 1};
        const SDL_GPUTextureTransferInfo out{down, 0, 0, 0};
        SDL_DownloadFromGPUTexture(copy, &whole, &out);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        REQUIRE(fence);
        SDL_WaitForGPUFences(dev, true, &fence, 1);
        SDL_ReleaseGPUFence(dev, fence);

        const auto* px = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(dev, down, false));
        REQUIRE(px);
        Uint32 wrong = 0;
        for (Uint32 i = 0; i < kDraws; ++i) {
            const Uint8* p = px + i * 4;
            if (p[0] != (i + frame) % 256 || p[1] != (i + frame + 7 * (kSlots - 1)) % 256 || p[2] != i % 256 || p[3] != 255) ++wrong;
        }
        SDL_UnmapGPUTransferBuffer(dev, down);
        CHECK(wrong == 0);
    }

    SDL_ReleaseGPUTransferBuffer(dev, up);
    SDL_ReleaseGPUTransferBuffer(dev, down);
    SDL_ReleaseGPUBuffer(dev, numbers);
    SDL_ReleaseGPUSampler(dev, sampler);
    for (SDL_GPUTexture* t : textures) SDL_ReleaseGPUTexture(dev, t);
    SDL_ReleaseGPUTexture(dev, picture);
    SDL_ReleaseGPUGraphicsPipeline(dev, pipeline);
    SDL_ReleaseGPUShader(dev, vs);
    SDL_ReleaseGPUShader(dev, fs);
    SDL_DestroyGPUDevice(dev);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
