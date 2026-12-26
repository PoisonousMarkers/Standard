// Moving parts only. The baked portals, mast guides and stops are in uplands_exits.py.
#include "RaidProps.h"

namespace wl {
namespace {
constexpr u32 kIron = 0x323d3f, kEdge = 0x76837e, kBlue = 0x426989, kWear = 0xb3afa1;
}

void RaidProps::buildExtraction(ExitKind kind, const Art& art, Prop& control, Prop& ride) {
    control = prop({});
    const auto bar = [&](Prop& p, vec3 at, vec3 size, u32 colour) { return piece(p, art.cube, at, size, colour); };
    if (kind == ExitKind::Breach) {
        for (int i = -6; i <= 6; ++i)
            bar(control, {0.15f * i, 0.825f, 0}, {0.045f, 1.65f, 0.068f}, kIron);
        for (float h : {0.06f, 0.48f, 1.56f}) {
            bar(control, {0, h, 0}, {1.88f, 0.095f, 0.102f}, h == 0.48f ? kBlue : kEdge);
            for (float x : {-0.85f, 0.85f}) bar(control, {x, h, -0.055f}, vec3(0.036f), kWear);
        }
        for (float x : {-0.40f, 0.40f}) bar(control, {x, 0.48f, -0.115f}, {0.053f, 0.066f, 0.15f}, kEdge);
        const Entity handle = piece(control, art.cylinder, {0, 0.48f, -0.18f}, {0.066f, 0.84f, 0.066f}, kWear);
        m_world->get<Transform>(handle).rotation = glm::angleAxis(0.5f * math::kPi, vec3(0, 0, 1));
        return;
    }
    piece(control, art.cylinder, {}, {0.26f, 0.14f, 0.26f}, 0x8cbce2, true);
    ride = prop({});
    bar(ride, {0, 0.065f, 0}, {2.16f, 0.13f, 1.90f}, kIron);
    bar(ride, {0, 0.145f, 0}, {2.12f, 0.030f, 1.88f}, kEdge);
    for (float z : {-0.90f, 0.90f}) bar(ride, {0, 0.147f, z}, {1.88f, 0.03f, 0.065f}, kWear);
    for (float x : {-0.97f, 0.97f}) {
        for (float z : {-0.87f, 0.87f}) bar(ride, {x, 0.72f, z}, {0.065f, 1.18f, 0.065f}, kEdge);
        for (float y : {0.28f, 0.76f, 1.30f}) bar(ride, {x, y, 0}, {0.068f, 0.065f, 1.82f}, y == 1.30f ? kWear : kIron);
        bar(ride, {x, 0.95f, 0}, {0.15f, 1.70f, 0.17f}, kBlue);
        for (float y : {0.32f, 1.55f}) bar(ride, {x, y, 0}, {0.36f, 0.19f, 0.24f}, kIron);
        piece(ride, art.cylinder, {x, 1.85f, 0}, {0.13f, 0.22f, 0.13f}, kEdge);
        const Entity cable = piece(ride, art.cylinder, {}, vec3(1), kIron);
        ride.named.emplace_back(x < 0 ? "left" : "right", cable);
    }
    for (float y : {1.08f, 1.74f}) bar(ride, {-0.725f, y, -0.60f}, {0.52f, 0.055f, 0.055f}, kIron);
    bar(ride, {-0.97f, 1.50f, -0.60f}, {0.065f, 0.50f, 0.065f}, kIron);
    piece(ride, art.cylinder, {-0.48f, 1.41f, -0.60f}, {0.057f, 0.68f, 0.057f}, kWear);
}

void RaidProps::moveExtraction(size_t i, const ExitPlace& place, const Raid* raid, ExitMotion motion, bool jump) {
    if (place.kind == ExitKind::Breach) {
        put(m_exitProps[i], place.at + math::kUp * (1.54f * motion.grille()), true, jump, place.yaw);
        return;
    }
    put(m_exitProps[i], place.at + math::kUp * (1.24f - 0.05f * motion.hoistPress()), true, jump);
    if (!motion.film && !motion.leaving()) {
        motion.until = ExitMotion::approach;
        if (raid) {
            const auto& exit = raid->exit(i);
            if (exit.state == Raid::ExitState::Coming) motion.until = static_cast<float>(exit.comes - raid->seconds());
            if (exit.state == Raid::ExitState::Here) {
                motion.until = 0;
                m_goes[i] = exit.goes;
            }
            if (exit.state == Raid::ExitState::Idle) m_goes[i] = -10.0;
            if (exit.state == Raid::ExitState::Used && !jump && m_goes[i] > 0)
                motion.left = 0.94f + static_cast<float>(raid->seconds() - m_goes[i]);
        }
    }
    const float h = motion.hoistHeight(), length = 12.20f - h - 1.90f;
    Prop& ride = m_rides[i];
    put(ride, place.board + math::kUp * h, true, jump);
    for (float x : {-0.97f, 0.97f})
        move(ride, x < 0 ? "left" : "right", quat(1, 0, 0, 0), {x, 1.90f + 0.5f * length, 0}, {0.036f, length, 0.036f});
}
} // namespace wl
