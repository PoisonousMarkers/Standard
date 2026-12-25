// Baked lighting in the renderer: uploading baked reflection probes and the light probe
// volume, choosing each frame's local probes, and offline probe captures for bakes.
#include "core/Assert.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Renderer.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"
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
    vec4 center;   // xyz box centre, w blend distance
    vec4 extents;  // xyz half extents, w intensity (negative: no box projection)
    vec4 rotation; // box-to-world rotation (quaternion xyzw)
};
struct LightVolumeGPU {
    vec4 center;   // xyz box centre, w blend distance
    vec4 extents;  // xyz half extents, w intensity
    vec4 rotation; // box-to-world rotation (quaternion xyzw)
    vec4 grid;     // xyz probes per axis, w the volume's first z texel in the atlas
};
struct LocalLightingFS {
    vec4 info;  // x probe count, y highest baked mip, z volume count
    vec4 atlas; // xyz size of the light volume atlas in texels
    LocalProbeGPU probes[Renderer::kMaxLocalProbes];
    LightVolumeGPU volumes[Renderer::kMaxLightVolumes];
};

vec4 quatToVec4(const quat& q) { return vec4(q.x, q.y, q.z, q.w); }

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
    m_localVolumes.push_back(volume);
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

    // Light volumes: one 3D atlas, volumes stacked along z (each counts.z * 7 slabs deep).
    m_volumeSlots.assign(baked ? baked->volumes.size() : 0, ~0u);
    ivec3 atlas(1, 1, 0);
    std::vector<const BakedLightVolume*> volumes;
    if (baked)
        for (size_t i = 0; i < baked->volumes.size(); ++i) {
            const BakedLightVolume& v = baked->volumes[i];
            if (!v.valid()) continue;
            const int depth = v.counts.z * 7;
            if (atlas.z + depth > 2048) { // the smallest guaranteed 3D texture limit
                SD_WARN("Baked lighting: light volume {} doesn't fit in the atlas; skipped", v.key);
                continue;
            }
            m_volumeSlots[i] = static_cast<u32>(atlas.z);
            atlas = ivec3(std::max(atlas.x, v.counts.x), std::max(atlas.y, v.counts.y), atlas.z + depth);
            volumes.push_back(&v);
        }
    const bool haveVolume = !volumes.empty();
    atlas.z = std::max(atlas.z, 1);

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
    m_bakedProbes.texture = createGpuTexture(dev, &ci, true);
    m_bakedProbes.width = m_bakedProbes.height = size;
    m_bakedProbes.format = ci.format;
    m_bakedProbeMips = mips;
    if (!m_bakedProbes.texture) SD_ERROR("Baked probe texture creation failed: {}", SDL_GetError());

    SDL_GPUTextureCreateInfo vi{};
    vi.type = SDL_GPU_TEXTURETYPE_3D;
    vi.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    vi.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    vi.width = static_cast<u32>(atlas.x);
    vi.height = static_cast<u32>(atlas.y);
    vi.layer_count_or_depth = static_cast<u32>(atlas.z);
    vi.num_levels = 1;
    m_lightVolume.texture = createGpuTexture(dev, &vi, true);
    m_lightVolume.width = vi.width;
    m_lightVolume.height = vi.height;
    m_lightVolume.format = vi.format;
    m_lightVolumeDepth = vi.layer_count_or_depth;
    if (!m_lightVolume.texture) SD_ERROR("Light volume texture creation failed: {}", SDL_GetError());
    if (!m_bakedProbes.texture || !m_lightVolume.texture) return;

    // --- Data: the probes' texels, then the volumes' SH, 7 slabs of RGBA per volume ---
    std::vector<u16> volumeData(static_cast<size_t>(atlas.x) * atlas.y * atlas.z * 4, 0);
    for (size_t vi2 = 0; vi2 < volumes.size(); ++vi2) {
        const BakedLightVolume& v = *volumes[vi2];
        const size_t first = m_volumeSlots[static_cast<size_t>(&v - baked->volumes.data())];
        const ivec3 counts = v.counts;
        for (int z = 0; z < counts.z; ++z)
            for (int y = 0; y < counts.y; ++y)
                for (int x = 0; x < counts.x; ++x) {
                    float f[28] = {};
                    const SH9& sh = v.probes[v.index(x, y, z)];
                    for (size_t i = 0; i < 9; ++i)
                        for (int c = 0; c < 3; ++c) f[i * 3 + static_cast<size_t>(c)] = sh.c[i][c];
                    for (int k = 0; k < 7; ++k) {
                        const size_t zz = first + static_cast<size_t>(k) * static_cast<size_t>(counts.z) + static_cast<size_t>(z);
                        const size_t texel = (zz * static_cast<size_t>(atlas.y) + static_cast<size_t>(y)) * static_cast<size_t>(atlas.x) + static_cast<size_t>(x);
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
                haveVolume ? fmt::format(", {} light volumes (atlas {}x{}x{})", volumes.size(), atlas.x, atlas.y, atlas.z) : std::string());
}

// This frame's local probes (at most kMaxLocalProbes, those nearest the camera) and light
// volumes (at most kMaxLightVolumes, also the nearest), packed for the lighting shader. Each
// mesh instance gets, in InstanceData::wet.w, the probe whose box holds its bounds centre (the
// smallest box wins; index + 1, 0 = none) plus 16 x a bit mask of the volumes its bounds touch.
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
            if (!found || slot >= 64 || !lp.box.valid()) continue;
            chosen.push_back({&lp, slot, glm::distance(lp.box.closestPoint(m_camera.position), m_camera.position)});
        }
        std::stable_sort(chosen.begin(), chosen.end(), [](const Chosen& a, const Chosen& b) { return a.distance < b.distance; });
        if (chosen.size() > kMaxLocalProbes) chosen.resize(kMaxLocalProbes);
    }
    for (size_t i = 0; i < chosen.size(); ++i) {
        const LocalReflectionProbe& lp = *chosen[i].probe;
        const BakedReflectionProbe* bp = baked->findProbe(lp.key);
        fs.probes[i].position = vec4(bp->position, static_cast<float>(chosen[i].slot));
        fs.probes[i].center = vec4(lp.box.center, std::max(lp.blendDistance, 0.0f));
        const float intensity = std::max(lp.intensity, 0.0f);
        fs.probes[i].extents = vec4(lp.box.halfExtents, lp.boxProjection ? intensity : -std::max(intensity, 1e-6f));
        fs.probes[i].rotation = quatToVec4(glm::normalize(lp.box.rotation));
    }
    m_stats.localProbes = static_cast<u32>(chosen.size());

    // Light volumes: the baked box of each submitted volume, nearest first.
    struct ChosenVolume {
        const LocalLightVolume* local;
        const BakedLightVolume* baked;
        u32 firstZ;
        float distance;
    };
    std::vector<ChosenVolume> volumes;
    if (baked)
        for (const LocalLightVolume& lv : m_localVolumes) {
            for (size_t i = 0; i < baked->volumes.size() && i < m_volumeSlots.size(); ++i) {
                const BakedLightVolume& bv = baked->volumes[i];
                if (bv.key != lv.key || m_volumeSlots[i] == ~0u) continue;
                volumes.push_back({&lv, &bv, m_volumeSlots[i], glm::distance(bv.box.closestPoint(m_camera.position), m_camera.position)});
                break;
            }
        }
    std::stable_sort(volumes.begin(), volumes.end(), [](const ChosenVolume& a, const ChosenVolume& b) { return a.distance < b.distance; });
    if (volumes.size() > kMaxLightVolumes) volumes.resize(kMaxLightVolumes);
    for (size_t i = 0; i < volumes.size(); ++i) {
        const BakedLightVolume& v = *volumes[i].baked;
        LightVolumeGPU& g = fs.volumes[i];
        g.center = vec4(v.box.center, std::max(volumes[i].local->blendDistance, 0.0f));
        g.extents = vec4(v.box.halfExtents, std::max(volumes[i].local->intensity, 0.0f));
        g.rotation = quatToVec4(glm::normalize(v.box.rotation));
        g.grid = vec4(static_cast<float>(v.counts.x), static_cast<float>(v.counts.y), static_cast<float>(v.counts.z),
                      static_cast<float>(volumes[i].firstZ));
    }
    fs.info = vec4(static_cast<float>(chosen.size()), static_cast<float>(m_bakedProbeMips > 0 ? m_bakedProbeMips - 1 : 0),
                   static_cast<float>(volumes.size()), 0.0f);
    fs.atlas = vec4(static_cast<float>(std::max(m_lightVolume.width, 1u)), static_cast<float>(std::max(m_lightVolume.height, 1u)),
                    static_cast<float>(std::max(m_lightVolumeDepth, 1u)), 0.0f);
    m_stats.lightVolumes = static_cast<u32>(volumes.size());
    m_stats.lightVolume = !volumes.empty();
    static_assert(sizeof(LocalLightingFS) == sizeof(m_localData));
    std::memcpy(m_localData, &fs, sizeof(fs));

    // Each instance's probe and volumes.
    if (chosen.empty() && volumes.empty()) return;
    for (size_t i = 0; i < m_instances.size(); ++i) {
        const AABB& bounds = m_instanceBounds[i];
        const vec3 c = bounds.center();
        int best = -1;
        float bestVolume = std::numeric_limits<float>::max();
        for (size_t k = 0; k < chosen.size(); ++k) {
            const OrientedBox& box = chosen[k].probe->box;
            if (!box.contains(c)) continue;
            const float volume = box.volume();
            if (volume < bestVolume) {
                bestVolume = volume;
                best = static_cast<int>(k);
            }
        }
        u32 mask = 0;
        for (size_t k = 0; k < volumes.size(); ++k)
            if (volumes[k].baked->box.overlaps(bounds)) mask |= 1u << k;
        m_instances[i].wet.w = static_cast<float>(static_cast<u32>(best + 1) + 16u * mask);
        if (best >= 0) m_stats.probeInstances++;
        if (mask) m_stats.volumeInstances++;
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
            t.texture = createGpuTexture(dev, &ci, true);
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
    m_captureId = req.id;
    return true;
}

// After the frame's fence: the downloaded capture becomes takeProbeCapture()'s result.
void Renderer::finishProbeCapture() {
    if (!m_captureDownload) return;
    SDL_GPUDevice* dev = m_device.handle();
    ProbeCaptureResult r;
    r.position = m_capturePosition;
    r.id = m_captureId;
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
