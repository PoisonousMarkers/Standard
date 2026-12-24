#include "FitScene.h"
#include "Looks.h"
#include <algorithm>
#include <cmath>

namespace wl {

void FitScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    m_art.cube = r.createMesh(primitives::cube());
    m_art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
    m_art.cylinder = r.createMesh(Art::tube(0.5f, 20));
    m_art.wheel = r.createMesh(Art::tyre(20));
    m_art.dress = dressFrom(m_view.looks);
    m_art.loadModels(r, m_pass02);
    m_signs.build(r);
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
    slab({0, -0.5f, 0}, {40, 1, 40}, 0x8f8f88);
    for (int i = 0; i < 3; ++i) slab({-2.6f - 0.02f * static_cast<float>(i), 0.5f + static_cast<float>(i), 1.4f}, {0.05f, 0.98f, 0.05f}, i % 2 ? 0x30343a : 0xe0b43a); // a metre each
    if (m_pose == 5) {
        slab({-0.6f, 0.045f, -0.67f}, {0.5f, 0.09f, 0.6f}, 0x6d7a86);
        slab({0.6f, 0.025f, 0.67f}, {0.5f, 0.05f, 0.6f}, 0x6d7a86);
    }
    physics().sync();

    m_context.world = &world();
    m_context.physics = &physics();
    m_context.nav = &navigation();
    m_context.art = &m_art;
    m_context.tuning = &m_tuning;
    m_context.fx = &m_fx;
    m_context.rng = &m_rng;
    m_context.player.feet = {0, 0, 200};
    if (awake()) {
        m_context.shoot = [](const vec3&, const vec3&, float) {};
        m_context.pulse = [](const vec3&, const vec3&, float, float) {};
        m_context.hurtPlayer = [](float, const vec3&) {};
        m_context.rail = [](const vec3&, const vec3&, float, float) {};
        m_context.lob = [](const vec3&, const vec3&, float, float, float) {};
        m_robot = std::make_unique<Robot>(m_context, 1, m_pose == 61 ? RobotKind::Drover : m_pose == 62 ? RobotKind::Picker : m_pose == 63 ? RobotKind::Lark : RobotKind::Bulwark, vec3(0, m_pose == 63 ? 3.0f : 0.0f, 0), 0.0f, Zone{{-20, -20}, {20, 20}}, std::vector<vec3>{});
    } else if (locker()) {
        m_robot = std::make_unique<Robot>(m_context, 1, RobotKind::Locker, vec3(0.0f), 0.0f, Zone{{-20, -20}, {20, 20}}, std::vector<vec3>{});
    } else if (m_pose >= 26) {
        GunModCatalog catalog;
        std::string error;
        if (!parseGunMods(catalog, assets::readText("data/gun_mods.json").value_or(std::string()), &error)) SD_WARN("{}", error);
        m_loadout.setCatalog(std::move(catalog));
        for (size_t at = 0; at < m_mods.size();) {
            const size_t end = std::min(m_mods.find(',', at), m_mods.size());
            const std::string id = m_mods.substr(at, end - at);
            const GunMod* mod = m_loadout.catalog().find(id);
            if (mod)
                for (const int gun : mod->guns) m_loadout.fit(gun, mod->slot, mod->id);
            else if (weaponOf(id) >= 0) m_gun = weaponOf(id); // this gun in the hands, whatever the pose has
            else SD_WARN("--mods: there is no gun mod '{}'", id);
            at = end + 1;
        }
        m_player.build(world(), m_art);
        m_parts.build(world(), m_art, m_player);
    }
    else if (m_pose >= 9 && m_pose <= 12) standIn(m_pose < 11 ? m_art.lark : m_art.bulwark);
    else if (m_pose >= 14 && m_pose <= 16) m_robot = std::make_unique<Robot>(m_context, 1, RobotKind::Lark, vec3(0.0f, m_pose == 14 ? 0.9f : 2.6f, 0.0f), 0.0f, Zone{{-20, -20}, {20, 20}}, std::vector<vec3>{});
    else if (m_pose >= 17 && m_pose <= 20) m_robot = std::make_unique<Robot>(m_context, 1, RobotKind::Picker, vec3(0.0f), 0.0f, Zone{{-20, -20}, {20, 20}}, std::vector<vec3>{});
    else if (m_pose >= 21) m_robot = std::make_unique<Robot>(m_context, 1, RobotKind::Bulwark, vec3(0.0f), 0.0f, Zone{{-20, -20}, {20, 20}}, m_pose == 22 ? std::vector<vec3>{vec3(0.0f)} : std::vector<vec3>{});
    else m_robot = std::make_unique<Robot>(m_context, 1, RobotKind::Dummy, vec3(0.0f), 0.0f, Zone{{-20, -20}, {20, 20}}, std::vector<vec3>{});
    if (m_robot && !awake()) m_robot->hold(m_pose == 4 ? math::radians(-60.0f) : 0.0f, math::radians(m_pose == 4 ? 25.0f : 0.0f), m_pose == 3);

