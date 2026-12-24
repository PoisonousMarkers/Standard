#include "app/Scene.h"
#include "app/Application.h"
#include "render/Renderer.h"
#include "scripting/ScriptEngine.h"
#include "ui/UiContext.h"

namespace sd {

Scene::Scene() = default;
// Here, where ScriptEngine and UiContext are complete. The scripts go first: their destroy hooks
// may still use the UI.
Scene::~Scene() { m_scripts.reset(); }

UiContext& Scene::ui() {
    if (!m_ui) m_ui = std::make_unique<UiContext>();
    if (m_app) m_ui->setAudio(&m_app->audio());
    return *m_ui;
}

void Scene::render(Renderer& renderer, float alpha) {
    renderer.beginFrame(camera, environment);
    m_world.render(renderer, alpha);
    renderOverlay(renderer);
}

ScriptEngine& Scene::scripts() {
    if (!m_scripts) {
        m_scripts = std::make_unique<ScriptEngine>(m_world, m_physics);
        m_scripts->setNavigation(&m_navigation);
        m_scripts->setEnvironment(&environment);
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
        m_scripts->setUi(&ui());
        Application* app = m_app;
        m_scripts->setQuitHandler([app](int code) { app->quit(code); });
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

void Scene::scriptQuit() {
    if (ScriptEngine* s = activeScripts()) s->notifyQuit();
}

} // namespace sd
