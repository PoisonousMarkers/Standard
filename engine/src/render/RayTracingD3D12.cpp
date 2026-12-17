#include "render/RayTracing.h"
#include "rhi/D3D12Interop.h"

#if SD_D3D12_INTEROP && SD_HAVE_DXIL

#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Mesh.h"
#include "rhi/GpuDevice.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

namespace {

using Microsoft::WRL::ComPtr;

constexpr u32 kSlots = 4;                  // frames whose transient data is kept apart
constexpr u32 kDescriptorsPerSlot = 16384;
constexpr u32 kNone = ~0u;
constexpr u32 kSkyWidth = 256, kSkyHeight = 128;
constexpr u64 kEvictAfter = 120;           // frames a mesh's structures outlive its last use

// Mirrors RtInstance in shaders/rt_trace.comp.hlsl.
struct GpuInstance {
    vec4 normalMatrix[3];
    vec4 color;
    vec4 emissive;
    vec4 surface;
    u32 vertices, indices;
    u32 albedoMap, metalRoughMap, emissiveMap;
    u32 pad[3];
};
static_assert(sizeof(GpuInstance) == 128);

// Mirrors PassConstants in shaders/rt.hlsli.
struct PassConstants {
    u32 in[12];
    u32 out[8];
    float params[12];
};
static_assert(sizeof(PassConstants) == 32 * 4);

constexpr u64 alignUp(u64 v, u64 a) { return (v + a - 1) / a * a; }

class RayTracerD3D12 final : public RayTracer {
public:
    explicit RayTracerD3D12(GpuDevice& device) : m_gpu(device), m_sdl(device.handle()) {}

    ~RayTracerD3D12() override {
        SDL_WaitForGPUIdle(m_sdl);
        for (auto& [id, g] : m_meshes) SDL_ReleaseGPUBuffer(m_sdl, g.geometry);
        releaseTargets();
        if (m_skyMap) SDL_ReleaseGPUTexture(m_sdl, m_skyMap);
    }