    camera.nearPlane = 0.1f;
    camera.farPlane = 200.0f;
    camera.fovY = math::radians(30.0f);
    vec3 from(2.7f, 1.9f, -3.9f);
    if (m_pose == 2 || m_pose == 3) from = {1.7f, 1.7f, 4.0f};
    if (m_pose == 13) from = {3.6f, 1.9f, 3.9f};
    if (m_pose == 5) from = {-3.2f, 1.2f, -3.9f};
    if (m_pose == 8) from = {5.4f, 0.9f, -0.1f};
    if (m_pose == 9 || m_pose == 10) from = {2.1f, m_pose == 9 ? 0.7f : 2.4f, -3.0f};
    if (m_pose == 11 || m_pose == 12) from = {5.0f, 3.4f, -6.4f};
    if (m_pose == 14) from = {2.1f, 0.5f, -3.0f};
    if (m_pose == 15 || m_pose == 16) from = {4.6f, 2.0f, -6.0f}, m_look.y = 1.3f;
    if (m_pose >= 17 && m_pose <= 20) from = m_pose == 20 ? vec3(1.8f, 1.1f, 2.4f) : vec3(1.6f, 0.9f, -2.2f), m_look.y = 0.25f;
    if (m_pose >= 21) from = m_pose == 22 || m_pose == 25 ? vec3(5.0f, 3.9f, 6.4f) : vec3(5.4f, 3.0f, -7.4f), m_look.y = 1.0f;
    if (awake()) from = m_pose == 61 ? vec3(-2.6f, 1.5f, -3.4f) : m_pose == 62 ? vec3(1.6f, 1.1f, -2.0f) : m_pose == 63 ? vec3(2.2f, 1.2f, -3.0f) : vec3(4.6f, 4.2f, 6.6f), m_look.y = m_pose == 61 ? 0.9f : m_pose == 62 ? 0.3f : m_pose == 63 ? 3.0f : 1.2f;
    else if (m_pose >= 26) from = m_pose >= 35 ? vec3(-2.4f, 1.5f, -2.4f) : m_pose >= 32 ? vec3(2.4f, 1.7f, 2.6f) : vec3(3.4f, 1.6f, -1.6f), m_look.y = 1.15f;
    if (m_pose >= 41 && !awake()) from = locker() ? vec3(m_pose == 66 ? -1.9f : 1.9f, 1.4f, m_pose == 66 ? 2.7f : -2.7f) : vec3(3.6f, 1.5f, -2.6f), m_look.y = locker() ? 0.4f : 0.85f;
    camera.position = from;
    camera.lookAt({0, m_pose == 6 ? 0.6f : m_pose == 10 ? 0.35f : m_look.y, m_pose == 8 ? -0.1f : 0.0f});
    if (m_view.fov > 0.0f) {
        camera.fovY = math::radians(m_view.fov);
        camera.position = m_view.eye;
        camera.lookAt(m_view.look);
    }
    Environment& e = environment;
    e.sky = e.sun = true;
    e.sunShadows = m_view.shadows;
    e.sunDirection = glm::normalize(from.z > 0.0f ? vec3(-0.5f, -0.8f, -0.5f) : vec3(-0.5f, -0.8f, 0.6f));
    e.sunIntensity = 2.6f;
    e.ambient = vec3(0.55f, 0.58f, 0.62f);
    e.shadowDistance = 20.0f;
    e.post.tonemapper = Tonemapper::AgX;
    e.post.exposure = 1.15f;
    e.post.vignette = 0.0f;
    e.post.filmGrain = 0.0f;
}

