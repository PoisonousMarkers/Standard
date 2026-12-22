#include "GunParts.h"

namespace wl {

namespace {
// By slot, so a fitted part can be told from the gun and from the others.
const vec3 kColours[kSlotCount] = {color::hex(0x3f5f7a), color::hex(0xb5782c), color::hex(0x2c2f33), color::hex(0x7a4f33)};
} // namespace

void buildGunBench(World& world, const Art& art, const vec3& at) {
    const auto box = [&](const vec3& lo, const vec3& hi, const vec3& colour, bool solid) {
        const vec3 size = hi - lo;
        const Entity e = world.create(Transform{at + (lo + hi) * 0.5f, quat(1, 0, 0, 0), size});
        if (solid) {
            world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
            world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        }
        if (!art.cube) return;
        Material m;
        m.color = vec4(colour, 1.0f);
        m.roughness = 0.7f;
        world.add<MeshRenderer>(e, art.cube, m);
    };
    const vec3 wood = color::hex(0x8a5c36), steel = color::hex(0x4a5157), amber = color::hex(0xffa326);
    box({-1.1f, 0.0f, -0.35f}, {1.1f, 0.95f, 0.35f}, wood, true);
    box({-1.13f, 0.95f, -0.38f}, {1.13f, 1.0f, 0.38f}, steel, false);
    box({-1.1f, 1.25f, -0.42f}, {1.1f, 2.1f, -0.37f}, steel * 0.7f, false);
    box({-1.1f, 2.1f, -0.43f}, {1.1f, 2.18f, -0.36f}, amber, false);
    for (int i = 0; i < 5; ++i) { // tools on the board
        const float x = -0.8f + 0.4f * static_cast<float>(i);
        box({x - 0.03f, 1.4f, -0.36f}, {x + 0.03f, 1.75f + 0.05f * static_cast<float>(i % 2), -0.33f}, i % 2 ? amber * 0.6f : wood, false);
    }
}

void GunParts::build(World& world, const Art& art) {
    m_world = &world;
    if (!art.cube) return;
    for (auto& gun : m_parts)
        for (size_t s = 0; s < kSlotCount; ++s) {
            Entity& e = gun[s];
            e = world.create(Transform{});
            world.add<NoInterpolation>(e);
            Material m;
            m.color = vec4(kColours[s], 1.0f);
            m.roughness = 0.5f;
            m.metallic = s == static_cast<size_t>(GunSlot::Stock) ? 0.0f : 0.4f;
            world.add<MeshRenderer>(e, s == static_cast<size_t>(GunSlot::Barrel) ? art.cylinder : art.cube, m).visible = false;
        }
}

void GunParts::setVisible(bool visible) {
    for (const auto& gun : m_parts)
        for (const Entity e : gun)
            if (e != kNullEntity && !visible) m_world->get<MeshRenderer>(e).visible = false;
}

vec3 GunParts::muzzle(const PlayerModel& player, const GunLoadout& loadout, int gun) {
    return player.muzzle() + player.gunFrame(gun).turn * vec3(0.0f, 0.0f, -loadout.muzzleAhead(gun));
}

void GunParts::pose(const PlayerModel& player, const GunLoadout& loadout) {
    if (!m_world) return;
    for (int g = 0; g < kWeaponCount; ++g) {
        const GunFrame& f = player.gunFrame(g);
        for (size_t s = 0; s < kSlotCount; ++s) {
            const Entity e = m_parts[static_cast<size_t>(g)][s];
            if (e == kNullEntity) continue;
            const GunSlot slot = static_cast<GunSlot>(s);
            const GunMod* mod = loadout.fitted(g, slot);
            MeshRenderer& drawn = m_world->get<MeshRenderer>(e);
            drawn.visible = mod && mod->size != vec3(0.0f) && f.opacity > 0.02f;
            if (!drawn.visible) continue;
            drawn.material.color.a = f.opacity;
            Transform& t = m_world->get<Transform>(e);
            const auto on = [&](const vec3& p) { return f.at + f.turn * p; };
            t.rotation = f.turn;
            t.scale = mod->size;
            switch (slot) {
            case GunSlot::Barrel: // its front end is the new muzzle; the tube stands along Y
                t.position = on({0.0f, 0.0f, -(f.muzzle + mod->muzzle) + 0.5f * mod->size.z});
                t.rotation = f.turn * glm::angleAxis(-0.5f * math::kPi, math::kRight);
                t.scale = {mod->size.x, mod->size.z, mod->size.y};
                break;
            case GunSlot::Magazine: // comes out with the magazine
                t.position = f.magazineAt + f.magazineTurn * vec3(0.0f, g == kScupper ? 0.0f : -0.35f * mod->size.y, 0.0f);
                t.rotation = f.magazineTurn;
                break;
            case GunSlot::Sight: t.position = on(loadout.eye(g) + vec3(0.0f, 0.0f, -0.5f * mod->size.z)); break; // the eye is at its back
            default: t.position = on({0.0f, -0.04f, 0.5f * mod->size.z - 0.12f}); break; // round the shoulder end
            }
        }
    }
}

} // namespace wl
