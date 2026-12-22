#pragma once
// How the player moves on the screen, measured: the real simulation and the real posing code run at a
// chosen frame rate without a window, and every drawn frame is kept. For tests, and for comparing the
// two ways to move (MotionTuning in Tuning.h).
#include "PlayerModel.h"
#include "render/Model.h"
#include <doctest/doctest.h>
#include <functional>
#include <map>

namespace wl {

struct FeelFrame {
    float time = 0.0f;
    vec3 feet{0.0f}, eye{0.0f};              // of the body, and the camera
    float yaw = 0.0f, fov = 0.0f, side = 0.0f;
    MoveState state = MoveState::Ground;
    float speed = 0.0f;
    std::array<vec3, 2> ball{}, ankle{};     // under the front of each foot; its ankle
    std::array<float, 2> ground{}, sole{};   // height of the floor there; of the lowest point of the boot over it
    std::array<float, 2> heading{};          // which way each foot points, radians
    std::map<std::string, vec3> joints;      // seen from the feet and the look
    vec3 lean{0.0f};                         // the chest's up, seen the same way
};

class Feel {
public:
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    std::unique_ptr<Sim> sim;
    PlayerModel figure;
    PlayerInput in;
    float turnRate = 0.0f; // degrees a second, clockwise
    std::vector<FeelFrame> frames;

    Feel() {
        art.player = load("wracker");
        art.guns = {load("halyard"), load("scupper"), load("bodkin")};
        sim = std::make_unique<Sim>(world, physics, nav, tuning, art, 7);
        for (auto [e, m] : world.registry().view<RobotModel>().each()) m_others.push_back(e);
    }

    // From standing still, somewhere: runs a script at a frame rate. `each` is called before every frame.
    std::vector<FeelFrame>& run(const vec3& at, float yaw, float hz, float seconds, const std::function<void(float)>& each) {
        figure = PlayerModel{};
        figure.build(world, art);
        m_body = kNullEntity;
        for (auto [e, m] : world.registry().view<RobotModel>().each())
            if (m.model == art.player && std::find(m_others.begin(), m_others.end(), e) == m_others.end()) m_body = e;
        REQUIRE(m_body != kNullEntity);
        m_others.push_back(m_body);
        sim->start(Area::Course);
        sim->motor().teleport(at);
        sim->setLook(yaw, 0.0f);
        in = {};
        turnRate = 0.0f;
        m_left = 0.0f;
        frames.clear();
        for (int i = 0; i < static_cast<int>(1.5f * hz); ++i) frame(1.0f / hz, false); // settle
        const int count = static_cast<int>(std::lround(seconds * hz));
        for (int i = 0; i < count; ++i) {
            each(static_cast<float>(i) / hz);
            frame(1.0f / hz, true);
            frames.back().time = static_cast<float>(i) / hz;
        }
        return frames;
    }

private:
    static ModelRef load(const std::string& name) {
        auto data = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/stage-03/" + name + ".glb");
        REQUIRE(data);
        auto model = std::make_shared<Model>(); // bones and names; nothing on a GPU
        model->name = name;
        model->skeleton = data->skeleton;
        for (const ModelData::Part& p : data->parts) model->parts.push_back({p.name, nullptr, p.material, p.transform});
        for (const Joint& j : model->skeleton.joints)
            model->restJointMatrices.push_back((j.parent < 0 ? mat4(1.0f) : model->restJointMatrices[static_cast<size_t>(j.parent)]) * j.preTransform * j.rest.matrix());
        return model;
    }

