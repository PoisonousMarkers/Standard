#pragma once
// Scene classes by name, so the editor's Play button (and scene files, through
// SceneSettings::sceneType) can start a game's scene without knowing its type.
//
//   sd::registerScene<LanternLevel>("LanternLevel");   // once, at startup
//
//   if (auto scene = sd::createScene("LanternLevel")) app.setScene(std::move(scene));
#include "app/Scene.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sd {

using SceneFactory = std::function<std::unique_ptr<Scene>()>;

// Registering a name again replaces the earlier factory.
void registerScene(const std::string& name, SceneFactory factory);

template <typename T> void registerScene(const std::string& name) {
    registerScene(name, [] { return std::unique_ptr<Scene>(std::make_unique<T>()); });
}

// A new instance (with Scene::name set), or nullptr if nothing is registered under that name.
std::unique_ptr<Scene> createScene(const std::string& name);

bool isSceneRegistered(const std::string& name);

// In registration order.
std::vector<std::string> sceneNames();

} // namespace sd
