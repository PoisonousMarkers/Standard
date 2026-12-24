#pragma once
// Engine-private: the GPU side of liquids (Renderer::drawWater / drawFluid, see
// render/Liquid.h for what is drawn and how it looks). Owned by the Renderer.
//
// draw() runs between the opaque and the transparent half of the lighting pass, on the
// lit scene:
//   water volumes   one pass over a copy of the scene: a wave-lifted grid per volume,
//                   shaded in water.frag; then, with the camera inside a volume, a
//                   fullscreen pass that puts the water between eye and scene on top.
//   particle liquid per liquid: sphere depths (fluid_depth) and thickness
//                   (fluid_thickness) of its particles, two blur passes over each
//                   (fluid_blur, fluid_smooth) and the composite onto the scene (fluid_composite).
// Each kind writes its surface into the scene's depth, so everything after it (the
// transparent meshes, particles, fog, TAA, depth of field) treats liquid as scene.
#include "core/Jobs.h"
#include "render/Liquid.h"
#include "render/Renderer.h"
#include "render/SeaWaves.h"
#include <SDL3/SDL_gpu.h>
#include <memory>
#include <unordered_map>
#include <vector>

namespace sd {

class FluidRenderer {
public:
    explicit FluidRenderer(Renderer& renderer);
    ~FluidRenderer();
    FluidRenderer(const FluidRenderer&) = delete;
    FluidRenderer& operator=(const FluidRenderer&) = delete;

    void beginFrame();
    void submit(const WaterDraw& water);
    void submit(const FluidDraw& fluid);
    bool empty() const { return m_waters.empty() && m_fluids.empty(); }
    // Uploads the particles and the ripple heights that changed; before the frame's first
    // render pass.
    void prepare(SDL_GPUCommandBuffer* cmd);
    void draw(SDL_GPUCommandBuffer* cmd);
    // The render targets follow the renderer's resolution: dropped here, remade on demand.
    void releaseTargets();
    // World height of the open sea in this frame; far below everything without one.
    float seaLevel() const;
    // The camera was inside a volume in the last draw(): the water's own murk is all there is between it and things.
    bool underWater() const { return m_underWater; }
    const FluidRenderStats& stats() const { return m_stats; }

private:
    struct RippleTexture {
        SDL_GPUTexture* texture = nullptr;
        int resolution = 0;
        u32 revision = ~0u;
        u64 lastUsed = 0;
    };
    struct FluidItem {
        FluidDraw draw; // particles point into m_particles from prepare() on
        u32 first = 0;
        u32 count = 0;
    };

    void ensureTargets();
    void copyScene(SDL_GPUCommandBuffer* cmd);
    void drawWaters(SDL_GPUCommandBuffer* cmd);
    void drawFluid(SDL_GPUCommandBuffer* cmd, const FluidItem& fluid);
    void prepareSea(SDL_GPUCommandBuffer* cmd);
    void startSea(const WaterDraw& sea); // on a worker, while the rest of the frame is gathered
    // Memory to upload from, kept from frame to frame. Each use must be over within one prepare().
    struct Staging {
        SDL_GPUTransferBuffer* buffer = nullptr;
        u32 size = 0;
    };
    SDL_GPUTransferBuffer* room(Staging& staging, u32 bytes);
    SDL_GPUTexture* rippleTexture(const WaterDraw& water) const;

    Renderer& m_renderer;
    SDL_GPUDevice* m_device = nullptr;
    bool m_ok = false;
    bool m_underWater = false;

    SDL_GPUGraphicsPipeline* m_waterPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_underwaterPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_depthPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_thicknessPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_blurPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_smoothPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_compositePipeline = nullptr;

    // Render targets (internal resolution; thickness at half).
    Renderer::Target m_sceneColor, m_sceneDepth; // copies the liquids read while the originals are written
    Renderer::Target m_fluidDepth[2];            // linear depth of the nearest spheres, and its blur ping-pong
    Renderer::Target m_fluidZ;                   // depth buffer of the sphere pass
    Renderer::Target m_thickness[2];             // metres of liquid along the view ray, and its blur ping-pong
    u32 m_targetWidth = 0, m_targetHeight = 0;

    TextureRef m_detail;       // tiling slopes of small ripples + a foam pattern
    TextureRef m_foam;         // tiling lace, bubbles and blotches of foam
    struct Patterns {
        Image detail, foam;
    };
    std::shared_ptr<Patterns> m_patterns; // the two, made on workers until there is water to draw
    AheadJob m_detailJob, m_foamJob;
    // Open water: the tiles of short waves, new each frame, and the ground under it.
    std::shared_ptr<SeaWaves> m_sea; // the worker's too
    AheadJob m_seaJob;
    bool m_seaStarted = false; // this frame's
    Staging m_seaStaging, m_staging;
    SDL_GPUTexture* m_seaTiles = nullptr;
    SDL_GPUTexture* m_seaBed = nullptr;
    std::shared_ptr<const WaterBed> m_seaBedOf;
    vec2 m_seaBedRange{0.0f}; // lowest ground, metres to the highest
    SDL_GPUTexture* m_flatRipple = nullptr; // 1x1, height 0: bound when a volume has no ripples
    std::unordered_map<u64, RippleTexture> m_ripples;
    SDL_GPUBuffer* m_particleBuffer = nullptr;
    u32 m_particleCapacity = 0;

    std::vector<WaterDraw> m_waters;
    std::vector<std::vector<float>> m_rippleData; // copies of the submitted ripple heights
    std::vector<FluidItem> m_fluids;
    std::vector<FluidParticle> m_particles;
    FluidRenderStats m_stats;
    u64 m_frame = 0;
};

} // namespace sd
