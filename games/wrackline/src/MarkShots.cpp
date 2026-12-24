// Staged moments for pictures of what stays on surfaces (Marks.h): --shot 40 to 46 in the yard, --raid-shot 40 to 42.
#include "RaidScene.h"

namespace wl {

namespace {
struct View { vec3 from, to; float fov; };
constexpr int kWall = 40, kWallTen = 41, kWallFar = 42, kGrazing = 43, kEdge = 44, kPlates = 45, kMoving = 46;
constexpr int kWalk = 40, kLoop = 41, kWashed = 42;

View yardView(int shot, float time) {
    switch (shot) {
    case kWall: return {{-57.0f, 1.5f, 9.0f}, {-60.0f, 1.4f, 9.0f}, 60.0f};
    case kWallTen: return {{-50.0f, 1.6f, 9.0f}, {-60.0f, 1.4f, 9.0f}, 50.0f};
    case kWallFar: return {{-35.0f, 1.6f, 9.0f}, {-60.0f, 1.4f, 9.0f}, 40.0f};
    case kGrazing: return {{-59.6f, 1.5f, 11.5f}, {-60.0f, 1.35f, 8.5f}, 60.0f};
    case kEdge: return {{-1.6f, 1.9f, 15.6f}, {-3.0f, 1.6f, 17.0f}, 50.0f};
    case kPlates: return {{-23.0f, 1.45f, -35.5f}, {-20.0f, 0.85f, -37.0f}, 40.0f};
    default: return {{-55.0f, 1.5f, 11.0f - 2.5f * time}, {-60.0f, 1.4f, 9.5f - 2.0f * time}, 55.0f}; // past the wall
    }
}
} // namespace

// Shots in a loose pattern round where the camera looks, as if a magazine had been fired from there.
void YardScene::stageMarks() {
    const int shot = m_options.shot;
    play(shot == kPlates ? Area::Range : Area::Course);
    m_sim->motor().teleport(shot == kPlates ? vec3(-30.0f, 0.0f, -36.0f) : vec3(-46.0f, 0.0f, 24.0f));
    if (shot == kPlates)
        for (const auto& r : m_sim->robots())
            if (r->kind() == RobotKind::Dummy) r->hold(-0.4f, 0.1f, false);
    for (int i = 0; i < 30; ++i) { // until the robots stand as they will
        m_sim->step(m_input, 1.0f / 60.0f);
        physics().step(1.0f / 60.0f);
    }
    m_sim->fx.clear();
    const View v = shot == kWallTen || shot == kWallFar || shot == kGrazing ? yardView(kWall, 0.0f) : yardView(shot, 0.0f);
    const vec3 ahead = glm::normalize(v.to - v.from), right = glm::normalize(glm::cross(ahead, math::kUp)), up = glm::cross(right, ahead);
    const auto fire = [&](float x, float y, auto&& marks) {
        const vec3 way = glm::normalize(ahead + right * x + up * y);
        const RayHit hit = physics().raycast(Ray{v.from, way}, 60.0f, kLayerWorld | kLayerRobotPart);
        if (!hit) return;
        if (world().tryGet<HitShape>(hit.entity)) m_effects.play({Fx::PlateHit, hit.point, -way}, v.from);
        else marks(hit);
    };
    const auto wall = [&](const RayHit& hit) { m_effects.play({Fx::WallHit, hit.point, hit.normal}, v.from); };
    const int rounds = shot == kEdge ? 14 : 26;
    const float wide = shot == kPlates ? 0.17f : shot == kEdge ? 0.10f : shot == kMoving ? 0.30f : 0.16f;
    for (int i = 0; i < rounds; ++i) { // a sunflower's spiral: even, but not in rows
        const float r = wide * std::sqrt((static_cast<float>(i) + 0.5f) / static_cast<float>(rounds)), a = 2.39996f * static_cast<float>(i);
        fire(r * std::cos(a) * 1.3f, r * std::sin(a), wall);
    }
    if (shot == kPlates || shot == kEdge) return;
    // Beside them what the wall is not made of, and a scorch.
    for (int i = 0; i < 5; ++i) {
        const float x = -0.52f + 0.07f * static_cast<float>(i % 3), y = 0.10f * static_cast<float>(i / 3);
        fire(x, y + 0.12f, [&](const RayHit& h) { m_effects.marks().bullet(h.point, h.normal, Ground::Steel, 0.075f); });
        fire(x, y - 0.18f, [&](const RayHit& h) { m_effects.marks().bullet(h.point, h.normal, Ground::Silt, 0.075f); });
    }
    fire(0.55f, 0.0f, [&](const RayHit& h) { m_effects.play({Fx::RocketBurst, h.point + math::kUp * 0.2f, h.normal}, v.from); });
}

void YardScene::viewMarks() {
    const View v = yardView(m_options.shot, static_cast<float>(app().timing().timeSeconds));
    camera.position = v.from;
    camera.fovY = math::radians(v.fov);
    camera.lookAt(v.to);
    m_hud.setVisible(false);
}

// Steps the raid with the figure posed at every one, so that the feet and wheels leave what they would have.
void RaidScene::stageTracks() {
    constexpr float dt = 1.0f / 60.0f;
    m_profile.home = RaidGame::firstHome(m_data);
    m_profile.raids = 2;
    setOut(RaidGame::Kit::Own);
    m_game->skipAhead(400.0f);
    const float ground = RaidGround::height(-36.0f, -330.0f);
    const auto run = [&](float seconds, float turn) {
        for (float t = 0.0f; t < seconds; t += dt) {
            m_sim->setLook(m_sim->yaw() + turn * dt, 0.0f);
            m_game->step(m_input, {false, false, true}, dt);
            physics().step(dt);
            m_player.pose(playerPose(*m_sim, 1.0f), dt);
            m_effects.update(dt);
            m_effects.marks().feet(*m_sim, m_player.steps(), m_game->raid()->water());
            m_effects.follow(*m_sim, m_game->raid()->water(), dt);
        }
    };
    if (m_raidShot == kLoop) { // a Drover's round, a while of it, with you out of its sight on the embankment
        for (const auto& r : m_sim->robots())
            if (r->kind() == RobotKind::Drover) {
                m_sim->motor().teleport({41.0f, RaidGround::height(41.0f, r->position().z) + 0.05f, r->position().z});
                break;
            }
        run(45.0f, 0.0f);
    } else {
        m_sim->motor().teleport({-36.0f, ground + 0.02f, -318.0f});
        m_sim->setLook(0.0f, 0.0f);
        run(0.3f, 0.0f);
        m_input.move = {0.0f, 1.0f};
        run(3.0f, 0.0f);
        run(2.0f, -0.6f);
        m_input.sprint = true;
        run(2.0f, 0.5f);
        m_input.sprint = false;
        m_input.move = {0.0f, 0.0f};
        run(0.8f, 0.0f);
        if (m_raidShot == kWashed) m_effects.marks().wash(ground + 0.5f);
    }
    m_props.place(m_game->raid(), true);
    m_shown.clear();
}

void RaidScene::viewMarks() {
    if (first()) return; // not about marks: what you see yourself
    if (m_raidShot >= 60) return; // the map and the news have their own
    if (m_raidShot == kLoop) {
        for (const auto& r : m_sim->robots())
            if (r->kind() == RobotKind::Drover) {
                const vec3 at = r->position();
                camera.position = at + vec3(5.0f, 11.0f, 9.0f);
                camera.lookAt(at + vec3(0.0f, 0.0f, 0.5f));
                break;
            }
        camera.fovY = math::radians(60.0f);
    } else { // back over the way it came
        const vec3 feet = m_sim->motor().feet();
        camera.position = feet + vec3(1.6f, 1.75f, -1.2f);
        camera.lookAt(feet + vec3(-0.6f, -0.2f, 3.4f));
        camera.fovY = math::radians(60.0f);
    }
    m_hud.setVisible(false);
    m_raidHud.setVisible(false);
}

} // namespace wl
