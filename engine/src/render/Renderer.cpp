#include "render/Renderer.h"
#include "core/Assert.h"
#include "core/Log.h"
#include "platform/Window.h"
#include "render/Color.h"
#include "render/Model.h"
#include "rhi/GpuDevice.h"
#include "assets/Assets.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace sd {

namespace {

struct FrameVS {
    mat4 viewProj;
    glm::uvec4 batch;
};

struct LightGPU {
    vec4 positionRadius;
    vec4 colorIntensity;
};

struct LightingFS {
    vec4 cameraPos;
    vec4 ambient;
    vec4 fogColor;
    vec4 fogParams; // start, end, enabled, count
    vec4 output;    // x = apply gamma in shader
    LightGPU lights[Renderer::kMaxPointLights];
};

struct OverlayFS {
    vec4 output;
};

SDL_GPUColorTargetBlendState alphaBlend() {
    SDL_GPUColorTargetBlendState b{};
    b.enable_blend = true;
    b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    b.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.color_blend_op = SDL_GPU_BLENDOP_ADD;
    b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    return b;
}

} // namespace

Renderer::Renderer(GpuDevice& device)
    : m_device(device), m_meshes([this](const MeshData& data) { return createMesh(data); }) {
    m_shaderGamma = !device.linearSwapchain();
    m_colorFormat = device.linearSwapchain() ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
                                             : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    createPipelines();

    SDL_GPUSamplerCreateInfo sampler{};
    sampler.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler.max_lod = 1000.0f;
    sampler.enable_anisotropy = true;
    sampler.max_anisotropy = 8.0f;
    m_sampler = SDL_CreateGPUSampler(device.handle(), &sampler);
    m_white = createTexture(Image::solid(255, 255, 255), true, false);
}

Renderer::~Renderer() {
    SDL_GPUDevice* dev = m_device.handle();
    SDL_WaitForGPUIdle(dev);
    m_meshes.clear();
    for (const Retired& r : m_retired) SDL_ReleaseGPUTexture(dev, r.texture);
    m_white.reset();
    if (m_sampler) SDL_ReleaseGPUSampler(dev, m_sampler);
    if (m_opaquePipeline) SDL_ReleaseGPUGraphicsPipeline(dev, m_opaquePipeline);
    if (m_transparentPipeline) SDL_ReleaseGPUGraphicsPipeline(dev, m_transparentPipeline);
    if (m_overlayPipeline) SDL_ReleaseGPUGraphicsPipeline(dev, m_overlayPipeline);
    if (m_colorTarget) SDL_ReleaseGPUTexture(dev, m_colorTarget);
    if (m_depthTarget) SDL_ReleaseGPUTexture(dev, m_depthTarget);
    if (m_instanceBuffer) SDL_ReleaseGPUBuffer(dev, m_instanceBuffer);
    if (m_overlayBuffer) SDL_ReleaseGPUBuffer(dev, m_overlayBuffer);
    if (m_uploadBuffer) SDL_ReleaseGPUTransferBuffer(dev, m_uploadBuffer);
}

