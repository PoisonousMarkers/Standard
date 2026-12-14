#pragma once
// Hot reload of Renderer-loaded assets. Renderer::loadTexture and loadModel call
// these to register their files with the Application's AssetWatcher; a change
// rebuilds the asset and swaps it into the existing Texture / Model object, so
// every TextureRef / ModelRef keeps working. Kept out of Renderer.cpp on purpose.
#include "core/Types.h"
#include <string>

namespace sd {

class Renderer;
class Texture;
struct Model;

struct RendererHotReload {
    static void watchTexture(Renderer& renderer, const std::string& assetPath, bool srgb, const Ref<Texture>& texture);
    static void watchModel(Renderer& renderer, const std::string& assetPath, const Ref<Model>& model);
};

} // namespace sd
