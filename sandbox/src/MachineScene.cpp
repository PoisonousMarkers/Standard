#include "MachineScene.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace sd::sandbox {

namespace {
const vec3 kCameraPos{0.55f, 1.75f, 1.9f};
const vec3 kCameraTarget{0.15f, 0.95f, -3.0f};
const vec3 kWhite{0.9f, 0.95f, 1.0f}, kRed{1.0f, 0.06f, 0.03f};
const char* kBreakOrder[] = {"plate_front", "plate_L", "part_gun", "plate_R", "eye_lamp"};
} // namespace

void MachineScene::onEnter() {
    auto& r = app().renderer();
    m_cube = r.createMesh(primitives::cube());
    m_rover = r.loadModel("models/rover.glb");
    m_gunModel = r.loadModel("models/gun.glb");

    environment.clearColor = color::hex(0x39424f);
    environment.ambient = color::hex(0x3a424e);
    environment.sun = true;
    environment.sunDirection = glm::normalize(vec3(0.55f, -0.75f, -0.4f));
    environment.sunColor = color::hex(0xffe2c0);
    environment.sunIntensity = 1.5f;

    Entity floor = world().create(Transform{{0.0f, -0.25f, -20.0f}, quat(1, 0, 0, 0), {80.0f, 0.5f, 80.0f}}, "Floor");
    world().add<MeshRenderer>(floor, m_cube, Material{color::hex(0x6b6a62, 1.0f)});
    world().add<RigidBody>(floor, RigidBody::fixed());
    world().add<CollisionShape>(floor, CollisionShape::box(vec3(0.5f)));

    if (m_rover) {
        m_hero = addRover(Transform{{-1.0f, 0.0f, -2.2f}, glm::angleAxis(math::radians(215.0f), math::kUp)});
        breakNext(false); // its front plate is on the floor already, and the weak point shows
        // Two dozen more: the further away, the simpler. SD_MACHINES sets how many.
        const char* wanted = std::getenv("SD_MACHINES");
        const int count = wanted ? std::clamp(std::atoi(wanted), 0, 2000) : 24;
        for (int i = 0; i < count; ++i) {
            const auto column = static_cast<float>(i % 6), row = static_cast<float>(i / 6);
            m_crowd.push_back(addRover(Transform{{-8.5f + 3.4f * column + 0.7f * row, 0.0f, -8.5f - 5.0f * row},
                                                 glm::angleAxis(math::radians(200.0f - 8.0f * column), math::kUp)}));
        }
    }

    if (m_gunModel) {
        Entity stand = world().create(Transform{{1.15f, 0.5f, 0.0f}, quat(1, 0, 0, 0), {0.5f, 1.0f, 0.3f}}, "Stand");
        world().add<MeshRenderer>(stand, m_cube, Material{color::hex(0x4a4540, 1.0f)});
        // Pointing to the left, turned a little to the camera.
        m_gun = world().create(Transform{{1.05f, 1.27f, 0.0f}, glm::angleAxis(math::radians(80.0f), math::kUp)}, "Gun");
        world().add<ModelRenderer>(m_gun, ModelRenderer{m_gunModel});
        world().add<ModelParts>(m_gun, m_gunModel);
        world().get<Transform>(m_gun).scale = vec3(1.15f);
    }
    static const ComponentInfo& info = reflect<GunNumbers>("Demo Gun")
                                           .field("Damage", &GunNumbers::damage)
                                           .field("Spread", &GunNumbers::spread)
                                           .field("Range", &GunNumbers::range, {.min = 5.0f, .max = 200.0f})
                                           .field("Recoil", &GunNumbers::recoil)
                                           .field("Time To Aim", &GunNumbers::timeToAim)
                                           .field("Reload", &GunNumbers::reload)
                                           .field("Magazine", &GunNumbers::magazine, {.min = 1.0f, .max = 99.0f})
                                           .field("Heard From", &GunNumbers::heardFrom)
                                           .field("Weight", &GunNumbers::weight)
                                           .hidden()
                                           .info();
    m_info = &info;
    for (const std::string& p : m_catalogue.loadFile(assets::path("data/gun_parts.json"))) SD_WARN("gun_parts.json: {}", p);
    for (const std::string& stat : m_catalogue.unknownStats(info)) SD_WARN("gun_parts.json: a gun has no '{}'", stat);
    for (const char* id : {"barrel_long", "muffler", "magazine_drum"}) fitPart(m_catalogue, m_loadout, id);
    refit();

    camera.position = kCameraPos;
    camera.lookAt(kCameraTarget);
    app().window().setRelativeMouse(false);
}

