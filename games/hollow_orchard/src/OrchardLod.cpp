// Distance models. A tree in leaf is tens of thousands of triangles, and the hill holds
// seventy of them, each drawn again for every shadow cascade: only the few you stand beside
// get the full models. The lighter ones come from the art set, the apple's from tools/make_lods.py.
#include "Orchard.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace ho {

namespace {

// Which model at this distance: 0 full, 1 lighter, 2 lightest. A model is kept until the
// camera is a little past the line, so walking along it never flickers.
int levelAt(float distance, int current, float firstLine, float secondLine) {
    constexpr float kSlack = 0.75f;
    const float a = current >= 1 ? firstLine - kSlack : firstLine + kSlack;
    const float b = current >= 2 ? secondLine - kSlack : secondLine + kSlack;
    return distance < a ? 0 : distance < b ? 1 : 2;
}

} // namespace

void OrchardScene::registerLods(const std::string& file, const ModelRef& full) {
    if (!full || m_lods.contains(full.get())) return;
    const std::string stem = file.substr(0, file.rfind('.'));
    std::array<ModelRef, 2> levels{};
    for (size_t i = 0; i < levels.size(); ++i) {
        const std::string path = "models/lod/" + stem + "_lod" + std::to_string(i + 1) + ".glb";
        if (!SDL_GetPathInfo((assets::root() + path).c_str(), nullptr)) return;
        const ModelRef shape = app().renderer().loadModel(path);
        if (!shape || shape->parts.size() != full->parts.size()) {
            SD_WARN("Hollow Orchard: {} doesn't match its full model; make its distance models again", path);
            return;
        }
        // The same parts with the full model's materials, so both share one set of textures.
        auto level = std::make_shared<Model>(*shape);
        for (size_t p = 0; p < level->parts.size(); ++p) level->parts[p].material = full->parts[p].material;
        levels[i] = std::move(level);
    }
    m_lods.emplace(full.get(), std::move(levels));
}

const ModelRef& OrchardScene::lodModel(const ModelRef& full, int level) const {
    if (level <= 0 || !full) return full;
    const auto it = m_lods.find(full.get());
    return it == m_lods.end() ? full : it->second[static_cast<size_t>(std::min(level, 2) - 1)];
}

void OrchardScene::updateLods() {
    const vec3 eye = camera.position;
    for (LodProp& p : m_lodProps) {
        const int level = levelAt(glm::distance(eye, p.position), p.level, 9.0f, 24.0f);
        if (level == p.level) continue;
        p.level = level;
        world().get<ModelRenderer>(p.entity).model = lodModel(p.full, level);
    }
    const Season season = m_cal.season();
    const ModelRef& leaves = m_leafModels[static_cast<size_t>(season == Season::Spring ? 0 : season == Season::Summer ? 1 : 2)];
    for (TreeSlot& s : m_trees) {
        const float distance = glm::distance(eye, s.base + vec3(0.0f, 1.6f * s.scale, 0.0f));
        // On a tree close by, only the clusters within a few steps are full; its far side is not.
        if (const int level = levelAt(distance, s.lod, 6.5f, 18.0f); level == 0 || level != s.lod) {
            s.lod = level;
            const mat4 toWorld = level == 0 ? treeMatrix(s) : mat4(1.0f);
            const auto show = [&](const std::vector<Entity>& pieces, const ModelRef& full) {
                for (Entity e : pieces) {
                    ModelRef& model = world().get<ModelRenderer>(e).model;
                    int own = level;
                    if (level == 0) {
                        const vec3 at{toWorld * vec4(world().get<Transform>(e).position, 1.0f)};
                        own = std::min(levelAt(glm::distance(eye, at), model == full ? 0 : 1, 3.0f, 18.0f), 1);
                    }
                    if (const ModelRef& wanted = lodModel(full, own); model != wanted) model = wanted;
                }
            };
            show(s.clusters, leaves);
            show(s.sprays, m_sprayModel);
        }
        // Fruit by the piece on a tree within reach: only the few in front of your face are full.
        const int level = levelAt(distance, s.fruitLod, 5.0f, 14.0f);
        if (level != 0 && level == s.fruitLod) continue;
        s.fruitLod = level;
        const mat4 toWorld = treeMatrix(s);
        for (Entity e : s.fruit) {
            if (e == kNullEntity) continue;
            auto* m = world().tryGet<ModelRenderer>(e);
            if (!m) continue;
            const bool close = level == 0 && glm::distance(eye, vec3(toWorld * vec4(world().get<Transform>(e).position, 1.0f))) < 1.6f;
            m->model = lodModel(m_appleModel, close ? 0 : std::max(level, 1));
        }
    }
}

} // namespace ho
