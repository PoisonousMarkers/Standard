#include "Breakup.h"
#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
CollisionShape rim(bool standing) {
    std::vector<vec3> points;
    for (int i = 0; i < 16; ++i) {
        const float a = math::kTau * static_cast<float>(i) / 16.0f, u = 0.5f * std::cos(a), v = 0.5f * std::sin(a);
        for (const float x : {-0.5f, 0.5f}) points.push_back(standing ? vec3(u, x, v) : vec3(x, u, v));
    }
    return CollisionShape::convexHull(points);
}
} // namespace

CollisionShape wheelShape() { return rim(false); }
CollisionShape discShape() { return rim(true); }

void dropIt(RobotContext& c, Entity e, const CollisionShape& shape, const vec3& velocity, const vec3& spin, float life) {
    World& w = *c.world;
    const vec3 size = w.get<Transform>(e).scale;
    RigidBody rb = RigidBody::dynamic(math::clamp(std::abs(size.x * size.y * size.z) * 600.0f, 1.5f, 60.0f));
    rb.layer = kLayerDebris;
    rb.collidesWith = kLayerWorld | kLayerDebris | kLayerRobotPart; // of robots, only wrecks answer
    rb.friction = 0.6f;
    rb.restitution = 0.25f;
    rb.allowSleep = false; // asleep, it would hang in the air once the wreck under it is taken away
    w.add<RigidBody>(e, rb);
    w.add<CollisionShape>(e, shape);
    w.add<Debris>(e, Debris{life});
    c.physics->sync();
    c.physics->setLinearVelocity(e, velocity);
    c.physics->setAngularVelocity(e, spin);
}

Entity comeLoose(RobotContext& c, const TearOff& what) {
    World& w = *c.world;
    vec3 at = what.at, size = what.size;
    ModelPiece piece;
    if (auto* model = w.tryGet<RobotModel>(what.root)) {
        piece.model = model->model;
        piece.from = what.root;
        for (const std::string& name : what.meshes)
            for (const int i : model->partsOf(name))
                if (!model->looks[static_cast<size_t>(i)].hidden) piece.parts.push_back(i);
        if (piece.parts.empty()) return kNullEntity;
        if (std::find(what.meshes.begin(), what.meshes.end(), "body_turret") != what.meshes.end()) {
            piece.ruins = model->ruined(true);
            if (!piece.ruins.empty()) piece.damage = model->damage;
            // What the wreck of the turret stands in for: its body, and the mast and lamp that are part of it.
            for (const int i : piece.ruins) {
                if (model->ruins[static_cast<size_t>(i)].is != RobotModel::Ruin::Is::Turret) continue;
                const MeshRef& wreck = model->damage->parts[static_cast<size_t>(i)].mesh;
                std::erase_if(piece.parts, [&](int k) {
                    const ModelPart& p = model->model->parts[static_cast<size_t>(k)];
                    if (p.name == "body_turret") return true;
                    if (p.name != "part_mast" && p.name != "eye_lamp") return false;
                    return !wreck || !p.mesh || wreck->bounds().max.y > 0.5f * (p.mesh->bounds().min.y + p.mesh->bounds().max.y); // a Bulwark's has none
                });
            }
        }
        piece.skin = model->pose(w, what.root, -1.0f);
        // The mesh's own box, on the bone it hangs on.
        vec3 lo(1.0e9f), hi(-1.0e9f);
        for (size_t k = 0; k < std::min(what.sizedBy, what.meshes.size()); ++k)
            for (const int i : model->partsOf(what.meshes[k])) {
                const MeshRef& mesh = model->model->parts[static_cast<size_t>(i)].mesh;
                if (!mesh) continue; // a test, with nothing on a GPU
                const AABB& box = mesh->bounds();
                lo = glm::min(lo, box.min);
                hi = glm::max(hi, box.max);
            }
        const auto bone = std::find(model->joints.begin(), model->joints.end(), what.node);
        const vec3 pivot = bone == model->joints.end() ? vec3(0.0f) : vec3(model->model->restJointMatrices[static_cast<size_t>(bone - model->joints.begin())][3]);
        if (std::abs(what.turn.w) > 0.9999f) { // else that box would be too big, and askew to what you see
            at = 0.5f * (lo + hi) - pivot;
            size = glm::max(hi - lo, vec3(0.02f));
        }
        for (const std::string& name : what.meshes) model->hide(name);
    }
    const Entity e = w.create(Transform{at, what.turn, size}, "Loose");
    w.setParent(e, what.node, false);
    if (piece.model) {
        piece.fit = glm::inverse(withoutScale(w.worldMatrix(e))) * w.worldMatrix(what.root);
        w.add<ModelPiece>(e, std::move(piece));
    } else if (what.look) {
        w.add<MeshRenderer>(e, *what.look);
    }

    Hanging h;
    h.at = at;
    h.stood = what.turn;
    for (const vec3& p : what.ends) h.ends.push_back(vec3(glm::inverse(w.worldMatrix(e)) * vec4(p, 1.0f)));
    h.push = what.push;
    h.spin = what.spin;
    h.life = what.life;
    h.time = -what.wait;
    h.before = vec3(w.worldMatrix(e)[3]);
    const float some = c.random(0.85f, 1.2f), side = c.random(0, 1) < 0.5f ? -1.0f : 1.0f;
    const auto swing = [&](const vec3& hinge, const vec3& out) { // about an edge, so that its middle goes `out`
        h.hinge = what.turn * hinge;
        h.axis = glm::normalize(glm::cross(-h.hinge, out));
    };
    switch (what.how) {
    case Tear::Plate: {
        const int thin = size.x < size.y && size.x < size.z ? 0 : size.y < size.z ? 1 : 2;
        const vec3 onRobot = vec3(glm::inverse(w.worldMatrix(what.root)) * w.worldMatrix(e)[3]) - vec3(0.0f, 0.9f, 0.0f);
        vec3 out(0.0f), edge(0.0f);
        out[thin] = onRobot[thin] < 0.0f ? -1.0f : 1.0f;
        const int along = thin == 1 || c.random(0, 1) < 0.45f ? (thin == 0 ? 2 : 0) : 1; // hangs by a side or by its foot
        edge[along] = along == 1 ? -0.5f * size.y : 0.5f * side * size[along];
        swing(edge, out);
        h.angle = 0.75f * some;
        h.end = 0.24f * some;
        break;
    }
    case Tear::Droop:
        swing({0, 0, 0.5f * size.z}, {0, -1, 0});
        h.angle = 0.55f * some;
        h.end = 0.45f * some;
        break;
    case Tear::Tip: {
        const float a = c.random(0.0f, math::kTau);
        swing({0, -0.5f * size.y, 0}, {std::cos(a), 0, std::sin(a)});
        h.angle = 1.1f * some;
        h.end = 0.28f * some;
        break;
    }
    case Tear::Wheel:
        h.axis = {0, 0, at.x + vec3(glm::inverse(w.worldMatrix(what.root)) * w.worldMatrix(what.node)[3]).x < 0.0f ? 1.0f : -1.0f};
        h.angle = 0.3f * some;
        h.shake = 0.12f;
        h.end = 0.2f * some;
        h.round = true;
        break;
    case Tear::Lift:
        h.axis = glm::normalize(vec3(c.random(-1, 1), 0.0f, c.random(-1, 1)) + vec3(0, 0, 1.0e-3f));
        h.angle = 0.10f;
        h.shake = 0.03f;
        h.end = 0.14f;
        break;
    case Tear::Twist: {
        const float out = at.x < 0.0f ? -1.0f : 1.0f;
        swing({-0.5f * out * size.x, 0, 0}, {0, -1, 0});
        h.angle = 0.9f * some;
        h.end = 0.4f * some;
        break;
    }
    }
    w.add<Hanging>(e, h);
    return e;
}

