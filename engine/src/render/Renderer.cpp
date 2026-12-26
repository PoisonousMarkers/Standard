#include "render/Renderer.h"
#include "render/CloudNoise.h"
#include "assets/Assets.h"
#include "assets/AsyncLoader.h"
#include "core/Assert.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "platform/Window.h"
#include "render/AssetReload.h"
#include "render/Color.h"
#include "render/CookedImage.h"
#include "render/Dlss.h"
#include "render/Model.h"
#include "render/RayTracing.h"
#include "render/TerrainRenderer.h"
#include "render/FluidRenderer.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <bit>
#include <cstring>
#include <filesystem>
#include <stdexcept>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace sd {

namespace {

SDL_GPUColorTargetBlendState alphaBlend() {
    SDL_GPUColorTargetBlendState b{};
    b.enable_blend = true;
    b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    b.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.color_blend_op = SDL_GPU_BLENDOP_ADD;
    b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    return b;
}

// Particles (the shader premultiplies by alpha). Colour: additive adds, the others cover
// by alpha. Alpha: the HDR alpha (1 after the meshes) keeps the share of the pixel the
// particles leave uncovered, which the fog composite in taa.frag uses.
SDL_GPUColorTargetBlendState particleBlend(bool additive) {
    SDL_GPUColorTargetBlendState b{};
    b.enable_blend = true;
    b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    b.dst_color_blendfactor = additive ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.color_blend_op = SDL_GPU_BLENDOP_ADD;
    b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    return b;
}

// dst = dst * (1 - srcAlpha) + src  (shader premultiplies)
SDL_GPUColorTargetBlendState lerpBlend() {
    SDL_GPUColorTargetBlendState b{};
    b.enable_blend = true;
    b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    b.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.color_blend_op = SDL_GPU_BLENDOP_ADD;
    b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    return b;
}

float halton(u32 index, u32 base) {
    float f = 1.0f, r = 0.0f;
    while (index > 0) {
        f /= static_cast<float>(base);
        r += f * static_cast<float>(index % base);
        index /= base;
    }
    return r;
}

// Compressed pictures cost a graphics card nothing, but one that is only software (CI, the cloud) takes ten times as
// long to draw with them. SD_COOKED_PICTURES=0|1 decides it by hand, to compare or to measure.
bool wantsCooked(SDL_GPUDevice* device) {
    if (const char* forced = SDL_getenv("SD_COOKED_PICTURES")) return std::strcmp(forced, "0") != 0;
    const std::string name = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device), SDL_PROP_GPU_DEVICE_NAME_STRING, "");
    for (const char* software : {"llvmpipe", "SwiftShader", "Basic Render"})
        if (name.find(software) != std::string::npos) return false;
    return true;
}

} // namespace

Renderer::Renderer(GpuDevice& device, JobSystem* jobs)
    : m_device(device), m_meshes([this](const MeshData& data) { return createMesh(data); }) {
    m_async = std::make_unique<AsyncLoader>(jobs);
    m_cloudNoiseTexels = std::make_shared<std::vector<u8>>();
    m_cloudNoiseJob.start(jobs, [out = m_cloudNoiseTexels] { *out = cloudNoise(kCloudNoiseSize); });
    SDL_GPUDevice* dev = device.handle();
    m_shaderGamma = !device.linearSwapchain();
    m_ldrFormat = device.linearSwapchain() ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    const SDL_GPUTextureUsageFlags shadowUsage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_CUBE_ARRAY, shadowUsage))
        m_shadowFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    else
        m_shadowFormat = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    if (!SDL_GPUTextureSupportsFormat(dev, m_hdrFormat, SDL_GPU_TEXTURETYPE_2D,
                                      SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        throw std::runtime_error("GPU does not support RGBA16F render targets");
    }

    cooked::setUsable(wantsCooked(dev) && SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER) &&
                      SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER));

    createPipelines();

    updateMaterialSampler();

    SDL_GPUSamplerCreateInfo clamp{};
    clamp.min_filter = SDL_GPU_FILTER_LINEAR;
    clamp.mag_filter = SDL_GPU_FILTER_LINEAR;
    clamp.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    clamp.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    clamp.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    clamp.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    m_linearClamp = SDL_CreateGPUSampler(dev, &clamp);
    clamp.min_filter = SDL_GPU_FILTER_NEAREST;
    clamp.mag_filter = SDL_GPU_FILTER_NEAREST;
    m_pointClamp = SDL_CreateGPUSampler(dev, &clamp);
    clamp.min_filter = SDL_GPU_FILTER_LINEAR;
    clamp.mag_filter = SDL_GPU_FILTER_LINEAR;
    clamp.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    clamp.max_lod = 16.0f;
    m_trilinearClamp = SDL_CreateGPUSampler(dev, &clamp);
    clamp.mip_lod_bias = -0.6f; // a little on the sharp side: small print has to stay readable
    m_uiSampler = SDL_CreateGPUSampler(dev, &clamp);

    m_white = createTexture(Image::solid(255, 255, 255), true, false);
    m_flatNormal = createTexture(Image::solid(128, 128, 255), false, false);
    m_terrain = std::make_unique<TerrainRenderer>(*this);
    m_fluid = std::make_unique<FluidRenderer>(*this);
}

Renderer::~Renderer() {
    m_gpuTimer.reset(); // waits for the timing fences in flight
    m_async.reset(); // waits for decode jobs; their uploads are dropped
    SDL_GPUDevice* dev = m_device.handle();
    SDL_WaitForGPUIdle(dev);
    m_fluid.reset();
    m_dlss.reset();
    m_rayTracer.reset();
    m_terrain.reset();
    m_meshes.clear();
    for (const Retired& r : m_retired) releaseGpuTexture(dev, r.texture);
    m_white.reset();
    m_lensDirt.reset();
    m_flatNormal.reset();
    if (m_sampler) SDL_ReleaseGPUSampler(dev, m_sampler);
    if (m_linearClamp) SDL_ReleaseGPUSampler(dev, m_linearClamp);
    if (m_pointClamp) SDL_ReleaseGPUSampler(dev, m_pointClamp);
    if (m_trilinearClamp) SDL_ReleaseGPUSampler(dev, m_trilinearClamp);
    if (m_uiSampler) SDL_ReleaseGPUSampler(dev, m_uiSampler);
    releasePipelines();
    releaseTargets();
    releaseTarget(m_shadowMaps);
    releaseTarget(m_probeRaw);
    releaseTarget(m_probe);
    releaseTarget(m_probeDepth);
    for (Target* t : {&m_skyMap, &m_skyMapNext, &m_skyLight, &m_cloudNoise, &m_roomLight}) releaseTarget(*t);
    releaseBakedLighting();
    releaseTarget(m_cascades);
    releaseTarget(m_previewColor);
    releaseTarget(m_previewDepth);
    if (m_previewInstances) releaseGpuBuffer(dev, m_previewInstances);
    if (m_instanceBuffer) releaseGpuBuffer(dev, m_instanceBuffer);
    if (m_jointBuffer) releaseGpuBuffer(dev, m_jointBuffer);
    if (m_overlayBuffer) releaseGpuBuffer(dev, m_overlayBuffer);
    if (m_uiBuffer) releaseGpuBuffer(dev, m_uiBuffer);
    if (m_particleBuffer) releaseGpuBuffer(dev, m_particleBuffer);
    if (m_uploadBuffer) SDL_ReleaseGPUTransferBuffer(dev, m_uploadBuffer);
    if (m_prevInstanceBuffer) releaseGpuBuffer(dev, m_prevInstanceBuffer);
    if (m_prevJointBuffer) releaseGpuBuffer(dev, m_prevJointBuffer);
    if (m_motionUpload) SDL_ReleaseGPUTransferBuffer(dev, m_motionUpload);
    for (SDL_GPUTransferBuffer* b : m_focusDownload)
        if (b) SDL_ReleaseGPUTransferBuffer(dev, b);
    releaseLines();
    releaseDecals();
}

