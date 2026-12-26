// The render passes of one frame, in order. See Renderer.h for the overview.
#include "core/Log.h"
#include "core/Profile.h"
#include "render/CloudNoise.h"
#include "render/Color.h"
#include "render/Renderer.h"
#include "render/FluidRenderer.h"
#include "render/TerrainRenderer.h"
#include "rhi/GpuDevice.h"
#include "rhi/GpuMemory.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

namespace sd {

namespace {

struct LightGPU {
    vec4 positionRadius;
    vec4 colorIntensity;
    vec4 directionCos;
    vec4 params; // cos inner, shadow slot, volumetric, source radius
};

// Mirrors cbuffer FrameFS in shaders/frame.hlsli.
struct FrameConstants {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    mat4 viewProjNoJitter;
    mat4 view;
    vec4 cameraPos;
    vec4 renderSize;
    vec4 ambient;
    vec4 fogColor;
    vec4 fogParams;
    vec4 fogParams2;
    vec4 fogNoise;
    vec4 options;
    vec4 options2;
    vec4 options3;
    vec4 jitter;
    vec4 temporal;
    vec4 depthOfField;
    vec4 probe;
    vec4 probeBoxMin;
    vec4 probeBoxMax;
    vec4 probeParams;
    vec4 sunDirection;
    vec4 sunColor;
    vec4 sunParams;
    vec4 cascadeSplits;
    vec4 cascadeTexel;
    vec4 cascadeDepth;
    mat4 cascadeMatrices[4];
    vec4 skyParams;
    vec4 groundColor;
    vec4 contactParams;
    vec4 cloudParams;
    vec4 cloudDrift;
    vec4 cloudColor;
    vec4 wetParams;
    vec4 wetLine;
    vec4 roomParams;
    vec4 roomMin[Environment::kMaxDarkRooms];
    vec4 roomMax[Environment::kMaxDarkRooms];
    vec4 skyMapParams;
    vec4 skyLight;
    vec4 fogSun;
    vec4 roomGrid[Environment::kMaxDarkRooms];
    vec4 sea;
    vec4 standOrigin; // the ground that things stand on (TerrainRenderer::Ground)
    vec4 standGrid;
    vec4 standHigh;
    vec4 standLow;
    LightGPU lights[Renderer::kMaxPointLights];
};
static_assert(sizeof(FrameConstants) <= 4096); // copied into Renderer::m_frameData

struct Plane {
    vec4 p;
};

// Frustum planes from a zero-to-one clip matrix (Gribb/Hartmann).
std::array<vec4, 6> frustumPlanes(const mat4& m) {
    auto row = [&](int i) { return vec4(m[0][i], m[1][i], m[2][i], m[3][i]); };
    std::array<vec4, 6> p{row(3) + row(0), row(3) - row(0), row(3) + row(1), row(3) - row(1), row(2), row(3) - row(2)};
    return p;
}

bool boxInFrustum(const std::array<vec4, 6>& planes, const AABB& b) {
    for (const vec4& pl : planes) {
        vec3 v{pl.x >= 0 ? b.max.x : b.min.x, pl.y >= 0 ? b.max.y : b.min.y, pl.z >= 0 ? b.max.z : b.min.z};
        if (pl.x * v.x + pl.y * v.y + pl.z * v.z + pl.w < 0.0f) return false;
    }
    return true;
}

bool boxTouchesSphere(const AABB& b, const vec3& c, float r) {
    vec3 q = glm::clamp(c, b.min, b.max);
    vec3 d = q - c;
    return glm::dot(d, d) <= r * r;
}

// Cube face view matrices for D3D/Vulkan cube addressing (image top = +V direction table).
mat4 cubeFaceView(int face, const vec3& p) {
    static const vec3 fwd[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const vec3 up[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    static const vec3 right[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}};
    const vec3 f = fwd[face], u = up[face], r = right[face];
    mat4 m(1.0f);
    m[0][0] = r.x; m[1][0] = r.y; m[2][0] = r.z;
    m[0][1] = u.x; m[1][1] = u.y; m[2][1] = u.z;
    m[0][2] = -f.x; m[1][2] = -f.y; m[2][2] = -f.z;
    m[3][0] = -glm::dot(r, p);
    m[3][1] = -glm::dot(u, p);
    m[3][2] = glm::dot(f, p);
    return m;
}

} // namespace

void Renderer::writeProbeConstants(void* frameConstants) const {
    FrameConstants& fc = *static_cast<FrameConstants*>(frameConstants);
    const bool on = m_probeReady && m_settings.reflectionProbe && m_env.reflections && m_probeMips > 1;
    fc.probe = vec4(m_probePos, on ? static_cast<float>(m_probeMips - 1) : 0.0f);
    const bool box = glm::all(glm::greaterThan(m_env.probeBoxMax, m_env.probeBoxMin));
    fc.probeBoxMin = vec4(m_env.probeBoxMin, box ? 1.0f : 0.0f);
    fc.probeBoxMax = vec4(m_env.probeBoxMax, 0.0f);
    fc.probeParams = vec4(std::max(m_env.reflectionIntensity, 0.0f), std::max(m_env.bounceLight, 0.0f), std::max(m_env.whitest, 0.0f), 0.0f);
}

void Renderer::updateFrameConstants() {
    FrameConstants fc{};
    fc.viewProj = m_viewProj;
    fc.invViewProj = m_invViewProj;
    fc.prevViewProj = m_prevViewProj;
    fc.viewProjNoJitter = m_viewProjNoJitter;
    fc.view = m_view;
    fc.cameraPos = vec4(m_camera.position, static_cast<float>(std::fmod(m_time, 3600.0)));
    fc.renderSize = vec4(static_cast<float>(m_rw), static_cast<float>(m_rh), 1.0f / m_rw, 1.0f / m_rh);
    fc.ambient = vec4(color::toLinear(m_env.ambient) * m_env.ambientIntensity,
                      m_env.falloff == LightFalloff::Smooth ? 1.0f : 0.0f);

    float density = m_env.fogDensity > 0.0f ? m_env.fogDensity : 3.912f / std::max(m_env.fogEnd - m_env.fogStart, 0.01f);
    const bool debugView = m_settings.debugView != RenderSettings::Debug::None;
    float fogMode = (!m_env.fog || debugView) ? 0.0f : (m_settings.volumetricFog ? 2.0f : 1.0f);
    fc.fogColor = vec4(color::toLinear(m_env.fogColor), density);
    fc.fogParams = vec4(m_env.fogStart, m_env.fogEnd, fogMode, static_cast<float>(m_lights.size()));
    fc.fogParams2 = vec4(std::clamp(m_env.fogAnisotropy, -0.95f, 0.95f), m_env.fogHeightFalloff, m_env.fogHeight,
                         m_env.fogLightScattering);
    vec3 drift = m_env.fogWind * static_cast<float>(std::fmod(m_time, 10000.0)) * m_env.fogNoiseScale;
    fc.fogNoise = vec4(drift, std::clamp(m_env.fogNoise, 0.0f, 1.0f));
    fc.options = vec4(m_settings.ssao ? 1.0f : 0.0f, m_settings.ssr ? 1.0f : 0.0f, m_settings.shadows ? 1.0f : 0.0f,
                      static_cast<float>(std::clamp(m_settings.ssrSteps, 4u, 128u)));
    const float softness = m_settings.shadowSoftness * std::max(m_env.shadowSoftness, 0.0f);
    fc.options2 = vec4(softness, static_cast<float>(m_frameIndex % 1024),
                       static_cast<float>(m_settings.debugView), static_cast<float>(std::clamp(m_settings.volumetricSteps, 4u, 128u)));
    fc.options3 = vec4(static_cast<float>(m_shadowRes), m_env.fogNoiseScale, m_settings.volumetricShadows ? 1.0f : 0.0f,
                       static_cast<float>(std::clamp(m_settings.ssaoSamples, 2u, 32u)));
    fc.jitter = vec4(m_jitter, m_camera.nearPlane, m_camera.farPlane);
    const PostProcess& pp = m_env.post;
    fc.temporal = vec4(m_resetHistory ? 0.0f : static_cast<float>(std::min(m_sinceReset, 1000u)), m_settings.antiAliasing == AntiAliasing::TAA ? 1.0f : 0.0f,
                       pp.motionBlur, m_settings.motionBlur ? std::clamp(pp.motionBlurTurn, 0.001f, 1.0f) : 0.0f);
    // Thin-lens circle of confusion in pixels: c = A * f / (s - f) * |1/s - 1/z| * s ... folded into one scale.
    const float f = pp.focalLength * 0.001f;
    const float apertureDiameter = f / std::max(pp.aperture, 0.5f);
    const float sensorHeight = 0.024f;
    const float pxPerMetre = static_cast<float>(m_rh) / sensorHeight;
    const float s = std::max(pp.autoFocus && m_settings.depthOfField ? autoFocusDistance() : pp.focusDistance, f * 1.1f);
    const float cocScale = apertureDiameter * f * s / (s - f) * pxPerMetre * 0.5f;
    fc.depthOfField = vec4(s, cocScale, 12.0f * m_rh / 1080.0f, m_settings.depthOfField ? 1.0f : 0.0f);
    writeProbeConstants(&fc);

    if (m_env.sun && m_env.sunIntensity > 0.0f && glm::length(m_env.sunDirection) > 1e-5f) {
        fc.sunDirection = vec4(-glm::normalize(m_env.sunDirection), 1.0f);
        fc.sunColor = vec4(color::toLinear(m_env.sunColor) * m_env.sunIntensity * math::kPi, std::max(m_env.sunVolumetric, 0.0f));
    }
    fc.sunParams = vec4(static_cast<float>(m_activeCascades), static_cast<float>(m_cascadeRes),
                        math::radians(std::max(m_env.sunAngle, 0.0f)) * 0.5f, softness);
    fc.cascadeSplits = m_cascadeSplits;
    fc.cascadeTexel = m_cascadeTexel;
    fc.cascadeDepth = m_cascadeDepth;
    for (u32 i = 0; i < kMaxCascades; ++i) fc.cascadeMatrices[i] = m_cascadeMatrices[i];
    fc.skyParams = vec4(skyVisible() ? 1.0f : 0.0f, std::max(m_env.skyIntensity, 0.0f), std::max(m_env.skyHaze, 0.0f),
                        m_settings.shadows && m_settings.sunShadows && m_env.sunShadows ? 1.0f : 0.0f);
    fc.groundColor = vec4(color::toLinear(m_env.groundColor), 0.0f);
    fc.contactParams = vec4(m_settings.contactShadows && !debugView ? 1.0f : 0.0f, 0.35f,
                            static_cast<float>(std::clamp(m_settings.contactShadowSteps, 2u, 32u)), 0.12f);

    const auto share = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    if (m_env.cloudCover > 0.0f && m_env.sky) {
        const vec2 moved = m_env.cloudOffset + m_env.cloudWind * static_cast<float>(std::fmod(m_time, 10000.0));
        fc.cloudParams = vec4(share(m_env.cloudCover), share(m_env.cloudDensity), 0.0f, share(m_env.cloudShadows));
        fc.cloudDrift = vec4(-moved, 1.0f / std::max(m_env.cloudScale, 1.0f), std::max(m_env.cloudHorizon, 0.1f)); // the noise goes back, so the clouds go forth
        fc.cloudColor = vec4(color::toLinear(m_env.cloudColor), 0.0f);
        fc.skyLight = vec4(share(m_env.skyLight), m_env.fogOfSky && m_env.fog ? 1.0f : 0.0f,
                           std::tan(math::radians(std::clamp(m_env.cloudBreak, 0.0f, 45.0f))), share(m_env.cloudBreakOpen) * 2.4f);
        if (glm::length(m_env.fogSunColor) > 0.0f) fc.fogSun = vec4(color::toLinear(m_env.fogSunColor), std::max(m_env.fogSunNarrow, 0.1f));
    }
    fc.wetParams = vec4(share(m_env.wetness), share(m_env.puddles), share(m_env.rain), std::max(m_env.puddleScale, 0.01f));
    fc.wetLine = vec4(m_env.wetLine, std::max(m_env.wetLineSoft, 0.01f), share(m_env.wetLineStrength), share(m_env.wetLinePuddles));
    if (const TerrainRenderer::Ground g = m_terrain->ground(); g.height) {
        fc.standOrigin = vec4(g.origin, g.heightScale);
        fc.standGrid = vec4(1.0f / g.size, g.invResolution, 1.0f);
        fc.standHigh = vec4(g.high, 0.0f);
        fc.standLow = vec4(g.low, 0.0f);
    }
    fc.sea = vec4(m_fluid ? m_fluid->seaLevel() : -1.0e6f, 0.0f, 0.0f, 0.0f);
    const int rooms = std::clamp(m_env.darkRoomCount, 0, Environment::kMaxDarkRooms);
    fc.roomParams.x = static_cast<float>(rooms);
    for (int i = 0; i < rooms; ++i) {
        const Environment::DarkRoom& room = m_env.darkRooms[static_cast<size_t>(i)];
        fc.roomMin[i] = vec4(room.box.min, share(room.dark));
        fc.roomMax[i] = vec4(room.box.max, room.pits);
        if (room.daylight) fc.roomGrid[i] = vec4(vec3(room.daylight->counts), 1.0f);
    }

    for (size_t i = 0; i < m_lights.size(); ++i) {
        const PointLight& l = m_lights[i];
        LightGPU& g = fc.lights[i];
        g.positionRadius = vec4(l.position, l.radius);
        g.colorIntensity = vec4(color::toLinear(l.color), l.intensity);
        float cosOuter = -2.0f, cosInner = 1.0f;
        if (l.spotAngle > 0.0f && l.spotAngle < 179.0f) {
            float half = math::radians(l.spotAngle * 0.5f);
            cosOuter = std::cos(half);
            cosInner = std::cos(half * (1.0f - std::clamp(l.spotSoftness, 0.01f, 1.0f)));
        }
        vec3 dir = glm::length(l.direction) > 1e-5f ? glm::normalize(l.direction) : vec3(0, -1, 0);
        g.directionCos = vec4(dir, cosOuter);
        float slot = -1.0f;
        for (size_t s2 = 0; s2 < m_shadowSlots.size(); ++s2)
            if (m_shadowSlots[s2].light == static_cast<int>(i)) slot = static_cast<float>(s2);
        if (!l.castShadows || !m_settings.shadows) slot = -2.0f; // ray tracing: no shadow at all, not just no map
        g.params = vec4(cosInner, slot, std::max(l.volumetric, 0.0f), std::max(l.sourceRadius, 0.0f));
    }
    std::memcpy(m_frameData, &fc, sizeof(fc));
    m_frameDataSize = sizeof(fc);
}

void Renderer::fullscreen(SDL_GPUCommandBuffer* cmd, SDL_GPUGraphicsPipeline* pipeline, const Target& dst,
                          std::initializer_list<SDL_GPUTexture*> textures, const void* uniforms, u32 uniformSize,
                          u32 dstLevel, bool load, std::initializer_list<SDL_GPUSampler*> samplers, std::initializer_list<SDL_Rect> only) {
    SDL_GPUColorTargetInfo ci{};
    ci.texture = dst.texture;
    ci.mip_level = dstLevel;
    ci.load_op = load ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_GPUTextureSamplerBinding b[12];
    u32 n = 0;
    auto sIt = samplers.begin();
    for (SDL_GPUTexture* t : textures) {
        SDL_GPUSampler* s = m_linearClamp;
        if (sIt != samplers.end()) {
            if (*sIt) s = *sIt;
            ++sIt;
        }
        b[n++] = {t, s};
    }
    if (n) SDL_BindGPUFragmentSamplers(pass, 0, b, n);
    if (uniforms && uniformSize) SDL_PushGPUFragmentUniformData(cmd, 0, uniforms, uniformSize);
    if (only.size() == 0) SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    for (const SDL_Rect& part : only) {
        SDL_SetGPUScissor(pass, &part);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
    m_stats.drawCalls += std::max(static_cast<u32>(only.size()), 1u);
}

namespace {
constexpr float kSpeck = 2.0f;      // texels: what is smaller than this leaves no mark in a shadow map,
constexpr float kProbeSpeck = 6.0f; // and than this in the probe, which is blurred

// How many texels a box is across, on the face of a cube map with `res` of them, seen from `from`.
float texelsAcross(const AABB& b, const vec3& from, float res) {
    const float distance = glm::length(from - glm::clamp(from, b.min, b.max));
    return distance > 0.0f ? glm::length(b.max - b.min) / distance * 0.5f * res : res;
}

void hashWords(u64& h, const void* data, size_t bytes) { // whole u32s
    const u8* p = static_cast<const u8*>(data);
    for (size_t i = 0; i + 4 <= bytes; i += 4) {
        u32 w;
        std::memcpy(&w, p + i, 4);
        h = (h ^ w) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 29;
    }
}
} // namespace

// Identifies everything that reaches a shadow cube: the meshes, where they are and how they
// are posed. An instance outside the light's range can't leave a mark (its depth clamps to
// "far"), so whatever happens out there doesn't count.
u64 Renderer::shadowCasters(const std::vector<const Batch*>& casters, const vec3& position, float range) const {
    u64 h = 0xCBF29CE484222325ull;
    for (const Batch* b : casters) {
        const u64 mesh = b->mesh->id();
        for (u32 i = b->firstInstance; i < b->firstInstance + b->count; ++i) {
            const mat4& model = m_orderedInstances[i].model;
            if (b->count > 1 && !boxTouchesSphere(geom::transformBounds(b->mesh->bounds(), model), position, range)) continue;
            hashWords(h, &mesh, sizeof(mesh));
            hashWords(h, &model, sizeof(model));
        }
        if (b->firstJoint != kNotSkinned)
            hashWords(h, &m_joints[b->firstJoint], std::min(b->mesh->jointBounds().size(), m_joints.size() - b->firstJoint) * sizeof(mat4));
    }
    m_terrain->hashCasters(position, range, [&](const void* data, size_t bytes) { hashWords(h, data, bytes); });
    return h;
}

// 1. Shadow cube maps for the selected lights. Most lights and what stands around them don't
// move, so a cube is kept until something in it does.
void Renderer::passShadows(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& all) {
    SD_PROFILE_SCOPE("Point shadows");
    std::vector<const Batch*> casters, visible;
    for (size_t s = 0; s < m_shadowSlots.size(); ++s) {
        ShadowSlot& slot = m_shadowSlots[s];
        if (slot.light < 0) continue;
        const mat4 faceProj = math::perspective(math::radians(90.0f), 1.0f, 0.02f, std::max(slot.range, 0.05f));
        casters.clear();
        const auto reaches = [&](const Batch& b) {
            if (!boxTouchesSphere(b.worldBounds, slot.position, slot.range) || texelsAcross(b.worldBounds, slot.position, static_cast<float>(m_shadowRes)) < kSpeck) return false;
            for (u32 i = b.firstInstance; b.count > 1 && i < b.firstInstance + b.count; ++i) // its copies can be far apart
                if (boxTouchesSphere(geom::transformBounds(b.mesh->bounds(), m_orderedInstances[i].model), slot.position, slot.range)) return true;
            return b.count == 1;
        };
        for (const Batch& b : all)
            if (reaches(b)) casters.push_back(&b);
        const u64 content = shadowCasters(casters, slot.position, slot.range);
        if (slot.drawn && slot.casters == content) continue;
        slot.drawn = true;
        slot.casters = content;
        m_stats.shadowCubes++;

        for (int face = 0; face < 6; ++face) {
            const mat4 view = cubeFaceView(face, slot.position);
            const mat4 vp = faceProj * view;
            const auto planes = frustumPlanes(vp);
            SDL_GPUDepthStencilTargetInfo d{};
            d.texture = m_shadowMaps.texture;
            d.clear_depth = 1.0f;
            d.load_op = SDL_GPU_LOADOP_CLEAR;
            d.store_op = SDL_GPU_STOREOP_STORE;
            d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
            d.layer = static_cast<Uint8>(s * 6 + face);
            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &d);
            // The corner of a face is 54.7 degrees from its middle: a cone that does not come that near has no light there.
            const vec3 ahead(-view[0][2], -view[1][2], -view[2][2]);
            const float off = glm::degrees(std::acos(std::clamp(glm::dot(ahead, slot.direction), -1.0f, 1.0f)));
            if (slot.angle > 0.0f && off > 0.5f * slot.angle + 56.0f) {
                SDL_EndGPURenderPass(pass);
                continue;
            }
            vec4 lightPos(slot.position, slot.range);
            visible.clear();
            for (const Batch* b : casters)
                if (boxInFrustum(planes, b->worldBounds)) visible.push_back(b);
            // Lights can arrive before the first mesh has allocated the instance buffer.
            if (!visible.empty()) {
                SDL_BindGPUGraphicsPipeline(pass, m_shadowPipeline);
                SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
                SDL_PushGPUFragmentUniformData(cmd, 0, &lightPos, sizeof(lightPos));
                drawBatches(pass, cmd, visible, vp, false, 0, {m_shadowPipeline, m_skinnedShadowPipeline});
            }
            if (!m_terrain->empty()) {
                TerrainRenderer::PassInfo ti;
                ti.pass = TerrainRenderer::Pass::PointShadow;
                ti.viewProj = vp;
                ti.light = lightPos;
                m_terrain->draw(pass, cmd, ti);
            }
            m_stats.shadowDraws += static_cast<u32>(visible.size());
            SDL_EndGPURenderPass(pass);
        }
    }
}

// Sun cascades: split the view into ranges (practical split scheme), wrap each range in a
// sphere, and fit a light-space ortho box around it. The box is snapped to whole shadow
// texels and its size depends only on the sphere, so shadows don't shimmer as the camera
// turns or moves. The box reaches back to the farthest shadow caster up-sun.
void Renderer::setupCascades(const std::vector<Batch>& casters) {
    m_activeCascades = 0;
    m_cascadeSplits = vec4(0.0f);
    if (!m_env.sun || !m_env.sunShadows || !m_settings.sunShadows || !m_settings.shadows || m_env.sunIntensity <= 0.0f ||
        glm::length(m_env.sunDirection) < 1e-5f)
        return;
    const u32 count = std::min(m_cascadeLayers, kMaxCascades);
    const vec3 dir = glm::normalize(m_env.sunDirection);
    const vec3 up = std::abs(dir.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    const float distance = m_env.shadowDistance > 0.0f ? m_env.shadowDistance : m_settings.shadowDistance;

    // Extent of the casters along the light, to pull each box's near plane back far enough.
    float casterMin = 0.0f;
    bool anyCaster = false;
    for (const Batch& b : casters) {
        const vec3 c = (b.worldBounds.min + b.worldBounds.max) * 0.5f;
        const vec3 e = (b.worldBounds.max - b.worldBounds.min) * 0.5f;
        const float d = glm::dot(c, dir);
        const float r = std::abs(e.x * dir.x) + std::abs(e.y * dir.y) + std::abs(e.z * dir.z);
        casterMin = anyCaster ? std::min(casterMin, d - r) : d - r;
        anyCaster = true;
    }
    if (AABB tb; m_terrain->casterBounds(tb)) {
        // A terrain is huge: only the part that can shade the view matters, so reach back
        // from the camera by its height range instead of to its far corner.
        const float span = (tb.max.y - tb.min.y) / std::max(std::abs(dir.y), 0.1f);
        const float d = glm::dot(m_camera.position, dir) - span - distance;
        casterMin = anyCaster ? std::min(casterMin, d) : d;
        anyCaster = true;
    }
    if (!anyCaster) return;

    const float nearPlane = m_camera.nearPlane;
    const float farPlane = std::min(std::max(distance, nearPlane + 1.0f), m_camera.farPlane);
    const float aspect = static_cast<float>(m_rw) / static_cast<float>(m_rh);
    const float tanY = std::tan(m_camera.fovY * 0.5f), tanX = tanY * aspect;
    const vec3 camF = m_camera.forward(), camR = m_camera.right(), camU = m_camera.up();
    const float res = static_cast<float>(m_cascadeRes);

    float splitNear = nearPlane;
    for (u32 i = 0; i < count; ++i) {
        const float t = static_cast<float>(i + 1) / static_cast<float>(count);
        const float logSplit = nearPlane * std::pow(farPlane / nearPlane, t);
        const float linSplit = nearPlane + (farPlane - nearPlane) * t;
        const float splitFar = glm::mix(linSplit, logSplit, 0.8f);

        // Bounding sphere of the slice of the view frustum.
        vec3 corners[8];
        int k = 0;
        for (float z : {splitNear, splitFar})
            for (float sy : {-1.0f, 1.0f})
                for (float sx : {-1.0f, 1.0f})
                    corners[k++] = m_camera.position + camF * z + camR * (sx * tanX * z) + camU * (sy * tanY * z);
        vec3 center(0.0f);
        for (const vec3& c : corners) center += c;
        center /= 8.0f;
        float radius = 0.0f;
        for (const vec3& c : corners) radius = std::max(radius, glm::length(c - center));
        radius = std::ceil(radius * 16.0f) / 16.0f;

        // Snap the centre to the texel grid in light space.
        const mat4 lightRot = math::lookAt(vec3(0.0f), dir, up);
        const float texel = 2.0f * radius / res;
        vec3 lc = vec3(lightRot * vec4(center, 1.0f));
        lc.x = std::floor(lc.x / texel) * texel;
        lc.y = std::floor(lc.y / texel) * texel;
        center = vec3(glm::inverse(lightRot) * vec4(lc, 1.0f));

        // Depth range: from the farthest caster up-sun to the far side of the sphere.
        const float cd = glm::dot(center, dir);
        const float back = std::max(cd - casterMin, radius) + 1.0f;
        const float front = radius;
        const vec3 eye = center - dir * back;
        const mat4 view = math::lookAt(eye, center, up);
        const mat4 proj = glm::orthoRH_ZO(-radius, radius, -radius, radius, 0.0f, back + front);
        m_cascadeMatrices[i] = proj * view;
        m_cascadeSplits[static_cast<int>(i)] = splitFar;
        m_cascadeTexel[static_cast<int>(i)] = texel;
        m_cascadeDepth[static_cast<int>(i)] = 1.0f / (back + front);
        splitNear = splitFar;
    }
    m_activeCascades = count;
}

// 1a. Sun cascades: depth only.
void Renderer::passSunShadows(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& casters) {
    SD_PROFILE_SCOPE("Sun shadows");
    const u32 before = m_stats.shadowDraws;
    for (u32 i = 0; i < m_activeCascades; ++i) {
        const mat4& vp = m_cascadeMatrices[i];
        const auto planes = frustumPlanes(vp);
        std::vector<const Batch*> visible;
        const float speck = kSpeck * m_cascadeTexel[static_cast<int>(i)];
        for (const Batch& b : casters)
            if (glm::length(b.worldBounds.max - b.worldBounds.min) >= speck && boxInFrustum(planes, b.worldBounds)) visible.push_back(&b);
        SDL_GPUDepthStencilTargetInfo d{};
        d.texture = m_cascades.texture;
        d.clear_depth = 1.0f;
        d.load_op = SDL_GPU_LOADOP_CLEAR;
        d.store_op = SDL_GPU_STOREOP_STORE;
        d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        d.layer = static_cast<Uint8>(i);
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &d);
        if (!m_terrain->empty()) {
            TerrainRenderer::PassInfo ti;
            ti.pass = TerrainRenderer::Pass::SunShadow;
            ti.viewProj = vp;
            m_terrain->draw(pass, cmd, ti);
        }
        if (!visible.empty()) {
            SDL_BindGPUGraphicsPipeline(pass, m_sunShadowPipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
            drawBatches(pass, cmd, visible, vp, false, 0, {m_sunShadowPipeline, m_skinnedSunShadowPipeline});
            m_stats.shadowDraws += static_cast<u32>(visible.size());
        }
        SDL_EndGPURenderPass(pass);
    }
    m_stats.sunShadowDraws = m_stats.shadowDraws - before;
}

// 1b. Reflection probe: render the scene around the probe into a cube, one face per frame
// (all six at once when there is no usable capture), then prefilter it by roughness.
void Renderer::passProbe(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque) {
    SD_PROFILE_SCOPE("Probe");
    if (!m_settings.reflectionProbe || !m_env.reflections || m_probeMips <= 1) return;
    // Baked probes in use and the realtime capture switched off: keep the last capture (if any).
    if (!m_env.realtimeProbe && m_stats.localProbes > 0) return;
    const vec3 target = m_env.probeFollowsCamera ? m_camera.position : m_env.probePosition;
    int faces = 1;
    if (!m_probeReady || m_resetHistory || glm::distance(target, m_probePos) > 3.0f) {
        faces = 6;
        m_probeFace = 0;
    }
    if (m_probeFace == 0) m_probeCapturePos = target;

    for (int k = 0; k < faces; ++k) {
        renderProbeFace(cmd, opaque, m_probeRaw.texture, m_probeDepth.texture, m_probeFace, m_probeCapturePos, m_probeRes);
        m_probeFace++;
    }
    if (m_probeFace < 6) return;

    // All six faces captured: mips for cheap wide reads, then one GGX convolution per mip.
    m_probeFace = 0;
    prefilterProbe(cmd, m_probeRaw.texture, m_probe.texture, m_probeRes, m_probeMips);
    m_probePos = m_probeCapturePos;
    m_probeReady = true;
    // The lighting passes read the frame constants after this: point them at the new capture.
    FrameConstants fc;
    std::memcpy(&fc, m_frameData, sizeof(fc));
    writeProbeConstants(&fc);
    std::memcpy(m_frameData, &fc, sizeof(fc));
}

// One face of a probe capture: the frame's opaque meshes lit by the probe shader (no
// screen-space effects), the sky behind them. Shared by the camera probe and bakes.
void Renderer::renderProbeFace(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque, SDL_GPUTexture* cube,
                               SDL_GPUTexture* depth, int face, const vec3& position, u32 size) {
    FrameConstants base;
    std::memcpy(&base, m_frameData, sizeof(base));
    const float nearPlane = 0.05f;
    const float farPlane = std::clamp(m_camera.farPlane, 1.0f, 500.0f);
    const mat4 proj = math::perspective(math::radians(90.0f), 1.0f, nearPlane, farPlane);
    const vec3 clear = color::toLinear(m_env.clearColor);
    const float res = static_cast<float>(size);

    const mat4 view = cubeFaceView(face, position);
    const mat4 vp = proj * view;
    FrameConstants fc = base;
    fc.viewProj = fc.viewProjNoJitter = fc.prevViewProj = vp;
    fc.invViewProj = glm::inverse(vp);
    fc.view = view;
    fc.cameraPos = vec4(position, base.cameraPos.w);
    fc.renderSize = vec4(res, res, 1.0f / res, 1.0f / res);
    fc.options.x = 0.0f;  // no SSAO
    fc.options.y = 0.0f;  // no SSR
    fc.options2.z = 0.0f; // no debug view
    fc.fogParams.z = base.fogParams.z > 0.5f ? 1.0f : 0.0f; // volumetric fog -> analytic
    fc.jitter = vec4(0.0f, 0.0f, nearPlane, farPlane);
    fc.cloudParams.z = fc.cloudParams.x > 0.0f ? 1.0f : 0.0f; // no sun's disk between the clouds (sky.frag.hlsl)

    SDL_GPUColorTargetInfo ci{};
    ci.texture = cube;
    ci.layer_or_depth_plane = static_cast<u32>(face);
    ci.clear_color = {clear.r, clear.g, clear.b, 1.0f};
    ci.load_op = SDL_GPU_LOADOP_CLEAR;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = depth;
    d.clear_depth = 1.0f;
    d.load_op = SDL_GPU_LOADOP_CLEAR;
    d.store_op = SDL_GPU_STOREOP_DONT_CARE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &d);
    drawSky(pass, cmd, &fc, sizeof(fc));
    if (!m_terrain->empty()) {
        SDL_GPUTextureSamplerBinding shared[5] = {{m_shadowMaps.texture, m_pointClamp},
                                                  {m_probe.texture, m_trilinearClamp},
                                                  {m_cascades.texture, m_pointClamp},
                                                  {m_skyMap.texture, m_trilinearClamp},
                                                  {m_roomLight.texture, m_linearClamp}};
        TerrainRenderer::PassInfo ti;
        ti.pass = TerrainRenderer::Pass::Probe;
        ti.viewProj = vp;
        ti.viewPosition = position;
        ti.shared = shared;
        ti.sharedCount = 5;
        ti.frame = &fc;
        ti.frameSize = sizeof(fc);
        m_terrain->draw(pass, cmd, ti);
    }
    if (!opaque.empty()) {
        const auto planes = frustumPlanes(vp);
        std::vector<const Batch*> visible;
        for (const Batch& b : opaque)
            if (texelsAcross(b.worldBounds, position, res) >= kProbeSpeck && boxInFrustum(planes, b.worldBounds)) visible.push_back(&b);
        SDL_BindGPUGraphicsPipeline(pass, m_probePipeline);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &fc, sizeof(fc));
        // The previous capture lights this one: bounce light builds up over a few cycles.
        SDL_GPUTextureSamplerBinding shared[5] = {{m_shadowMaps.texture, m_pointClamp},
                                                  {m_probe.texture, m_trilinearClamp},
                                                  {m_cascades.texture, m_pointClamp},
                                                  {m_skyMap.texture, m_trilinearClamp},
                                                  {m_roomLight.texture, m_linearClamp}};
        SDL_BindGPUFragmentSamplers(pass, 5, shared, 5);
        drawBatches(pass, cmd, visible, vp, true, 0, {m_probePipeline, m_skinnedProbePipeline});
        m_stats.probeDraws += static_cast<u32>(visible.size());
    }
    SDL_EndGPURenderPass(pass);
}

// Mips of the raw capture for cheap wide reads, then one GGX convolution per mip of `filtered`.
void Renderer::prefilterProbe(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* raw, SDL_GPUTexture* filtered, u32 size, u32 mips) {
    SDL_GenerateMipmapsForGPUTexture(cmd, raw);
    const float rawMips = static_cast<float>(std::bit_width(size));
    const float res = static_cast<float>(size);
    for (u32 level = 0; level < mips; ++level) {
        const float roughness = mips > 1 ? static_cast<float>(level) / static_cast<float>(mips - 1) : 0.0f;
        for (u32 face = 0; face < 6; ++face) {
            SDL_GPUColorTargetInfo ci{};
            ci.texture = filtered;
            ci.mip_level = level;
            ci.layer_or_depth_plane = face;
            ci.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ci.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(pass, m_probeFilterPipeline);
            SDL_GPUTextureSamplerBinding src{raw, m_trilinearClamp};
            SDL_BindGPUFragmentSamplers(pass, 0, &src, 1);
            const vec4 params(static_cast<float>(face), roughness, res, rawMips);
            SDL_PushGPUFragmentUniformData(cmd, 0, &params, sizeof(params));
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        }
    }
}

SDL_GPUTextureSamplerBinding Renderer::standHeight() const {
    SDL_GPUTexture* heights = m_terrain->ground().height;
    return {heights ? heights : m_white->handle(), m_linearClamp};
}

// 2. Depth + normals (+ readable depth copy).
void Renderer::passPrepass(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque) {
    SD_PROFILE_SCOPE("Prepass");
    SDL_GPUColorTargetInfo ci[5]{};
    ci[0].texture = m_normals.texture;
    ci[0].clear_color = {0, 0, 1, 0};
    ci[0].load_op = SDL_GPU_LOADOP_CLEAR;
    ci[0].store_op = SDL_GPU_STOREOP_STORE;
    ci[1].texture = m_sceneDepth.texture;
    ci[1].clear_color = {1, 1, 1, 1};
    ci[1].load_op = SDL_GPU_LOADOP_CLEAR;
    ci[1].store_op = SDL_GPU_STOREOP_STORE;
    if (m_gbufferOn) { // ray tracing, DLSS
        const Target* extra[3] = {&m_gAlbedo, &m_gEmissive, &m_gMotion};
        for (int i = 0; i < 3; ++i) {
            ci[2 + i].texture = extra[i]->texture;
            ci[2 + i].load_op = SDL_GPU_LOADOP_CLEAR;
            ci[2 + i].store_op = SDL_GPU_STOREOP_STORE;
        }
    }
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_depth.texture;
    d.clear_depth = 1.0f;
    d.load_op = SDL_GPU_LOADOP_CLEAR;
    d.store_op = SDL_GPU_STOREOP_STORE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, ci, m_gbufferOn ? 5 : 2, &d);
    if (!m_terrain->empty()) {
        TerrainRenderer::PassInfo ti;
        ti.pass = m_gbufferOn ? TerrainRenderer::Pass::GBuffer : TerrainRenderer::Pass::Prepass;
        ti.viewProj = m_viewProj;
        ti.viewPosition = m_camera.position;
        ti.frame = m_frameData;
        ti.frameSize = m_frameDataSize;
        m_terrain->draw(pass, cmd, ti);
    }
    if (!opaque.empty()) {
        const auto planes = frustumPlanes(m_viewProj);
        std::vector<const Batch*> visible;
        for (const Batch& b : opaque)
            if (boxInFrustum(planes, b.worldBounds)) visible.push_back(&b);
        const MeshPipelines pipelines = m_gbufferOn ? MeshPipelines{m_gbufferPipeline, m_skinnedGbufferPipeline, true}
                                                    : MeshPipelines{m_prepassPipeline, m_skinnedPrepassPipeline};
        SDL_BindGPUGraphicsPipeline(pass, pipelines.base);
        bindMeshBuffers(pass, false, pipelines.motion);
        if (m_gbufferOn) {
            SDL_PushGPUFragmentUniformData(cmd, 0, m_frameData, m_frameDataSize);
            const SDL_GPUTextureSamplerBinding stand = standHeight();
            SDL_BindGPUFragmentSamplers(pass, 5, &stand, 1);
        }
        drawBatches(pass, cmd, visible, m_viewProj, true, 0, pipelines);
    }
    SDL_EndGPURenderPass(pass);
}

