#include "render/FluidRenderer.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Color.h"
#include "render/Texture.h"
#include "render/WaterGrid.h"
#include "render/SeaWaves.h"
#include "assets/AsyncLoader.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sd {

namespace {

constexpr float kSphereScale = 2.0f;   // drawn sphere radius / particle radius: neighbours overlap into one body
constexpr float kBlurReach = 2.0f;     // blur radius in drawn sphere radii
constexpr float kBlurRange = 3.0f;     // depths further apart than this many sphere radii are not mixed
constexpr float kThicknessReach = 3.0f; // thickness blur reach / particle radius
constexpr int kDetailSize = 256;
constexpr u64 kRippleKeepFrames = 120;

// Must match LiquidLook in shaders/liquid_look.hlsli.
struct LiquidLookGpu {
    vec4 tint;     // rgb linear, a tint distance
    vec4 params;   // opacity, roughness, refraction, foam
    vec4 emissive; // rgb linear * intensity
};

LiquidLookGpu gpuLook(const LiquidLook& look) {
    LiquidLookGpu g;
    g.tint = vec4(color::toLinear(glm::clamp(look.color, vec3(0.0f), vec3(1.0f))), std::max(look.tintDistance, 0.01f));
    g.params = vec4(std::clamp(look.opacity, 0.0f, 1.0f), std::clamp(look.roughness, 0.0f, 1.0f), std::max(look.refraction, 0.0f),
                    std::clamp(look.foam, 0.0f, 1.0f));
    g.emissive = vec4(color::toLinear(glm::max(look.emissive, vec3(0.0f))) * std::max(look.emissiveIntensity, 0.0f), 0.0f);
    return g;
}

// Must match WaterConstants in shaders/water.hlsli.
struct WaterConstants {
    mat4 viewProj;
    vec4 centre;  // xyz, w time
    vec4 shape;   // half x, half z, depth, edge fade
    vec4 turn;    // cos yaw, sin yaw, grid cells along x, detail
    vec4 waveA[kWaterWaveCount];
    vec4 waveB[kWaterWaveCount];
    vec4 ripple;  // origin x, origin z, cell, cells per side
    vec4 flow;    // xy drift of the small ripples, z grid cells along z
    LiquidLookGpu look;
    vec4 grid;    // centre x, centre z, cells before it along x and z (WaterGrid)
    vec4 gridCell; // metres at the centre (0 = an even grid), even cells to either side, growth
    vec4 seaWind;  // xy where the wind blows to, z spread of the short waves' slopes (0 = no open sea), w metres of height with it
    vec4 seaBedAt; // corner, 1 / size
    vec4 seaBedHeight; // lowest, range
    vec4 froth[WaterDraw::kMaxFroth]; // x, z, radius, share
};

struct UnderwaterConstants {
    LiquidLookGpu look;
    vec4 volume; // surface height at the camera, depth, 1 = open sea
};

struct ParticleVSConstants {
    mat4 view;
    mat4 proj;
    vec4 params; // sphere radius, first particle
};

struct ParticleFSConstants {
    mat4 proj;
    vec4 params; // sphere radius, near, far, thickness scale
    vec4 size;   // 1 / target size
};

struct CompositeConstants {
    LiquidLookGpu look;
    vec4 shape; // particle radius
};

u16 halfFloat(float value) {
    u32 bits;
    std::memcpy(&bits, &value, sizeof(bits));
    const u32 sign = (bits >> 16) & 0x8000u;
    const int exponent = static_cast<int>((bits >> 23) & 0xffu) - 127 + 15;
    const u32 mantissa = bits & 0x7fffffu;
    if (exponent <= 0) {
        if (exponent < -10) return static_cast<u16>(sign); // too small: zero
        const u32 m = (mantissa | 0x800000u) >> (1 - exponent);
        return static_cast<u16>(sign | ((m + 0x1000u) >> 13));
    }
    if (exponent >= 31) return static_cast<u16>(sign | 0x7c00u); // too large: infinity
    return static_cast<u16>((sign | (static_cast<u32>(exponent) << 10) | (mantissa >> 13)) + ((mantissa >> 12) & 1u));
}

// Value noise that repeats every `period` cells.
float tilingNoise(float x, float y, int period, u32 seed) {
    auto lattice = [&](int ix, int iy) {
        ix = ((ix % period) + period) % period;
        iy = ((iy % period) + period) % period;
        u32 h = static_cast<u32>(ix) * 0x8da6b343u ^ static_cast<u32>(iy) * 0xd8163841u ^ seed * 0xcb1ab31fu;
        h ^= h >> 15;
        h *= 0x2c1b3c6du;
        h ^= h >> 12;
        h *= 0x297a2d39u;
        h ^= h >> 15;
        return static_cast<float>(h & 0xffffffu) / static_cast<float>(0xffffff);
    };
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    return math::lerp(math::lerp(lattice(ix, iy), lattice(ix + 1, iy), tx), math::lerp(lattice(ix, iy + 1), lattice(ix + 1, iy + 1), tx), ty);
}

// rg: slope of a field of small ripples (0.5 = flat), b: a blotchy foam pattern. Tiles.
Image makeDetailImage() {
    const int n = kDetailSize;
    std::vector<float> height(static_cast<size_t>(n) * n), foam(static_cast<size_t>(n) * n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float u = static_cast<float>(x) / n, v = static_cast<float>(y) / n;
            float h = 0.0f, f = 0.0f, amplitude = 1.0f;
            int period = 6;
            for (int octave = 0; octave < 4; ++octave) {
                h += amplitude * tilingNoise(u * period, v * period, period, 11u + static_cast<u32>(octave));
                f += amplitude * tilingNoise(u * period * 1.5f, v * period * 1.5f, period * 3 / 2, 97u + static_cast<u32>(octave));
                amplitude *= 0.5f;
                period *= 2;
            }
            height[static_cast<size_t>(y * n + x)] = h;
            foam[static_cast<size_t>(y * n + x)] = f / 1.875f;
        }
    auto at = [&](int x, int y) { return height[static_cast<size_t>(((y + n) % n) * n + (x + n) % n)]; };
    std::vector<vec2> slope(static_cast<size_t>(n) * n);
    double squares = 0.0;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const vec2 s(at(x + 1, y) - at(x - 1, y), at(x, y + 1) - at(x, y - 1));
            slope[static_cast<size_t>(y * n + x)] = s;
            squares += glm::dot(s, s);
        }
    // Typical slope stored as 0.15 away from flat.
    const float rms = static_cast<float>(std::sqrt(squares / (2.0 * n * n)));
    const float scale = rms > 0.0f ? 0.15f / rms : 0.0f;
    Image image;
    image.width = image.height = static_cast<u32>(n);
    image.pixels.resize(static_cast<size_t>(n) * n * 4);
    for (size_t i = 0; i < slope.size(); ++i) {
        const vec2 s = glm::clamp(slope[i] * scale, vec2(-0.5f), vec2(0.5f));
        image.pixels[i * 4 + 0] = static_cast<u8>(std::lround((0.5f + s.x) * 255.0f));
        image.pixels[i * 4 + 1] = static_cast<u8>(std::lround((0.5f + s.y) * 255.0f));
        image.pixels[i * 4 + 2] = static_cast<u8>(std::lround(std::clamp(foam[i], 0.0f, 1.0f) * 255.0f));
        image.pixels[i * 4 + 3] = 255;
    }
    return image;
}

