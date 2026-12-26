#pragma once
// The ground of a raid as the game asks for it: the grey strip (RaidGround.h) or the real Flats (FlatsLand.h).
#include "RaidGround.h"
#include <memory>
#include <optional>

namespace wl {

class HudHazard;

class RaidLand {
public:
    virtual ~RaidLand() = default;
    virtual const char* key() const = 0; // in a save
    virtual const char* about() const = 0; // "A raid on ..."
    virtual Spot start() const = 0;
    virtual RaidMap map() const = 0;
    virtual Field field() const = 0;
    virtual std::vector<Loot::Site> lootSites() const = 0;
    virtual std::vector<RaidThing> things() const = 0;
    virtual float height(float x, float z) const = 0;      // of the bare ground
    virtual std::string siteAt(const vec3& p) const = 0;   // "" on the way between two
    struct Low { std::string name; float height = 0.0f; Zone bounds; };
    virtual std::vector<Low> sites() const = 0;            // and how high each stands, for when the sea is back
    virtual std::optional<vec3> middle(const std::string& site) const = 0; // of its ground; none: there is no such site
    struct Sea { vec2 middle{0.0f}, size{0.0f}; };         // x, z
    virtual Sea sea() const = 0;
    virtual std::shared_ptr<HudHazard> hazard() const { return nullptr; } // a new one, for the display of one raid; none: the map has nothing of its own
    virtual std::string chart() const { return ""; }      // the printed map of it (Chart.h); "": there is none
    virtual bool ownObstacles() const { return false; }    // what loot stands on is in the navmesh already
};
using LandRef = std::shared_ptr<const RaidLand>;

inline constexpr const char* kGreyLand = "grey";
inline constexpr const char* kUplands = "uplands";
inline constexpr const char* kFlatsLand = "flats";
LandRef greyLand();

} // namespace wl