// 2b. How far what moves by itself has moved on the screen since last frame.
void Renderer::passMotion(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque) {
    if (!m_moversOn) return;
    SD_PROFILE_SCOPE("Motion");
    std::vector<const Batch*> movers;
    const auto planes = frustumPlanes(m_viewProj);
    for (const Batch& b : opaque)
        if (b.moves && boxInFrustum(planes, b.worldBounds)) movers.push_back(&b);
    SDL_GPUColorTargetInfo ci{};
    ci.texture = m_motion.texture;
    ci.clear_color = {100, 100, 0, 0}; // nothing here moves by itself
    ci.load_op = SDL_GPU_LOADOP_CLEAR;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_depth.texture;
    d.load_op = SDL_GPU_LOADOP_LOAD;
    d.store_op = SDL_GPU_STOREOP_STORE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &d);
    if (!movers.empty() && m_prevInstanceBuffer) {
        const MeshPipelines pipelines{m_motionPipeline, m_skinnedMotionPipeline, true};
        SDL_BindGPUGraphicsPipeline(pass, pipelines.base);
        bindMeshBuffers(pass, false, true);
        const struct {
            mat4 last;
            vec4 screen;
        } u{m_prevViewProj, vec4(1.0f / static_cast<float>(m_rw), 1.0f / static_cast<float>(m_rh), m_jitter)};
        SDL_PushGPUFragmentUniformData(cmd, 0, &u, sizeof(u));
        drawBatches(pass, cmd, movers, m_viewProj, false, 0, pipelines);
    }
    SDL_EndGPURenderPass(pass);
}

