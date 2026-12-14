#pragma once
// Forward renderer: lit meshes (instanced), point lights, fog, and a 2D overlay.
//
// Per frame:
//   renderer.beginFrame(camera, environment);
//   renderer.drawMesh(mesh, transform, material);   // any number
//   renderer.addPointLight(light);                   // up to kMaxPointLights
//   renderer.overlay().text(...);                    // HUD
//   renderer.endFrame();                             // uploads, draws, presents
#include "core/Types.h"
#include "math/Math.h"
#include "render/Camera.h"
#include "render/Mesh.h"
#include "render/MeshLibrary.h"
#include "render/Overlay2D.h"
#include "render/Texture.h"
#include <SDL3/SDL_gpu.h>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

class GpuDevice;
struct Model;

// Colors are sRGB. Alpha < 1 draws the mesh as transparent (sorted, no depth write).
struct Material {
    vec4 color{1.0f};
    vec3 emissive{0.0f};
    bool unlit = false;
    TextureRef albedo;  // optional; multiplied with color (sRGB texture)
};

struct PointLight {
    vec3 position{0.0f};
    vec3 color{1.0f};
    float intensity = 1.0f;
    float radius = 10.0f; // light fades smoothly to zero at this distance
};

struct Environment {
    vec3 clearColor{0.05f, 0.05f, 0.08f};
    vec3 ambient{0.08f, 0.08f, 0.1f};
    bool fog = false;
    vec3 fogColor{0.05f, 0.05f, 0.08f};
    float fogStart = 10.0f;
    float fogEnd = 60.0f;
};

struct RenderStats {
    u32 drawCalls = 0;
    u32 instances = 0;
    u32 triangles = 0;
    u32 lights = 0;
};

class Renderer {
public:
    static constexpr u32 kMaxPointLights = 16;

    explicit Renderer(GpuDevice& device);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    MeshRef createMesh(const MeshData& data);
    // Named meshes ("cube", "sphere", "plane" built in) for scene files and the editor.
    MeshLibrary& meshes() { return m_meshes; }
    TextureRef createTexture(const Image& image, bool srgb = true, bool mipmaps = true);
    // Load a PNG/JPG from the assets folder. Cached by path; nullptr on failure.
    TextureRef loadTexture(const std::string& assetPath, bool srgb = true);
    const TextureRef& whiteTexture() const { return m_white; }
    // Load a glTF 2.0 model (.glb / .gltf, e.g. exported from Blender) from the assets folder.
    // Cached by path; nullptr on failure.
    Ref<Model> loadModel(const std::string& assetPath);

    void beginFrame(const Camera& camera, const Environment& env = {});
    void drawMesh(const Mesh& mesh, const mat4& model, const Material& material);
    void addPointLight(const PointLight& light);
    Overlay2D& overlay() { return m_overlay; }
    void endFrame();

    // Save the next frame to a PNG file (path relative to the working directory).
    void requestCapture(std::string path) { m_capturePath = std::move(path); }

    // --- Tools (editor) ---
    // Render the scene into an offscreen texture of this size instead of the
    // window. {0, 0} (the default) follows the window. While a size is set the
    // scene is not copied to the window; a UI pass is expected to show it.
    void setViewportSize(ivec2 size) { m_viewportSize = size; }
    ivec2 viewportSize() const { return m_viewportSize; }
    // The texture the scene was last rendered into (sampleable). It can change
    // when the size changes; old ones stay alive for a couple of frames.
    SDL_GPUTexture* sceneTexture() const { return m_colorTarget; }

    // Called every frame after the scene has been drawn (and copied to the
    // window unless a viewport size is set), before the frame is submitted.
    // The callback records its own passes onto the swapchain texture.
    using UiPass = std::function<void(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32 width, u32 height)>;
    void setUiPass(UiPass pass) { m_uiPass = std::move(pass); }

    const RenderStats& stats() const { return m_stats; } // from the last finished frame
    ivec2 frameSize() const { return {static_cast<int>(m_width), static_cast<int>(m_height)}; }
    GpuDevice& device() const { return m_device; }

private:
    struct InstanceData {
        mat4 model;
        mat4 normalMatrix;
        vec4 color;
        vec4 emissive;
    };
    static_assert(sizeof(InstanceData) == 160);

    struct DrawItem {
        const Mesh* mesh;
        const Texture* texture;
        u32 instance;   // index into m_instances (submission order)
        float sortKey;  // view distance, for transparent sorting
    };

    struct Batch {
        const Mesh* mesh;
        const Texture* texture;
        u32 firstInstance;
        u32 count;
    };

    void createPipelines();
    void ensureTargets(u32 width, u32 height);
    void ensureBuffer(SDL_GPUBuffer*& buffer, u32& capacity, u32 needed, SDL_GPUBufferUsageFlags usage);
    void buildBatches(std::vector<DrawItem>& items, bool sortByDistance, std::vector<InstanceData>& out,
                      std::vector<Batch>& batches);
    void drawBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& batches,
                     const mat4& viewProj);
    void writeCapture(SDL_GPUTransferBuffer* download, u32 width, u32 height);

    GpuDevice& m_device;
    SDL_GPUGraphicsPipeline* m_opaquePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_transparentPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_overlayPipeline = nullptr;

    SDL_GPUSampler* m_sampler = nullptr;
    TextureRef m_white;
    std::unordered_map<std::string, std::weak_ptr<Texture>> m_textureCache;
    std::unordered_map<std::string, std::weak_ptr<Model>> m_modelCache;

    SDL_GPUTexture* m_colorTarget = nullptr;
    SDL_GPUTexture* m_depthTarget = nullptr;
    SDL_GPUTextureFormat m_colorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    u32 m_width = 0;
    u32 m_height = 0;

    SDL_GPUBuffer* m_instanceBuffer = nullptr;
    u32 m_instanceCapacity = 0;
    SDL_GPUBuffer* m_overlayBuffer = nullptr;
    u32 m_overlayCapacity = 0;
    SDL_GPUTransferBuffer* m_uploadBuffer = nullptr;
    u32 m_uploadCapacity = 0;

    // Frame state
    Camera m_camera;
    Environment m_env;
    std::vector<InstanceData> m_instances;
    std::vector<DrawItem> m_opaque;
    std::vector<DrawItem> m_transparent;
    std::vector<PointLight> m_lights;
    Overlay2D m_overlay;
    bool m_inFrame = false;
    bool m_shaderGamma = false;

    std::string m_capturePath;
    RenderStats m_stats;

    MeshLibrary m_meshes;
    ivec2 m_viewportSize{0, 0};
    UiPass m_uiPass;
    struct Retired {
        SDL_GPUTexture* texture;
        u64 frame;
    };
    std::vector<Retired> m_retired; // resized targets, released a few frames later
    u64 m_frameCounter = 0;
};

} // namespace sd
