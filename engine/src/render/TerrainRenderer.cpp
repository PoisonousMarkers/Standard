#include "render/TerrainRenderer.h"
#include "assets/Assets.h"
#include "assets/AsyncLoader.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Color.h"
#include "render/Model.h"
#include "render/RayTracing.h"
#include "rhi/GpuDevice.h"
#include "terrain/TerrainAssets.h"
#include "rhi/GpuMemory.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <optional>
#include <cmath>
#include <cstring>

namespace sd {

namespace {

constexpr int kPatch = TerrainData::kPatchQuads;
constexpr u32 kLayers = static_cast<u32>(TerrainData::kMaxLayers);

// Mirrors cbuffer TerrainVS in shaders/terrain.vert.hlsl.
struct TerrainVS {
    mat4 viewProj;
    vec4 origin;
    vec4 grid;
    vec4 chunk;
};

// Mirrors cbuffer TerrainFS in shaders/terrain_surface.hlsli.
struct TerrainFS {
    vec4 origin;
    vec4 grid;
    vec4 options;
    vec4 layerParams[kLayers];
    vec4 layerTint[kLayers];
};

// Mirrors cbuffer FoliageVS in shaders/foliage.vert.hlsl.
struct FoliageVS {
    mat4 viewProj;
    vec4 camera;
    vec4 fade;
    vec4 tint;
    vec4 wind;
    vec4 origin;
};

struct GrassInstance {
    vec4 positionScale;
    vec4 params;
};

std::array<vec4, 6> frustumPlanes(const mat4& m) {
    auto row = [&](int i) { return vec4(m[0][i], m[1][i], m[2][i], m[3][i]); };
    return {row(3) + row(0), row(3) - row(0), row(3) + row(1), row(3) - row(1), row(2), row(3) - row(2)};
}

bool boxInFrustum(const std::array<vec4, 6>& planes, const AABB& b) {
    for (const vec4& pl : planes) {
        const vec3 v{pl.x >= 0 ? b.max.x : b.min.x, pl.y >= 0 ? b.max.y : b.min.y, pl.z >= 0 ? b.max.z : b.min.z};
        if (pl.x * v.x + pl.y * v.y + pl.z * v.z + pl.w < 0.0f) return false;
    }
    return true;
}

float distanceToBox(const AABB& b, const vec3& p) { return glm::length(p - b.closestPoint(p)); }

float hashPosition(const vec3& p) {
    const float h = std::sin(p.x * 12.9898f + p.z * 78.233f) * 43758.5453f;
    return h - std::floor(h);
}

u32 mipLevels(u32 size) {
    u32 levels = 1;
    while (size > 1) {
        size >>= 1;
        ++levels;
    }
    return levels;
}

} // namespace

TerrainRenderer::TerrainRenderer(Renderer& renderer) : m_renderer(renderer), m_device(renderer.m_device.handle()) {
    GpuDevice& device = renderer.m_device;
    if (!SDL_GPUTextureSupportsFormat(m_device, SDL_GPU_TEXTUREFORMAT_R16_UNORM, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER))
        m_heightFormat = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;

    SDL_GPUShader* vs = device.loadShader({"terrain", SDL_GPU_SHADERSTAGE_VERTEX, 1, 1, 0, 0});
    SDL_GPUShader* litFS = device.loadShader({"terrain", SDL_GPU_SHADERSTAGE_FRAGMENT, 15, 3, 0, 0});
    SDL_GPUShader* prepassFS = device.loadShader({"terrain_prepass", SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 3, 0, 0});
    SDL_GPUShader* probeFS = device.loadShader({"terrain_probe", SDL_GPU_SHADERSTAGE_FRAGMENT, 10, 3, 0, 0});
    SDL_GPUShader* shadowFS = device.loadShader({"shadow", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1, 0, 0});
    SDL_GPUShader* sunFS = device.loadShader({"sun_shadow", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0, 0, 0});
    SDL_GPUShader* grassVS = device.loadShader({"foliage", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 1, 0});
    SDL_GPUShader* grassFS = device.loadShader({"foliage", SDL_GPU_SHADERSTAGE_FRAGMENT, 15, 2, 0, 0});
    SDL_GPUShader* grassPrepassFS = device.loadShader({"foliage_prepass", SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 0, 0, 0});
    SDL_GPUShader* all[] = {vs, litFS, prepassFS, probeFS, shadowFS, sunFS, grassVS, grassFS, grassPrepassFS};
    const bool ok = std::all_of(std::begin(all), std::end(all), [](SDL_GPUShader* s) { return s != nullptr; });
    if (!ok) SD_ERROR("Terrain shaders are missing: terrains will not be drawn");

    if (ok) {
        SDL_GPUVertexBufferDescription vb{};
        vb.slot = 0;
        vb.pitch = sizeof(vec2);
        vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        SDL_GPUVertexAttribute attr{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0};

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vs;
        info.vertex_input_state.vertex_buffer_descriptions = &vb;
        info.vertex_input_state.num_vertex_buffers = 1;
        info.vertex_input_state.vertex_attributes = &attr;
        info.vertex_input_state.num_vertex_attributes = 1;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.depth_stencil_state.enable_depth_test = true;
        info.target_info.depth_stencil_format = device.depthFormat();
        info.target_info.has_depth_stencil_target = true;

        // The same states as the mesh pipelines (Renderer::createPipelines), pass by pass.
        SDL_GPUColorTargetDescription prepassTargets[2]{};
        prepassTargets[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        prepassTargets[1].format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
        SDL_GPUColorTargetDescription hdrTarget{};
        hdrTarget.format = renderer.m_hdrFormat;
        hdrTarget.blend_state.enable_color_write_mask = true;
        hdrTarget.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
        SDL_GPUColorTargetDescription probeTarget{};
        probeTarget.format = renderer.m_hdrFormat;

        SDL_GPUGraphicsPipelineCreateInfo prepass = info;
        prepass.fragment_shader = prepassFS;
        prepass.depth_stencil_state.enable_depth_write = true;
        prepass.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        prepass.target_info.color_target_descriptions = prepassTargets;
        prepass.target_info.num_color_targets = 2;
        m_prepass = SDL_CreateGPUGraphicsPipeline(m_device, &prepass);

        SDL_GPUGraphicsPipelineCreateInfo lit = info;
        lit.fragment_shader = litFS;
        lit.depth_stencil_state.enable_depth_write = false;
        lit.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        lit.target_info.color_target_descriptions = &hdrTarget;
        lit.target_info.num_color_targets = 1;
        m_lit = SDL_CreateGPUGraphicsPipeline(m_device, &lit);

        if (renderer.supportsWireframe()) {
            SDL_GPUGraphicsPipelineCreateInfo wf = lit;
            wf.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_LINE;
            wf.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            wf.depth_stencil_state.enable_depth_test = false;
            m_wireframe = SDL_CreateGPUGraphicsPipeline(m_device, &wf);
        }

        SDL_GPUGraphicsPipelineCreateInfo shadow = info;
        shadow.fragment_shader = shadowFS;
        shadow.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        shadow.depth_stencil_state.enable_depth_write = true;
        shadow.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        shadow.target_info.num_color_targets = 0;
        shadow.target_info.color_target_descriptions = nullptr;
        shadow.target_info.depth_stencil_format = renderer.m_shadowFormat;
        m_pointShadow = SDL_CreateGPUGraphicsPipeline(m_device, &shadow);

        SDL_GPUGraphicsPipelineCreateInfo sun = shadow;
        sun.fragment_shader = sunFS;
        sun.rasterizer_state.enable_depth_bias = true;
        sun.rasterizer_state.depth_bias_slope_factor = 1.5f;
        sun.rasterizer_state.depth_bias_constant_factor = 0.0f;
        sun.rasterizer_state.enable_depth_clip = false;
        m_sunShadow = SDL_CreateGPUGraphicsPipeline(m_device, &sun);

        SDL_GPUGraphicsPipelineCreateInfo probe = info;
        probe.fragment_shader = probeFS;
        probe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        probe.depth_stencil_state.enable_depth_write = true;
        probe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        probe.target_info.color_target_descriptions = &probeTarget;
        probe.target_info.num_color_targets = 1;
        m_probe = SDL_CreateGPUGraphicsPipeline(m_device, &probe);

        // Grass: the mesh vertex layout, instanced from a storage buffer, both sides drawn.
        SDL_GPUVertexBufferDescription meshVB{};
        meshVB.slot = 0;
        meshVB.pitch = sizeof(Vertex);
        meshVB.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        SDL_GPUVertexAttribute meshAttrs[3]{};
        meshAttrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, position)};
        meshAttrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, normal)};
        meshAttrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, uv)};
        SDL_GPUGraphicsPipelineCreateInfo grass = prepass;
        grass.vertex_shader = grassVS;
        grass.fragment_shader = grassPrepassFS;
        grass.vertex_input_state.vertex_buffer_descriptions = &meshVB;
        grass.vertex_input_state.vertex_attributes = meshAttrs;
        grass.vertex_input_state.num_vertex_attributes = 3;
        grass.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        m_grassPrepass = SDL_CreateGPUGraphicsPipeline(m_device, &grass);

        // The prepass of ray tracing and DLSS (Renderer::createPipelines).
        if (RayTracer::possible(device)) {
            SDL_GPUShader* gbufferFS = device.loadShader({"terrain_gbuffer", SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 3, 0, 0});
            SDL_GPUShader* grassGbufferFS = device.loadShader({"foliage_gbuffer", SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 1, 0, 0});
            if (gbufferFS && grassGbufferFS) {
                SDL_GPUColorTargetDescription targets[5]{};
                for (int i = 0; i < 5; ++i) targets[i].format = Renderer::kGbufferFormats[i];
                SDL_GPUGraphicsPipelineCreateInfo gb = prepass;
                gb.fragment_shader = gbufferFS;
                gb.target_info.color_target_descriptions = targets;
                gb.target_info.num_color_targets = 5;
                m_gbuffer = SDL_CreateGPUGraphicsPipeline(m_device, &gb);
                gb = grass;
                gb.fragment_shader = grassGbufferFS;
                gb.target_info.color_target_descriptions = targets;
                gb.target_info.num_color_targets = 5;
                m_grassGbuffer = SDL_CreateGPUGraphicsPipeline(m_device, &gb);
                if (!m_gbuffer || !m_grassGbuffer) SD_WARN("Terrain G-buffer pipelines failed: {}", SDL_GetError());
            }
            if (gbufferFS) SDL_ReleaseGPUShader(m_device, gbufferFS);
            if (grassGbufferFS) SDL_ReleaseGPUShader(m_device, grassGbufferFS);
        }
        grass.fragment_shader = grassFS;
        grass.depth_stencil_state.enable_depth_write = false;
        grass.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        grass.target_info.color_target_descriptions = &hdrTarget;
        grass.target_info.num_color_targets = 1;
        m_grassLit = SDL_CreateGPUGraphicsPipeline(m_device, &grass);

        if (!m_prepass || !m_lit || !m_pointShadow || !m_sunShadow || !m_probe || !m_grassPrepass || !m_grassLit)
            SD_ERROR("Terrain pipelines failed: {}", SDL_GetError());
    }
    for (SDL_GPUShader* s : all)
        if (s) SDL_ReleaseGPUShader(m_device, s);

    // The shared patch: 33 x 33 grid positions, and one index list per combination of
    // stitched edges.
    std::vector<vec2> vertices;
    vertices.reserve(static_cast<size_t>(kPatch + 1) * static_cast<size_t>(kPatch + 1));
    for (int z = 0; z <= kPatch; ++z)
        for (int x = 0; x <= kPatch; ++x) vertices.emplace_back(static_cast<float>(x), static_cast<float>(z));
    m_patchVertices = device.createBuffer(SDL_GPU_BUFFERUSAGE_VERTEX, static_cast<u32>(vertices.size() * sizeof(vec2)));
    device.uploadBuffer(m_patchVertices, vertices.data(), static_cast<u32>(vertices.size() * sizeof(vec2)));
    std::vector<u16> indices;
    for (u32 mask = 0; mask < 16; ++mask) {
        const std::vector<u16> list = terrain::patchIndices(kPatch, static_cast<u8>(mask));
        m_indexFirst[mask] = static_cast<u32>(indices.size());
        m_indexCount[mask] = static_cast<u32>(list.size());
        indices.insert(indices.end(), list.begin(), list.end());
    }
    m_patchIndices = device.createBuffer(SDL_GPU_BUFFERUSAGE_INDEX, static_cast<u32>(indices.size() * sizeof(u16)));
    device.uploadBuffer(m_patchIndices, indices.data(), static_cast<u32>(indices.size() * sizeof(u16)));
}

