#include "ModelScene.h"
#include <algorithm>
#include <cstdlib>
#include <glm/gtx/quaternion.hpp>

namespace wl {

std::vector<std::string> ModelScene::list(const std::string& text) {
    std::vector<std::string> found;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(',', at), text.size());
        if (end > at) found.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return found;
}

static vec3 axisOf(const std::string& name) { return name == "x" ? vec3(1, 0, 0) : name == "z" ? vec3(0, 0, 1) : vec3(0, 1, 0); }

std::vector<ModelScene::Turn> ModelScene::turns(const std::string& text) {
    std::vector<Turn> found;
    for (const std::string& one : list(text)) {
        const size_t is = one.find('='), colon = one.find(':');
        if (is == std::string::npos || colon == std::string::npos || colon < is + 2) {
            SD_WARN("--turn wants joint=x:degrees, not '{}'", one);
            continue;
        }
        const std::string axis = one.substr(is + 1, colon - is - 1);
        Turn t{one.substr(0, is), axisOf(axis), static_cast<float>(std::atof(one.c_str() + colon + 1))};
        if (std::count(axis.begin(), axis.end(), '/') == 2 && std::sscanf(axis.c_str(), "%f/%f/%f", &t.axis.x, &t.axis.y, &t.axis.z) == 3) t.axis = glm::normalize(t.axis);
        found.push_back(t);
    }
    return found;
}

Entity ModelScene::stand(const ModelRef& model, const vec3& at) {
    const Entity root = world().create(Transform{at}, "Model");
    world().add<RobotModel>(root).set(model);
    std::vector<Entity> nodes;
    for (const Joint& j : model->skeleton.joints) {
        const Entity e = world().create(Transform::fromMatrix(j.preTransform * j.rest.matrix()), j.name);
        world().setParent(e, j.parent < 0 ? root : nodes[static_cast<size_t>(j.parent)], false);
        nodes.push_back(e);
    }
    world().get<RobotModel>(root).joints = nodes;
    return root;
}

Entity ModelScene::joint(const std::string& name) {
    const RobotModel& robot = world().get<RobotModel>(m_model);
    const int j = robot.model->skeleton.find(name);
    if (j < 0) SD_WARN("--model: there is no joint '{}'", name);
    return j < 0 ? kNullEntity : robot.joints[static_cast<size_t>(j)];
}

void ModelScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    m_art.cube = r.createMesh(primitives::cube());
    loadTuning(m_tuning);
    const auto slab = [&](const vec3& at, const vec3& size, u32 colour) {
        const Entity e = world().create(Transform{at, quat(1, 0, 0, 0), size});
        Material m;
        m.color = color::hex(colour, 1.0f);
        m.roughness = 0.9f;
        world().add<MeshRenderer>(e, m_art.cube, m);
        world().add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world().add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    };
    slab({0, -0.5f, 0}, {60, 1, 60}, 0x5a5b55);
    physics().sync();
    m_context.world = &world();
    m_context.physics = &physics();
    m_context.art = &m_art;
    m_context.tuning = &m_tuning;
    m_context.fx = &m_fx;
    m_context.rng = &m_rng;

    const std::string at = "models/" + m_options.file;
    const ModelRef model = r.loadModel(at + ".glb");
    if (!model || model->skeleton.joints.empty()) {
        SD_ERROR("--model: '{}.glb' is not there, or has no joints", at);
        return;
    }
    m_model = stand(model, {0, m_options.lift, 0});
    if (!m_options.scars.empty()) m_scars = r.loadModel("models/" + m_options.scars + ".glb");
    vec3 lo(1.0e9f), hi(-1.0e9f);
    for (const ModelPart& p : model->parts) lo = glm::min(lo, p.mesh->bounds().min), hi = glm::max(hi, p.mesh->bounds().max);
    if (!m_options.beside.empty())
        if (const ModelRef other = r.loadModel("models/" + m_options.beside + ".glb"); other && !other->skeleton.joints.empty()) stand(other, {lo.x - 1.6f, 0, 0});
    for (const std::string& name : list(m_options.hide)) world().get<RobotModel>(m_model).hide(name);
    for (const std::string& one : list(m_options.glow))
        if (const size_t is = one.find('='); is != std::string::npos) world().get<RobotModel>(m_model).glow(one.substr(0, is), vec3(1.0f, 0.23f, 0.11f), static_cast<float>(std::atof(one.c_str() + is + 1)));
    m_turns = turns(m_options.turn);
    m_spins = turns(m_options.spin);

    const Json file = Json::parse(assets::readText(at + ".json").value_or(std::string()), nullptr, false);
    const auto triple = [](const Json& j) { return vec3(j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()); };
    if (file.is_object() && file.contains("hits"))
        for (const Json& h : file["hits"])
            m_hits.push_back({h.at("part"), h.at("joint"), h.at("shape"), triple(h.at("at")), triple(h.at("size")), h.contains("turn") ? triple(h.at("turn")) : vec3(0.0f)});

    const auto place = [&](Entity e) { return vec3(world().worldMatrix(e)[3]); };
    if (!m_options.pose.empty() && file.is_object() && file.contains("poses") && file["poses"].contains(m_options.pose))
        for (const auto& [name, how] : file["poses"][m_options.pose].items()) {
            const Entity e = joint(name);
            if (e == kNullEntity) continue;
            if (how.contains("move")) world().get<Transform>(e).position += triple(how["move"]);
            if (how.contains("turn"))
                for (const Json& t : how["turn"]) m_turns.push_back({name, axisOf(t.at(0).get<std::string>()), t.at(1).get<float>()});
        }
    if (file.is_object() && file.contains("tracks"))
        for (const Json& track : file["tracks"]) {
            for (const Json& run : track["runs"]) {
                Run one{joint(run.at("joint"))};
                one.rest = world().get<Transform>(one.joint).position;
                one.pitch = track.at("pitch").get<float>();
                if (run.contains("slides")) one.slides = triple(run["slides"]);
                else one.radius = run.at("radius").get<float>();
                m_runs.push_back(one);
            }
            for (const Json& wheel : track["wheels"]) {
                Run one{joint(wheel.at("joint"))};
                one.radius = wheel.at("radius").get<float>();
                m_runs.push_back(one);
            }
        }
    if (file.is_object() && file.contains("aim"))
        for (const Json& pair : file["aim"]) {
            Ram one{joint(pair.at(0)), joint(pair.at(1))};
            one.rest = place(one.b) - place(one.a);
            m_rams.push_back(one);
        }

    const vec3 middle = 0.5f * (lo + hi) + vec3(0, m_options.lift, 0);
    const float reach = glm::length(hi - lo);
    camera.nearPlane = 0.05f;
    camera.farPlane = 300.0f;
    camera.fovY = math::radians(m_options.view.fov > 0.0f ? m_options.view.fov : 30.0f);
    camera.position = m_options.view.fov > 0.0f ? m_options.view.eye : middle + glm::normalize(vec3(0.62f, 0.34f, -1.0f)) * reach * 1.4f;
    camera.lookAt(m_options.view.fov > 0.0f ? m_options.view.look : middle);
    Environment& e = environment;
    e.sky = e.sun = true;
    e.sunShadows = m_options.view.shadows;
    e.sunDirection = glm::normalize(camera.position.z > 0.0f ? vec3(-0.5f, -0.8f, -0.5f) : vec3(-0.5f, -0.8f, 0.6f));
    e.sunIntensity = 2.6f;
    e.ambient = vec3(0.55f, 0.58f, 0.62f);
    e.shadowDistance = 25.0f;
    e.post.tonemapper = Tonemapper::AgX;
    e.post.exposure = 1.15f;
    e.post.vignette = 0.0f;
    e.post.filmGrain = 0.0f;
}