void Renderer::createPipelines() {
    SDL_GPUDevice* dev = m_device.handle();

    SDL_GPUShader* meshVS = m_device.loadShader({"mesh", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 1, 0});
    // Skinned meshes: the same shader with joint indices / weights from a second vertex
    // buffer and the frame's skin matrices in a second storage buffer.
    SDL_GPUShader* skinVS = m_device.loadShader({"mesh_skinned", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 2, 0});
    SDL_GPUShader* meshFS = m_device.loadShader({"mesh", SDL_GPU_SHADERSTAGE_FRAGMENT, 16, 2, 0, 0});
    SDL_GPUShader* prepassFS = m_device.loadShader({"prepass", SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 0, 0, 0});
    SDL_GPUShader* shadowFS = m_device.loadShader({"shadow", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1, 0, 0});
    SDL_GPUShader* probeFS = m_device.loadShader({"probe", SDL_GPU_SHADERSTAGE_FRAGMENT, 10, 1, 0, 0});
    SDL_GPUShader* sunShadowFS = m_device.loadShader({"sun_shadow", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0, 0, 0});
    SDL_GPUShader* ovVS = m_device.loadShader({"overlay", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 0, 0});
    SDL_GPUShader* ovFS = m_device.loadShader({"overlay", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1, 0, 0});
    SDL_GPUShader* uiVS = m_device.loadShader({"ui", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 0, 0});
    SDL_GPUShader* uiFS = m_device.loadShader({"ui", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
    if (!meshVS || !skinVS || !meshFS || !prepassFS || !shadowFS || !probeFS || !sunShadowFS || !ovVS || !ovFS || !uiVS ||
        !uiFS)
        throw std::runtime_error("Failed to load engine shaders");

    SDL_GPUVertexBufferDescription meshVB{};
    meshVB.slot = 0;
    meshVB.pitch = sizeof(Vertex);
    meshVB.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute meshAttrs[3]{};
    meshAttrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, position)};
    meshAttrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, normal)};
    meshAttrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, uv)};

    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = meshVS;
    info.vertex_input_state.vertex_buffer_descriptions = &meshVB;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = meshAttrs;
    info.vertex_input_state.num_vertex_attributes = 3;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.depth_stencil_state.enable_depth_test = true;
    info.target_info.depth_stencil_format = m_device.depthFormat();
    info.target_info.has_depth_stencil_target = true;

    SDL_GPUVertexBufferDescription skinVB[2]{};
    skinVB[0] = meshVB;
    skinVB[1].slot = 1;
    skinVB[1].pitch = sizeof(SkinVertex);
    skinVB[1].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute skinAttrs[5]{};
    for (int i = 0; i < 3; ++i) skinAttrs[i] = meshAttrs[i];
    skinAttrs[3] = {3, 1, SDL_GPU_VERTEXELEMENTFORMAT_USHORT4, offsetof(SkinVertex, joints)};
    skinAttrs[4] = {4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(SkinVertex, weights)};
    // The skinned twin of a mesh pipeline: identical state, skinned vertex stage.
    auto skinnedVariant = [&](SDL_GPUGraphicsPipelineCreateInfo ci, SDL_GPUShader* vs = nullptr) {
        ci.vertex_shader = vs ? vs : skinVS;
        ci.vertex_input_state.vertex_buffer_descriptions = skinVB;
        ci.vertex_input_state.num_vertex_buffers = 2;
        ci.vertex_input_state.vertex_attributes = skinAttrs;
        ci.vertex_input_state.num_vertex_attributes = 5;
        return SDL_CreateGPUGraphicsPipeline(dev, &ci);
    };

    // Prepass: depth + normals + readable depth.
    SDL_GPUColorTargetDescription prepassTargets[2]{};
    prepassTargets[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    prepassTargets[1].format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
    info.fragment_shader = prepassFS;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.target_info.color_target_descriptions = prepassTargets;
    info.target_info.num_color_targets = 2;
    m_prepassPipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);
    m_skinnedPrepassPipeline = skinnedVariant(info);

    // Paint mask (painted storybook): meshes that lost paint or move, over the prepass depth.
    {
        SDL_GPUShader* maskFS = m_device.loadShader({"paintmask", SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 0, 0, 0});
        if (maskFS) {
            SDL_GPUGraphicsPipelineCreateInfo mask = info;
            SDL_GPUColorTargetDescription maskTargets[2]{};
            maskTargets[0].format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
            maskTargets[1].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT; // where on a moving mesh
            mask.fragment_shader = maskFS;
            mask.depth_stencil_state.enable_depth_write = false;
            mask.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            mask.target_info.color_target_descriptions = maskTargets;
            mask.target_info.num_color_targets = 2;
            m_paintMaskPipeline = SDL_CreateGPUGraphicsPipeline(dev, &mask);
            m_skinnedPaintMaskPipeline = skinnedVariant(mask);
            SDL_ReleaseGPUShader(dev, maskFS);
        }
        if (!m_paintMaskPipeline || !m_skinnedPaintMaskPipeline) SD_WARN("Paint mask pipeline: {}", SDL_GetError());
    }

    // The motion of what moves by itself, for the temporal pass and motion blur, over the prepass depth.
    {
        SDL_GPUShader* vs = m_device.loadShader({"motion", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 2, 0});
        SDL_GPUShader* skinnedVs = m_device.loadShader({"motion_skinned", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 4, 0});
        SDL_GPUShader* fs = m_device.loadShader({"motion", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1, 0, 0});
        if (vs && skinnedVs && fs) {
            SDL_GPUColorTargetDescription target{};
            target.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
            SDL_GPUGraphicsPipelineCreateInfo mo = info;
            mo.fragment_shader = fs;
            mo.depth_stencil_state.enable_depth_write = false;
            mo.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            // Another vertex shader than the prepass's: the last bit of the depth may differ.
            mo.rasterizer_state.enable_depth_bias = true;
            mo.rasterizer_state.depth_bias_constant_factor = -8.0f;
            mo.rasterizer_state.depth_bias_slope_factor = -1.0f;
            mo.target_info.color_target_descriptions = &target;
            mo.target_info.num_color_targets = 1;
            m_skinnedMotionPipeline = skinnedVariant(mo, skinnedVs);
            mo.vertex_shader = vs;
            m_motionPipeline = SDL_CreateGPUGraphicsPipeline(dev, &mo);
        }
        if (!m_motionPipeline || !m_skinnedMotionPipeline) SD_WARN("Motion pipeline: {}", SDL_GetError());
        for (SDL_GPUShader* s : {vs, skinnedVs, fs})
            if (s) SDL_ReleaseGPUShader(dev, s);
    }

    // The prepass of ray tracing and DLSS: also the surface and its motion.
    if (RayTracer::possible(m_device)) {
        SDL_GPUShader* vs = m_device.loadShader({"gbuffer", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 2, 0});
        SDL_GPUShader* skinnedVs = m_device.loadShader({"gbuffer_skinned", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 4, 0});
        SDL_GPUShader* fs = m_device.loadShader({"gbuffer", SDL_GPU_SHADERSTAGE_FRAGMENT, 6, 1, 0, 0});
        if (vs && skinnedVs && fs) {
            SDL_GPUColorTargetDescription targets[5]{};
            for (int i = 0; i < 5; ++i) targets[i].format = kGbufferFormats[i];
            SDL_GPUGraphicsPipelineCreateInfo gb = info;
            gb.fragment_shader = fs;
            gb.target_info.color_target_descriptions = targets;
            gb.target_info.num_color_targets = 5;
            m_skinnedGbufferPipeline = skinnedVariant(gb, skinnedVs);
            gb.vertex_shader = vs;
            m_gbufferPipeline = SDL_CreateGPUGraphicsPipeline(dev, &gb);
            if (!m_gbufferPipeline || !m_skinnedGbufferPipeline) SD_WARN("No ray tracing or DLSS: G-buffer pipeline: {}", SDL_GetError());
        }
        for (SDL_GPUShader* s : {vs, skinnedVs, fs})
            if (s) SDL_ReleaseGPUShader(dev, s);
    }

    // Lit opaque: depth already laid down by the prepass. Meshes leave the HDR alpha
    // alone (cleared to 1): particles use it to tell the fog composite how much of the
    // pixel they cover (see particleBlend and shaders/taa.frag.hlsl).
    SDL_GPUColorTargetDescription hdrTarget{};
    hdrTarget.format = m_hdrFormat;
    hdrTarget.blend_state.enable_color_write_mask = true;
    hdrTarget.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    info.fragment_shader = meshFS;
    info.depth_stencil_state.enable_depth_write = false;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    info.target_info.color_target_descriptions = &hdrTarget;
    info.target_info.num_color_targets = 1;
    m_opaquePipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);
    m_skinnedOpaquePipeline = skinnedVariant(info);

    // Wireframe (RenderSettings::wireframe): the lit pass as see-through triangle edges.
    // Optional: devices without a line fill mode just don't get it.
    {
        SDL_GPUGraphicsPipelineCreateInfo wf = info;
        wf.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_LINE;
        wf.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        wf.depth_stencil_state.enable_depth_test = false;
        m_wireframePipeline = SDL_CreateGPUGraphicsPipeline(dev, &wf);
        if (m_wireframePipeline) m_skinnedWireframePipeline = skinnedVariant(wf);
        if (!m_wireframePipeline) SD_WARN("No wireframe pipeline on this device: {}", SDL_GetError());
    }

    // Transparent: blended, sorted, no depth write.
    hdrTarget.blend_state = alphaBlend();
    hdrTarget.blend_state.enable_color_write_mask = true;
    hdrTarget.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    m_transparentPipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);
    m_skinnedTransparentPipeline = skinnedVariant(info);

    // Shadow cube faces: depth only. The face matrices mirror, so don't cull.
    SDL_GPUGraphicsPipelineCreateInfo sh = info;
    sh.fragment_shader = shadowFS;
    sh.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    sh.depth_stencil_state.enable_depth_write = true;
    sh.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    sh.target_info.num_color_targets = 0;
    sh.target_info.color_target_descriptions = nullptr;
    sh.target_info.depth_stencil_format = m_shadowFormat;
    m_shadowPipeline = SDL_CreateGPUGraphicsPipeline(dev, &sh);
    m_skinnedShadowPipeline = skinnedVariant(sh);

    // Sun cascades: plain depth with a slope-scaled bias; no culling so thin walls still cast.
    SDL_GPUGraphicsPipelineCreateInfo sun = sh;
    sun.fragment_shader = sunShadowFS;
    sun.rasterizer_state.enable_depth_bias = true;
    sun.rasterizer_state.depth_bias_slope_factor = 1.5f;
    sun.rasterizer_state.depth_bias_constant_factor = 0.0f;
    sun.rasterizer_state.enable_depth_clip = false; // casters beyond the box still land on its near plane
    m_sunShadowPipeline = SDL_CreateGPUGraphicsPipeline(dev, &sun);
    m_skinnedSunShadowPipeline = skinnedVariant(sun);

    // Reflection probe faces: lit, own depth buffer, mirrored like the shadow faces.
    SDL_GPUColorTargetDescription probeTarget{};
    probeTarget.format = m_hdrFormat;
    SDL_GPUGraphicsPipelineCreateInfo pr = info;
    pr.fragment_shader = probeFS;
    pr.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pr.depth_stencil_state.enable_depth_write = true;
    pr.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    pr.target_info.color_target_descriptions = &probeTarget;
    pr.target_info.num_color_targets = 1;
    m_probePipeline = SDL_CreateGPUGraphicsPipeline(dev, &pr);
    m_skinnedProbePipeline = skinnedVariant(pr);

    // Overlay (2D HUD, drawn on the final LDR image).
    SDL_GPUVertexBufferDescription ovVB{};
    ovVB.slot = 0;
    ovVB.pitch = sizeof(OverlayVertex);
    ovVB.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute ovAttrs[2]{};
    ovAttrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(OverlayVertex, position)};
    ovAttrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(OverlayVertex, color)};
    SDL_GPUColorTargetDescription ovTarget{};
    ovTarget.format = m_ldrFormat;
    ovTarget.blend_state = alphaBlend();
    SDL_GPUGraphicsPipelineCreateInfo ov{};
    ov.vertex_shader = ovVS;
    ov.fragment_shader = ovFS;
    ov.vertex_input_state.vertex_buffer_descriptions = &ovVB;
    ov.vertex_input_state.num_vertex_buffers = 1;
    ov.vertex_input_state.vertex_attributes = ovAttrs;
    ov.vertex_input_state.num_vertex_attributes = 2;
    ov.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ov.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ov.target_info.color_target_descriptions = &ovTarget;
    ov.target_info.num_color_targets = 1;
    m_overlayPipeline = SDL_CreateGPUGraphicsPipeline(dev, &ov);

    // Game UI (ui/UiDraw.h): same target and blending as the overlay.
    SDL_GPUVertexBufferDescription uiVB{};
    uiVB.slot = 0;
    uiVB.pitch = sizeof(UiVertex);
    uiVB.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute uiAttrs[7]{};
    uiAttrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(UiVertex, position)};
    uiAttrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(UiVertex, uv)};
    uiAttrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(UiVertex, color)};
    uiAttrs[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(UiVertex, local)};
    uiAttrs[4] = {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(UiVertex, halfSize)};
    uiAttrs[5] = {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(UiVertex, params)};
    uiAttrs[6] = {6, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(UiVertex, borderColor)};
    SDL_GPUGraphicsPipelineCreateInfo ui = ov;
    ui.vertex_shader = uiVS;
    ui.fragment_shader = uiFS;
    ui.vertex_input_state.vertex_buffer_descriptions = &uiVB;
    ui.vertex_input_state.vertex_attributes = uiAttrs;
    ui.vertex_input_state.num_vertex_attributes = 7;
    m_uiPipeline = SDL_CreateGPUGraphicsPipeline(dev, &ui);

    SDL_ReleaseGPUShader(dev, uiVS);
    SDL_ReleaseGPUShader(dev, uiFS);
    SDL_ReleaseGPUShader(dev, meshVS);
    SDL_ReleaseGPUShader(dev, skinVS);
    SDL_ReleaseGPUShader(dev, meshFS);
    SDL_ReleaseGPUShader(dev, prepassFS);
    SDL_ReleaseGPUShader(dev, shadowFS);
    SDL_ReleaseGPUShader(dev, probeFS);
    SDL_ReleaseGPUShader(dev, sunShadowFS);
    SDL_ReleaseGPUShader(dev, ovVS);
    SDL_ReleaseGPUShader(dev, ovFS);

    // Particles: quads built in the vertex shader from the instance buffer (no vertex
    // buffers), blended into the HDR target, depth-tested against the scene without
    // writing depth.
    {
        SDL_GPUShader* vs = m_device.loadShader({"particle", SDL_GPU_SHADERSTAGE_VERTEX, 4, 2, 1, 0});
        SDL_GPUShader* fs = m_device.loadShader({"particle", SDL_GPU_SHADERSTAGE_FRAGMENT, 3, 2, 0, 0});
        if (vs && fs) {
            SDL_GPUColorTargetDescription target{};
            target.format = m_hdrFormat;
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.depth_stencil_state.enable_depth_test = true;
            pi.depth_stencil_state.enable_depth_write = false;
            pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
            pi.target_info.color_target_descriptions = &target;
            pi.target_info.num_color_targets = 1;
            pi.target_info.depth_stencil_format = m_device.depthFormat();
            pi.target_info.has_depth_stencil_target = true;
            target.blend_state = particleBlend(true);
            m_particleAddPipeline = SDL_CreateGPUGraphicsPipeline(dev, &pi);
            target.blend_state = particleBlend(false);
            m_particleOverPipeline = SDL_CreateGPUGraphicsPipeline(dev, &pi);
        }
        if (vs) SDL_ReleaseGPUShader(dev, vs);
        if (fs) SDL_ReleaseGPUShader(dev, fs);
    }

    createDecalPipeline();

    // Fullscreen passes.
    const auto hdr = m_hdrFormat;
    m_ssaoPipeline = makeFullscreenPipeline("ssao", 2, SDL_GPU_TEXTUREFORMAT_R8_UNORM, {}, 2);
    m_ssaoBlurPipeline = makeFullscreenPipeline("ssao_blur", 2, SDL_GPU_TEXTUREFORMAT_R8_UNORM);
    m_fogPipeline = makeFullscreenPipeline("fog", 5, hdr);
    m_fogBlurPipeline = makeFullscreenPipeline("fog_blur", 2, hdr);
    SDL_GPUColorTargetBlendState fogOver = particleBlend(true); // what the fog adds, and the picture times what it lets through
    fogOver.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    fogOver.enable_color_write_mask = true;
    fogOver.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    m_fogOverPipeline = makeFullscreenPipeline("fog_over", 3, hdr, fogOver);
    m_probeFilterPipeline = makeFullscreenPipeline("probe_filter", 1, hdr);
    {
        // Sky: fullscreen, drawn first inside the lit passes (which have a depth target).
        SDL_GPUShader* vs = m_device.loadShader({"fullscreen", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0, 0, 0});
        SDL_GPUShader* fs = m_device.loadShader({"sky", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
        if (vs && fs) {
            SDL_GPUColorTargetDescription target{};
            target.format = hdr;
            target.blend_state.enable_color_write_mask = true; // alpha stays 1, like the meshes
            target.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
            SDL_GPUGraphicsPipelineCreateInfo skyInfo{};
            skyInfo.vertex_shader = vs;
            skyInfo.fragment_shader = fs;
            skyInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            skyInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            skyInfo.target_info.color_target_descriptions = &target;
            skyInfo.target_info.num_color_targets = 1;
            skyInfo.target_info.depth_stencil_format = m_device.depthFormat();
            skyInfo.target_info.has_depth_stencil_target = true;
            m_skyPipeline = SDL_CreateGPUGraphicsPipeline(dev, &skyInfo);
        }
        if (vs) SDL_ReleaseGPUShader(dev, vs);
        if (fs) SDL_ReleaseGPUShader(dev, fs);
    }
    m_skyMapPipeline = makeFullscreenPipeline("skymap", 1, hdr);
    m_skyLightPipeline = makeFullscreenPipeline("skylight", 1, hdr);
    m_taaPipeline = makeFullscreenPipeline("taa", 5, hdr);
    m_motionTilesPipeline = makeFullscreenPipeline("motion_tiles", 2, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT);
    m_cameraFxPipeline = makeFullscreenPipeline("camerafx", 5, hdr);
    m_paintTensorPipeline = makeFullscreenPipeline("paint_tensor", 2, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    m_paintGuidePipeline = makeFullscreenPipeline("paint_guide", 2, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    m_paintFlatPipeline = makeFullscreenPipeline("paint_flat", 4, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
    m_paintDabsPipeline = makeFullscreenPipeline("paint_dabs", 3, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM);
    m_painterlyPipeline = makeFullscreenPipeline("painterly", 10, hdr);
    m_dofCocPipeline = makeFullscreenPipeline("dof_coc", 2, SDL_GPU_TEXTUREFORMAT_R16_FLOAT);
    m_dofPrefilterPipeline = makeFullscreenPipeline("dof_prefilter", 2, hdr);
    m_dofGatherPipeline = makeFullscreenPipeline("dof_gather", 1, hdr);
    m_bloomDownPipeline = makeFullscreenPipeline("bloom_down", 1, hdr);
    m_bloomUpPipeline = makeFullscreenPipeline("bloom_up", 1, hdr, lerpBlend());
    m_lumPipeline = makeFullscreenPipeline("lum", 1, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT);
    m_lumDownPipeline = makeFullscreenPipeline("lum_down", 1, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT);
    m_exposurePipeline = makeFullscreenPipeline("exposure", 2, SDL_GPU_TEXTUREFORMAT_R32_FLOAT);
    m_compositePipeline = makeFullscreenPipeline("composite", 5, m_ldrFormat);
    m_stylizePipeline = makeFullscreenPipeline("stylize", 3, m_ldrFormat);
    createLinePipeline();

    SDL_GPUGraphicsPipeline* all[] = {m_opaquePipeline,   m_transparentPipeline, m_prepassPipeline, m_shadowPipeline,
                                      m_overlayPipeline,  m_ssaoPipeline,        m_ssaoBlurPipeline, m_fogPipeline, m_fogBlurPipeline, m_fogOverPipeline, m_probePipeline, m_probeFilterPipeline, m_sunShadowPipeline, m_skyPipeline,
                                      m_taaPipeline,      m_motionTilesPipeline, m_cameraFxPipeline,    m_bloomDownPipeline, m_bloomUpPipeline,
                                      m_lumPipeline,      m_lumDownPipeline,     m_exposurePipeline, m_compositePipeline,
                                      m_skinnedOpaquePipeline, m_skinnedTransparentPipeline, m_skinnedPrepassPipeline,
                                      m_skinnedShadowPipeline, m_skinnedSunShadowPipeline, m_skinnedProbePipeline,
                                      m_particleAddPipeline, m_particleOverPipeline,
                                      m_linePipeline, m_uiPipeline};
    for (auto* p : all) {
        if (!p) {
            SD_ERROR("Pipeline creation failed: {}", SDL_GetError());
            throw std::runtime_error("Failed to create render pipelines");
        }
    }
}

SDL_GPUGraphicsPipeline* Renderer::makeFullscreenPipeline(const char* fragName, u32 samplers, SDL_GPUTextureFormat format,
                                                          const SDL_GPUColorTargetBlendState& blend, u32 uniforms) {
    SDL_GPUDevice* dev = m_device.handle();
    // Nearly every fullscreen fragment shader takes (at most) one uniform buffer.
    SDL_GPUShader* vs = m_device.loadShader({"fullscreen", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0, 0, 0});
    SDL_GPUShader* fs = m_device.loadShader({fragName, SDL_GPU_SHADERSTAGE_FRAGMENT, samplers, uniforms, 0, 0});
    if (!vs || !fs) {
        if (vs) SDL_ReleaseGPUShader(dev, vs);
        if (fs) SDL_ReleaseGPUShader(dev, fs);
        return nullptr;
    }
    SDL_GPUColorTargetDescription target{};
    target.format = format;
    target.blend_state = blend;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vs;
    info.fragment_shader = fs;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(dev, &info);
    if (!p) SD_ERROR("Fullscreen pipeline '{}' failed: {}", fragName, SDL_GetError());
    SDL_ReleaseGPUShader(dev, vs);
    SDL_ReleaseGPUShader(dev, fs);
    return p;
}

void Renderer::releasePipelines() {
    SDL_GPUDevice* dev = m_device.handle();
    SDL_GPUGraphicsPipeline** all[] = {&m_opaquePipeline,  &m_transparentPipeline, &m_prepassPipeline,  &m_shadowPipeline,
                                       &m_overlayPipeline, &m_ssaoPipeline,        &m_ssaoBlurPipeline, &m_fogPipeline, &m_fogBlurPipeline, &m_fogOverPipeline, &m_probePipeline, &m_probeFilterPipeline, &m_sunShadowPipeline, &m_skyPipeline, &m_skyMapPipeline, &m_skyLightPipeline,
                                       &m_paintMaskPipeline, &m_skinnedPaintMaskPipeline, &m_paintTensorPipeline, &m_paintGuidePipeline, &m_paintFlatPipeline, &m_paintDabsPipeline, &m_painterlyPipeline,
                                       &m_taaPipeline,     &m_motionPipeline, &m_skinnedMotionPipeline, &m_motionTilesPipeline, &m_cameraFxPipeline,    &m_dofCocPipeline, &m_dofPrefilterPipeline, &m_dofGatherPipeline, &m_bloomDownPipeline, &m_bloomUpPipeline,
                                       &m_lumPipeline,     &m_lumDownPipeline,     &m_exposurePipeline, &m_compositePipeline, &m_stylizePipeline,
                                       &m_skinnedOpaquePipeline, &m_skinnedTransparentPipeline, &m_skinnedPrepassPipeline,
                                       &m_gbufferPipeline, &m_skinnedGbufferPipeline,
                                       &m_skinnedShadowPipeline, &m_skinnedSunShadowPipeline, &m_skinnedProbePipeline,
                                       &m_particleAddPipeline, &m_particleOverPipeline,
                                       &m_linePipeline, &m_uiPipeline, &m_decalPipeline};
    for (auto** p : all) {
        if (*p) SDL_ReleaseGPUGraphicsPipeline(dev, *p);
        *p = nullptr;
    }
    if (m_wireframePipeline) SDL_ReleaseGPUGraphicsPipeline(dev, m_wireframePipeline);
    if (m_skinnedWireframePipeline) SDL_ReleaseGPUGraphicsPipeline(dev, m_skinnedWireframePipeline);
    m_wireframePipeline = m_skinnedWireframePipeline = nullptr;
}

// --- Resources ---------------------------------------------------------------------------

MeshRef Renderer::createMesh(const MeshData& data) { return std::make_shared<Mesh>(m_device, data); }

TextureRef Renderer::createTexture(const Image& image, bool srgb, bool mipmaps) {
    if (image.cooked) {
        auto tex = std::make_shared<Texture>(m_device, *image.cooked);
        return tex->handle() ? tex : nullptr;
    }
    if (image.width == 0 || image.height == 0 || image.pixels.size() < size_t(image.width) * image.height * 4) return nullptr;
    auto tex = std::make_shared<Texture>(m_device, image, srgb, mipmaps);
    return tex->handle() ? tex : nullptr;
}

const std::vector<MaterialMap>& materialMaps() {
    static const std::vector<MaterialMap> maps{
        {"Albedo Map", &Material::albedo, true},
        {"Normal Map", &Material::normalMap, false},
        {"Metal Rough Map", &Material::metallicRoughness, false},
        {"Occlusion Map", &Material::occlusion, false},
        {"Emissive Map", &Material::emissiveMap, true},
    };
    return maps;
}

namespace {
std::string textureKey(const std::string& assetPath, bool srgb) { return assetPath + (srgb ? "|srgb" : "|linear"); }

std::optional<Image> decodeTextureFile(const std::string& assetPath, bool srgb) {
    auto bytes = assets::readBytes(assetPath);
    if (!bytes) return std::nullopt;
    auto image = Image::forCard(bytes->data(), bytes->size(), srgb);
    if (!image) SD_WARN("Could not decode texture '{}'", assetPath);
    return image;
}
} // namespace

TextureRef Renderer::loadTexture(const std::string& assetPath, bool srgb) {
    const std::string key = textureKey(assetPath, srgb);
    if (auto it = m_textureCache.find(key); it != m_textureCache.end()) {
        if (auto tex = it->second.lock()) {
            m_async->finish("texture:" + key); // still loading asynchronously: finish it now
            if (m_textureCache.contains(key)) return tex; // else it could not be read
        }
    }
    SD_PROFILE_SCOPE("Load texture");
    auto image = decodeTextureFile(assetPath, srgb);
    if (!image) return nullptr;
    TextureRef tex = createTexture(*image, srgb, true);
    if (tex) tex->setPath(assetPath);
    if (tex) m_textureCache[key] = tex;
    if (tex) RendererHotReload::watchTexture(*this, assetPath, srgb, tex);
    return tex;
}

TextureRef Renderer::loadTextureAsync(const std::string& assetPath, bool srgb) {
    const std::string key = textureKey(assetPath, srgb);
    if (const auto it = m_textureCache.find(key); it != m_textureCache.end())
        if (TextureRef known = it->second.lock()) return known;
    const TextureRef made = m_async->load<Texture, Image>(
        m_textureCache, "texture:" + key,
        [&]() -> TextureRef {
            TextureRef t = createTexture(srgb ? Image::solid(255, 255, 255) : Image::solid(128, 128, 255), srgb, false);
            if (t) t->setPath(assetPath);
            return t;
        },
        [assetPath, srgb] { return decodeTextureFile(assetPath, srgb); },
        [this, assetPath, srgb](Texture& target, Image* image) {
            if (!image) { // keeps the placeholder; loadTexture() gives null, as without a placeholder
                m_textureCache.erase(textureKey(assetPath, srgb));
                return;
            }
            TextureRef fresh = createTexture(*image, srgb, true);
            if (!fresh) return;
            target.swap(*fresh); // `fresh` frees the placeholder (SDL defers it past frames in flight)
            for (auto& [k, weak] : m_textureCache)
                if (auto t = weak.lock(); t.get() == &target) {
                    RendererHotReload::watchTexture(*this, assetPath, srgb, t);
                    break;
                }
        },
        [](const Image& image) { return static_cast<u64>(image.bytes()); });
    if (made) m_textureCache[key] = made; // where loadTexture() looks for it
    return made;
}

void Renderer::buildModel(const std::string& assetPath, ModelData& data, Model& model, bool async) {
    // One GPU texture per (image, colour space) actually used.
    std::unordered_map<int, TextureRef> srgbTex, linearTex;
    auto texture = [&](int index, bool srgb) -> TextureRef {
        if (index < 0 || index >= static_cast<int>(data.images.size())) return nullptr;
        auto& cache = srgb ? srgbTex : linearTex;
        if (auto it = cache.find(index); it != cache.end()) return it->second;
        TextureRef t;
        if (const size_t i = static_cast<size_t>(index); i < data.imageFiles.size() && !data.imageFiles[i].empty()) {
            // A file of its own: the texture cache has it once, however many models use it.
            const std::filesystem::path file = data.imageFiles[i];
            const std::string asset = file.lexically_relative(std::filesystem::path(assets::root()).lexically_normal()).generic_string();
            if (!asset.empty() && !asset.starts_with("..")) {
                t = async ? loadTextureAsync(asset, srgb) : loadTexture(asset, srgb);
            } else if (auto bytes = assets::readFileBytes(data.imageFiles[i])) {
                if (auto image = Image::forCard(bytes->data(), bytes->size(), srgb)) t = createTexture(*image, srgb, true);
            }
        } else {
            t = createTexture(data.images[index], srgb, true);
        }
        cache[index] = t;
        return t;
    };

    model.name = assetPath;
    if (!data.skeleton.empty()) {
        model.skeleton = std::move(data.skeleton);
        model.animations = std::move(data.animations);
        computeJointMatrices(model.skeleton, model.skeleton.restPose(), model.restJointMatrices);
        computeSkinMatrices(model.skeleton, model.restJointMatrices, model.restSkinMatrices);
    }
    bool first = true;
    for (auto& part : data.parts) {
        if (part.mesh.vertices.empty() || part.mesh.indices.empty()) continue;
        ModelPart out;
        out.name = part.name;
        out.mesh = createMesh(part.mesh);
        out.material = part.material;
        out.material.albedo = texture(part.albedoImage, true);
        out.material.normalMap = texture(part.normalImage, false);
        out.material.metallicRoughness = texture(part.metallicRoughnessImage, false);
        out.material.occlusion = texture(part.occlusionImage, false);
        out.material.emissiveMap = texture(part.emissiveImage, true);
        out.transform = part.transform;

        AABB b = geom::transformBounds(part.mesh.bounds(), part.transform);
        if (out.mesh->skinned()) // where the rest pose puts it, which need not be where the raw vertices are
            b = skinnedBounds(out.mesh->jointBounds(), model.restSkinMatrices, mat4(1.0f), b);
        if (first) {
            model.bounds = b;
            first = false;
        }
        model.bounds.min = glm::min(model.bounds.min, b.min);
        model.bounds.max = glm::max(model.bounds.max, b.max);
        model.parts.push_back(std::move(out));
    }
    if (model.skinned())
        SD_INFO("Loaded model '{}': {} parts, {} images, {} joints, {} animations", assetPath, model.parts.size(),
                data.images.size(), model.skeleton.joints.size(), model.animations.size());
    else
        SD_INFO("Loaded model '{}': {} parts, {} images", assetPath, model.parts.size(), data.images.size());
}

namespace {
std::string modelKey(const std::string& assetPath, const ModelEdit& edit) { return edit.name.empty() ? assetPath : assetPath + "|" + edit.name; }

std::optional<ModelData> readModel(const std::string& file, const ModelEdit& edit) {
    auto data = gltf::parseFile(file, edit.shapesOnly ? gltf::Images::None : gltf::Images::Shared);
    if (data && edit.apply) edit.apply(*data);
    return data;
}
} // namespace

Ref<Model> Renderer::loadModel(const std::string& assetPath) { return loadModel(assetPath, {}); }
Ref<Model> Renderer::loadModelAsync(const std::string& assetPath) { return loadModelAsync(assetPath, {}); }

Ref<Model> Renderer::loadModel(const std::string& assetPath, const ModelEdit& edit) {
    const std::string key = modelKey(assetPath, edit);
    if (auto it = m_modelCache.find(key); it != m_modelCache.end()) {
        if (auto model = it->second.lock()) {
            if (m_async->inFlightCount() > 0) { // finish an async load now, and its pictures
                if (model->loading) m_async->finish("model:" + key);
                for (const ModelPart& part : model->parts)
                    for (const auto& [texture, srgb] : {std::pair(part.material.albedo, true), std::pair(part.material.normalMap, false), std::pair(part.material.metallicRoughness, false),
                                                        std::pair(part.material.occlusion, false), std::pair(part.material.emissiveMap, true)})
                        if (texture && !texture->path().empty()) m_async->finish("texture:" + textureKey(texture->path(), srgb));
            }
            if (m_modelCache.contains(key)) return model; // else it could not be read
        }
    }
    SD_PROFILE_SCOPE("Load model");
    auto data = readModel(assets::path(assetPath), edit);
    if (!data) return nullptr;
    auto model = std::make_shared<Model>();
    buildModel(assetPath, *data, *model, false);
    m_modelCache[key] = model;
    RendererHotReload::watchModel(*this, assetPath, edit, key, model);
    return model;
}

Ref<Model> Renderer::loadModelAsync(const std::string& assetPath, const ModelEdit& edit) {
    const std::string key = modelKey(assetPath, edit);
    if (const auto it = m_modelCache.find(key); it != m_modelCache.end())
        if (Ref<Model> known = it->second.lock()) return known;
    const Ref<Model> made = m_async->load<Model, ModelData>(
        m_modelCache, "model:" + key,
        [&] {
            auto m = std::make_shared<Model>();
            m->name = assetPath;
            m->loading = true;
            return m;
        },
        [file = assets::path(assetPath), edit] { return readModel(file, edit); },
        [this, assetPath, edit, key](Model& model, ModelData* data) {
            model.loading = false;
            if (!data) { // stays empty; loadModel() gives null
                m_modelCache.erase(key);
                return;
            }
            buildModel(assetPath, *data, model, true);
            model.revision++;
            if (auto it = m_modelCache.find(key); it != m_modelCache.end())
                if (Ref<Model> ref = it->second.lock(); ref.get() == &model) RendererHotReload::watchModel(*this, assetPath, edit, key, ref);
        },
        [](const ModelData& data) {
            u64 bytes = 0;
            for (const auto& p : data.parts)
                bytes += p.mesh.vertices.size() * sizeof(Vertex) + p.mesh.indices.size() * sizeof(u32) +
                         p.mesh.skin.size() * sizeof(SkinVertex);
            for (const Image& img : data.images) bytes += img.bytes();
            return bytes;
        });
    if (made) m_modelCache[key] = made; // where loadModel() looks for it
    return made;
}

Renderer::Target Renderer::makeTarget(u32 w, u32 h, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage, u32 levels) {
    Target t;
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = fmt;
    info.usage = usage;
    info.width = std::max(w, 1u);
    info.height = std::max(h, 1u);
    info.layer_count_or_depth = 1;
    info.num_levels = levels;
    t.texture = createGpuTexture(m_device.handle(), &info, true);
    if (!t.texture) SD_ERROR("Render target creation failed ({}x{}): {}", w, h, SDL_GetError());
    t.width = info.width;
    t.height = info.height;
    t.format = fmt;
    return t;
}

void Renderer::releaseTarget(Target& t) {
    if (t.texture) releaseGpuTexture(m_device.handle(), t.texture);
    t = {};
}

void Renderer::releaseTargets() {
    for (Target* t : {&m_depth, &m_sceneDepth, &m_normals, &m_ssao, &m_ssaoBlur, &m_hdr, &m_fog, &m_fogBlur, &m_history[0],
                      &m_history[1], &m_gAlbedo, &m_gEmissive, &m_gMotion, &m_motion, &m_motionTiles, &m_upscaled, &m_dof[0], &m_dof[1], &m_dofCoc[0], &m_dofCoc[1], &m_post, &m_paintMask, &m_paintAnchor, &m_paintTensor, &m_paintGuide, &m_paintFlat, &m_paintDabs, &m_painted, &m_exposure[0], &m_exposure[1], &m_plain, &m_ldr})
        releaseTarget(*t);
    if (m_fluid) m_fluid->releaseTargets();
    for (Target& t : m_bloom) releaseTarget(t);
    for (Target& t : m_lumChain) releaseTarget(t);
    m_bloom.clear();
    m_lumChain.clear();
}

void Renderer::ensureTargets(u32 width, u32 height) {
    const ivec2 internal = internalSize(width, height);
    const u32 rw = static_cast<u32>(internal.x), rh = static_cast<u32>(internal.y);
    if (m_ldr.texture && width == m_width && height == m_height && rw == m_rw && rh == m_rh && m_builtGbuffer == m_gbufferOn &&
        m_builtDlss == m_dlssOn && m_builtRt == m_rtOn && m_builtRr == m_rrOn)
        return;
    m_builtGbuffer = m_gbufferOn;
    m_builtDlss = m_dlssOn;
    m_builtRt = m_rtOn;
    m_builtRr = m_rrOn;

    // A UI may already have recorded the old final image for this frame, so keep the
    // old targets alive for a few frames instead of releasing them now.
    auto retire = [&](Target& t) {
        if (t.texture) m_retired.push_back({t.texture, m_frameIndex});
        t = {};
    };
    for (Target* t : {&m_depth, &m_sceneDepth, &m_normals, &m_ssao, &m_ssaoBlur, &m_hdr, &m_fog, &m_fogBlur, &m_history[0],
                      &m_history[1], &m_gAlbedo, &m_gEmissive, &m_gMotion, &m_motion, &m_motionTiles, &m_upscaled, &m_dof[0], &m_dof[1], &m_dofCoc[0], &m_dofCoc[1], &m_post, &m_paintMask, &m_paintAnchor, &m_paintTensor, &m_paintGuide, &m_paintFlat, &m_paintDabs, &m_painted, &m_exposure[0], &m_exposure[1], &m_plain, &m_ldr})
        retire(*t);
    for (Target& t : m_bloom) retire(t);
    for (Target& t : m_lumChain) retire(t);
    m_bloom.clear();
    m_lumChain.clear();
    m_width = width;
    m_height = height;
    m_rw = rw;
    m_rh = rh;
    const u32 hw = std::max(1u, rw / 2), hh = std::max(1u, rh / 2);

    const auto rt = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    m_depth = makeTarget(rw, rh, m_device.depthFormat(), SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    m_sceneDepth = makeTarget(rw, rh, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, rt);
    m_normals = makeTarget(rw, rh, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, rt);
    m_ssao = makeTarget(hw, hh, SDL_GPU_TEXTUREFORMAT_R8_UNORM, rt);
    m_ssaoBlur = makeTarget(hw, hh, SDL_GPU_TEXTUREFORMAT_R8_UNORM, rt);
    const auto written = rt | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE; // by the native passes
    m_hdr = makeTarget(rw, rh, m_hdrFormat, m_gbufferOn ? written : rt);
    if (m_gbufferOn) {
        m_gAlbedo = makeTarget(rw, rh, kGbufferFormats[2], rt);
        m_gEmissive = makeTarget(rw, rh, kGbufferFormats[3], rt);
        m_gMotion = makeTarget(rw, rh, kGbufferFormats[4], rt);
    }
    // After DLSS everything runs at the output resolution.
    const u32 pw = m_dlssOn ? width : rw, ph = m_dlssOn ? height : rh;
    if (m_dlssOn) m_upscaled = makeTarget(width, height, m_hdrFormat, written);
    m_fog = makeTarget(hw, hh, m_hdrFormat, rt);
    m_fogBlur = makeTarget(hw, hh, m_hdrFormat, rt);
    m_history[0] = makeTarget(rw, rh, m_hdrFormat, rt);
    m_history[1] = makeTarget(rw, rh, m_hdrFormat, rt);
    m_post = makeTarget(pw, ph, m_hdrFormat, rt);
    u32 bw = std::max(1u, pw / 2), bh = std::max(1u, ph / 2);
    for (int i = 0; i < 6 && bw >= 4 && bh >= 4; ++i) {
        m_bloom.push_back(makeTarget(bw, bh, m_hdrFormat, rt));
        bw /= 2;
        bh /= 2;
    }
    for (u32 s : {64u, 16u, 4u, 1u}) m_lumChain.push_back(makeTarget(s, s, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, rt));
    m_exposure[0] = makeTarget(1, 1, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, rt);
    m_exposure[1] = makeTarget(1, 1, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, rt);
    m_ldr = makeTarget(width, height, m_ldrFormat, rt);

    // Clear everything that is read before it is written (history, exposure, AO).
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device.handle());
    for (Target* t : {&m_history[0], &m_history[1], &m_exposure[0], &m_exposure[1], &m_ssao, &m_ssaoBlur, &m_fog, &m_fogBlur}) {
        SDL_GPUColorTargetInfo ci{};
        ci.texture = t->texture;
        ci.load_op = SDL_GPU_LOADOP_CLEAR;
        ci.store_op = SDL_GPU_STOREOP_STORE;
        ci.clear_color = (t == &m_fog || t == &m_fogBlur) ? SDL_FColor{0, 0, 0, 1} : (t == &m_ssao || t == &m_ssaoBlur ? SDL_FColor{1, 1, 1, 1} : SDL_FColor{0, 0, 0, 0});
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr));
    }
    SDL_SubmitGPUCommandBuffer(cmd);
    m_resetHistory = true;
}

// Those of effects that a game may never use: made when they are first wanted. A third of the targets' memory.
void Renderer::ensureEffectTargets() {
    const auto rt = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (m_moversOn && !m_motion.texture) m_motion = makeTarget(m_rw, m_rh, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, rt);
    if (m_settings.motionBlur && !m_motionTiles.texture)
        m_motionTiles = makeTarget((m_post.width + 15) / 16, (m_post.height + 15) / 16, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, rt);
    if (m_settings.painterly && m_env.post.painterly > 0.0f && !m_painted.texture) {
        m_paintMask = makeTarget(m_rw, m_rh, SDL_GPU_TEXTUREFORMAT_R8_UNORM, rt);
        m_paintAnchor = makeTarget(m_rw, m_rh, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, rt);
        const u32 w = m_rrOn ? m_post.width : m_rw, h = m_rrOn ? m_post.height : m_rh; // where it runs: see renderFrame
        for (Target* t : {&m_paintTensor, &m_paintGuide, &m_paintFlat})
            *t = makeTarget((w + 1) / 2, (h + 1) / 2, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, rt);
        m_paintDabs = makeTarget(m_paintTensor.width, m_paintTensor.height, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, rt);
        m_painted = makeTarget(w, h, m_hdrFormat, rt);
    }
    if (m_env.post.style != PictureStyle::None && !m_plain.texture) m_plain = makeTarget(m_ldr.width, m_ldr.height, m_ldrFormat, rt);
    if (m_settings.depthOfField && !m_dofCoc[1].texture) { // at once, not when the first focus blur begins: that would be a hitch
        for (Target& t : m_dof) t = makeTarget((m_post.width + 1) / 2, (m_post.height + 1) / 2, m_hdrFormat, rt);
        for (Target& t : m_dofCoc) t = makeTarget(m_dof[0].width, m_dof[0].height, SDL_GPU_TEXTUREFORMAT_R16_FLOAT, rt);
        m_dofCocReady = false;
    }
}

void Renderer::ensureShadowMaps() {
    const u32 count = m_settings.shadows ? std::clamp(m_settings.maxShadowedLights, 1u, kMaxShadowedLights) : 1u;
    const u32 res = m_settings.shadows ? std::clamp(m_settings.shadowResolution, 64u, 4096u) : 16u;
    if (m_shadowMaps.texture && count == m_shadowCount && res == m_shadowRes) return;
    SDL_WaitForGPUIdle(m_device.handle());
    releaseTarget(m_shadowMaps);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_CUBE_ARRAY;
    info.format = m_shadowFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = res;
    info.height = res;
    info.layer_count_or_depth = 6 * count;
    info.num_levels = 1;
    m_shadowMaps.texture = createGpuTexture(m_device.handle(), &info, true);
    if (!m_shadowMaps.texture) SD_ERROR("Shadow map creation failed: {}", SDL_GetError());
    m_shadowMaps.width = m_shadowMaps.height = res;
    m_shadowMaps.format = m_shadowFormat;
    m_shadowCount = count;
    m_shadowRes = res;
    m_shadowSlots.clear(); // nothing drawn yet

    // Clear to "far" so unused slots read as unshadowed.
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device.handle());
    for (u32 layer = 0; layer < 6 * count; ++layer) {
        SDL_GPUDepthStencilTargetInfo d{};
        d.texture = m_shadowMaps.texture;
        d.clear_depth = 1.0f;
        d.load_op = SDL_GPU_LOADOP_CLEAR;
        d.store_op = SDL_GPU_STOREOP_STORE;
        d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        d.layer = static_cast<Uint8>(layer);
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, nullptr, 0, &d));
    }
    SDL_SubmitGPUCommandBuffer(cmd);
}

