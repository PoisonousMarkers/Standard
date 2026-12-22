#pragma once
// Things to break so that a machine leaves its route (board 03, "Distract"): cables to cut and crates
// to tip, by hand or with a shot. They only stand in the yard when the gadgets are tried out.
#include "Yard.h"

namespace wl {

enum class BreakKind { Cable, Crate };

class Distractions {
public:
    struct Spot { BreakKind kind = BreakKind::Crate; vec3 at{0.0f}; float yaw = 0.0f; }; // yaw: the way a crate falls; a cable hangs across it
    void build(World& world, const Art& art, std::vector<Spot> spots); // nothing before this
    void reset(); // all whole again

    struct Broken { BreakKind kind; vec3 at; };
    std::optional<Broken> shot(Entity e, const vec3& direction);              // a bullet or a blast on this entity
    std::optional<Broken> use(const vec3& feet, const vec3& forward);         // by hand
    std::optional<BreakKind> inReach(const vec3& feet, const vec3& forward) const; // for a line on the screen
    static constexpr float kReach = 1.8f; // m

private:
    struct Thing {
        Spot spot;
        bool broken = false;
        std::vector<Entity> pieces;
        std::vector<Transform> rest;
    };
    Broken breaks(Thing& t, const vec3& push);
    World* m_world = nullptr;
    std::vector<Thing> m_things;
};

} // namespace wl