// Foam as it lies on water: r lace (bubbles gather in strands round open holes, large ones and small ones),
// g fine bubbles, b blotches. Tiles.
Image makeFoamImage() {
    const int n = 512;
    // Distance to the wall between the nearest two of a period's scattered points: 0 on the strand.
    const auto cells = [](float x, float y, int period, u32 seed) {
        const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
        float first = 9.0f, second = 9.0f;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const float fx = static_cast<float>(cx + i), fy = static_cast<float>(cy + j);
                const float px = fx + 0.1f + 0.8f * tilingNoise(fx, fy, period, seed), py = fy + 0.1f + 0.8f * tilingNoise(fx, fy, period, seed + 7u);
                const float d = std::hypot(px - x, py - y);
                if (d < first) second = first, first = d;
                else second = std::min(second, d);
            }
        return second - first;
    };
    Image image;
    image.width = image.height = static_cast<u32>(n);
    image.pixels.resize(static_cast<size_t>(n) * n * 4);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float u = static_cast<float>(x) / n, v = static_cast<float>(y) / n;
            // Strands wander, and are nowhere a net: bubbles crowd in some places and leave others open.
            const auto noise = [&](int period, u32 seed) { return tilingNoise(u * static_cast<float>(period), v * static_cast<float>(period), period, seed); };
            const float wu = u + 0.10f * (noise(5, 3u) - 0.5f) + 0.05f * (noise(14, 5u) - 0.5f) + 0.022f * (noise(37, 8u) - 0.5f);
            const float wv = v + 0.10f * (noise(5, 4u) - 0.5f) + 0.05f * (noise(14, 6u) - 0.5f) + 0.022f * (noise(37, 9u) - 0.5f);
            const float blotch = 0.45f * noise(4, 51u) + 0.33f * noise(11, 52u) + 0.22f * noise(29, 53u);
            const float big = 1.0f - std::clamp(cells(wu * 7, wv * 7, 7, 21u) * 1.7f, 0.0f, 1.0f);
            const float small = 1.0f - std::clamp(cells(wu * 23, wv * 23, 23, 31u) * 1.5f, 0.0f, 1.0f);
            const float bubbles = 1.0f - std::clamp(cells(u * 80, v * 80, 80, 41u) * 1.3f, 0.0f, 1.0f);
            const float strand = math::lerp(small, big, std::clamp((noise(6, 57u) - 0.3f) * 2.5f, 0.0f, 1.0f));
            u8* p = &image.pixels[(static_cast<size_t>(y) * n + x) * 4];
            p[0] = static_cast<u8>(std::lround(255.0f * std::clamp(1.35f * blotch - 0.34f + 0.34f * strand + 0.14f * bubbles, 0.0f, 1.0f)));
            p[1] = static_cast<u8>(std::lround(255.0f * bubbles));
            p[2] = static_cast<u8>(std::lround(255.0f * blotch));
            p[3] = 255;
        }
    return image;
}

float waveHeight(const WaterDraw& water, float x, float z) {
    float h = 0.0f;
    for (const WaterWave& w : water.waves)
        h += w.amplitude * std::sin((w.direction.x * x + w.direction.y * z) * w.wavenumber - w.frequency * water.time + w.phase);
    return h;
}

vec2 waterLocal(const WaterDraw& water, float x, float z) {
    const float c = std::cos(water.yaw), s = std::sin(water.yaw);
    const float dx = x - water.centre.x, dz = z - water.centre.z;
    return {dx * c - dz * s, dx * s + dz * c};
}

float waterEdge(const WaterDraw& water, vec2 local) {
    const vec2 d = water.size * 0.5f - glm::abs(local);
    return std::clamp(std::min(d.x, d.y) / std::max(water.edgeFade, 1e-3f), 0.0f, 1.0f);
}

} // namespace

