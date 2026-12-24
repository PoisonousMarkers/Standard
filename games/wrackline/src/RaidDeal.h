#pragma once
// What is different in this raid: which machines are out and on which rounds, how rich each site is, where loose things
// and the hatch keys lie, which ways out there are, and what happens on the way. All of it is dealt once, from one seed,
// before you go out, and is plain data from then on: the same seed gives the same raid, a saved raid keeps its own deal
// whatever becomes of the files, and the page in High Staithe reads the same deal as the raid itself.
//
// Nothing stands at a random place. People have put more rounds, places and ways out on the ground than one raid needs
// (assets/data/deal_<ground>.json, and what the sites' own files have), and the deal picks from them. It keeps to a fixed
// sum of danger and of cases: one site is crowded and rich, some are quiet, and none of it is a surprise, because it is
// said before you go.
//
//   const auto pool = DealPool::load(*land);                 // none: this ground is the same every time
//   const RaidDeal deal = dealRaid(*land, *pool, {.seed = seed, .game = game, .number = 4, .length = 1500});
//   const LandRef today = dealtLand(land, deal);             // the ground of this raid, for everybody who asks
#include "RaidLand.h"
#include "Happenings.h"
#include <map>

namespace wl {

enum class Crowd { Quiet, Usual, Busy };
const char* crowdName(Crowd c);

struct RaidDeal {
    u32 seed = 0;
    std::string ground;              // RaidLand::key()
    std::map<std::string, Crowd> crowds; // by the site's name
    std::vector<Post> posts;
    std::vector<ExitPlace> exits;    // one that is out of order is there too
    std::vector<RaidThing> things;
    std::vector<Happening> happenings; // in the order they come
    std::vector<std::string> word;   // what High Staithe has heard, a line each

    Crowd crowdAt(const std::string& site) const;
    Json save() const;
    static bool load(const Json& j, RaidDeal& out); // false, and `out` as it was: it can't be read
};

// What a deal picks from, besides what the ground has of its own. Everything in the world's coordinates.
struct DealPool {
    struct Round { // a machine more, or another way for one: it counts as one of the site's
        std::string site; // its name, "" between two sites
        Post post;
        bool stays = false; // it is there in every raid
    };
    std::vector<Round> rounds;            // the ground's own first
    std::map<RobotKind, float> danger;    // of one machine
    std::vector<RaidThing> things;        // where the ground has them; the item is what lies there when nothing is dealt
    std::vector<std::string> shuffled;    // the items that change places
    struct Spot3 { std::string site; vec3 at{0.0f}; };
    std::vector<Spot3> places;            // more for loose things
    std::map<std::string, std::vector<vec3>> keys; // by the hatch's name: where its key can lie
    std::vector<ExitPlace> exits;         // the ground's own first
    std::vector<std::vector<std::string>> boats; // of each of these groups one buoy is there
    int hatches = 2;                      // that many of them are open
    struct Road {
        std::string from, to;             // sites
        std::vector<vec3> way;
        std::vector<Post> file;           // who drives there, the first in front; `at` is where it comes from
    };
    std::vector<Road> roads;
    struct Fall { std::string near; vec3 at{0.0f}; float yaw = 0.0f, rope = 0.0f; }; // rope: how high it hangs, as the ground's heights
    std::vector<Fall> falls;              // under the ropeways
    struct Flight { std::string to; std::vector<vec3> way; };
    std::vector<Flight> flights;
    std::vector<std::string> neverBusy;   // sites
    // The second set of machines (Machine.h): from this raid on, one of each of these groups takes over the post of a
    // machine of the first set that suits it (Roster.h). No groups: none of them come.
    int visitorsFrom = 2;
    std::vector<std::vector<RobotKind>> visitors;

    static std::optional<DealPool> load(const RaidLand& land, std::string* error = nullptr); // none, without an error: there is no file
    static std::optional<DealPool> read(const RaidLand& land, const std::string& text, std::string* error);
    float weight(RobotKind k) const;
    float weight(const std::vector<Post>& posts) const;
};

struct DealAsk {
    u32 seed = 1;         // of the raid
    u64 game = 0;         // of the whole game, so that two raids in a row are not alike
    int number = 1;       // which raid of it. The first is a plain one
    double length = 1500; // seconds, on its difficulty
};
RaidDeal dealRaid(const RaidLand& land, const DealPool& pool, const DealAsk& ask);

// The ground as it is in that raid.
LandRef dealtLand(LandRef land, const RaidDeal& deal);

} // namespace wl