void Renderer::createPipelines() {
    SDL_GPUDevice* dev = m_device.handle();

    // --- Mesh pipelines (opaque + transparent) ---
    SDL_GPUShader* meshVS = m_device.loadShader({"mesh", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 1, 0});
    SDL_GPUShader* meshFS = m_device.loadShader({"mesh", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, 0, 0});
    SDL_GPUShader* ovVS = m_device.loadShader({"overlay", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1, 0, 0});
    SDL_GPUShader* ovFS = m_device.loadShader({"overlay", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1, 0, 0});
    if (!meshVS || !meshFS || !ovVS || !ovFS) throw std::runtime_error("Failed to load engine shaders");

    SDL_GPUVertexBufferDescription meshVB{};
    meshVB.slot = 0;
    meshVB.pitch = sizeof(Vertex);
    meshVB.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute meshAttrs[3]{};
    meshAttrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, position)};
    meshAttrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, normal)};
    meshAttrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, uv)};

    SDL_GPUColorTargetDescription meshTarget{};
    meshTarget.format = m_colorFormat;

    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = meshVS;
    info.fragment_shader = meshFS;
    info.vertex_input_state.vertex_buffer_descriptions = &meshVB;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = meshAttrs;
    info.vertex_input_state.num_vertex_attributes = 3;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.target_info.color_target_descriptions = &meshTarget;
    info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = m_device.depthFormat();
    info.target_info.has_depth_stencil_target = true;
    m_opaquePipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);

    meshTarget.blend_state = alphaBlend();
    info.depth_stencil_state.enable_depth_write = false;
    m_transparentPipeline = SDL_CreateGPUGraphicsPipeline(dev, &info);

    // --- Overlay pipeline ---
    SDL_GPUVertexBufferDescription ovVB{};
    ovVB.slot = 0;
    ovVB.pitch = sizeof(OverlayVertex);
    ovVB.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute ovAttrs[2]{};
    ovAttrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(OverlayVertex, position)};
    ovAttrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(OverlayVertex, color)};
    SDL_GPUColorTargetDescription ovTarget{};
    ovTarget.format = m_colorFormat;
    ovTarget.blend_state = alphaBlend();

    SDL_GPUGraphicsPipelineCreateInfo ov{};
    ov.vertex_shader = ovVS;
    ov.fragment_shader = ovFS;
    ov.vertex_input_state.vertex_buffer_descriptions = &ovVB;
    ov.vertex_input_state.num_vertex_buffers = 1;
    ov.vertex_input_state.vertex_attributes = ovAttrs;
    ov.vertex_input_state.num_vertex_attributes = 2;
    ov.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ov.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ov.target_info.color_target_descriptions = &ovTarget;
    ov.target_info.num_color_targets = 1;
    m_overlayPipeline = SDL_CreateGPUGraphicsPipeline(dev, &ov);

    SDL_ReleaseGPUShader(dev, meshVS);
    SDL_ReleaseGPUShader(dev, meshFS);
    SDL_ReleaseGPUShader(dev, ovVS);
    SDL_ReleaseGPUShader(dev, ovFS);

    if (!m_opaquePipeline || !m_transparentPipeline || !m_overlayPipeline) {
        SD_ERROR("Pipeline creation failed: {}", SDL_GetError());
        throw std::runtime_error("Failed to create render pipelines");
    }
}

MeshRef Renderer::createMesh(const MeshData& data) { return std::make_shared<Mesh>(m_device, data); }

TextureRef Renderer::createTexture(const Image& image, bool srgb, bool mipmaps) {
    if (image.width == 0 || image.height == 0 || image.pixels.size() < size_t(image.width) * image.height * 4) return nullptr;
    auto tex = std::make_shared<Texture>(m_device, image, srgb, mipmaps);
    return tex->handle() ? tex : nullptr;
}

TextureRef Renderer::loadTexture(const std::string& assetPath, bool srgb) {
    std::string key = assetPath + (srgb ? "|srgb" : "|linear");
    if (auto it = m_textureCache.find(key); it != m_textureCache.end()) {
        if (auto tex = it->second.lock()) return tex;
    }
    auto bytes = assets::readBytes(assetPath);
    if (!bytes) return nullptr;
    auto image = Image::decode(bytes->data(), bytes->size());
    if (!image) {
        SD_WARN("Could not decode texture '{}'", assetPath);
        return nullptr;
    }
    TextureRef tex = createTexture(*image, srgb, true);
    if (tex) m_textureCache[key] = tex;
    return tex;
}