FluidRenderer::FluidRenderer(Renderer& renderer) : m_renderer(renderer), m_device(renderer.m_device.handle()) {
    GpuDevice& device = renderer.m_device;
    SDL_GPUShader* fullscreenVS = device.loadShader({"fullscreen", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0, 0, 0});
    SDL_GPUShader* waterVS = device.loadShader({"water", SDL_GPU_SHADERSTAGE_VERTEX, 2, 1, 0, 0});
    SDL_GPUShader* waterFS = device.loadShader({"water", SDL_GPU_SHADERSTAGE_FRAGMENT, 13, 2, 0, 0});
    SDL_GPUShader* underFS = device.loadShader({"water_under", SDL_GPU_SHADERSTAGE_FRAGMENT, 4, 2, 0, 0});
    SDL_GPUShader* particleVS = device.loadShader({"fluid_particle", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 1, 0});
    SDL_GPUShader* depthFS = device.loadShader({"fluid_depth", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
    SDL_GPUShader* thicknessFS = device.loadShader({"fluid_thickness", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
    SDL_GPUShader* blurFS = device.loadShader({"fluid_blur", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
    SDL_GPUShader* smoothFS = device.loadShader({"fluid_smooth", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1, 0, 0});
    SDL_GPUShader* compositeFS = device.loadShader({"fluid_composite", SDL_GPU_SHADERSTAGE_FRAGMENT, 8, 2, 0, 0});
    SDL_GPUShader* all[] = {fullscreenVS, waterVS, waterFS, underFS, particleVS, depthFS, thicknessFS, blurFS, smoothFS, compositeFS};
    const bool shaders = std::all_of(std::begin(all), std::end(all), [](SDL_GPUShader* s) { return s != nullptr; });
    if (!shaders) SD_ERROR("Liquid shaders are missing: water and fluids will not be drawn");

    if (shaders) {
        // The lit scene: rgb only, alpha stays 1 like the opaque meshes (liquid is scene for
        // the fog and TAA), plus the scene's readable depth.
        SDL_GPUColorTargetDescription sceneTargets[2]{};
        sceneTargets[0].format = renderer.m_hdrFormat;
        sceneTargets[0].blend_state.enable_color_write_mask = true;
        sceneTargets[0].blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
        sceneTargets[1].format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;

        SDL_GPUGraphicsPipelineCreateInfo water{};
        water.vertex_shader = waterVS;
        water.fragment_shader = waterFS;
        water.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        water.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        water.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE; // seen from below too
        water.depth_stencil_state.enable_depth_test = true;
        water.depth_stencil_state.enable_depth_write = true;
        water.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        water.target_info.color_target_descriptions = sceneTargets;
        water.target_info.num_color_targets = 2;
        water.target_info.depth_stencil_format = device.depthFormat();
        water.target_info.has_depth_stencil_target = true;
        m_waterPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &water);

        SDL_GPUGraphicsPipelineCreateInfo under{};
        under.vertex_shader = fullscreenVS;
        under.fragment_shader = underFS;
        under.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        under.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        under.target_info.color_target_descriptions = sceneTargets;
        under.target_info.num_color_targets = 1;
        m_underwaterPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &under);

        SDL_GPUColorTargetDescription depthTarget{};
        depthTarget.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
        SDL_GPUGraphicsPipelineCreateInfo depth{};
        depth.vertex_shader = particleVS;
        depth.fragment_shader = depthFS;
        depth.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        depth.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        depth.depth_stencil_state.enable_depth_test = true;
        depth.depth_stencil_state.enable_depth_write = true;
        depth.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        depth.target_info.color_target_descriptions = &depthTarget;
        depth.target_info.num_color_targets = 1;
        depth.target_info.depth_stencil_format = device.depthFormat();
        depth.target_info.has_depth_stencil_target = true;
        m_depthPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &depth);

        SDL_GPUColorTargetDescription thicknessTarget{};
        thicknessTarget.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
        thicknessTarget.blend_state.enable_blend = true;
        thicknessTarget.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        thicknessTarget.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        thicknessTarget.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        thicknessTarget.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        thicknessTarget.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        thicknessTarget.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo thickness{};
        thickness.vertex_shader = particleVS;
        thickness.fragment_shader = thicknessFS;
        thickness.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        thickness.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        thickness.target_info.color_target_descriptions = &thicknessTarget;
        thickness.target_info.num_color_targets = 1;
        m_thicknessPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &thickness);

        SDL_GPUGraphicsPipelineCreateInfo blur{};
        blur.vertex_shader = fullscreenVS;
        blur.fragment_shader = blurFS;
        blur.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        blur.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        blur.target_info.color_target_descriptions = &depthTarget;
        blur.target_info.num_color_targets = 1;
        m_blurPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &blur);

        SDL_GPUColorTargetDescription smoothTarget{};
        smoothTarget.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
        SDL_GPUGraphicsPipelineCreateInfo smooth = blur;
        smooth.fragment_shader = smoothFS;
        smooth.target_info.color_target_descriptions = &smoothTarget;
        m_smoothPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &smooth);

        SDL_GPUGraphicsPipelineCreateInfo composite{};
        composite.vertex_shader = fullscreenVS;
        composite.fragment_shader = compositeFS;
        composite.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        composite.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        composite.depth_stencil_state.enable_depth_test = true;
        composite.depth_stencil_state.enable_depth_write = true;
        composite.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        composite.target_info.color_target_descriptions = sceneTargets;
        composite.target_info.num_color_targets = 2;
        composite.target_info.depth_stencil_format = device.depthFormat();
        composite.target_info.has_depth_stencil_target = true;
        m_compositePipeline = SDL_CreateGPUGraphicsPipeline(m_device, &composite);

        m_ok = m_waterPipeline && m_underwaterPipeline && m_depthPipeline && m_thicknessPipeline && m_blurPipeline && m_smoothPipeline && m_compositePipeline;
        if (!m_ok) SD_ERROR("Liquid pipelines failed: {}", SDL_GetError());
    }
    for (SDL_GPUShader* s : all)
        if (s) SDL_ReleaseGPUShader(m_device, s);
    if (!m_ok) return;

    m_patterns = std::make_shared<Patterns>();
    m_detailJob.start(renderer.asyncLoader().jobSystem(), [p = m_patterns] { p->detail = makeDetailImage(); });
    m_foamJob.start(renderer.asyncLoader().jobSystem(), [p = m_patterns] { p->foam = makeFoamImage(); });
    SDL_GPUTextureCreateInfo tiles{};
    tiles.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    tiles.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_SNORM;
    tiles.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    tiles.width = tiles.height = SeaWaves::kSize;
    tiles.layer_count_or_depth = SeaWaves::kTiles;
    tiles.num_levels = SeaWaves::kMips;
    m_seaTiles = createGpuTexture(m_device, &tiles);
    if (!m_seaTiles) {
        SD_ERROR("No texture for the sea's waves: {}", SDL_GetError());
        m_ok = false;
        return;
    }

    SDL_GPUTextureCreateInfo flat{};
    flat.type = SDL_GPU_TEXTURETYPE_2D;
    flat.format = SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
    flat.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    flat.width = flat.height = 1;
    flat.layer_count_or_depth = 1;
    flat.num_levels = 1;
    m_flatRipple = createGpuTexture(m_device, &flat);
    if (m_flatRipple) { // cleared to height 0
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device);
        SDL_GPUColorTargetInfo ci{};
        ci.texture = m_flatRipple;
        ci.load_op = SDL_GPU_LOADOP_CLEAR;
        ci.store_op = SDL_GPU_STOREOP_STORE;
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr));
        SDL_SubmitGPUCommandBuffer(cmd);
    }
}