TerrainRenderer::~TerrainRenderer() {
    for (auto& [key, gpu] : m_gpu) {
        (void)key;
        releaseGpu(*gpu);
    }
    m_gpu.clear();
    m_foliageMeshes.clear();
    m_grassMesh.reset();
    for (SDL_GPUGraphicsPipeline* p : {m_prepass, m_gbuffer, m_grassGbuffer, m_lit, m_wireframe, m_probe, m_sunShadow, m_pointShadow, m_grassPrepass, m_grassLit})
        if (p) SDL_ReleaseGPUGraphicsPipeline(m_device, p);
    if (m_patchVertices) releaseGpuBuffer(m_device, m_patchVertices);
    if (m_patchIndices) releaseGpuBuffer(m_device, m_patchIndices);
}

void TerrainRenderer::releaseGpu(Gpu& gpu) {
    for (SDL_GPUTexture* t : {gpu.height, gpu.splat[0], gpu.splat[1], gpu.albedo, gpu.normal})
        if (t) releaseGpuTexture(m_device, t);
    if (gpu.grass) releaseGpuBuffer(m_device, gpu.grass);
    gpu = Gpu{};
}

void TerrainRenderer::beginFrame() {
    m_draws.clear();
    // Terrains that are gone (scene closed, component removed) give their textures back.
    for (auto it = m_gpu.begin(); it != m_gpu.end();) {
        if (it->second->owner.expired()) {
            releaseGpu(*it->second);
            it = m_gpu.erase(it);
        } else {
            ++it;
        }
    }
}

