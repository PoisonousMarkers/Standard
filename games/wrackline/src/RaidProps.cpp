#include "RaidProps.h"
#include "RaidGround.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kCable = 14.0f; // height of the skips' cable on the grey ground
constexpr float kCableOver = 15.0f; // on the Flats: over the place where you board
constexpr u32 kAmberPaint = 0xffa326, kSteel = 0x5d666b, kDark = 0x2a3034, kGold = 0xe3b23c;
} // namespace

RaidProps::Prop RaidProps::prop(const vec3& at) { return {m_world->create(Transform{at}), {}}; }

Entity RaidProps::piece(Prop& p, const MeshRef& mesh, const vec3& at, const vec3& size, u32 colour, bool lit) {
    const Entity e = m_world->create(Transform{at, quat(1, 0, 0, 0), size});
    m_world->setParent(e, p.root, false);
    Material m;
    m.color = color::hex(colour, 1.0f);
    m.roughness = 0.7f;
    m.unlit = lit;
    m.castShadows = !lit;
    m_world->add<MeshRenderer>(e, mesh, m);
    p.pieces.push_back(e);
    return e;
}

void RaidProps::solid(const vec3& at, const vec3& size) {
    const Entity e = m_world->create(Transform{at});
    m_world->add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    m_world->add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
}

void RaidProps::put(Prop& p, const vec3& at, bool visible, bool jump, float yaw) {
    const Transform to{at, glm::angleAxis(yaw, math::kUp)};
    if (jump) m_world->setTransformImmediate(p.root, to);
    else m_world->get<Transform>(p.root) = to;
    for (const Entity e : p.pieces) m_world->get<MeshRenderer>(e).visible = visible;
}