void Renderer::ensureCascades() {
    const bool on = m_settings.shadows && m_settings.sunShadows && m_env.sun && m_env.sunShadows;
    const u32 layers = on ? std::clamp(m_settings.cascadeCount, 1u, kMaxCascades) : 1u;
    const u32 res = on ? std::clamp(m_settings.cascadeResolution, 128u, 4096u) : 16u;
    if (m_cascades.texture && layers == m_cascadeLayers && res == m_cascadeRes) return;
    SDL_GPUDevice* dev = m_device.handle();
    SDL_WaitForGPUIdle(dev);
    releaseTarget(m_cascades);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.format = m_shadowFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = res;
    info.layer_count_or_depth = layers;
    info.num_levels = 1;
    m_cascades.texture = createGpuTexture(dev, &info, true);
    if (!m_cascades.texture) SD_ERROR("Sun shadow map creation failed: {}", SDL_GetError());
    m_cascades.width = m_cascades.height = res;
    m_cascades.format = m_shadowFormat;
    m_cascadeLayers = layers;
    m_cascadeRes = res;
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    for (u32 layer = 0; layer < layers; ++layer) {
        SDL_GPUDepthStencilTargetInfo d{};
        d.texture = m_cascades.texture;
        d.clear_depth = 1.0f;
        d.load_op = SDL_GPU_LOADOP_CLEAR;
        d.store_op = SDL_GPU_STOREOP_STORE;
        d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        d.layer = static_cast<Uint8>(layer);
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, nullptr, 0, &d));
    }
    SDL_SubmitGPUCommandBuffer(cmd);
}

