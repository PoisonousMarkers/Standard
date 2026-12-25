#pragma once
// A grey piece of the Flats to raid: seven sites, one below the other from the bank to the foot of
// the Barrage, at the seven heights of board 04. 90 m wide and 442 m long, built in code from boxes.
// The sites run across the left and the middle. Along the right wall runs an embankment, a few
// metres over each site, with a ramp up from each: the machines' way out when the tide comes, and
// yours. It has the gate, three skips, three bell buoys and a hatch.
// Not the map: only the heights, the names and which site has which exit are the design's.
//
// Looking to the sea is -Z; left is -X, right is +X.
#include "Field.h"
#include "Loot.h"
#include "Raid.h"

namespace wl {

// Something to pick up. A stand-in for the real loot.
struct RaidLoot {
    vec3 at{0.0f};
    std::string id;
    int count = 1;
    bool pouch = false; // small enough for the dry pouch
};

// Something that lies there in every raid; `item` is in items.json.
struct RaidThing {
    std::string item;
    int count = 1;
    vec3 at{0.0f}; // on the ground, or on what stands there
};

struct RaidSite {
    const char* name;
    float from, to; // z, from the shore side to the sea side
    float height;
    float middle() const { return 0.5f * (from + to); }
};

class RaidGround {
public:
    void build(World& world, const Art& art);

    static constexpr float kHalfWidth = 45.0f, kShore = 28.0f, kBarrage = -414.0f;
    static constexpr float kEmbankment = 36.0f; // x: right of this is the embankment
    static constexpr float kSkips = 20.0f;      // x of the skips, and of the cable over them
    // Water over all of it: middle (x, z), and the sides of a rectangle and of a square.
    static constexpr vec2 kSeaMiddle{0.0f, 0.5f * (kShore + kBarrage)}, kSeaSize{2.0f * kHalfWidth, kShore - kBarrage};
    static constexpr float kSeaSquare = 480.0f;

    static const std::vector<RaidSite>& sites();
    static float height(float z);          // of the sites and the slopes between them
    static float height(float x, float z); // the same with the embankment; nothing that stands on them
    static const char* siteAt(float z);    // "" on the way between two
    Spot start() const { return {{0.0f, 5.0f, -10.0f}, 0.0f}; }
    RaidMap map() const;

    // For the simulation.
    Field field() const;
    std::vector<Loot::Site> lootSites() const; // for Loot::start(); the places are in loot.json, "raid_..."
    std::vector<RaidThing> things() const;     // the hatch key and a few more

    // For the stand-ins of RaidSim only.
    std::vector<RaidLoot> loot() const;
    std::vector<std::vector<vec3>> rounds() const; // the machines' ways, one each

private:
    // A way in: which side (Shore, Tide, Left or Right), where its middle is along it, and how wide.
    struct Door {
        enum Side { Shore, Tide, Left, Right } side;
        float at, width;
    };
    Entity box(const vec3& min, const vec3& max, const vec3& colour);
    void block(const vec4& at, float height, const vec3& colour, float up = 0.0f); // at: x0, z0, x1, z1; stands `up` over the ground
    void slope(float x0, float x1, const vec2& a, const vec2& b, float thick, const vec3& colour); // a, b: z and height, a nearer the shore
    void hall(const vec4& at, float height, const vec3& colour, const std::vector<Door>& doors, float top = 0.3f); // walls and a roof
    void land();
    void causeway();
    void lightship();
    void pumphouse();
    void ponds();
    void cableHalls();
    void keelyard();
    void outfall();
    World* m_world = nullptr;
    const Art* m_art = nullptr;
};

} // namespace wl
