#include "render/Dlss.h"
#include "rhi/D3D12Interop.h"

#if SD_HAVE_DLSS && SD_D3D12_INTEROP

#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/RayTracing.h"
#include "rhi/GpuDevice.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#pragma warning(push, 0)
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_dlssd.h>
#pragma warning(pop)
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

namespace sd {

namespace {

// Identifies the engine to NGX (a GUID of our own; projects with an NVIDIA application id use that).
constexpr const char* kProjectId = "6f2b8f0a-3c7e-4d51-9a64-51b0c5d7e913";

NVSDK_NGX_PerfQuality_Value quality(DlssMode mode) {
    switch (mode) {
    case DlssMode::DLAA: return NVSDK_NGX_PerfQuality_Value_DLAA;
    case DlssMode::Quality: return NVSDK_NGX_PerfQuality_Value_MaxQuality;
    case DlssMode::Balanced: return NVSDK_NGX_PerfQuality_Value_Balanced;
    case DlssMode::Performance: return NVSDK_NGX_PerfQuality_Value_MaxPerf;
    case DlssMode::UltraPerformance: return NVSDK_NGX_PerfQuality_Value_UltraPerformance;
    }
    return NVSDK_NGX_PerfQuality_Value_MaxQuality;
}

void NVSDK_CONV logNgx(const char* message, NVSDK_NGX_Logging_Level, NVSDK_NGX_Feature) {
    std::string text(message ? message : "");
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    SD_DEBUG("NGX: {}", text);
}

bool failed(NVSDK_NGX_Result r, const char* what) {
    if (NVSDK_NGX_SUCCEED(r)) return false;
    SD_WARN("DLSS: {} failed (0x{:08x})", what, static_cast<unsigned>(r));
    return true;
}

class DlssNgx final : public Dlss {
public:
    explicit DlssNgx(GpuDevice& device) : m_sdl(device.handle()) {}
    ~DlssNgx() override {
        SDL_WaitForGPUIdle(m_sdl);
        releaseFeature();
        if (m_params) NVSDK_NGX_D3D12_DestroyParameters(m_params);
        if (m_initialised) NVSDK_NGX_D3D12_Shutdown1(m_device);
    }

    bool init() {
        m_device = static_cast<ID3D12Device*>(StandardD3D12_GetDevice(m_sdl));
        if (!m_device) return false;
        std::error_code ec;
        const std::filesystem::path data = std::filesystem::temp_directory_path(ec) / "standard-engine-ngx";
        std::filesystem::create_directories(data, ec);
        const std::wstring exeDir = std::filesystem::path(assets::baseDir()).wstring();
        const wchar_t* paths[] = {exeDir.c_str()};
        NVSDK_NGX_FeatureCommonInfo info{};
        info.PathListInfo.Path = paths;
        info.PathListInfo.Length = 1;
        info.LoggingInfo.LoggingCallback = logNgx;
        info.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_ON;
        info.LoggingInfo.DisableOtherLoggingSinks = true;
        if (failed(NVSDK_NGX_D3D12_Init_with_ProjectID(kProjectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", data.c_str(), m_device, &info),
                   "start-up"))
            return false;
        m_initialised = true;
        if (failed(NVSDK_NGX_D3D12_GetCapabilityParameters(&m_params), "capability query")) return false;
        int sr = 0, rr = 0;
        m_params->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &sr);
        m_params->Get(NVSDK_NGX_Parameter_SuperSamplingDenoising_Available, &rr);
        m_sr = sr != 0;
        m_rr = rr != 0;
        SD_INFO("DLSS: Super Resolution {}, Ray Reconstruction {}", m_sr ? "available" : "not available",
                m_rr ? "available" : "not available");
        return m_sr || m_rr;
    }

    bool superResolution() const override { return m_sr; }
    bool rayReconstruction() const override { return m_rr; }

