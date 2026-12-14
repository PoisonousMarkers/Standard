#include "render/Texture.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <utility>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <stb_image.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace sd {

std::optional<Image> Image::decode(const u8* data, size_t size) {
    SD_PROFILE_SCOPE("Image decode");
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &n, 4);
    if (!px) {
        SD_WARN("Image decode failed: {}", stbi_failure_reason());
        return std::nullopt;
    }
    Image img;
    img.width = static_cast<u32>(w);
    img.height = static_cast<u32>(h);
    img.pixels.assign(px, px + static_cast<size_t>(w) * h * 4);
    stbi_image_free(px);
    return img;
}

Image Image::solid(u8 r, u8 g, u8 b, u8 a) {
    Image img;
    img.width = img.height = 1;
    img.pixels = {r, g, b, a};
    return img;
}

Texture::Texture(GpuDevice& device, const Image& image, bool srgb, bool mipmaps)
    : m_device(device.handle()), m_width(image.width), m_height(image.height) {
    SD_PROFILE_SCOPE("Texture upload");
    u32 levels = 1;
    if (mipmaps) {
        u32 m = std::max(m_width, m_height);
        while (m > 1) {
            m >>= 1;
            ++levels;
        }
    }
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = srgb ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (levels > 1 ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0);
    info.width = m_width;
    info.height = m_height;
    info.layer_count_or_depth = 1;
    info.num_levels = levels;
    m_texture = SDL_CreateGPUTexture(m_device, &info);
    if (!m_texture) {
        SD_ERROR("SDL_CreateGPUTexture failed: {}", SDL_GetError());
        return;
    }

    const u32 bytes = m_width * m_height * 4;
    SDL_GPUTransferBufferCreateInfo tinfo{};
    tinfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tinfo.size = bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &tinfo);
    std::memcpy(SDL_MapGPUTransferBuffer(m_device, transfer, false), image.pixels.data(), bytes);
    SDL_UnmapGPUTransferBuffer(m_device, transfer);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = transfer;
    SDL_GPUTextureRegion dst{};
    dst.texture = m_texture;
    dst.w = m_width;
    dst.h = m_height;
    dst.d = 1;
    SDL_UploadToGPUTexture(copy, &src, &dst, false);
    SDL_EndGPUCopyPass(copy);
    if (levels > 1) SDL_GenerateMipmapsForGPUTexture(cmd, m_texture);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(m_device, transfer);
}

void Texture::swap(Texture& other) noexcept {
    std::swap(m_device, other.m_device);
    std::swap(m_texture, other.m_texture);
    std::swap(m_width, other.m_width);
    std::swap(m_height, other.m_height);
}

Texture::~Texture() {
    if (m_texture) SDL_ReleaseGPUTexture(m_device, m_texture);
}

} // namespace sd
