#pragma once
// A small grey piece of the Flats to try a raid on: seven steps down from the bank to the foot of
// the Barrage, at the seven heights of board 04, 40 m wide and 200 m long. It has the gate, three
// skips, three bell buoys and a hatch, things to pick up, and two machines that are stand-ins.
// Not the map: only the heights and which site has which exit are the design's.
#include "Raid.h"
#include "Yard.h"

namespace wl {

// Something to pick up. A stand-in for the real loot.
struct RaidLoot {
    vec3 at{0.0f};
    std::string id;
    int count = 1;
    bool pouch = false; // small enough for the dry pouch
};

struct RaidSite {
    const char* name;
    float from, to; // z, from the shore side to the sea side
    float height;
};

class RaidGround {
public:
    void build(World& world, const Art& art);

    static constexpr float kHalfWidth = 20.0f, kShore = 14.0f, kBarrage = -182.0f;
    static const std::vector<RaidSite>& sites();
    static float height(float z);              // of the ground
    static const char* siteAt(float z);        // "" on the way between two
    Spot start() const { return {{0.0f, 5.0f, -10.0f}, 0.0f}; }
    RaidMap map() const;
    std::vector<RaidLoot> loot() const;
    std::vector<std::vector<vec3>> rounds() const; // the machines' ways, one each

private:
    Entity box(const vec3& min, const vec3& max, const vec3& colour, bool solid = true);
    World* m_world = nullptr;
    const Art* m_art = nullptr;
};

} // namespace wl
