#pragma once
// GPU texture with mipmaps. Create through Renderer::loadTexture / createTexture.
#include "core/Types.h"
#include <SDL3/SDL_gpu.h>
#include <optional>
#include <string>
#include <vector>

namespace sd {

class GpuDevice;

// Decoded 8-bit RGBA image.
struct Image {
    u32 width = 0;
    u32 height = 0;
    std::vector<u8> pixels; // width * height * 4

    // Decode PNG / JPG / TGA / BMP bytes (stb_image). nullopt on failure.
    static std::optional<Image> decode(const u8* data, size_t size);
    static Image solid(u8 r, u8 g, u8 b, u8 a = 255);
};

class Texture {
public:
    // srgb: true for color maps (albedo, emissive), false for data (normal, roughness).
    Texture(GpuDevice& device, const Image& image, bool srgb = true, bool mipmaps = true);
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    SDL_GPUTexture* handle() const { return m_texture; }
    u32 width() const { return m_width; }
    u32 height() const { return m_height; }

    // Exchange GPU textures with `other` (hot reload: holders of this Texture see the
    // new image; `other` releases the old one when it dies). Both must come from the
    // same device, and neither may be in use by a frame being recorded.
    void swap(Texture& other) noexcept;

    // Asset path it was loaded from (Renderer::loadTexture), "" for created textures.
    // Scene files save texture references by it.
    const std::string& path() const { return m_path; }
    void setPath(std::string path) { m_path = std::move(path); }

private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUTexture* m_texture = nullptr;
    u32 m_width = 0;
    u32 m_height = 0;
    std::string m_path;
};

using TextureRef = Ref<Texture>;

} // namespace sd