Entity MachineScene::addRover(const Transform& at) {
    Entity e = world().create(at, "Rover");
    world().add<ModelRenderer>(e, ModelRenderer{m_rover});
    world().add<ModelParts>(e, m_rover);
    return e;
}

// The lamp says what the machine is doing; amber is only ever its weak point.
void MachineScene::show(ModelParts& parts, Mood mood, float time) const {
    const float slow = 0.5f + 0.5f * std::sin(time * 1.6f);
    float turn = 0.25f * std::sin(time * 0.4f);
    switch (mood) {
    case Mood::Working: parts.glow("eye_lamp", kWhite, 2.0f + 3.0f * slow); break;
    case Mood::Searching:
        turn = 0.9f * std::sin(time * 1.3f);
        parts.glow("eye_lamp", kWhite, 6.0f);
        break;
    case Mood::Attacking:
        turn = 0.0f;
        parts.glow("eye_lamp", kRed, 7.0f);
        break;
    }
    // Nothing shines through armour (and a light that is off doesn't count towards the most a frame can have).
    if (parts.hidden("plate_front")) parts.clearGlow("weak_core");
    else parts.glow("weak_core", vec3(0.0f), 0.0f);
    parts.move("turret", Transform{{}, glm::angleAxis(turn, math::kUp)});
    parts.move("gun", Transform{{}, glm::angleAxis(0.1f + 0.08f * std::sin(time), math::kRight)});
}

void MachineScene::breakNext(bool thrown) {
    for (const char* piece : kBreakOrder) {
        const Loose loose = breakOff(world(), m_hero, piece);
        if (!loose) continue;
        m_loose.push_back(loose.entity);
        const vec3 half = glm::max(loose.size * 0.5f, vec3(0.02f));
        if (thrown) {
            RigidBody body = RigidBody::dynamic(20.0f);
            body.friction = 0.7f;
            world().add<CollisionShape>(loose.entity, CollisionShape::box(half));
            world().add<RigidBody>(loose.entity, body);
            const vec3 out = world().get<Transform>(loose.entity).position - vec3(world().worldMatrix(m_hero) * vec4(0.0f, 0.5f, 0.0f, 1.0f));
            physics().setLinearVelocity(loose.entity, glm::normalize(out + vec3(0.0f, 0.4f, 0.0f)) * 3.0f);
            physics().setAngularVelocity(loose.entity, vec3(2.0f, 1.0f, 3.0f));
        } else {
            world().get<Transform>(loose.entity) = Transform{{0.55f, half.z, -1.1f}, glm::angleAxis(0.5f, math::kUp) * glm::angleAxis(math::radians(90.0f), math::kRight)};
        }
        return;
    }
}

void MachineScene::swap(int step) {
    const std::vector<std::string> slots = slotsOf(m_catalogue, m_loadout);
    if (slots.empty()) return;
    m_slot = std::clamp(m_slot, 0, static_cast<int>(slots.size()) - 1);
    const std::string& slot = slots[static_cast<size_t>(m_slot)];
    const auto choices = m_catalogue.partsFor(m_loadout.gun, slot);
    const auto fitted = m_loadout.parts.find(slot);
    int now = 0; // 0 = the standard part
    for (size_t i = 0; i < choices.size(); ++i)
        if (fitted != m_loadout.parts.end() && choices[i]->id == fitted->second) now = static_cast<int>(i) + 1;
    const int count = static_cast<int>(choices.size()) + 1;
    const int next = (now + step + count) % count;
    m_message.clear();
    if (next == 0) removePart(m_catalogue, m_loadout, slot);
    else m_message = fitPart(m_catalogue, m_loadout, choices[static_cast<size_t>(next - 1)]->id).why;
    refit();
}

void MachineScene::refit() {
    m_numbers = {};
    applyLoadout(m_catalogue, m_loadout, *m_info, &m_numbers);
    if (ModelParts* gun = world().tryGet<ModelParts>(m_gun))
        showLoadout(m_catalogue, m_loadout, *gun, [&](const std::string& path) { return app().renderer().loadModel(path); });
}

