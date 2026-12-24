#pragma once
// What the engine holds on the graphics card, in bytes. Textures and buffers that are made and released through these
// functions are counted; the driver rounds up and SDL keeps some transfer buffers, so the card holds somewhat more.
#include "core/Types.h"
#include <SDL3/SDL_gpu.h>

namespace sd {

struct GpuMemory {
    u64 textures = 0; // pictures
    u64 targets = 0;  // what frames are drawn in, shadow maps, probes
    u64 buffers = 0;
    u64 total() const { return textures + targets + buffers; }

    static GpuMemory now();
};

SDL_GPUTexture* createGpuTexture(SDL_GPUDevice* device, const SDL_GPUTextureCreateInfo* info, bool target = false);
void releaseGpuTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture);
SDL_GPUBuffer* createGpuBuffer(SDL_GPUDevice* device, const SDL_GPUBufferCreateInfo* info);
void releaseGpuBuffer(SDL_GPUDevice* device, SDL_GPUBuffer* buffer);

} // namespace sd
