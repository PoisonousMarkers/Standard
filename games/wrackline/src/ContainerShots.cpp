// Pictures of the containers, in the light of an overcast day on the Flats: --loot-shot 20 and up (LootScene.h).
//   20 one of each kind side by side, shut; 21 half open; 22 open and searched
//   30 + k: kind k of containers.json by itself, 1.9 m from the eye of someone who stands before it. It opens after
//   half a second and is searched, so that --capture-from has all of it.
//   50 + k: the same from its right front corner, all of it, 70 + k from its left, 90 + k its handle from 0.6 m
#include "LootScene.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
constexpr float kDt = 1.0f / 60.0f, kEye = 1.65f, kAway = 1.9f;
constexpr vec3 kPlace(0.0f, 0.0f, 300.0f); // far beside the yard
constexpr float kGap = 0.45f;
constexpr int kViews = 20; // shots from one way of looking at them to the next

LootInput standing(const vec3& eye, const vec3& to) {
    LootInput in;
    in.feet = {eye.x, kPlace.y, eye.z};
    in.eye = eye;
    in.forward = glm::normalize(to - eye);
    return in;
}
} // namespace

bool LootScene::showsContainers() const { return m_lootOptions.shot >= kContainerShot; }

// A floor and a wall behind, with what stands before it.
void LootScene::stageContainers() {
    Renderer& r = app().renderer();
    const auto slab = [&](const vec3& at, const vec3& size, const std::string& look) {
        const Entity e = world().create(Transform{at});
        Material m;
        m.albedo = r.loadTexture("textures/env/" + look + ".jpg", true);
        m.normalMap = r.loadTexture("textures/env/" + look + "_n.jpg", false);
        m.metallicRoughness = r.loadTexture("textures/env/" + look + "_mr.jpg", false);
        m.metallic = m.roughness = 1.0f;
        MeshData box = primitives::cube();
        for (Vertex& v : box.vertices) { // a picture for every 3 m
            v.position *= size;
            const vec3 n = glm::abs(v.normal);
            v.uv = (n.y > 0.5f ? vec2(v.position.x, v.position.z) : n.x > 0.5f ? vec2(v.position.z, v.position.y) : vec2(v.position.x, v.position.y)) / 3.0f;
        }
        world().add<MeshRenderer>(e, r.createMesh(box), m);
    };
    slab(kPlace + vec3(0.0f, -0.1f, -10.0f), {60.0f, 0.2f, 40.0f}, "road");
    slab(kPlace + vec3(0.0f, 1.5f, 0.15f), {30.0f, 3.0f, 0.3f}, "cast");
    m_weather.hold(m_options.weather < 0 ? static_cast<int>(WeatherKind::Overcast) : m_options.weather, m_options.skyAt);

    std::vector<Container> row = m_data.containers;
    const bool one = m_lootOptions.shot >= kContainerAlone;
    if (one) row = {row[static_cast<size_t>(std::clamp((m_lootOptions.shot - kContainerAlone) % kViews, 0, static_cast<int>(row.size()) - 1))]};
    float wide = -kGap;
    for (const Container& c : row) wide += c.size.x + kGap;
    Loot::Site site{"yard", vec3(0.0f), {}};
    float x = 0.5f * wide; // from the left, as you see them
    for (const Container& c : row) {
        const float behind = c.mount > 0.0f ? 0.0f : 0.12f; // a lid needs room
        site.places.push_back({{kPlace + vec3(x - 0.5f * c.size.x, 0.0f, -c.half().z - behind), 0.0f}, c.id, "tools, medicine", 3, true});
        x -= c.size.x + kGap;
    }
    m_loot->start(m_lootOptions.seed, {});
    if (one) {
        const vec3 front = site.places[0].spot.position + vec3(0.0f, row[0].middle().y, -row[0].half().z);
        m_shotEye = {front.x, kEye, front.z - kAway};
        m_shotLook = front - vec3(0.0f, 0.12f * (front.y - 0.5f), 0.0f);
        m_shotFov = 62.0f;
        const int view = (m_lootOptions.shot - kContainerAlone) / kViews;
        if (view == 1 || view == 2) {
            m_shotFov = 45.0f;
            const auto& moves = row[0].opening.parts;
            const bool lid = std::any_of(moves.begin(), moves.end(), [](const Opening::Part& p) { return std::abs(p.axis.x) > 0.7f && p.angle != 0.0f; }); // it stands up behind
            m_shotLook = site.places[0].spot.position + vec3(0.0f, row[0].middle().y + (lid ? 0.16f : 0.0f), -0.35f * row[0].half().z);
            const float away = (lid ? 1.25f : 1.12f) * glm::length(row[0].half()) / std::sin(0.5f * math::radians(m_shotFov)); // all of it, open too
            const vec2 way = away * glm::normalize(vec2(view == 1 ? -0.62f : 0.62f, -1.0f));
            m_shotEye = {m_shotLook.x + way.x, std::max(1.35f, row[0].middle().y + 0.18f * away), m_shotLook.z + way.y};
        } else if (view >= 3 && !row[0].opening.grips.empty()) {
            const vec3 hand = site.places[0].spot.position + row[0].opening.grips.back().at;
            m_shotEye = hand + vec3(-0.18f, 0.25f, -0.55f);
            m_shotLook = hand;
            m_shotFov = 50.0f;
        }
    } else {
        m_shotEye = kPlace + vec3(0.0f, 2.3f, -15.4f);
        m_shotLook = kPlace + vec3(0.0f, 0.95f, 0.0f);
        m_shotFov = 39.0f;
    }
    if (m_lootOptions.shot == kContainerShot + 1) { // half open, which the game never has two of at a time
        for (size_t i = 0; i < row.size(); ++i) {
            const Entity root = world().create(Transform{site.places[i].spot.position});
            ContainerView view;
            view.build(world(), m_art, row[i], root);
            view.dress(world(), row[i], 0.5f, true);
        }
        return;
    }
    // All of them are there: none is left to chance.
    for (Loot::Site::Place& p : site.places) p.supply = false;
    m_loot->start(m_lootOptions.seed, {site});
    if (m_lootOptions.shot != kContainerShot + 2) return;
    for (int i = 0; i < static_cast<int>(m_loot->cases().size()); ++i) {
        const Container& c = row[static_cast<size_t>(i)];
        LootInput in = standing(m_loot->middle(i) + vec3(0.0f, kEye - c.middle().y, -c.half().z - c.opening.stand), m_loot->middle(i));
        in.use = true;
        for (int n = 0; n < 1000 && (m_loot->cases()[static_cast<size_t>(i)].sealed || m_loot->searching(m_loot->cases()[static_cast<size_t>(i)])); ++n) {
            m_loot->step(in, kDt);
            in.use = false;
            if (!m_loot->cases()[static_cast<size_t>(i)].sealed) in.looking = i;
        }
    }
    m_loot->events.clear();
    m_loot->noises.clear();
}