// 3. SSAO at half resolution, then a depth-aware blur.
void Renderer::passSSAO(SDL_GPUCommandBuffer* cmd) {
    if (!m_settings.ssao) return;
    struct {
        vec4 middle[kMaxUndersides]{}, across[kMaxUndersides]{}, along[kMaxUndersides]{};
    } under;
    const auto away = [&](const Underside& u) { return glm::length(u.middle - m_camera.position); };
    if (!m_settings.undersideShade) m_undersides.clear();
    std::ranges::sort(m_undersides, {}, away);
    for (size_t i = 0; i < std::min<size_t>(m_undersides.size(), kMaxUndersides); ++i) {
        Underside u = m_undersides[i];
        vec3 up = glm::cross(u.across, u.along);
        if (up.y < 0.0f) { // the shader wants it this way round
            u.across = -u.across;
            up = -up;
        }
        under.middle[i] = vec4(u.middle, 4.0f * glm::length(up));
        under.across[i] = vec4(u.across, 0.0f);
        under.along[i] = vec4(u.along, 0.0f);
    }
    SDL_PushGPUFragmentUniformData(cmd, 1, &under, sizeof(under));
    fullscreen(cmd, m_ssaoPipeline, m_ssao, {m_sceneDepth.texture, m_normals.texture}, m_frameData, m_frameDataSize, 0,
               false, {m_pointClamp, m_pointClamp});
    fullscreen(cmd, m_ssaoBlurPipeline, m_ssaoBlur, {m_ssao.texture, m_sceneDepth.texture}, m_frameData,
               m_frameDataSize, 0, false, {m_linearClamp, m_pointClamp});
}