TerrainRenderer::Gpu& TerrainRenderer::gpuFor(const std::shared_ptr<TerrainData>& data) {
    auto& slot = m_gpu[data.get()];
    if (!slot) {
        slot = std::make_unique<Gpu>();
        slot->owner = data;
        slot->id = ++m_nextGpuId;
    }
    return *slot;
}

void TerrainRenderer::submit(const Terrain& terrain, const vec3& origin) {
    if (!terrain.visible || !terrain.data || !m_lit) return;
    Draw d;
    d.data = terrain.data;
    d.settings = terrain;
    d.settings.navDirty.clear();
    d.origin = origin;
    m_draws.push_back(std::move(d));
    submitMeshFoliage(terrain, *terrain.data, origin);
}

const std::vector<TerrainRenderer::FoliagePart>& TerrainRenderer::foliageParts(const std::string& mesh) {
    if (auto it = m_foliageMeshes.find(mesh); it != m_foliageMeshes.end()) return it->second;
    std::vector<FoliagePart>& parts = m_foliageMeshes[mesh];
    if (mesh.rfind("builtin:", 0) == 0) {
        std::vector<terrain::FoliagePartData> data;
        if (terrain::builtinFoliageMesh(mesh.substr(8), data)) {
            for (const terrain::FoliagePartData& p : data) {
                FoliagePart part;
                part.mesh = m_renderer.createMesh(p.mesh);
                part.material.color = vec4(p.color, 1.0f);
                part.material.roughness = p.roughness;
                parts.push_back(std::move(part));
            }
        } else {
            SD_WARN("Terrain: unknown foliage mesh '{}'", mesh);
        }
    } else if (mesh.rfind("mesh:", 0) == 0) {
        if (MeshRef m = m_renderer.meshes().get(mesh.substr(5))) {
            FoliagePart part;
            part.mesh = std::move(m);
            parts.push_back(std::move(part));
        } else {
            SD_WARN("Terrain: no mesh named '{}' for foliage", mesh.substr(5));
        }
    } else if (!mesh.empty()) {
        if (Ref<Model> model = m_renderer.loadModel(mesh)) {
            for (const ModelPart& p : model->parts) {
                if (!p.mesh || p.mesh->skinned()) continue;
                parts.push_back({p.mesh, p.material, p.transform});
            }
        } else {
            SD_WARN("Terrain: could not load foliage model '{}'", mesh);
        }
    }
    return parts;
}

void TerrainRenderer::submitMeshFoliage(const Terrain& terrain, const TerrainData& data, const vec3& origin) {
    float reach = 0.0f;
    for (const FoliageLayer& l : terrain.foliage)
        if (!l.isGrass()) reach = std::max(reach, l.cullDistance);
    if (reach <= 0.0f || data.foliageCount() == 0) return;
    SD_PROFILE_SCOPE("Terrain foliage");
    const vec3 camera = m_renderer.camera().position - origin;
    const int n = data.foliageCellsPerSide();
    const vec2 cellSize = data.size() / static_cast<float>(n);
    const AABB bounds = data.bounds();
    // The parts of each mesh layer in reach, with materials of our own to tint for each plant.
    std::vector<std::optional<std::vector<FoliagePart>>> layerParts(terrain.foliage.size());
    for (int cz = 0; cz < n; ++cz)
        for (int cx = 0; cx < n; ++cx) {
            const std::vector<FoliageInstance>& cell = data.foliageCell(cz * n + cx);
            if (cell.empty()) continue;
            const AABB box{vec3(static_cast<float>(cx) * cellSize.x, bounds.min.y, static_cast<float>(cz) * cellSize.y),
                           vec3(static_cast<float>(cx + 1) * cellSize.x, bounds.max.y, static_cast<float>(cz + 1) * cellSize.y)};
            if (distanceToBox(box, camera) > reach) continue;
            for (const FoliageInstance& f : cell) {
                if (f.layer >= terrain.foliage.size()) continue;
                const FoliageLayer& layer = terrain.foliage[f.layer];
                if (layer.isGrass()) continue;
                const float dist = glm::length(f.position - camera);
                // Shrinks away over the last fifth of the distance instead of popping.
                const float fade = std::clamp((layer.cullDistance - dist) / std::max(layer.cullDistance * 0.2f, 1.0e-3f), 0.0f, 1.0f);
                if (fade <= 0.02f) continue;
                if (!layerParts[f.layer]) {
                    layerParts[f.layer] = foliageParts(layer.mesh);
                    for (FoliagePart& p : *layerParts[f.layer]) p.material.castShadows = layer.castShadows;
                }
                std::vector<FoliagePart>& parts = *layerParts[f.layer];
                if (parts.empty()) continue;
                mat4 m = glm::translate(mat4(1.0f), origin + f.position);
                m = glm::rotate(m, f.rotation, vec3(0.0f, 1.0f, 0.0f));
                m = glm::scale(m, vec3(f.scale * fade));
                const float shade = 1.0f - std::clamp(layer.colorVariation, 0.0f, 1.0f) * hashPosition(f.position);
                for (FoliagePart& part : parts) {
                    const vec4 color = part.material.color;
                    part.material.color = vec4(vec3(color) * layer.color * shade, 1.0f);
                    m_renderer.drawMesh(*part.mesh, m * part.transform, part.material);
                    part.material.color = color;
                }
            }
        }
}