void Renderer::ensureProbe() {
    // Always keep a (tiny, black) probe so the lighting shader has something bound.
    const bool on = m_settings.reflectionProbe && m_env.reflections;
    const u32 res = on ? std::bit_floor(std::clamp(m_settings.probeResolution, 16u, 512u)) : 4u;
    if (m_probe.texture && res == m_probeRes) return;
    SDL_GPUDevice* dev = m_device.handle();
    SDL_WaitForGPUIdle(dev);
    releaseTarget(m_probeRaw);
    releaseTarget(m_probe);
    releaseTarget(m_probeDepth);
    auto makeCube = [&](u32 levels) {
        Target t;
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_CUBE;
        ci.format = m_hdrFormat;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = ci.height = res;
        ci.layer_count_or_depth = 6;
        ci.num_levels = levels;
        t.texture = createGpuTexture(dev, &ci, true);
        if (!t.texture) SD_ERROR("Reflection probe creation failed: {}", SDL_GetError());
        t.width = t.height = res;
        t.format = m_hdrFormat;
        return t;
    };
    const u32 fullChain = static_cast<u32>(std::bit_width(res));
    // Prefiltered mips stop at 8x8 texels: smaller faces show their seams.
    m_probeMips = std::max(1u, std::min(fullChain, fullChain > 3 ? fullChain - 3 : 1u));
    m_probeRaw = makeCube(fullChain);
    m_probe = makeCube(m_probeMips);
    m_probeDepth = makeTarget(res, res, m_device.depthFormat(), SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    m_probeRes = res;
    m_probeFace = 0;
    m_probeReady = false;

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    for (u32 level = 0; level < m_probeMips; ++level)
        for (u32 face = 0; face < 6; ++face) {
            SDL_GPUColorTargetInfo ci{};
            ci.texture = m_probe.texture;
            ci.mip_level = level;
            ci.layer_or_depth_plane = face;
            ci.load_op = SDL_GPU_LOADOP_CLEAR;
            ci.store_op = SDL_GPU_STOREOP_STORE;
            ci.clear_color = {0, 0, 0, 1};
            SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr));
        }
    SDL_SubmitGPUCommandBuffer(cmd);
}