FluidRenderer::~FluidRenderer() {
    releaseTargets();
    for (SDL_GPUGraphicsPipeline* p : {m_waterPipeline, m_underwaterPipeline, m_depthPipeline, m_thicknessPipeline, m_blurPipeline, m_smoothPipeline, m_compositePipeline})
        if (p) SDL_ReleaseGPUGraphicsPipeline(m_device, p);
    for (auto& [id, ripple] : m_ripples)
        if (ripple.texture) releaseGpuTexture(m_device, ripple.texture);
    for (SDL_GPUTexture* t : {m_flatRipple, m_seaTiles, m_seaBed})
        if (t) releaseGpuTexture(m_device, t);
    if (m_particleBuffer) releaseGpuBuffer(m_device, m_particleBuffer);
    for (const Staging* s : {&m_seaStaging, &m_staging})
        if (s->buffer) SDL_ReleaseGPUTransferBuffer(m_device, s->buffer);
}

void FluidRenderer::releaseTargets() {
    for (Renderer::Target* t : {&m_sceneColor, &m_sceneDepth, &m_fluidDepth[0], &m_fluidDepth[1], &m_fluidZ, &m_thickness[0], &m_thickness[1]})
        m_renderer.releaseTarget(*t);
    m_targetWidth = m_targetHeight = 0;
}

void FluidRenderer::ensureTargets() {
    const u32 w = m_renderer.m_rw, h = m_renderer.m_rh;
    if (w == m_targetWidth && h == m_targetHeight && m_sceneColor.texture) return;
    releaseTargets();
    const SDL_GPUTextureUsageFlags rt = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    m_sceneColor = m_renderer.makeTarget(w, h, m_renderer.m_hdrFormat, rt);
    m_sceneDepth = m_renderer.makeTarget(w, h, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, rt);
    m_fluidDepth[0] = m_renderer.makeTarget(w, h, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, rt);
    m_fluidDepth[1] = m_renderer.makeTarget(w, h, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, rt);
    m_fluidZ = m_renderer.makeTarget(w, h, m_renderer.m_device.depthFormat(), SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    for (Renderer::Target& t : m_thickness) t = m_renderer.makeTarget(std::max(w / 2, 1u), std::max(h / 2, 1u), SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, rt);
    m_targetWidth = w;
    m_targetHeight = h;
}

void FluidRenderer::beginFrame() {
    m_waters.clear();
    m_rippleData.clear();
    m_fluids.clear();
    m_particles.clear();
    m_stats = {};
    m_underWater = false;
    m_seaStarted = false;
    ++m_frame;
}

void FluidRenderer::startSea(const WaterDraw& sea) {
    if (!m_sea) m_sea = std::make_shared<SeaWaves>();
    m_seaJob.finish(); // that of a frame that was never drawn
    m_seaStarted = true;
    m_seaJob.start(m_renderer.asyncLoader().jobSystem(), [waves = m_sea, time = sea.time, windAngle = sea.windAngle] { waves->update(time, windAngle); });
}

SDL_GPUTransferBuffer* FluidRenderer::room(Staging& staging, u32 bytes) {
    if (staging.buffer && bytes <= staging.size) return staging.buffer;
    if (staging.buffer) SDL_ReleaseGPUTransferBuffer(m_device, staging.buffer);
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = std::max(bytes + bytes / 2, 64u * 1024u);
    staging.buffer = SDL_CreateGPUTransferBuffer(m_device, &info);
    staging.size = staging.buffer ? info.size : 0;
    return staging.buffer;
}

void FluidRenderer::submit(const WaterDraw& water) {
    if (!m_ok) return;
    m_waters.push_back(water);
    if (water.wind > 0.0f && !m_seaStarted) startSea(water);
    // The heights are copied: the caller's may change before the frame is drawn.
    m_rippleData.emplace_back(water.ripples.begin(), water.ripples.end());
    WaterDraw& stored = m_waters.back();
    const size_t cells = static_cast<size_t>(std::max(stored.rippleResolution, 0)) * static_cast<size_t>(std::max(stored.rippleResolution, 0));
    if (m_rippleData.back().size() < cells || cells == 0) {
        m_rippleData.back().clear();
        stored.rippleResolution = 0;
    }
    stored.ripples = {};
}

void FluidRenderer::submit(const FluidDraw& fluid) {
    if (!m_ok || fluid.particles.empty()) return;
    FluidItem item;
    item.draw = fluid;
    item.first = static_cast<u32>(m_particles.size());
    item.count = static_cast<u32>(fluid.particles.size());
    m_particles.insert(m_particles.end(), fluid.particles.begin(), fluid.particles.end());
    item.draw.particles = {};
    m_fluids.push_back(item);
}

SDL_GPUTexture* FluidRenderer::rippleTexture(const WaterDraw& water) const {
    if (water.rippleResolution <= 0) return m_flatRipple;
    auto it = m_ripples.find(water.id);
    return it != m_ripples.end() && it->second.texture && it->second.resolution == water.rippleResolution ? it->second.texture : m_flatRipple;
}

float FluidRenderer::seaLevel() const {
    for (const WaterDraw& w : m_waters)
        if (w.wind > 0.0f) return w.centre.y;
    return -1.0e6f;
}

// This frame's short waves, and the ground when it is another one.
void FluidRenderer::prepareSea(SDL_GPUCommandBuffer* cmd) {
    const auto sea = std::find_if(m_waters.begin(), m_waters.end(), [](const WaterDraw& w) { return w.wind > 0.0f; });
    if (sea == m_waters.end()) return;
    SD_PROFILE_SCOPE("Sea waves");
    m_seaJob.finish();
    const SeaWaves& waves = *m_sea;

    const WaterBed* bed = sea->bed != m_seaBedOf && sea->bed && sea->bed->width > 1 && sea->bed->height > 1 &&
                                  sea->bed->heights.size() == static_cast<size_t>(sea->bed->width) * static_cast<size_t>(sea->bed->height)
                              ? sea->bed.get()
                              : nullptr;
    if (sea->bed != m_seaBedOf) {
        if (m_seaBed) releaseGpuTexture(m_device, m_seaBed);
        m_seaBed = nullptr;
        m_seaBedOf = sea->bed;
        m_seaBedRange = vec2(0.0f);
        if (bed) {
            const auto [low, high] = std::minmax_element(bed->heights.begin(), bed->heights.end());
            m_seaBedRange = vec2(*low, std::max(*high - *low, 0.01f));
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_R16_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = static_cast<u32>(bed->width);
            info.height = static_cast<u32>(bed->height);
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            m_seaBed = createGpuTexture(m_device, &info);
            if (!m_seaBed) bed = nullptr;
        }
    }
    const size_t tileBytes = waves.texels(0).size() * sizeof(std::int16_t), bedCount = bed ? bed->heights.size() : 0;
    SDL_GPUTransferBuffer* transfer = room(m_seaStaging, static_cast<u32>(SeaWaves::kTiles * tileBytes + bedCount * sizeof(u16)));
    if (!transfer) return;
    auto* mapped = static_cast<u8*>(SDL_MapGPUTransferBuffer(m_device, transfer, true));
    for (int t = 0; t < SeaWaves::kTiles; ++t) std::memcpy(mapped + static_cast<size_t>(t) * tileBytes, waves.texels(t).data(), tileBytes);
    auto* ground = reinterpret_cast<u16*>(mapped + SeaWaves::kTiles * tileBytes);
    for (size_t i = 0; i < bedCount; ++i) ground[i] = static_cast<u16>(std::lround((bed->heights[i] - m_seaBedRange.x) / m_seaBedRange.y * 65535.0f));
    SDL_UnmapGPUTransferBuffer(m_device, transfer);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    const auto upload = [&](SDL_GPUTexture* to, u32 offset, u32 w, u32 h, u32 layer, u32 mip) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = transfer;
        src.offset = offset;
        src.pixels_per_row = w;
        src.rows_per_layer = h;
        SDL_GPUTextureRegion dst{};
        dst.texture = to;
        dst.mip_level = mip;
        dst.layer = layer;
        dst.w = w;
        dst.h = h;
        dst.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &dst, false);
    };
    u32 offset = 0;
    for (u32 t = 0; t < SeaWaves::kTiles; ++t)
        for (u32 mip = 0, size = SeaWaves::kSize; mip < SeaWaves::kMips; ++mip, size /= 2) {
            upload(m_seaTiles, offset, size, size, t, mip);
            offset += size * size * 8;
        }
    if (bedCount) upload(m_seaBed, offset, static_cast<u32>(bed->width), static_cast<u32>(bed->height), 0, 0);
    SDL_EndGPUCopyPass(copy);
}

