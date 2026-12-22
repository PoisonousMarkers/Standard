#include "RobotModel.h"

namespace wl {

mat4 withoutScale(const mat4& m) {
    mat4 r = m;
    for (int c = 0; c < 3; ++c) r[c] = vec4(glm::normalize(vec3(m[c])), 0.0f);
    return r;
}

void RobotModel::set(ModelRef m) {
    model = std::move(m);
    joints.assign(model->skeleton.joints.size(), kNullEntity);
    looks.assign(model->parts.size(), {});
}

void RobotModel::bind(std::string_view bone, Entity node) {
    const int j = model->skeleton.find(bone);
    if (j >= 0) joints[static_cast<size_t>(j)] = node;
    else SD_WARN("Robot model '{}' has no bone '{}'", model->name, bone);
}

std::vector<int> RobotModel::partsOf(std::string_view piece) const {
    std::vector<int> found;
    for (size_t i = 0; i < model->parts.size(); ++i)
        if (model->parts[i].name == piece) found.push_back(static_cast<int>(i));
    return found;
}

void RobotModel::hide(std::string_view piece) {
    for (const int i : partsOf(piece)) looks[static_cast<size_t>(i)].hidden = true;
}

void RobotModel::glow(std::string_view piece, const vec3& colour, float power) {
    for (const int i : partsOf(piece)) {
        const auto n = static_cast<size_t>(i);
        if (glm::length(model->parts[n].material.emissive) < 1.0e-3f) continue;
        looks[n].glow = power;
        looks[n].colour = colour;
    }
}

void drawRobotModels(const World& world, Renderer& renderer, float alpha) {
    std::vector<mat4> bones, skin;
    for (auto [e, robot] : world.registry().view<RobotModel>().each()) {
        if (!robot.model || robot.model->loading || world.pendingDestroy(e)) continue;
        const auto& joints = robot.model->skeleton.joints;
        if (joints.size() != robot.joints.size() || robot.looks.size() != robot.model->parts.size()) continue;
        const mat4 at = world.interpolatedWorldMatrix(e, alpha), back = glm::inverse(at);
        bones.resize(joints.size());
        skin.resize(joints.size());
        for (size_t j = 0; j < joints.size(); ++j) {
            const Entity node = robot.joints[j];
            const mat4 parent = joints[j].parent >= 0 ? bones[static_cast<size_t>(joints[j].parent)] : mat4(1.0f);
            bones[j] = node != kNullEntity && world.valid(node) ? back * world.interpolatedWorldMatrix(node, alpha)
                                                                : parent * joints[j].preTransform * joints[j].rest.matrix();
            skin[j] = bones[j] * joints[j].inverseBind;
        }
        for (size_t i = 0; i < robot.looks.size(); ++i) {
            const RobotModel::Look& look = robot.looks[i];
            if (look.hidden) continue;
            const ModelPart& part = robot.model->parts[i];
            Material m = part.material;
            if (look.glow >= 0.0f) {
                m.emissive = look.colour;
                m.emissiveIntensity = look.glow;
                m.color = vec4(look.colour * math::saturate(0.12f + look.glow * 0.2f), m.color.a);
            }
            renderer.drawSkinnedMesh(*part.mesh, at, m, skin);
        }
    }
    for (auto [e, piece] : world.registry().view<ModelPiece>().each()) {
        if (!piece.model || piece.model->loading || world.pendingDestroy(e)) continue;
        const mat4 at = withoutScale(world.interpolatedWorldMatrix(e, alpha)) * piece.fit;
        for (const int i : piece.parts) {
            if (i >= static_cast<int>(piece.model->parts.size())) continue;
            const ModelPart& part = piece.model->parts[static_cast<size_t>(i)];
            Material m = part.material;
            m.emissiveIntensity = 0.0f;
            renderer.drawSkinnedMesh(*part.mesh, at, m, piece.model->restSkinMatrices);
        }
    }
}

} // namespace wl
