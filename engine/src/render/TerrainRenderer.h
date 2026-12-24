#pragma once
// Engine-private: the GPU side of terrains (Renderer::drawTerrain). Owned by the Renderer.
//
// Per terrain it keeps a height texture (R16), two RGBA weight maps and two texture
// arrays with the material layers; sculpting re-uploads only the rectangle that changed.
// Each frame it picks the chunks to draw (terrain/TerrainLod.h) and draws them in every
// mesh pass with one shared 33 x 33 grid patch: the vertex shader lifts it by the height
// texture. Grass is drawn instanced from a per-terrain instance buffer; trees and other
// mesh foliage go through Renderer::drawMesh like any mesh.
#include "render/Renderer.h"
#include "terrain/Terrain.h"
#include "terrain/TerrainLod.h"
#include <SDL3/SDL_gpu.h>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

class TerrainRenderer {
public:
    enum class Pass { Prepass, GBuffer, Lit, Probe, SunShadow, PointShadow };
    struct PassInfo {
        Pass pass = Pass::Lit;
        mat4 viewProj{1.0f};
        vec3 viewPosition{0.0f};  // camera of this pass (grass distance culling)
        const SDL_GPUTextureSamplerBinding* shared = nullptr; // Lit / Probe: bound from slot 5
        u32 sharedCount = 0;
        const void* frame = nullptr; // FrameFS constants of this pass
        u32 frameSize = 0;
        const void* local = nullptr; // Lit: LocalLightingFS (baked probes and light volume)
        u32 localSize = 0;
        vec4 light{0.0f};         // PointShadow: light position, radius
        bool wireframe = false;
    };

    explicit TerrainRenderer(Renderer& renderer);
    ~TerrainRenderer();
    TerrainRenderer(const TerrainRenderer&) = delete;
    TerrainRenderer& operator=(const TerrainRenderer&) = delete;

    void beginFrame();
    void submit(const Terrain& terrain, const vec3& origin);
    bool empty() const { return m_draws.empty(); }
    // Uploads what changed and selects the chunks; before the first render pass of the frame.
    void prepare(SDL_GPUCommandBuffer* cmd);
    // The first terrain as the ground that things stand on: they take on its sand where they touch it (mesh.frag.hlsl).
    struct Ground {
        SDL_GPUTexture* height = nullptr; // null: there is none
        vec3 origin{0.0f};
        float heightScale = 0.0f, invResolution = 0.0f;
        vec2 size{1.0f};
        vec3 high{0.0f}, low{0.0f}; // linear colours of its first two layers
    };
    Ground ground() const;
    // World bounds of the terrains that cast shadows; false if none.
    bool casterBounds(AABB& out) const;
    // Feeds hash(const void*, size_t bytes) all that decides what a point light's shadow map shows of the terrains.
    void hashCasters(const vec3& position, float range, const std::function<void(const void*, size_t)>& hash) const;
    void draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const PassInfo& info);
    // Ray tracing: adds a plain mesh and a baked colour map standing in for each terrain
    // (grass is left out). Remade when the terrain changed, but not in the middle of an edit.
    void addRtInstances(std::vector<RtInstance>& out);

private:
    struct GrassRange {
        u32 first = 0, count = 0, layer = 0;
        AABB bounds; // local
    };
    struct Gpu {
        std::weak_ptr<TerrainData> owner;
        u64 id = 0; // never reused, unlike the address of the data
        SDL_GPUTexture* height = nullptr;
        SDL_GPUTexture* splat[2] = {nullptr, nullptr};
        SDL_GPUTexture* albedo = nullptr;
        SDL_GPUTexture* normal = nullptr;
        SDL_GPUBuffer* grass = nullptr;
        u32 grassCapacity = 0;
        std::vector<GrassRange> grassRanges;
        int resolution = 0;
        u64 layout = 0, heightRevision = 0, splatRevision = 0, foliageRevision = 0;
        std::string layerKey, grassKey;
        bool haveGrass = false;
        std::array<vec3, 8> layerMean{}; // average colour of each layer's texture (linear)
        // Ray tracing stand-in (addRtInstances).
        MeshRef rtMesh;
        TextureRef rtAlbedo;
        u64 rtLayout = 0, rtHeight = 0, rtSplat = 0;
        std::string rtLayers;
    };
    struct FoliagePart {
        MeshRef mesh;
        Material material;
        mat4 transform{1.0f};
    };
    struct Draw {
        std::shared_ptr<TerrainData> data;
        Terrain settings; // a copy: layers, foliage, options
        vec3 origin{0.0f};
        Gpu* gpu = nullptr;
        std::vector<TerrainChunk> chunks;
    };

    Gpu& gpuFor(const std::shared_ptr<TerrainData>& data);
    void releaseGpu(Gpu& gpu);
    void createTextures(Gpu& gpu, const TerrainData& data);
    void uploadHeights(SDL_GPUCopyPass* copy, Gpu& gpu, const TerrainData& data, const TerrainRect& rect);
    void uploadSplat(SDL_GPUCopyPass* copy, Gpu& gpu, const TerrainData& data, const TerrainRect& rect);
    void buildLayers(SDL_GPUCopyPass* copy, Gpu& gpu, const Terrain& settings);
    void buildGrass(SDL_GPUCopyPass* copy, Gpu& gpu, const TerrainData& data, const Terrain& settings);
    void uploadTexture(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture, u32 layer, u32 level, u32 x, u32 y, u32 w, u32 h,
                       const void* pixels, u32 bytes);
    const std::vector<FoliagePart>& foliageParts(const std::string& mesh);
    void submitMeshFoliage(const Terrain& terrain, const TerrainData& data, const vec3& origin);
    void drawGrass(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const PassInfo& info);

    Renderer& m_renderer;
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUTextureFormat m_heightFormat = SDL_GPU_TEXTUREFORMAT_R16_UNORM;

    SDL_GPUGraphicsPipeline* m_prepass = nullptr;
    SDL_GPUGraphicsPipeline* m_lit = nullptr;
    SDL_GPUGraphicsPipeline* m_wireframe = nullptr; // optional
    SDL_GPUGraphicsPipeline* m_probe = nullptr;
    SDL_GPUGraphicsPipeline* m_sunShadow = nullptr;
    SDL_GPUGraphicsPipeline* m_pointShadow = nullptr;
    SDL_GPUGraphicsPipeline* m_gbuffer = nullptr;      // optional (ray tracing, DLSS)
    SDL_GPUGraphicsPipeline* m_grassGbuffer = nullptr;
    SDL_GPUGraphicsPipeline* m_grassPrepass = nullptr;
    SDL_GPUGraphicsPipeline* m_grassLit = nullptr;

    SDL_GPUBuffer* m_patchVertices = nullptr;
    SDL_GPUBuffer* m_patchIndices = nullptr;
    std::array<u32, 16> m_indexFirst{}, m_indexCount{};
    MeshRef m_grassMesh;

    std::unordered_map<const TerrainData*, std::unique_ptr<Gpu>> m_gpu;
    u64 m_nextGpuId = 0;
    std::unordered_map<std::string, std::vector<FoliagePart>> m_foliageMeshes;
    std::vector<Draw> m_draws;
    std::vector<SDL_GPUTransferBuffer*> m_transfers; // released after the frame's uploads are recorded
};

} // namespace sd