void MachineScene::update(float dt) {
    Input& in = app().input();
    m_time += dt;
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_Z)) m_mood = Mood::Working;
    if (in.pressed(SDL_SCANCODE_X)) m_mood = Mood::Searching;
    if (in.pressed(SDL_SCANCODE_C)) m_mood = Mood::Attacking;
    if (in.pressed(SDL_SCANCODE_SPACE)) breakNext(true);
    if (in.pressed(SDL_SCANCODE_R) && m_hero != kNullEntity) {
        for (Entity e : m_loose) world().destroy(e);
        m_loose.clear();
        world().get<ModelParts>(m_hero) = ModelParts(m_rover);
    }
    if (in.pressed(SDL_SCANCODE_LEFT)) m_slot = std::max(m_slot - 1, 0);
    if (in.pressed(SDL_SCANCODE_RIGHT)) m_slot = std::min(m_slot + 1, static_cast<int>(slotsOf(m_catalogue, m_loadout).size()) - 1);
    if (in.pressed(SDL_SCANCODE_UP)) swap(-1);
    if (in.pressed(SDL_SCANCODE_DOWN)) swap(1);
    if (in.pressed(SDL_SCANCODE_F1)) {
        m_freeCam = !m_freeCam;
        if (m_freeCam) m_freeController.syncFrom(camera);
        else {
            camera.position = kCameraPos;
            camera.lookAt(kCameraTarget);
        }
    }
    if (m_freeCam) m_freeController.update(camera, in, app().window(), dt);

    if (ModelParts* hero = world().tryGet<ModelParts>(m_hero)) show(*hero, m_mood, m_time);
    for (size_t i = 0; i < m_crowd.size(); ++i)
        show(world().get<ModelParts>(m_crowd[i]), static_cast<Mood>(i % 3), m_time + static_cast<float>(i));
}

void MachineScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    if (!m_rover || !m_gunModel) ov.text({12.0f, 12.0f}, "models/rover.glb or gun.glb did not load", color::hex(0xff6a6a, 1.0f), 2.0f);

    // The slots, what is in them, and the numbers: green or red where a part changes them.
    const vec2 at{size.x - 330.0f, 14.0f};
    const std::vector<std::string> slots = slotsOf(m_catalogue, m_loadout);
    ov.rect({at.x - 12.0f, 6.0f}, {336.0f, 20.0f * static_cast<float>(slots.size() + m_info->fields.size()) + 34.0f}, {0, 0, 0, 0.55f});
    float y = at.y;
    for (size_t i = 0; i < slots.size(); ++i, y += 20.0f) {
        const auto fitted = m_loadout.parts.find(slots[i]);
        const LoadoutPart* part = fitted == m_loadout.parts.end() ? nullptr : m_catalogue.find(fitted->second);
        const vec4 c = static_cast<int>(i) == m_slot ? color::hex(0xffc27a, 1.0f) : vec4(1, 1, 1, 0.85f);
        ov.text({at.x, y}, slots[i], c, 2.0f);
        ov.text({at.x + 130.0f, y}, part ? part->name : "standard", c, 2.0f);
    }
    y += 12.0f;
    const GunNumbers standard;
    for (const Field& f : m_info->fields) {
        const auto value = [&](const GunNumbers& n) { return f.type == FieldType::Int ? static_cast<float>(*static_cast<const int*>(f.ptr(&n))) : *static_cast<const float*>(f.ptr(&n)); };
        const float now = value(m_numbers), was = value(standard);
        char buf[48];
        std::snprintf(buf, sizeof(buf), now == was ? "%.4g" : "%.4g  (%+.3g)", static_cast<double>(now), static_cast<double>(now - was));
        ov.text({at.x, y}, f.name, vec4(1, 1, 1, 0.7f), 2.0f);
        ov.text({at.x + 150.0f, y}, buf, now == was ? vec4(1, 1, 1, 0.7f) : color::hex(0x9fd8ff, 1.0f), 2.0f);
        y += 20.0f;
    }
    if (!m_message.empty()) ov.text({at.x - 200.0f, y + 16.0f}, m_message, color::hex(0xff9a7a, 1.0f), 2.0f);

    const char* help = m_freeCam ? "FREE CAMERA  RMB look, WASD/QE move, Shift fast, F1 back"
                                 : "Z working  X searching  C attacking  Space break a part  R repair  Arrows gun slot and part  F1 free cam  Esc";
    const vec2 ts = ov.measureText(help, 2.0f);
    ov.rect({0, size.y - ts.y - 16.0f}, {size.x, ts.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - ts.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
}

} // namespace sd::sandbox
