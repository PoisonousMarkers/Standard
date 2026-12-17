#pragma once
// The Direct3D 12 objects behind SDL's GPU API, for what SDL has no API for: ray tracing
// (render/RayTracing.h) and DLSS (render/Dlss.h). The functions are appended to SDL's source at
// configure time (cmake/SdlInterop.cmake); SD_D3D12_INTEROP is 1 when they are there.
//
// Rules for native code recording into an SDL command buffer:
//   - between SDL passes only;
//   - textures with SAMPLER usage rest in ALL_SHADER_RESOURCE and buffers with
//     COMPUTE_STORAGE_READ usage in NON_PIXEL_SHADER_RESOURCE: leave them as they were;
//   - call StandardD3D12_RestoreHeaps after binding other descriptor heaps.
#include <SDL3/SDL_gpu.h>

#if SD_D3D12_INTEROP
extern "C" {
void* StandardD3D12_GetDevice(SDL_GPUDevice* device);                 // ID3D12Device, null on other backends
void* StandardD3D12_GetQueue(SDL_GPUDevice* device);                  // ID3D12CommandQueue
void* StandardD3D12_GetCommandList(SDL_GPUCommandBuffer* cmd);        // ID3D12GraphicsCommandList
void* StandardD3D12_GetTexture(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* texture); // ID3D12Resource, kept alive by cmd
void* StandardD3D12_GetBuffer(SDL_GPUCommandBuffer* cmd, SDL_GPUBuffer* buffer);    // ID3D12Resource, kept alive by cmd
void StandardD3D12_RestoreHeaps(SDL_GPUCommandBuffer* cmd);
}
#endif
