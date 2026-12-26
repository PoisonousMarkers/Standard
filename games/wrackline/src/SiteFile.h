#pragma once
// A real place of the Flats as its file has it: assets/sites/<key>.json, written by tools/env. What the file may hold
// is in ENVIRONMENTS.md. Reading turns its own coordinates into the world's, and angles into radians: everything in a
// SiteFile is where it stands in the raid. Needs no screen.
#include "Containers.h"
#include "Raid.h"
#include "Robots.h"
#include "Yard.h"
#include <optional>
#include <string>
#include <vector>

namespace wl {

// Where the plan has the seven sites, and "flats": what stands between them.
struct SitePlan {
    const char* key;  // the name of the files
    const char* loot; // its table in loot.json
    vec3 at;          // world: its middle, on its own ground
};
const std::vector<SitePlan>& sitePlans(bool uplands = false);

struct SiteFile {
    enum class Solid { Ground, Concrete, Roof, Walk, Hull, Small, Ramp, Thin };
    struct Box {
        Solid kind = Solid::Concrete;
        vec3 lo{0.0f}, hi{0.0f};
    };
    struct Ramp {
        vec3 lo{0.0f}, hi{0.0f};    // lo.y: the underside
        bool alongX = false;        // else along z
        float from = 0.0f, to = 0.0f; // height of the top at the low and at the high end of that axis
    };
    struct Turned {
        Solid kind = Solid::Concrete;
        vec3 at{0.0f}, size{0.0f}; // at: the middle
        float yaw = 0.0f;
    };
    struct Prop {
        std::string model;
        Spot at;
    };
    struct Lamp {
        vec3 at{0.0f}, color{1.0f};
        float intensity = 6.0f, radius = 14.0f;
        bool down = false;
    };
    struct Room {
        std::string name, mood; // "dark" or "dim"
        vec3 lo{0.0f}, hi{0.0f};
    };
    struct Machine {
        std::string id;
        RobotKind kind = RobotKind::Drover;
        Spot at;
        std::vector<vec3> route; // never empty but for a Lark, which only keeps near it
    };
    struct Piece {
        std::string piece, label; // "crew_locker" as in containers.json, "copper, tools"
        Spot at;
        int tier = 1;
        bool supply = false; // it is not there in every raid
        vec3 size{0.0f};     // of its kind, and how high above `at` that hangs
        float mount = 0.0f;
    };
    struct Thing {
        std::string item;
        int count = 1;
        vec3 at{0.0f};
    };
    struct Shot {
        std::string name;
        vec3 eye{0.0f}, look{0.0f};
        float fov = 60.0f, minute = 8.0f; // degrees up and down; of a raid on Fair Tide
    };

    std::string key, name;
    vec3 at{0.0f}; // where its zero is in the world
    Zone bounds;
    Zone groundBounds; // includes the aprons beyond the site's named area
    bool ownGround = false;
    bool holdsPlaces = false; // the terrain has the ground of all other sites in it already, and runs through them
    std::vector<Box> solids;
    std::vector<Ramp> ramps;
    std::vector<Turned> turned;
    std::vector<std::string> models;
    std::vector<Prop> props;
    std::vector<Lamp> lamps;
    std::vector<Room> rooms;
    std::vector<Machine> machines;
    std::vector<Piece> loot;
    std::vector<Thing> things;
    std::vector<ExitPlace> exits;
    std::vector<Shot> shots;
    std::optional<Spot> start;

    bool land() const { return key == "flats" || key == "uplands"; } // not a site, but what is between them
    // Highest floor or trench ramp, including the apron beyond a ramp.
    std::optional<float> ground(float x, float z) const;
    const Room* roomAt(const vec3& p) const;
};

// None, with the reason, when the file as a whole is no use. One bad entry only costs itself: `complaints` says which.
// `kinds`: those of containers.json, which its loot is made of.
std::optional<SiteFile> readSite(const SitePlan& plan, const std::string& text, const std::vector<Container>& kinds, std::string* error = nullptr, std::vector<std::string>* complaints = nullptr);
// Those of assets/sites that are there, in the order of sitePlans(). What is wrong with them goes to the log.
std::vector<SiteFile> loadSites(bool uplands = false);

} // namespace wl