void Renderer::drawSky(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const void* frameConstants, u32 size) {
    if (!skyVisible()) return;
    SDL_BindGPUGraphicsPipeline(pass, m_skyPipeline);
    SDL_PushGPUFragmentUniformData(cmd, 0, frameConstants, size);
    const SDL_GPUTextureSamplerBinding map{m_skyMap.texture, m_trilinearClamp};
    SDL_BindGPUFragmentSamplers(pass, 0, &map, 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    m_stats.drawCalls++;
}

void Renderer::createCloudNoise() {
    SDL_GPUDevice* dev = m_device.handle();
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_3D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = info.height = info.layer_count_or_depth = kCloudNoiseSize;
    info.num_levels = static_cast<u32>(std::bit_width(kCloudNoiseSize));
    m_cloudNoise.texture = createGpuTexture(dev, &info, true);
    m_cloudNoise.width = m_cloudNoise.height = kCloudNoiseSize;
    if (!m_cloudNoise.texture) {
        SD_ERROR("Cloud noise texture creation failed: {}", SDL_GetError());
        return;
    }
    m_cloudNoiseJob.finish();
    const std::vector<u8> texels = std::move(*m_cloudNoiseTexels);
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = static_cast<u32>(texels.size());
    SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(dev, &ti);
    if (!upload) return;
    std::memcpy(SDL_MapGPUTransferBuffer(dev, upload, false), texels.data(), texels.size());
    SDL_UnmapGPUTransferBuffer(dev, upload);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    u32 at = 0;
    for (u32 level = 0, n = kCloudNoiseSize; n > 0; ++level, n /= 2) {
        const SDL_GPUTextureTransferInfo from{.transfer_buffer = upload, .offset = at, .pixels_per_row = 0, .rows_per_layer = 0};
        SDL_GPUTextureRegion to{};
        to.texture = m_cloudNoise.texture;
        to.mip_level = level;
        to.w = to.h = to.d = n;
        SDL_UploadToGPUTexture(copy, &from, &to, false);
        at += n * n * n * 4u;
    }
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(dev, upload);
}

void Renderer::ensureRoomLight() {
    if (m_roomLight.texture) return;
    constexpr ivec3 most = Environment::kMaxRoomPoints;
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_3D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<u32>(most.x);
    info.height = static_cast<u32>(most.y);
    info.layer_count_or_depth = static_cast<u32>(most.z * Environment::kMaxDarkRooms);
    info.num_levels = 1;
    m_roomLight.texture = createGpuTexture(m_device.handle(), &info, true);
}

// The daylight in the dark rooms, whenever one of them is another room than before.
void Renderer::uploadRoomLight(SDL_GPUCommandBuffer* cmd) {
    constexpr ivec3 most = Environment::kMaxRoomPoints;
    SDL_GPUDevice* dev = m_device.handle();
    ensureRoomLight();
    if (!m_roomLight.texture) return;
    for (int i = 0; i < m_env.darkRoomCount && i < Environment::kMaxDarkRooms; ++i) {
        const auto& lit = m_env.darkRooms[static_cast<size_t>(i)].daylight;
        auto& held = m_roomLit[static_cast<size_t>(i)];
        if (!lit || lit == held) continue;
        held = lit;
        const ivec3 n = lit->counts;
        if (glm::any(glm::greaterThan(n, most)) || glm::any(glm::lessThan(n, ivec3(1))) || lit->points.size() < static_cast<size_t>(n.x) * n.y * n.z * 4) continue;
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = static_cast<u32>(n.x * n.y * n.z * 4);
        SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(dev, &ti);
        if (!upload) return;
        std::memcpy(SDL_MapGPUTransferBuffer(dev, upload, false), lit->points.data(), ti.size);
        SDL_UnmapGPUTransferBuffer(dev, upload);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureTransferInfo from{.transfer_buffer = upload, .offset = 0, .pixels_per_row = 0, .rows_per_layer = 0};
        SDL_GPUTextureRegion to{};
        to.texture = m_roomLight.texture;
        to.z = static_cast<u32>(i * most.z);
        to.w = static_cast<u32>(n.x), to.h = static_cast<u32>(n.y), to.d = static_cast<u32>(n.z);
        SDL_UploadToGPUTexture(copy, &from, &to, false);
        SDL_EndGPUCopyPass(copy);
        SDL_ReleaseGPUTransferBuffer(dev, upload);
    }
}

// The next picture of the sky, a share of it, or all of it when the sky has jumped (a cut, a new scene).
void Renderer::passSkyMap(SDL_GPUCommandBuffer* cmd) {
    uploadRoomLight(cmd);
    const bool sky = skyVisible() && m_skyMapPipeline && m_skyLightPipeline;
    const bool clouds = sky && m_env.cloudCover > 0.0f;
    const u32 size = clouds ? std::clamp(m_settings.skyMapSize, 256u, 2048u) : sky ? 256u : 1u;
    const int shares = kSkyMapShares * (size > 1024u ? 4 : 1); // a finer one takes longer, not more of a frame
    const u32 mips = size > 1u ? static_cast<u32>(std::bit_width(size / kSkyLightSize)) : 1u; // down to the light on surfaces
    FrameConstants now, seen{};
    std::memcpy(&now, m_frameData, sizeof(now));

    bool all = m_skyMap.width != size;
    if (all) {
        for (Target* t : {&m_skyMap, &m_skyMapNext}) {
            if (t->texture) m_retired.push_back({t->texture, m_frameIndex});
            *t = makeTarget(size, size, m_hdrFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, mips);
        }
        if (!m_skyLight.texture) m_skyLight = makeTarget(kSkyLightSize, kSkyLightSize, m_hdrFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (!m_skyMap.texture || !m_skyMapNext.texture || !m_skyLight.texture) return;
    }
    if (!sky) {
        if (!all) return;
        SDL_GPUColorTargetInfo ci{};
        ci.texture = m_skyMap.texture;
        ci.load_op = SDL_GPU_LOADOP_CLEAR;
        ci.store_op = SDL_GPU_STOREOP_STORE;
        ci.clear_color = {0, 0, 0, 1};
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &ci, 1, nullptr));
        return;
    }
    if (!m_cloudNoise.texture) createCloudNoise();
    if (!m_cloudNoise.texture) return;

    // Metres that the eye has moved under the clouds between two moments.
    const auto moved = [](const FrameConstants& a, const FrameConstants& b) {
        return vec2(b.cameraPos.x + b.cloudDrift.x, b.cameraPos.z + b.cloudDrift.y) - vec2(a.cameraPos.x + a.cloudDrift.x, a.cameraPos.z + a.cloudDrift.y);
    };
    if (!all && m_skyMapFrame.size() == sizeof(seen)) {
        std::memcpy(&seen, m_skyMapFrame.data(), sizeof(seen));
        const auto most = [](const vec4& v) { return std::max({v.x, v.y, v.z, v.w}); };
        const auto off = [&](const vec4& a, const vec4& b) { return most(glm::abs(a - b)); };
        all = m_resetHistory && glm::length(moved(seen, now)) > 1.0f;
        all = all || glm::length(moved(seen, now)) > 90.0f || off(seen.sunDirection, now.sunDirection) > 0.02f || off(seen.cloudParams, now.cloudParams) > 0.03f ||
              off(seen.cloudColor, now.cloudColor) > 0.03f || off(seen.fogColor, now.fogColor) > 0.03f || off(seen.fogSun, now.fogSun) > 0.05f ||
              off(seen.sunColor, now.sunColor) > 0.03f * std::max(most(now.sunColor), 1.0f) || off(seen.skyLight, now.skyLight) > 0.05f || off(seen.skyParams, now.skyParams) > 0.1f;
    } else all = true;

    if (all) m_skyMapShare = 0;
    if (m_skyMapShare == 0) {
        m_skyMapNextFrame.resize(sizeof(now));
        std::memcpy(m_skyMapNextFrame.data(), &now, sizeof(now));
    }
    FrameConstants fc;
    std::memcpy(&fc, m_skyMapNextFrame.data(), sizeof(fc)); // the whole picture is of one moment
    fc.renderSize = vec4(vec2(static_cast<float>(size)), vec2(1.0f / static_cast<float>(size)));
    fc.skyMapParams = vec4(static_cast<float>(size), static_cast<float>(mips - 1), 0.0f, 0.0f);
    // A share is two strips half the map apart: between them they always have as much sky (the diamond), and so take as long.
    const int side = static_cast<int>(size), rows = all ? side / 2 : side / (2 * shares), from = all ? 0 : static_cast<int>(m_skyMapShare) * rows;
    fullscreen(cmd, m_skyMapPipeline, m_skyMapNext, {m_cloudNoise.texture}, &fc, sizeof(fc), 0, m_skyMapShare > 0, {m_sampler},
               {SDL_Rect{0, from, side, rows}, SDL_Rect{0, side / 2 + from, side, rows}});
    if (all || static_cast<int>(++m_skyMapShare) >= shares) {
        m_skyMapShare = 0;
        SDL_GenerateMipmapsForGPUTexture(cmd, m_skyMapNext.texture);
        fullscreen(cmd, m_skyLightPipeline, m_skyLight, {m_skyMapNext.texture}, &fc, sizeof(fc), 0, false, {m_trilinearClamp});
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        const SDL_GPUTextureLocation light{.texture = m_skyLight.texture};
        SDL_GPUTextureLocation to{};
        to.texture = m_skyMapNext.texture;
        to.mip_level = mips - 1;
        SDL_CopyGPUTextureToTexture(copy, &light, &to, kSkyLightSize, kSkyLightSize, 1, false);
        SDL_EndGPUCopyPass(copy);
        std::swap(m_skyMap, m_skyMapNext);
        std::swap(m_skyMapFrame, m_skyMapNextFrame);
    }
    std::memcpy(&seen, m_skyMapFrame.data(), sizeof(seen));
    now.skyMapParams = vec4(static_cast<float>(size), static_cast<float>(mips - 1), moved(seen, now));
    std::memcpy(m_frameData, &now, sizeof(now));
}