void TerrainRenderer::uploadTexture(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture, u32 layer, u32 level, u32 x, u32 y, u32 w,
                                    u32 h, const void* pixels, u32 bytes) {
    if (!texture || bytes == 0) return;
    SDL_GPUTransferBufferCreateInfo tinfo{};
    tinfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tinfo.size = bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &tinfo);
    if (!transfer) return;
    std::memcpy(SDL_MapGPUTransferBuffer(m_device, transfer, false), pixels, bytes);
    SDL_UnmapGPUTransferBuffer(m_device, transfer);
    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = transfer;
    src.pixels_per_row = w;
    src.rows_per_layer = h;
    SDL_GPUTextureRegion dst{};
    dst.texture = texture;
    dst.mip_level = level;
    dst.layer = layer;
    dst.x = x;
    dst.y = y;
    dst.w = w;
    dst.h = h;
    dst.d = 1;
    SDL_UploadToGPUTexture(copy, &src, &dst, false);
    m_transfers.push_back(transfer);
}

void TerrainRenderer::createTextures(Gpu& gpu, const TerrainData& data) {
    for (SDL_GPUTexture** t : {&gpu.height, &gpu.splat[0], &gpu.splat[1]})
        if (*t) {
            releaseGpuTexture(m_device, *t);
            *t = nullptr;
        }
    const u32 res = static_cast<u32>(data.resolution());
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = res;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.format = m_heightFormat;
    gpu.height = createGpuTexture(m_device, &info);
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    gpu.splat[0] = createGpuTexture(m_device, &info);
    gpu.splat[1] = createGpuTexture(m_device, &info);
    if (!gpu.height || !gpu.splat[0] || !gpu.splat[1]) SD_ERROR("Terrain: texture creation failed: {}", SDL_GetError());
    gpu.resolution = data.resolution();
    gpu.layout = data.layoutRevision();
    gpu.heightRevision = gpu.splatRevision = 0; // everything is uploaded next
}

void TerrainRenderer::uploadHeights(SDL_GPUCopyPass* copy, Gpu& gpu, const TerrainData& data, const TerrainRect& rect) {
    if (rect.empty()) return;
    const std::span<const u16> raw = data.rawHeights();
    const size_t res = static_cast<size_t>(data.resolution());
    const u32 w = static_cast<u32>(rect.width()), h = static_cast<u32>(rect.depth());
    if (m_heightFormat == SDL_GPU_TEXTUREFORMAT_R16_UNORM) {
        std::vector<u16> pixels(rect.count());
        for (u32 z = 0; z < h; ++z)
            std::memcpy(&pixels[static_cast<size_t>(z) * w], &raw[(static_cast<size_t>(rect.z0) + z) * res + static_cast<size_t>(rect.x0)], w * sizeof(u16));
        uploadTexture(copy, gpu.height, 0, 0, static_cast<u32>(rect.x0), static_cast<u32>(rect.z0), w, h, pixels.data(),
                      static_cast<u32>(pixels.size() * sizeof(u16)));
    } else {
        std::vector<float> pixels(rect.count());
        for (u32 z = 0; z < h; ++z)
            for (u32 x = 0; x < w; ++x)
                pixels[static_cast<size_t>(z) * w + x] =
                    static_cast<float>(raw[(static_cast<size_t>(rect.z0) + z) * res + static_cast<size_t>(rect.x0) + x]) / 65535.0f;
        uploadTexture(copy, gpu.height, 0, 0, static_cast<u32>(rect.x0), static_cast<u32>(rect.z0), w, h, pixels.data(),
                      static_cast<u32>(pixels.size() * sizeof(float)));
    }
}

void TerrainRenderer::uploadSplat(SDL_GPUCopyPass* copy, Gpu& gpu, const TerrainData& data, const TerrainRect& rect) {
    if (rect.empty()) return;
    const u32 w = static_cast<u32>(rect.width()), h = static_cast<u32>(rect.depth());
    std::vector<u8> pixels[2];
    pixels[0].resize(rect.count() * 4);
    pixels[1].resize(rect.count() * 4);
    for (int z = rect.z0; z < rect.z1; ++z)
        for (int x = rect.x0; x < rect.x1; ++x) {
            const u8* src = data.splat(x, z);
            const size_t i = (static_cast<size_t>(z - rect.z0) * w + static_cast<size_t>(x - rect.x0)) * 4;
            std::memcpy(&pixels[0][i], src, 4);
            std::memcpy(&pixels[1][i], src + 4, 4);
        }
    for (u32 k = 0; k < 2; ++k)
        uploadTexture(copy, gpu.splat[k], 0, 0, static_cast<u32>(rect.x0), static_cast<u32>(rect.z0), w, h, pixels[k].data(),
                      static_cast<u32>(pixels[k].size()));
}