// Each piece as the game would: on the joint that moves most of it.
void ModelScene::breakOff() {
    const RobotModel& robot = world().get<RobotModel>(m_model);
    const ModelRef model = robot.model;
    const std::vector<Entity> joints = robot.joints;
    int n = 0;
    for (const std::string& together : list(m_options.breaks)) { // "a+b": as one piece, sized by the first
        TearOff off;
        for (size_t at = 0; at < together.size();) {
            const size_t end = std::min(together.find('+', at), together.size());
            off.meshes.push_back(together.substr(at, end - at));
            at = end + 1;
        }
        const auto part = std::find_if(model->parts.begin(), model->parts.end(), [&](const ModelPart& p) { return p.name == off.meshes.front(); });
        if (part == model->parts.end()) {
            SD_WARN("--break: there is no piece '{}'", off.meshes.front());
            continue;
        }
        size_t bone = 0;
        float most = 0.0f;
        const auto& boxes = part->mesh->jointBounds();
        for (size_t j = 0; j < boxes.size(); ++j) {
            const vec3 size = boxes[j].max - boxes[j].min;
            if (size.x >= 0.0f && glm::length(size) > most) most = glm::length(size), bone = j;
        }
        const std::string& name = off.meshes.front();
        off.root = m_model;
        off.node = joints[bone];
        off.how = name.starts_with("part_duct") || name.starts_with("body_duct") ? Tear::Twist : name == "part_gun" ? Tear::Droop : name.starts_with("part_wheel") ? Tear::Wheel : Tear::Plate;
        off.wait = 0.05f * static_cast<float>(n++);
        off.life = 60.0f;
        off.push = {m_context.random(-0.6f, 0.6f), 0.6f, m_context.random(-0.6f, 0.6f)};
        if (const Entity e = comeLoose(m_context, off); e != kNullEntity) m_hanging.push_back(e);
    }
}

// For a robot that has moved this far forward (-z): the belt runs backwards along the ground.
void ModelScene::runBelts(float metres) {
    for (const Run& r : m_runs) {
        const float by = r.pitch > 0.0f ? std::fmod(metres, r.pitch) : metres;
        Transform& t = world().get<Transform>(r.joint);
        if (r.radius > 0.0f) t.rotation = glm::angleAxis(std::fmod(-by / r.radius, math::kTau), vec3(1, 0, 0));
        else t.position = r.rest + r.slides * by;
    }
}

void ModelScene::aimRams() {
    for (const Ram& ram : m_rams) {
        const vec3 now = vec3(world().worldMatrix(ram.b)[3]) - vec3(world().worldMatrix(ram.a)[3]);
        if (glm::length(now) < 1.0e-4f) continue;
        for (const Entity e : {ram.a, ram.b}) {
            const mat3 parent = glm::mat3(world().worldMatrix(world().parent(e)));
            world().get<Transform>(e).rotation = glm::rotation(glm::normalize(ram.rest), glm::normalize(glm::transpose(parent) * now));
        }
    }
}

void ModelScene::fixedUpdate(float dt) {
    if (m_model == kNullEntity || (m_options.steps > 0 && m_steps >= m_options.steps)) return;
    const float time = static_cast<float>(++m_steps) * dt;
    std::vector<std::pair<Entity, quat>> now;
    const auto add = [&](const std::vector<Turn>& turns, float by) {
        for (const Turn& t : turns) {
            const Entity e = joint(t.joint);
            if (e == kNullEntity) continue;
            const quat q = glm::angleAxis(math::radians(std::fmod(t.degrees * by, 360.0f)), t.axis);
            const auto same = std::find_if(now.begin(), now.end(), [&](const auto& n) { return n.first == e; });
            if (same == now.end()) now.emplace_back(e, q);
            else same->second = same->second * q;
        }
    };
    add(m_turns, 1.0f);
    add(m_spins, time);
    for (const auto& [e, q] : now) world().get<Transform>(e).rotation = q;
    if (m_options.drive != 0.0f) runBelts(m_options.drive * time);
    aimRams();
    if (m_steps == 20) breakOff();
    stepHanging(m_context, m_hanging, dt);
    m_fx.clear();
}