void FluidRenderer::prepare(SDL_GPUCommandBuffer* cmd) {
    if (!m_ok) return;
    if (m_patterns && !empty()) {
        m_detailJob.finish();
        m_foamJob.finish();
        m_detail = std::make_shared<Texture>(m_renderer.m_device, m_patterns->detail, false, true);
        m_foam = std::make_shared<Texture>(m_renderer.m_device, m_patterns->foam, false, true);
        m_patterns.reset();
    }
    prepareSea(cmd);
    // Ripple textures that are out of date.
    struct Upload {
        RippleTexture* target;
        const std::vector<float>* heights;
        u32 offset;
    };
    std::vector<Upload> uploads;
    u32 bytes = static_cast<u32>(m_particles.size() * sizeof(FluidParticle));
    const u32 particleBytes = bytes;
    for (size_t i = 0; i < m_waters.size(); ++i) {
        const WaterDraw& water = m_waters[i];
        if (water.rippleResolution <= 0) continue;
        RippleTexture& ripple = m_ripples[water.id];
        ripple.lastUsed = m_frame;
        if (!ripple.texture || ripple.resolution != water.rippleResolution) {
            if (ripple.texture) releaseGpuTexture(m_device, ripple.texture);
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = info.height = static_cast<u32>(water.rippleResolution);
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            ripple.texture = createGpuTexture(m_device, &info);
            ripple.resolution = water.rippleResolution;
            ripple.revision = ~water.rippleRevision;
        }
        if (!ripple.texture || ripple.revision == water.rippleRevision) continue;
        ripple.revision = water.rippleRevision;
        uploads.push_back({&ripple, &m_rippleData[i], bytes});
        bytes += static_cast<u32>(m_rippleData[i].size() * sizeof(u16));
        bytes = (bytes + 3u) & ~3u;
    }
    for (auto it = m_ripples.begin(); it != m_ripples.end();) {
        if (m_frame - it->second.lastUsed > kRippleKeepFrames) {
            if (it->second.texture) releaseGpuTexture(m_device, it->second.texture);
            it = m_ripples.erase(it);
        } else {
            ++it;
        }
    }
    if (bytes == 0) return;

    if (particleBytes) m_renderer.ensureBuffer(m_particleBuffer, m_particleCapacity, particleBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    SDL_GPUTransferBuffer* transfer = room(m_staging, bytes);
    if (!transfer) return;
    auto* mapped = static_cast<u8*>(SDL_MapGPUTransferBuffer(m_device, transfer, true));
    if (particleBytes) std::memcpy(mapped, m_particles.data(), particleBytes);
    for (const Upload& u : uploads) {
        auto* out = reinterpret_cast<u16*>(mapped + u.offset);
        for (size_t i = 0; i < u.heights->size(); ++i) out[i] = halfFloat((*u.heights)[i]);
    }
    SDL_UnmapGPUTransferBuffer(m_device, transfer);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    if (particleBytes && m_particleBuffer) {
        SDL_GPUTransferBufferLocation src{transfer, 0};
        SDL_GPUBufferRegion dst{m_particleBuffer, 0, particleBytes};
        SDL_UploadToGPUBuffer(copy, &src, &dst, true);
    }
    for (const Upload& u : uploads) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = transfer;
        src.offset = u.offset;
        src.pixels_per_row = static_cast<u32>(u.target->resolution);
        src.rows_per_layer = static_cast<u32>(u.target->resolution);
        SDL_GPUTextureRegion dst{};
        dst.texture = u.target->texture;
        dst.w = dst.h = static_cast<u32>(u.target->resolution);
        dst.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &dst, true);
    }
    SDL_EndGPUCopyPass(copy);
}

