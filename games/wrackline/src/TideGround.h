#pragma once
// A grey test ground for the tide: 900 by 900 m of falling sand with the GDD's seven sites at
// their heights and places, creeks, and the Barrage along the high side. Not a map: positions
// come from the Long Flats layout, everything on it is boxes.
//
// World x and z run from -450 to 450; the Barrage is at -z and the sea at +z. `mapPoint` takes
// the layout's 0..900 m.
//
// TideDrill runs the tide on it without a screen: clock, sea, navmesh and stand-in machines.
#include "TideRetreat.h"
#include "TideWater.h"
#include "Yard.h"

namespace wl {

// How the creeks are cut into the flats. OPEN QUESTION for Mark-Ryan: should they fill first and
// cut off the straight way home? The sea is level either way; a deeper creek takes water earlier.
struct Creeks {
    float depth = 1.7f;  // m into the sand
    bool across = false; // one more, that joins the others across the roads home
    friend bool operator==(const Creeks&, const Creeks&) = default;
};
inline constexpr Creeks kCreeksToday{};           // the layout as it is
// PLACEHOLDER for "yes". The layout's creeks run the way you walk, so making them deeper cuts
// nothing off (TideWay.h measures it): it takes one across. Dry ground is left at both ends.
inline constexpr Creeks kCreeksFirst{4.0f, true};

inline vec3 mapPoint(float x, float z, float y = 0.0f) { return {x - 450.0f, y, z - 450.0f}; }

class TideGround {
public:
    static constexpr float kSize = 900.0f; // m, a side
    // The ground as designed, at a world place. The built one is this in cells of 1.76 m.
    static float height(float x, float z, const Creeks& creeks);
    static vec3 post(size_t site); // middle of kTideSites[site], on the ground
    static vec3 home();            // the foot of the Barrage, above high water
    static NavMeshSettings navigation(); // for the machines, in 1 m bands

    void build(World& world, const Art& art, const Creeks& creeks);
    const Creeks& creeks() const { return m_creeks; }
    float ground(float x, float z) const; // as built

private:
    Entity box(World& world, const Art& art, const vec3& at, const vec3& size, float yaw, const vec3& colour); // `at`: middle of its foot
    void gauge(World& world, const Art& art, const vec3& foot);
    Creeks m_creeks;
    std::shared_ptr<TerrainData> m_data;
};

// A box that walks where a machine would: round its post, and off to high ground by the rule in
// TideRetreat.h. It stands in for the robots, which are being worked on elsewhere.
struct StandInKind {
    const char* name;
    float hull;          // m
    vec3 size, colour;
    float patrol, hurry; // m/s
};
std::array<StandInKind, 3> standInKinds(const RobotTuning& t); // Drover, Picker, Bulwark

class StandIn {
public:
    StandIn(World& world, const Art& art, const StandInKind& kind, size_t site, int number, RetreatNumbers numbers = {});
    void step(World& world, Navigation& nav, const TideClock& tide, std::span<const vec3> taken, float dt);
    // After the clock was set: at its post, or where it would have fled to when that is flooded.
    void place(World& world, Navigation& nav, const TideClock& tide, std::span<const vec3> taken);

    vec3 position(const World& world) const { return world.get<Transform>(m_entity).position; }
    const TideRetreat& rule() const { return m_rule; }
    const StandInKind& kind() const { return m_kind; }
    size_t site() const { return m_site; }
    Entity entity() const { return m_entity; }

    nlohmann::ordered_json save(const World& world) const;
    bool load(const nlohmann::ordered_json& data, Transform& at); // `at`: where to put it

private:
    void go(Navigation& nav, const vec3& to, float speed, World& world);

    Entity m_entity = kNullEntity;
    StandInKind m_kind;
    size_t m_site;
    TideRetreat m_rule;
    std::array<vec3, 4> m_round{}; // its patrol
    size_t m_next = 0;
    float m_rest = 0.0f;            // s before it walks on
    std::optional<vec3> m_going;    // what the navigation was last asked for
};

class TideDrill {
public:
    struct Options {
        RaidLength raid = RaidLength::FairTide;
        Creeks creeks;
        bool machines = true;
        RetreatNumbers retreat; // for all of them, but each has its own hull
    };
    // Once per world. Builds the navmesh too, which takes a while.
    bool build(World& world, PhysicsWorld& physics, Navigation& nav, const Art& art, const RobotTuning& robots, const Options& options);
    // In the fixed step, before the navigation's own: nothing moves between calls.
    void step(float dt);
    // To another moment: the water is there at once and so are the machines.
    void set(double time);
    void setRaid(RaidLength length); // starts it again

    const TideClock& clock() const { return m_clock; }
    const TideGround& ground() const { return m_ground; }
    const std::vector<StandIn>& machines() const { return m_machines; }
    const TideWater& water() const { return m_water; }

    nlohmann::ordered_json save() const;
    bool load(const nlohmann::ordered_json& data); // false, and nothing changed, for another ground's or a broken one

private:
    std::vector<vec3> taken(size_t except) const;
    void flood();

    World* m_world = nullptr;
    Navigation* m_nav = nullptr;
    TideClock m_clock;
    TideGround m_ground;
    TideWater m_water;
    std::vector<StandIn> m_machines;
    float m_highestHull = 0.0f;
};

} // namespace wl