// Every bone a node of its own, where the file has it.
void FitScene::standIn(const ModelRef& model) {
    if (!model) return;
    m_model = world().create(Transform{{0, m_pose < 11 ? 0.9f : 0.0f, 0}}, "Model");
    RobotModel& robot = world().add<RobotModel>(m_model);
    robot.set(model);
    std::vector<Entity> nodes;
    for (const Joint& j : model->skeleton.joints) {
        const Entity e = world().create(Transform::fromMatrix(j.preTransform * j.rest.matrix()), j.name);
        world().setParent(e, j.parent < 0 ? m_model : nodes[static_cast<size_t>(j.parent)], false);
        nodes.push_back(e);
    }
    world().get<RobotModel>(m_model).joints = nodes;
}

// Moves what the game will move, as far as it goes.
void FitScene::pose() {
    const RobotModel& robot = world().get<RobotModel>(m_model);
    const auto turn = [&](const char* bone, float degrees, const vec3& axis) {
        const int j = robot.model->skeleton.find(bone);
        if (j >= 0) world().get<Transform>(robot.joints[static_cast<size_t>(j)]).rotation = glm::angleAxis(math::radians(degrees), axis);
        else SD_WARN("no bone '{}'", bone);
    };
    if (m_pose == 9) {
        turn("body", 25, {0, 0, 1});
        turn("fan_L", 40, math::kUp);
        turn("fan_R", -40, math::kUp);
        turn("camera", 35, math::kRight);
    } else {
        turn("turret", 35, math::kUp);
        turn("gun", 20, math::kRight);
        turn("sight", 40, math::kUp);
        turn("louvre_rear", -105, math::kRight);
        turn("louvre_roof", -80, math::kRight);
        for (const char* wheel : {"wheel_FL", "wheel_MR", "wheel_RL"}) turn(wheel, 30, math::kRight);
    }
}

