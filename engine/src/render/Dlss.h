#pragma once
// Engine-private: NVIDIA DLSS for the Renderer, through NGX on the native Direct3D 12 device.
//   Super Resolution / DLAA   anti-aliasing and upscaling of a finished image
//   Ray Reconstruction        the same plus denoising, of a raw ray traced image
//
// Only in builds with NVIDIA's SDK (SD_DLSS_SDK_DIR, see cmake/Dlss.cmake; the SDK is not part
// of the repository) and on RTX GPUs; create() returns nullptr otherwise.
#include "core/Types.h"
#include "math/Math.h"
#include "render/RenderSettings.h"
#include <SDL3/SDL_gpu.h>
#include <memory>

namespace sd {

class GpuDevice;
struct RtGuides;

struct DlssFrame {
    DlssMode mode = DlssMode::Quality;
    bool rayReconstruction = false;
    ivec2 renderSize{0}, outputSize{0};
    SDL_GPUTexture* color = nullptr;  // render size, HDR
    SDL_GPUTexture* depth = nullptr;  // render size, 0 near .. 1 far
    SDL_GPUTexture* output = nullptr; // output size, RGBA16F with COMPUTE_STORAGE_WRITE
    const RtGuides* guides = nullptr; // motion always, the rest for Ray Reconstruction
    vec2 jitter{0.0f};                // where this frame's jitter moved the image, in render pixels (+y down)
    mat4 view{1.0f}, proj{1.0f};      // without jitter
    bool reset = false;
    float frameTimeMs = 16.6f;
};

class Dlss {
public:
    static std::unique_ptr<Dlss> create(GpuDevice& device);
    virtual ~Dlss() = default;
    virtual bool superResolution() const = 0;
    virtual bool rayReconstruction() const = 0;
    // The resolution to render at for an output size.
    virtual ivec2 renderSize(DlssMode mode, ivec2 output, bool rayReconstruction) = 0;
    virtual bool evaluate(SDL_GPUCommandBuffer* cmd, const DlssFrame& frame) = 0;
};

} // namespace sd