    ivec2 renderSize(DlssMode mode, ivec2 output, bool rr) override {
        if (mode == DlssMode::DLAA) return output;
        if (mode == m_sizeMode && output == m_sizeOutput && rr == m_sizeRr) return m_size;
        unsigned w = 0, h = 0, maxW, maxH, minW, minH;
        float sharpness = 0.0f;
        const unsigned ow = static_cast<unsigned>(output.x), oh = static_cast<unsigned>(output.y);
        const NVSDK_NGX_Result r = rr ? NGX_DLSSD_GET_OPTIMAL_SETTINGS(m_params, ow, oh, quality(mode), &w, &h, &maxW, &maxH, &minW, &minH, &sharpness)
                                      : NGX_DLSS_GET_OPTIMAL_SETTINGS(m_params, ow, oh, quality(mode), &w, &h, &maxW, &maxH, &minW, &minH, &sharpness);
        if (failed(r, "render size query") || w == 0 || h == 0) {
            static constexpr float kScale[] = {1.0f, 2.0f / 3.0f, 0.58f, 0.5f, 1.0f / 3.0f};
            const float s = kScale[static_cast<size_t>(mode)];
            w = std::max(1u, static_cast<unsigned>(std::lround(static_cast<float>(ow) * s)));
            h = std::max(1u, static_cast<unsigned>(std::lround(static_cast<float>(oh) * s)));
        }
        m_size = {static_cast<int>(w), static_cast<int>(h)};
        m_sizeMode = mode;
        m_sizeOutput = output;
        m_sizeRr = rr;
        return m_size;
    }