void TerrainRenderer::buildLayers(SDL_GPUCopyPass* copy, Gpu& gpu, const Terrain& settings) {
    SD_PROFILE_SCOPE("Terrain layer textures");
    u32 size = 128;
    while (size < static_cast<u32>(std::clamp(settings.textureSize, 128, 2048))) size *= 2;
    for (SDL_GPUTexture** t : {&gpu.albedo, &gpu.normal})
        if (*t) {
            releaseGpuTexture(m_device, *t);
            *t = nullptr;
        }
    const u32 levels = mipLevels(size);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = size;
    info.layer_count_or_depth = kLayers;
    info.num_levels = levels;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
    gpu.albedo = createGpuTexture(m_device, &info);
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    gpu.normal = createGpuTexture(m_device, &info);
    if (!gpu.albedo || !gpu.normal) {
        SD_ERROR("Terrain: layer texture arrays failed: {}", SDL_GetError());
        return;
    }
    // Every layer's pictures with all their sizes, each on a worker: reading and shrinking them took most of a second.
    struct Pictures {
        std::vector<Image> albedo, normal; // the largest first
    };
    const auto solid = [size](u8 r, u8 g, u8 b, u8 a) {
        Image img;
        img.width = img.height = size;
        img.pixels.resize(static_cast<size_t>(size) * size * 4);
        for (size_t i = 0; i < img.pixels.size(); i += 4) {
            img.pixels[i] = r;
            img.pixels[i + 1] = g;
            img.pixels[i + 2] = b;
            img.pixels[i + 3] = a;
        }
        return img;
    };
    const auto fromFile = [size](const std::string& path, Image& out) {
        auto bytes = assets::readBytes(path);
        auto decoded = bytes ? Image::decode(bytes->data(), bytes->size()) : std::nullopt;
        if (!decoded) {
            SD_WARN("Terrain: could not load layer texture '{}'", path);
            return false;
        }
        out = terrain::resizeImage(*decoded, size, size);
        return true;
    };
    const auto chain = [levels](Image image) {
        std::vector<Image> out;
        out.push_back(std::move(image));
        while (out.size() < levels) out.push_back(terrain::halveImage(out.back()));
        return out;
    };
    const auto make = [=](const std::optional<TerrainLayer>& layer) {
        Image albedo, normal;
        bool haveAlbedo = false, haveNormal = false;
        if (layer) {
            Image builtinAlbedo, builtinNormal;
            auto builtin = [&](const std::string& path) {
                return path.rfind("builtin:", 0) == 0 && terrain::builtinLayerImages(path.substr(8), size, builtinAlbedo, builtinNormal);
            };
            if (layer->albedo.rfind("builtin:", 0) == 0) {
                if (builtin(layer->albedo)) {
                    albedo = builtinAlbedo;
                    haveAlbedo = true;
                } else {
                    SD_WARN("Terrain: unknown built-in layer '{}'", layer->albedo);
                }
            } else if (!layer->albedo.empty()) {
                haveAlbedo = fromFile(layer->albedo, albedo);
            }
            if (layer->normal.rfind("builtin:", 0) == 0) {
                if (layer->normal == layer->albedo && haveAlbedo) {
                    normal = std::move(builtinNormal);
                    haveNormal = true;
                } else if (builtin(layer->normal)) {
                    normal = std::move(builtinNormal);
                    haveNormal = true;
                }
            } else if (!layer->normal.empty()) {
                haveNormal = fromFile(layer->normal, normal);
            }
        }
        return Pictures{chain(haveAlbedo ? std::move(albedo) : solid(255, 255, 255, 128)), chain(haveNormal ? std::move(normal) : solid(128, 128, 255, 255))};
    };
    const auto made = std::make_shared<std::array<Pictures, kLayers>>();
    std::array<AheadJob, kLayers> jobs;
    for (u32 i = 0; i < kLayers; ++i)
        jobs[i].start(m_renderer.asyncLoader().jobSystem(), [made, make, i, layer = i < settings.layers.size() ? std::optional(settings.layers[i]) : std::nullopt] { (*made)[i] = make(layer); });
    // Every array layer gets something, so no sample ever reads undefined memory.
    for (u32 i = 0; i < kLayers; ++i) {
        jobs[i].finish();
        Pictures& p = (*made)[i];
        const auto upload = [&](SDL_GPUTexture* texture, const std::vector<Image>& levelsOf) {
            for (u32 level = 0; level < levels; ++level) {
                const Image& image = levelsOf[level];
                uploadTexture(copy, texture, i, level, 0, 0, image.width, image.height, image.pixels.data(), static_cast<u32>(image.pixels.size()));
            }
        };
        upload(gpu.albedo, p.albedo);
        upload(gpu.normal, p.normal);
        const std::vector<u8>& last = p.albedo.back().pixels; // the last level's texel
        gpu.layerMean[i] = color::toLinear(vec3(last[0], last[1], last[2]) / 255.0f);
        p = {};
    }
}

void TerrainRenderer::buildGrass(SDL_GPUCopyPass* copy, Gpu& gpu, const TerrainData& data, const Terrain& settings) {
    gpu.grassRanges.clear();
    gpu.haveGrass = false;
    std::vector<bool> isGrass(settings.foliage.size());
    bool any = false;
    for (size_t i = 0; i < settings.foliage.size(); ++i) any = (isGrass[i] = settings.foliage[i].isGrass()) || any;
    if (!any || data.foliageCount() == 0) return;
    SD_PROFILE_SCOPE("Terrain grass buffer");
    std::vector<GrassInstance> instances;
    const int n = data.foliageCellsPerSide();
    const vec2 cellSize = data.size() / static_cast<float>(n);
    for (int cell = 0; cell < n * n; ++cell) {
        const std::vector<FoliageInstance>& list = data.foliageCell(cell);
        if (list.empty()) continue;
        for (u32 layer = 0; layer < settings.foliage.size(); ++layer) {
            if (!isGrass[layer]) continue;
            GrassRange range;
            range.first = static_cast<u32>(instances.size());
            range.layer = layer;
            float lo = 1.0e30f, hi = -1.0e30f;
            for (const FoliageInstance& f : list) {
                if (f.layer != layer) continue;
                instances.push_back({vec4(f.position, f.scale), vec4(f.rotation, hashPosition(f.position), 0.0f, 0.0f)});
                lo = std::min(lo, f.position.y);
                hi = std::max(hi, f.position.y);
            }
            range.count = static_cast<u32>(instances.size()) - range.first;
            if (range.count == 0) continue;
            const float cx = static_cast<float>(cell % n), cz = static_cast<float>(cell / n);
            range.bounds = {vec3(cx * cellSize.x - 0.5f, lo, cz * cellSize.y - 0.5f),
                            vec3((cx + 1.0f) * cellSize.x + 0.5f, hi + 1.5f, (cz + 1.0f) * cellSize.y + 0.5f)};
            gpu.grassRanges.push_back(range);
        }
    }
    if (instances.empty()) return;
    const u32 bytes = static_cast<u32>(instances.size() * sizeof(GrassInstance));
    if (!gpu.grass || bytes > gpu.grassCapacity) {
        if (gpu.grass) releaseGpuBuffer(m_device, gpu.grass);
        gpu.grassCapacity = std::max<u32>(bytes + bytes / 2, 64 * 1024);
        gpu.grass = m_renderer.m_device.createBuffer(SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, gpu.grassCapacity);
    }
    if (!gpu.grass) return;
    SDL_GPUTransferBufferCreateInfo tinfo{};
    tinfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tinfo.size = bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &tinfo);
    if (!transfer) return;
    std::memcpy(SDL_MapGPUTransferBuffer(m_device, transfer, false), instances.data(), bytes);
    SDL_UnmapGPUTransferBuffer(m_device, transfer);
    SDL_GPUTransferBufferLocation src{transfer, 0};
    SDL_GPUBufferRegion dst{gpu.grass, 0, bytes};
    SDL_UploadToGPUBuffer(copy, &src, &dst, false);
    m_transfers.push_back(transfer);
    gpu.haveGrass = true;
    if (!m_grassMesh) m_grassMesh = m_renderer.createMesh(terrain::grassTuftMesh());
}

