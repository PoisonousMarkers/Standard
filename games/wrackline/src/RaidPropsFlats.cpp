// The ways out on the real Flats: plain stand-ins of the sizes in ENVIRONMENTS.md, until their models come. They stand
// as the site's file turns them. The skip's pylon, cable and clip are in the land's own model.
#include "RaidProps.h"

namespace wl {

namespace {
constexpr u32 kGreen = 0x4f8f6a, kBlue = 0x3f6f9a, kPaleBlue = 0x7cb0dc, kSteel = 0x5d666b, kDark = 0x2a3034;
}

void RaidProps::flatsExit(const ExitPlace& e, const Art& art, Prop& thing, Prop& ride) {
    const MeshRef cube = art.cube, ball = art.sphere, tube = art.cylinder;
    const quat turn = glm::angleAxis(e.yaw, math::kUp);
    const auto stand = [&](const vec3& at, const vec3& size, u32 colour) { // a fixed piece you can bump into
        Prop p = prop({0.0f, 0.0f, 0.0f});
        piece(p, cube, at, size, colour);
        m_world->setTransformImmediate(p.root, Transform{e.at, turn});
        const Entity s = m_world->create(Transform{e.at + turn * at, turn});
        m_world->add<RigidBody>(s, RigidBody::fixed(kLayerWorld));
        m_world->add<CollisionShape>(s, CollisionShape::box(size * 0.5f));
    };
    switch (e.kind) {
    case ExitKind::Gate: {
        for (const float side : {-1.0f, 1.0f}) stand({side * 2.35f, 2.1f, 0.0f}, {0.7f, 4.2f, 1.0f}, kGreen);
        stand({0.0f, 4.6f, 0.0f}, {5.4f, 0.8f, 1.0f}, kGreen);
        Prop lamp = prop({});
        for (const float side : {-1.0f, 1.0f}) m_gateLamp.pieces.push_back(piece(lamp, cube, {0.0f, 4.6f, side * 0.55f}, {2.4f, 0.3f, 0.1f}, 0xffffff, true));
        m_world->setTransformImmediate(lamp.root, Transform{e.at, turn});
        break;
    }
    case ExitKind::Skip:
        stand({0.0f, 0.75f, 0.0f}, {0.35f, 1.5f, 0.35f}, kBlue); // to call it
        if (e.winch) stand(glm::inverse(turn) * (*e.winch - e.at) + vec3(0.0f, 0.6f, 0.0f), {1.6f, 1.2f, 1.0f}, kSteel);
        ride = prop(e.board);
        piece(ride, cube, {0.0f, 0.06f, 0.0f}, {2.2f, 0.12f, 2.2f}, kPaleBlue);
        for (const float x : {-1.0f, 1.0f})
            for (const float z : {-1.0f, 1.0f}) piece(ride, cube, {x, 1.23f, z}, {0.1f, 2.22f, 0.1f}, kBlue);
        piece(ride, cube, {0.0f, 2.4f, 0.0f}, {2.3f, 0.12f, 2.3f}, kPaleBlue);
        piece(ride, ball, {0.0f, 2.6f, 0.0f}, vec3(0.35f), 0xffa326, true);
        piece(ride, cube, {}, vec3(1.0f), kDark); // the rod: place() makes it as long as it has to be
        break;
    case ExitKind::Boat:
        thing = prop(e.at);
        piece(thing, tube, {0.0f, 0.15f, 0.0f}, {1.2f, 0.7f, 1.2f}, 0xc8452f);
        piece(thing, art.cone, {0.0f, 1.2f, 0.0f}, {0.9f, 1.4f, 0.9f}, 0xe07a4a);
        piece(thing, ball, {0.0f, 1.95f, 0.0f}, vec3(0.42f), 0xe3b23c); // the bell
        piece(thing, cube, {0.0f, 2.35f, 0.0f}, {0.16f, 0.4f, 0.16f}, 0xfff0a0, true);
        ride = prop(e.board);
        piece(ride, cube, {0.0f, 0.05f, 0.0f}, {2.2f, 0.3f, 5.0f}, 0x7a4a32);
        for (const float x : {-1.1f, 1.1f}) piece(ride, cube, {x, 0.35f, 0.0f}, {0.12f, 0.5f, 5.0f}, 0xb5583a);
        for (const float z : {-2.5f, 2.5f}) piece(ride, cube, {0.0f, 0.35f, z}, {2.32f, 0.5f, 0.12f}, 0xb5583a);
        piece(ride, cube, {0.0f, 1.7f, 1.9f}, {0.12f, 3.0f, 0.12f}, kSteel);
        piece(ride, ball, {0.0f, 3.3f, 1.9f}, vec3(0.35f), 0xffa326, true);
        break;
    case ExitKind::Hatch: {
        Prop hatch = prop({});
        piece(hatch, cube, {0.0f, 0.06f, 0.0f}, {2.4f, 0.12f, 2.4f}, 0x6b4f8c);
        piece(hatch, tube, {0.0f, 0.17f, 0.0f}, {1.5f, 0.12f, 1.5f}, 0xa98bd0);
        piece(hatch, cube, {0.0f, 0.28f, 0.0f}, {0.8f, 0.1f, 0.12f}, kDark);
        piece(hatch, cube, {1.6f, 1.5f, 0.0f}, {0.1f, 3.0f, 0.1f}, 0x6b4f8c);
        piece(hatch, cube, {1.6f, 3.1f, 0.0f}, vec3(0.3f), 0xc9a6ff, true);
        m_world->setTransformImmediate(hatch.root, Transform{e.at, turn});
        break;
    }
    }
}

} // namespace wl
