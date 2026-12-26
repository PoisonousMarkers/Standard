#include "RaidScene.h"

namespace wl {

void RaidScene::triggerExit(const RaidEvent& e) {
    if (e.type != RaidFx::SkipCalled && e.type != RaidFx::BellRung) return;
    const Raid& raid = *m_game->raid();
    for (size_t i = 0; i < raid.exits(); ++i) {
        if (raid.exit(i).state != Raid::ExitState::Coming || glm::distance(raid.afloat(raid.place(i).at), e.at) > 0.05f) continue;
        m_motion = {};
        m_motion.index = static_cast<int>(i);
        m_motion.call = 0.0f;
        m_motion.start = m_sim->motor().feet();
        return;
    }
}

void RaidScene::depart() {
    m_motion = {};
    if (m_raidShot > 0) return; // existing report stills
    const Raid& raid = *m_game->raid();
    for (size_t i = 0; i < raid.exits(); ++i) {
        if (raid.place(i).name != m_result->exit) continue;
        m_motion.index = static_cast<int>(i);
        m_motion.start = m_sim->motor().feet();
        m_motion.left = 0.0f;
        return;
    }
}

void RaidScene::frameExit() {
    const Raid& raid = *m_game->raid();
    const ExitPlace& place = raid.place(static_cast<size_t>(m_motion.index));
    // A benchmark must still be showing the action after the warm-up.
    const unsigned frames = place.kind == ExitKind::Boat || place.kind == ExitKind::Skip || place.kind == ExitKind::Hoist ? 240u : 102u;
    m_motion = exitFilm(place, m_motion.index, raid.water(), static_cast<float>(app().timing().frameIndex % frames) / 30.0f);
    m_props.place(&raid, true, m_motion);
}

// --uplands --raid-shot 180/181. Two physics steps per output frame isolate motion from capture cost.
// The same use path as play must actually latch each mechanism, including both index advances.
Device RaidScene::frameControl() {
    constexpr Device route[] = {Device::Archive, Device::Relay, Device::Single, Device::Double, Device::Double,
                                Device::Optics, Device::Intake, Device::Return, Device::Press};
    // Cancel once under load, allow the spring return and hands to settle, then do the full stroke.
    constexpr int restart = 66, frames = restart + 90;
    constexpr int count = static_cast<int>(std::size(route));
    const int frame = std::min(m_actionStep++, count * frames - 1);
    const Device d = route[frame / frames];
    const auto& s = Raid::station(d);
    const int local = frame % frames;
    if (local == 0) {
        m_sim->motor().teleport({s.anchor.x, s.floor + 0.03f, s.anchor.z + 0.78f});
        m_sim->setLook(0, d == Device::Archive ? -0.38f : -0.18f);
    }
    const int interrupt = 9 + static_cast<int>(15.0f * m_game->raid()->control(d).duration());
    const bool press = local == 9 || local == interrupt || local == restart + 9;
    for (int i = 0; i < 2; ++i) {
        constexpr float dt = 1.0f / 60;
        m_game->step({.pitch = m_sim->pitch()}, {.pressed = press && i == 0}, dt);
        physics().step(dt);
        stepped();
    }
    if ((local == 12 || local == restart + 12) && (!m_game->motion() || m_game->motion()->device != d))
        throw std::runtime_error(std::string("Unable to grip ") + s.name);
    const bool secondSlide = d == Device::Double && frame / frames == 4;
    const int before = secondSlide ? 2 : d == Device::Double || d == Device::Single ? 1 : 0;
    if (local == restart && (m_game->mechanism() || m_game->raid()->control(d).before != before))
        throw std::runtime_error(std::string("Failed to reset ") + s.name);
    if (local == frames - 1 && m_game->raid()->control(d).before != before + 1)
        throw std::runtime_error(std::string("Failed to latch ") + s.name);
    lootEvents();
    takeEvents();
    placeProps(local == 0);
    return d;
}

void RaidScene::dressPose(PlayerPose& p, float alpha) {
    PackScene::dressPose(p, alpha);
    // Stay slung between strokes when the muzzle would pass through a worktop or valve.
    // This includes spent stations, where the player may be bending down for the part.
    if (m_game && m_game->map().lockdown && p.aim < 0.01f && p.sinceShot > 0.4f && p.reload >= 1 &&
        p.state == MoveState::Ground && yawForward(p.yaw).z < -0.64f && !m_input.fireHeld && !m_input.firePressed) {
        for (int i = 0; i < static_cast<int>(Device::Count); ++i) {
            const auto& s = Raid::station(static_cast<Device>(i));
            const vec3 delta = p.feet - s.anchor;
            if (std::abs(p.feet.y - s.floor) < 0.5f && std::abs(delta.x) < 0.84f && delta.z > 0 && delta.z < 1.26f) {
                p.gunLowered = true;
                break;
            }
        }
    }
    if (m_game && m_game->motion()) m_game->motion()->pose(p);
    if (m_controlFilm && m_raidShot == 181) p.fadeDistance = 0;
    if (m_motion.index < 0) return;
    const Raid& raid = *m_game->raid();
    m_motion.pose(raid.place(static_cast<size_t>(m_motion.index)), raid.water(), p);
}

} // namespace wl
