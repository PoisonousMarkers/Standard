// Baked lighting in the renderer: uploading baked reflection probes and the light probe
// volume, choosing each frame's local probes, and offline probe captures for bakes.
#include "core/Assert.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Renderer.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>

namespace sd {

namespace {

// Mirrors cbuffer LocalLightingFS in shaders/mesh.frag.hlsl.
struct LocalProbeGPU {
    vec4 position; // xyz capture point, w cube index in the array
    vec4 boxMin;   // xyz, w blend distance
    vec4 boxMax;   // xyz, w intensity (negative: no box projection)
};
struct LocalLightingFS {
    vec4 info;         // x probe count, y highest baked mip, z 1 = light volume on
    vec4 volumeMin;    // xyz, w blend distance
    vec4 volumeMax;    // xyz, w intensity
    vec4 volumeCounts; // xyz probes per axis
    LocalProbeGPU probes[Renderer::kMaxLocalProbes];
};
static_assert(sizeof(LocalLightingFS) <= 512);

bool contains(const vec3& lo, const vec3& hi, const vec3& p) {
    return p.x >= lo.x && p.y >= lo.y && p.z >= lo.z && p.x <= hi.x && p.y <= hi.y && p.z <= hi.z;
}

} // namespace

void Renderer::setBakedLighting(std::shared_ptr<const BakedLighting> baked) {
    if (baked == m_baked) return;
    m_baked = std::move(baked);
    m_bakedDirty = true;
}

void Renderer::addReflectionProbe(const LocalReflectionProbe& probe) {
    SD_ASSERT(m_inFrame, "addReflectionProbe outside beginFrame/endFrame");
    m_localProbes.push_back(probe);
}

void Renderer::addLightProbeVolume(const LocalLightVolume& volume) {
    SD_ASSERT(m_inFrame, "addLightProbeVolume outside beginFrame/endFrame");
    m_localVolume = volume;
}

bool Renderer::requestProbeCapture(const ProbeCaptureRequest& request) {
    if (m_captureRequest) return false;
    m_captureRequest = request;
    return true;
}

std::optional<ProbeCaptureResult> Renderer::takeProbeCapture() {
    std::optional<ProbeCaptureResult> r = std::move(m_captureResult);
    m_captureResult.reset();
    return r;
}

void Renderer::releaseBakedLighting() {
    releaseTarget(m_bakedProbes);
    releaseTarget(m_lightVolume);
    releaseTarget(m_captureRaw);
    releaseTarget(m_captureFiltered);
    releaseTarget(m_captureDepth);
    if (m_captureDownload) SDL_ReleaseGPUTransferBuffer(m_device.handle(), m_captureDownload);
    m_captureDownload = nullptr;
    m_bakedUploaded = nullptr;
    m_bakedDirty = true;
}

// Uploads the baked probes (one cube array) and the light volume (one 3D texture) when the
// baked lighting changed. Without any, tiny black placeholders keep the shader's slots bound.
void Renderer::ensureBakedLighting() {
    if (!m_bakedDirty && m_bakedProbes.texture && m_lightVolume.texture) return;
    SD_PROFILE_SCOPE("Upload baked lighting");
    SDL_GPUDevice* dev = m_device.handle();
    SDL_WaitForGPUIdle(dev);
    releaseTarget(m_bakedProbes);
    releaseTarget(m_lightVolume);
    m_bakedDirty = false;
    m_bakedUploaded = m_baked.get();

    const BakedLighting* baked = m_baked.get();
    std::vector<const BakedReflectionProbe*> probes;
    if (baked)
        for (const BakedReflectionProbe& p : baked->probes)
            if (p.valid() && p.size == baked->probes.front().size && p.mips == baked->probes.front().mips) probes.push_back(&p);
    // Cube arrays are limited by the layer count; 6 layers per probe.
    if (probes.size() > 64) probes.resize(64);
    const bool haveVolume = baked && baked->volume.valid();

    // --- Textures ---
    const u32 size = probes.empty() ? 4u : probes.front()->size;
    const u32 mips = probes.empty() ? 1u : probes.front()->mips;
    const u32 layers = 6u * static_cast<u32>(std::max<size_t>(probes.size(), 1));
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_CUBE_ARRAY;
    ci.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ci.width = ci.height = size;
    ci.layer_count_or_depth = layers;
    ci.num_levels = mips;
    m_bakedProbes.texture = SDL_CreateGPUTexture(dev, &ci);
    m_bakedProbes.width = m_bakedProbes.height = size;
    m_bakedProbes.format = ci.format;
    m_bakedProbeMips = mips;
    if (!m_bakedProbes.texture) SD_ERROR("Baked probe texture creation failed: {}", SDL_GetError());

    const ivec3 counts = haveVolume ? baked->volume.counts : ivec3(1);
    SDL_GPUTextureCreateInfo vi{};
    vi.type = SDL_GPU_TEXTURETYPE_3D;
    vi.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    vi.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    vi.width = static_cast<u32>(counts.x);
    vi.height = static_cast<u32>(counts.y);
    vi.layer_count_or_depth = static_cast<u32>(counts.z) * 7u;
    vi.num_levels = 1;
    m_lightVolume.texture = SDL_CreateGPUTexture(dev, &vi);
    m_lightVolume.width = vi.width;
    m_lightVolume.height = vi.height;
    m_lightVolume.format = vi.format;
    if (!m_lightVolume.texture) SD_ERROR("Light volume texture creation failed: {}", SDL_GetError());
    if (!m_bakedProbes.texture || !m_lightVolume.texture) return;

    // --- Data: the probes' texels, then the volume's SH packed into 7 slabs of RGBA ---
    std::vector<u16> volumeData(static_cast<size_t>(counts.x) * counts.y * counts.z * 7 * 4, 0);
    if (haveVolume) {
        const BakedLightVolume& v = baked->volume;
        for (int z = 0; z < counts.z; ++z)
            for (int y = 0; y < counts.y; ++y)
                for (int x = 0; x < counts.x; ++x) {
                    float f[28] = {};
                    const SH9& s = v.probes[v.index(x, y, z)];
                    for (size_t i = 0; i < 9; ++i)
                        for (int c = 0; c < 3; ++c) f[i * 3 + static_cast<size_t>(c)] = s.c[i][c];
                    for (int k = 0; k < 7; ++k) {
                        const size_t texel = ((static_cast<size_t>(k) * counts.z + z) * counts.y + y) * counts.x + x;
                        for (int c = 0; c < 4; ++c) volumeData[texel * 4 + static_cast<size_t>(c)] = floatToHalf(f[k * 4 + c]);
                    }
                }
    }
    size_t probeHalfs = 0;
    for (const BakedReflectionProbe* p : probes) probeHalfs += p->texels.size();
    const size_t bytes = (probeHalfs + volumeData.size()) * sizeof(u16);
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = static_cast<u32>(bytes);
    SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(dev, &ti);
    if (!upload) {
        SD_ERROR("Baked lighting upload buffer failed: {}", SDL_GetError());
        return;
    }
    auto* mapped = static_cast<u8*>(SDL_MapGPUTransferBuffer(dev, upload, false));
    size_t offset = 0;
    for (const BakedReflectionProbe* p : probes) {
        std::memcpy(mapped + offset, p->texels.data(), p->texels.size() * sizeof(u16));
        offset += p->texels.size() * sizeof(u16);
    }
    std::memcpy(mapped + offset, volumeData.data(), volumeData.size() * sizeof(u16));
    SDL_UnmapGPUTransferBuffer(dev, upload);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    if (probes.empty()) {
        for (u32 layer = 0; layer < 6; ++layer) {
            SDL_GPUColorTargetInfo c{};
            c.texture = m_bakedProbes.texture;
            c.layer_or_depth_plane = layer;
            c.load_op = SDL_GPU_LOADOP_CLEAR;
            c.store_op = SDL_GPU_STOREOP_STORE;
            c.clear_color = {0, 0, 0, 1};
            SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &c, 1, nullptr));
        }
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    u32 src = 0;
    for (size_t p = 0; p < probes.size(); ++p)
        for (u32 m = 0; m < mips; ++m) {
            const u32 s = std::max(1u, size >> m);
            for (u32 face = 0; face < 6; ++face) {
                SDL_GPUTextureTransferInfo from{};
                from.transfer_buffer = upload;
                from.offset = src;
                SDL_GPUTextureRegion to{};
                to.texture = m_bakedProbes.texture;
                to.mip_level = m;
                to.layer = static_cast<u32>(p) * 6u + face;
                to.w = to.h = s;
                to.d = 1;
                SDL_UploadToGPUTexture(copy, &from, &to, false);
                src += s * s * 4u * static_cast<u32>(sizeof(u16));
            }
        }
    SDL_GPUTextureTransferInfo from{};
    from.transfer_buffer = upload;
    from.offset = src;
    SDL_GPUTextureRegion to{};
    to.texture = m_lightVolume.texture;
    to.w = vi.width;
    to.h = vi.height;
    to.d = vi.layer_count_or_depth;
    SDL_UploadToGPUTexture(copy, &from, &to, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(dev, upload);
    if (!probes.empty() || haveVolume)
        SD_INFO("Baked lighting uploaded: {} reflection probes ({}px, {} mips){}", probes.size(), size, mips,
                haveVolume ? fmt::format(", light volume {}x{}x{}", counts.x, counts.y, counts.z) : std::string());
}

// This frame's local probes (at most kMaxLocalProbes, those nearest the camera) and light
// volume, packed for the lighting shader; each mesh instance gets the probe that holds its
// bounds centre (the smallest box wins) in InstanceData::wet.w (index + 1, 0 = none).
void Renderer::resolveLocalLighting() {
    LocalLightingFS fs{};
    const BakedLighting* baked = m_bakedUploaded == m_baked.get() ? m_baked.get() : nullptr;

    struct Chosen {
        const LocalReflectionProbe* probe;
        u32 slot;
        float distance;
    };
    std::vector<Chosen> chosen;
    if (baked && !m_localProbes.empty() && m_settings.reflectionProbe && m_env.reflections) {
        // Slots follow ensureBakedLighting's order: valid probes of the first probe's size.
        for (const LocalReflectionProbe& lp : m_localProbes) {
            u32 slot = 0;
            bool found = false;
            for (const BakedReflectionProbe& bp : baked->probes) {
                if (!bp.valid() || bp.size != baked->probes.front().size || bp.mips != baked->probes.front().mips) continue;
                if (bp.key == lp.key) {
                    found = true;
                    break;
                }
                ++slot;
            }
            if (!found || slot >= 64 || !glm::all(glm::greaterThan(lp.boxMax, lp.boxMin))) continue;
            const vec3 c = glm::clamp(m_camera.position, lp.boxMin, lp.boxMax);
            chosen.push_back({&lp, slot, glm::distance(c, m_camera.position)});
        }
        std::stable_sort(chosen.begin(), chosen.end(), [](const Chosen& a, const Chosen& b) { return a.distance < b.distance; });
        if (chosen.size() > kMaxLocalProbes) chosen.resize(kMaxLocalProbes);
    }
    for (size_t i = 0; i < chosen.size(); ++i) {
        const LocalReflectionProbe& lp = *chosen[i].probe;
        const BakedReflectionProbe* bp = baked->findProbe(lp.key);
        fs.probes[i].position = vec4(bp->position, static_cast<float>(chosen[i].slot));
        fs.probes[i].boxMin = vec4(lp.boxMin, std::max(lp.blendDistance, 0.0f));
        const float intensity = std::max(lp.intensity, 0.0f);
        fs.probes[i].boxMax = vec4(lp.boxMax, lp.boxProjection ? intensity : -std::max(intensity, 1e-6f));
    }
    fs.info = vec4(static_cast<float>(chosen.size()), static_cast<float>(m_bakedProbeMips > 0 ? m_bakedProbeMips - 1 : 0), 0.0f, 0.0f);
    m_stats.localProbes = static_cast<u32>(chosen.size());

    if (baked && m_localVolume && baked->volume.valid() && baked->volume.key == m_localVolume->key) {
        const BakedLightVolume& v = baked->volume;
        fs.info.z = 1.0f;
        fs.volumeMin = vec4(v.min, std::max(m_localVolume->blendDistance, 0.0f));
        fs.volumeMax = vec4(v.max, std::max(m_localVolume->intensity, 0.0f));
        fs.volumeCounts = vec4(static_cast<float>(v.counts.x), static_cast<float>(v.counts.y), static_cast<float>(v.counts.z), 0.0f);
        m_stats.lightVolume = true;
    }
    std::memcpy(m_localData, &fs, sizeof(fs));

    // Each instance's probe.
    if (chosen.empty()) return;
    for (size_t i = 0; i < m_instances.size(); ++i) {
        const vec3 c = m_instanceBounds[i].center();
        int best = -1;
        float bestVolume = std::numeric_limits<float>::max();
        for (size_t k = 0; k < chosen.size(); ++k) {
            const LocalReflectionProbe& lp = *chosen[k].probe;
            if (!contains(lp.boxMin, lp.boxMax, c)) continue;
            const vec3 e = lp.boxMax - lp.boxMin;
            const float volume = e.x * e.y * e.z;
            if (volume < bestVolume) {
                bestVolume = volume;
                best = static_cast<int>(k);
            }
        }
        m_instances[i].wet.w = static_cast<float>(best + 1);
        if (best >= 0) m_stats.probeInstances++;
    }
}

// The pending offline capture: six faces at the requested size, prefiltered, and a copy
// of every mip recorded for download (finishProbeCapture reads it after the frame).
bool Renderer::passProbeCapture(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque) {
    if (!m_captureRequest) return false;
    SD_PROFILE_SCOPE("Probe capture (bake)");
    const ProbeCaptureRequest req = *m_captureRequest;
    m_captureRequest.reset();
    SDL_GPUDevice* dev = m_device.handle();
    const u32 size = std::bit_floor(std::clamp(req.size, 16u, 512u));
    const u32 fullChain = static_cast<u32>(std::bit_width(size));
    const u32 mips = std::max(1u, std::min(fullChain, fullChain > 3 ? fullChain - 3 : 1u));
    if (size != m_captureRes || !m_captureRaw.texture) {
        SDL_WaitForGPUIdle(dev);
        releaseTarget(m_captureRaw);
        releaseTarget(m_captureFiltered);
        releaseTarget(m_captureDepth);
        auto makeCube = [&](u32 levels) {
            Target t;
            SDL_GPUTextureCreateInfo ci{};
            ci.type = SDL_GPU_TEXTURETYPE_CUBE;
            ci.format = m_hdrFormat;
            ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            ci.width = ci.height = size;
            ci.layer_count_or_depth = 6;
            ci.num_levels = levels;
            t.texture = SDL_CreateGPUTexture(dev, &ci);
            t.width = t.height = size;
            t.format = m_hdrFormat;
            return t;
        };
        m_captureRaw = makeCube(fullChain);
        m_captureFiltered = makeCube(mips);
        m_captureDepth = makeTarget(size, size, m_device.depthFormat(), SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
        m_captureRes = size;
        m_captureMips = mips;
    }
    if (!m_captureRaw.texture || !m_captureFiltered.texture || !m_captureDepth.texture || !m_probe.texture) {
        SD_ERROR("Probe capture: no render targets ({})", SDL_GetError());
        return false;
    }
    for (int face = 0; face < 6; ++face) renderProbeFace(cmd, opaque, m_captureRaw.texture, m_captureDepth.texture, face, req.position, size);
    prefilterProbe(cmd, m_captureRaw.texture, m_captureFiltered.texture, size, mips);
    m_stats.probeCaptures++;

    const u32 bytes = static_cast<u32>(BakedReflectionProbe::texelCount(size, mips) * sizeof(u16));
    if (m_captureDownload) SDL_ReleaseGPUTransferBuffer(dev, m_captureDownload);
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    ti.size = bytes;
    m_captureDownload = SDL_CreateGPUTransferBuffer(dev, &ti);
    if (!m_captureDownload) return false;
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    u32 offset = 0;
    for (u32 m = 0; m < mips; ++m) {
        const u32 s = std::max(1u, size >> m);
        for (u32 face = 0; face < 6; ++face) {
            SDL_GPUTextureRegion from{};
            from.texture = m_captureFiltered.texture;
            from.mip_level = m;
            from.layer = face;
            from.w = from.h = s;
            from.d = 1;
            SDL_GPUTextureTransferInfo to{};
            to.transfer_buffer = m_captureDownload;
            to.offset = offset;
            SDL_DownloadFromGPUTexture(copy, &from, &to);
            offset += s * s * 4u * static_cast<u32>(sizeof(u16));
        }
    }
    SDL_EndGPUCopyPass(copy);
    m_capturePosition = req.position;
    return true;
}

// After the frame's fence: the downloaded capture becomes takeProbeCapture()'s result.
void Renderer::finishProbeCapture() {
    if (!m_captureDownload) return;
    SDL_GPUDevice* dev = m_device.handle();
    ProbeCaptureResult r;
    r.position = m_capturePosition;
    r.size = m_captureRes;
    r.mips = m_captureMips;
    r.texels.resize(BakedReflectionProbe::texelCount(r.size, r.mips));
    if (const void* data = SDL_MapGPUTransferBuffer(dev, m_captureDownload, false)) {
        std::memcpy(r.texels.data(), data, r.texels.size() * sizeof(u16));
        SDL_UnmapGPUTransferBuffer(dev, m_captureDownload);
        m_captureResult = std::move(r);
    } else {
        SD_ERROR("Probe capture: download failed: {}", SDL_GetError());
    }
    SDL_ReleaseGPUTransferBuffer(dev, m_captureDownload);
    m_captureDownload = nullptr;
}

} // namespace sd