// 4. Forward PBR lighting into the HDR target.
void Renderer::passLighting(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque,
                            const std::vector<Batch>& transparent, int part) {
    SD_PROFILE_SCOPE("Lighting");
    const bool first = part != 2;
    const bool drawOpaque = first && part != 3, drawTransparent = part == 0 || part == 2;
    vec3 clear = color::toLinear(m_env.clearColor);
    SDL_GPUColorTargetInfo ci{};
    ci.texture = m_hdr.texture;
    ci.clear_color = {clear.r, clear.g, clear.b, 1.0f};
    ci.load_op = first ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_depth.texture;
    d.load_op = SDL_GPU_LOADOP_LOAD;
    d.store_op = drawTransparent && m_particleBatches.empty() ? SDL_GPU_STOREOP_DONT_CARE : SDL_GPU_STOREOP_STORE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &d);
    if (first) drawSky(pass, cmd, m_frameData, m_frameDataSize);
    const bool wireframe = m_settings.wireframe && m_wireframePipeline && m_skinnedWireframePipeline;
    if (drawOpaque && !m_terrain->empty()) {
        SDL_GPUTextureSamplerBinding shared[10] = {
            {m_ssaoBlur.texture, m_linearClamp},
            {m_shadowMaps.texture, m_pointClamp},
            {m_sceneDepth.texture, m_pointClamp},
            {m_history[m_historyIndex ^ 1u].texture, m_linearClamp},
            {m_probe.texture, m_trilinearClamp},
            {m_cascades.texture, m_pointClamp},
            {m_bakedProbes.texture, m_trilinearClamp},
            {m_lightVolume.texture, m_linearClamp},
            {m_skyMap.texture, m_trilinearClamp},
            {m_roomLight.texture, m_linearClamp},
        };
        TerrainRenderer::PassInfo ti;
        ti.pass = TerrainRenderer::Pass::Lit;
        ti.viewProj = m_viewProj;
        ti.viewPosition = m_camera.position;
        ti.shared = shared;
        ti.sharedCount = 10;
        ti.frame = m_frameData;
        ti.frameSize = m_frameDataSize;
        ti.local = m_localData;
        ti.localSize = sizeof(m_localData);
        ti.wireframe = wireframe;
        m_terrain->draw(pass, cmd, ti);
    }
    if ((drawOpaque && (!opaque.empty() || !m_decalBatches.empty())) || (drawTransparent && !transparent.empty())) {
        SDL_PushGPUFragmentUniformData(cmd, 0, m_frameData, m_frameDataSize);
        SDL_PushGPUFragmentUniformData(cmd, 1, m_localData, sizeof(m_localData)); // baked probes and light volume
        const auto planes = frustumPlanes(m_viewProj);
        auto bindShared = [&]() {
            SDL_GPUTextureSamplerBinding shared[11] = {
                {m_ssaoBlur.texture, m_linearClamp},
                {m_shadowMaps.texture, m_pointClamp},
                {m_sceneDepth.texture, m_pointClamp},
                {m_history[m_historyIndex ^ 1u].texture, m_linearClamp},
                {m_probe.texture, m_trilinearClamp},
                {m_cascades.texture, m_pointClamp},
                {m_bakedProbes.texture, m_trilinearClamp},
                {m_lightVolume.texture, m_linearClamp},
                {m_skyMap.texture, m_trilinearClamp},
                {m_roomLight.texture, m_linearClamp},
                standHeight(),
            };
            SDL_BindGPUFragmentSamplers(pass, 5, shared, 11);
        };
        std::vector<const Batch*> visible;
        if (drawOpaque && !opaque.empty()) {
            visible.clear();
            for (const Batch& b : opaque)
                if (boxInFrustum(planes, b.worldBounds)) visible.push_back(&b);
            SDL_BindGPUGraphicsPipeline(pass, wireframe ? m_wireframePipeline : m_opaquePipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
            bindShared();
            drawBatches(pass, cmd, visible, m_viewProj, true, 0,
                        wireframe ? MeshPipelines{m_wireframePipeline, m_skinnedWireframePipeline}
                                  : MeshPipelines{m_opaquePipeline, m_skinnedOpaquePipeline});
        }
        if (drawOpaque && !m_decalBatches.empty()) {
            drawDecalBatches(pass, cmd);
            SDL_PushGPUFragmentUniformData(cmd, 1, m_localData, sizeof(m_localData)); // it had its own there
        }
        if (drawTransparent && !transparent.empty()) {
            SDL_BindGPUGraphicsPipeline(pass, wireframe ? m_wireframePipeline : m_transparentPipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
            bindShared();
            visible.clear(); // still farthest first
            for (const Batch& b : transparent)
                if (boxInFrustum(planes, b.worldBounds)) visible.push_back(&b);
            drawBatches(pass, cmd, visible, m_viewProj, true, 0,
                        wireframe ? MeshPipelines{m_wireframePipeline, m_skinnedWireframePipeline}
                                  : MeshPipelines{m_transparentPipeline, m_skinnedTransparentPipeline});
        }
    }
    SDL_EndGPURenderPass(pass);
}

// 5. Volumetric fog (half resolution), laid over the picture.
void Renderer::passFog(SDL_GPUCommandBuffer* cmd) {
    if (!m_env.fog || !m_settings.volumetricFog || m_settings.debugView != RenderSettings::Debug::None) return;
    if (m_fluid && m_fluid->underWater()) { // no haze of the air between things down here; the particles read it all the same
        SDL_GPUColorTargetInfo none{};
        none.texture = m_fogBlur.texture;
        none.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
        none.load_op = SDL_GPU_LOADOP_CLEAR;
        none.store_op = SDL_GPU_STOREOP_STORE;
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &none, 1, nullptr));
        return;
    }
    fullscreen(cmd, m_fogPipeline, m_fog, {m_sceneDepth.texture, m_shadowMaps.texture, m_cascades.texture, m_skyMap.texture, m_roomLight.texture}, m_frameData,
               m_frameDataSize, 0, false, {m_pointClamp, m_pointClamp, m_pointClamp, m_trilinearClamp, m_linearClamp});
    fullscreen(cmd, m_fogBlurPipeline, m_fogBlur, {m_fog.texture, m_sceneDepth.texture}, m_frameData, m_frameDataSize,
               0, false, {m_pointClamp, m_pointClamp});
    fullscreen(cmd, m_fogOverPipeline, m_hdr, {m_fogBlur.texture, m_sceneDepth.texture, m_skyMap.texture}, m_frameData, m_frameDataSize, 0, true,
               {m_linearClamp, m_pointClamp, m_trilinearClamp});
}

// 5b. Particles, over the lit and fogged picture: one instanced draw per emitter,
// emitters far to near (each emitter's particles are already sorted on the CPU).
void Renderer::passParticles(SDL_GPUCommandBuffer* cmd) {
    if (m_particleBatches.empty() || !m_particleBuffer) return;
    SD_PROFILE_SCOPE("Particles (draw)");
    std::stable_sort(m_particleBatches.begin(), m_particleBatches.end(),
                     [](const ParticleBatch& a, const ParticleBatch& b) { return a.sortKey > b.sortKey; });

    SDL_GPUColorTargetInfo ci{};
    ci.texture = m_hdr.texture;
    ci.load_op = SDL_GPU_LOADOP_LOAD;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_depth.texture;
    d.load_op = SDL_GPU_LOADOP_LOAD;
    d.store_op = SDL_GPU_STOREOP_DONT_CARE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &d);

    struct ParticleVS {
        vec4 cameraRight;    // w = mode (0 billboard, 1 stretched, 2 upright, 3 level)
        vec4 cameraUp;       // w = stretch seconds
        vec4 first;          // first instance, lit
        vec4 flipbook;       // columns, rows, pivot
    };
    struct ParticleFS {
        vec4 params;  // blend (0 add, 1 alpha, 2 premultiplied), softness, lit, has texture
        vec4 params2; // flipbook columns, rows, blend frames, roundness
        vec4 params3; // gas, glow, foot of what stands on end
    };
    const vec3 right = m_camera.right();
    const vec3 up = m_camera.up();
    SDL_GPUGraphicsPipeline* bound = nullptr;
    for (const ParticleBatch& b : m_particleBatches) {
        const ParticleDrawParams& p = b.params;
        SDL_GPUGraphicsPipeline* pipeline = p.blend == ParticleBlend::Additive ? m_particleAddPipeline : m_particleOverPipeline;
        if (pipeline != bound) {
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &m_particleBuffer, 1);
            const SDL_GPUTextureSamplerBinding light[4] = {{m_shadowMaps.texture, m_pointClamp}, {m_cascades.texture, m_pointClamp},
                                                           {m_skyMap.texture, m_trilinearClamp}, {m_roomLight.texture, m_linearClamp}};
            SDL_BindGPUVertexSamplers(pass, 0, light, 4);
            SDL_PushGPUVertexUniformData(cmd, 1, m_frameData, m_frameDataSize);
            SDL_PushGPUFragmentUniformData(cmd, 0, m_frameData, m_frameDataSize);
            bound = pipeline;
        }
        ParticleVS vs;
        vs.cameraRight = vec4(right, p.mode == ParticleRenderMode::Stretched ? 1.0f : p.mode == ParticleRenderMode::Upright ? 2.0f : p.mode == ParticleRenderMode::Level ? 3.0f : 0.0f);
        vs.cameraUp = vec4(up, std::max(p.stretch, 0.0f));
        vs.first = vec4(static_cast<float>(b.first), p.lit > 0.0f || p.gas ? 1.0f : 0.0f, 0.0f, 0.0f);
        vs.flipbook = vec4(static_cast<float>(std::max(p.flipbookColumns, 1)), static_cast<float>(std::max(p.flipbookRows, 1)), p.pivot.x, p.pivot.y);
        SDL_PushGPUVertexUniformData(cmd, 0, &vs, sizeof(vs));
        ParticleFS fs;
        fs.params = vec4(static_cast<float>(p.blend), std::max(p.softness, 0.0f), std::clamp(p.lit, 0.0f, 1.0f),
                         p.texture ? 1.0f : 0.0f);
        fs.params2 = vec4(vs.flipbook.x, vs.flipbook.y, p.blendFrames ? 1.0f : 0.0f, std::clamp(p.roundness, 0.0f, 1.0f));
        fs.params3 = vec4(p.gas ? 1.0f : 0.0f, std::max(p.glow, 0.0f), p.gas && p.mode == ParticleRenderMode::Stretched && p.pivot.y < 0.0f ? 0.5f + 0.5f * p.pivot.y : 0.0f, 0.0f);
        SDL_PushGPUFragmentUniformData(cmd, 1, &fs, sizeof(fs));
        SDL_GPUTextureSamplerBinding tex[3] = {
            {p.texture ? p.texture->handle() : m_white->handle(), m_trilinearClamp},
            {m_sceneDepth.texture, m_pointClamp},
            {m_fogBlur.texture, m_linearClamp},
        };
        SDL_BindGPUFragmentSamplers(pass, 0, tex, 3);
        SDL_DrawGPUPrimitives(pass, 6, b.count, 0, 0);
        m_stats.drawCalls++;
        m_stats.particleDraws++;
        m_stats.triangles += 2 * b.count;
    }
    SDL_EndGPURenderPass(pass);
}

// 6. TAA resolve into the history buffer.
void Renderer::passTemporal(SDL_GPUCommandBuffer* cmd, Temporal part) {
    const Target& out = part == Temporal::FogToPost ? m_post : m_history[m_historyIndex];
    FrameConstants fc;
    std::memcpy(&fc, m_frameData, sizeof(fc));
    if (part == Temporal::FogOnly || part == Temporal::FogToPost) fc.temporal.y = 0.0f;
    fc.fogParams.z = 0.0f; // the fog is in the picture already (passFog)
    if (m_settings.crisp && fc.temporal.y > 0.5f) fc.temporal.y = 2.0f; // bicubic history
    fullscreen(cmd, m_taaPipeline, out,
               {part == Temporal::Resolve ? m_resolved->texture : m_hdr.texture, m_fogBlur.texture, m_sceneDepth.texture,
                m_history[m_historyIndex ^ 1u].texture, m_moversOn ? m_motion.texture : m_white->handle()},
               &fc, sizeof(fc), 0, false, {m_pointClamp, m_linearClamp, m_pointClamp, m_linearClamp, m_pointClamp});
    m_resolved = &out;
}

