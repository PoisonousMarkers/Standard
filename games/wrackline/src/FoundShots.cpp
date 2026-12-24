// Staged moments of found things put to use: --raid-shot 80 to 86, played by the real rules up to there. The skidding motor
// (83) is over soon: --frames 15.
#include "RaidScene.h"
#include <algorithm>

namespace wl {

namespace {
constexpr int kMaking = 80, kRow = 81, kInHand = 82, kSkids = 83, kBurst = 84, kPulse = 85, kStunned = 86;
constexpr float dt = 1.0f / 60.0f;
} // namespace

void RaidScene::stageFound() {
    m_profile.home = RaidGame::firstHome(m_data);
    m_profile.raids = 2;
    setOut(RaidGame::Kit::Own);
    m_game->skipAhead(400.0f);
    const auto step = [&] {
        m_game->step(m_input, {false, !m_screen.visible(), m_screen.openCase()}, dt);
        physics().step(dt);
        lootEvents();
    };
    const auto run = [&](float seconds) {
        for (float t = 0.0f; t < seconds; t += dt) step();
    };
    const auto done = [&] {
        placeProps(true);
        m_shown.clear();
    };
    Pack& pack = m_loot->pack;
    if (m_raidShot == kMaking || m_raidShot == kRow) { // the row in the pack, and with something half made
        for (Stack s : {Stack{"medicine", 3}, Stack{"battery", 2}, Stack{"copper_cable", 4}, Stack{"rocket_motor", 1}, Stack{"tinned_food", 2}}) pack.bag.add(m_data, s);
        m_sim->motor().teleport({-2.0f, 5.0f, -20.0f});
        run(0.8f);
        openPack(-1);
        if (std::string why; m_raidShot == kMaking && !m_game->make("decoy_bell", &why)) SD_WARN("nothing is made for the picture: {}", why);
        if (m_raidShot == kMaking) run(1.8f);
        return done();
    }
    pack.kit.slots[Pack::kQuick] = {"rocket_motor", 2};
    pack.kit.slots[Pack::kQuick + 1] = {"pulse_emitter", 1};
    pack.kit.slots[Pack::kQuick + 2] = {"tinned_food", 3};

    // In front of a machine that nothing hides, with no heavy one about: one that a pulse stops, or else a Drover.
    const bool pulse = m_raidShot == kPulse || m_raidShot == kStunned;
    const float away = pulse ? 5.5f : 7.5f;
    const Robot* one = nullptr;
    vec3 from(0.0f);
    const auto& all = m_sim->robots();
    for (size_t k = pulse ? 0 : all.size(); k < 2 * all.size() && !one; ++k) { // first those that stop, then the Drovers
        const auto& r = all[k % all.size()];
        if (k < all.size() ? !Robot::stops(r->kind()) || r->kind() == RobotKind::Lark : r->kind() != RobotKind::Drover) continue;
        if (std::any_of(all.begin(), all.end(), [&](const auto& o) { return (o->kind() == RobotKind::Bulwark || o->kind() == RobotKind::Locker) && glm::length(o->position() - r->position()) < 45.0f; })) continue;
        const vec3 at = r->position() + vec3(0, 0.8f, 0);
        for (int i = 0; i < 16 && !one; ++i) {
            const float a = math::kTau * static_cast<float>(i) / 16.0f;
            const vec3 way(std::sin(a), 0.0f, std::cos(a));
            if (physics().sphereCast(at, 0.4f, way, away + 5.0f, kLayerWorld)) continue; // with room for the camera
            from = at + way * away;
            from.y = m_land->height(from.x, from.z) + 0.05f;
            if (std::abs(from.y - r->position().y) < 0.5f) one = r.get();
        }
    }
    if (!one) return done();
    SD_INFO("the picture is of a {}", robotName(one->kind()));
    const auto face = [&](float side, float up) {
        const vec3 d = one->position() - m_sim->motor().feet();
        m_sim->setLook(std::atan2(-d.x, -d.z) + side, up);
    };
    m_sim->motor().teleport(from);
    face(0.0f, 0.0f);
    run(0.3f);
    m_sim->gadgetInput = {.select = static_cast<int>(pulse ? Gadget::PulseEmitter : Gadget::RocketMotor), .held = true};
    for (int i = 0; i < 20; ++i) {
        m_sim->gadgetInput.held = true;
        face(0.06f, pulse ? -0.45f : -0.35f);
        step();
    }
    if (m_raidShot == kInHand) return done();
    m_sim->gadgetInput.held = false;
    face(0.16f, -0.08f); // you beside it, not in front of it
    // Up to just before what the picture is of: its effects are played while it is drawn.
    const GadgetEvent::What wanted = pulse ? GadgetEvent::Pulse : GadgetEvent::Bursts;
    const float ahead = m_raidShot == kStunned ? -0.8f : m_raidShot == kSkids ? 0.6f : 0.45f;
    const float lasts = wanted == GadgetEvent::Pulse ? m_tuning.gadgets.pulseDelay : m_tuning.gadgets.motorBurns;
    for (int i = 0; i < 240; ++i) {
        step();
        const auto& things = m_sim->gadgets().things();
        if (!things.empty() && things.front().working && things.front().time >= lasts - ahead) break;
        if (!things.empty() && things.front().flying) m_sim->fx.clear();
    }
    done();
}

} // namespace wl