Entity dropNow(RobotContext& c, const TearOff& what) {
    const Entity e = comeLoose(c, what);
    if (e == kNullEntity) return e;
    Hanging& h = c.world->get<Hanging>(e);
    h.angle = h.shake = h.time = 0.0f;
    h.end = 1.0e-3f;
    h.quiet = true;
    std::vector<Entity> one{e};
    stepHanging(c, one, 1.0f / 60.0f);
    return e;
}

void stepHanging(RobotContext& c, std::vector<Entity>& hanging, float dt) {
    World& w = *c.world;
    std::erase_if(hanging, [&](Entity e) {
        if (!w.valid(e) || w.pendingDestroy(e) || !w.has<Hanging>(e)) return true;
        Hanging& h = w.get<Hanging>(e);
        h.time += dt;
        const float u = math::saturate(h.time / h.end);
        const float angle = h.time <= 0.0f ? 0.0f : h.angle * u * u + h.shake * std::sin(h.time * 55.0f) * (1.0f - u);
        const quat turn = glm::angleAxis(angle, h.axis);
        Transform& t = w.get<Transform>(e);
        t.rotation = turn * h.stood;
        t.position = h.at + h.hinge - turn * h.hinge;
        const mat4 now = w.worldMatrix(e);
        const vec3 at = vec3(now[3]);
        if (h.time < h.end) {
            h.before = at;
            return false;
        }
        vec3 velocity = (at - h.before) / dt;
        velocity *= std::min(1.0f, 6.0f / std::max(glm::length(velocity), 0.01f));
        const quat turned = glm::quat_cast(mat3(withoutScale(now)));
        const Hanging done = h;
        const Transform free{at, turned, t.scale};
        w.setParent(e, kNullEntity, false);
        w.setTransformImmediate(e, free);
        w.remove<Hanging>(e);
        const float rate = std::min(2.0f * done.angle / done.end, 7.0f);
        CollisionShape shape = done.round ? wheelShape() : CollisionShape::box(vec3(0.5f));
        if (!done.ends.empty()) {
            std::vector<vec3> points = done.ends;
            for (int i = 0; i < 8; ++i) points.push_back({i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f});
            shape = CollisionShape::convexHull(points);
        }
        dropIt(c, e, shape, velocity + done.push,
               turned * glm::inverse(done.stood) * done.axis * rate + done.spin + vec3(c.random(-1, 1), c.random(-1, 1), c.random(-1, 1)), done.life);
        if (c.fx && !done.quiet) c.fx->push_back({Fx::Tear, at, math::kUp, 0, math::saturate(4.0f * free.scale.x * free.scale.y + free.scale.z * free.scale.y)});
        return true;
    });
}

} // namespace wl