    bool init() {
        m_device = static_cast<ID3D12Device*>(StandardD3D12_GetDevice(m_sdl));
        m_queue = static_cast<ID3D12CommandQueue*>(StandardD3D12_GetQueue(m_sdl));
        if (!m_device || !m_queue) return false;

        D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_6};
        D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
        if (FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof(model))) ||
            model.HighestShaderModel < D3D_SHADER_MODEL_6_6 ||
            FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options))) ||
            options.ResourceBindingTier < D3D12_RESOURCE_BINDING_TIER_3) {
            SD_WARN("Ray tracing and DLSS need shader model 6.6 and bindless resources, which this GPU lacks");
            return false;
        }
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5{};
        if (SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof(options5))))
            m_rayTracing = options5.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1 && SUCCEEDED(m_device->QueryInterface(IID_PPV_ARGS(&m_device5)));

        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heap.NumDescriptors = kSlots * kDescriptorsPerSlot;
        heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (failed(m_device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&m_heap)), "descriptor heap")) return false;
        m_descriptorSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        if (failed(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)), "fence")) return false;

        if (!loadPipeline("rt_motion", m_motionPso)) return false;
        if (m_rayTracing) {
            m_rayTracing = loadPipeline("rt_sky", m_skyPso) && loadPipeline("rt_skin", m_skinPso) &&
                           loadPipeline("rt_trace", m_tracePso) && loadPipeline("rt_composite", m_compositePso) &&
                           loadPipeline("rt_temporal", m_temporalPso) && loadPipeline("rt_atrous", m_atrousPso);
        }
        if (m_rayTracing) m_skyMap = makeTexture(kSkyWidth, kSkyHeight, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
        SD_INFO("Native Direct3D 12 passes ready (ray tracing {}, tier {}.{})", m_rayTracing ? "on" : "not supported",
                static_cast<int>(options5.RaytracingTier) / 10, static_cast<int>(options5.RaytracingTier) % 10);
        return true;
    }

    bool supportsRayTracing() const override { return m_rayTracing; }
    const RtGuides& guides() const override { return m_guides; }

    void beginFrame(u32 width, u32 height) override {
        // The frames before this one have been submitted: mark where they end on the queue.
        if (m_frame > 0) m_queue->Signal(m_fence.Get(), m_frame);
        ++m_frame;
        if (m_frame > kSlots && m_fence->GetCompletedValue() < m_frame - kSlots) {
            SD_PROFILE_SCOPE("Wait for the GPU (ray tracing)");
            m_fence->SetEventOnCompletion(m_frame - kSlots, nullptr); // null event: blocks
        }
        const u64 done = m_fence->GetCompletedValue();
        std::erase_if(m_retired, [&](const Retired& r) { return r.frame <= done; });

        m_slot = static_cast<u32>(m_frame % kSlots);
        m_upload[m_slot].used = 0;
        m_descriptors = 0;
        m_textureSrvs.clear();
        m_constants = 0;
        m_scratchUsed = 0;
        m_current ^= 1u;
        ensureTargets(width, height);

        for (auto it = m_meshes.begin(); it != m_meshes.end();) {
            if (it->second.lastUsed + kEvictAfter < m_frame) {
                retire(it->second.blas);
                SDL_ReleaseGPUBuffer(m_sdl, it->second.geometry);
                it = m_meshes.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = m_posed.begin(); it != m_posed.end();) {
            if (it->second.lastUsed + kEvictAfter < m_frame) {
                retire(it->second.vertices);
                retire(it->second.blas);
                it = m_posed.erase(it);
            } else {
                ++it;
            }
        }
    }

    void buildScene(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) override {
        SD_PROFILE_SCOPE("Ray tracing scene");
        if (!m_rayTracing) return;
        copyNewMeshes(cmd, frame.instances);
        if (!begin(cmd, frame)) return;

        // Static meshes: built once, from the copies in their resting state.
        bool built = false;
        for (const RtInstance& inst : frame.instances) {
            MeshGeometry* g = geometryOf(*inst.mesh);
            if (!g || g->blas) continue;
            const D3D12_GPU_VIRTUAL_ADDRESS at = native(g->geometry)->GetGPUVirtualAddress();
            buildBlas(g->blas, at, at + g->indexOffset, g->vertexCount, g->indexCount,
                      D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE);
            built = true;
        }

        // Skinned meshes: pose the vertices, then a fresh structure around them, every frame.
        struct Skinned {
            MeshGeometry* geometry;
            Posed* posed;
        };
        std::vector<Skinned> skinned;
        std::vector<Posed*> posedOf(frame.instances.size(), nullptr);
        D3D12_GPU_VIRTUAL_ADDRESS joints = 0;
        std::unordered_map<u64, u32> ordinals;
        for (size_t i = 0; i < frame.instances.size(); ++i) {
            const RtInstance& inst = frame.instances[i];
            if (inst.firstJoint == RtInstance::kNotSkinned || frame.joints.empty()) continue;
            MeshGeometry* g = geometryOf(*inst.mesh);
            if (!g || g->skinOffset == 0) continue;
            if (!joints) {
                const Upload u = upload(frame.joints.size_bytes(), 256);
                if (!u.cpu) break;
                std::memcpy(u.cpu, frame.joints.data(), frame.joints.size_bytes());
                joints = u.gpu;
                m_list->SetPipelineState(m_skinPso.Get());
                m_list->SetComputeRootShaderResourceView(3, joints);
            }
            Posed& p = m_posed[inst.mesh->id() * 4096 + ordinals[inst.mesh->id()]++];
            p.lastUsed = m_frame;
            if (!p.vertices) p.vertices = makeBuffer(static_cast<u64>(g->vertexCount) * sizeof(Vertex), D3D12_RESOURCE_STATE_COMMON);
            if (!p.vertices) continue;
            PassConstants pc{};
            ID3D12Resource* source = native(g->geometry);
            pc.in[0] = rawSrv(source, 0, g->vertexCount * static_cast<u32>(sizeof(Vertex)));
            pc.in[1] = rawSrv(source, g->skinOffset, g->vertexCount * static_cast<u32>(sizeof(SkinVertex)));
            pc.out[0] = rawUav(p.vertices.Get(), g->vertexCount * static_cast<u32>(sizeof(Vertex)));
            const u32 args[2] = {g->vertexCount, inst.firstJoint};
            std::memcpy(pc.params, args, sizeof(args));
            barrier(p.vertices.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            flushBarriers();
            dispatch(pc, (g->vertexCount + 63) / 64, 1);
            barrier(p.vertices.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            skinned.push_back({g, &p});
            posedOf[i] = &p;
        }
        flushBarriers();
        for (const Skinned& s : skinned) {
            buildBlas(s.posed->blas, s.posed->vertices->GetGPUVirtualAddress(),
                      native(s.geometry->geometry)->GetGPUVirtualAddress() + s.geometry->indexOffset, s.geometry->vertexCount,
                      s.geometry->indexCount, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD);
            built = true;
        }
        if (built) uavBarrier(nullptr);

        // The top level: where everything is this frame.
        std::vector<D3D12_RAYTRACING_INSTANCE_DESC> descs;
        std::vector<GpuInstance> data;
        descs.reserve(frame.instances.size());
        data.reserve(frame.instances.size());
        for (size_t i = 0; i < frame.instances.size(); ++i) {
            const RtInstance& inst = frame.instances[i];
            MeshGeometry* g = geometryOf(*inst.mesh);
            const Posed* posed = posedOf[i];
            ID3D12Resource* blas = posed ? posed->blas.Get() : (g ? g->blas.Get() : nullptr);
            if (!blas) continue;
            D3D12_RAYTRACING_INSTANCE_DESC d{};
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) d.Transform[r][c] = inst.model[c][r];
            d.InstanceID = static_cast<UINT>(data.size()) & 0xffffffu;
            d.InstanceMask = (inst.castShadows ? 3u : 1u) | (inst.ground ? 4u : 0u); // MASK_* in rt_trace.comp.hlsl
            // Shadow rays go on through glass, losing some light on the way (occlusion in rt_trace.comp.hlsl).
            d.Flags = D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE |
                      (inst.ior > 0.0f ? D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_NON_OPAQUE : D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_OPAQUE);
            d.AccelerationStructure = blas->GetGPUVirtualAddress();
            descs.push_back(d);

            GpuInstance gi{};
            for (int r = 0; r < 3; ++r) gi.normalMatrix[r] = vec4(inst.normalMatrix[0][r], inst.normalMatrix[1][r], inst.normalMatrix[2][r], 0.0f);
            gi.color = inst.color;
            gi.emissive = inst.emissive;
            gi.surface = vec4(inst.metallic, inst.roughness, inst.ior, std::max(inst.tintDistance, 1e-4f));
            if (posed) gi.vertices = rawSrv(posed->vertices.Get(), 0, g->vertexCount * static_cast<u32>(sizeof(Vertex)));
            else gi.vertices = meshSrv(*g, g->vertexSrv, 0, g->vertexCount * static_cast<u32>(sizeof(Vertex)));
            gi.indices = meshSrv(*g, g->indexSrv, g->indexOffset, g->indexCount * 4);
            gi.albedoMap = inst.albedoMap ? textureSrv(inst.albedoMap) : kNone;
            gi.metalRoughMap = inst.metalRoughMap ? textureSrv(inst.metalRoughMap) : kNone;
            gi.emissiveMap = inst.emissiveMap ? textureSrv(inst.emissiveMap) : kNone;
            data.push_back(gi);
        }
        buildTlas(descs);
        const Upload u = upload(std::max<size_t>(data.size(), 1) * sizeof(GpuInstance), 256);
        if (u.cpu && !data.empty()) std::memcpy(u.cpu, data.data(), data.size() * sizeof(GpuInstance));
        m_instances = u.gpu;
        // Back to COMMON, from where the hit shading reads them without a barrier.
        for (const Skinned& s : skinned) barrier(s.posed->vertices.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
        end(cmd);
    }

    void trace(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) override {
        SD_PROFILE_SCOPE("Ray tracing");
        if (!m_rayTracing || !m_tlas || !m_instances) return;
        if (!begin(cmd, frame)) return;
        m_list->SetComputeRootShaderResourceView(2, m_tlas->GetGPUVirtualAddress());
        m_list->SetComputeRootShaderResourceView(3, m_instances);

        if (frame.sky) {
            PassConstants pc{};
            pc.out[0] = uav(m_skyMap);
            pc.params[0] = 1.0f / kSkyWidth;
            pc.params[1] = 1.0f / kSkyHeight;
            m_list->SetPipelineState(m_skyPso.Get());
            toWrite({m_skyMap});
            dispatch(pc, kSkyWidth / 8, kSkyHeight / 8);
            toRead({m_skyMap});
        }
        PassConstants pc{};
        gbuffer(pc, frame);
        pc.in[5] = textureSrv(m_skyMap);
        pc.out[0] = uav(m_diffuse);
        pc.out[1] = uav(m_specular);
        pc.params[0] = static_cast<float>(std::clamp(frame.samples, 1u, 16u));
        pc.params[1] = static_cast<float>(std::clamp(frame.bounces, 1u, 8u));
        pc.params[2] = 2.0f * std::tan(frame.fovY * 0.5f) / static_cast<float>(std::max(frame.height, 1u));
        pc.params[3] = frame.sky ? 1.0f : 0.0f;
        pc.params[4] = frame.maxRadiance;
        pc.params[5] = static_cast<float>(frame.frameIndex % 1048576);
        m_list->SetPipelineState(m_tracePso.Get());
        toWrite({m_diffuse, m_specular});
        dispatch(pc, (frame.width + 7) / 8, (frame.height + 7) / 8);
        toRead({m_diffuse, m_specular});
        end(cmd);
    }

    void resolve(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) override {
        SD_PROFILE_SCOPE("Denoise");
        if (!m_rayTracing || !begin(cmd, frame)) return;
        const u32 gx = (frame.width + 7) / 8, gy = (frame.height + 7) / 8;
        SDL_GPUTexture* diffuse = m_diffuse;
        SDL_GPUTexture* specular = m_specular;
        if (!frame.guides) {
            ensureDenoiser();
            History& now = m_history[m_current];
            History& old = m_history[m_current ^ 1u];
            PassConstants pc{};
            gbuffer(pc, frame);
            pc.in[6] = textureSrv(m_diffuse);
            pc.in[7] = textureSrv(m_specular);
            pc.in[8] = textureSrv(old.diffuse);
            pc.in[9] = textureSrv(old.specular);
            pc.in[10] = textureSrv(old.moments);
            pc.in[11] = textureSrv(old.surface);
            pc.out[0] = uav(now.diffuse);
            pc.out[1] = uav(now.specular);
            pc.out[2] = uav(now.moments);
            pc.out[3] = uav(now.surface);
            m_list->SetPipelineState(m_temporalPso.Get());
            toWrite({now.diffuse, now.specular, now.moments, now.surface});
            dispatch(pc, gx, gy);
            toRead({now.diffuse, now.specular, now.moments, now.surface});

            m_list->SetPipelineState(m_atrousPso.Get());
            diffuse = now.diffuse;
            specular = now.specular;
            for (u32 i = 0; i < 5; ++i) {
                SDL_GPUTexture* outD = m_blur[(i & 1u) * 2];
                SDL_GPUTexture* outS = m_blur[(i & 1u) * 2 + 1];
                PassConstants blur{};
                blur.in[0] = textureSrv(frame.depth);
                blur.in[1] = textureSrv(now.surface);
                blur.in[6] = textureSrv(diffuse);
                blur.in[7] = textureSrv(specular);
                blur.in[10] = textureSrv(now.moments);
                blur.out[0] = uav(outD);
                blur.out[1] = uav(outS);
                blur.params[0] = static_cast<float>(1u << i);
                toWrite({outD, outS});
                dispatch(blur, gx, gy);
                toRead({outD, outS});
                diffuse = outD;
                specular = outS;
            }
        }
        PassConstants pc{};
        gbuffer(pc, frame);
        pc.in[6] = textureSrv(diffuse);
        pc.in[7] = textureSrv(specular);
        pc.out[0] = uav(frame.color);
        pc.params[0] = frame.guides ? 1.0f : 0.0f;
        // The guides are written only when asked for, but every index has to be a real one.
        pc.out[1] = uav(m_guides.diffuseAlbedo);
        pc.out[2] = uav(m_guides.specularAlbedo);
        pc.out[3] = uav(m_guides.normalRoughness);
        pc.out[4] = uav(m_guides.hitDistance);
        m_list->SetPipelineState(m_compositePso.Get());
        toWrite({frame.color, m_guides.diffuseAlbedo, m_guides.specularAlbedo, m_guides.normalRoughness, m_guides.hitDistance});
        dispatch(pc, gx, gy);
        toRead({frame.color, m_guides.diffuseAlbedo, m_guides.specularAlbedo, m_guides.normalRoughness, m_guides.hitDistance});
        end(cmd);
    }

    void resolveMotion(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) override {
        if (!begin(cmd, frame)) return;
        PassConstants pc{};
        gbuffer(pc, frame);
        pc.out[0] = uav(m_guides.motion);
        m_list->SetPipelineState(m_motionPso.Get());
        toWrite({m_guides.motion});
        dispatch(pc, (frame.width + 7) / 8, (frame.height + 7) / 8);
        toRead({m_guides.motion});
        end(cmd);
    }

private:
    struct MeshGeometry {
        SDL_GPUBuffer* geometry = nullptr; // a copy of the mesh: vertices, indices, skin
        u32 vertexCount = 0, indexCount = 0;
        u32 indexOffset = 0, skinOffset = 0;
        ComPtr<ID3D12Resource> blas;
        u64 lastUsed = 0;
        u64 srvFrame = 0;
        u32 vertexSrv = kNone, indexSrv = kNone; // this frame's descriptors
    };
    struct Posed {
        ComPtr<ID3D12Resource> vertices, blas;
        u64 lastUsed = 0;
    };
    struct Upload {
        u8* cpu = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
    };
    struct UploadBuffer {
        ComPtr<ID3D12Resource> buffer;
        u8* mapped = nullptr;
        u64 size = 0, used = 0;
    };
    struct Retired {
        ComPtr<ID3D12Resource> resource;
        u64 frame;
    };
    struct History {
        SDL_GPUTexture* diffuse = nullptr;
        SDL_GPUTexture* specular = nullptr;
        SDL_GPUTexture* moments = nullptr;
        SDL_GPUTexture* surface = nullptr;
    };

    static bool failed(HRESULT hr, const char* what) {
        if (SUCCEEDED(hr)) return false;
        SD_ERROR("Direct3D 12: {} failed (0x{:08x})", what, static_cast<unsigned>(hr));
        return true;
    }

    bool loadPipeline(const char* name, ComPtr<ID3D12PipelineState>& pso) {
        const std::string file = assets::baseDir() + "shaders/" + name + ".comp.dxil";
        auto code = assets::readFileBytes(file);
        if (!code) {
            SD_WARN("Shader not found: {}", file);
            return false;
        }
        // Every shader carries the same root signature (RT_ROOT in shaders/rt.hlsli).
        if (!m_rootSignature && failed(m_device->CreateRootSignature(0, code->data(), code->size(), IID_PPV_ARGS(&m_rootSignature)), "root signature"))
            return false;
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = m_rootSignature.Get();
        desc.CS = {code->data(), code->size()};
        return !failed(m_device->CreateComputePipelineState(&desc, IID_PPV_ARGS(&pso)), name);
    }

    // --- Recording ---
    bool begin(SDL_GPUCommandBuffer* cmd, const RtFrame& frame) {
        m_cmd = cmd;
        auto* base = static_cast<ID3D12GraphicsCommandList*>(StandardD3D12_GetCommandList(cmd));
        if (failed(base->QueryInterface(IID_PPV_ARGS(m_list.ReleaseAndGetAddressOf())), "command list")) return false;
        if (!m_constants) {
            const Upload u = upload(2048, 256);
            if (!u.cpu) return false;
            std::memcpy(u.cpu, frame.constants, std::min<size_t>(frame.constantsSize, 2048));
            m_constants = u.gpu;
        }
        ID3D12DescriptorHeap* heaps[] = {m_heap.Get()};
        m_list->SetDescriptorHeaps(1, heaps);
        m_list->SetComputeRootSignature(m_rootSignature.Get());
        m_list->SetComputeRootConstantBufferView(1, m_constants);
        return true;
    }
    void end(SDL_GPUCommandBuffer* cmd) {
        flushBarriers();
        StandardD3D12_RestoreHeaps(cmd);
        m_list.Reset();
        m_cmd = nullptr;
    }
    void dispatch(const PassConstants& pc, u32 x, u32 y) {
        m_list->SetComputeRoot32BitConstants(0, sizeof(pc) / 4, &pc, 0);
        m_list->Dispatch(x, y, 1);
    }
    void gbuffer(PassConstants& pc, const RtFrame& f) {
        pc.in[0] = textureSrv(f.depth);
        pc.in[1] = textureSrv(f.normals);
        pc.in[2] = textureSrv(f.albedo);
        pc.in[3] = textureSrv(f.emissive);
        pc.in[4] = textureSrv(f.motion);
    }
    ID3D12Resource* native(SDL_GPUTexture* t) { return static_cast<ID3D12Resource*>(StandardD3D12_GetTexture(m_cmd, t)); }
    ID3D12Resource* native(SDL_GPUBuffer* b) { return static_cast<ID3D12Resource*>(StandardD3D12_GetBuffer(m_cmd, b)); }

    void barrier(ID3D12Resource* r, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
        m_barriers.push_back(b);
    }
    void flushBarriers() {
        if (!m_barriers.empty()) m_list->ResourceBarrier(static_cast<UINT>(m_barriers.size()), m_barriers.data());
        m_barriers.clear();
    }
    void uavBarrier(ID3D12Resource* r) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        b.UAV.pResource = r;
        m_list->ResourceBarrier(1, &b);
    }
    void toWrite(std::initializer_list<SDL_GPUTexture*> textures) {
        for (SDL_GPUTexture* t : textures) barrier(native(t), D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        flushBarriers();
    }
    void toRead(std::initializer_list<SDL_GPUTexture*> textures) {
        for (SDL_GPUTexture* t : textures) barrier(native(t), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        flushBarriers();
    }

    // --- Descriptors: written fresh every frame into the slot's part of the heap ---
    u32 allocDescriptor(D3D12_CPU_DESCRIPTOR_HANDLE& at) {
        // Out of room (thousands of different textures): share the last one rather than overrun.
        const u32 i = std::min(m_descriptors++, kDescriptorsPerSlot - 1) + m_slot * kDescriptorsPerSlot;
        at = m_heap->GetCPUDescriptorHandleForHeapStart();
        at.ptr += static_cast<SIZE_T>(i) * m_descriptorSize;
        return i;
    }
    u32 textureSrv(SDL_GPUTexture* t) {
        ID3D12Resource* r = native(t); // also keeps it alive for this command buffer
        if (auto it = m_textureSrvs.find(r); it != m_textureSrvs.end()) return it->second;
        D3D12_CPU_DESCRIPTOR_HANDLE at;
        const u32 i = allocDescriptor(at);
        m_device->CreateShaderResourceView(r, nullptr, at);
        m_textureSrvs[r] = i;
        return i;
    }
    u32 uav(SDL_GPUTexture* t) {
        D3D12_CPU_DESCRIPTOR_HANDLE at;
        const u32 i = allocDescriptor(at);
        m_device->CreateUnorderedAccessView(native(t), nullptr, nullptr, at);
        return i;
    }
    u32 rawSrv(ID3D12Resource* r, u32 offset, u32 bytes) {
        D3D12_CPU_DESCRIPTOR_HANDLE at;
        const u32 i = allocDescriptor(at);
        D3D12_SHADER_RESOURCE_VIEW_DESC d{};
        d.Format = DXGI_FORMAT_R32_TYPELESS;
        d.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
        d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        d.Buffer.FirstElement = offset / 4;
        d.Buffer.NumElements = bytes / 4;
        d.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
        m_device->CreateShaderResourceView(r, &d, at);
        return i;
    }
    u32 rawUav(ID3D12Resource* r, u32 bytes) {
        D3D12_CPU_DESCRIPTOR_HANDLE at;
        const u32 i = allocDescriptor(at);
        D3D12_UNORDERED_ACCESS_VIEW_DESC d{};
        d.Format = DXGI_FORMAT_R32_TYPELESS;
        d.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        d.Buffer.NumElements = bytes / 4;
        d.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        m_device->CreateUnorderedAccessView(r, nullptr, &d, at);
        return i;
    }
    // Descriptors of a mesh's buffer, shared by its instances.
    u32 meshSrv(MeshGeometry& g, u32& cached, u32 offset, u32 bytes) {
        if (g.srvFrame != m_frame) {
            g.srvFrame = m_frame;
            g.vertexSrv = g.indexSrv = kNone;
        }
        if (cached == kNone) cached = rawSrv(native(g.geometry), offset, bytes);
        return cached;
    }

    // --- Memory ---
    ComPtr<ID3D12Resource> makeBuffer(u64 size, D3D12_RESOURCE_STATES state, D3D12_HEAP_TYPE type = D3D12_HEAP_TYPE_DEFAULT) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = type;
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = std::max<u64>(size, 256);
        d.Height = d.DepthOrArraySize = d.MipLevels = 1;
        d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        d.Flags = type == D3D12_HEAP_TYPE_DEFAULT ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;
        ComPtr<ID3D12Resource> r;
        failed(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, state, nullptr, IID_PPV_ARGS(&r)), "buffer");
        return r;
    }
    void retire(ComPtr<ID3D12Resource>& r) {
        if (r) m_retired.push_back({std::move(r), m_frame});
        r = nullptr;
    }
    // CPU-written data for this frame.
    Upload upload(u64 size, u64 alignment) {
        UploadBuffer& b = m_upload[m_slot];
        u64 at = alignUp(b.used, alignment);
        if (!b.buffer || at + size > b.size) {
            retire(b.buffer);
            b.size = std::max<u64>(alignUp(size, 65536) * 2, std::max<u64>(b.size * 2, 1u << 20));
            b.buffer = makeBuffer(b.size, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_HEAP_TYPE_UPLOAD);
            b.mapped = nullptr;
            const D3D12_RANGE none{0, 0};
            if (!b.buffer || failed(b.buffer->Map(0, &none, reinterpret_cast<void**>(&b.mapped)), "map")) {
                b = {};
                return {};
            }
            at = 0;
        }
        b.used = at + size;
        return {b.mapped + at, b.buffer->GetGPUVirtualAddress() + at};
    }
    // Working memory for structure builds; builds in flight at once get separate parts.
    D3D12_GPU_VIRTUAL_ADDRESS scratch(u64 size) {
        size = alignUp(size, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT);
        if (size > m_scratchSize) {
            retire(m_scratch);
            m_scratchSize = std::max<u64>(alignUp(size, 65536), 4u << 20);
            m_scratch = makeBuffer(m_scratchSize, D3D12_RESOURCE_STATE_COMMON);
            m_scratchUsed = 0;
        } else if (m_scratchUsed + size > m_scratchSize) {
            uavBarrier(nullptr); // wait for the builds so far, then reuse their memory
            m_scratchUsed = 0;
        }
        const u64 at = m_scratchUsed;
        m_scratchUsed += size;
        return m_scratch ? m_scratch->GetGPUVirtualAddress() + at : 0;
    }

    // --- Acceleration structures ---
    MeshGeometry* geometryOf(const Mesh& mesh) {
        auto it = m_meshes.find(mesh.id());
        return it != m_meshes.end() ? &it->second : nullptr;
    }
    // SDL's vertex and index buffers rest in states shaders can't read: keep a copy that does.
    void copyNewMeshes(SDL_GPUCommandBuffer* cmd, std::span<const RtInstance> instances) {
        SDL_GPUCopyPass* copy = nullptr;
        for (const RtInstance& inst : instances) {
            const Mesh& mesh = *inst.mesh;
            if (auto it = m_meshes.find(mesh.id()); it != m_meshes.end()) {
                it->second.lastUsed = m_frame;
                continue;
            }
            if (mesh.indexCount() < 3 || mesh.vertexCount() == 0) continue;
            MeshGeometry g;
            g.vertexCount = mesh.vertexCount();
            g.indexCount = mesh.indexCount() / 3 * 3;
            const u32 vbytes = g.vertexCount * static_cast<u32>(sizeof(Vertex));
            const u32 ibytes = mesh.indexCount() * 4;
            const u32 sbytes = mesh.skinned() ? g.vertexCount * static_cast<u32>(sizeof(SkinVertex)) : 0;
            g.indexOffset = static_cast<u32>(alignUp(vbytes, 256));
            const u32 skinAt = static_cast<u32>(alignUp(g.indexOffset + static_cast<u64>(ibytes), 256));
            g.skinOffset = sbytes ? skinAt : 0;
            g.geometry = m_gpu.createBuffer(SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, skinAt + sbytes);
            if (!g.geometry) continue;
            g.lastUsed = m_frame;
            if (!copy) copy = SDL_BeginGPUCopyPass(cmd);
            auto copyTo = [&](SDL_GPUBuffer* from, u32 offset, u32 bytes) {
                const SDL_GPUBufferLocation src{from, 0}, dst{g.geometry, offset};
                SDL_CopyGPUBufferToBuffer(copy, &src, &dst, bytes, false);
            };
            copyTo(mesh.vertexBuffer(), 0, vbytes);
            copyTo(mesh.indexBuffer(), g.indexOffset, ibytes);
            if (sbytes) copyTo(mesh.skinBuffer(), g.skinOffset, sbytes);
            m_meshes[mesh.id()] = std::move(g);
        }
        if (copy) SDL_EndGPUCopyPass(copy);
    }

    void buildBlas(ComPtr<ID3D12Resource>& blas, D3D12_GPU_VIRTUAL_ADDRESS vertices, D3D12_GPU_VIRTUAL_ADDRESS indices,
                   u32 vertexCount, u32 indexCount, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS flags) {
        D3D12_RAYTRACING_GEOMETRY_DESC geometry{};
        geometry.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        geometry.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        geometry.Triangles.VertexBuffer = {vertices, sizeof(Vertex)};
        geometry.Triangles.VertexCount = vertexCount;
        geometry.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
        geometry.Triangles.IndexBuffer = indices;
        geometry.Triangles.IndexCount = indexCount;
        geometry.Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
        build.Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
        build.Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
        build.Inputs.Flags = flags;
        build.Inputs.NumDescs = 1;
        build.Inputs.pGeometryDescs = &geometry;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
        m_device5->GetRaytracingAccelerationStructurePrebuildInfo(&build.Inputs, &info);
        if (!blas) blas = makeBuffer(info.ResultDataMaxSizeInBytes, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        build.ScratchAccelerationStructureData = scratch(info.ScratchDataSizeInBytes);
        if (!blas || !build.ScratchAccelerationStructureData) return;
        build.DestAccelerationStructureData = blas->GetGPUVirtualAddress();
        m_list->BuildRaytracingAccelerationStructure(&build, 0, nullptr);
    }

    void buildTlas(const std::vector<D3D12_RAYTRACING_INSTANCE_DESC>& descs) {
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
        build.Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        build.Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
        build.Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
        build.Inputs.NumDescs = static_cast<UINT>(descs.size());
        if (!descs.empty()) {
            const u64 bytes = descs.size() * sizeof(D3D12_RAYTRACING_INSTANCE_DESC);
            const Upload u = upload(bytes, D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT);
            if (!u.cpu) return;
            std::memcpy(u.cpu, descs.data(), bytes);
            build.Inputs.InstanceDescs = u.gpu;
        }
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
        m_device5->GetRaytracingAccelerationStructurePrebuildInfo(&build.Inputs, &info);
        if (!m_tlas || info.ResultDataMaxSizeInBytes > m_tlasSize) {
            retire(m_tlas);
            m_tlasSize = alignUp(info.ResultDataMaxSizeInBytes * 3 / 2, 65536);
            m_tlas = makeBuffer(m_tlasSize, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        }
        build.ScratchAccelerationStructureData = scratch(info.ScratchDataSizeInBytes);
        if (!m_tlas || !build.ScratchAccelerationStructureData) return;
        build.DestAccelerationStructureData = m_tlas->GetGPUVirtualAddress();
        uavBarrier(m_tlas.Get()); // last frame may still be reading it
        m_list->BuildRaytracingAccelerationStructure(&build, 0, nullptr);
        uavBarrier(m_tlas.Get());
    }

    // --- Images ---
    SDL_GPUTexture* makeTexture(u32 w, u32 h, SDL_GPUTextureFormat format) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = format;
        // COLOR_TARGET only so it can be cleared.
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        SDL_GPUTexture* t = SDL_CreateGPUTexture(m_sdl, &info);
        if (!t) {
            SD_ERROR("Ray tracing target failed: {}", SDL_GetError());
            return nullptr;
        }
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_sdl);
        SDL_GPUColorTargetInfo clear{};
        clear.texture = t;
        clear.load_op = SDL_GPU_LOADOP_CLEAR;
        clear.store_op = SDL_GPU_STOREOP_STORE;
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &clear, 1, nullptr));
        SDL_SubmitGPUCommandBuffer(cmd);
        return t;
    }
    void ensureTargets(u32 w, u32 h) {
        if (w == m_width && h == m_height) return;
        releaseTargets();
        m_width = w;
        m_height = h;
        constexpr auto rgba16 = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        m_guides.motion = makeTexture(w, h, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT);
        if (!m_rayTracing) return;
        m_diffuse = makeTexture(w, h, rgba16);
        m_specular = makeTexture(w, h, rgba16);
        m_guides.diffuseAlbedo = makeTexture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
        m_guides.specularAlbedo = makeTexture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
        m_guides.normalRoughness = makeTexture(w, h, rgba16);
        m_guides.hitDistance = makeTexture(w, h, SDL_GPU_TEXTUREFORMAT_R16_FLOAT);
    }
    void ensureDenoiser() {
        if (m_blur[0]) return;
        constexpr auto rgba16 = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        for (History& h : m_history) {
            h.diffuse = makeTexture(m_width, m_height, rgba16);
            h.specular = makeTexture(m_width, m_height, rgba16);
            h.moments = makeTexture(m_width, m_height, SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT);
            h.surface = makeTexture(m_width, m_height, rgba16);
        }
        for (SDL_GPUTexture*& t : m_blur) t = makeTexture(m_width, m_height, rgba16);
    }
    void releaseTargets() { // SDL frees them once the frames in flight are done with them
        auto drop = [&](SDL_GPUTexture*& t) {
            if (t) SDL_ReleaseGPUTexture(m_sdl, t);
            t = nullptr;
        };
        drop(m_diffuse);
        drop(m_specular);
        drop(m_guides.motion);
        drop(m_guides.diffuseAlbedo);
        drop(m_guides.specularAlbedo);
        drop(m_guides.normalRoughness);
        drop(m_guides.hitDistance);
        for (History& h : m_history) {
            drop(h.diffuse);
            drop(h.specular);
            drop(h.moments);
            drop(h.surface);
        }
        for (SDL_GPUTexture*& t : m_blur) drop(t);
        m_width = m_height = 0;
    }

    GpuDevice& m_gpu;
    SDL_GPUDevice* m_sdl;
    ID3D12Device* m_device = nullptr; // SDL's
    ComPtr<ID3D12Device5> m_device5;
    ID3D12CommandQueue* m_queue = nullptr;
    bool m_rayTracing = false;
    ComPtr<ID3D12DescriptorHeap> m_heap;
    u32 m_descriptorSize = 0, m_descriptors = 0;
    std::unordered_map<ID3D12Resource*, u32> m_textureSrvs; // this frame's
    ComPtr<ID3D12RootSignature> m_rootSignature;
    ComPtr<ID3D12PipelineState> m_motionPso, m_skyPso, m_skinPso, m_tracePso, m_compositePso, m_temporalPso, m_atrousPso;

    ComPtr<ID3D12Fence> m_fence;
    u64 m_frame = 0;
    u32 m_slot = 0;
    std::array<UploadBuffer, kSlots> m_upload;
    std::vector<Retired> m_retired;

    std::unordered_map<u64, MeshGeometry> m_meshes; // by Mesh::id
    std::unordered_map<u64, Posed> m_posed;         // by mesh and which of its instances
    ComPtr<ID3D12Resource> m_tlas, m_scratch;
    u64 m_tlasSize = 0, m_scratchSize = 0, m_scratchUsed = 0;
    D3D12_GPU_VIRTUAL_ADDRESS m_instances = 0, m_constants = 0;

    // While recording.
    SDL_GPUCommandBuffer* m_cmd = nullptr;
    ComPtr<ID3D12GraphicsCommandList4> m_list;
    std::vector<D3D12_RESOURCE_BARRIER> m_barriers;

    u32 m_width = 0, m_height = 0, m_current = 0;
    SDL_GPUTexture* m_skyMap = nullptr;
    SDL_GPUTexture* m_diffuse = nullptr;  // traced light, surface colour divided out
    SDL_GPUTexture* m_specular = nullptr; // alpha: distance the reflection rays went
    RtGuides m_guides;
    History m_history[2];
    SDL_GPUTexture* m_blur[4] = {};
};

} // namespace

bool RayTracer::possible(GpuDevice& device) { return StandardD3D12_GetDevice(device.handle()) != nullptr; }

std::unique_ptr<RayTracer> RayTracer::create(GpuDevice& device) {
    if (!possible(device)) return nullptr;
    auto tracer = std::make_unique<RayTracerD3D12>(device);
    if (!tracer->init()) return nullptr;
    return tracer;
}

} // namespace sd

#else

namespace sd {
bool RayTracer::possible(GpuDevice&) { return false; }
std::unique_ptr<RayTracer> RayTracer::create(GpuDevice&) { return nullptr; }
} // namespace sd

#endif