void Renderer::ensureBuffer(SDL_GPUBuffer*& buffer, u32& capacity, u32 needed, SDL_GPUBufferUsageFlags usage) {
    if (needed <= capacity && buffer) return;
    u32 cap = std::max<u32>(capacity, 256 * 1024); // room enough that it seldom grows in the middle of a fight
    while (cap < needed) cap *= 2;
    if (buffer) releaseGpuBuffer(m_device.handle(), buffer);
    buffer = m_device.createBuffer(usage, cap);
    capacity = cap;
}

// --- Submission --------------------------------------------------------------------------

void Renderer::beginFrame(const Camera& camera, const Environment& env) {
    SD_ASSERT(!m_inFrame, "beginFrame called twice");
    m_inFrame = true;
    m_camera = camera;
    m_env = env;
    if (m_postFilter) m_postFilter(m_env.post);
    m_instances.clear();
    m_instanceBounds.clear();
    m_joints.clear();
    m_lastJointCount = 0;
    m_lastJointOffset = 0;
    m_opaque.clear();
    m_transparent.clear();
    m_lights.clear();
    m_undersides.clear();
    m_particles.clear();
    m_particleBatches.clear();
    m_decals.clear();
    m_decalBatches.clear();
    m_overlay.clear();
    m_ui.clear();
    m_lineVertices.clear();
    m_localProbes.clear();
    m_localVolumes.clear();
    m_terrain->beginFrame();
    m_fluid->beginFrame();
}

void Renderer::drawTerrain(const Terrain& terrain, const vec3& origin) {
    SD_ASSERT(m_inFrame, "drawTerrain outside beginFrame/endFrame");
    m_terrain->submit(terrain, origin);
}

void Renderer::drawWater(const WaterDraw& water) {
    SD_ASSERT(m_inFrame, "drawWater outside beginFrame/endFrame");
    m_fluid->submit(water);
}

void Renderer::drawFluid(const FluidDraw& fluid) {
    SD_ASSERT(m_inFrame, "drawFluid outside beginFrame/endFrame");
    m_fluid->submit(fluid);
}

const FluidRenderStats& Renderer::fluidStats() const {
    return m_fluid->stats();
}

Renderer::InstanceData Renderer::makeInstance(const mat4& model, const Material& material) {
    InstanceData inst;
    inst.model = model;
    inst.normalMatrix = mat4(glm::transpose(glm::inverse(mat3(model)))); // the shaders only use the 3x3
    inst.color = color::toLinear(material.color);
    inst.emissive = vec4(color::toLinear(material.emissive) * material.emissiveIntensity, material.unlit ? 1.0f : material.glass ? 0.4f : 0.0f); // 0.4: KIND_GLASS in the shaders
    inst.surface = vec4(std::clamp(material.metallic, 0.0f, 1.0f), std::clamp(material.roughness, 0.02f, 1.0f),
                        material.normalScale, std::clamp(material.occlusionStrength, 0.0f, 1.0f));
    // Opt in only for external cutout textures. Keep these draws opaque for
    // sorting and use the same coverage test in the depth and colour passes.
    const bool cutout = material.albedo && material.albedo->path().ends_with("_cutout.png");
    inst.flags = vec4(material.normalMap ? 1.0f : 0.0f, material.metallicRoughness ? 1.0f : 0.0f,
                      material.occlusion ? 1.0f : 0.0f, (material.emissiveMap ? 1.0f : 0.0f) + (cutout ? 0.25f : 0.0f));
    inst.variation = vec4(std::clamp(material.antiTiling, 0.0f, 1.0f), std::clamp(material.macroVariation, 0.0f, 1.0f),
                          std::max(material.detailScale, 0.0f), std::clamp(material.detailStrength, 0.0f, 2.0f));
    inst.wet = vec4(std::clamp(material.wetness, 0.0f, 1.0f), std::clamp(material.puddles, 0.0f, 1.0f),
                    std::max(material.puddleScale, 0.01f), 0.0f);
    if (material.paintLoss > 0.0f) {
        // Flakes are laid out in the mesh's own space, scaled to metres (shaders/mesh.vert.hlsl):
        // they stay put on moving and skinned meshes.
        inst.paint = vec4(std::clamp(material.paintLoss, 0.0f, 1.0f), 1.0f / std::max(material.flakeSize, 1e-3f),
                          material.paintSeed, std::clamp(material.underGrid, 0.0f, 1.0f));
        inst.under = vec4(color::toLinear(material.underColor), std::clamp(material.underRoughness, 0.02f, 1.0f));
        inst.seam = vec4(color::toLinear(material.seamColor) * std::max(material.seamGlow, 0.0f), 0.0f);
    } else {
        inst.paint = inst.under = inst.seam = vec4(0.0f);
    }
    inst.seam.w = material.paintMoves ? 1.0f : -std::max(material.silts, 0.0f);
    return inst;
}

void Renderer::drawMesh(const Mesh& mesh, const mat4& model, const Material& material) {
    SD_ASSERT(m_inFrame, "drawMesh outside beginFrame/endFrame");
    const InstanceData inst = makeInstance(model, material);
    u32 index = static_cast<u32>(m_instances.size());
    m_instances.push_back(inst);
    m_instanceBounds.push_back(geom::transformBounds(mesh.bounds(), model));

    TextureSet tex{material.albedo.get(), material.normalMap.get(), material.metallicRoughness.get(),
                   material.occlusion.get(), material.emissiveMap.get()};
    if (material.color.a < 0.999f || material.glass) {
        vec3 center = vec3(model * vec4(mesh.bounds().center(), 1.0f));
        vec3 d = center - m_camera.position;
        m_transparent.push_back({&mesh, tex, index, glm::dot(d, d), false});
        if (material.glass) {
            DrawItem& item = m_transparent.back();
            item.castShadows = material.castShadows; // only traced ones
            item.ior = std::max(material.ior, 1.0001f);
            item.tintDistance = material.tintDistance;
        }
    } else {
        m_opaque.push_back({&mesh, tex, index, 0.0f, material.castShadows && !material.unlit});
        m_opaque.back().shadowMaps = material.shadowMaps;
    }
}