void TerrainRenderer::prepare(SDL_GPUCommandBuffer* cmd) {
    if (m_draws.empty()) return;
    SD_PROFILE_SCOPE("Terrain prepare");
    SDL_GPUCopyPass* copy = nullptr;
    auto copyPass = [&]() {
        if (!copy) copy = SDL_BeginGPUCopyPass(cmd);
        return copy;
    };
    for (Draw& d : m_draws) {
        const TerrainData& data = *d.data;
        Gpu& gpu = gpuFor(d.data);
        d.gpu = &gpu;
        if (!gpu.height || gpu.resolution != data.resolution() || gpu.layout != data.layoutRevision()) {
            const bool sameSize = gpu.height && gpu.resolution == data.resolution();
            if (!sameSize) createTextures(gpu, data);
            gpu.layout = data.layoutRevision();
            gpu.heightRevision = gpu.splatRevision = 0;
            gpu.foliageRevision = 0;
        }
        if (gpu.heightRevision != data.revision(TerrainChannel::Height)) {
            uploadHeights(copyPass(), gpu, data, gpu.heightRevision == 0 ? data.fullRect() : data.dirtySince(TerrainChannel::Height, gpu.heightRevision));
            gpu.heightRevision = data.revision(TerrainChannel::Height);
        }
        if (gpu.splatRevision != data.revision(TerrainChannel::Splat)) {
            uploadSplat(copyPass(), gpu, data, gpu.splatRevision == 0 ? data.fullRect() : data.dirtySince(TerrainChannel::Splat, gpu.splatRevision));
            gpu.splatRevision = data.revision(TerrainChannel::Splat);
        }
        std::string layerKey = std::to_string(d.settings.textureSize);
        for (const TerrainLayer& l : d.settings.layers) layerKey += "|" + l.albedo + "|" + l.normal;
        if (!gpu.albedo || layerKey != gpu.layerKey) {
            buildLayers(copyPass(), gpu, d.settings);
            gpu.layerKey = std::move(layerKey);
        }
        std::string grassKey;
        for (const FoliageLayer& l : d.settings.foliage) grassKey += l.isGrass() ? 'g' : 'm';
        if (gpu.foliageRevision != data.revision(TerrainChannel::Foliage) || grassKey != gpu.grassKey) {
            buildGrass(copyPass(), gpu, data, d.settings);
            gpu.foliageRevision = data.revision(TerrainChannel::Foliage);
            gpu.grassKey = std::move(grassKey);
        }
        terrain::selectChunks(data, m_renderer.m_camera.position - d.origin, d.settings.lodDistance, d.chunks);
    }
    if (copy) SDL_EndGPUCopyPass(copy);
    for (SDL_GPUTransferBuffer* t : m_transfers) SDL_ReleaseGPUTransferBuffer(m_device, t);
    m_transfers.clear();
}

TerrainRenderer::Ground TerrainRenderer::ground() const {
    if (m_draws.empty() || !m_draws.front().gpu || !m_draws.front().gpu->albedo) return {};
    const Draw& d = m_draws.front();
    const auto color = [&](size_t i) { return i < d.settings.layers.size() ? d.gpu->layerMean[i] * color::toLinear(d.settings.layers[i].color) : vec3(0.1f); };
    return {d.gpu->height, d.origin, d.data->heightScale(), 1.0f / static_cast<float>(d.data->resolution()), d.data->size(), color(0), color(1)};
}

bool TerrainRenderer::casterBounds(AABB& out) const {
    bool any = false;
    for (const Draw& d : m_draws) {
        if (!d.settings.castShadows) continue;
        AABB b = d.data->bounds();
        b.min += d.origin;
        b.max += d.origin;
        out = any ? AABB{glm::min(out.min, b.min), glm::max(out.max, b.max)} : b;
        any = true;
    }
    return any;
}

void TerrainRenderer::hashCasters(const vec3& position, float range, const std::function<void(const void*, size_t)>& hash) const {
    for (const Draw& d : m_draws) {
        if (!d.settings.castShadows || !d.gpu || !d.gpu->height || !d.gpu->albedo || !d.gpu->normal) continue; // as in draw()
        const TerrainData& data = *d.data;
        bool any = false;
        for (const TerrainChunk& c : d.chunks) { // their detail follows the camera
            AABB box = terrain::chunkBounds(data, c);
            box.min += d.origin;
            box.max += d.origin;
            if (distanceToBox(box, position) > range) continue;
            const i32 key[4] = {c.sampleX(), c.sampleZ(), c.step(), static_cast<i32>(c.stitch & 15u)};
            hash(key, sizeof(key));
            any = true;
        }
        if (!any) continue;
        const u64 revisions[2] = {data.layoutRevision(), data.revision(TerrainChannel::Height)};
        const float place[6] = {d.origin.x, d.origin.y, d.origin.z, data.cellSize().x, data.cellSize().y, data.heightScale()};
        hash(&d.gpu->id, sizeof(d.gpu->id));
        hash(revisions, sizeof(revisions));
        hash(place, sizeof(place));
    }
}