void RaidProps::build(World& world, const Art& art, const RaidMap& map, const RaidRules& rules, const RaidLand& land) {
    m_world = &world;
    m_map = map;
    m_flats = land.key() == std::string(kFlatsLand);
    const RaidLand::Sea wide = land.sea();
    m_low = rules.tide.start;
    const MeshRef cube = art.cube, ball = art.sphere, tube = art.cylinder;
    constexpr float w = RaidGround::kHalfWidth, shore = RaidGround::kShore, barrage = RaidGround::kBarrage;

    m_water = m_world->create(Transform{{wide.middle.x, m_low, wide.middle.y}}, "Sea");
    WaterVolume sea;
    sea.size = wide.size;
    sea.depth = 20.0f;
    sea.waveHeight = 0.07f;
    sea.waveLength = 5.0f;
    sea.detail = 0.7f;
    sea.ripples = sea.buoyancy = sea.absorbFluid = false;
    sea.look.color = vec3(0.10f, 0.13f, 0.10f); // murky: you see less than a metre down
    sea.look.tintDistance = 0.7f;
    sea.look.opacity = 0.2f;
    sea.look.roughness = 0.14f;
    sea.look.foam = 0.0f;
    m_world->add<WaterVolume>(m_water, sea);

    if (!m_flats) { // there it is in the land's model
        Prop cable = prop({RaidGround::kSkips, kCable, 0.5f * (shore + barrage)});
        piece(cable, cube, {}, {0.08f, 0.08f, shore - barrage}, kDark);
    }

    for (const ExitPlace& e : map.exits) {
        Prop thing, ride;
        if (m_flats) flatsExit(e, art, thing, ride);
        else switch (e.kind) {
        case ExitKind::Gate: {
            // An arch on the left wall; you leave over the plate in front of it.
            Prop arch = prop({-w, e.at.y, e.at.z});
            piece(arch, cube, {0.05f, 2.1f, 0.0f}, {0.1f, 4.2f, 4.0f}, 0x1d2326);
            for (const float side : {-1.0f, 1.0f}) {
                piece(arch, cube, {0.5f, 2.1f, side * 2.35f}, {1.0f, 4.2f, 0.7f}, 0x4f8f6a);
                solid(vec3(-w, e.at.y, e.at.z) + vec3(0.5f, 2.1f, side * 2.35f), {1.0f, 4.2f, 0.7f});
            }
            piece(arch, cube, {0.5f, 4.6f, 0.0f}, {1.0f, 0.8f, 5.4f}, 0x4f8f6a);
            piece(arch, cube, {e.at.x + w, 0.01f, 0.0f}, {2.0f * e.half.x, 0.03f, 2.0f * e.half.y}, 0x6fae88);
            m_gateLamp = prop({-w + 1.05f, e.at.y + 4.6f, e.at.z});
            piece(m_gateLamp, cube, {}, {0.1f, 0.3f, 2.4f}, 0xffffff, true);
            break;
        }
        case ExitKind::Skip: {
            // A mast with an arm over the place where the car stops, and the post with the call button.
            Prop pylon = prop({0.0f, 0.0f, 0.0f});
            const float high = kCable - e.board.y;
            const vec3 foot = e.board + vec3(3.4f, 0.5f * high, 0.0f);
            piece(pylon, cube, foot, {0.6f, high, 0.6f}, 0x3f6f9a);
            solid(foot, {0.6f, high, 0.6f});
            piece(pylon, cube, {e.board.x + 1.6f, kCable - 0.2f, e.board.z}, {4.2f, 0.4f, 0.4f}, 0x3f6f9a);
            piece(pylon, cube, e.at + vec3(0.0f, 0.65f, 0.0f), {0.35f, 1.3f, 0.35f}, 0x3f6f9a);
            solid(e.at + vec3(0.0f, 0.65f, 0.0f), {0.35f, 1.3f, 0.35f});
            piece(pylon, cube, e.at + vec3(0.0f, 1.4f, 0.0f), {0.3f, 0.2f, 0.3f}, 0x7cc4ff, true);
            // The car: something to stand on, four posts and a roof on a rod.
            ride = prop(e.board);
            piece(ride, cube, {0.0f, 0.06f, 0.0f}, {2.2f, 0.12f, 2.2f}, 0x7cb0dc);
            for (const float x : {-1.0f, 1.0f})
                for (const float z : {-1.0f, 1.0f}) piece(ride, cube, {x, 1.2f, z}, {0.1f, 2.3f, 0.1f}, 0x3f6f9a);
            piece(ride, cube, {0.0f, 2.4f, 0.0f}, {2.3f, 0.12f, 2.3f}, 0x7cb0dc);
            piece(ride, ball, {0.0f, 2.6f, 0.0f}, vec3(0.35f), kAmberPaint, true);
            piece(ride, cube, {}, vec3(1.0f), kDark); // the rod: its length is set in placeProps()
            break;
        }
        case ExitKind::Boat: {
            thing = prop(e.at);
            piece(thing, tube, {0.0f, 0.15f, 0.0f}, {1.2f, 0.7f, 1.2f}, 0xc8452f);
            piece(thing, art.cone, {0.0f, 1.2f, 0.0f}, {0.9f, 1.4f, 0.9f}, 0xe07a4a);
            piece(thing, ball, {0.0f, 1.95f, 0.0f}, vec3(0.42f), kGold);          // the bell
            piece(thing, cube, {0.0f, 2.35f, 0.0f}, {0.16f, 0.4f, 0.16f}, 0xfff0a0, true);
            ride = prop(e.board);
            piece(ride, cube, {0.0f, 0.05f, 0.0f}, {2.2f, 0.3f, 5.0f}, 0x7a4a32);
            for (const float x : {-1.1f, 1.1f}) piece(ride, cube, {x, 0.35f, 0.0f}, {0.12f, 0.5f, 5.0f}, 0xb5583a);
            for (const float z : {-2.5f, 2.5f}) piece(ride, cube, {0.0f, 0.35f, z}, {2.3f, 0.5f, 0.12f}, 0xb5583a);
            piece(ride, cube, {0.0f, 1.7f, 1.9f}, {0.12f, 3.0f, 0.12f}, kSteel);
            piece(ride, ball, {0.0f, 3.3f, 1.9f}, vec3(0.35f), kAmberPaint, true);
            break;
        }
        case ExitKind::Hatch: {
            Prop hatch = prop(e.at);
            piece(hatch, cube, {0.0f, 0.06f, 0.0f}, {2.4f, 0.12f, 2.4f}, 0x6b4f8c);
            piece(hatch, tube, {0.0f, 0.17f, 0.0f}, {1.5f, 0.12f, 1.5f}, 0xa98bd0);
            piece(hatch, cube, {0.0f, 0.28f, 0.0f}, {0.8f, 0.1f, 0.12f}, kDark);
            piece(hatch, cube, {1.6f, 1.5f, 0.0f}, {0.1f, 3.0f, 0.1f}, 0x6b4f8c);
            piece(hatch, cube, {1.6f, 3.1f, 0.0f}, {0.3f, 0.3f, 0.3f}, 0xc9a6ff, true);
            break;
        }
        }
        m_exitProps.push_back(std::move(thing));
        m_rides.push_back(std::move(ride));
    }

    // Tall enough to be seen from anywhere on the ground.
    m_packProp = prop({});
    piece(m_packProp, cube, {0.0f, 0.3f, 0.0f}, {0.75f, 0.6f, 0.5f}, 0x8a5a2c);
    piece(m_packProp, cube, {0.0f, 6.0f, 0.0f}, {0.12f, 12.0f, 0.12f}, kAmberPaint, true);

}

