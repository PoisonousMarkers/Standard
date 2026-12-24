#pragma once
// The Slip: a grey-box yard of 120 by 80 metres with a movement course, a water tank, a
// firing lane, a pen with one Drover and an arena with a mixed group. Built in code from
// boxes, 1 m to a grid square, so distances can be read off the walls.
#include "Dress.h"
#include "Rig.h"
#include "PlayerMotor.h"
#include <array>
#include <functional>
#include <map>
#include <string>

namespace wl {

// Meshes and textures for drawing. Empty in tests, where only the physics matters.
struct Art {
    std::function<MeshRef(const MeshData&)> make; // uploads a mesh; empty = nothing is drawn
    TextureRef grid;
    MeshRef cube, sphere, cylinder, cone, wheel; // wheel: the cylinder on its side, along X
    ModelRef drover, lark, picker, bulwark; // boxes stand in without them
    ModelRef locker, gantry;
    std::map<std::string, ModelRef, std::less<>> machines; // the second set, by file name: only those that are on the ground (loadMachine)
    std::array<ModelRef, kWeaponCount> guns; // by WeaponId; none: it borrows the model of gunLike()
    std::shared_ptr<struct GunArt> gunArt;  // the same taken apart, with the parts that can go on
    ModelRef player, pack;                  // the figure, and what it wears on its back
    ModelRef smallPack, bigPack, vest50, vest75, quietBoots; // the rest it can wear, on the same skeleton
    Dress dress;                                             // how the player looks: set it before loadModels
    std::array<ModelRef, kLookParts> looks;                  // and what replaces parts of the suit then: helmet, arms, legs
    std::shared_ptr<const struct FigureShapes> shapes; // the real shapes of the figure, its gear and the guns (Contact.h); none: they go through each other
    std::vector<PlateRule> playerPlates; // how the plates of its armour turn with the limbs (Rig.h)
    std::shared_ptr<class Props> props;     // small things: loot, containers, gadgets
    // What burns or is about to, painted white with the shape in the alpha (ThreatFx.h).
    TextureRef warnRing, warnClose, beam, beamGround;
    TextureRef beamMouth, beamMouthGlow; // what the Gantry's beam comes out of, and where that is alight
    void loadMachine(Renderer& r, const std::string& file); // "skua"; again does nothing
    void loadModels(Renderer& r, bool pass02); // Stage 03, or the set before it: Drover, Lark and Bulwark only
    static MeshData gridBox(const vec3& size);     // UVs in metres
    static MeshData tube(float topRadius, int sides); // 1 m tall, 1 m across at the bottom
    static MeshData tyre(int sides);                  // the same lying along X
};

enum class Area { Course, Water, Range, Pen, Arena, Heavy, Show, Locker, Count, Raid }; // Raid: not in the yard (Field.h)
const char* areaName(Area a);
const char* areaHint(Area a);

struct Spot {
    vec3 position{0.0f};
    float yaw = 0.0f;
};

struct Zone {
    vec2 min{0.0f}, max{0.0f}; // x, z
    bool contains(const vec3& p) const { return p.x >= min.x && p.x <= max.x && p.z >= min.y && p.z <= max.y; }
    vec3 clamp(const vec3& p, float inside = 0.0f) const {
        return {math::clamp(p.x, min.x + inside, max.x - inside), p.y, math::clamp(p.z, min.y + inside, max.y - inside)};
    }
    vec3 centre() const { return {(min.x + max.x) * 0.5f, 0.0f, (min.y + max.y) * 0.5f}; }
};

// Where the models stand in the show area: on these spots.
struct Stands {
    vec3 lark{15.0f, 1.0f, 53.0f}, picker{11.5f, 0.0f, 53.0f}, locker{8.0f, 0.0f, 53.0f}, drover{4.0f, 0.0f, 53.0f}, bulwark{-0.5f, 0.0f, 54.0f}, gantry{-12.0f, 0.0f, 61.0f};
    vec3 halyard{16.0f, 1.0f, 47.0f}, scupper{17.7f, 1.0f, 47.0f}, bodkin{19.1f, 1.0f, 47.0f}, player{18.5f, 0.0f, 53.0f};
};
inline constexpr Stands kStands{};

class Yard {
public:
    void build(World& world, const Art& art);

    Spot start(Area a) const;
    Area areaAt(const vec3& p) const; // the nearest one when between areas
    Footing footing(const vec3& feet) const;
    static NavMeshSettings navigation(); // how to build the navmesh for its robots
    NavMeshSettings wideNavigation() const; // and the one for the Bulwark, only on its own ground

    static constexpr float kWater = -0.05f; // height of the tank's surface
    Zone tank{{28, 12}, {56, 27}}, silt{{19, 12}, {26, 27}};
    Zone range{{-59, -39}, {30, -31}}, pen{{-52, -28}, {-22, 2}}, arena{{18, -30}, {58, 10}}, heavy{{-4, -89}, {59, -42}}, locker{{-59, -89}, {-9, -42}};
    Zone shelter{{52, -30}, {58, -24}};  // the arena's roofed corner: no Lark dives at you there
    std::vector<Zone> ledges;            // 0.6 m high, against the Pickers
    std::vector<vec3> penRoute, arenaRoute, heavyRoute, lockerRoute, pickerSpots, targetSpots, plateSpots;
    std::vector<vec3> bandageSpots; // on open ground: walk over one to take it

private:
    Entity box(const vec3& min, const vec3& max, const vec3& colour, float roughness = 0.85f);
    Entity ramp(float x0, float x1, float z0, float z1, float y0, float y1, const vec3& colour); // rises from y0 at x0 to y1 at x1
    void edge(const vec3& min, const vec3& max, const vec3& colour); // paint: drawn, not solid
    void course();
    void water();
    void lane();
    void droverPen();
    void mixedArena();
    void heavyGround();
    void showGround();
    void lockerGround(); // LockerGround.cpp
    World* m_world = nullptr;
    const Art* m_art = nullptr;
};

} // namespace wl