// 7. Motion blur and depth of field.
void Renderer::passFocusReadback(SDL_GPUCommandBuffer* cmd) {
    if (!m_env.post.autoFocus || !m_settings.depthOfField || m_rw < kFocusPatch || m_rh < kFocusPatch) {
        m_focusReads = 0;
        return;
    }
    SDL_GPUTransferBuffer*& buffer = m_focusDownload[m_focusReads % kFocusFrames];
    if (!buffer) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = 256 * kFocusPatch; // rows of 256 bytes: what Direct3D 12 copies without a detour
        buffer = SDL_CreateGPUTransferBuffer(m_device.handle(), &info);
        if (!buffer) return;
    }
    SDL_GPUTextureRegion region{};
    region.texture = m_sceneDepth.texture;
    region.x = (m_rw - kFocusPatch) / 2;
    region.y = (m_rh - kFocusPatch) / 2;
    region.w = region.h = kFocusPatch;
    region.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = buffer;
    to.pixels_per_row = 64;
    to.rows_per_layer = kFocusPatch;
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_DownloadFromGPUTexture(copy, &region, &to);
    SDL_EndGPUCopyPass(copy);
    m_focusReads++;
}

float Renderer::autoFocusDistance() {
    if (m_focusReads < kFocusFrames) { // the oldest copy isn't there yet
        if (m_focusReads == 0) m_focus = -1.0f;
        return m_focus > 0.0f ? 1.0f / m_focus : m_env.post.focusDistance;
    }
    // At most 3 frames are in flight, so the GPU is done with the oldest of the four.
    SDL_GPUTransferBuffer* buffer = m_focusDownload[m_focusReads % kFocusFrames];
    if (const auto* rows = static_cast<const float*>(SDL_MapGPUTransferBuffer(m_device.handle(), buffer, false))) {
        std::array<float, kFocusPatch * kFocusPatch> depth;
        for (u32 y = 0; y < kFocusPatch; ++y) std::copy_n(rows + y * 64, kFocusPatch, depth.data() + y * kFocusPatch);
        SDL_UnmapGPUTransferBuffer(m_device.handle(), buffer);
        // Something thin in front counts: focus on it once it covers a fifth of the patch.
        const auto near = depth.begin() + depth.size() / 5;
        std::nth_element(depth.begin(), near, depth.end());
        const float distance = std::clamp(m_proj[3][2] / std::min(*near + m_proj[2][2], -1e-6f), 0.05f, 1000.0f);
        const float target = 1.0f / distance;
        m_focus = m_focus > 0.0f ? glm::mix(target, m_focus, std::exp(-8.0f * m_deltaTime)) : target;
    }
    return m_focus > 0.0f ? 1.0f / m_focus : m_env.post.focusDistance;
}

void Renderer::passCameraEffects(SDL_GPUCommandBuffer* cmd) {
    const bool focus = m_settings.depthOfField && m_env.post.focusBlur > 0.0f;
    if (!focus) m_dofCocReady = false;
    if (!m_settings.motionBlur && !focus) return;
    FrameConstants fc; // sizes in pixels are those of the image it works on (larger after DLSS)
    std::memcpy(&fc, m_frameData, sizeof(fc));
    const float scale = static_cast<float>(m_post.height) / static_cast<float>(m_rh);
    fc.renderSize = vec4(static_cast<float>(m_post.width), static_cast<float>(m_post.height), 1.0f / m_post.width, 1.0f / m_post.height);
    fc.depthOfField.y *= scale * std::min(m_env.post.focusBlur, 1.0f);
    fc.depthOfField.z *= scale;
    const bool dof = focus && m_dofCocPipeline && m_dofPrefilterPipeline && m_dofGatherPipeline;
    const FocusRange range = m_env.post.focusRange;
    fc.depthOfField.w = !dof ? 0.0f : range == FocusRange::Far ? 3.0f : range == FocusRange::Near ? 2.0f : 1.0f;
    if (dof) {
        if (range == FocusRange::Far) {
            const auto& band = m_env.post.focusBand;
            if (band.radius > 0.0f) {
                // Only these camera passes see this copy. A positive CoC on either side of the
                // band uses the same full-resolution edge protection and half-size gather as Far.
                fc.depthOfField.y = math::clamp(band.start, 0.0f, fc.depthOfField.x);
                fc.depthOfField.z = std::min(fc.depthOfField.z, band.radius * std::min(m_env.post.focusBlur, 1.0f) * m_post.height / 1080.0f);
                fc.depthOfField.w = 4.0f + std::max(band.protect, 0.0f);
            } else {
                // Background blur can never exceed the radius at infinity. Keep gather taps inside that disc.
                fc.depthOfField.z = std::min(fc.depthOfField.z, fc.depthOfField.y / fc.depthOfField.x);
            }
        }
        FrameConstants coc = fc;
        if (!m_dofCocReady) coc.temporal.x = 0.0f;
        const Target& last = m_dofCoc[m_dofCocIndex];
        m_dofCocIndex ^= 1u;
        fullscreen(cmd, m_dofCocPipeline, m_dofCoc[m_dofCocIndex], {m_sceneDepth.texture, last.texture}, &coc, sizeof(coc), 0, false, {m_pointClamp, m_linearClamp});
        m_dofCocReady = true;
        fullscreen(cmd, m_dofPrefilterPipeline, m_dof[0], {m_resolved->texture, m_dofCoc[m_dofCocIndex].texture}, &fc, sizeof(fc));
        fullscreen(cmd, m_dofGatherPipeline, m_dof[1], {m_dof[0].texture}, &fc, sizeof(fc));
    }
    SDL_GPUTexture* motion = m_gbufferOn ? m_gMotion.texture : m_moversOn ? m_motion.texture : m_white->handle();
    if (m_settings.motionBlur)
        fullscreen(cmd, m_motionTilesPipeline, m_motionTiles, {m_sceneDepth.texture, motion}, &fc, sizeof(fc), 0, false, {m_pointClamp, m_pointClamp});
    fullscreen(cmd, m_cameraFxPipeline, m_post,
               {m_sceneDepth.texture, motion, m_resolved->texture, dof ? m_dof[1].texture : m_resolved->texture, m_settings.motionBlur ? m_motionTiles.texture : m_white->handle()},
               &fc, sizeof(fc), 0, false, {m_pointClamp, m_pointClamp, m_linearClamp, m_linearClamp, m_pointClamp});
    m_resolved = &m_post;
}

// 7b. Painted storybook (PostProcess::painterly).
bool Renderer::painterlyActive() const {
    return m_settings.painterly && m_env.post.painterly > 0.0f && m_settings.debugView == RenderSettings::Debug::None &&
           !m_settings.wireframe && m_paintMaskPipeline && m_skinnedPaintMaskPipeline && m_paintTensorPipeline &&
           m_paintGuidePipeline && m_paintFlatPipeline && m_paintDabsPipeline && m_painterlyPipeline && m_paintMask.texture && m_painted.texture;
}

// Where meshes have lost their paint, so the repaint can leave those pixels crisp, and where on
// a moving mesh each pixel is, so its brush strokes go with it. Only the batches that need one
// or the other are drawn, over the prepass depth; with none of them there is no pass.
void Renderer::passPaintMask(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque) {
    m_paintBare = m_paintMoving = false;
    if (!painterlyActive()) return;
    SD_PROFILE_SCOPE("Paint mask");
    std::vector<Batch> drawn;
    const auto planes = frustumPlanes(m_viewProj);
    for (const Batch& b : opaque) {
        if ((!b.paint && !b.moves) || !boxInFrustum(planes, b.worldBounds)) continue;
        drawn.push_back(b);
        m_paintBare |= b.paint;
        m_paintMoving |= b.moves;
    }
    if (drawn.empty()) return;
    SDL_GPUColorTargetInfo ci[2]{};
    ci[0].texture = m_paintMask.texture;
    ci[1].texture = m_paintAnchor.texture;
    for (SDL_GPUColorTargetInfo& c : ci) {
        c.clear_color = {0, 0, 0, 0};
        c.load_op = SDL_GPU_LOADOP_CLEAR;
        c.store_op = SDL_GPU_STOREOP_STORE;
    }
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_depth.texture;
    d.load_op = SDL_GPU_LOADOP_LOAD;
    d.store_op = SDL_GPU_STOREOP_STORE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, ci, 2, &d);
    const MeshPipelines pipelines{m_paintMaskPipeline, m_skinnedPaintMaskPipeline};
    SDL_BindGPUGraphicsPipeline(pass, pipelines.base);
    bindMeshBuffers(pass, false, false);
    drawBatches(pass, cmd, drawn, m_viewProj, true, 0, pipelines);
    SDL_EndGPURenderPass(pass);
}

// At half resolution the structure tensor, the stroke directions, the flattened picture and the
// dabs, then the repaint (shaders/painterly.frag.hlsl). jitter: where this frame's jitter moved
// the picture (uv), if it is still in there.
void Renderer::passPainterly(SDL_GPUCommandBuffer* cmd, const vec2& jitter) {
    SD_PROFILE_SCOPE("Painterly");
    const PostProcess& pp = m_env.post;
    const Target& src = *m_resolved;
    // Sizes are given at 1080p and follow the picture's height.
    const float px = std::max(static_cast<float>(src.height) / 1080.0f, 0.25f);
    const float radius = std::clamp(pp.brushSize, 1.0f, 24.0f) * px;
    SDL_GPUTexture* exposure = m_exposure[m_exposureIndex ^ 1u].texture; // last frame's: this frame's comes later

    const vec4 tensorParams(1.0f / src.width, 1.0f / src.height, pp.exposure, 0.0f);
    fullscreen(cmd, m_paintTensorPipeline, m_paintTensor, {src.texture, exposure}, &tensorParams, sizeof(tensorParams), 0,
               false, {m_linearClamp, m_pointClamp});

    struct { // shaders/painterly.hlsli
        vec4 brush, ink, inkColor, size, proj, detail, camPos, camRight, camUp, camFwd, jitter;
    } u;
    // About six samples along each half axis of the stroke, whatever its size (the shader
    // shortens the stride with the stroke where `detail` makes it smaller).
    const float stride = std::max(1.0f, radius / 3.0f);
    u.brush = vec4(std::clamp(pp.painterly, 0.0f, 1.0f), radius, std::max(pp.brushTexture, 0.0f), stride);
    u.ink = vec4(std::max(pp.inkLines, 0.0f), std::max(pp.inkWidth, 0.25f), std::max(pp.pigmentEdges, 0.0f), std::max(pp.paperGrain, 0.0f));
    u.inkColor = vec4(color::toLinear(pp.inkColor), std::max(pp.wobble, 0.0f));
    // The wobble is redrawn `boil` times a second (hand-drawn animation "boiling"), else still.
    const float seed = pp.boil > 0.0f ? std::floor(static_cast<float>(m_time) * pp.boil) * 7.31f : 0.0f;
    u.size = vec4(1.0f / src.width, 1.0f / src.height, std::fmod(seed, 1000.0f), px);
    const bool ortho = m_proj[2][3] == 0.0f;
    u.proj = vec4(m_proj[2][2], m_proj[3][2], ortho ? 1.0f : 0.0f, pp.exposure);
    u.detail = vec4(std::clamp(pp.detail, 0.0f, 1.0f), m_paintBare ? 1.0f : 0.0f, m_paintMoving ? 1.0f : 0.0f, 0.0f);
    // The camera, to lay the strokes out on the world: its axes are the rows of the view matrix.
    const mat3 axes = glm::transpose(mat3(m_view));
    const float halfW = 1.0f / m_proj[0][0], halfH = 1.0f / std::abs(m_proj[1][1]);
    u.camPos = vec4(m_camera.position, 0.0f);
    u.camRight = vec4(axes[0], halfW);
    u.camUp = vec4(axes[1], halfH);
    u.camFwd = vec4(-axes[2], 2.0f * halfH / static_cast<float>(src.height));
    u.jitter = vec4(jitter, 0.0f, 0.0f);
    fullscreen(cmd, m_paintGuidePipeline, m_paintGuide, {m_paintTensor.texture, m_sceneDepth.texture}, &u, sizeof(u), 0,
               false, {m_linearClamp, m_pointClamp});
    fullscreen(cmd, m_paintFlatPipeline, m_paintFlat, {src.texture, m_paintGuide.texture, m_paintMask.texture, exposure},
               &u, sizeof(u), 0, false, {m_linearClamp, m_linearClamp, m_linearClamp, m_pointClamp});
    fullscreen(cmd, m_paintDabsPipeline, m_paintDabs, {m_sceneDepth.texture, m_paintGuide.texture, m_paintAnchor.texture},
               &u, sizeof(u), 0, false, {m_pointClamp, m_linearClamp, m_pointClamp});
    fullscreen(cmd, m_painterlyPipeline, m_painted,
               {src.texture, m_paintTensor.texture, m_sceneDepth.texture, m_normals.texture, m_paintMask.texture, exposure,
                m_paintGuide.texture, m_paintFlat.texture, m_paintAnchor.texture, m_paintDabs.texture},
               &u, sizeof(u), 0, false,
               {m_linearClamp, m_linearClamp, m_pointClamp, m_pointClamp, m_linearClamp, m_pointClamp, m_linearClamp, m_linearClamp, m_pointClamp,
                m_pointClamp});
    m_resolved = &m_painted;
}

