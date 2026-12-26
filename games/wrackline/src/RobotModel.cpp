#include "RobotModel.h"
#include "core/Profile.h"
#include "RobotWounds.h"
#include "SiteMesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>

namespace wl {

mat4 withoutScale(const mat4& m) {
    mat4 r = m;
    for (int c = 0; c < 3; ++c) r[c] = vec4(glm::normalize(vec3(m[c])), 0.0f);
    return r;
}

void RobotModel::set(ModelRef m) {
    model = std::move(m);
    hullBone = -1;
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

void RobotModel::hide(std::string_view piece, bool hidden) {
    for (const int i : partsOf(piece)) looks[static_cast<size_t>(i)].hidden = hidden;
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

bool RobotModel::gone(const std::vector<int>& parts) const {
    return !parts.empty() && std::all_of(parts.begin(), parts.end(), [&](int i) { return looks[static_cast<size_t>(i)].hidden; });
}

bool RobotModel::blown() const {
    return gone(partsOf("body_turret")) || gone(partsOf("weak_battery")) || gone(partsOf("weak_core"));
}

std::vector<int> RobotModel::ruined(bool thrown) const {
    using Is = Ruin::Is;
    std::vector<int> show;
    const auto has = [&](Is is) { return std::any_of(ruins.begin(), ruins.end(), [&](const Ruin& r) { return r.is == is; }); };
    const std::vector<int> head = partsOf("body_turret");
    const bool gutted = blown() && has(Is::Hull);
    // The wreck of a turret has its mast on: without one the turret stays as it was, with the mounts of what it lost.
    const bool charred = has(Is::Turret) && !gone(partsOf("part_mast"));
    for (size_t i = 0; i < ruins.size(); ++i) {
        const Ruin& r = ruins[i];
        bool shows = false;
        if (r.is == Is::Hull) shows = !thrown && gutted;
        else if (r.is == Is::Turret) shows = thrown && charred;
        else if (!gone(r.of)) shows = false;
        else if (thrown) shows = !head.empty() && r.body == head && !charred;
        else shows = !gone(r.body) && !(gutted && r.onHull); // the wreck of the hull has its own bare ribs
        if (shows) show.push_back(static_cast<int>(i));
    }
    return show;
}

bool RobotModel::scarred(int part) const {
    const std::string& name = model->parts[static_cast<size_t>(part)].name;
    return std::any_of(ruins.begin(), ruins.end(), [&](const Ruin& r) {
        if (r.is == Ruin::Is::Hull && blown() && (name == "body_turret" || name.starts_with("weak_") || name.starts_with("plate_"))) return true;
        return r.is == Ruin::Is::Mount && std::find(r.of.begin(), r.of.end(), part) != r.of.end();
    });
}

std::vector<RobotModel::Ruin> ruinsOf(const RobotModel& robot, const std::vector<int>& on, const std::vector<std::string>& names, const std::vector<int>& damageOn) {
    const std::vector<ModelPart>& parts = robot.model->parts;
    // Everything but its legs: those stay on a wreck.
    const auto leg = [](const std::string& name) {
        constexpr std::array kLegs{"body_arm", "body_shin", "body_steer", "body_strut", "body_fold"};
        return std::any_of(kLegs.begin(), kLegs.end(), [&](const char* l) { return name.starts_with(l); });
    };
    std::vector<RobotModel::Ruin> ruins;
    for (size_t k = 0; k < names.size(); ++k) {
        RobotModel::Ruin r;
        if (names[k] == "wreck_hull") r.is = RobotModel::Ruin::Is::Hull;
        else if (names[k] == "wreck_turret") r.is = RobotModel::Ruin::Is::Turret;
        else if (names[k].starts_with("scar_")) r.of = robot.partsOf(names[k].substr(5));
        for (size_t i = 0; i < parts.size(); ++i) {
            // The lamp may look elsewhere, and the wreck has cold radiators of its own.
            if (r.is == RobotModel::Ruin::Is::Hull && (parts[i].name == "eye_lamp" || parts[i].name.starts_with("weak_radiator"))) r.of.push_back(static_cast<int>(i));
            if (!parts[i].name.starts_with("body_")) continue;
            if (on[i] == damageOn[k]) r.body.push_back(static_cast<int>(i));
            if (r.is == RobotModel::Ruin::Is::Hull && !leg(parts[i].name)) r.of.push_back(static_cast<int>(i));
        }
        r.onHull = !r.body.empty() && !leg(parts[static_cast<size_t>(r.body.front())].name);
        ruins.push_back(std::move(r));
    }
    return ruins;
}

namespace {

constexpr float kWreckTone = 0.78f; // a wreck of its own is painted burnt already

// The file with what is under its pieces, from the first hit on, and what each part of that belongs to.
void loadDamage(const RobotModel& robot, Renderer& renderer) {
    if (!robot.askedForDamage) {
        if (std::none_of(robot.looks.begin(), robot.looks.end(), [](const RobotModel::Look& l) { return l.hidden || l.scorch > 0.0f; })) return;
        robot.askedForDamage = true;
        const std::string& name = robot.model->name;
        const std::string file = name.substr(0, name.rfind('.')) + "_damage.glb";
        if (std::error_code ec; std::filesystem::exists(assets::path(file), ec)) robot.damage = renderer.loadModelAsync(file);
    }
    if (!robot.damage || robot.damage->loading || !robot.ruins.empty()) return;
    const std::vector<Joint>&bones = robot.model->skeleton.joints, &same = robot.damage->skeleton.joints;
    if (!std::equal(bones.begin(), bones.end(), same.begin(), same.end(), [](const Joint& a, const Joint& b) { return a.name == b.name; })) {
        SD_WARN("Robot model '{}' has other bones than '{}'", robot.damage->name, robot.model->name);
        robot.damage = nullptr;
        return;
    }
    AABB box;
    std::vector<int> on, damageOn;
    std::vector<std::string> names;
    for (const ModelPart& p : robot.model->parts) on.push_back(boneOf(p, box));
    for (const ModelPart& p : robot.damage->parts) damageOn.push_back(boneOf(p, box)), names.push_back(p.name);
    robot.ruins = ruinsOf(robot, on, names, damageOn);
}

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

namespace {
constexpr float kShades = 60.0f; // m
// The sky that its hull keeps off the ground: of all that hangs on one bone, the underside of the largest.
void shadeBelow(const RobotModel& robot, const mat4& at, const std::vector<mat4>& skin, Renderer& renderer) {
    if (robot.hullBone == -1) {
        robot.hullBone = -2;
        std::vector<AABB> on;
        for (const ModelPart& part : robot.model->parts) {
            if (!part.mesh) continue;
            const std::vector<AABB>& of = part.mesh->jointBounds();
            on.resize(std::max(on.size(), of.size()), AABB{vec3(1.0e9f), vec3(-1.0e9f)});
            for (size_t j = 0; j < of.size(); ++j)
                if (of[j].min.x <= of[j].max.x) on[j].min = glm::min(on[j].min, of[j].min), on[j].max = glm::max(on[j].max, of[j].max);
        }
        float most = 0.0f;
        for (size_t j = 0; j < on.size(); ++j) {
            const vec3 size = on[j].max - on[j].min;
            if (size.x > 0.0f && size.x * size.y * size.z > most) most = size.x * size.y * size.z, robot.hullBone = static_cast<int>(j), robot.hull = on[j];
        }
    }
    if (robot.hullBone < 0 || robot.hullBone >= static_cast<int>(skin.size())) return;
    const mat4 m = at * skin[static_cast<size_t>(robot.hullBone)];
    const vec3 middle = robot.hull.center(), half = 0.5f * (robot.hull.max - robot.hull.min) * vec3(0.9f, 1.0f, 0.9f); // its corners are round
    renderer.addUnderside({vec3(m * vec4(middle.x, robot.hull.min.y, middle.z, 1.0f)), vec3(m * vec4(half.x, 0.0f, 0.0f, 0.0f)), vec3(m * vec4(0.0f, 0.0f, half.z, 0.0f))});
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
        loadDamage(robot, renderer);
        if (robot.opacity > 0.5f && distance < kShades) shadeBelow(robot, at, skin, renderer);
        const std::vector<int> ruined = robot.ruined(false);
        std::vector<bool> replaced(robot.looks.size());
        for (const int i : ruined) {
            const RobotModel::Ruin& r = robot.ruins[static_cast<size_t>(i)];
            const bool wreck = r.is == RobotModel::Ruin::Is::Hull;
            for (const int k : wreck ? r.of : std::vector<int>{}) replaced[static_cast<size_t>(k)] = true;
            if (r.body.empty()) continue;
            const ModelPart& part = robot.damage->parts[static_cast<size_t>(i)];
            const RobotModel::Look& look = robot.looks[static_cast<size_t>(r.body.front())];
            Material m = part.material;
            scorched(m, look.scorch, robot.seed, wreck ? kWreckTone : look.tone);
            m.color.a *= robot.opacity;
            renderer.drawSkinnedMesh(*part.mesh, at, m, skin);
        }
        for (size_t k = 0; k < shown->parts.size(); ++k) {
            const size_t i = shown == robot.model.get() ? k : static_cast<size_t>(std::atoi(shown->parts[k].name.c_str()));
            if (i >= robot.looks.size()) continue;
            const RobotModel::Look& look = robot.looks[i];
            if (look.hidden || replaced[i]) continue;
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
        for (const int i : piece.ruins) {
            const ModelPart& part = piece.damage->parts[static_cast<size_t>(i)];
            Material m = part.material;
            scorched(m, piece.scorch, piece.seed, kWreckTone);
            renderer.drawSkinnedMesh(*part.mesh, at, m, piece.skin);
        }
    }
}

} // namespace wl
