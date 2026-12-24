// Renderer::drawLine / drawLines: world-space debug lines over the final image.
#include "core/Log.h"
#include "render/Color.h"
#include "render/Renderer.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace sd {

void Renderer::drawLine(const vec3& a, const vec3& b, const vec4& color) {
    const vec4 c(color::toLinear(vec3(color)), color.a);
    m_lineVertices.push_back({a, c});
    m_lineVertices.push_back({b, c});
}

void Renderer::drawLines(std::span<const DebugLine> lines) {
    m_lineVertices.reserve(m_lineVertices.size() + lines.size() * 2);
    for (const DebugLine& l : lines) drawLine(l.a, l.b, l.color);
}

void Renderer::createLinePipeline() {
    SDL_GPUDevice* dev = m_device.handle();
    SDL_GPUShader* vs = m_device.loadShader({"lines", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 0, 0});
    SDL_GPUShader* fs = m_device.loadShader({"lines", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
    if (!vs || !fs) {
        if (vs) SDL_ReleaseGPUShader(dev, vs);
        if (fs) SDL_ReleaseGPUShader(dev, fs);
        m_linePipeline = nullptr;
        return;
    }
    SDL_GPUVertexBufferDescription vb{};
    vb.slot = 0;
    vb.pitch = sizeof(LineVertex);
    vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute attrs[2]{};
    attrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(LineVertex, position)};
    attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(LineVertex, color)};
    SDL_GPUColorTargetDescription target{};
    target.format = m_ldrFormat;
    target.blend_state.enable_blend = true;
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vs;
    info.fragment_shader = fs;
    info.vertex_input_state.vertex_buffer_descriptions = &vb;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attrs;
    info.vertex_input_state.num_vertex_attributes = 2;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    m_linePipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);
    SDL_ReleaseGPUShader(dev, vs);
    SDL_ReleaseGPUShader(dev, fs);
}

void Renderer::releaseLines() {
    SDL_GPUDevice* dev = m_device.handle();
    if (m_lineBuffer) releaseGpuBuffer(dev, m_lineBuffer);
    if (m_lineUpload) SDL_ReleaseGPUTransferBuffer(dev, m_lineUpload);
    m_lineBuffer = nullptr;
    m_lineUpload = nullptr;
    m_lineCapacity = m_lineUploadCapacity = 0;
}

void Renderer::passLines(SDL_GPUCommandBuffer* cmd) {
    if (m_lineVertices.empty() || !m_linePipeline || !m_ldr.texture || !m_sceneDepth.texture) return;
    SDL_GPUDevice* dev = m_device.handle();
    const u32 bytes = static_cast<u32>(m_lineVertices.size() * sizeof(LineVertex));
    ensureBuffer(m_lineBuffer, m_lineCapacity, bytes, SDL_GPU_BUFFERUSAGE_VERTEX);
    if (!m_lineUpload || bytes > m_lineUploadCapacity) {
        if (m_lineUpload) SDL_ReleaseGPUTransferBuffer(dev, m_lineUpload);
        u32 cap = std::max<u32>(m_lineUploadCapacity, 64 * 1024);
        while (cap < bytes) cap *= 2;
        SDL_GPUTransferBufferCreateInfo t{};
        t.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        t.size = cap;
        m_lineUpload = SDL_CreateGPUTransferBuffer(dev, &t);
        m_lineUploadCapacity = cap;
    }
    void* mapped = SDL_MapGPUTransferBuffer(dev, m_lineUpload, true);
    if (!mapped) return;
    std::memcpy(mapped, m_lineVertices.data(), bytes);
    SDL_UnmapGPUTransferBuffer(dev, m_lineUpload);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation src{m_lineUpload, 0};
    SDL_GPUBufferRegion dst{m_lineBuffer, 0, bytes};
    SDL_UploadToGPUBuffer(copy, &src, &dst, true);
    SDL_EndGPUCopyPass(copy);

    SDL_GPUColorTargetInfo ct{};
    ct.texture = m_ldr.texture;
    ct.load_op = SDL_GPU_LOADOP_LOAD;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(pass, m_linePipeline);
    SDL_PushGPUVertexUniformData(cmd, 0, &m_viewProjNoJitter, sizeof(mat4));
    struct {
        vec4 target;
        vec4 planes;
    } fsu;
    fsu.target = vec4(1.0f / static_cast<float>(std::max(1u, m_ldr.width)), 1.0f / static_cast<float>(std::max(1u, m_ldr.height)),
                      m_shaderGamma ? 1.0f : 0.0f, 0.0f);
    fsu.planes = vec4(m_camera.nearPlane, m_camera.farPlane, 0.0f, 0.0f);
    SDL_PushGPUFragmentUniformData(cmd, 0, &fsu, sizeof(fsu));
    SDL_GPUTextureSamplerBinding depth{m_sceneDepth.texture, m_pointClamp};
    SDL_BindGPUFragmentSamplers(pass, 0, &depth, 1);
    SDL_GPUBufferBinding binding{m_lineBuffer, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
    SDL_DrawGPUPrimitives(pass, static_cast<u32>(m_lineVertices.size()), 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    m_stats.drawCalls++;
}

} // namespace sd