void FitScene::player(float dt) {
    const int gun = m_gun >= 0 ? m_gun : (m_pose - 26) % kYardGuns;
    PlayerPose p;
    p.has[static_cast<size_t>(gun)] = true;
    p.weapon = p.nextWeapon = gun;
    p.gun = gunLine(p.feet, 0.0f, 0.0f, 0.0f, 1.0f, gun);
    p.pack = static_cast<PlayerPose::Pack>(m_view.wears / 10 % 10), p.quietBoots = m_view.wears >= 100; // --wears BPV: boots, pack 0..3, vest 0 1 2 3 (3: the first, spent)
    p.vestMost = m_view.wears % 10 == 0 ? 0.0f : m_view.wears % 10 == 2 ? 75.0f : 50.0f, p.vest = m_view.wears % 10 == 3 ? 0.0f : p.vestMost;
    if (m_pose >= 41) {
        p.weapon = p.nextWeapon = std::max(m_gun, 0);
        const float t = static_cast<float>(m_steps) / 60.0f, once = t - std::floor(t);
        const vec3 ahead = math::kForward;
        const auto go = [&](MoveState state, float speed) { p.state = state, p.velocity = ahead * speed; };
        switch (m_pose) {
        case 41: p.crouch = p.aim = 1.0f, p.sinceShot = 0.0f; break;
        case 42: p.crouch = 1.0f, go(MoveState::Ground, 2.0f), p.stride = t * 7.0f; break;
        case 43: go(MoveState::Ground, 4.4f), p.stride = t * 10.0f; break;
        case 44: go(MoveState::Ground, 6.6f), p.sprinting = true, p.stride = t * 12.0f; break;
        case 45: go(MoveState::Slide, 7.0f), p.slideDirection = ahead, p.crouch = 1.0f; break;
        case 46: go(MoveState::Roll, 6.0f), p.rollDirection = ahead, p.roll = std::min(t / 0.6f, 1.0f), p.crouch = 1.0f; break;
        case 47: go(MoveState::Climb, 0.0f), p.climb = once, p.gunLowered = true; break;
        case 48: go(MoveState::Swim, 2.0f), p.gunLowered = true; break;
        case 49: p.bandage = 0.5f, p.gunLowered = true; break;
        case 50: p.aim = 1.0f, p.sinceShot = 0.0f, p.pitch = 1.2f; break;
        case 51: p.aim = 1.0f, p.sinceShot = 0.0f, p.pitch = -1.2f; break;
        case 52: go(MoveState::Air, 0.0f), p.velocity = {0, -4.0f, -4.0f}; break;
        case 53: p.swap = std::min(t / 0.45f, 1.0f), p.nextWeapon = 1; break;
        case 54: p.alive = false; break;
        case 55: p.side = -1.0f, p.aim = 1.0f, p.sinceShot = 0.0f; break;
        case 60: p.stim = std::min(t / 1.5f, 0.999f), p.gunLowered = true; break; // from its start, then it stays in the thigh
        case 59:
            if (const GunMod* mod = m_loadout.catalog().find(m_swap)) p.weapon = p.nextWeapon = mod->isFor(m_gun) ? m_gun : mod->gun, p.changing = mod->slot, p.change = std::min(t / 4.0f, 1.0f);
            break;
        default: // over to the left shoulder in half a second, from 20 on
            p.weapon = p.nextWeapon = m_gun >= 0 ? m_gun : (m_pose - 56) % kYardGuns;
            p.side = std::cos(math::kPi * math::saturate((t - 20.0f / 60.0f) / 0.5f)), p.aim = 1.0f, p.sinceShot = 0.0f;
            break;
        }
        p.gun = gunLine(p.feet, p.crouch, 0.0f, p.pitch, p.side, p.weapon);
        p.motion.fluid = p.velocity == vec3(0.0f); // walks on the spot here: feet that stand still on the floor would be left behind
    } else if (m_pose < 29 || (m_pose >= 35 && m_pose < 38)) p.aim = 1.0f, p.sinceShot = 0.0f;
    else if (m_pose < 32 || m_pose >= 38) { // from empty, over and over
        p.load.fresh = p.load.active = p.load.dry = true;
        p.load.length = 2.4f;
        p.load.at = p.reload = static_cast<float>(m_steps % 144) / 144.0f;
        p.load.out[static_cast<size_t>(gun)] = p.load.at >= kMagazineOut && p.load.at < reloadBeats(gun, true).in;
        p.load.open[static_cast<size_t>(gun)] = staysOpen(gun);
        p.aim = 0.0f, p.sinceShot = 0.5f;
    }
    m_player.pose(p, dt);
    m_parts.pose(m_player, m_loadout, m_swap);
}