// 8. Bloom: downsample chain (also feeds auto exposure), then upsample.
void Renderer::passBloom(SDL_GPUCommandBuffer* cmd) {
    SD_PROFILE_SCOPE("Bloom");
    if (m_bloom.empty()) return;
    const Target* src = m_resolved;
    for (size_t i = 0; i < m_bloom.size(); ++i) {
        vec4 params(1.0f / src->width, 1.0f / src->height, i == 0 ? 1.0f : 0.0f, 256.0f);
        fullscreen(cmd, m_bloomDownPipeline, m_bloom[i], {src->texture}, &params, sizeof(params));
        src = &m_bloom[i];
    }
    // Auto exposure reads a filtered level before the upsample overwrites it.
    const Target& lumSource = m_bloom[std::min<size_t>(2, m_bloom.size() - 1)];
    fullscreen(cmd, m_lumPipeline, m_lumChain[0], {lumSource.texture}, nullptr, 0);
    for (size_t i = 1; i < m_lumChain.size(); ++i) {
        vec4 params(1.0f / m_lumChain[i - 1].width, 1.0f / m_lumChain[i - 1].height, 0, 0);
        fullscreen(cmd, m_lumDownPipeline, m_lumChain[i], {m_lumChain[i - 1].texture}, &params, sizeof(params));
    }

    if (!m_settings.bloom) return;
    const float radius = std::clamp(m_env.post.bloomRadius, 0.05f, 0.98f);
    for (size_t i = m_bloom.size() - 1; i > 0; --i) {
        const Target& small = m_bloom[i];
        vec4 params(1.0f / small.width, 1.0f / small.height, 1.0f, radius);
        fullscreen(cmd, m_bloomUpPipeline, m_bloom[i - 1], {small.texture}, &params, sizeof(params), 0, true);
    }
}

// 9. Eye adaptation.
void Renderer::passExposure(SDL_GPUCommandBuffer* cmd) {
    const PostProcess& pp = m_env.post;
    const bool enabled = m_settings.autoExposure && pp.autoExposure && !m_bloom.empty();
    struct {
        vec4 params;
        vec4 params2;
    } u;
    u.params = vec4(std::max(pp.exposureTarget, 1e-4f), pp.minExposure, pp.maxExposure, m_deltaTime * pp.adaptationSpeed);
    u.params2 = vec4(m_resetHistory ? 1.0f : 0.0f, enabled ? 1.0f : 0.0f, 0, 0);
    fullscreen(cmd, m_exposurePipeline, m_exposure[m_exposureIndex],
               {m_lumChain.back().texture, m_exposure[m_exposureIndex ^ 1u].texture}, &u, sizeof(u), 0, false,
               {m_pointClamp, m_pointClamp});
}

namespace {
// What sticks to a lens at sea: faint smudges (r), and specks of dried salt (g). Made once, small: it is out of focus.
Image lensDirtImage() {
    Image img;
    img.width = 256, img.height = 144;
    std::vector<vec2> sum(static_cast<size_t>(img.width) * img.height, vec2(0.0f));
    u32 state = 0x9e3779b9u;
    const auto random = [&state] { // xorshift: the same dirt everywhere
        state ^= state << 13, state ^= state >> 17, state ^= state << 5;
        return static_cast<float>(state & 0xffffu) / 65535.0f;
    };
    const auto spot = [&](vec2 at, vec2 size, float turn, float strength, bool speck) {
        const float reach = std::max(size.x, size.y), c = std::cos(turn), s = std::sin(turn);
        for (int y = std::max(static_cast<int>(at.y - reach), 0); y < std::min(static_cast<int>(at.y + reach) + 1, static_cast<int>(img.height)); ++y)
            for (int x = std::max(static_cast<int>(at.x - reach), 0); x < std::min(static_cast<int>(at.x + reach) + 1, static_cast<int>(img.width)); ++x) {
                const vec2 d(static_cast<float>(x) - at.x, static_cast<float>(y) - at.y);
                const float r = glm::length(vec2(c * d.x + s * d.y, c * d.y - s * d.x) / size);
                const float a = strength * (1.0f - glm::smoothstep(speck ? 0.45f : 0.0f, 1.0f, r));
                vec2& to = sum[static_cast<size_t>(y) * img.width + static_cast<size_t>(x)];
                (speck ? to.y : to.x) += a;
            }
    };
    for (int i = 0; i < 46; ++i) spot({random() * 256.0f, random() * 144.0f}, vec2(10.0f + 34.0f * random(), 5.0f + 14.0f * random()), random() * math::kPi, 0.15f + 0.35f * random(), false);
    for (int i = 0; i < 260; ++i) spot({random() * 256.0f, random() * 144.0f}, vec2(0.9f + 3.2f * random() * random()), 0.0f, 0.25f + 0.75f * random(), true);
    img.pixels.resize(sum.size() * 4);
    for (size_t i = 0; i < sum.size(); ++i) {
        img.pixels[i * 4] = static_cast<u8>(255.0f * std::min(sum[i].x, 1.0f));
        img.pixels[i * 4 + 1] = static_cast<u8>(255.0f * std::min(sum[i].y, 1.0f));
        img.pixels[i * 4 + 2] = 0;
        img.pixels[i * 4 + 3] = 255;
    }
    return img;
}
} // namespace

// 10. Tonemap, grade, lens and film effects into the final LDR image.
void Renderer::passComposite(SDL_GPUCommandBuffer* cmd) {
    const PostProcess& pp = m_env.post;
    const RenderSettings& rs = m_settings;
    // Raw buffer views skip exposure and tonemapping; the lighting view is graded like the real image.
    const bool debug = rs.debugView != RenderSettings::Debug::None && rs.debugView != RenderSettings::Debug::Lighting;
    struct {
        vec4 exposure, grade, lift, gamma, gain, shadowTint, highlightTint, output, flags, lens, shock, wet, shade;
    } u;
    u.exposure = vec4(pp.exposure, rs.bloom ? std::clamp(pp.bloomIntensity, 0.0f, 1.0f) : 0.0f,
                      static_cast<float>(pp.tonemapper), debug ? 1.0f : 0.0f);
    u.grade = vec4(pp.contrast, pp.saturation, pp.temperature, pp.tint);
    u.lift = vec4(pp.lift, rs.vignette ? pp.vignette : 0.0f);
    u.gamma = vec4(pp.gamma, rs.filmGrain ? pp.filmGrain : 0.0f);
    u.gain = vec4(pp.gain, rs.chromaticAberration ? pp.chromaticAberration : 0.0f);
    u.shadowTint = vec4(pp.shadowTint, rs.antiAliasing == AntiAliasing::TAA ? pp.sharpen : (m_dlssOn ? pp.sharpen * 0.5f : 0.0f));
    u.highlightTint = vec4(pp.highlightTint, static_cast<float>(m_time));
    u.output = vec4(m_shaderGamma ? 1.0f : 0.0f, static_cast<float>(m_frameIndex % 4096), 1.0f / m_resolved->width,
                    1.0f / m_resolved->height);
    u.flags = vec4(rs.colorGrading ? 1.0f : 0.0f, rs.bloom && !m_bloom.empty() ? 1.0f : 0.0f,
                   static_cast<float>(m_width) / static_cast<float>(m_height), rs.crisp ? 1.0f : 0.0f);
    const float dirt = !debug && rs.bloom && !m_bloom.empty() ? std::clamp(pp.lensDirt, 0.0f, 1.0f) : 0.0f;
    const float halo = !debug && rs.bloom && !m_bloom.empty() ? std::clamp(pp.lensHalo, 0.0f, 1.0f) : 0.0f;
    if (dirt > 0.0f && !m_lensDirt) m_lensDirt = createTexture(lensDirtImage(), false);
    // Where in the picture the blast is. Behind the camera: below the picture's middle.
    const vec4 at = m_viewProjNoJitter * vec4(pp.shockAt, 1.0f);
    const vec2 middle = at.w > 0.1f ? vec2(0.5f + 0.5f * at.x / at.w, 0.5f - 0.5f * at.y / at.w) : vec2(0.5f, 1.2f);
    u.lens = vec4(dirt, halo, std::max(pp.lensThreshold, 0.0f), debug ? 0.0f : std::clamp(pp.radialBlur, 0.0f, 1.0f));
    u.shock = vec4(glm::clamp(middle, vec2(-0.5f), vec2(1.5f)), std::max(pp.shockRadius, 0.0f), debug ? 0.0f : std::clamp(pp.shock, 0.0f, 1.0f));
    u.wet = vec4(std::clamp(pp.lensWater, 0.0f, 1.0f), static_cast<float>(std::fmod(m_time, 600.0)), std::clamp(pp.lensWobble, 0.0f, 1.0f), 0.0f);
    u.shade = vec4(pp.edgeShadeFrom, debug ? 0.0f : std::clamp(pp.edgeShade, 0.0f, 1.0f), 0.0f);
    if (debug) u.wet = vec4(0.0f);
    SDL_GPUTexture* bloom = m_bloom.empty() ? m_white->handle() : m_bloom[0].texture;
    SDL_GPUTexture* glare = m_bloom.empty() ? m_white->handle() : m_bloom[std::min<size_t>(3, m_bloom.size() - 1)].texture;
    fullscreen(cmd, m_compositePipeline, styled() ? m_plain : m_ldr,
               {m_resolved->texture, bloom, m_exposure[m_exposureIndex].texture, glare, (m_lensDirt ? m_lensDirt : m_white)->handle()}, &u,
               sizeof(u), 0, false, {m_linearClamp, m_linearClamp, m_pointClamp, m_linearClamp, m_linearClamp});
}

// 10b. The finished picture shown another way (PostProcess::style).
bool Renderer::styled() const {
    const PostProcess& pp = m_env.post;
    return pp.style != PictureStyle::None && pp.style < PictureStyle::Count && pp.styleAmount > 0.0f && m_stylizePipeline && m_plain.texture &&
           (m_settings.debugView == RenderSettings::Debug::None || m_settings.debugView == RenderSettings::Debug::Lighting);
}

void Renderer::passStylize(SDL_GPUCommandBuffer* cmd) {
    SD_PROFILE_SCOPE("Style");
    const PostProcess& pp = m_env.post;
    struct { // shaders/stylize.frag.hlsl
        mat4 invViewProj;
        vec4 size, style, ink, paper, proj, jitter, eye;
    } u;
    u.invViewProj = glm::inverse(m_viewProjNoJitter);
    u.size = vec4(1.0f / static_cast<float>(m_plain.width), 1.0f / static_cast<float>(m_plain.height), m_plain.width, m_plain.height);
    u.style = vec4(static_cast<float>(pp.style), std::clamp(pp.styleAmount, 0.0f, 1.0f), static_cast<float>(std::fmod(m_time, 3600.0)), m_shaderGamma ? 1.0f : 0.0f);
    u.ink = vec4(pp.styleInk, 0.0f);
    u.paper = vec4(pp.stylePaper, 0.0f);
    u.proj = vec4(m_proj[2][2], m_proj[3][2], m_proj[2][3] == 0.0f ? 1.0f : 0.0f, 0.0f);
    // Depth and normals are this frame's own, moved by its jitter; the picture is steady.
    u.jitter = vec4(m_jitter, 1.0f / static_cast<float>(m_sceneDepth.width), 1.0f / static_cast<float>(m_sceneDepth.height));
    u.eye = vec4(m_camera.position, 0.0f);
    fullscreen(cmd, m_stylizePipeline, m_ldr, {m_plain.texture, m_sceneDepth.texture, m_normals.texture}, &u, sizeof(u), 0, false,
               {m_linearClamp, m_pointClamp, m_linearClamp});
}