void Renderer::drawSkinnedMesh(const Mesh& mesh, const mat4& model, const Material& material,
                               std::span<const mat4> skinMatrices) {
    if (!mesh.skinned() || skinMatrices.empty()) {
        drawMesh(mesh, model, material);
        return;
    }
    // The vertex shader indexes the matrices with the mesh's joint indices: make sure
    // every one it can ask for exists (a mesh drawn with another model's pose).
    if (skinMatrices.size() < mesh.jointBounds().size()) {
        static bool warned = false;
        if (!warned) SD_WARN("drawSkinnedMesh: {} skin matrices for a mesh that uses {} joints; drawing it unskinned",
                             skinMatrices.size(), mesh.jointBounds().size());
        warned = true;
        drawMesh(mesh, model, material);
        return;
    }
    // The parts of one model pass the same matrices one after another: store them once.
    const bool sameAsLast = skinMatrices.size() == m_lastJointCount &&
                            std::memcmp(m_joints.data() + m_lastJointOffset, skinMatrices.data(),
                                        skinMatrices.size() * sizeof(mat4)) == 0;
    if (!sameAsLast) {
        m_lastJointCount = skinMatrices.size();
        m_lastJointOffset = static_cast<u32>(m_joints.size());
        m_joints.insert(m_joints.end(), skinMatrices.begin(), skinMatrices.end());
    }
    drawMesh(mesh, model, material);
    // drawMesh queued it as a static mesh in its bind pose: mark it skinned and bound it as posed.
    const bool transparent = material.color.a < 0.999f || material.glass;
    DrawItem& item = transparent ? m_transparent.back() : m_opaque.back();
    item.firstJoint = m_lastJointOffset;
    m_instances[item.instance].seam.w = 1.0f; // poses move it, wherever it stands
    AABB& bounds = m_instanceBounds[item.instance];
    bounds = skinnedBounds(mesh.jointBounds(), skinMatrices, model, bounds);
    if (transparent) {
        const vec3 d = bounds.center() - m_camera.position;
        item.sortKey = glm::dot(d, d);
    }
}

void Renderer::drawParticles(std::span<const ParticleInstance> particles, const ParticleDrawParams& params) {
    SD_ASSERT(m_inFrame, "drawParticles outside beginFrame/endFrame");
    if (particles.empty()) return;
    ParticleBatch batch;
    batch.params = params;
    batch.first = static_cast<u32>(m_particles.size());
    batch.count = static_cast<u32>(particles.size());
    const vec3 d = params.bounds.center() - m_camera.position;
    batch.sortKey = glm::dot(d, d);
    m_particles.insert(m_particles.end(), particles.begin(), particles.end());
    m_particleBatches.push_back(std::move(batch));
}

bool Renderer::inView(const AABB& bounds) const {
    // The frame's aspect is only known in endFrame; the last one is close enough.
    float aspect = 16.0f / 9.0f;
    if (m_rw > 0 && m_rh > 0) aspect = static_cast<float>(m_rw) / static_cast<float>(m_rh);
    else if (m_device.window().width() > 0 && m_device.window().height() > 0)
        aspect = static_cast<float>(m_device.window().width()) / static_cast<float>(m_device.window().height());
    const mat4 m = m_camera.viewProjection(aspect);
    auto row = [&](int i) { return vec4(m[0][i], m[1][i], m[2][i], m[3][i]); };
    const vec4 planes[6] = {row(3) + row(0), row(3) - row(0), row(3) + row(1), row(3) - row(1), row(2), row(3) - row(2)};
    for (const vec4& pl : planes) {
        const vec3 v{pl.x >= 0 ? bounds.max.x : bounds.min.x, pl.y >= 0 ? bounds.max.y : bounds.min.y,
                     pl.z >= 0 ? bounds.max.z : bounds.min.z};
        if (pl.x * v.x + pl.y * v.y + pl.z * v.z + pl.w < 0.0f) return false;
    }
    return true;
}

void Renderer::addPointLight(const PointLight& light) { m_lights.push_back(light); }

float lightImportance(const PointLight& l, const vec3& cameraPos) {
    if (!(l.intensity > 0.0f) || !(l.radius > 0.0f)) return 0.0f;
    const vec3 c = glm::max(l.color, vec3(0.0f));
    const float luminance = std::max(0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b, 0.01f);
    const float d = std::max(glm::length(l.position - cameraPos) - l.radius, 0.0f);
    return l.intensity * luminance * l.radius * l.radius / (1.0f + d * d);
}

size_t keepImportantLights(std::vector<PointLight>& lights, const vec3& cameraPos, size_t max, std::vector<u32>* kept) {
    auto remember = [&] {
        if (!kept) return;
        kept->clear();
        for (const PointLight& l : lights)
            if (l.id != 0) kept->push_back(l.id);
        std::sort(kept->begin(), kept->end());
    };
    if (lights.size() <= max) {
        remember();
        return 0;
    }
    std::vector<std::pair<float, size_t>> score(lights.size());
    for (size_t i = 0; i < lights.size(); ++i) {
        float s = lightImportance(lights[i], cameraPos);
        if (!(s >= 0.0f)) s = 0.0f; // NaN (a NaN position or colour) would break the sort
        if (kept && lights[i].id != 0 && std::binary_search(kept->begin(), kept->end(), lights[i].id)) s *= kKeptLightBonus;
        score[i] = {s, i};
    }
    // Most important first; ties keep submission order.
    std::stable_sort(score.begin(), score.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<size_t> keep;
    keep.reserve(max);
    for (size_t i = 0; i < max; ++i) keep.push_back(score[i].second);
    std::sort(keep.begin(), keep.end());
    std::vector<PointLight> out;
    out.reserve(max);
    for (size_t i : keep) out.push_back(lights[i]);
    const size_t dropped = lights.size() - max;
    lights = std::move(out);
    remember();
    return dropped;
}

// Passes cull whole batches, so one mesh repeated across a landscape would be drawn everywhere
// for as long as any copy is in view. Heavy runs are put in order of place, and buildBatches
// starts a new batch where the place changes (splitsHere): a really heavy one within a room, a lighter one only
// across a landscape.
namespace {
constexpr float kBatchCell = 12.0f;       // metres
constexpr u32 kBatchTriangles = 24'000;   // lighter batches aren't worth another draw call
constexpr int kWideCells = 8;             // the same across a landscape: 96 m
constexpr u32 kWideTriangles = 3'000;

glm::ivec3 batchCell(const AABB& b) { return glm::ivec3(glm::floor(b.center() / kBatchCell)); }
} // namespace

void Renderer::groupByPlace(std::vector<DrawItem>& items) const {
    for (size_t first = 0; first < items.size();) {
        const DrawItem& a = items[first];
        size_t last = first + 1;
        while (last < items.size() && items[last].mesh == a.mesh && items[last].textures == a.textures && items[last].castShadows == a.castShadows && items[last].shadowMaps == a.shadowMaps) ++last;
        if (a.firstJoint == kNotSkinned && a.mesh->indexCount() / 3 * (last - first) > kWideTriangles)
            std::stable_sort(items.begin() + static_cast<std::ptrdiff_t>(first), items.begin() + static_cast<std::ptrdiff_t>(last),
                             [this](const DrawItem& x, const DrawItem& y) {
                                 const glm::ivec3 p = batchCell(m_instanceBounds[x.instance]), q = batchCell(m_instanceBounds[y.instance]);
                                 const glm::ivec3 wide = glm::ivec3(glm::floor(vec3(p) / float(kWideCells))), other = glm::ivec3(glm::floor(vec3(q) / float(kWideCells)));
                                 if (wide.x != other.x) return wide.x < other.x;
                                 if (wide.z != other.z) return wide.z < other.z;
                                 return p.x != q.x ? p.x < q.x : p.z != q.z ? p.z < q.z : p.y < q.y;
                             });
        first = last;
    }
}

bool Renderer::splitsHere(const Batch& batch, const AABB& next) const {
    const u32 triangles = batch.mesh->indexCount() / 3 * batch.count;
    if (triangles < kWideTriangles) return false;
    const AABB grown{glm::min(batch.worldBounds.min, next.min), glm::max(batch.worldBounds.max, next.max)};
    return glm::length(grown.max - grown.min) > kBatchCell * 1.5f * (triangles < kBatchTriangles ? float(kWideCells) : 1.0f);
}

void Renderer::buildBatches(std::vector<DrawItem>& items, bool sortByDistance, std::vector<InstanceData>& out,
                            std::vector<Batch>& batches) {
    SD_PROFILE_SCOPE("Build batches");
    if (sortByDistance) {
        std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.sortKey > b.sortKey; });
    } else {
        std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) {
            if (a.castShadows != b.castShadows) return a.castShadows > b.castShadows;
            if (a.shadowMaps != b.shadowMaps) return a.shadowMaps < b.shadowMaps;
            return a.textures != b.textures ? a.textures < b.textures : a.mesh < b.mesh; // changing pictures costs more than changing the mesh
        });
        groupByPlace(items);
    }
    for (const DrawItem& item : items) {
        u32 slot = static_cast<u32>(out.size());
        out.push_back(m_instances[item.instance]);
        const AABB& ib = m_instanceBounds[item.instance];
        const bool skinned = item.firstJoint != kNotSkinned; // one draw each: every pose is different
        if (!skinned && !batches.empty() && batches.back().firstJoint == kNotSkinned &&
            (!m_moversOn || batches.back().moves == (out.back().seam.w > 0.0f)) && // only moving instances have previous transforms
            batches.back().mesh == item.mesh && batches.back().textures == item.textures &&
            batches.back().castShadows == item.castShadows && batches.back().shadowMaps == item.shadowMaps && batches.back().firstInstance + batches.back().count == slot &&
            (sortByDistance || !splitsHere(batches.back(), ib))) {
            Batch& b = batches.back();
            b.count++;
            b.worldBounds.min = glm::min(b.worldBounds.min, ib.min);
            b.worldBounds.max = glm::max(b.worldBounds.max, ib.max);
        } else {
            batches.push_back({item.mesh, item.textures, slot, 1, ib, item.castShadows, item.firstJoint});
            batches.back().shadowMaps = item.shadowMaps;
        }
        if (out.back().paint.x > 0.0f) batches.back().paint = true;
        if (out.back().seam.w > 0.0f) batches.back().moves = true;
    }
}

void Renderer::bindMaterialTextures(SDL_GPURenderPass* pass, const TextureSet& t, u32 firstSlot) {
    SDL_GPUTextureSamplerBinding b[5];
    b[0] = {t[0] ? t[0]->handle() : m_white->handle(), m_sampler};
    b[1] = {t[1] ? t[1]->handle() : m_flatNormal->handle(), m_sampler};
    b[2] = {t[2] ? t[2]->handle() : m_white->handle(), m_sampler};
    b[3] = {t[3] ? t[3]->handle() : m_white->handle(), m_sampler};
    b[4] = {t[4] ? t[4]->handle() : m_white->handle(), m_sampler};
    SDL_BindGPUFragmentSamplers(pass, firstSlot, b, 5);
}

void Renderer::bindMeshBuffers(SDL_GPURenderPass* pass, bool skinned, bool motion) {
    SDL_GPUBuffer* b[4];
    u32 n = 0;
    b[n++] = m_instanceBuffer;
    if (skinned) b[n++] = m_jointBuffer;
    if (motion) b[n++] = m_prevInstanceBuffer;
    if (motion && skinned) b[n++] = m_prevJointBuffer;
    SDL_BindGPUVertexStorageBuffers(pass, 0, b, n);
}

void Renderer::drawBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const std::vector<const Batch*>& batches,
                           const mat4& viewProj, bool bindMaterials, u32 materialSlot,
                           const MeshPipelines& pipelines) {
    struct FrameVS {
        mat4 viewProj;
        glm::uvec4 batch; // first instance, first joint matrix
    };
    bool skinnedBound = false; // the caller bound pipelines.base
    const Mesh* mesh = nullptr; // what is bound already isn't bound again: each time costs the driver a table
    const TextureSet* textures = nullptr;
    for (const Batch* batch : batches) {
        const Batch& b = *batch;
        if (b.mesh->indexCount() == 0) continue;
        const bool skinned = b.firstJoint != kNotSkinned && m_jointBuffer && b.mesh->skinned();
        if (skinned != skinnedBound) {
            // Texture, sampler and uniform bindings of the pass carry over to the other pipeline.
            SDL_BindGPUGraphicsPipeline(pass, skinned ? pipelines.skinned : pipelines.base);
            bindMeshBuffers(pass, skinned, pipelines.motion);
            skinnedBound = skinned;
            mesh = nullptr;
        }
        FrameVS frame{viewProj, glm::uvec4(b.firstInstance, skinned ? b.firstJoint : 0, 0, 0)};
        SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof(frame));
        if (bindMaterials && !(textures && *textures == b.textures)) {
            bindMaterialTextures(pass, b.textures, materialSlot);
            textures = &b.textures;
        }
        if (mesh != b.mesh) {
            SDL_GPUBufferBinding vb[2] = {{b.mesh->vertexBuffer(), 0}, {b.mesh->skinBuffer(), 0}};
            SDL_BindGPUVertexBuffers(pass, 0, vb, skinned ? 2 : 1);
            SDL_GPUBufferBinding ib{b.mesh->indexBuffer(), 0};
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            mesh = b.mesh;
        }
        SDL_DrawGPUIndexedPrimitives(pass, b.mesh->indexCount(), b.count, 0, 0, 0);
        m_stats.drawCalls++;
        m_stats.triangles += b.mesh->indexCount() / 3 * b.count;
    }
}

