// Offscreen game-UI rendering for tools (Renderer::renderUi / renderUiImage): the editor's
// UI canvas and UI document thumbnails draw with the real UI pipeline.
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Color.h"
#include "render/Renderer.h"
#include "rhi/GpuDevice.h"
#include "ui/Font.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sd {

void UiRenderTarget::release() {
    if (!m_device) return;
    if (m_texture) SDL_ReleaseGPUTexture(m_device, m_texture);
    if (m_vertices) SDL_ReleaseGPUBuffer(m_device, m_vertices);
    m_texture = nullptr;
    m_vertices = nullptr;
    m_capacity = 0;
    m_size = ivec2(0);
}

namespace {

// Records the UI draw list into `pass` (the overlay pass's UI part, with its own buffer).
void drawUiCommands(SDL_GPURenderPass* pass, const UiDrawList& list, ivec2 size, SDL_GPUTexture* white,
                    SDL_GPUSampler* sampler) {
    const SDL_Rect full{0, 0, size.x, size.y};
    for (const UiDrawCmd& dc : list.commands()) {
        if (dc.vertexCount == 0) continue;
        SDL_Rect scissor = full;
        if (dc.clip.z >= 0.0f) {
            const int x0 = std::clamp(static_cast<int>(std::floor(dc.clip.x)), 0, full.w);
            const int y0 = std::clamp(static_cast<int>(std::floor(dc.clip.y)), 0, full.h);
            const int x1 = std::clamp(static_cast<int>(std::ceil(dc.clip.x + dc.clip.z)), 0, full.w);
            const int y1 = std::clamp(static_cast<int>(std::ceil(dc.clip.y + dc.clip.w)), 0, full.h);
            if (x1 <= x0 || y1 <= y0) continue;
            scissor = {x0, y0, x1 - x0, y1 - y0};
        }
        SDL_SetGPUScissor(pass, &scissor);
        const Texture* tex = dc.font ? dc.font->gpuTexture.get() : dc.texture;
        if (dc.font && !tex) continue;
        SDL_GPUTextureSamplerBinding tb{tex ? tex->handle() : white, sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
        SDL_DrawGPUPrimitives(pass, dc.vertexCount, 1, dc.firstVertex, 0);
    }
}

} // namespace

bool Renderer::renderUi(const UiDrawList& list, UiRenderTarget& target, ivec2 size, vec4 clearColor) {
    SD_PROFILE_SCOPE("Renderer::renderUi");
    if (!m_uiPipeline || size.x <= 0 || size.y <= 0) return false;
    SDL_GPUDevice* dev = m_device.handle();
    size = glm::min(size, ivec2(8192));
    if (target.m_device && target.m_device != dev) target.release();
    target.m_device = dev;
    if (!target.m_texture || target.m_size != size) {
        if (target.m_texture) SDL_ReleaseGPUTexture(dev, target.m_texture);
        SDL_GPUTextureCreateInfo ti{};
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = m_ldrFormat;
        ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = static_cast<u32>(size.x);
        ti.height = static_cast<u32>(size.y);
        ti.layer_count_or_depth = 1;
        ti.num_levels = 1;
        target.m_texture = SDL_CreateGPUTexture(dev, &ti);
        target.m_size = target.m_texture ? size : ivec2(0);
        if (!target.m_texture) {
            SD_ERROR("renderUi: could not create the target: {}", SDL_GetError());
            return false;
        }
    }
    uploadUiFonts(list);
    const u32 bytes = static_cast<u32>(list.vertices().size() * sizeof(UiVertex));
    SDL_GPUTransferBuffer* upload = nullptr;
    if (bytes) {
        if (bytes > target.m_capacity || !target.m_vertices) {
            if (target.m_vertices) SDL_ReleaseGPUBuffer(dev, target.m_vertices);
            u32 cap = std::max<u32>(target.m_capacity, 16 * 1024);
            while (cap < bytes) cap *= 2;
            target.m_vertices = m_device.createBuffer(SDL_GPU_BUFFERUSAGE_VERTEX, cap);
            target.m_capacity = target.m_vertices ? cap : 0;
        }
        SDL_GPUTransferBufferCreateInfo up{};
        up.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        up.size = bytes;
        upload = SDL_CreateGPUTransferBuffer(dev, &up);
        if (!upload || !target.m_vertices) {
            if (upload) SDL_ReleaseGPUTransferBuffer(dev, upload);
            SD_ERROR("renderUi: could not create buffers: {}", SDL_GetError());
            return false;
        }
        std::memcpy(SDL_MapGPUTransferBuffer(dev, upload, false), list.vertices().data(), bytes);
        SDL_UnmapGPUTransferBuffer(dev, upload);
    }
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    if (!cmd) {
        if (upload) SDL_ReleaseGPUTransferBuffer(dev, upload);
        return false;
    }
    if (upload) {
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation src{upload, 0};
        SDL_GPUBufferRegion dst{target.m_vertices, 0, bytes};
        SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        SDL_EndGPUCopyPass(copy);
    }
    // The clear value is stored as given: sRGB for a UNORM target (the shader encodes),
    // linear for an sRGB one.
    const vec4 clear = m_shaderGamma ? clearColor : color::toLinear(clearColor);
    SDL_GPUColorTargetInfo ci{};
    ci.texture = target.m_texture;
    ci.clear_color = {clear.r, clear.g, clear.b, clear.a};
    ci.load_op = SDL_GPU_LOADOP_CLEAR;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    ci.cycle = true; // last frame's copy may still be sampled
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr);
    if (bytes) {
        const mat4 proj = math::orthoPixels(static_cast<float>(size.x), static_cast<float>(size.y));
        const vec4 out(m_shaderGamma ? 1.0f : 0.0f, 0, 0, 0);
        SDL_BindGPUGraphicsPipeline(pass, m_uiPipeline);
        SDL_PushGPUVertexUniformData(cmd, 0, &proj, sizeof(proj));
        SDL_PushGPUFragmentUniformData(cmd, 0, &out, sizeof(out));
        SDL_GPUBufferBinding vb{target.m_vertices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        drawUiCommands(pass, list, size, m_white->handle(), m_trilinearClamp); // pictures are often drawn smaller than they are
    }
    SDL_EndGPURenderPass(pass);
    const bool ok = SDL_SubmitGPUCommandBuffer(cmd);
    if (upload) SDL_ReleaseGPUTransferBuffer(dev, upload);
    return ok;
}

Image Renderer::renderUiImage(const UiDrawList& list, ivec2 size, vec4 clearColor) {
    Image out;
    UiRenderTarget target;
    if (!renderUi(list, target, size, clearColor)) return out;
    SDL_GPUDevice* dev = m_device.handle();
    const ivec2 s = target.size();
    SDL_GPUTransferBufferCreateInfo dl{};
    dl.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    dl.size = static_cast<u32>(s.x * s.y * 4);
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(dev, &dl);
    SDL_GPUCommandBuffer* cmd = download ? SDL_AcquireGPUCommandBuffer(dev) : nullptr;
    if (!cmd) {
        if (download) SDL_ReleaseGPUTransferBuffer(dev, download);
        return out;
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion region{};
    region.texture = target.texture();
    region.w = static_cast<u32>(s.x);
    region.h = static_cast<u32>(s.y);
    region.d = 1;
    SDL_GPUTextureTransferInfo dst{};
    dst.transfer_buffer = download;
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) {
        SDL_WaitForGPUFences(dev, true, &fence, 1);
        SDL_ReleaseGPUFence(dev, fence);
        if (const auto* px = static_cast<const u8*>(SDL_MapGPUTransferBuffer(dev, download, false))) {
            out.width = static_cast<u32>(s.x);
            out.height = static_cast<u32>(s.y);
            out.pixels.assign(px, px + static_cast<size_t>(s.x) * s.y * 4);
            SDL_UnmapGPUTransferBuffer(dev, download);
        }
    }
    SDL_ReleaseGPUTransferBuffer(dev, download);
    return out;
}

} // namespace sd
