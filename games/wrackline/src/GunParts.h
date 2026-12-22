#pragma once
// Plain shapes for gun mods until there are models: each fitted part is a tube or a box on the gun
// that is drawn. Also the gun bench itself.
#include "PlayerModel.h"

namespace wl {

// A solid bench with a board of tools over it, against a wall on its -Z side.
void buildGunBench(World& world, const Art& art, const vec3& at);

class GunParts {
public:
    void build(World& world, const Art& art);
    // After PlayerModel::pose(). The standard barrel can't be taken off the models, so a shorter one is a collar.
    void pose(const PlayerModel& player, const GunLoadout& loadout);
    void setVisible(bool visible); // off: until the next pose()
    // Where the shot shows: the drawn muzzle, moved with the barrel of the gun in the hands.
    static vec3 muzzle(const PlayerModel& player, const GunLoadout& loadout, int gun);

private:
    World* m_world = nullptr;
    MeshRef m_tube, m_box;
    std::array<std::array<Entity, kSlotCount>, kWeaponCount> m_parts{};
};

} // namespace wl