// Everything that has a mesh of its own, one after another, the hull last.
void FitScene::takeApart() {
    const RobotModel& robot = world().get<RobotModel>(m_model);
    const ModelRef model = robot.model;
    const std::vector<Entity> joints = robot.joints;
    int n = 0;
    for (const char* kind : {"plate_", "part_", "weak_", "eye_", "body_"})
        for (const ModelPart& p : model->parts) {
            if (!p.name.starts_with(kind)) continue;
            // The bone that moves most of it.
            size_t bone = 0;
            float most = 0.0f;
            const auto& boxes = p.mesh->jointBounds();
            for (size_t j = 0; j < boxes.size(); ++j) {
                const vec3 size = boxes[j].max - boxes[j].min;
                if (size.x >= 0.0f && glm::length(size) > most) most = glm::length(size), bone = j;
            }
            TearOff off;
            off.root = m_model;
            off.node = joints[bone];
            off.meshes = {p.name};
            off.how = p.name.starts_with("part_wheel") ? Tear::Wheel : p.name == "part_gun" ? Tear::Droop : p.name == "part_mast" || p.name == "part_sight" ? Tear::Tip
                      : p.name.starts_with("body_duct") ? Tear::Twist : p.name == "body_turret" ? Tear::Lift : Tear::Plate;
            off.wait = 0.05f * static_cast<float>(n++);
            off.life = 60.0f;
            off.push = {m_context.random(-0.8f, 0.8f), 0.8f, m_context.random(-0.8f, 0.8f)};
            if (const Entity e = comeLoose(m_context, off); e != kNullEntity) m_hanging.push_back(e);
        }
}

void FitScene::shoot(const char* part, const vec3& at, const vec3& direction) {
    const auto& parts = m_robot->body().parts;
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].name == part) m_robot->hit(m_context, kNullEntity, static_cast<int>(i), parts[i].kind == PartKind::Weak ? 1000.0f : parts[i].maxHealth + 5.0f, 1.0f, at, direction);
}

void FitScene::fixedUpdate(float dt) {
    if (m_until > 0 && m_steps >= m_until) return;
    ++m_steps;
    if (awake()) { // to the moment asked for in one go too
        for (;; ++m_steps) {
            const float t = static_cast<float>(m_steps) / 60.0f;
            m_context.player.feet = m_pose == 62 ? 4.0f * vec3(std::sin(1.1f * t), 0, -std::cos(1.1f * t)) : m_pose == 61 ? vec3(-3.0f, 0, -14.0f) : m_pose == 63 ? vec3(0, 0, -9.0f) : m_pose == 67 ? vec3(-10.0f, 0, -14.0f) : 17.0f * vec3(std::sin(0.25f * t), 0, -std::cos(0.25f * t));
            m_context.player.alive = true;
            m_context.playerThen = m_context.player;
            m_context.time = t;
            m_fx.clear();
            world().snapshotTransforms();
            m_robot->step(m_context, dt);
            physics().sync();
            if (m_steps >= m_until) return;
        }
    }
    if (m_pose >= 26 && !locker()) { // to the moment asked for in one go
        for (player(dt); m_steps < m_until; ++m_steps) player(dt);
        return;
    }
    if (m_model != kNullEntity) {
        if (m_pose == 9 || m_pose == 11) pose();
        else if (m_steps == 20) takeApart();
        stepHanging(m_context, m_hanging, dt);
        m_fx.clear();
        return;
    }
    if (!m_robot) return;
    m_context.player.feet = {0, 0, 200};
    if (m_steps == 20 && m_pose == 6) m_robot->hit(m_context, kNullEntity, 0, 1000.0f, 1.0f, {0, 1, 0}, {0, 0, 1});
    if (m_steps == 20 && m_pose == 13) shoot("weak_vent", {0.1f, 0.85f, 0.7f}, {0, 0, -1});
    if (m_steps == 20 && m_pose == 7)
        for (const char* name : {"part_gun", "part_wheel_FL", "plate_hull_F", "plate_turret_R"}) shoot(name, {0, 1, 0}, {-0.3f, 0, 1});
    if (m_steps == 20 && m_pose == 15) shoot("part_fan_R", {0.3f, 2.6f, 0}, {0, 0.4f, 1});
    if (m_steps == 20 && m_pose == 16) shoot("weak_camera", {0, 2.5f, 0}, {0, 0.4f, 1});
    if (m_steps == 20 && m_pose == 18)
        for (const char* name : {"part_emitter_L", "part_wheel_FR"}) shoot(name, {0, 0.4f, -0.4f}, {-0.3f, 0, 1});
    if (m_steps == 20 && m_pose == 19) m_robot->hit(m_context, kNullEntity, 0, 1000.0f, 1.0f, {0.2f, 0.3f, -0.3f}, {0, 0, 1});
    if (m_steps == 20 && m_pose == 20) shoot("weak_battery", {0, 0.3f, 0.4f}, {0, 0, -1});
    if (m_steps == 20 && m_pose == 23)
        for (const char* name : {"plate_front", "plate_side_R", "part_gun", "part_sight", "part_wheel_FR"}) shoot(name, {0.5f, 1.3f, -1.0f}, {-0.3f, 0, 1});
    if (m_steps == 20 && m_pose == 24) m_robot->hit(m_context, kNullEntity, 0, 5000.0f, 1.0f, {0.6f, 1.2f, -1.0f}, {-0.3f, 0, 1});
    if (m_steps == 20 && m_pose == 25) shoot("weak_radiator_rear", {0.1f, 1.2f, 1.6f}, {0, 0, -1});
    if (m_steps == 20 && m_pose == 64)
        for (const char* name : {"part_pod_R", "part_wheel_FR"}) shoot(name, {0.5f, 0.6f, -0.4f}, {-0.3f, 0, 1});
    if (m_steps == 20 && m_pose == 65) m_robot->hit(m_context, kNullEntity, 0, 5000.0f, 1.0f, {0.3f, 0.5f, -0.4f}, {-0.3f, 0, 1});
    if (m_steps == 20 && m_pose == 66) shoot("weak_core", {0, 0.62f, 0.3f}, {0, 0, -1});
    if (m_pose >= 14 && m_pose <= 16 && m_steps > 1 && m_steps < 20) return; // hangs there until then
    m_fx.clear();
    m_robot->step(m_context, dt);
}