// The liquids read the scene they are drawn onto: colour and depth as they are now.
void FluidRenderer::copyScene(SDL_GPUCommandBuffer* cmd) {
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureLocation src{}, dst{};
    src.texture = m_renderer.m_hdr.texture;
    dst.texture = m_sceneColor.texture;
    SDL_CopyGPUTextureToTexture(copy, &src, &dst, m_targetWidth, m_targetHeight, 1, false);
    src.texture = m_renderer.m_sceneDepth.texture;
    dst.texture = m_sceneDepth.texture;
    SDL_CopyGPUTextureToTexture(copy, &src, &dst, m_targetWidth, m_targetHeight, 1, false);
    SDL_EndGPUCopyPass(copy);
}

void FluidRenderer::draw(SDL_GPUCommandBuffer* cmd) {
    if (!m_ok || empty()) return;
    SD_PROFILE_SCOPE("Liquids (draw)");
    ensureTargets();
    if (!m_sceneColor.texture || !m_sceneDepth.texture || !m_fluidDepth[0].texture || !m_fluidDepth[1].texture || !m_fluidZ.texture || !m_thickness[0].texture || !m_thickness[1].texture)
        return;
    if (!m_waters.empty()) drawWaters(cmd);
    // Far liquids first, so that a nearer one bends the view of those behind it.
    const vec3 eye = m_renderer.m_camera.position;
    std::stable_sort(m_fluids.begin(), m_fluids.end(), [&](const FluidItem& a, const FluidItem& b) {
        return glm::distance(a.draw.bounds.center(), eye) > glm::distance(b.draw.bounds.center(), eye);
    });
    for (const FluidItem& fluid : m_fluids) drawFluid(cmd, fluid);
}