void TerrainRenderer::draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const PassInfo& info) {
    if (m_draws.empty() || !m_lit) return;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    switch (info.pass) {
    case Pass::Prepass: pipeline = m_prepass; break;
    case Pass::GBuffer: pipeline = m_gbuffer; break;
    case Pass::Lit: pipeline = info.wireframe && m_wireframe ? m_wireframe : m_lit; break;
    case Pass::Probe: pipeline = m_probe; break;
    case Pass::SunShadow: pipeline = m_sunShadow; break;
    case Pass::PointShadow: pipeline = m_pointShadow; break;
    }
    if (!pipeline) return;
    const bool shadowPass = info.pass == Pass::SunShadow || info.pass == Pass::PointShadow;
    const bool material = !shadowPass;
    const auto planes = frustumPlanes(info.viewProj);
    bool bound = false;
    for (const Draw& d : m_draws) {
        if (!d.gpu || !d.gpu->height || !d.gpu->albedo || !d.gpu->normal || d.chunks.empty()) continue;
        if (shadowPass && !d.settings.castShadows) continue;
        const TerrainData& data = *d.data;
        const Gpu& gpu = *d.gpu;
        if (!bound) {
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUBufferBinding vb{m_patchVertices, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
            SDL_GPUBufferBinding ib{m_patchIndices, 0};
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_16BIT);
            if (info.shared && info.sharedCount) SDL_BindGPUFragmentSamplers(pass, 5, info.shared, info.sharedCount);
            if (info.pass == Pass::PointShadow) SDL_PushGPUFragmentUniformData(cmd, 0, &info.light, sizeof(info.light));
            else if (info.frame && info.frameSize) SDL_PushGPUFragmentUniformData(cmd, 0, info.frame, info.frameSize);
            if (info.local && info.localSize) SDL_PushGPUFragmentUniformData(cmd, 1, info.local, info.localSize);
            bound = true;
        }
        SDL_GPUTextureSamplerBinding heightVS{gpu.height, m_renderer.m_pointClamp};
        SDL_BindGPUVertexSamplers(pass, 0, &heightVS, 1);
        const vec2 cell = data.cellSize();
        const float invRes = 1.0f / static_cast<float>(data.resolution());
        if (material) {
            SDL_GPUTextureSamplerBinding tex[5] = {{gpu.splat[0], m_renderer.m_linearClamp},
                                                   {gpu.splat[1], m_renderer.m_linearClamp},
                                                   {gpu.albedo, m_renderer.m_sampler},
                                                   {gpu.normal, m_renderer.m_sampler},
                                                   {gpu.height, m_renderer.m_linearClamp}};
            SDL_BindGPUFragmentSamplers(pass, 0, tex, 5);
            TerrainFS fs{};
            fs.origin = vec4(d.origin, data.heightScale());
            fs.grid = vec4(data.size(), invRes, static_cast<float>(std::min<size_t>(d.settings.layers.size(), kLayers)));
            fs.options = vec4(std::clamp(d.settings.triplanar, 0.0f, 1.0f), std::clamp(d.settings.antiTiling, 0.0f, 1.0f),
                              std::clamp(d.settings.macroVariation, 0.0f, 1.0f), 0.0f);
            for (u32 i = 0; i < kLayers && i < d.settings.layers.size(); ++i) {
                const TerrainLayer& l = d.settings.layers[i];
                fs.layerParams[i] = vec4(1.0f / std::max(l.tiling, 0.01f), std::clamp(l.roughness, 0.02f, 1.0f), l.normalStrength,
                                         std::clamp(l.heightBlend, 0.0f, 1.0f));
                fs.layerTint[i] = vec4(color::toLinear(l.color), 1.0f);
            }
            SDL_PushGPUFragmentUniformData(cmd, 2, &fs, sizeof(fs));
        }
        TerrainVS vs;
        vs.viewProj = info.viewProj;
        vs.origin = vec4(d.origin, data.heightScale());
        vs.grid = vec4(cell, invRes, 0.0f);
        for (const TerrainChunk& c : d.chunks) {
            AABB box = terrain::chunkBounds(data, c);
            box.min += d.origin;
            box.max += d.origin;
            if (!boxInFrustum(planes, box)) continue;
            if (info.pass == Pass::PointShadow && distanceToBox(box, vec3(info.light)) > info.light.w) continue;
            vs.chunk = vec4(static_cast<float>(c.sampleX()), static_cast<float>(c.sampleZ()), static_cast<float>(c.step()), 0.0f);
            SDL_PushGPUVertexUniformData(cmd, 0, &vs, sizeof(vs));
            const u32 mask = c.stitch & 15u;
            SDL_DrawGPUIndexedPrimitives(pass, m_indexCount[mask], 1, m_indexFirst[mask], 0, 0);
            m_renderer.m_stats.drawCalls++;
            m_renderer.m_stats.triangles += m_indexCount[mask] / 3;
            if (shadowPass) m_renderer.m_stats.shadowDraws++;
            else if (info.pass == Pass::Probe) m_renderer.m_stats.probeDraws++;
        }
    }
    if ((info.pass == Pass::Prepass || info.pass == Pass::GBuffer || info.pass == Pass::Lit) && !info.wireframe) drawGrass(pass, cmd, info);
}

