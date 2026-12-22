#pragma once
// Model files without their pictures: bones and names, nothing on a GPU.
#include "render/Model.h"
#include <algorithm>
#include <doctest/doctest.h>

namespace wl {
using namespace sd;

inline ModelData modelFile(const std::string& name) {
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

} // namespace wl