// 11. 2D overlay (HUD, text, fades) on top of the final image, with the game UI
// (ui/UiDraw.h) between the overlay's shapes and its fades.
void Renderer::passOverlay(SDL_GPUCommandBuffer* cmd, u32 overlayVertexCount, u32 fadeStart) {
    const bool haveUi = m_uiPipeline && m_uiBuffer && !m_ui.empty();
    if (overlayVertexCount == 0 && !haveUi) return;
    fadeStart = std::min(fadeStart, overlayVertexCount);
    SDL_GPUColorTargetInfo ov{};
    ov.texture = m_ldr.texture;
    ov.load_op = SDL_GPU_LOADOP_LOAD;
    ov.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ov, 1, nullptr);
    const mat4 proj = math::orthoPixels(static_cast<float>(m_width), static_cast<float>(m_height));
    const vec4 out(m_shaderGamma ? 1.0f : 0.0f, 0, 0, 0);
    auto overlayRange = [&](u32 first, u32 count) {
        if (count == 0) return;
        SDL_BindGPUGraphicsPipeline(pass, m_overlayPipeline);
        SDL_PushGPUVertexUniformData(cmd, 0, &proj, sizeof(proj));
        SDL_PushGPUFragmentUniformData(cmd, 0, &out, sizeof(out));
        SDL_GPUBufferBinding vb{m_overlayBuffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_DrawGPUPrimitives(pass, count, 1, first, 0);
        m_stats.drawCalls++;
    };
    overlayRange(0, fadeStart);
    if (haveUi) {
        SDL_BindGPUGraphicsPipeline(pass, m_uiPipeline);
        SDL_PushGPUVertexUniformData(cmd, 0, &proj, sizeof(proj));
        SDL_PushGPUFragmentUniformData(cmd, 0, &out, sizeof(out));
        SDL_GPUBufferBinding vb{m_uiBuffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        const SDL_Rect full{0, 0, static_cast<int>(m_width), static_cast<int>(m_height)};
        for (const UiDrawCmd& dc : m_ui.commands()) {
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
            if (dc.font && !tex) continue; // atlas upload failed
            SDL_GPUTextureSamplerBinding tb{tex ? tex->handle() : m_white->handle(), m_uiSampler};
            SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
            SDL_DrawGPUPrimitives(pass, dc.vertexCount, 1, dc.firstVertex, 0);
            m_stats.drawCalls++;
        }
        SDL_SetGPUScissor(pass, &full);
    }
    overlayRange(fadeStart, overlayVertexCount - fadeStart);
    SDL_EndGPURenderPass(pass);
}

// Font atlases used by this frame's UI text: (re)upload the ones that gained glyphs.
void Renderer::uploadUiFonts(const UiDrawList& list) {
    const Font* last = nullptr;
    for (const UiDrawCmd& dc : list.commands()) {
        if (!dc.font || dc.font == last) continue;
        last = dc.font;
        Font& font = const_cast<Font&>(*dc.font);
        if (font.gpuTexture && font.gpuVersion == font.atlasVersion()) continue;
        Image img;
        img.width = font.atlasWidth();
        img.height = font.atlasHeight();
        img.pixels.resize(static_cast<size_t>(img.width) * img.height * 4, 255);
        const auto& a = font.atlasPixels();
        for (size_t i = 0; i < a.size(); ++i) img.pixels[i * 4 + 3] = a[i];
        font.gpuTexture = createTexture(img, false, false);
        font.gpuVersion = font.atlasVersion();
    }
}

// --- Previews (asset thumbnails) --------------------------------------------------------

namespace {

// ACES filmic fit (Narkowicz), then the sRGB transfer curve.
float previewTonemap(float x) {
    x = std::max(x, 0.0f);
    x = std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
    return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f;
}

} // namespace

Image Renderer::renderPreview(const PreviewScene& scene, u32 size) {
    SD_PROFILE_SCOPE("Renderer::renderPreview");
    Image out;
    size = std::clamp(size, 16u, 1024u);
    std::vector<const PreviewDraw*> draws;
    for (const PreviewDraw& d : scene.draws)
        if (d.mesh && d.mesh->indexCount() > 0) draws.push_back(&d);
    if (draws.empty() || !m_probePipeline) return out;

    SDL_GPUDevice* dev = m_device.handle();
    // The forward shader samples these even when the features are off; before the first
    // frame they don't exist yet.
    if (!m_shadowMaps.texture) ensureShadowMaps();
    if (!m_probe.texture) ensureProbe();
    if (!m_cascades.texture) ensureCascades();
    ensureRoomLight();
    if (!m_skyMap.texture) {
        m_skyMap = makeTarget(1u, 1u, m_hdrFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        m_skyMap.width = 0; // of no size the first frame knows, which so makes and fills its own
    }
    if (!m_shadowMaps.texture || !m_probe.texture || !m_cascades.texture || !m_roomLight.texture || !m_skyMap.texture) return out;

    // Twice the size in each direction: the 2x2 box filter below is the anti-aliasing.
    const u32 res = size * 2;
    if (m_previewColor.width != res) {
        SDL_WaitForGPUIdle(dev);
        releaseTarget(m_previewColor);
        releaseTarget(m_previewDepth);
        m_previewColor = makeTarget(res, res, m_hdrFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        m_previewDepth = makeTarget(res, res, m_device.depthFormat(), SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    }
    if (!m_previewColor.texture || !m_previewDepth.texture) return out;

    // Instances: one per draw, opaque ones first, then transparent ones far to near (the
    // pipeline doesn't blend, but this keeps glass in front of what is behind it).
    const vec3 eye = scene.camera.position;
    auto viewDistance = [&](const PreviewDraw* d) {
        const vec3 c = vec3(d->model * vec4(d->mesh->bounds().center(), 1.0f)) - eye;
        return glm::dot(c, c);
    };
    std::stable_sort(draws.begin(), draws.end(), [&](const PreviewDraw* a, const PreviewDraw* b) {
        const bool ta = a->material.color.a < 0.999f, tb = b->material.color.a < 0.999f;
        if (ta != tb) return tb;
        return ta && viewDistance(a) > viewDistance(b);
    });
    std::vector<InstanceData> instances;
    std::vector<Batch> batches;
    instances.reserve(draws.size());
    for (const PreviewDraw* d : draws) {
        const Material& m = d->material;
        const TextureSet tex{m.albedo.get(), m.normalMap.get(), m.metallicRoughness.get(), m.occlusion.get(), m.emissiveMap.get()};
        batches.push_back({d->mesh, tex, static_cast<u32>(instances.size()), 1, AABB{}, false});
        instances.push_back(makeInstance(d->model, m));
        instances.back().color.a = 1.0f; // alpha is the thumbnail's coverage
    }
    const u32 instanceBytes = static_cast<u32>(instances.size() * sizeof(InstanceData));
    ensureBuffer(m_previewInstances, m_previewInstanceCapacity, instanceBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
    SDL_GPUTransferBufferCreateInfo up{};
    up.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    up.size = instanceBytes;
    SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(dev, &up);
    SDL_GPUTransferBufferCreateInfo dl{};
    dl.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    dl.size = res * res * 8; // RGBA16F
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(dev, &dl);
    m_device.flushUploads();
    SDL_GPUCommandBuffer* cmd = upload && download && m_previewInstances ? SDL_AcquireGPUCommandBuffer(dev) : nullptr;
    if (!cmd) {
        SD_ERROR("renderPreview: could not create GPU resources: {}", SDL_GetError());
        if (upload) SDL_ReleaseGPUTransferBuffer(dev, upload);
        if (download) SDL_ReleaseGPUTransferBuffer(dev, download);
        return out;
    }
    std::memcpy(SDL_MapGPUTransferBuffer(dev, upload, false), instances.data(), instanceBytes);
    SDL_UnmapGPUTransferBuffer(dev, upload);
    {
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation src{upload, 0};
        SDL_GPUBufferRegion dst{m_previewInstances, 0, instanceBytes};
        SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        SDL_EndGPUCopyPass(copy);
    }

    // Frame constants of the preview's own: everything screen-space, shadowed or
    // probe-lit is switched off (zero), which leaves ambient + sun + point lights.
    FrameConstants fc{};
    const mat4 view = scene.camera.view();
    const mat4 vp = scene.camera.projection(1.0f) * view;
    const float fres = static_cast<float>(res);
    const Environment& env = scene.environment;
    fc.viewProj = fc.viewProjNoJitter = fc.prevViewProj = vp;
    fc.invViewProj = glm::inverse(vp);
    fc.view = view;
    fc.cameraPos = vec4(eye, 0.0f);
    fc.renderSize = vec4(fres, fres, 1.0f / fres, 1.0f / fres);
    fc.ambient = vec4(color::toLinear(env.ambient) * env.ambientIntensity, env.falloff == LightFalloff::Smooth ? 1.0f : 0.0f);
    fc.jitter = vec4(0.0f, 0.0f, scene.camera.nearPlane, scene.camera.farPlane);
    fc.options3 = vec4(static_cast<float>(m_shadowRes), 1.0f, 0.0f, 2.0f);
    if (env.sun && env.sunIntensity > 0.0f && glm::length(env.sunDirection) > 1e-5f) {
        fc.sunDirection = vec4(-glm::normalize(env.sunDirection), 1.0f);
        fc.sunColor = vec4(color::toLinear(env.sunColor) * env.sunIntensity * math::kPi, 0.0f);
    }
    fc.sunParams = vec4(0.0f, 1.0f, math::radians(std::max(env.sunAngle, 0.0f)) * 0.5f, 0.0f);
    const size_t lightCount = std::min<size_t>(scene.lights.size(), kMaxPointLights);
    fc.fogParams.w = static_cast<float>(lightCount);
    for (size_t i = 0; i < lightCount; ++i) {
        const PointLight& l = scene.lights[i];
        LightGPU& g = fc.lights[i];
        g.positionRadius = vec4(l.position, l.radius);
        g.colorIntensity = vec4(color::toLinear(l.color), l.intensity);
        g.directionCos = vec4(0.0f, -1.0f, 0.0f, -2.0f);     // omni
        g.params = vec4(1.0f, -1.0f, 0.0f, std::max(l.sourceRadius, 0.0f)); // no shadow slot
    }

    SDL_GPUColorTargetInfo ci{};
    ci.texture = m_previewColor.texture;
    ci.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
    ci.load_op = SDL_GPU_LOADOP_CLEAR;
    ci.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = m_previewDepth.texture;
    d.clear_depth = 1.0f;
    d.load_op = SDL_GPU_LOADOP_CLEAR;
    d.store_op = SDL_GPU_STOREOP_DONT_CARE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    const RenderStats stats = m_stats; // drawBatches counts into the frame's statistics
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &d);
    SDL_BindGPUGraphicsPipeline(pass, m_probePipeline);
    SDL_BindGPUVertexStorageBuffers(pass, 0, &m_previewInstances, 1);
    SDL_PushGPUFragmentUniformData(cmd, 0, &fc, sizeof(fc));
    SDL_GPUTextureSamplerBinding shared[5] = {{m_shadowMaps.texture, m_pointClamp},
                                              {m_probe.texture, m_trilinearClamp},
                                              {m_cascades.texture, m_pointClamp},
                                                  {m_skyMap.texture, m_trilinearClamp},
                                                  {m_roomLight.texture, m_linearClamp}};
    SDL_BindGPUFragmentSamplers(pass, 5, shared, 5);
    drawBatches(pass, cmd, batches, vp, true, 0, {m_probePipeline, m_probePipeline}); // previews are never skinned
    SDL_EndGPURenderPass(pass);
    m_stats = stats;

    {
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion region{};
        region.texture = m_previewColor.texture;
        region.w = res;
        region.h = res;
        region.d = 1;
        SDL_GPUTextureTransferInfo dst{};
        dst.transfer_buffer = download;
        SDL_DownloadFromGPUTexture(copy, &region, &dst);
        SDL_EndGPUCopyPass(copy);
    }
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) {
        SDL_WaitForGPUFences(dev, true, &fence, 1);
        SDL_ReleaseGPUFence(dev, fence);
    }

    // Resolve: average each 2x2 block (premultiplied by coverage), tonemap, encode.
    if (const auto* hdr = fence ? static_cast<const u16*>(SDL_MapGPUTransferBuffer(dev, download, false)) : nullptr) {
        out.width = out.height = size;
        out.pixels.resize(static_cast<size_t>(size) * size * 4);
        const float exposure = std::max(scene.exposure, 0.0f);
        for (u32 y = 0; y < size; ++y) {
            for (u32 x = 0; x < size; ++x) {
                float rgb[3] = {0.0f, 0.0f, 0.0f}, coverage = 0.0f;
                for (u32 s = 0; s < 4; ++s) {
                    const u16* px = hdr + (static_cast<size_t>(y * 2 + (s >> 1)) * res + (x * 2 + (s & 1))) * 4;
                    const float a = halfToFloat(px[3]) > 0.0f ? 1.0f : 0.0f;
                    for (int c = 0; c < 3; ++c) {
                        const float v = halfToFloat(px[c]);
                        rgb[c] += (std::isfinite(v) ? previewTonemap(v * exposure) : 1.0f) * a;
                    }
                    coverage += a;
                }
                u8* o = &out.pixels[(static_cast<size_t>(y) * size + x) * 4];
                for (int c = 0; c < 3; ++c)
                    o[c] = static_cast<u8>(coverage > 0.0f ? std::lround(rgb[c] / coverage * 255.0f) : 0);
                o[3] = static_cast<u8>(std::lround(coverage * 0.25f * 255.0f));
            }
        }
        SDL_UnmapGPUTransferBuffer(dev, download);
    } else {
        SD_ERROR("renderPreview: readback failed: {}", SDL_GetError());
    }
    SDL_ReleaseGPUTransferBuffer(dev, upload);
    SDL_ReleaseGPUTransferBuffer(dev, download);
    return out;
}

} // namespace sd
