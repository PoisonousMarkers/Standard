// The Renderer's side of ray tracing (render/RayTracing.h) and DLSS (render/Dlss.h): what is on
// this frame, motion vectors, and handing the frame to them.
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Dlss.h"
#include "render/RayTracing.h"
#include "render/Renderer.h"
#include "render/TerrainRenderer.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sd {

namespace {
// A mesh that moved further than this in one frame was teleported, or is another one.
constexpr float kMaxStep = 5.0f;
constexpr size_t kMaxSearch = 256;

float distance2(const mat4& a, const mat4& b) {
    const vec3 d = vec3(a[3]) - vec3(b[3]);
    return glm::dot(d, d);
}
} // namespace

void Renderer::ensureNative(bool dlss) {
    if (!m_rayTracerTried) {
        m_rayTracerTried = true;
        if (m_gbufferPipeline && m_skinnedGbufferPipeline) m_rayTracer = RayTracer::create(m_device);
    }
    if (m_dlssFailed) m_dlss.reset();
    if (dlss && m_rayTracer && !m_dlssTried) {
        m_dlssTried = true;
        m_dlss = Dlss::create(m_device);
    }
}

bool Renderer::rayTracingSupported() {
    ensureNative(false);
    return m_rayTracer && m_rayTracer->supportsRayTracing();
}

bool Renderer::dlssSupported() {
    ensureNative(true);
    return m_dlss && m_dlss->superResolution();
}

// Turns what the settings ask for into what this frame can do.
void Renderer::resolveFeatures() {
    m_rtOn = m_dlssOn = m_rrOn = false;
    const bool normalView = m_settings.debugView == RenderSettings::Debug::None && !m_settings.wireframe;
    const bool wantDlss = m_settings.antiAliasing == AntiAliasing::DLSS;
    if (normalView && m_settings.rayTracing) {
        m_rtOn = rayTracingSupported();
        static bool warned = false;
        if (!m_rtOn && !warned) {
            SD_WARN("Ray tracing is not available here; drawing without it");
            warned = true;
        }
    }
    if (normalView && wantDlss) {
        ensureNative(true);
        if (m_dlss) {
            m_rrOn = m_rtOn && m_settings.rayReconstruction && m_dlss->rayReconstruction();
            m_dlssOn = m_rrOn || m_dlss->superResolution();
        }
        static bool warned = false;
        if (!m_dlssOn && !warned) {
            SD_WARN("DLSS is not available here; using TAA");
            warned = true;
        }
    }
    if (wantDlss && !m_dlssOn) m_settings.antiAliasing = AntiAliasing::TAA;
    if (m_rtOn) {
        // Traced instead.
        m_settings.ssao = false;
        m_settings.ssr = false;
    }
    m_gbufferOn = m_rtOn || m_dlssOn;
    m_moversOn = !m_gbufferOn && m_motionPipeline && m_skinnedMotionPipeline && (m_settings.motionBlur || m_settings.antiAliasing == AntiAliasing::TAA);
    m_stats.rayTracing = m_rtOn;
    m_stats.dlss = m_dlssOn;
    m_stats.rayReconstruction = m_rrOn;
}

ivec2 Renderer::internalSize(u32 width, u32 height) {
    if (m_dlssOn) return m_dlss->renderSize(m_settings.dlssMode, {static_cast<int>(width), static_cast<int>(height)}, m_rrOn);
    const float scale = std::clamp(m_settings.renderScale, 0.25f, 1.0f);
    return {std::max(1, static_cast<int>(static_cast<float>(width) * scale + 0.5f)),
            std::max(1, static_cast<int>(static_cast<float>(height) * scale + 0.5f))};
}

// DLSS wants textures as sharp as at the output resolution, or sharper: shift the mip level.
void Renderer::updateMaterialSampler() {
    const float bias = m_dlssOn && m_rw > 0 ? std::log2(static_cast<float>(m_rw) / static_cast<float>(m_width)) - 1.0f : 0.0f;
    if (m_sampler && std::abs(bias - m_samplerBias) < 0.01f) return;
    SDL_GPUSamplerCreateInfo sampler{};
    sampler.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.max_lod = 1000.0f;
    sampler.enable_anisotropy = true;
    sampler.max_anisotropy = 8.0f;
    sampler.mip_lod_bias = bias;
    SDL_GPUSampler* next = SDL_CreateGPUSampler(m_device.handle(), &sampler);
    if (!next) return;
    if (m_sampler) SDL_ReleaseGPUSampler(m_device.handle(), m_sampler);
    m_sampler = next;
    m_samplerBias = bias;
}

