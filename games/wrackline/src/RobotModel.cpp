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
    for (size_t i = 0; i < looks.size(); ++i) looks[i].hidden = model->parts[i].name.ends_with(kUpperHalf) || model->parts[i].name.ends_with(kLowerHalf);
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

void RobotModel::show(std::string_view piece) {
    for (const int i : partsOf(piece)) looks[static_cast<size_t>(i)].hidden = false;
}

void RobotModel::glow(std::string_view piece, const vec3& colour, float power) {
    for (const int i : partsOf(piece)) {
        const auto n = static_cast<size_t>(i);
        if (glm::length(model->parts[n].material.emissive) < 1.0e-3f) continue;
        looks[n].glow = power;
        looks[n].colour = colour;
    }
}

std::vector<mat4> RobotModel::pose(const World& world, Entity root, float alpha) const {
    const auto now = [&](Entity e) { return alpha < 0.0f ? world.worldMatrix(e) : world.interpolatedWorldMatrix(e, alpha); };
    const std::vector<Joint>& bones = model->skeleton.joints;
    const mat4 back = glm::inverse(now(root));
    std::vector<mat4> at(bones.size()), skin(bones.size());
    for (size_t j = 0; j < bones.size(); ++j) {
        const mat4 parent = bones[j].parent >= 0 ? at[static_cast<size_t>(bones[j].parent)] : mat4(1.0f);
        at[j] = joints[j] != kNullEntity && world.valid(joints[j]) ? back * now(joints[j]) : parent * bones[j].preTransform * bones[j].rest.matrix();
        skin[j] = at[j] * bones[j].inverseBind;
    }
    return skin;
}

void drawRobotModels(const World& world, Renderer& renderer, float alpha) {
    for (auto [e, robot] : world.registry().view<RobotModel>().each()) {
        if (!robot.model || robot.model->loading || robot.opacity <= 0.0f || world.pendingDestroy(e)) continue;
        if (robot.joints.size() != robot.model->skeleton.joints.size() || robot.looks.size() != robot.model->parts.size()) continue;
        const mat4 at = world.interpolatedWorldMatrix(e, alpha);
        const std::vector<mat4> skin = robot.pose(world, e, alpha);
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
            m.color.a *= robot.opacity;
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
            if (glm::length(m.emissive) > 1.0e-3f) m.color = vec4(vec3(m.color) * 0.12f, m.color.a); // its light is out
            m.emissiveIntensity = 0.0f;
            renderer.drawSkinnedMesh(*part.mesh, at, m, piece.skin);
        }
    }
}

} // namespace wl