Ref<Model> Renderer::loadModel(const std::string& assetPath) {
    if (auto it = m_modelCache.find(assetPath); it != m_modelCache.end()) {
        if (auto model = it->second.lock()) return model;
    }
    auto data = gltf::parseFile(assets::path(assetPath));
    if (!data) return nullptr;

    std::vector<TextureRef> textures;
    textures.reserve(data->images.size());
    for (const Image& img : data->images) textures.push_back(createTexture(img, true, true));

    auto model = std::make_shared<Model>();
    model->name = assetPath;
    bool first = true;
    for (auto& part : data->parts) {
        if (part.mesh.vertices.empty() || part.mesh.indices.empty()) continue;
        ModelPart out;
        out.name = part.name;
        out.mesh = createMesh(part.mesh);
        out.material = part.material;
        if (part.albedoImage >= 0 && part.albedoImage < static_cast<int>(textures.size()))
            out.material.albedo = textures[part.albedoImage];
        out.transform = part.transform;

        // Grow the model bounds by the part's transformed box corners.
        AABB b = part.mesh.bounds();
        for (int i = 0; i < 8; ++i) {
            vec3 c{(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
            vec3 w = vec3(part.transform * vec4(c, 1.0f));
            if (first) {
                model->bounds = {w, w};
                first = false;
            }
            model->bounds.min = glm::min(model->bounds.min, w);
            model->bounds.max = glm::max(model->bounds.max, w);
        }
        model->parts.push_back(std::move(out));
    }
    SD_INFO("Loaded model '{}': {} parts, {} textures", assetPath, model->parts.size(), textures.size());
    m_modelCache[assetPath] = model;
    return model;
}

void Renderer::ensureTargets(u32 width, u32 height) {
    if (m_colorTarget && width == m_width && height == m_height) return;
    SDL_GPUDevice* dev = m_device.handle();
    // A UI may already have recorded the old colour target for this frame, so
    // keep the old targets alive for a few frames instead of releasing now.
    if (m_colorTarget) m_retired.push_back({m_colorTarget, m_frameCounter});
    if (m_depthTarget) m_retired.push_back({m_depthTarget, m_frameCounter});
    m_width = width;
    m_height = height;

    SDL_GPUTextureCreateInfo color{};
    color.type = SDL_GPU_TEXTURETYPE_2D;
    color.format = m_colorFormat;
    color.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    color.width = width;
    color.height = height;
    color.layer_count_or_depth = 1;
    color.num_levels = 1;
    m_colorTarget = SDL_CreateGPUTexture(dev, &color);

    SDL_GPUTextureCreateInfo depth = color;
    depth.format = m_device.depthFormat();
    depth.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    m_depthTarget = SDL_CreateGPUTexture(dev, &depth);

    if (!m_colorTarget || !m_depthTarget) SD_ERROR("Render target creation failed: {}", SDL_GetError());
}

void Renderer::ensureBuffer(SDL_GPUBuffer*& buffer, u32& capacity, u32 needed, SDL_GPUBufferUsageFlags usage) {
    if (needed <= capacity && buffer) return;
    u32 cap = std::max<u32>(capacity, 4096);
    while (cap < needed) cap *= 2;
    if (buffer) SDL_ReleaseGPUBuffer(m_device.handle(), buffer);
    buffer = m_device.createBuffer(usage, cap);
    capacity = cap;
}

void Renderer::beginFrame(const Camera& camera, const Environment& env) {
    SD_ASSERT(!m_inFrame, "beginFrame called twice");
    m_inFrame = true;
    m_camera = camera;
    m_env = env;
    m_instances.clear();
    m_opaque.clear();
    m_transparent.clear();
    m_lights.clear();
    m_overlay.clear();
}

void Renderer::drawMesh(const Mesh& mesh, const mat4& model, const Material& material) {
    SD_ASSERT(m_inFrame, "drawMesh outside beginFrame/endFrame");
    InstanceData inst;
    inst.model = model;
    inst.normalMatrix = glm::transpose(glm::inverse(model));
    inst.color = color::toLinear(material.color);
    inst.emissive = vec4(color::toLinear(material.emissive), material.unlit ? 1.0f : 0.0f);
    u32 index = static_cast<u32>(m_instances.size());
    m_instances.push_back(inst);

    if (material.color.a < 0.999f) {
        vec3 center = vec3(model * vec4(mesh.bounds().center(), 1.0f));
        vec3 d = center - m_camera.position;
        m_transparent.push_back({&mesh, material.albedo.get(), index, glm::dot(d, d)});
    } else {
        m_opaque.push_back({&mesh, material.albedo.get(), index, 0.0f});
    }
}

void Renderer::addPointLight(const PointLight& light) {
    if (m_lights.size() >= kMaxPointLights) {
        static bool warned = false;
        if (!warned) SD_WARN("More than {} point lights; extra lights are ignored", kMaxPointLights);
        warned = true;
        return;
    }
    m_lights.push_back(light);
}

void Renderer::buildBatches(std::vector<DrawItem>& items, bool sortByDistance, std::vector<InstanceData>& out,
                            std::vector<Batch>& batches) {
    if (sortByDistance) {
        std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.sortKey > b.sortKey; });
    } else {
        std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) {
            return a.mesh != b.mesh ? a.mesh < b.mesh : a.texture < b.texture;
        });
    }
    for (const DrawItem& item : items) {
        u32 slot = static_cast<u32>(out.size());
        out.push_back(m_instances[item.instance]);
        if (!batches.empty() && batches.back().mesh == item.mesh && batches.back().texture == item.texture &&
            batches.back().firstInstance + batches.back().count == slot) {
            batches.back().count++;
        } else {
            batches.push_back({item.mesh, item.texture, slot, 1});
        }
    }
}

