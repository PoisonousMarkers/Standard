#include "render/Texture.h"
#include "render/CookedImage.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"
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

std::optional<Image> Image::forCard(const u8* data, size_t size, bool srgb) {
    if (auto cooked = cooked::find(data, size, srgb)) {
        Image img;
        img.width = cooked->width, img.height = cooked->height;
        img.cooked = std::make_shared<const CookedImage>(std::move(*cooked));
        return img;
    }
    return decode(data, size);
}

size_t Image::bytes() const { return cooked ? cooked->blocks.size() : pixels.size(); }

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
    m_texture = createGpuTexture(m_device, &info);
    if (!m_texture) {
        SD_ERROR("SDL_CreateGPUTexture failed: {}", SDL_GetError());
        return;
    }

    const u32 bytes = m_width * m_height * 4;
    const GpuUploads uploads(device);
    const GpuDevice::Staged staged = device.stage(bytes);
    if (!staged.memory) return;
    std::memcpy(staged.memory, image.pixels.data(), bytes);

    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = staged.buffer;
    src.offset = staged.offset;
    SDL_GPUTextureRegion dst{};
    dst.texture = m_texture;
    dst.w = m_width;
    dst.h = m_height;
    dst.d = 1;
    SDL_UploadToGPUTexture(device.stagedDone(staged), &src, &dst, false);
    if (levels > 1) SDL_GenerateMipmapsForGPUTexture(device.uploadCommands(), m_texture);
}

Texture::Texture(GpuDevice& device, const CookedImage& image)
    : m_device(device.handle()), m_width(image.width), m_height(image.height) {
    SD_PROFILE_SCOPE("Texture upload");
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = image.srgb ? SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = m_width;
    info.height = m_height;
    info.layer_count_or_depth = 1;
    info.num_levels = image.levels;
    m_texture = createGpuTexture(m_device, &info);
    if (!m_texture) {
        SD_ERROR("SDL_CreateGPUTexture failed: {}", SDL_GetError());
        return;
    }

    // Rows of 256 bytes and levels at 512: Direct3D wants it so, and SDL would copy everything once more.
    struct Level {
        u32 offset, pitch, rows, width, height;
        size_t from;
    };
    std::vector<Level> levels;
    u32 total = 0;
    size_t from = 0;
    for (u32 l = 0; l < image.levels; ++l) {
        const u32 w = std::max(m_width >> l, 1u), h = std::max(m_height >> l, 1u);
        const Level level{total, ((w + 3) / 4 * 16 + 255) / 256 * 256, (h + 3) / 4, w, h, from};
        levels.push_back(level);
        from += CookedImage::levelBytes(m_width, m_height, l);
        total += (level.pitch * level.rows + 511) / 512 * 512;
    }
    const GpuUploads uploads(device);
    const GpuDevice::Staged staged = device.stage(total);
    if (!staged.memory) return;
    for (const Level& l : levels)
        for (u32 row = 0; row < l.rows; ++row) {
            const size_t bytes = static_cast<size_t>(l.width + 3) / 4 * 16;
            std::memcpy(staged.memory + l.offset + static_cast<size_t>(row) * l.pitch, image.blocks.data() + l.from + row * bytes, bytes);
        }

    // The last levels are smaller than a block. Direct3D wants the size of the block then, Vulkan that of the level.
    const bool blocks = std::strcmp(device.backendName(), "direct3d12") == 0;
    SDL_GPUCopyPass* copy = device.stagedDone(staged);
    for (u32 l = 0; l < image.levels; ++l) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = staged.buffer;
        src.offset = staged.offset + levels[l].offset;
        src.pixels_per_row = levels[l].pitch / 16 * 4;
        src.rows_per_layer = blocks ? levels[l].rows * 4 : levels[l].height;
        SDL_GPUTextureRegion dst{};
        dst.texture = m_texture;
        dst.mip_level = l;
        dst.w = blocks ? (levels[l].width + 3) / 4 * 4 : levels[l].width;
        dst.h = blocks ? levels[l].rows * 4 : levels[l].height;
        dst.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &dst, false);
    }
}

void Texture::swap(Texture& other) noexcept {
    std::swap(m_device, other.m_device);
    std::swap(m_texture, other.m_texture);
    std::swap(m_width, other.m_width);
    std::swap(m_height, other.m_height);
}

Texture::~Texture() {
    if (m_texture) releaseGpuTexture(m_device, m_texture);
}

} // namespace sd
