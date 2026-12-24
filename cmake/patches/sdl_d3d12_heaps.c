/* STANDARD_ENGINE_HEAPS begin: put here by cmake/SdlInterop.cmake.
 *
 * SDL copies the descriptors of a draw into shader-visible heaps, and takes new heaps when one is
 * full. It has two faults there, which a frame with a few hundred materials meets (a sampler heap
 * holds 2048, Direct3D's limit):
 *   - it only asks whether the heap is full, not whether the next table still fits, so it writes
 *     past the end of the heap: memory of the driver, which crashes sooner or later;
 *   - it takes the new heaps between two tables of the same draw and binds only the later ones
 *     again. The earlier ones, and those that had not changed, still point into the old heap.
 * So the room for everything a draw or dispatch can need is made here, before the first table is
 * written, and after a change of heaps every table is bound again. */
static bool StandardD3D12_NewHeapsFor(D3D12CommandBuffer *commandBuffer, Uint32 views, Uint32 samplers)
{
    const D3D12DescriptorHeap *viewHeap = commandBuffer->gpuDescriptorHeaps[D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV];
    const D3D12DescriptorHeap *samplerHeap = commandBuffer->gpuDescriptorHeaps[D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER];
    if (viewHeap->currentDescriptorIndex + views <= viewHeap->maxDescriptors &&
        samplerHeap->currentDescriptorIndex + samplers <= samplerHeap->maxDescriptors) {
        return false;
    }
    D3D12_INTERNAL_SetGPUDescriptorHeaps(commandBuffer);
    return true;
}

static void StandardD3D12_ReserveForDraw(D3D12CommandBuffer *commandBuffer)
{
    const GraphicsPipelineCommonHeader *h = &commandBuffer->currentGraphicsPipeline->header;
    const Uint32 samplers = h->num_vertex_samplers + h->num_fragment_samplers;
    const Uint32 views = samplers +
        h->num_vertex_storage_textures + h->num_vertex_storage_buffers +
        h->num_fragment_storage_textures + h->num_fragment_storage_buffers;
    if (StandardD3D12_NewHeapsFor(commandBuffer, views, samplers)) {
        commandBuffer->needVertexSamplerBind = true;
        commandBuffer->needVertexStorageTextureBind = true;
        commandBuffer->needVertexStorageBufferBind = true;
        commandBuffer->needFragmentSamplerBind = true;
        commandBuffer->needFragmentStorageTextureBind = true;
        commandBuffer->needFragmentStorageBufferBind = true;
    }
}

static Uint32 StandardD3D12_ComputeViews(const ComputePipelineCommonHeader *h)
{
    return h->numSamplers + h->numReadonlyStorageTextures + h->numReadonlyStorageBuffers +
        h->numReadWriteStorageTextures + h->numReadWriteStorageBuffers;
}

/* When the pipeline is bound, SDL writes the read-write tables and marks the others as needed. */
static void StandardD3D12_ReserveForComputePipeline(D3D12CommandBuffer *commandBuffer)
{
    const ComputePipelineCommonHeader *h = &commandBuffer->currentComputePipeline->header;
    (void)StandardD3D12_NewHeapsFor(commandBuffer, StandardD3D12_ComputeViews(h), h->numSamplers);
}

static void StandardD3D12_ReserveForDispatch(D3D12CommandBuffer *commandBuffer)
{
    const D3D12ComputePipeline *pipeline = commandBuffer->currentComputePipeline;
    const ComputePipelineCommonHeader *h = &pipeline->header;
    D3D12_GPU_DESCRIPTOR_HANDLE table;
    if (!StandardD3D12_NewHeapsFor(commandBuffer, StandardD3D12_ComputeViews(h), h->numSamplers)) {
        return;
    }
    commandBuffer->needComputeSamplerBind = true;
    commandBuffer->needComputeReadOnlyStorageTextureBind = true;
    commandBuffer->needComputeReadOnlyStorageBufferBind = true;
    /* These two are otherwise only written with the pipeline. */
    if (h->numReadWriteStorageTextures > 0) {
        D3D12_INTERNAL_WriteGPUDescriptors(
            commandBuffer,
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
            commandBuffer->computeReadWriteStorageTextureDescriptorHandles,
            commandBuffer->computeReadWriteStorageTextureSubresourceCount,
            &table);
        ID3D12GraphicsCommandList_SetComputeRootDescriptorTable(
            commandBuffer->graphicsCommandList,
            pipeline->rootSignature->readWriteStorageTextureRootIndex,
            table);
    }
    if (h->numReadWriteStorageBuffers > 0) {
        D3D12_INTERNAL_WriteGPUDescriptors(
            commandBuffer,
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
            commandBuffer->computeReadWriteStorageBufferDescriptorHandles,
            commandBuffer->computeReadWriteStorageBufferCount,
            &table);
        ID3D12GraphicsCommandList_SetComputeRootDescriptorTable(
            commandBuffer->graphicsCommandList,
            pipeline->rootSignature->readWriteStorageBufferRootIndex,
            table);
    }
}
/* STANDARD_ENGINE_HEAPS end */