void Renderer::drawBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& batches,
                           const mat4& viewProj) {
    for (const Batch& b : batches) {
        if (b.mesh->indexCount() == 0) continue;
        FrameVS frame{viewProj, glm::uvec4(b.firstInstance, 0, 0, 0)};
        SDL_PushGPUVertexUniformData(cmd, 0, &frame, sizeof(frame));
        SDL_GPUTextureSamplerBinding tsb{b.texture ? b.texture->handle() : m_white->handle(), m_sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &tsb, 1);
        SDL_GPUBufferBinding vb{b.mesh->vertexBuffer(), 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_GPUBufferBinding ib{b.mesh->indexBuffer(), 0};
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(pass, b.mesh->indexCount(), b.count, 0, 0, 0);
        m_stats.drawCalls++;
        m_stats.triangles += b.mesh->indexCount() / 3 * b.count;
    }
}

void Renderer::endFrame() {
    SD_ASSERT(m_inFrame, "endFrame without beginFrame");
    m_inFrame = false;
    m_stats = {};

    SDL_GPUDevice* dev = m_device.handle();
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    if (!cmd) {
        SD_ERROR("SDL_AcquireGPUCommandBuffer failed: {}", SDL_GetError());
        return;
    }
    m_frameCounter++;
    for (size_t i = 0; i < m_retired.size();) {
        if (m_retired[i].frame + 3 <= m_frameCounter) {
            SDL_ReleaseGPUTexture(dev, m_retired[i].texture);
            m_retired[i] = m_retired.back();
            m_retired.pop_back();
        } else {
            ++i;
        }
    }

    SDL_GPUTexture* swapchain = nullptr;
    u32 swapWidth = 0, swapHeight = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, m_device.window().handle(), &swapchain, &swapWidth, &swapHeight)) {
        SD_ERROR("SDL_WaitAndAcquireGPUSwapchainTexture failed: {}", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        return;
    }
    const bool haveSwapchain = swapchain && swapWidth > 0 && swapHeight > 0;
    if (!haveSwapchain) {
        // Minimized or hidden window (e.g. --hidden). Still render offscreen when a
        // capture is pending so headless tests work; otherwise skip the frame.
        swapchain = nullptr;
        swapWidth = static_cast<u32>(m_device.window().width());
        swapHeight = static_cast<u32>(m_device.window().height());
        if (m_capturePath.empty() || swapWidth == 0 || swapHeight == 0) {
            SDL_SubmitGPUCommandBuffer(cmd);
            return;
        }
    }
    const bool offscreen = m_viewportSize.x > 0 && m_viewportSize.y > 0;
    const u32 width = offscreen ? static_cast<u32>(m_viewportSize.x) : swapWidth;
    const u32 height = offscreen ? static_cast<u32>(m_viewportSize.y) : swapHeight;
    ensureTargets(width, height);

    // --- Gather instance data into draw order ---
    std::vector<InstanceData> ordered;
    ordered.reserve(m_instances.size());
    std::vector<Batch> opaqueBatches, transparentBatches;
    buildBatches(m_opaque, false, ordered, opaqueBatches);
    buildBatches(m_transparent, true, ordered, transparentBatches);
    m_stats.instances = static_cast<u32>(ordered.size());
    m_stats.lights = static_cast<u32>(m_lights.size());

    m_overlay.finalize(vec2(static_cast<float>(width), static_cast<float>(height))); // fades go last
    const auto& overlayVerts = m_overlay.vertices();
    const u32 instanceBytes = static_cast<u32>(ordered.size() * sizeof(InstanceData));
    const u32 overlayBytes = static_cast<u32>(overlayVerts.size() * sizeof(OverlayVertex));

    // --- Upload per-frame data ---
    if (instanceBytes + overlayBytes > 0) {
        if (instanceBytes) ensureBuffer(m_instanceBuffer, m_instanceCapacity, instanceBytes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        if (overlayBytes) ensureBuffer(m_overlayBuffer, m_overlayCapacity, overlayBytes, SDL_GPU_BUFFERUSAGE_VERTEX);
        const u32 total = instanceBytes + overlayBytes;
        if (total > m_uploadCapacity || !m_uploadBuffer) {
            if (m_uploadBuffer) SDL_ReleaseGPUTransferBuffer(dev, m_uploadBuffer);
            u32 cap = std::max<u32>(m_uploadCapacity, 64 * 1024);
            while (cap < total) cap *= 2;
            SDL_GPUTransferBufferCreateInfo t{};
            t.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            t.size = cap;
            m_uploadBuffer = SDL_CreateGPUTransferBuffer(dev, &t);
            m_uploadCapacity = cap;
        }
        auto* mapped = static_cast<u8*>(SDL_MapGPUTransferBuffer(dev, m_uploadBuffer, true));
        if (instanceBytes) std::memcpy(mapped, ordered.data(), instanceBytes);
        if (overlayBytes) std::memcpy(mapped + instanceBytes, overlayVerts.data(), overlayBytes);
        SDL_UnmapGPUTransferBuffer(dev, m_uploadBuffer);

        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        if (instanceBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, 0};
            SDL_GPUBufferRegion dst{m_instanceBuffer, 0, instanceBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        if (overlayBytes) {
            SDL_GPUTransferBufferLocation src{m_uploadBuffer, instanceBytes};
            SDL_GPUBufferRegion dst{m_overlayBuffer, 0, overlayBytes};
            SDL_UploadToGPUBuffer(copy, &src, &dst, true);
        }
        SDL_EndGPUCopyPass(copy);
    }

    // --- 3D pass ---
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    const mat4 viewProj = m_camera.viewProjection(aspect);

    LightingFS lighting{};
    lighting.cameraPos = vec4(m_camera.position, 1.0f);
    lighting.ambient = vec4(color::toLinear(m_env.ambient), 0.0f);
    lighting.fogColor = vec4(color::toLinear(m_env.fogColor), 0.0f);
    lighting.fogParams = vec4(m_env.fogStart, m_env.fogEnd, m_env.fog ? 1.0f : 0.0f, static_cast<float>(m_lights.size()));
    lighting.output = vec4(m_shaderGamma ? 1.0f : 0.0f, 0, 0, 0);
    for (size_t i = 0; i < m_lights.size(); ++i) {
        const PointLight& l = m_lights[i];
        lighting.lights[i].positionRadius = vec4(l.position, l.radius);
        lighting.lights[i].colorIntensity = vec4(color::toLinear(l.color), l.intensity);
    }

    vec3 clear = m_env.clearColor;
    if (!m_shaderGamma) clear = color::toLinear(clear); // sRGB target: clear value is linear

    SDL_GPUColorTargetInfo colorInfo{};
    colorInfo.texture = m_colorTarget;
    colorInfo.clear_color = {clear.r, clear.g, clear.b, 1.0f};
    colorInfo.load_op = SDL_GPU_LOADOP_CLEAR;
    colorInfo.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPUDepthStencilTargetInfo depthInfo{};
    depthInfo.texture = m_depthTarget;
    depthInfo.clear_depth = 1.0f;
    depthInfo.load_op = SDL_GPU_LOADOP_CLEAR;
    depthInfo.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depthInfo.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depthInfo.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depthInfo.cycle = true;

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &colorInfo, 1, &depthInfo);
    if (!opaqueBatches.empty() || !transparentBatches.empty()) {
        SDL_PushGPUFragmentUniformData(cmd, 0, &lighting, sizeof(lighting));
        if (!opaqueBatches.empty()) {
            SDL_BindGPUGraphicsPipeline(pass, m_opaquePipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
            drawBatches(pass, cmd, opaqueBatches, viewProj);
        }
        if (!transparentBatches.empty()) {
            SDL_BindGPUGraphicsPipeline(pass, m_transparentPipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instanceBuffer, 1);
            drawBatches(pass, cmd, transparentBatches, viewProj);
        }
    }
    SDL_EndGPURenderPass(pass);

    // --- 2D overlay pass ---
    if (!overlayVerts.empty()) {
        SDL_GPUColorTargetInfo ovInfo{};
        ovInfo.texture = m_colorTarget;
        ovInfo.load_op = SDL_GPU_LOADOP_LOAD;
        ovInfo.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* ovPass = SDL_BeginGPURenderPass(cmd, &ovInfo, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(ovPass, m_overlayPipeline);
        mat4 proj = math::orthoPixels(static_cast<float>(width), static_cast<float>(height));
        SDL_PushGPUVertexUniformData(cmd, 0, &proj, sizeof(proj));
        OverlayFS ofs{vec4(m_shaderGamma ? 1.0f : 0.0f, 0, 0, 0)};
        SDL_PushGPUFragmentUniformData(cmd, 0, &ofs, sizeof(ofs));
        SDL_GPUBufferBinding vb{m_overlayBuffer, 0};
        SDL_BindGPUVertexBuffers(ovPass, 0, &vb, 1);
        SDL_DrawGPUPrimitives(ovPass, static_cast<u32>(overlayVerts.size()), 1, 0, 0);
        SDL_EndGPURenderPass(ovPass);
        m_stats.drawCalls++;
    }

    // --- Present ---
    if (!offscreen && haveSwapchain) {
        SDL_GPUBlitInfo blit{};
        blit.source.texture = m_colorTarget;
        blit.source.w = width;
        blit.source.h = height;
        blit.destination.texture = swapchain;
        blit.destination.w = swapWidth;
        blit.destination.h = swapHeight;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(cmd, &blit);
    }
    if (m_uiPass && haveSwapchain) m_uiPass(cmd, swapchain, swapWidth, swapHeight);

    if (m_capturePath.empty()) {
        SDL_SubmitGPUCommandBuffer(cmd);
        return;
    }

    // --- Optional capture to PNG ---
    SDL_GPUTransferBufferCreateInfo dl{};
    dl.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    dl.size = width * height * 4;
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(dev, &dl);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion region{};
    region.texture = m_colorTarget;
    region.w = width;
    region.h = height;
    region.d = 1;
    SDL_GPUTextureTransferInfo dst{};
    dst.transfer_buffer = download;
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    SDL_WaitForGPUFences(dev, true, &fence, 1);
    SDL_ReleaseGPUFence(dev, fence);
    writeCapture(download, width, height);
    SDL_ReleaseGPUTransferBuffer(dev, download);
}

void Renderer::writeCapture(SDL_GPUTransferBuffer* download, u32 width, u32 height) {
    auto* pixels = static_cast<u8*>(SDL_MapGPUTransferBuffer(m_device.handle(), download, false));
    // Force opaque alpha so the image looks like the screen.
    for (u32 i = 0; i < width * height; ++i) pixels[i * 4 + 3] = 255;
    if (stbi_write_png(m_capturePath.c_str(), static_cast<int>(width), static_cast<int>(height), 4, pixels,
                       static_cast<int>(width * 4))) {
        SD_INFO("Saved capture to {}", m_capturePath);
    } else {
        SD_ERROR("Failed to write capture {}", m_capturePath);
    }
    SDL_UnmapGPUTransferBuffer(m_device.handle(), download);
    m_capturePath.clear();
}

} // namespace sd