// Where every mesh was last frame. Meshes have no identity across frames, so they are matched
// by mesh: the n-th copy to last frame's n-th while their number stays the same, otherwise to
// the nearest one. Runs on the draw lists in submission order (before buildBatches sorts them).
void Renderer::trackMotion() {
    m_prevInstances.clear();
    if (!m_gbufferOn && !m_moversOn) {
        m_meshHistory.clear();
        m_prevJoints.clear();
        return;
    }
    SD_PROFILE_SCOPE("Motion tracking");
    m_prevInstances.resize(m_instances.size());
    std::unordered_map<u64, std::vector<MeshHistory>> now;
    now.reserve(m_meshHistory.size());
    for (const std::vector<DrawItem>* list : {&m_opaque, &m_transparent})
        for (const DrawItem& item : *list)
            if (m_gbufferOn || (list == &m_opaque && m_instances[item.instance].seam.w > 0.0f)) now[item.mesh->id()].push_back({m_instances[item.instance].model, item.firstJoint, item.instance});

    const u32 lastJoints = static_cast<u32>(m_prevJoints.size());
    for (const auto& [id, list] : now) {
        const std::vector<MeshHistory>* before = nullptr;
        if (auto it = m_meshHistory.find(id); it != m_meshHistory.end() && !m_resetHistory) before = &it->second;
        for (size_t i = 0; i < list.size(); ++i) {
            const MeshHistory& cur = list[i];
            const MeshHistory* match = nullptr;
            if (before && before->size() == list.size()) {
                match = &(*before)[i];
            } else if (before && before->size() <= kMaxSearch && list.size() <= kMaxSearch) {
                float best = 1.0f; // metres, squared
                for (const MeshHistory& b : *before)
                    if (const float d = distance2(b.model, cur.model); d < best) {
                        best = d;
                        match = &b;
                    }
            }
            if (match && distance2(match->model, cur.model) > kMaxStep * kMaxStep) match = nullptr;
            PrevInstance& out = m_prevInstances[cur.instance];
            out.model = match ? match->model : cur.model;
            out.joints = glm::uvec4(0);
            if (cur.firstJoint != kNotSkinned) // the buffer holds last frame's matrices, then this frame's
                out.joints.x = match && match->firstJoint != kNotSkinned ? match->firstJoint : lastJoints + cur.firstJoint;
        }
    }
    m_meshHistory = std::move(now);
}