void FitScene::render(Renderer& renderer, float alpha) {
    Scene::render(renderer, alpha);
    const Robot* robot = m_robot.get();
    m_signs.update(std::span(&robot, robot ? 1u : 0u), world(), camera, {}, alpha, m_until > 0 && m_steps >= m_until ? 0.0f : static_cast<float>(app().timing().frameSeconds));
    drawRobotModels(world(), renderer, alpha);
    m_signs.draw(renderer, world(), alpha);
    if (!m_outlines || !m_robot) return;
    std::vector<DebugLine> lines;
    for (auto [e, shape, collision] : world().registry().view<HitShape, CollisionShape>().each()) {
        const mat4 m = world().interpolatedWorldMatrix(e, alpha);
        const PartKind kind = m_robot->body().parts[static_cast<size_t>(shape.part)].kind;
        const vec4 colour = kind == PartKind::Core ? vec4(0.25f, 0.6f, 1, 1) : kind == PartKind::Plate ? vec4(0.2f, 1, 0.35f, 1) : kind == PartKind::Weak ? vec4(1, 0.6f, 0, 1) : vec4(1, 0.25f, 0.7f, 1);
        const auto at = [&](const vec3& p) { return vec3(m * vec4(p, 1.0f)); };
        if (collision.type == CollisionShape::Type::ConvexHull) { // a wheel or a duct: both rims, point by point
            const auto& rim = collision.geometry->points;
            for (size_t i = 0; i < rim.size(); ++i) lines.push_back({at(rim[i]), at(rim[(i + 2) % rim.size()]), colour});
            continue;
        }
        for (int i = 0; i < 8; ++i)
            for (const int axis : {1, 2, 4})
                if (!(i & axis)) {
                    const auto corner = [](int k) { return vec3(k & 1 ? 0.5f : -0.5f, k & 2 ? 0.5f : -0.5f, k & 4 ? 0.5f : -0.5f); };
                    lines.push_back({at(corner(i)), at(corner(i | axis)), colour});
                }
    }
    renderer.drawLines(lines);
}

} // namespace wl