void Renderer::drawBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& batches,
                           const mat4& viewProj, bool bindMaterials, u32 materialSlot,
                           const MeshPipelines& pipelines) {
    std::vector<const Batch*> all;
    all.reserve(batches.size());
    for (const Batch& b : batches) all.push_back(&b);
    drawBatches(pass, cmd, all, viewProj, bindMaterials, materialSlot, pipelines);
}

void Renderer::selectShadowLights() {
    m_shadowSlots.resize(m_shadowCount);
    for (ShadowSlot& s : m_shadowSlots) s.light = -1;
    m_stats.shadowedLights = 0;
    if (!m_settings.shadows) return;
    struct Candidate {
        int index;
        float score;
    };
    std::vector<Candidate> c;
    for (size_t i = 0; i < m_lights.size(); ++i) {
        const PointLight& l = m_lights[i];
        if (!l.castShadows || l.intensity <= 0.0f || l.radius <= 0.05f) continue;
        float d = std::max(glm::length(l.position - m_camera.position) - l.radius, 0.0f);
        // Bright, large lights near the camera matter most.
        float score = l.intensity * l.radius / (1.0f + d * d);
        if (!(score >= 0.0f)) score = 0.0f; // NaN would break the sort's ordering
        c.push_back({static_cast<int>(i), score});
    }
    std::sort(c.begin(), c.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    if (c.size() > m_shadowCount) c.resize(m_shadowCount);
    m_stats.shadowedLights = static_cast<u32>(c.size());

    // Lights that still have a cube keep it; the others take one that is empty, or else the one
    // unused for longest.
    const auto angleOf = [](const PointLight& l) { return l.spotAngle > 0.0f && l.spotAngle < 179.0f ? l.spotAngle : 0.0f; }; // as it is lit
    const auto directionOf = [&](const PointLight& l) { return angleOf(l) > 0.0f ? l.direction : vec3(0.0f, -1.0f, 0.0f); }; // one that shines all around can turn
    std::vector<int> homeless;
    for (const Candidate& k : c) {
        const PointLight& l = m_lights[k.index];
        auto it = std::find_if(m_shadowSlots.begin(), m_shadowSlots.end(), [&](const ShadowSlot& s) {
            return s.light < 0 && s.drawn && s.position == l.position && s.range == l.radius && s.direction == directionOf(l) && s.angle == angleOf(l);
        });
        if (it != m_shadowSlots.end()) it->light = k.index;
        else homeless.push_back(k.index);
    }
    for (int index : homeless) {
        ShadowSlot* best = nullptr;
        for (ShadowSlot& s : m_shadowSlots) {
            if (s.light >= 0) continue;
            if (!best || std::pair(s.drawn, s.lastUsed) < std::pair(best->drawn, best->lastUsed)) best = &s;
        }
        const PointLight& l = m_lights[index];
        *best = {index, l.position, l.radius, directionOf(l), angleOf(l)}; // drawn = false
    }
    for (ShadowSlot& s : m_shadowSlots)
        if (s.light >= 0) s.lastUsed = m_frameIndex;
}

void Renderer::setGpuTiming(bool on) {
    m_gpuTiming = on;
    if (!on) m_gpuFrame = {};
}

// Finished GPU timings: the newest is kept, each goes to its ProfileRecorder frame.
void Renderer::collectGpuTimings() {
    if (!m_gpuTimer) return;
    for (GpuFrameTiming& f : m_gpuTimer->takeFinished()) {
        ProfileRecorder::global().attachGpu(f.profileFrame, f.gpuMs, f.passes);
        if (m_gpuTiming) m_gpuFrame = std::move(f);
    }
}

void Renderer::endFrame() {
    SD_PROFILE_SCOPE("Renderer::endFrame");
    SD_ASSERT(m_inFrame, "endFrame without beginFrame");
    m_inFrame = false;
    m_stats = {};
    const RenderSettings asked = m_settings;
    if (m_settingsOverride) m_settingsOverride(m_settings);
    resolveFeatures();
    renderFrame();
    m_settings = asked;
}

void Renderer::renderFrame() {
    for (const DrawItem& item : m_opaque) m_stats.skinnedDraws += item.firstJoint != kNotSkinned ? 1u : 0u;
    for (const DrawItem& item : m_transparent) m_stats.skinnedDraws += item.firstJoint != kNotSkinned ? 1u : 0u;
    m_stats.joints = static_cast<u32>(m_joints.size());

    // Timing for animated effects (grain, fog drift) and eye adaptation.
    const u64 now = SDL_GetTicksNS();
    if (m_externalDt >= 0.0f) m_deltaTime = std::clamp(m_externalDt, 0.0001f, 0.25f);
    else if (m_lastTicks != 0) m_deltaTime = std::clamp(static_cast<float>((now - m_lastTicks) * 1e-9), 0.0001f, 0.25f);
    m_lastTicks = now;
    m_externalDt = -1.0f;
    m_time += m_deltaTime;

    uploadUiFonts(m_ui); // before the frame's command buffer, so the uploads go first
    m_device.flushUploads();
    collectGpuTimings();

    SDL_GPUDevice* dev = m_device.handle();
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    if (!cmd) {
        SD_ERROR("SDL_AcquireGPUCommandBuffer failed: {}", SDL_GetError());
        return;
    }
    for (size_t i = 0; i < m_retired.size();) {
        if (m_retired[i].frame + 3 <= m_frameIndex) {
            releaseGpuTexture(dev, m_retired[i].texture);
            m_retired[i] = m_retired.back();
            m_retired.pop_back();
        } else {
            ++i;
        }
    }

    SDL_GPUTexture* swapchain = nullptr;
    u32 swapWidth = 0, swapHeight = 0;
    bool acquired = false;
    {
        SD_PROFILE_SCOPE("Acquire swapchain"); // includes the vsync wait
        acquired = SDL_WaitAndAcquireGPUSwapchainTexture(cmd, m_device.window().handle(), &swapchain, &swapWidth, &swapHeight);
    }
    if (!acquired) {
        SD_ERROR("SDL_WaitAndAcquireGPUSwapchainTexture failed: {}", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        return;
    }
    const bool haveSwapchain = swapchain && swapWidth > 0 && swapHeight > 0;
    if (!haveSwapchain) {
        // Minimized or hidden window (e.g. --hidden). Still render offscreen when a
        // capture is pending so headless tests work; otherwise skip the frame.
        swapchain = nullptr;
        swapWidth = static_cast<u32>(m_device.window().width());
        swapHeight = static_cast<u32>(m_device.window().height());
        if ((m_capturePaths.empty() && !m_captureRequest) || swapWidth == 0 || swapHeight == 0) {
            SDL_SubmitGPUCommandBuffer(cmd);
            m_frameIndex++;
            return;
        }
    }
    const bool offscreen = m_viewportSize.x > 0 && m_viewportSize.y > 0;
    const u32 width = offscreen ? static_cast<u32>(m_viewportSize.x) : swapWidth;
    const u32 height = offscreen ? static_cast<u32>(m_viewportSize.y) : swapHeight;
    ensureTargets(width, height);
    ensureEffectTargets();
    updateMaterialSampler();
    if (m_gbufferOn) m_rayTracer->beginFrame(m_rw, m_rh);
    ensureShadowMaps();
    ensureProbe();
    ensureCascades();
    ensureBakedLighting();
    m_stats.renderSize = {static_cast<int>(m_rw), static_cast<int>(m_rh)};

    // GPU timing (render/GpuTimer.h): each pass in its own command buffer, submitted with a
    // fence; `cmd` (which holds the swapchain) gets the blit and the UI and goes last. Not on
    // frames that read back from the GPU.
    SDL_GPUCommandBuffer* pc = cmd; // where the passes are recorded
    bool timed = m_gpuTiming && m_capturePaths.empty() && !m_captureRequest;
    if (timed) {
        if (!m_gpuTimer) m_gpuTimer = std::make_unique<GpuTimer>(dev);
        pc = SDL_AcquireGPUCommandBuffer(dev);
        if (!pc) {
            pc = cmd;
            timed = false;
        } else {
            m_gpuTimer->beginFrame(m_frameIndex + 1, ProfileRecorder::global().recordingIndex());
        }
    }
    u64 passStart = SDL_GetTicksNS();
    auto passDone = [&](const char* name) {
        if (!timed) return;
        const u64 now = SDL_GetTicksNS();
        m_gpuTimer->submit(pc, name, static_cast<float>(static_cast<double>(now - passStart) * 1e-6));
        passStart = now;
        pc = SDL_AcquireGPUCommandBuffer(dev);
        if (!pc) { // can't split any further: the rest goes into the frame's own buffer, unmeasured
            pc = cmd;
            timed = false;
        }
    };

    // --- Camera matrices (jitter: Halton 2,3 over 8 frames; DLSS wants more when it upscales) ---
    const float aspect = static_cast<float>(m_rw) / static_cast<float>(m_rh);
    m_view = m_camera.view();
    m_proj = m_camera.projection(aspect);
    m_viewProjNoJitter = m_proj * m_view;
    m_jitter = vec2(0.0f);
    mat4 proj = m_proj;
    if (m_settings.antiAliasing != AntiAliasing::None) {
        u32 phases = 8;
        if (m_dlssOn) {
            const float scale = static_cast<float>(m_width) / static_cast<float>(m_rw);
            phases = std::max(m_rrOn ? 32u : 8u, static_cast<u32>(std::ceil(8.0f * scale * scale)));
        }
        u32 i = static_cast<u32>(m_frameIndex % phases) + 1;
        vec2 ndc{(halton(i, 2) - 0.5f) * 2.0f / m_rw, (halton(i, 3) - 0.5f) * 2.0f / m_rh};
        proj = glm::translate(mat4(1.0f), vec3(ndc, 0.0f)) * m_proj;
        m_jitter = vec2(ndc.x * 0.5f, -ndc.y * 0.5f); // in uv (+y down)
    }
    m_viewProj = proj * m_view;
    m_invViewProj = glm::inverse(m_viewProj);
    if (m_resetHistory) m_prevViewProj = m_viewProjNoJitter;

    // Baked reflection probes and light volume for this frame (each instance's probe index).
    resolveLocalLighting();

    if (m_rtOn) { // glass is traced: rays start at its surface like at any other
        const auto glass = std::stable_partition(m_transparent.begin(), m_transparent.end(), [](const DrawItem& item) { return item.ior <= 0.0f; });
        m_opaque.insert(m_opaque.end(), glass, m_transparent.end());
        m_transparent.erase(glass, m_transparent.end());
    }
    trackMotion(); // in submission order, so before the sort
    if (m_rtOn) gatherRtInstances();

    // --- Gather instance data into draw order ---
    std::vector<InstanceData>& ordered = m_orderedInstances; // kept: half a megabyte asked of the system every frame is a frame's work
    ordered.clear();
    ordered.reserve(m_instances.size());
    std::vector<Batch> opaqueBatches, transparentBatches, casters;
    buildBatches(m_opaque, false, ordered, opaqueBatches);
    for (const Batch& b : opaqueBatches)
        if (b.castShadows && b.shadowMaps != ShadowMaps::Proxied) casters.push_back(b);
    std::erase_if(opaqueBatches, [](const Batch& b) { return b.shadowMaps == ShadowMaps::Proxy; });
    buildBatches(m_transparent, true, ordered, transparentBatches);
    m_stats.instances = static_cast<u32>(ordered.size());
    {
        const size_t dropped = keepImportantLights(m_lights, m_camera.position, kMaxPointLights, &m_keptLightIds);
        m_stats.droppedLights = static_cast<u32>(dropped);
        static bool warned = false;
        if (dropped > 0 && !warned) {
            SD_WARN("{} point/spot lights in one frame; only the {} most important are drawn (nearest and brightest)",
                    m_lights.size() + dropped, kMaxPointLights);
            warned = true;
        }
    }
    m_stats.lights = static_cast<u32>(m_lights.size());
    selectShadowLights();

    m_overlay.finalize(vec2(static_cast<float>(width), static_cast<float>(height))); // fades go last
    const auto& overlayVerts = m_overlay.vertices();
    const u32 instanceBytes = static_cast<u32>(ordered.size() * sizeof(InstanceData));
    const u32 overlayBytes = static_cast<u32>(overlayVerts.size() * sizeof(OverlayVertex));
    const u32 jointBytes = static_cast<u32>(m_joints.size() * sizeof(mat4));
    const u32 particleBytes = static_cast<u32>(m_particles.size() * sizeof(ParticleInstance));
    const u32 uiBytes = static_cast<u32>(m_ui.vertices().size() * sizeof(UiVertex));
    m_stats.particles = static_cast<u32>(m_particles.size());

    // --- Upload per-frame data ---
    if (instanceBytes + overlayBytes + jointBytes + particleBytes + uiBytes > 0) {
        if (instanceBytes) ensureBuffer(m_instanceBuffer, m_instanceCapacity, instanceBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        if (overlayBytes) ensureBuffer(m_overlayBuffer, m_overlayCapacity, overlayBytes, SDL_GPU_BUFFERUSAGE_VERTEX);
        if (jointBytes) ensureBuffer(m_jointBuffer, m_jointCapacity, jointBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        if (particleBytes) ensureBuffer(m_particleBuffer, m_particleCapacity, particleBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        if (uiBytes) ensureBuffer(m_uiBuffer, m_uiCapacity, uiBytes, SDL_GPU_BUFFERUSAGE_VERTEX);
        const u32 total = instanceBytes + overlayBytes + jointBytes + particleBytes + uiBytes;
        const u32 uiOffset = instanceBytes + overlayBytes + jointBytes + particleBytes;
        if (total > m_uploadCapacity || !m_uploadBuffer) {
            if (m_uploadBuffer) SDL_ReleaseGPUTransferBuffer(dev, m_uploadBuffer);
            u32 cap = std::max<u32>(m_uploadCapacity, 2 * 1024 * 1024);
            while (cap < total) cap *= 2;
            SDL_GPUTransferBufferCreateInfo t{};
            t.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            t.size = cap;
            m_uploadBuffer = SDL_CreateGPUTransferBuffer(dev, &t);
            m_uploadCapacity = cap;
        }
        auto* mapped = static_cast<u8*>(SDL_MapGPUTransferBuffer(dev, m_uploadBuffer, true));
        if (instanceBytes) std::memcpy(mapped, ordered.data(), instanceBytes);
        if (overlayBytes) std::memcpy(mapped + instanceBytes, overlayVerts.data(), overlayBytes);
        if (jointBytes) std::memcpy(mapped + instanceBytes + overlayBytes, m_joints.data(), jointBytes);
        if (particleBytes) std::memcpy(mapped + instanceBytes + overlayBytes + jointBytes, m_particles.data(), particleBytes);
        if (uiBytes) std::memcpy(mapped + uiOffset, m_ui.vertices().data(), uiBytes);
        SDL_UnmapGPUTransferBuffer(dev, m_uploadBuffer);

        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(pc);
        if (instanceBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, 0};
            SDL_GPUBufferRegion dst{m_instanceBuffer, 0, instanceBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        if (overlayBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, instanceBytes};
            SDL_GPUBufferRegion dst{m_overlayBuffer, 0, overlayBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        if (jointBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, instanceBytes + overlayBytes};
            SDL_GPUBufferRegion dst{m_jointBuffer, 0, jointBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        if (particleBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, instanceBytes + overlayBytes + jointBytes};
            SDL_GPUBufferRegion dst{m_particleBuffer, 0, particleBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        if (uiBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, uiOffset};
            SDL_GPUBufferRegion dst{m_uiBuffer, 0, uiBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        SDL_EndGPUCopyPass(copy);
    }

    uploadMotion(pc);
    uploadDecals(pc);
    m_terrain->prepare(pc);  // height / weight uploads and chunk selection
    m_fluid->prepare(pc);    // particles and ripple heights

    // --- The frame ---
    setupCascades(casters);
    updateFrameConstants();
    passDone("Upload");
    passSkyMap(pc);
    passDone("Sky map");
    // With ray tracing, shadow maps and the probe are only for what is still rasterized:
    // transparent meshes, lit particles, liquids and the fog.
    const bool litParticles = std::ranges::any_of(m_particleBatches, [](const ParticleBatch& b) { return b.params.lit > 0.0f; });
    const bool overlays = !m_transparent.empty() || litParticles || !m_fluid->empty() || m_captureRequest.has_value();
    if (!m_rtOn || overlays || (m_env.fog && m_settings.volumetricFog && m_settings.volumetricShadows)) {
        passShadows(pc, casters);
        passDone("Shadows");
        passSunShadows(pc, casters);
        passDone("Sun shadows");
    }
    if (!m_rtOn || overlays) {
        passProbe(pc, opaqueBatches);
        passDone("Reflection probe");
    }
    const bool probeCapture = passProbeCapture(pc, opaqueBatches); // a lighting bake's capture, if one is pending (never timed)
    passPrepass(pc, opaqueBatches);
    passMotion(pc, opaqueBatches);
    passPaintMask(pc, opaqueBatches);
    passFocusReadback(pc);
    passDone("Prepass");
    passSSAO(pc);
    passDone("SSAO");
    // Liquids go between the opaque and the transparent half of the lighting pass: they
    // refract the lit opaque scene, and glass in front of them blends on top. Particles come after the fog.
    const bool liquids = !m_fluid->empty();
    if (m_rtOn) {
        passLighting(pc, opaqueBatches, transparentBatches, 3);
        const RtFrame rt = makeRtFrame();
        m_rayTracer->buildScene(pc, rt);
        passDone("RT scene");
        m_rayTracer->trace(pc, rt);
        passDone("Ray tracing");
        m_rayTracer->resolve(pc, rt);
        passDone(m_rrOn ? "RT composite" : "Denoise");
        if (!m_decalBatches.empty()) passDecals(pc);
        if (liquids) { // rasterised onto the traced scene
            m_fluid->draw(pc);
            passDone("Liquids");
        }
        if (!transparentBatches.empty()) {
            passLighting(pc, opaqueBatches, transparentBatches, 2);
            passDone("Transparent");
        }
    } else if (timed || liquids) {
        passLighting(pc, opaqueBatches, transparentBatches, 1);
        passDone("Lighting");
        if (liquids) {
            m_fluid->draw(pc);
            passDone("Liquids");
        }
        passLighting(pc, opaqueBatches, transparentBatches, 2);
        passDone("Transparent");
    } else {
        passLighting(pc, opaqueBatches, transparentBatches);
    }
    // The fog goes under the particles: they stand somewhere in it and know how much of it is in front of them.
    passFog(pc);
    passDone("Fog");
    passParticles(pc);
    passDone("Particles");
    // The painting goes under the temporal pass: its strokes are fixed to the world, so TAA and
    // DLSS smooth and follow them like any texture, and with DLSS there are fewer pixels to
    // paint. Ray Reconstruction wants the raw traced picture, so there it comes after.
    const bool painted = painterlyActive();
    if (painted && !m_rrOn) {
        passTemporal(pc, m_dlssOn ? Temporal::FogOnly : Temporal::FogToPost);
        passDone("Fog composite");
        passPainterly(pc, m_jitter);
        passDone("Painterly");
        if (!m_dlssOn) {
            passTemporal(pc, Temporal::Resolve);
            passDone("TAA");
        }
    } else {
        passTemporal(pc, Temporal::Full);
        passDone(m_dlssOn ? "Fog composite" : "TAA");
    }
    if (m_dlssOn) {
        passUpscale(pc);
        passDone(m_rrOn ? "DLSS Ray Reconstruction" : "DLSS");
    }
    if (painted && m_rrOn) {
        passPainterly(pc, vec2(0.0f));
        passDone("Painterly");
    }
    passCameraEffects(pc);
    passDone("Camera effects");
    passBloom(pc);
    passDone("Bloom");
    passExposure(pc);
    passDone("Exposure");
    passComposite(pc);
    passDone("Tonemap");
    if (styled()) {
        passStylize(pc);
        passDone("Style");
    }
    passLines(pc);
    passOverlay(pc, static_cast<u32>(overlayVerts.size()), static_cast<u32>(m_overlay.fadeStart()));
    if (timed) { // the passes so far go before the frame's own buffer
        const u64 now = SDL_GetTicksNS();
        m_gpuTimer->submit(pc, "Lines + overlay", static_cast<float>(static_cast<double>(now - passStart) * 1e-6));
        passStart = now;
        pc = cmd;
    }

    // --- Present ---
    if (!offscreen && haveSwapchain) {
        SDL_GPUBlitInfo blit{};
        blit.source.texture = m_ldr.texture;
        blit.source.w = width;
        blit.source.h = height;
        blit.destination.texture = swapchain;
        blit.destination.w = swapWidth;
        blit.destination.h = swapHeight;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(cmd, &blit);
    }
    if (m_uiPass && haveSwapchain) m_uiPass(cmd, swapchain, swapWidth, swapHeight);

    // Advance temporal state.
    m_prevViewProj = m_viewProjNoJitter;
    m_historyIndex ^= 1u;
    m_exposureIndex ^= 1u;
    m_frameIndex++;
    m_sinceReset = m_resetHistory ? 1u : m_sinceReset + 1u;
    m_resetHistory = false;

    SD_PROFILE_SCOPE("Submit");
    if (timed) {
        m_gpuTimer->submit(cmd, "UI + present", static_cast<float>(static_cast<double>(SDL_GetTicksNS() - passStart) * 1e-6), true);
        return;
    }
    if (m_capturePaths.empty()) {
        if (!probeCapture) {
            SDL_SubmitGPUCommandBuffer(cmd);
            return;
        }
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        SDL_WaitForGPUFences(dev, true, &fence, 1);
        SDL_ReleaseGPUFence(dev, fence);
        finishProbeCapture();
        return;
    }

    // --- Optional capture to PNG ---
    SDL_GPUTransferBufferCreateInfo dl{};
    dl.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    dl.size = width * height * 4;
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(dev, &dl);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion region{};
    region.texture = m_ldr.texture;
    region.w = width;
    region.h = height;
    region.d = 1;
    SDL_GPUTextureTransferInfo dst{};
    dst.transfer_buffer = download;
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    SDL_WaitForGPUFences(dev, true, &fence, 1);
    SDL_ReleaseGPUFence(dev, fence);
    if (probeCapture) finishProbeCapture();
    writeCapture(download, width, height);
    SDL_ReleaseGPUTransferBuffer(dev, download);
}

void Renderer::writeCapture(SDL_GPUTransferBuffer* download, u32 width, u32 height) {
    auto* pixels = static_cast<u8*>(SDL_MapGPUTransferBuffer(m_device.handle(), download, false));
    // Force opaque alpha so the image looks like the screen.
    for (u32 i = 0; i < width * height; ++i) pixels[i * 4 + 3] = 255;
    std::vector<u8> small;
    for (const CaptureRequest& request : m_capturePaths) {
        const std::string& path = request.path;
        if (path.empty()) continue; // asked for only so that a hidden window draws the frame
        const u8* image = pixels;
        u32 w = width, h = height;
        if (request.maxWidth > 0 && request.maxWidth < width) {
            // Box filter down to maxWidth (thumbnails for save games).
            const u32 f = (width + request.maxWidth - 1) / request.maxWidth;
            w = width / f;
            h = std::max(1u, height / f);
            small.assign(static_cast<size_t>(w) * h * 4, 0);
            for (u32 y = 0; y < h; ++y)
                for (u32 x = 0; x < w; ++x)
                    for (u32 c = 0; c < 4; ++c) {
                        u32 sum = 0;
                        for (u32 dy = 0; dy < f; ++dy)
                            for (u32 dx = 0; dx < f; ++dx)
                                sum += pixels[((static_cast<size_t>(y) * f + dy) * width + x * f + dx) * 4 + c];
                        small[(static_cast<size_t>(y) * w + x) * 4 + c] = static_cast<u8>(sum / (f * f));
                    }
            image = small.data();
        }
        if (stbi_write_png(path.c_str(), static_cast<int>(w), static_cast<int>(h), 4, image, static_cast<int>(w * 4))) {
            SD_INFO("Saved capture to {}", path);
        } else {
            SD_ERROR("Failed to write capture {}", path);
        }
    }
    SDL_UnmapGPUTransferBuffer(m_device.handle(), download);
    m_capturePaths.clear();
}

} // namespace sd
