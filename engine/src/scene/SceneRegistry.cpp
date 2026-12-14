#include "scene/SceneRegistry.h"
#include <utility>

namespace sd {

namespace {
using Entry = std::pair<std::string, SceneFactory>;

std::vector<Entry>& entries() {
    static std::vector<Entry> list; // function-local, so registering from static initializers works
    return list;
}

Entry* findEntry(const std::string& name) {
    for (Entry& e : entries())
        if (e.first == name) return &e;
    return nullptr;
}
} // namespace

void registerScene(const std::string& name, SceneFactory factory) {
    if (Entry* e = findEntry(name)) e->second = std::move(factory);
    else entries().emplace_back(name, std::move(factory));
}

std::unique_ptr<Scene> createScene(const std::string& name) {
    Entry* e = findEntry(name);
    std::unique_ptr<Scene> scene = e && e->second ? e->second() : nullptr;
    if (scene) scene->name = name;
    return scene;
}

bool isSceneRegistered(const std::string& name) { return findEntry(name) != nullptr; }

std::vector<std::string> sceneNames() {
    std::vector<std::string> names;
    for (const Entry& e : entries()) names.push_back(e.first);
    return names;
}

} // namespace sd