    bool evaluate(SDL_GPUCommandBuffer* cmd, const DlssFrame& f) override {
        SD_PROFILE_SCOPE("DLSS");
        auto* list = static_cast<ID3D12GraphicsCommandList*>(StandardD3D12_GetCommandList(cmd));
        const bool created = !m_feature || f.mode != m_mode || f.rayReconstruction != m_featureRr || f.renderSize != m_render || f.outputSize != m_output;
        if (created && !createFeature(list, f)) {
            StandardD3D12_RestoreHeaps(cmd);
            return false;
        }
        auto native = [&](SDL_GPUTexture* t) { return t ? static_cast<ID3D12Resource*>(StandardD3D12_GetTexture(cmd, t)) : nullptr; };
        ID3D12Resource* output = native(f.output);
        transition(list, output, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

        const NVSDK_NGX_Dimensions size{static_cast<unsigned>(f.renderSize.x), static_cast<unsigned>(f.renderSize.y)};
        NVSDK_NGX_Result r;
        if (f.rayReconstruction) {
            mat4 view = f.view, proj = f.proj; // NGX takes mutable pointers
            NVSDK_NGX_D3D12_DLSSD_Eval_Params e{};
            e.pInDiffuseAlbedo = native(f.guides->diffuseAlbedo);
            e.pInSpecularAlbedo = native(f.guides->specularAlbedo);
            e.pInNormals = native(f.guides->normalRoughness);
            e.pInRoughness = e.pInNormals; // packed into its alpha
            e.pInSpecularHitDistance = native(f.guides->hitDistance);
            e.pInColor = native(f.color);
            e.pInOutput = output;
            e.pInDepth = native(f.depth);
            e.pInMotionVectors = native(f.guides->motion);
            e.InJitterOffsetX = f.jitter.x;
            e.InJitterOffsetY = f.jitter.y;
            e.InRenderSubrectDimensions = size;
            e.InReset = f.reset || created ? 1 : 0;
            e.InMVScaleX = static_cast<float>(f.renderSize.x); // the motion is in uv
            e.InMVScaleY = static_cast<float>(f.renderSize.y);
            e.pInWorldToViewMatrix = &view[0][0];
            e.pInViewToClipMatrix = &proj[0][0];
            e.InPreExposure = 1.0f;
            e.InExposureScale = 1.0f;
            e.InFrameTimeDeltaInMsec = f.frameTimeMs;
            r = NGX_D3D12_EVALUATE_DLSSD_EXT(list, m_feature, m_params, &e);
        } else {
            NVSDK_NGX_D3D12_DLSS_Eval_Params e{};
            e.Feature.pInColor = native(f.color);
            e.Feature.pInOutput = output;
            e.pInDepth = native(f.depth);
            e.pInMotionVectors = native(f.guides->motion);
            e.InJitterOffsetX = f.jitter.x;
            e.InJitterOffsetY = f.jitter.y;
            e.InRenderSubrectDimensions = size;
            e.InReset = f.reset || created ? 1 : 0;
            e.InMVScaleX = static_cast<float>(f.renderSize.x);
            e.InMVScaleY = static_cast<float>(f.renderSize.y);
            e.InPreExposure = 1.0f;
            e.InExposureScale = 1.0f;
            e.InFrameTimeDeltaInMsec = f.frameTimeMs;
            r = NGX_D3D12_EVALUATE_DLSS_EXT(list, m_feature, m_params, &e);
        }
        transition(list, output, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        StandardD3D12_RestoreHeaps(cmd); // NGX binds its own
        return !failed(r, "evaluation");
    }

private:
    static void transition(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
        list->ResourceBarrier(1, &b);
    }

    void releaseFeature() {
        if (m_feature) NVSDK_NGX_D3D12_ReleaseFeature(m_feature);
        m_feature = nullptr;
    }

    bool createFeature(ID3D12GraphicsCommandList* list, const DlssFrame& f) {
        if (m_feature) {
            SDL_WaitForGPUIdle(m_sdl); // frames in flight still use the old one
            releaseFeature();
        }
        m_mode = f.mode;
        m_featureRr = f.rayReconstruction;
        m_render = f.renderSize;
        m_output = f.outputSize;
        // HDR colour, motion at render resolution and without jitter, 0 = near.
        int flags = NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
        NVSDK_NGX_Result r;
        if (f.rayReconstruction) {
            NVSDK_NGX_DLSSD_Create_Params c{};
            c.InDenoiseMode = NVSDK_NGX_DLSS_Denoise_Mode_DLUnified;
            c.InRoughnessMode = NVSDK_NGX_DLSS_Roughness_Mode_Packed;
            c.InUseHWDepth = NVSDK_NGX_DLSS_Depth_Type_HW;
            c.InWidth = static_cast<unsigned>(f.renderSize.x);
            c.InHeight = static_cast<unsigned>(f.renderSize.y);
            c.InTargetWidth = static_cast<unsigned>(f.outputSize.x);
            c.InTargetHeight = static_cast<unsigned>(f.outputSize.y);
            c.InPerfQualityValue = quality(f.mode);
            c.InFeatureCreateFlags = flags;
            r = NGX_D3D12_CREATE_DLSSD_EXT(list, 1, 1, &m_feature, m_params, &c);
        } else {
            flags |= NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            NVSDK_NGX_DLSS_Create_Params c{};
            c.Feature.InWidth = static_cast<unsigned>(f.renderSize.x);
            c.Feature.InHeight = static_cast<unsigned>(f.renderSize.y);
            c.Feature.InTargetWidth = static_cast<unsigned>(f.outputSize.x);
            c.Feature.InTargetHeight = static_cast<unsigned>(f.outputSize.y);
            c.Feature.InPerfQualityValue = quality(f.mode);
            c.InFeatureCreateFlags = flags;
            r = NGX_D3D12_CREATE_DLSS_EXT(list, 1, 1, &m_feature, m_params, &c);
        }
        if (failed(r, "feature creation")) {
            m_feature = nullptr;
            return false;
        }
        SD_INFO("DLSS: {} {}x{} -> {}x{}", f.rayReconstruction ? "Ray Reconstruction" : "Super Resolution", f.renderSize.x, f.renderSize.y,
                f.outputSize.x, f.outputSize.y);
        return true;
    }

    SDL_GPUDevice* m_sdl;
    ID3D12Device* m_device = nullptr;
    NVSDK_NGX_Parameter* m_params = nullptr;
    NVSDK_NGX_Handle* m_feature = nullptr;
    bool m_initialised = false, m_sr = false, m_rr = false;
    // What m_feature was made for.
    DlssMode m_mode = DlssMode::Quality;
    bool m_featureRr = false;
    ivec2 m_render{0}, m_output{0};
    // The last renderSize() answer.
    DlssMode m_sizeMode = DlssMode::DLAA;
    bool m_sizeRr = false;
    ivec2 m_sizeOutput{0}, m_size{0};
};

} // namespace

std::unique_ptr<Dlss> Dlss::create(GpuDevice& device) {
    auto dlss = std::make_unique<DlssNgx>(device);
    if (!dlss->init()) return nullptr;
    return dlss;
}

} // namespace sd

#else

namespace sd {
std::unique_ptr<Dlss> Dlss::create(GpuDevice&) { return nullptr; }
} // namespace sd

#endif
