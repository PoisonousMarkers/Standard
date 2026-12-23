#pragma once
// Model files without their pictures: bones and names, nothing on a GPU.
#include "render/Model.h"
#include "Contact.h"
#include "Tuning.h"
#include <algorithm>
#include <filesystem>
#include <doctest/doctest.h>

namespace wl {
using namespace sd;

inline std::string privateName(const std::string& n) { const char* w = n == "wracker" ? std::getenv("WRACKER") : nullptr; return w ? w : n; } // PRIVATE
inline ModelData modelFile(const std::string& name1) {
    const std::string name = privateName(name1);
    auto data = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/stage-03/" + name + ".glb");
    REQUIRE(data);
    return std::move(*data);
}
inline ModelRef bonesOf(const ModelData& file, const std::string& name, const std::vector<std::string>& without = {}) {
    auto model = std::make_shared<Model>();
    model->name = name;
    model->skeleton = file.skeleton;
    for (const Joint& j : file.skeleton.joints)
        model->restJointMatrices.push_back((j.parent < 0 ? mat4(1.0f) : model->restJointMatrices[static_cast<size_t>(j.parent)]) * j.preTransform * j.rest.matrix());
    for (const ModelData::Part& p : file.parts)
        if (std::find(without.begin(), without.end(), p.name) == without.end()) model->parts.push_back({p.name, nullptr, p.material, p.transform});
    return model;
}

// The shapes of the figure and the guns: read once for all tests of a run.
inline std::shared_ptr<const FigureShapes> figureShapes() {
    static const std::shared_ptr<const FigureShapes> all = [] {
        std::vector<std::string> names;
        for (int g = 0; g < kWeaponCount; ++g) names.push_back(weaponItem(g));
        return FigureShapes::load([](const std::string& name) -> std::optional<ModelData> {
            for (const char* folder : {"stage-03/", "props/"})
                if (const std::string file = std::string(WL_DATA_DIR) + "/../models/" + folder + privateName(name) + ".glb"; std::filesystem::exists(file)) return gltf::parseFile(file, gltf::Images::Shared);
            return std::nullopt;
        }, names);
    }();
    return all;
}

} // namespace wl
