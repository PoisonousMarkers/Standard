// Staged moments of found things put to use: --raid-shot 80 to 86. They are played by the real rules up to there.
#include "RaidScene.h"
#include <algorithm>
#include <array>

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

    // In front of a machine: near a Picker and its neighbours for the pulse, near a Drover for the motor.
    const bool pulse = m_raidShot == kPulse || m_raidShot == kStunned;
    const RobotKind kind = pulse ? RobotKind::Picker : RobotKind::Drover;
    const auto& robots = m_sim->robots();
    const auto one = std::find_if(robots.begin(), robots.end(), [&](const auto& r) { return r->kind() == kind; });
    if (one == robots.end()) return done();
    const float away = pulse ? 7.0f : 10.0f;
    const auto face = [&](float up) {
        const vec3 d = (*one)->position() - m_sim->motor().feet();
        m_sim->setLook(std::atan2(-d.x, -d.z), up);
    };
    const vec3 to = (*one)->position();
    m_sim->motor().teleport({to.x + 1.0f, m_land->height(to.x + 1.0f, to.z + away) + 0.05f, to.z + away});
    face(0.0f);
    run(0.3f);
    m_sim->gadgetInput = {.select = static_cast<int>(pulse ? Gadget::PulseEmitter : Gadget::RocketMotor), .held = true};
    for (int i = 0; i < 20; ++i) {
        m_sim->gadgetInput.held = true;
        face(pulse ? 0.02f : -0.02f);
        step();
    }
    if (m_raidShot == kInHand) return done();
    m_sim->gadgetInput.held = false;
    // Up to just before what the picture is of: its effects are played while it is drawn.
    const GadgetEvent::What wanted = pulse ? GadgetEvent::Pulse : GadgetEvent::Bursts;
    const float ahead = m_raidShot == kStunned ? -0.8f : m_raidShot == kSkids ? 0.35f : 0.1f;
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
