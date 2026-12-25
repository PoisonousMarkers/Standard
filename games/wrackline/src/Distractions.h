#pragma once
// Things to break so that a machine leaves its route (board 03, "Distract"): cables to cut and crates
// to tip, by hand or with a shot. They only stand in the yard when the gadgets are tried out.
#include "Yard.h"

namespace wl {

enum class BreakKind { Cable, Crate };

class Distractions {
public:
    struct Spot { BreakKind kind = BreakKind::Crate; vec3 at{0.0f}; float yaw = 0.0f; }; // yaw: the way a crate falls; a cable hangs across it
    void build(World& world, PhysicsWorld& physics, const Art& art, const std::vector<Spot>& spots); // nothing before this
    void reset(); // all whole again

    struct Broken { BreakKind kind; vec3 at; };
    std::optional<Broken> shot(Entity e, const vec3& direction);              // a bullet or a blast on this entity
    std::optional<Broken> use(const vec3& feet, const vec3& forward);         // by hand
    std::optional<BreakKind> inReach(const vec3& feet, const vec3& forward) const; // for a line on the screen
    std::optional<Broken> ahead(const vec3& feet, const vec3& forward) const;      // the same thing, and where it is
    std::vector<bool> broken() const;
    void breakAgain(const std::vector<bool>& broken); // as in a saved raid: they come down once more
    std::vector<Spot> spots() const; // where they stand
    static constexpr float kReach = 1.8f; // placeholder: m

private:
    // Every piece is a box of one metre, scaled.
    struct Piece {
        enum Kind {
            Post,   // stays as it is
            Solid,  // in the way of bullets until the thing breaks, and what breaks it
            Lid,    // only to look at until then
            Inside, // not to be seen until then
        };
        Entity entity = kNullEntity;
        Kind kind = Post;
        Transform rest;
    };
    struct Thing {
        Spot spot;
        bool broken = false;
        std::vector<Piece> pieces;
    };
    void add(Thing& t, const Art& art, Piece::Kind kind, const vec3& at, const vec3& size, const vec3& colour, float slope = 0.0f, bool drawn = true);
    void addTo(const Piece& on, const Art& art, const vec3& at, const vec3& size, const vec3& colour, float glow = 0.0f); // for the eye only
    void buildCrate(Thing& t, const Art& art);
    void buildCable(Thing& t, const Art& art);
    void stand(const Piece& p); // whole, where it was built
    void loosen(const Piece& p, float weight, u32 meets);
    bool walled(const Thing& t, const vec3& feet) const;
    int nearest(const vec3& feet, const vec3& forward) const; // -1: none in reach
    Broken breaks(Thing& t, const vec3& push);
    World* m_world = nullptr;
    PhysicsWorld* m_physics = nullptr;
    std::vector<Thing> m_things;
};

} // namespace wl
