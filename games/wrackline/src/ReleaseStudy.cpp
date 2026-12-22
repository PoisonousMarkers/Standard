#include "ReleaseStudy.h"
#include <cmath>

namespace wl {

namespace {
constexpr float kStep = 1.0f / 60.0f;
constexpr int kAfter = 75; // steps recorded from the hit on
const vec3 kMiddle{25.0f, 0.0f, -65.0f}; // of its ground, clear on all sides
} // namespace

int ReleaseStudy::matrix(const mat4& m) {
    std::fwrite(&m[0][0], sizeof(float), 16, m_matrices);
    return m_count++;
}

void ReleaseStudy::onEnter() {
    m_art.loadModels(app().renderer(), false, m_view.bulwarkV03, m_view.tileRelease == 2);
    loadTuning(m_tuning);
    m_tuning.robots.bulwarkTileRelease = m_view.tileRelease;
    m_lines = std::fopen((m_file + ".jsonl").c_str(), "w");
    m_matrices = std::fopen((m_file + ".bin").c_str(), "wb");
    if (!m_lines || !m_matrices || !m_art.bulwark) {
        SD_ERROR("release study: cannot write {} or read the model", m_file);
        return;
    }
    std::fprintf(m_lines, "{\"model\":\"%s\",\"release\":%d,\"frames\":", m_view.bulwarkV03 ? "v03" : "v02", m_view.tileRelease);
    const long framesAt = std::ftell(m_lines);
    std::fprintf(m_lines, "%8d,\"joints\":[", 0);
    const auto& joints = m_art.bulwark->skeleton.joints;
    for (size_t i = 0; i < joints.size(); ++i) std::fprintf(m_lines, "%s\"%s\"", i ? "," : "", joints[i].name.c_str());
    std::fprintf(m_lines, "]}\n");

    int number = 0;
    const auto all = [&](const char* what, std::initializer_list<const char*> tiles, unsigned times) {
        for (const char* tile : tiles)
            for (unsigned k = 0; k < times; ++k) run(number, {what, tile, static_cast<unsigned>(1000 + number)}), ++number;
    };
    const auto side = {"plate_side_L_1", "plate_side_L_2", "plate_side_L_3", "plate_side_R_1", "plate_side_R_2", "plate_side_R_3"};
    all("still", side, 8);
    all("bump", side, 8);
    all("drives", side, 8);
    all("wheel gone", side, 4);
    all("drives", {"plate_turret_L_1", "plate_turret_R_1", "plate_turret_L_2", "plate_turret_R_2", "plate_front_1", "plate_front_2"}, 4);
    all("dying", {"body"}, 16);
    std::fseek(m_lines, framesAt, SEEK_SET);
    std::fprintf(m_lines, "%8d", m_frames);
    std::fclose(m_lines);
    std::fclose(m_matrices);
    SD_INFO("release study: {} trials, {} steps in {}", number, m_frames, m_file);
}

void ReleaseStudy::run(int number, const Trial& trial) {
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics), wide(world, physics);
    Art none; // the yard is not drawn, the robot needs its model
    Yard yard;
    yard.build(world, none);
    physics.sync();
    const std::string what = trial.what;
    std::mt19937 rng(trial.seed);
    std::vector<FxEvent> fx;
    RobotContext c;
    c.world = &world;
    c.physics = &physics;
    c.nav = &nav;
    c.wideNav = &wide;
    c.art = &m_art;
    c.tuning = &m_tuning;
    c.fx = &fx;
    c.rng = &rng;
    c.shoot = [](const vec3&, const vec3&, float) {};
    c.pulse = [](const vec3&, const vec3&, float, float) {};
    c.rail = [](const vec3&, const vec3&, float, float) {};
    c.lob = [](const vec3&, const vec3&, float, float, float) {};
    c.hurtPlayer = [](float, const vec3&) {};
    c.player.feet = {0, 0, 38}; // far away, behind walls
    const bool moves = what == "drives" || what == "wheel gone";
    if (moves) {
        nav.build(Yard::navigation());
        wide.build(yard.wideNavigation());
    }
    const float yaw = c.random(-math::kPi, math::kPi);
    if (what == "bump") // something else under every wheel, as far as its springs reach
        for (const float x : {-1.1f, 1.1f})
            for (const float z : {-1.32f, 0.16f, 1.36f}) {
                const float high = c.random(0.02f, 0.18f);
                const quat turn = glm::angleAxis(yaw, math::kUp);
                const Entity e = world.create(Transform{kMiddle + turn * vec3(x, 0.5f * high, z), turn, vec3(0.6f, high, 0.7f)});
                world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
                world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
            }
    physics.sync();
    const vec3 start = moves ? yard.heavyRoute[0] : kMiddle;
    Robot robot(c, 1, RobotKind::Bulwark, start, yaw, yard.heavy, moves ? yard.heavyRoute : std::vector<vec3>{});
    if (what == "still" || what == "bump") robot.hold(c.random(-1.0f, 1.0f), 0.0f, false);