void FluidRenderer::drawWaters(SDL_GPUCommandBuffer* cmd) {
    Renderer& r = m_renderer;
    const vec3 eye = r.m_camera.position;
    std::vector<const WaterDraw*> visible;
    const WaterDraw* inside = nullptr; // the volume the camera is in
    float insideSurface = 0.0f;
    for (const WaterDraw& water : m_waters) {
        float crest = 0.0f;
        for (const WaterWave& w : water.waves) crest += std::abs(w.amplitude);
        const float c = std::abs(std::cos(water.yaw)), s = std::abs(std::sin(water.yaw));
        const vec2 half = water.size * 0.5f;
        const vec2 worldHalf(c * half.x + s * half.y, s * half.x + c * half.y);
        const AABB bounds{{water.centre.x - worldHalf.x, water.centre.y - crest - 0.5f, water.centre.z - worldHalf.y},
                          {water.centre.x + worldHalf.x, water.centre.y + crest + 0.5f, water.centre.z + worldHalf.y}};
        if (r.inView(bounds)) visible.push_back(&water);
        const vec2 local = waterLocal(water, eye.x, eye.z);
        if (std::abs(local.x) <= half.x && std::abs(local.y) <= half.y) {
            const float surface = water.centre.y + waveHeight(water, eye.x, eye.z) * waterEdge(water, local);
            if (eye.y < surface && eye.y > water.centre.y - water.depth) {
                inside = &water;
                insideSurface = surface;
            }
        }
    }
    m_underWater = inside != nullptr;
    if (visible.empty() && !inside) return;

    if (!visible.empty()) {
        copyScene(cmd);
        SDL_GPUColorTargetInfo targets[2]{};
        targets[0].texture = r.m_hdr.texture;
        targets[0].load_op = SDL_GPU_LOADOP_LOAD;
        targets[0].store_op = SDL_GPU_STOREOP_STORE;
        targets[1].texture = r.m_sceneDepth.texture;
        targets[1].load_op = SDL_GPU_LOADOP_LOAD;
        targets[1].store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = r.m_depth.texture;
        depth.load_op = SDL_GPU_LOADOP_LOAD;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, targets, 2, &depth);
        SDL_BindGPUGraphicsPipeline(pass, m_waterPipeline);
        SDL_PushGPUFragmentUniformData(cmd, 0, r.m_frameData, r.m_frameDataSize);
        for (const WaterDraw* water : visible) {
            const vec2 half = water->size * 0.5f;
            const WaterGrid grid = WaterGrid::build(water->size, waterLocal(*water, eye.x, eye.z));
            WaterConstants c;
            c.viewProj = r.m_viewProj;
            c.centre = vec4(water->centre, water->time);
            c.shape = vec4(half.x, half.y, std::max(water->depth, 0.01f), std::max(water->edgeFade, 1e-3f));
            c.turn = vec4(std::cos(water->yaw), std::sin(water->yaw), static_cast<float>(grid.cells.x), std::clamp(water->detail, 0.0f, 1.0f));
            for (int i = 0; i < kWaterWaveCount; ++i) {
                const WaterWave& w = water->waves[static_cast<size_t>(i)];
                c.waveA[i] = vec4(w.direction, w.wavenumber, w.frequency);
                c.waveB[i] = vec4(w.amplitude, w.phase, 0.0f, 0.0f);
            }
            c.ripple = vec4(water->rippleOrigin, water->rippleResolution > 0 ? water->rippleCell : 0.0f,
                            static_cast<float>(std::max(water->rippleResolution, 1)));
            SDL_GPUTexture* ripple = rippleTexture(*water);
            if (ripple == m_flatRipple) c.ripple.z = 0.0f;
            c.flow = vec4(water->flow, static_cast<float>(grid.cells.y), 0.0f);
            c.grid = vec4(grid.centre, grid.before);
            c.gridCell = vec4(grid.followsCamera ? WaterGrid::kCoreCell : 0.0f, WaterGrid::kCoreCells, WaterGrid::kGrowth, 0.0f);
            c.seaWind = c.seaBedAt = c.seaBedHeight = vec4(0.0f);
            std::copy(water->froth.begin(), water->froth.end(), c.froth);
            if (water->wind > 0.0f && m_sea) {
                // Measured over the open sea (Cox and Munk): the spread of all slopes together grows with the wind.
                // The silt flats lie sheltered, and the waves have only a few hundred metres to grow.
                const float spread = std::sqrt(0.0015f + 0.0042f * water->wind), angle = glm::radians(water->windAngle);
                c.seaWind = vec4(std::cos(angle), std::sin(angle), spread, spread * m_sea->heightSpread());
                if (m_seaBed && m_seaBedOf) {
                    const vec2 cells(static_cast<float>(m_seaBedOf->width), static_cast<float>(m_seaBedOf->height));
                    c.seaBedAt = vec4(m_seaBedOf->origin - 0.5f * m_seaBedOf->cell, 1.0f / (cells * m_seaBedOf->cell));
                    c.seaBedHeight = vec4(m_seaBedRange, 0.0f, 0.0f);
                }
            }
            SDL_GPUTexture* bed = m_seaBed ? m_seaBed : m_flatRipple;
            const SDL_GPUTextureSamplerBinding shape[2] = {{m_seaTiles, r.m_sampler}, {bed, r.m_linearClamp}};
            SDL_BindGPUVertexSamplers(pass, 0, shape, 2);
            c.look = gpuLook(water->look);
            SDL_PushGPUVertexUniformData(cmd, 0, &c, sizeof(c));
            SDL_PushGPUFragmentUniformData(cmd, 1, &c, sizeof(c));
            SDL_GPUTextureSamplerBinding textures[13] = {
                {m_sceneColor.texture, r.m_linearClamp},
                {m_sceneDepth.texture, r.m_pointClamp},
                {r.m_probe.texture, r.m_trilinearClamp},
                {r.m_cascades.texture, r.m_pointClamp},
                {r.m_shadowMaps.texture, r.m_pointClamp},
                {r.m_history[r.m_historyIndex ^ 1u].texture, r.m_linearClamp},
                {ripple, r.m_linearClamp},
                {m_detail->handle(), r.m_sampler},
                {r.m_skyMap.texture, r.m_trilinearClamp},
                {r.m_roomLight.texture, r.m_linearClamp},
                {m_seaTiles, r.m_sampler},
                {bed, r.m_linearClamp},
                {m_foam->handle(), r.m_sampler},
            };
            SDL_BindGPUFragmentSamplers(pass, 0, textures, 13);
            SDL_DrawGPUPrimitives(pass, grid.triangles() * 3, 1, 0, 0);
            r.m_stats.drawCalls++;
            r.m_stats.triangles += grid.triangles();
            m_stats.waterVolumes++;
        }
        SDL_EndGPURenderPass(pass);
    }

    if (inside) {
        copyScene(cmd); // with the surface seen from below in it
        UnderwaterConstants c;
        c.look = gpuLook(inside->look);
        c.volume = vec4(insideSurface, inside->depth, inside->wind > 0.0f ? 1.0f : 0.0f, 0.0f);
        SDL_GPUColorTargetInfo target{};
        target.texture = r.m_hdr.texture;
        target.load_op = SDL_GPU_LOADOP_LOAD;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, m_underwaterPipeline);
        SDL_PushGPUFragmentUniformData(cmd, 0, r.m_frameData, r.m_frameDataSize);
        SDL_PushGPUFragmentUniformData(cmd, 1, &c, sizeof(c));
        SDL_GPUTextureSamplerBinding textures[4] = {{m_sceneColor.texture, r.m_linearClamp}, {m_sceneDepth.texture, r.m_pointClamp},
                                                    {r.m_skyMap.texture, r.m_trilinearClamp}, {r.m_roomLight.texture, r.m_linearClamp}};
        SDL_BindGPUFragmentSamplers(pass, 0, textures, 4);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        r.m_stats.drawCalls++;
    }
}