void TerrainRenderer::addRtInstances(std::vector<RtInstance>& out) {
    constexpr int kMaxSide = 512; // quads
    for (const Draw& d : m_draws) {
        const TerrainData& data = *d.data;
        Gpu& gpu = gpuFor(d.data);
        if (!gpu.albedo) continue; // its first frame: prepare() loads the layers later in it
        std::string layers = gpu.layerKey;
        for (const TerrainLayer& l : d.settings.layers)
            layers += "|" + std::to_string(l.color.r) + "," + std::to_string(l.color.g) + "," + std::to_string(l.color.b);
        const int step = std::max(1, (data.resolution() - 1) / kMaxSide);
        const int side = (data.resolution() - 1) / step + 1; // samples
        const vec2 cell = data.cellSize() * static_cast<float>(step);
        const bool wait = data.editing() && gpu.rtMesh;
        if (!gpu.rtMesh || (!wait && (gpu.rtLayout != data.layoutRevision() || gpu.rtHeight != data.revision(TerrainChannel::Height)))) {
            SD_PROFILE_SCOPE("Terrain ray tracing mesh");
            MeshData mesh;
            mesh.vertices.reserve(static_cast<size_t>(side) * static_cast<size_t>(side));
            for (int z = 0; z < side; ++z)
                for (int x = 0; x < side; ++x) {
                    const vec2 p = vec2(static_cast<float>(x), static_cast<float>(z)) * cell;
                    mesh.vertices.push_back({vec3(p.x, data.sampleHeight(x * step, z * step), p.y), data.normal(p.x, p.y),
                                             (vec2(static_cast<float>(x), static_cast<float>(z)) + 0.5f) / static_cast<float>(side)});
                }
            // The diagonals of the drawn patches (terrain::patchIndices): fans around every second vertex.
            auto vertex = [&](int x, int z) { return static_cast<u32>(z * side + x); };
            mesh.indices.reserve(static_cast<size_t>(side) * static_cast<size_t>(side) * 6);
            for (int z = 0; z + 2 < side; z += 2)
                for (int x = 0; x + 2 < side; x += 2) {
                    const u32 ring[8] = {vertex(x, z),         vertex(x, z + 1),     vertex(x, z + 2), vertex(x + 1, z + 2),
                                         vertex(x + 2, z + 2), vertex(x + 2, z + 1), vertex(x + 2, z), vertex(x + 1, z)};
                    for (int i = 0; i < 8; ++i) mesh.indices.insert(mesh.indices.end(), {vertex(x + 1, z + 1), ring[i], ring[(i + 1) % 8]});
                }
            gpu.rtMesh = m_renderer.createMesh(mesh);
            gpu.rtLayout = data.layoutRevision();
            gpu.rtHeight = data.revision(TerrainChannel::Height);
        }
        if (!gpu.rtAlbedo || (!wait && (gpu.rtSplat != data.revision(TerrainChannel::Splat) || gpu.rtLayers != layers))) {
            SD_PROFILE_SCOPE("Terrain ray tracing colours");
            std::array<vec3, kLayers> colors{};
            for (u32 i = 0; i < kLayers; ++i)
                colors[i] = gpu.layerMean[i] * (i < d.settings.layers.size() ? color::toLinear(d.settings.layers[i].color) : vec3(1.0f));
            Image image;
            image.width = image.height = static_cast<u32>(side);
            image.pixels.resize(static_cast<size_t>(side) * static_cast<size_t>(side) * 4);
            for (int z = 0; z < side; ++z)
                for (int x = 0; x < side; ++x) {
                    const u8* w = data.splat(x * step, z * step);
                    vec3 c(0.0f);
                    for (u32 i = 0; i < kLayers; ++i) c += colors[i] * (static_cast<float>(w[i]) / 255.0f);
                    u8* texel = &image.pixels[(static_cast<size_t>(z) * static_cast<size_t>(side) + static_cast<size_t>(x)) * 4];
                    for (int k = 0; k < 3; ++k) {
                        const float l = std::clamp(c[k], 0.0f, 1.0f);
                        const float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
                        texel[k] = static_cast<u8>(s * 255.0f + 0.5f);
                    }
                    texel[3] = 255;
                }
            gpu.rtAlbedo = m_renderer.createTexture(image);
            gpu.rtSplat = data.revision(TerrainChannel::Splat);
            gpu.rtLayers = std::move(layers);
        }
        if (!gpu.rtMesh || !gpu.rtAlbedo) continue;
        RtInstance r;
        r.mesh = gpu.rtMesh.get();
        r.model = glm::translate(mat4(1.0f), d.origin);
        r.albedoMap = gpu.rtAlbedo->handle();
        r.roughness = 0.9f;
        r.ground = true;
        r.castShadows = d.settings.castShadows;
        out.push_back(r);
    }
}

void TerrainRenderer::drawGrass(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const PassInfo& info) {
    SDL_GPUGraphicsPipeline* pipeline = info.pass == Pass::Prepass ? m_grassPrepass : info.pass == Pass::GBuffer ? m_grassGbuffer : m_grassLit;
    if (!m_grassMesh || !pipeline) return;
    const auto planes = frustumPlanes(info.viewProj);
    bool bound = false;
    for (const Draw& d : m_draws) {
        if (!d.gpu || !d.gpu->haveGrass || !d.gpu->grass) continue;
        const Gpu& gpu = *d.gpu;
        bool storageBound = false;
        for (const GrassRange& range : gpu.grassRanges) {
            if (range.layer >= d.settings.foliage.size()) continue;
            const FoliageLayer& layer = d.settings.foliage[range.layer];
            AABB box = range.bounds;
            box.min += d.origin;
            box.max += d.origin;
            if (distanceToBox(box, info.viewPosition) > layer.cullDistance || !boxInFrustum(planes, box)) continue;
            if (!bound) {
                SDL_BindGPUGraphicsPipeline(pass, pipeline);
                const SDL_GPUTexture* white = m_renderer.m_white->handle();
                SDL_GPUTextureSamplerBinding tex[5];
                for (SDL_GPUTextureSamplerBinding& t : tex) t = {const_cast<SDL_GPUTexture*>(white), m_renderer.m_sampler};
                SDL_BindGPUFragmentSamplers(pass, 0, tex, 5);
                if (info.shared && info.sharedCount) SDL_BindGPUFragmentSamplers(pass, 5, info.shared, info.sharedCount);
                if (info.frame && info.frameSize) SDL_PushGPUFragmentUniformData(cmd, 0, info.frame, info.frameSize);
                if (info.local && info.localSize) SDL_PushGPUFragmentUniformData(cmd, 1, info.local, info.localSize);
                SDL_GPUBufferBinding vb{m_grassMesh->vertexBuffer(), 0};
                SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
                SDL_GPUBufferBinding ib{m_grassMesh->indexBuffer(), 0};
                SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                bound = true;
            }
            if (!storageBound) {
                SDL_GPUBuffer* storage = gpu.grass;
                SDL_BindGPUVertexStorageBuffers(pass, 0, &storage, 1);
                storageBound = true;
            }
            FoliageVS vs;
            vs.viewProj = info.viewProj;
            vs.camera = vec4(info.viewPosition, static_cast<float>(std::fmod(m_renderer.m_time, 3600.0)));
            vs.fade = vec4(layer.cullDistance, layer.cullDistance * 0.7f, layer.wind, static_cast<float>(range.first));
            vs.tint = vec4(color::toLinear(layer.color * vec3(0.38f, 0.56f, 0.18f)), std::clamp(layer.colorVariation, 0.0f, 1.0f));
            vs.wind = vec4(0.8f, 0.6f, 1.6f, 0.75f);
            vs.origin = vec4(d.origin, 0.0f);
            SDL_PushGPUVertexUniformData(cmd, 0, &vs, sizeof(vs));
            SDL_DrawGPUIndexedPrimitives(pass, m_grassMesh->indexCount(), range.count, 0, 0, 0);
            m_renderer.m_stats.drawCalls++;
            m_renderer.m_stats.instances += range.count;
            m_renderer.m_stats.triangles += m_grassMesh->indexCount() / 3 * range.count;
        }
    }
}

} // namespace sd
