
/* STANDARD_ENGINE_INTEROP: appended by cmake/SdlInterop.cmake.
 *
 * SDL's GPU API has no ray tracing and no way to reach the native objects behind it.
 * These functions hand the engine's Direct3D 12 code (engine/src/rhi/D3D12Interop.h) the
 * device, the queue, the command list being recorded and the resources it needs. Resources
 * are tracked by the command buffer like any SDL binding, so they live until it finishes.
 * All return NULL unless the device really is the D3D12 backend. */
#ifdef SDL_GPU_D3D12

void *StandardD3D12_GetDevice(SDL_GPUDevice *device)
{
    if (device == NULL || SDL_strcmp(SDL_GetGPUDeviceDriver(device), "direct3d12") != 0) {
        return NULL;
    }
    return ((D3D12Renderer *)device->driverData)->device;
}

void *StandardD3D12_GetQueue(SDL_GPUDevice *device)
{
    if (StandardD3D12_GetDevice(device) == NULL) {
        return NULL;
    }
    return ((D3D12Renderer *)device->driverData)->commandQueue;
}

void *StandardD3D12_GetCommandList(SDL_GPUCommandBuffer *command_buffer)
{
    return ((D3D12CommandBuffer *)command_buffer)->graphicsCommandList;
}

void *StandardD3D12_GetTexture(SDL_GPUCommandBuffer *command_buffer, SDL_GPUTexture *texture)
{
    D3D12Texture *active = ((D3D12TextureContainer *)texture)->activeTexture;
    D3D12_INTERNAL_TrackTexture((D3D12CommandBuffer *)command_buffer, active);
    return active->resource;
}

/* Buffers start in the COMMON state and only reach their resting state on their first use
 * through SDL, so one that was never uploaded to is moved there first. */
void *StandardD3D12_GetBuffer(SDL_GPUCommandBuffer *command_buffer, SDL_GPUBuffer *buffer)
{
    D3D12CommandBuffer *d3d12CommandBuffer = (D3D12CommandBuffer *)command_buffer;
    D3D12Buffer *active = ((D3D12BufferContainer *)buffer)->activeBuffer;
    if (!active->transitioned) {
        D3D12_INTERNAL_BufferTransitionFromDefaultUsage(
            d3d12CommandBuffer,
            D3D12_INTERNAL_DefaultBufferResourceState(active),
            active);
    }
    D3D12_INTERNAL_TrackBuffer(d3d12CommandBuffer, active);
    return active->handle;
}

/* SDL binds its descriptor heaps once per command buffer, when it first needs them; native code
 * that bound its own has to put them back. */
void StandardD3D12_RestoreHeaps(SDL_GPUCommandBuffer *command_buffer)
{
    D3D12CommandBuffer *d3d12CommandBuffer = (D3D12CommandBuffer *)command_buffer;
    ID3D12DescriptorHeap *heaps[2];
    if (d3d12CommandBuffer->gpuDescriptorHeaps[0] == NULL) {
        return; /* not bound yet */
    }
    heaps[0] = d3d12CommandBuffer->gpuDescriptorHeaps[0]->handle;
    heaps[1] = d3d12CommandBuffer->gpuDescriptorHeaps[1]->handle;
    ID3D12GraphicsCommandList_SetDescriptorHeaps(d3d12CommandBuffer->graphicsCommandList, 2, heaps);
}

#endif /* SDL_GPU_D3D12 */