// The previous transforms in draw order, and both frames' skin matrices.
void Renderer::uploadMotion(SDL_GPUCommandBuffer* cmd) {
    if (!m_gbufferOn && !m_moversOn) return;
    std::vector<PrevInstance> ordered;
    ordered.reserve(m_prevInstances.size());
    for (const std::vector<DrawItem>* list : {&m_opaque, &m_transparent}) // as buildBatches sorted them
        for (const DrawItem& item : *list) ordered.push_back(m_prevInstances[item.instance]);
    std::vector<mat4> joints = std::move(m_prevJoints);
    joints.insert(joints.end(), m_joints.begin(), m_joints.end());
    m_prevJoints = m_joints;

    const u32 instanceBytes = static_cast<u32>(ordered.size() * sizeof(PrevInstance));
    const u32 jointBytes = static_cast<u32>(joints.size() * sizeof(mat4));
    const u32 total = instanceBytes + jointBytes;
    if (total == 0) return;
    SDL_GPUDevice* dev = m_device.handle();
    if (instanceBytes) ensureBuffer(m_prevInstanceBuffer, m_prevInstanceCapacity, instanceBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    if (jointBytes) ensureBuffer(m_prevJointBuffer, m_prevJointCapacity, jointBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    if (total > m_motionUploadCapacity || !m_motionUpload) {
        if (m_motionUpload) SDL_ReleaseGPUTransferBuffer(dev, m_motionUpload);
        m_motionUploadCapacity = std::max<u32>(total * 2, 64 * 1024);
        SDL_GPUTransferBufferCreateInfo t{};
        t.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        t.size = m_motionUploadCapacity;
        m_motionUpload = SDL_CreateGPUTransferBuffer(dev, &t);
    }
    auto* mapped = static_cast<u8*>(SDL_MapGPUTransferBuffer(dev, m_motionUpload, true));
    if (!mapped) return;
    if (instanceBytes) std::memcpy(mapped, ordered.data(), instanceBytes);
    if (jointBytes) std::memcpy(mapped + instanceBytes, joints.data(), jointBytes);
    SDL_UnmapGPUTransferBuffer(dev, m_motionUpload);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (instanceBytes) {
        const SDL_GPUTransferBufferLocation src{m_motionUpload, 0};
        const SDL_GPUBufferRegion dst{m_prevInstanceBuffer, 0, instanceBytes};
        SDL_UploadToGPUBuffer(copy, &src, &dst, true);
    }
    if (jointBytes) {
        const SDL_GPUTransferBufferLocation src{m_motionUpload, instanceBytes};
        const SDL_GPUBufferRegion dst{m_prevJointBuffer, 0, jointBytes};
        SDL_UploadToGPUBuffer(copy, &src, &dst, true);
    }
    SDL_EndGPUCopyPass(copy);
}

RtFrame Renderer::makeRtFrame() const {
    RtFrame f;
    f.instances = m_rtInstances;
    f.joints = m_joints;
    f.constants = m_frameData;
    f.constantsSize = m_frameDataSize;
    f.width = m_rw;
    f.height = m_rh;
    f.depth = m_sceneDepth.texture;
    f.normals = m_normals.texture;
    f.albedo = m_gAlbedo.texture;
    f.emissive = m_gEmissive.texture;
    f.motion = m_gMotion.texture;
    f.color = m_hdr.texture;
    f.fovY = 2.0f * std::atan(1.0f / std::max(std::abs(m_proj[1][1]), 1e-3f));
    f.sky = skyVisible();
    f.samples = m_settings.rtSamples;
    f.bounces = m_settings.rtBounces;
    f.frameIndex = m_frameIndex;
    f.guides = m_rrOn;
    return f;
}

void Renderer::gatherRtInstances() {
    m_rtInstances.clear();
    m_rtInstances.reserve(m_opaque.size() + 4);
    for (const DrawItem& item : m_opaque) {
        if (item.shadowMaps == ShadowMaps::Proxy) continue;
        const InstanceData& d = m_instances[item.instance];
        RtInstance r;
        r.mesh = item.mesh;
        r.model = d.model;
        r.normalMatrix = d.normalMatrix;
        r.color = d.color;
        r.emissive = d.emissive;
        r.metallic = d.surface.x;
        r.roughness = d.surface.y;
        r.ior = item.ior;
        r.tintDistance = item.tintDistance;
        if (item.textures[0]) r.albedoMap = item.textures[0]->handle();
        if (item.textures[2]) r.metalRoughMap = item.textures[2]->handle();
        if (item.textures[4]) r.emissiveMap = item.textures[4]->handle();
        r.castShadows = item.castShadows;
        r.firstJoint = item.firstJoint != kNotSkinned && item.mesh->skinned() ? item.firstJoint : RtInstance::kNotSkinned;
        m_rtInstances.push_back(r);
    }
    m_terrain->addRtInstances(m_rtInstances);
}

// DLSS: render resolution -> output resolution. The fog composite (taa.frag.hlsl without its
// temporal part) has just been written to m_resolved.
void Renderer::passUpscale(SDL_GPUCommandBuffer* cmd) {
    const RtFrame rt = makeRtFrame();
    m_rayTracer->resolveMotion(cmd, rt);
    DlssFrame f;
    f.mode = m_settings.dlssMode;
    f.rayReconstruction = m_rrOn;
    f.renderSize = {static_cast<int>(m_rw), static_cast<int>(m_rh)};
    f.outputSize = {static_cast<int>(m_width), static_cast<int>(m_height)};
    f.color = m_resolved->texture;
    f.depth = m_sceneDepth.texture;
    f.output = m_upscaled.texture;
    f.guides = &m_rayTracer->guides();
    f.jitter = m_jitter * vec2(static_cast<float>(m_rw), static_cast<float>(m_rh));
    f.view = m_view;
    f.proj = m_proj;
    f.reset = m_resetHistory;
    f.frameTimeMs = m_deltaTime * 1000.0f;
    if (m_dlss->evaluate(cmd, f)) {
        m_resolved = &m_upscaled;
        return;
    }
    // Don't try again every frame; this one is shown without it.
    SD_ERROR("DLSS stopped working; using TAA from now on");
    m_dlssFailed = true;
}

} // namespace sd