void RaidProps::place(const Raid* raid, bool jump) {
    const auto paint = [&](Entity e, u32 colour) { m_world->get<MeshRenderer>(e).material.color = color::hex(colour, 1.0f); };
    Transform sea = m_world->get<Transform>(m_water);
    sea.position.y = raid ? raid->water() : m_low;
    if (jump) m_world->setTransformImmediate(m_water, sea);
    else m_world->get<Transform>(m_water) = sea;

    for (size_t i = 0; i < m_exitProps.size(); ++i) {
        const ExitPlace& place = raid ? raid->place(i) : m_map.exits[i];
        if (place.kind == ExitKind::Gate)
            for (const Entity e : m_gateLamp.pieces) paint(e, !raid || raid->open(i) ? 0x9dffb8 : 0xff5a4a);
        const auto afloat = [&](const vec3& at) { return vec3(at.x, std::max(at.y, sea.position.y), at.z); };
        if (m_exitProps[i].root != kNullEntity) put(m_exitProps[i], afloat(place.at), true, jump, place.yaw);
        if (m_rides[i].root == kNullEntity) continue;
        const vec3 at = afloat(place.board);
        const bool here = raid && raid->exit(i).state == Raid::ExitState::Here;
        put(m_rides[i], at, here, jump, place.yaw);
        if (place.kind == ExitKind::Skip) {
            const float rod = (m_flats ? place.board.y + kCableOver : kCable) - at.y - 2.4f;
            m_world->setTransformImmediate(m_rides[i].pieces.back(), Transform{{0.0f, 2.4f + 0.5f * rod, 0.0f}, quat(1, 0, 0, 0), {0.08f, rod, 0.08f}});
        }
    }
    const bool lost = raid && raid->lostPack();
    put(m_packProp, lost ? raid->lostPack()->at : vec3(0.0f), lost, jump);
}

bool RaidProps::rideThere(size_t exit) const { return m_rides[exit].root != kNullEntity && m_world->get<MeshRenderer>(m_rides[exit].pieces[0]).visible; }
bool RaidProps::packThere() const { return m_world->get<MeshRenderer>(m_packProp.pieces[0]).visible; }
float RaidProps::sea() const { return m_world->get<Transform>(m_water).position.y; }

} // namespace wl
