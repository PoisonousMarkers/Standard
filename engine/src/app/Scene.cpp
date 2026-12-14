#include "app/Scene.h"
#include "app/Application.h"
#include "render/Renderer.h"
#include "scripting/ScriptEngine.h"

namespace sd {

Scene::Scene() = default;
Scene::~Scene() = default; // here, where ScriptEngine is complete

void Scene::render(Renderer& renderer, float alpha) {
    renderer.beginFrame(camera, environment);
    m_world.render(renderer, alpha);
    renderOverlay(renderer);
}

ScriptEngine& Scene::scripts() {
    if (!m_scripts) {
        m_scripts = std::make_unique<ScriptEngine>(m_world, m_physics);
        m_scripts->setNavigation(&m_navigation);
    }
    return *m_scripts;
}

ScriptEngine* Scene::activeScripts() {
    if (!m_scripts) {
        auto view = m_world.view<Script>();
        if (view.begin() == view.end()) return nullptr;
        scripts();
    }
    // The scene may have been given to an Application after its engine was created.
    if (m_app) {
        m_scripts->setInput(&m_app->input());
        m_scripts->setAudio(&m_app->audio());
        m_scripts->setMeshLibrary(&m_app->renderer().meshes());
        m_navigation.setMeshLibrary(&m_app->renderer().meshes());
        m_scripts->setAssetWatcher(&m_app->assetWatcher());
        m_scripts->setSaveSystem(&m_app->saves());
    }
    return m_scripts.get();
}

void Scene::scriptFixedUpdate(float dt) {
    if (ScriptEngine* s = activeScripts()) s->fixedUpdate(dt);
}

void Scene::scriptContacts() {
    if (m_scripts) m_scripts->dispatchContacts();
}

void Scene::scriptUpdate(float dt) {
    if (ScriptEngine* s = activeScripts()) s->update(dt);
}

void Scene::scriptCollectDestroyed() {
    if (m_scripts) m_scripts->collectDestroyed();
}

} // namespace sd