    float time = 0.0f;
    const auto step = [&] {
        c.playerThen = c.player;
        c.time = time;
        robot.step(c, kStep);
        fx.clear();
        nav.step(kStep);
        physics.step(kStep);
        time += kStep;
    };
    const auto part = [&](const std::string& name) {
        const auto& parts = robot.body().parts;
        for (size_t i = 0; i < parts.size(); ++i)
            if (parts[i].name == name) return static_cast<int>(i);
        return 0;
    };
    // On the move it fights a player who circles it at 20 m.
    const float before = moves ? c.random(4.0f, 14.0f) : 1.0f;
    const float around = c.random(0.0f, math::kTau);
    bool wheel = what != "wheel gone";
    while (time < before) {
        if (moves) {
            const float a = around + 0.15f * time;
            c.player.feet = yard.heavy.clamp(robot.position() + 20.0f * vec3(std::cos(a), 0, std::sin(a)), 1.0f);
        }
        if (!wheel && time > before - 2.0f) {
            wheel = true;
            static const char* wheels[] = {"part_wheel_FL", "part_wheel_FR", "part_wheel_ML", "part_wheel_MR", "part_wheel_RL", "part_wheel_RR"};
            robot.hit(c, kNullEntity, part(wheels[trial.seed % 6]), 500.0f, 1.0f, robot.position() + vec3(0, 0.5f, 0), {1, 0, 0});
        }
        step();
    }

    // One shot from 20 m off that side, as a Halyard's would come in, enough for one tile.
    const Entity root = [&] {
        for (auto [e, model] : world.registry().view<RobotModel>().each()) return e;
        return kNullEntity;
    }();
    const std::string tile = trial.tile;
    if (what == "dying") {
        robot.hit(c, kNullEntity, 0, 5000.0f, 1.0f, robot.position() + vec3(c.random(-1, 1), 1.2f, c.random(-1, 1)), glm::normalize(vec3(c.random(-1, 1), 0, c.random(-1, 1)) + vec3(0, 0, 0.01f)));
    } else {
        const std::string group = tile.substr(0, tile.rfind('_'));
        const RobotModel& model = world.get<RobotModel>(root);
        AABB box;
        for (const int i : model.partsOf(tile)) box = model.model->parts[static_cast<size_t>(i)].mesh->bounds();
        const std::vector<mat4> skin = model.pose(world, root, -1.0f);
        const int bone = model.model->skeleton.find(tile.starts_with("plate_turret") ? "turret" : "hull");
        const mat4 at = world.worldMatrix(root) * skin[static_cast<size_t>(bone)];
        const vec3 point = vec3(at * vec4(0.5f * (box.min + box.max), 1.0f));
        const vec3 out = tile.starts_with("plate_front") || (tile.ends_with("_2") && tile.starts_with("plate_turret")) ? vec3(0, 0, -1) : vec3(box.min.x < 0.0f ? -1.0f : 1.0f, 0, 0);
        const vec3 from = point + 20.0f * (glm::angleAxis(c.random(-0.8f, 0.8f), math::kUp) * glm::normalize(mat3(at) * out)) + vec3(0, 0.4f, 0);
        const float whole = robot.body().parts[static_cast<size_t>(part(group))].maxHealth;
        const float share = tile.starts_with("plate_side") ? 0.34f : 0.51f;
        robot.hit(c, kNullEntity, part(group), whole * share, 1.0f, point, glm::normalize(point - from));
    }
    const int steps = what == "dying" ? 3 * kAfter : kAfter;
    record(world, number, trial, 0, root);
    for (int i = 1; i <= steps; ++i) {
        step();
        record(world, number, trial, i, root);
    }
}

void ReleaseStudy::record(World& world, int number, const Trial& trial, int step, Entity root) {
    const RobotModel& robot = world.get<RobotModel>(root);
    const mat4 at = world.worldMatrix(root);
    const int first = m_count;
    for (const mat4& bone : robot.pose(world, root, -1.0f)) matrix(at * bone);
    std::string hidden, loose;
    const auto quoted = [](std::string& list, const std::string& name) { list += (list.empty() ? "\"" : ",\"") + name + "\""; };
    for (size_t i = 0; i < robot.looks.size(); ++i)
        if (robot.looks[i].hidden) quoted(hidden, robot.model->parts[i].name);
    for (auto [e, piece] : world.registry().view<ModelPiece>().each()) {
        if (world.pendingDestroy(e)) continue;
        std::string meshes;
        for (const int i : piece.parts) quoted(meshes, robot.model->parts[static_cast<size_t>(i)].name);
        // All of a tile hangs on one bone.
        const std::string& name = robot.model->parts[static_cast<size_t>(piece.parts.front())].name;
        if (!name.starts_with("plate_")) continue;
        const int bone = robot.model->skeleton.find(name.starts_with("plate_turret") ? "turret" : "hull");
        const int k = matrix(withoutScale(world.worldMatrix(e)) * piece.fit * piece.skin[static_cast<size_t>(bone)]);
        loose += (loose.empty() ? "" : ",") + ("{\"mesh\":[" + meshes + "],\"hanging\":" + (world.has<Hanging>(e) ? "true" : "false") + ",\"at\":" + std::to_string(k) + "}");
    }
    std::fprintf(m_lines, "{\"trial\":%d,\"case\":\"%s\",\"tile\":\"%s\",\"seed\":%u,\"step\":%d,\"since\":%.4f,\"hidden\":[%s],\"loose\":[%s],\"robot\":%d,\"root\":%d}\n",
                 number, trial.what, trial.tile, trial.seed, step, static_cast<double>(step) * kStep, hidden.c_str(), loose.c_str(), first, matrix(at));
    ++m_frames;
}

} // namespace wl
