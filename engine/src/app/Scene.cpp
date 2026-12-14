#include "app/Scene.h"
#include "render/Renderer.h"

namespace sd {

void Scene::render(Renderer& renderer, float alpha) {
    renderer.beginFrame(camera, environment);
    m_world.render(renderer, alpha);
    renderOverlay(renderer);
}

} // namespace sd
