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
    const unsigned frames = place.kind == ExitKind::Boat || place.kind == ExitKind::Skip ? 240u : 102u;
    m_motion = exitFilm(place, m_motion.index, raid.water(), static_cast<float>(app().timing().frameIndex % frames) / 30.0f);
    m_props.place(&raid, true, m_motion);
}

void RaidScene::dressPose(PlayerPose& p, float alpha) {
    PackScene::dressPose(p, alpha);
    if (m_motion.index < 0) return;
    const Raid& raid = *m_game->raid();
    m_motion.pose(raid.place(static_cast<size_t>(m_motion.index)), raid.water(), p);
}

} // namespace wl
