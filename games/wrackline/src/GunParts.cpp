#include "GunParts.h"
#include "Props.h"

namespace wl {

void GunParts::build(World& world, const Art& art, PlayerModel& player) {
    m_world = &world;
    m_art = art.gunArt;
    if (!m_art) return;
    player.leaveGuns();
    m_made = {};
    m_any = art.cube;
    for (size_t g = 0; g < static_cast<size_t>(kYardGuns); ++g) make(g);
}

void GunParts::make(size_t gun) {
    m_made[gun] = true;
    for (auto& cut : m_drawn[gun])
        for (Entity& e : cut) {
            e = m_world->create(Transform{});
            m_world->add<NoInterpolation>(e);
            m_world->add<MeshRenderer>(e, m_any, Material{}).visible = false;
        }
}

void GunParts::setVisible(bool visible) {
    if (visible) return;
    for (size_t gun = 0; gun < m_drawn.size(); ++gun)
        for (const auto& cut : m_drawn[gun])
            for (const Entity e : cut)
                if (m_made[gun]) m_world->get<MeshRenderer>(e).visible = false;
}

vec3 GunParts::muzzle(const PlayerModel& player, const GunLoadout& loadout, int gun) {
    return player.muzzle() + mat3(player.gunFrame(gun).body) * vec3(0.0f, 0.0f, -loadout.muzzleAhead(gun));
}

void GunParts::draw(size_t gun, size_t cut, const GunPieces& pieces, const mat4& at, float opacity, bool tip) {
    for (size_t i = 0; i < kMost; ++i) {
        const Entity e = m_drawn[gun][cut][i];
        MeshRenderer& r = m_world->get<MeshRenderer>(e);
        r.visible = i < pieces.size() && opacity > 0.02f && (tip || !pieces[i].tip);
        if (!r.visible) continue;
        r.mesh = pieces[i].mesh;
        r.material = pieces[i].material;
        r.material.color.a *= opacity;
        m_world->get<Transform>(e) = Transform::fromMatrix(at);
    }
}

void GunParts::pose(const PlayerModel& player, const GunLoadout& loadout, const std::string& coming) {
    if (!m_art || !m_made[0]) return;
    for (int g = 0; g < kWeaponCount; ++g) {
        const size_t gun = static_cast<size_t>(g);
        const GunFrame& f = player.gunFrame(g);
        if (!m_made[gun]) {
            if (f.opacity <= 0.0f) continue;
            make(gun);
        }
        const GunMod* barrel = loadout.fitted(g, GunSlot::Barrel);
        if (f.change < 1.0f && f.changing == GunSlot::Barrel && partSwap(f.change).fresh) barrel = loadout.catalog().find(coming);
        draw(gun, kGunBody, m_art->guns[gun][kGunBody], f.body, f.opacity, GunArt::keepsTip(g, barrel));
        draw(gun, kGunAction, m_art->guns[gun][kGunAction], f.action, f.opacity);
        for (size_t s = 0; s < kSlotCount; ++s) {
            const GunSlot slot = static_cast<GunSlot>(s);
            const GunMod* mod = loadout.fitted(g, slot);
            mat4 at = slot == GunSlot::Magazine ? f.magazine : f.body;
            float opacity = f.opacity;
            if (f.change < 1.0f && f.changing == slot) {
                const PartSwap swap = partSwap(f.change);
                if (swap.fresh) mod = loadout.catalog().find(coming);
                at = glm::translate(mat4(1.0f), f.carried) * at;
                if (swap.away > 0.93f) opacity = 0.0f; // in the pouch
            }
            mat4 own = m_art->at(g, slot, mod);
            if (slot == GunSlot::Magazine && f.magazineSize < 0.999f) {
                if (f.magazineSize < 0.01f) opacity = 0.0f;
                own = own * glm::scale(mat4(1.0f), vec3(std::max(f.magazineSize, 0.01f)));
            }
            draw(gun, s, m_art->part(g, slot, mod), at * own, opacity);
        }
    }
}

} // namespace wl