void ModelScene::render(Renderer& renderer, float alpha) {
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha);
    if (m_model == kNullEntity) return;
    const RobotModel& robot = world().get<RobotModel>(m_model);
    if (m_scars && !m_scars->loading && m_scars->skeleton.joints.size() == robot.joints.size()) {
        const std::vector<mat4> skin = robot.pose(world(), m_model, alpha);
        for (const ModelPart& p : m_scars->parts) {
            // "scar_<piece>" shows once that piece is off.
            const std::vector<int> of = p.name.starts_with("scar_") ? robot.partsOf(std::string_view(p.name).substr(5)) : std::vector<int>{};
            if (!of.empty() && robot.looks[static_cast<size_t>(of.front())].hidden) renderer.drawSkinnedMesh(*p.mesh, world().interpolatedWorldMatrix(m_model, alpha), p.material, skin);
        }
    }
    if (!m_options.outlines) return;
    std::vector<DebugLine> lines;
    for (const Hit& h : m_hits) {
        const int j = robot.model->skeleton.find(h.joint);
        if (j < 0) continue;
        const quat turn = glm::angleAxis(math::radians(h.turn.y), vec3(0, 1, 0)) * glm::angleAxis(math::radians(h.turn.x), vec3(1, 0, 0)) * glm::angleAxis(math::radians(h.turn.z), vec3(0, 0, 1));
        const mat4 m = world().interpolatedWorldMatrix(robot.joints[static_cast<size_t>(j)], alpha) * glm::translate(mat4(1.0f), h.at) * glm::mat4_cast(turn) * glm::scale(mat4(1.0f), h.size);
        const vec4 colour = h.part.starts_with("weak_") ? vec4(1, 0.6f, 0, 1) : h.part.starts_with("plate_") ? vec4(0.2f, 1, 0.35f, 1) : h.part.starts_with("part_") ? vec4(1, 0.25f, 0.7f, 1) : vec4(0.25f, 0.6f, 1, 1);
        const auto at = [&](const vec3& p) { return vec3(m * vec4(p, 1.0f)); };
        if (h.shape == "box") {
            for (int i = 0; i < 8; ++i)
                for (const int axis : {1, 2, 4})
                    if (!(i & axis)) {
                        const auto corner = [](int k) { return vec3(k & 1 ? 0.5f : -0.5f, k & 2 ? 0.5f : -0.5f, k & 4 ? 0.5f : -0.5f); };
                        lines.push_back({at(corner(i)), at(corner(i | axis)), colour});
                    }
            continue;
        }
        const int kAxes = h.shape == "ball" ? 3 : 1;
        for (int axis = 0; axis < kAxes; ++axis)
            for (int i = 0; i < 24; ++i) {
                const auto rim = [&](int k, float x) {
                    const float a = math::kTau * static_cast<float>(k) / 24.0f, u = 0.5f * std::cos(a), v = 0.5f * std::sin(a);
                    if (h.shape == "ball") return axis == 0 ? vec3(0, u, v) : axis == 1 ? vec3(u, 0, v) : vec3(u, v, 0);
                    return h.shape == "wheel" ? vec3(x, u, v) : vec3(u, x, v);
                };
                for (const float x : {-0.5f, 0.5f}) lines.push_back({at(rim(i, x)), at(rim(i + 1, x)), colour});
                if (h.shape != "ball" && i % 6 == 0) lines.push_back({at(rim(i, -0.5f)), at(rim(i, 0.5f)), colour});
            }
    }
    renderer.drawLines(lines);
}

} // namespace wl