void FluidRenderer::drawFluid(SDL_GPUCommandBuffer* cmd, const FluidItem& fluid) {
    Renderer& r = m_renderer;
    if (!m_particleBuffer || fluid.count == 0) return;
    const float radius = std::max(fluid.draw.radius, 1e-3f);
    const float sphere = radius * kSphereScale;
    AABB bounds = fluid.draw.bounds;
    bounds.min -= vec3(sphere);
    bounds.max += vec3(sphere);
    if (!r.inView(bounds)) return;

    const mat4 proj = r.m_viewProj * glm::inverse(r.m_view); // the jittered projection the scene was drawn with
    ParticleVSConstants vs;
    vs.view = r.m_view;
    vs.proj = proj;
    vs.params = vec4(sphere, static_cast<float>(fluid.first), 0.0f, 0.0f);
    ParticleFSConstants fs;
    fs.proj = proj;
    // Overlapping spheres count the same liquid several times: scale the sum of the
    // chords back to what one particle's share of space would give.
    const float spacing = 2.0f * radius;
    const float thicknessScale = spacing * spacing * spacing / (4.0f / 3.0f * math::kPi * sphere * sphere * sphere);
    fs.params = vec4(sphere, r.m_camera.nearPlane, r.m_camera.farPlane, thicknessScale);
    fs.size = vec4(1.0f / static_cast<float>(m_targetWidth), 1.0f / static_cast<float>(m_targetHeight), 0.0f, 0.0f);

    // 1. Nearest sphere surface per pixel.
    {
        SDL_GPUColorTargetInfo target{};
        target.texture = m_fluidDepth[0].texture;
        target.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = m_fluidZ.texture;
        depth.clear_depth = 1.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, &depth);
        SDL_BindGPUGraphicsPipeline(pass, m_depthPipeline);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &m_particleBuffer, 1);
        SDL_PushGPUVertexUniformData(cmd, 0, &vs, sizeof(vs));
        SDL_PushGPUFragmentUniformData(cmd, 0, &fs, sizeof(fs));
        SDL_GPUTextureSamplerBinding scene{r.m_sceneDepth.texture, r.m_pointClamp};
        SDL_BindGPUFragmentSamplers(pass, 0, &scene, 1);
        SDL_DrawGPUPrimitives(pass, 6, fluid.count, 0, 0);
        SDL_EndGPURenderPass(pass);
    }
    // 2. Thickness, at half resolution.
    {
        ParticleFSConstants half = fs;
        half.size = vec4(1.0f / static_cast<float>(m_thickness[0].width), 1.0f / static_cast<float>(m_thickness[0].height), 0.0f, 0.0f);
        SDL_GPUColorTargetInfo target{};
        target.texture = m_thickness[0].texture;
        target.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, m_thicknessPipeline);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &m_particleBuffer, 1);
        SDL_PushGPUVertexUniformData(cmd, 0, &vs, sizeof(vs));
        SDL_PushGPUFragmentUniformData(cmd, 0, &half, sizeof(half));
        SDL_GPUTextureSamplerBinding scene{r.m_sceneDepth.texture, r.m_pointClamp};
        SDL_BindGPUFragmentSamplers(pass, 0, &scene, 1);
        SDL_DrawGPUPrimitives(pass, 6, fluid.count, 0, 0);
        SDL_EndGPURenderPass(pass);
    }
    // 3. Smooth the depth: along x into the second target, along y back into the first.
    {
        const float pixelsPerMetre = 0.5f * static_cast<float>(m_targetHeight) * proj[1][1]; // at depth 1
        const float reach = sphere * kBlurReach * std::abs(pixelsPerMetre);
        const vec4 alongX(1.0f / static_cast<float>(m_targetWidth), 0.0f, reach, sphere * kBlurRange);
        const vec4 alongY(0.0f, 1.0f / static_cast<float>(m_targetHeight), reach, sphere * kBlurRange);
        r.fullscreen(cmd, m_blurPipeline, m_fluidDepth[1], {m_fluidDepth[0].texture}, &alongX, sizeof(alongX), 0, false, {r.m_pointClamp});
        r.fullscreen(cmd, m_blurPipeline, m_fluidDepth[0], {m_fluidDepth[1].texture}, &alongY, sizeof(alongY), 0, false, {r.m_pointClamp});
        // And the thickness, over about one particle spacing (at its half resolution).
        const float smooth = radius * kThicknessReach * std::abs(pixelsPerMetre) * 0.5f;
        const vec4 thickX(1.0f / static_cast<float>(m_thickness[0].width), 0.0f, smooth, 0.0f);
        const vec4 thickY(0.0f, 1.0f / static_cast<float>(m_thickness[0].height), smooth, 0.0f);
        r.fullscreen(cmd, m_smoothPipeline, m_thickness[1], {m_thickness[0].texture, m_fluidDepth[0].texture}, &thickX, sizeof(thickX), 0, false,
                     {r.m_linearClamp, r.m_pointClamp});
        r.fullscreen(cmd, m_smoothPipeline, m_thickness[0], {m_thickness[1].texture, m_fluidDepth[0].texture}, &thickY, sizeof(thickY), 0, false,
                     {r.m_linearClamp, r.m_pointClamp});
    }
    // 4. Shade it over the scene.
    {
        copyScene(cmd);
        CompositeConstants c;
        c.look = gpuLook(fluid.draw.look);
        c.shape = vec4(radius, 0.0f, 0.0f, 0.0f);
        SDL_GPUColorTargetInfo targets[2]{};
        targets[0].texture = r.m_hdr.texture;
        targets[0].load_op = SDL_GPU_LOADOP_LOAD;
        targets[0].store_op = SDL_GPU_STOREOP_STORE;
        targets[1].texture = r.m_sceneDepth.texture;
        targets[1].load_op = SDL_GPU_LOADOP_LOAD;
        targets[1].store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = r.m_depth.texture;
        depth.load_op = SDL_GPU_LOADOP_LOAD;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, targets, 2, &depth);
        SDL_BindGPUGraphicsPipeline(pass, m_compositePipeline);
        SDL_PushGPUFragmentUniformData(cmd, 0, r.m_frameData, r.m_frameDataSize);
        SDL_PushGPUFragmentUniformData(cmd, 1, &c, sizeof(c));
        SDL_GPUTextureSamplerBinding textures[8] = {
            {m_sceneColor.texture, r.m_linearClamp},
            {m_sceneDepth.texture, r.m_pointClamp},
            {r.m_probe.texture, r.m_trilinearClamp},
            {r.m_cascades.texture, r.m_pointClamp},
            {r.m_shadowMaps.texture, r.m_pointClamp},
            {r.m_history[r.m_historyIndex ^ 1u].texture, r.m_linearClamp},
            {m_fluidDepth[0].texture, r.m_pointClamp},
            {m_thickness[0].texture, r.m_linearClamp},
        };
        SDL_BindGPUFragmentSamplers(pass, 0, textures, 8);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }
    r.m_stats.drawCalls += 7;
    r.m_stats.triangles += fluid.count * 4;
    m_stats.fluids++;
    m_stats.particles += fluid.count;
}

} // namespace sd