// The one before the camera is opened by the game's own rules, by someone who stands where the camera is.
void LootScene::stepContainers(float dt) {
    LootInput in = standing(m_shotEye, m_shotLook);
    if (m_lootOptions.shot >= kContainerAlone && !m_loot->cases().empty()) {
        const float half = m_data.containers[static_cast<size_t>(std::clamp((m_lootOptions.shot - kContainerAlone) % kViews, 0, static_cast<int>(m_data.containers.size()) - 1))].half().z;
        in = standing(m_loot->middle(0) + vec3(0.0f, 0.3f, -half - 0.8f), m_loot->middle(0)); // well in reach, wherever the camera is
        in.use = m_shotStep++ == 30;
        in.looking = !m_loot->cases().empty() && !m_loot->cases().front().sealed ? 0 : -1;
    }
    m_loot->step(in, dt);
    m_loot->events.clear();
    m_loot->noises.clear();
}

void LootScene::draw(float alpha, float dt) {
    PackScene::draw(alpha, dt);
    if (!showsContainers()) return;
    camera.position = m_shotEye;
    camera.fovY = math::radians(m_shotFov);
    camera.lookAt(m_shotLook);
}

void LootScene::updateHud(float dt) {
    if (!showsContainers()) return PackScene::updateHud(dt);
    m_hud.setVisible(false);
    m_lootHud.update({.visible = false});
}

} // namespace wl
