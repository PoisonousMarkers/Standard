// Renderer::drawDecals: marks on surfaces. Boxes drawn over the lit opaque scene; the pixel
// shader finds the surface in them through the scene depth and multiplies the picture.
#include "core/Assert.h"
#include "core/Profile.h"
#include "render/Renderer.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"

#include <algorithm>
#include <cstring>

namespace sd {

void Renderer::createDecalPipeline() {
    SDL_GPUDevice* dev = m_device.handle();
    SDL_GPUShader* vs = m_device.loadShader({"decal", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 1, 0});
    SDL_GPUShader* fs = m_device.loadShader({"decal", SDL_GPU_SHADERSTAGE_FRAGMENT, 3, 2, 0, 0});
    if (vs && fs) {
        SDL_GPUColorTargetDescription target{};
        target.format = m_hdrFormat;
        SDL_GPUColorTargetBlendState& b = target.blend_state;
        b.enable_blend = true;
        b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        b.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA; // the picture times the factor, whatever the order
        b.color_blend_op = SDL_GPU_BLENDOP_ADD;
        b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        b.enable_color_write_mask = true; // the alpha belongs to the fog, see particleBlend
        b.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vs;
        info.fragment_shader = fs;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        // The near faces, so that a mark behind something costs nothing.
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.depth_stencil_state.enable_depth_test = true;
        info.depth_stencil_state.enable_depth_write = false;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        info.target_info.depth_stencil_format = m_device.depthFormat();
        info.target_info.has_depth_stencil_target = true;
        m_decalPipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);
    }
    if (vs) SDL_ReleaseGPUShader(dev, vs);
    if (fs) SDL_ReleaseGPUShader(dev, fs);
}

void Renderer::releaseDecals() {
    SDL_GPUDevice* dev = m_device.handle();
    if (m_decalBuffer) releaseGpuBuffer(dev, m_decalBuffer);
    if (m_decalUpload) SDL_ReleaseGPUTransferBuffer(dev, m_decalUpload);
    m_decalBuffer = nullptr;
    m_decalUpload = nullptr;
    m_decalCapacity = m_decalUploadCapacity = 0;
}

void Renderer::drawDecals(std::span<const DecalInstance> decals, const TextureRef& atlas, float relief) {
    SD_ASSERT(m_inFrame, "drawDecals outside beginFrame/endFrame");
    if (decals.empty() || !atlas || !atlas->handle()) return;
    m_decalBatches.push_back({atlas, relief, static_cast<u32>(m_decals.size()), static_cast<u32>(decals.size())});
    m_decals.insert(m_decals.end(), decals.begin(), decals.end());
}

void Renderer::uploadDecals(SDL_GPUCommandBuffer* cmd) {
    m_stats.decals = static_cast<u32>(m_decals.size());
    if (m_decals.empty() || !m_decalPipeline) return;
    SDL_GPUDevice* dev = m_device.handle();
    const u32 bytes = static_cast<u32>(m_decals.size() * sizeof(DecalInstance));
    ensureBuffer(m_decalBuffer, m_decalCapacity, bytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    if (!m_decalUpload || bytes > m_decalUploadCapacity) {
        if (m_decalUpload) SDL_ReleaseGPUTransferBuffer(dev, m_decalUpload);
        u32 cap = std::max<u32>(m_decalUploadCapacity, 16 * 1024);
        while (cap < bytes) cap *= 2;
        SDL_GPUTransferBufferCreateInfo t{};
        t.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        t.size = cap;
        m_decalUpload = SDL_CreateGPUTransferBuffer(dev, &t);
        m_decalUploadCapacity = cap;
    }
    void* mapped = SDL_MapGPUTransferBuffer(dev, m_decalUpload, true);
    if (!mapped) {
        m_decalBatches.clear();
        return;
    }
    std::memcpy(mapped, m_decals.data(), bytes);
    SDL_UnmapGPUTransferBuffer(dev, m_decalUpload);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation src{m_decalUpload, 0};
    SDL_GPUBufferRegion dst{m_decalBuffer, 0, bytes};
    SDL_UploadToGPUBuffer(copy, &src, &dst, true);
    SDL_EndGPUCopyPass(copy);
}

void Renderer::drawDecalBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd) {
    if (m_decalBatches.empty() || !m_decalPipeline || !m_decalBuffer) return;
    // The other debug views show what the marks don't change.
    if (m_settings.debugView != RenderSettings::Debug::None && m_settings.debugView != RenderSettings::Debug::Lighting) return;
    SD_PROFILE_SCOPE("Decals (draw)");
    SDL_BindGPUGraphicsPipeline(pass, m_decalPipeline);
    SDL_BindGPUVertexStorageBuffers(pass, 0, &m_decalBuffer, 1);
    SDL_PushGPUFragmentUniformData(cmd, 0, m_frameData, m_frameDataSize);
    for (const DecalBatch& b : m_decalBatches) {
        struct {
            mat4 viewProj;
            vec4 first; // x: SV_InstanceID starts at 0 for every draw on Direct3D
        } vs{m_viewProj, vec4(static_cast<float>(b.first), 0.0f, 0.0f, 0.0f)};
        SDL_PushGPUVertexUniformData(cmd, 0, &vs, sizeof(vs));
        const vec4 params(b.relief, 0.0f, 0.0f, 0.0f);
        SDL_PushGPUFragmentUniformData(cmd, 1, &params, sizeof(params));
        SDL_GPUTextureSamplerBinding tex[3] = {
            {b.atlas->handle(), m_sampler}, // repeats, and stays sharp along the ground
            {m_sceneDepth.texture, m_pointClamp},
            {m_normals.texture, m_pointClamp},
        };
        SDL_BindGPUFragmentSamplers(pass, 0, tex, 3);
        SDL_DrawGPUPrimitives(pass, 36, b.count, 0, 0);
        m_stats.drawCalls++;
        m_stats.triangles += 12 * b.count;
    }
}

void Renderer::passDecals(SDL_GPUCommandBuffer* cmd) {
    SDL_GPUColorTargetInfo ci{};
    ci.texture = m_hdr.texture;
    ci.load_op = SDL_GPU_LOADOP_LOAD;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_depth.texture;
    d.load_op = SDL_GPU_LOADOP_LOAD;
    d.store_op = SDL_GPU_STOREOP_STORE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &d);
    drawDecalBatches(pass, cmd);
    SDL_EndGPURenderPass(pass);
}

} // namespace sd