    void frame(float dt, bool keep) {
        constexpr float kStep = 1.0f / 60.0f;
        sim->look({turnRate * dt, 0.0f}, in.fireHeld, dt);
        m_left += dt;
        while (m_left >= kStep - 1.0e-6f) {
            sim->step(in, kStep);
            nav.step(kStep);
            physics.step(kStep);
            world.flushDestroyed();
            sim->fx.clear();
            sim->marks.clear();
            in.jumpPressed = in.crouchPressed = in.rollPressed = in.firePressed = in.reloadPressed = in.healPressed = false;
            in.selectWeapon = -1;
            m_left = std::max(m_left - kStep, 0.0f);
        }
        const float alpha = math::saturate(m_left / kStep);
        const CameraPose c = sim->camera(alpha);
        PlayerPose p = playerPose(*sim, alpha);
        p.cameraDistance = glm::length(c.eye - c.pivot);
        figure.pose(p, dt);
        if (!keep) return;
        FeelFrame f;
        f.feet = p.feet, f.eye = c.eye, f.yaw = p.yaw, f.fov = c.fov, f.side = p.side, f.state = p.state;
        f.speed = sim->motor().horizontalSpeed();
        const RobotModel& drawn = world.get<RobotModel>(m_body);
        const quat back = glm::inverse(glm::angleAxis(p.yaw, math::kUp));
        for (const char* name : {"pelvis", "chest", "head", "thigh_L", "thigh_R", "shin_L", "shin_R", "foot_L", "foot_R", "fore_L", "fore_R", "hand_L", "hand_R"}) {
            const Transform& t = world.get<Transform>(drawn.joints[static_cast<size_t>(drawn.model->skeleton.find(name))]);
            f.joints[name] = back * (t.position - p.feet);
            if (std::string_view(name) == "chest") f.lean = back * (t.rotation * math::kUp);
        }
        for (const int s : {0, 1}) {
            const Transform& t = world.get<Transform>(drawn.joints[static_cast<size_t>(drawn.model->skeleton.find(s ? "foot_R" : "foot_L"))]);
            const auto on = [&](const vec3& local) { return t.position + t.rotation * local; };
            const vec3 ball = on({0, -0.09f, -0.12f}), heel = on({0, -0.09f, 0.06f});
            const auto floor = [&](const vec3& q) {
                const RayHit hit = physics.raycast(Ray{vec3(q.x, p.feet.y + 0.6f, q.z), vec3(0, -1, 0)}, 3.0f, kLayerWorld);
                return hit ? hit.point.y : -1.0e3f;
            };
            const size_t i = static_cast<size_t>(s);
            f.ball[i] = ball, f.ankle[i] = t.position, f.ground[i] = floor(ball);
            f.sole[i] = std::min(ball.y - f.ground[i], heel.y - floor(heel));
            const vec3 way = t.rotation * vec3(0, 0, -1);
            f.heading[i] = std::atan2(-way.x, -way.z);
        }
        frames.push_back(std::move(f));
    }

    Entity m_body = kNullEntity;
    std::vector<Entity> m_others;
    float m_left = 0.0f;
};

// --- What to read off the frames -------------------------------------------------------------

inline bool between(const FeelFrame& f, float from, float to) { return f.time >= from && f.time < to; }

// How far feet that bear weight glide over the floor: metres a second, over the frames in a stretch of time.
struct Slip {
    float mean = 0.0f, worst = 0.0f; // m/s; worst: 95 of 100 frames are under it
    float distance = 0.0f;           // metres, both feet together
};
inline Slip slip(const std::vector<FeelFrame>& frames, float from, float to) {
    std::vector<float> v;
    Slip s;
    for (size_t i = 1; i < frames.size(); ++i) {
        const FeelFrame &a = frames[i - 1], &b = frames[i];
        if (!between(b, from, to)) continue;
        for (size_t k = 0; k < 2; ++k) {
            if (a.ball[k].y - a.ground[k] > 0.03f || b.ball[k].y - b.ground[k] > 0.03f) continue;
            const vec3 d = b.ball[k] - a.ball[k];
            const float moved = glm::length(vec2(d.x, d.z));
            s.distance += moved;
            v.push_back(moved / (b.time - a.time));
        }
    }
    if (v.empty()) return s;
    for (const float x : v) s.mean += x / static_cast<float>(v.size());
    std::sort(v.begin(), v.end());
    s.worst = v[static_cast<size_t>(0.95f * static_cast<float>(v.size() - 1))];
    return s;
}

// Share of the time neither foot touches the floor.
inline float flight(const std::vector<FeelFrame>& frames, float from, float to) {
    int off = 0, all = 0;
    for (const FeelFrame& f : frames)
        if (between(f, from, to)) ++all, off += f.sole[0] > 0.02f && f.sole[1] > 0.02f;
    return all ? static_cast<float>(off) / static_cast<float>(all) : 0.0f;
}

// The hardest a joint is thrown about, seen from the body: m/s^2, and which one. An edge in the motion shows here.
inline std::pair<float, std::string> jolt(const std::vector<FeelFrame>& frames, float from, float to) {
    std::pair<float, std::string> most{0.0f, ""};
    for (size_t i = 2; i < frames.size(); ++i) {
        if (!between(frames[i], from, to)) continue;
        const float h = frames[i].time - frames[i - 1].time;
        for (const auto& [name, at] : frames[i].joints) {
            const float a = glm::length(at - 2.0f * frames[i - 1].joints.at(name) + frames[i - 2].joints.at(name)) / (h * h);
            if (a > most.first) most = {a, name};
        }
    }
    return most;
}

// The lowest and the highest a sole gets against the floor while the body stands on it: metres.
inline vec2 footing(const std::vector<FeelFrame>& frames, float from, float to) {
    vec2 r(0.0f);
    for (const FeelFrame& f : frames) {
        if (!between(f, from, to) || f.state != MoveState::Ground) continue;
        for (const float s : f.sole) r.x = std::min(r.x, s);
        r.y = std::max(r.y, std::min(f.sole[0], f.sole[1])); // of the foot that is lower
    }
    return r;
}

} // namespace wl
