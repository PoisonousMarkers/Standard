#include "render/AssetReload.h"
#include "assets/AssetWatcher.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Model.h"
#include "render/Renderer.h"
#include "render/Texture.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL_gpu.h>
#include <utility>

namespace sd {

namespace {
// Reloads run between frames (AssetWatcher::update at the start of a frame), so no
// command buffer is being recorded; waiting for the GPU makes sure no frame in
// flight still samples the old texture or mesh buffers when they are released.
void waitForGpu(Renderer& renderer) { SDL_WaitForGPUIdle(renderer.device().handle()); }
} // namespace

void RendererHotReload::watchTexture(Renderer& renderer, const std::string& assetPath, bool srgb,
                                     const Ref<Texture>& texture) {
    AssetWatcher* watcher = renderer.m_assetWatcher;
    if (!watcher || !texture) return;
    const std::string file = assets::path(assetPath);
    std::weak_ptr<Texture> weak = texture;
    watcher->watch(
        file,
        [&renderer, assetPath, file, srgb, weak] {
            Ref<Texture> target = weak.lock();
            if (!target) return;
            SD_PROFILE_SCOPE("Reload texture");
            auto bytes = assets::readFileBytes(file);
            if (!bytes) return; // still being written; the next change retries
            auto image = Image::decode(bytes->data(), bytes->size());
            if (!image) {
                SD_WARN("Hot reload: could not decode texture '{}', keeping the old one", assetPath);
                return;
            }
            Ref<Texture> fresh = renderer.createTexture(*image, srgb, true);
            if (!fresh) return;
            waitForGpu(renderer);
            target->swap(*fresh); // `fresh` now holds the old GPU texture and frees it
            SD_INFO("Reloaded texture '{}' ({}x{})", assetPath, target->width(), target->height());
        },
        weak);
}

void RendererHotReload::watchModel(Renderer& renderer, const std::string& assetPath, const Ref<Model>& model) {
    AssetWatcher* watcher = renderer.m_assetWatcher;
    if (!watcher || !model) return;
    std::weak_ptr<Model> weak = model;
    watcher->watch(
        assets::path(assetPath),
        [&renderer, assetPath, weak] {
            Ref<Model> target = weak.lock();
            if (!target) return;
            SD_PROFILE_SCOPE("Reload model");
            // Build a fresh model through the normal loader: drop the cache entry so it
            // doesn't return `target`, and keep it from registering another watch.
            AssetWatcher* saved = std::exchange(renderer.m_assetWatcher, nullptr);
            renderer.m_modelCache.erase(assetPath);
            Ref<Model> fresh = renderer.loadModel(assetPath);
            renderer.m_assetWatcher = saved;
            renderer.m_modelCache[assetPath] = target;
            if (!fresh) {
                SD_WARN("Hot reload: could not load model '{}', keeping the old one", assetPath);
                return;
            }
            waitForGpu(renderer);
            std::swap(target->parts, fresh->parts); // old meshes and textures die with `fresh`
            target->bounds = fresh->bounds;
            std::swap(target->nodes, fresh->nodes);
            std::swap(target->jointNodes, fresh->jointNodes);
            std::swap(target->lights, fresh->lights);
            // Animators hold clip indices and pose buffers for the old skeleton; the new
            // revision makes them look their clips up by name again (animation/Animator.cpp).
            std::swap(target->skeleton, fresh->skeleton);
            std::swap(target->animations, fresh->animations);
            std::swap(target->restJointMatrices, fresh->restJointMatrices);
            std::swap(target->restSkinMatrices, fresh->restSkinMatrices);
            target->revision++;
            fresh.reset();
            SD_INFO("Reloaded model '{}' ({} parts)", assetPath, target->parts.size());
        },
        weak);
}

} // namespace sd
