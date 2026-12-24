#include "RobotModel.h"
#include "core/Profile.h"
#include "RobotWounds.h"
#include "SiteMesh.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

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

std::vector<mat4> RobotModel::pose(const World& world, Entity root, float alpha) const {
    static thread_local WorldMatrices now; // kept: a wreck asks once for every piece
    now.begin(world, alpha);
    return pose(world, root, now);
}

std::vector<mat4> RobotModel::pose(const World& world, Entity root, WorldMatrices& now) const {
    const std::vector<Joint>& bones = model->skeleton.joints;
    const mat4 back = glm::inverse(now(root));
    std::vector<mat4> at(bones.size()), skin(bones.size());
    for (size_t j = 0; j < bones.size(); ++j) {
        const mat4 parent = bones[j].parent >= 0 ? at[static_cast<size_t>(bones[j].parent)] : mat4(1.0f);
        at[j] = joints[j] != kNullEntity && world.valid(joints[j]) ? affineMul(back, now(joints[j])) : parent * bones[j].preTransform * bones[j].rest.matrix();
        skin[j] = affineMul(at[j], bones[j].inverseBind);
    }
    return skin;
}

namespace {
// PLACEHOLDER: m, for the eye without a sight. A machine with 40 parts is 40 draw calls, and there are 60 machines.
constexpr float kFar = 40.0f, kFarther = 110.0f, kGone = 420.0f;

// Which of the three: the model itself, as soon as something has come off.
const Model* shownAs(const RobotModel& robot, Renderer& renderer, float distance) {
    if (distance < kFar || std::any_of(robot.looks.begin(), robot.looks.end(), [](const RobotModel::Look& l) { return l.hidden; })) return robot.model.get();
    ModelRef& m = distance < kFarther ? robot.far : robot.farther;
    if (!m) m = renderer.loadModelAsync(robot.model->name, distance < kFarther ? SiteMesh::machine(0.04f, false) : SiteMesh::machine(0.10f, true));
    return m && !m->loading && !m->parts.empty() ? m.get() : robot.model.get();
}
} // namespace

void drawRobotModels(const World& world, Renderer& renderer, float alpha) {
    SD_PROFILE_SCOPE("Robot models");
    static thread_local WorldMatrices now;
    now.begin(world, alpha);
    const Camera& eye = renderer.camera();
    const float zoom = std::tan(0.5f * eye.fovY) / std::tan(math::radians(30.0f));
    for (auto [e, robot] : world.registry().view<RobotModel>().each()) {
        if (!robot.model || robot.model->loading || robot.opacity <= 0.0f || world.pendingDestroy(e)) continue;
        if (robot.joints.size() != robot.model->skeleton.joints.size() || robot.looks.size() != robot.model->parts.size()) continue;
        const mat4 at = now(e);
        const float distance = glm::length(vec3(at[3]) - eye.position) * zoom;
        if (distance > kGone) continue;
        const std::vector<mat4> skin = robot.pose(world, e, now);
        const Model* shown = shownAs(robot, renderer, distance);
        for (size_t k = 0; k < shown->parts.size(); ++k) {
            const size_t i = shown == robot.model.get() ? k : static_cast<size_t>(std::atoi(shown->parts[k].name.c_str()));
            if (i >= robot.looks.size()) continue;
            const RobotModel::Look& look = robot.looks[i];
            if (look.hidden) continue;
            const ModelPart& part = robot.model->parts[i];
            Material m = part.material;
            if (look.glow >= 0.0f) {
                m.emissive = look.colour;
                m.emissiveIntensity = look.glow;
                m.color = vec4(look.colour * math::saturate(0.12f + look.glow * 0.2f), m.color.a);
            }
            if (look.glow < 0.0f) scorched(m, look.scorch, robot.seed, look.tone);
            m.color.a *= robot.opacity;
            renderer.drawSkinnedMesh(*shown->parts[k].mesh, at, m, skin);
        }
    }
    for (auto [e, piece] : world.registry().view<ModelPiece>().each()) {
        if (!piece.model || piece.model->loading || world.pendingDestroy(e)) continue;
        const mat4 at = withoutScale(now(e)) * piece.fit;
        for (const int i : piece.parts) {
            if (i >= static_cast<int>(piece.model->parts.size())) continue;
            const ModelPart& part = piece.model->parts[static_cast<size_t>(i)];
            Material m = part.material;
            if (glm::length(m.emissive) > 1.0e-3f) m.color = vec4(vec3(m.color) * 0.12f, m.color.a); // its light is out
            m.emissiveIntensity = 0.0f;
            scorched(m, piece.scorch, piece.seed, piece.tone);
            renderer.drawSkinnedMesh(*part.mesh, at, m, piece.skin);
        }
    }
}

} // namespace wl
