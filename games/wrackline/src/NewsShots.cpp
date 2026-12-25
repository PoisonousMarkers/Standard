// Staged moments of what happens in a raid (Happenings.h): --flats --raid-shot 70 to 79. They are played by the real rules
// up to there. --deal N looks for a fitting one from the raid of that number on.
#include "RaidScene.h"

namespace wl {

namespace {
constexpr int kConvoy = 70, kHangs = 71, kFalls = 72, kDown = 73, kSquall = 74, kFog = 75, kFlight = 76, kCar = 77, kMap = 78, kWreck = 79;
constexpr double kLow = 300.0; // the sea has gone out

HapKind kindOf(int shot) {
    switch (shot) {
    case kHangs: case kFalls: case kDown: return HapKind::Load;
    case kSquall: return HapKind::Squall;
    case kFog: return HapKind::FogBank;
    case kFlight: return HapKind::Flight;
    case kCar: return HapKind::TestCar;
    default: return HapKind::Convoy;
    }
}
} // namespace

void RaidScene::stageNews() {
    const HapKind kind = kindOf(m_raidShot);
    m_profile.raids = 2;
    // Only that, soon after the sea has gone; on the map all that raid has.
    const std::optional<RaidDeal> today = dealt([&](RaidDeal& d) {
        if (m_raidShot == kMap) return d.happenings.size() >= 3 && std::any_of(d.happenings.begin(), d.happenings.end(), [](const Happening& h) { return h.kind == HapKind::Convoy; });
        std::erase_if(d.happenings, [&](const Happening& h) { return h.kind != kind; });
        if (d.happenings.empty()) return false;
        Happening& h = d.happenings.front();
        if (kind == HapKind::Convoy && h.file[h.file.size() / 2].kind != RobotKind::Bulwark) return false;
        const double lasts = h.to - h.from;
        h.told = kLow + 5.0, h.from = kLow + 40.0, h.to = h.from + lasts;
        return true;
    });
    if (!today) {
        SD_WARN("no raid is dealt that this picture could show");
        return openStart();
    }
    m_game->begin(m_profile, RaidGame::Kit::Free, 1u, &*today);
    buildProps();
    started();

    constexpr float dt = 1.0f / 60.0f;
    const auto run = [&](float seconds) {
        for (float t = 0.0f; t < seconds; t += dt) {
            m_game->step(m_input, {false, true, false}, dt);
            physics().step(dt);
            lootEvents();
        }
    };
    const auto on = [&](float x, float z) { return vec3(x, m_land->height(x, z) + 0.05f, z); };
    const auto stand = [&](const vec3& at, const vec3& look) {
        m_sim->motor().teleport(at);
        const vec3 d = look - (at + vec3(0.0f, 1.6f, 0.0f));
        m_sim->setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
        run(0.4f);
    };
    const auto until = [&](double seconds) { m_game->skipAhead(static_cast<float>(seconds - m_game->raid()->seconds())); };
    const Happening& h = today->happenings.front();

    switch (m_raidShot) {
    case kConvoy:
    case kWreck: {
        until(h.from + 0.5);
        run(28.0f);
        const Robot* r = m_sim->robot(m_game->happenings().hauler());
        if (!r) break;
        vec3 ahead;
        (void)alongWay(h.way, 75.0f, &ahead);
        const vec3 side(-ahead.z, 0.0f, ahead.x);
        const vec3 at = r->position() - ahead * 11.0f + side * 9.0f; // from behind, where the load is
        if (m_raidShot == kWreck) {
            Robot& hauler = *m_sim->robot(r->id());
            for (int i = 0; i < 400 && !hauler.dead(); ++i) hauler.hit(m_sim->context(), kNullEntity, 0, 1000.0f, 1.0f, hauler.position() + vec3(0, 0.6f, 0), side);
            run(6.0f);
        }
        stand(on(at.x, at.z), r->position() - ahead * 1.0f + side * -1.0f + vec3(0.0f, 1.0f, 0.0f));
        break;
    }
    case kHangs:
    case kFalls:
    case kDown: {
        const vec3 f = h.way.front(), at = on(f.x + 15.0f, f.z + 9.0f);
        until(m_raidShot == kHangs ? h.from - 20.0 : h.from - 1.0);
        stand(at, m_raidShot == kDown ? f + vec3(0.0f, 0.8f, 0.0f) : glm::mix(f, h.way.back(), 0.5f));
        if (m_raidShot == kFalls)
            while (m_game->happenings().falling() && m_game->happenings().falling()->share < 0.35f) run(dt);
        if (m_raidShot == kDown) run(2.8f);
        break;
    }
    case kSquall:
    case kFog:
        until(0.5 * (h.from + h.to));
        stand(on(-20.0f, -330.0f), {-60.0f, 4.0f, -200.0f});
        break;
    case kFlight: {
        until(h.from + 0.5);
        run(20.0f);
        const auto file = m_game->happenings().news(*m_sim, m_game->raid()->seconds());
        const vec3 at = !file.empty() && file.front().at ? *file.front().at : h.way.front();
        vec3 ahead;
        (void)alongWay(h.way, 100.0f, &ahead);
        const vec3 p = at + ahead * 26.0f + vec3(-ahead.z, 0.0f, ahead.x) * 10.0f;
        stand(on(p.x, p.z), at);
        break;
    }
    case kCar: {
        until(h.from + 14.0);
        for (const ExitPlace& e : m_game->map().exits)
            if (e.name == h.site) stand(on(e.board.x + 9.0f, e.board.z + 7.0f), e.board + vec3(0.0f, 2.0f, 0.0f));
        break;
    }
    default: { // the map while the convoy is on its way
        const auto c = std::find_if(today->happenings.begin(), today->happenings.end(), [](const Happening& x) { return x.kind == HapKind::Convoy; });
        until(c->from + 0.5);
        run(20.0f);
        placeProps(true);
        m_shown.clear();
        openChart(true);
        return;
    }
    }
    placeProps(true);
    m_shown.clear();
}

} // namespace wl
