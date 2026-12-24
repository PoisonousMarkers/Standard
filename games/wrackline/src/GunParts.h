#pragma once
// Draws the guns piece by piece, so a fitted part takes the place of the standard one and can be
// seen coming off and going on. Also the gun bench itself.
#include "PlayerModel.h"

namespace wl {

// A solid bench with a board of tools over it, against a wall on its -Z side.
void buildGunBench(World& world, const Art& art, const vec3& at);

class GunParts {
public:
    // Takes the guns over from the player's model, if there are models to take apart.
    void build(World& world, const Art& art, PlayerModel& player);
    // After PlayerModel::pose(). coming: the part that is being put on, if one is ("": the standard one).
    void pose(const PlayerModel& player, const GunLoadout& loadout, const std::string& coming = {});
    void setVisible(bool visible); // off: until the next pose()
    // Where the shot shows: the drawn muzzle, moved with the barrel of the gun in the hands.
    static vec3 muzzle(const PlayerModel& player, const GunLoadout& loadout, int gun);

private:
    static constexpr size_t kMost = 3; // meshes to a piece
    void make(size_t gun); // what it is drawn with, once it is first seen
    void draw(size_t gun, size_t cut, const GunPieces& pieces, const mat4& at, float opacity, bool tip = true);

    World* m_world = nullptr;
    std::shared_ptr<GunArt> m_art;
    MeshRef m_any; // a renderer wants a mesh from the start
    std::array<std::array<std::array<Entity, kMost>, kGunCuts>, kWeaponCount> m_drawn{};
    std::array<bool, kWeaponCount> m_made{}; // an Entity of zero is not the null one
};

} // namespace wl
