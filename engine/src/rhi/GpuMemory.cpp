#include "rhi/GpuMemory.h"
#include <algorithm>
#include <mutex>
#include <unordered_map>

namespace sd {

namespace {
struct Held {
    u64 bytes;
    u64 GpuMemory::*kind;
};
struct Book {
    std::mutex mutex;
    std::unordered_map<const void*, Held> held;
    GpuMemory sum;

    void add(const void* what, u64 bytes, u64 GpuMemory::*kind) {
        std::lock_guard lock(mutex);
        held[what] = {bytes, kind};
        sum.*kind += bytes;
    }
    void drop(const void* what) {
        std::lock_guard lock(mutex);
        const auto it = held.find(what);
        if (it == held.end()) return;
        sum.*(it->second.kind) -= it->second.bytes;
        held.erase(it);
    }
};
Book& book() {
    static Book all;
    return all;
}
} // namespace

GpuMemory GpuMemory::now() {
    std::lock_guard lock(book().mutex);
    return book().sum;
}

SDL_GPUTexture* createGpuTexture(SDL_GPUDevice* device, const SDL_GPUTextureCreateInfo* info, bool target) {
    SDL_GPUTexture* t = SDL_CreateGPUTexture(device, info);
    if (!t) return nullptr;
    u64 bytes = 0;
    const bool deep = info->type == SDL_GPU_TEXTURETYPE_3D;
    for (u32 level = 0; level < std::max(info->num_levels, 1u); ++level)
        bytes += SDL_CalculateGPUTextureFormatSize(info->format, std::max(info->width >> level, 1u), std::max(info->height >> level, 1u), deep ? std::max(info->layer_count_or_depth >> level, 1u) : info->layer_count_or_depth);
    book().add(t, bytes, target ? &GpuMemory::targets : &GpuMemory::textures);
    return t;
}

void releaseGpuTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture) {
    if (!texture) return;
    book().drop(texture);
    SDL_ReleaseGPUTexture(device, texture);
}

SDL_GPUBuffer* createGpuBuffer(SDL_GPUDevice* device, const SDL_GPUBufferCreateInfo* info) {
    SDL_GPUBuffer* b = SDL_CreateGPUBuffer(device, info);
    if (b) book().add(b, info->size, &GpuMemory::buffers);
    return b;
}

void releaseGpuBuffer(SDL_GPUDevice* device, SDL_GPUBuffer* buffer) {
    if (!buffer) return;
    book().drop(buffer);
    SDL_ReleaseGPUBuffer(device, buffer);
}

} // namespace sd
