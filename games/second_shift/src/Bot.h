#pragma once
// The bots that playtest every version of the house before a player sees it.
//
// NavGrid is an occupancy grid sampled from the world's real colliders with the player's
// body size, searched with A*. runShiftBot builds the plan's house headless (colliders,
// interactables, triggers, no GPU), then plays the shift through the same pieces the game
// uses: the FirstPersonController walks with a held W key, the interaction probe has to land
// on the oil can and the Lamp, the GameplaySystem runs their use rules, the doors and the
// keeper change when the Lamp is fed, and the causeway trigger has to end the visit.
// A house that cannot be finished is never shown to a player.
#include "Builder.h"

namespace shift {

class NavGrid {
public:
    // Samples the world's enabled wall and default-layer colliders. Bounds cover the house and causeway.
    void build(const sd::World& world, float bodyRadius = 0.34f);

    // A walkable route from `from` to some free spot within `reach` metres (on the floor) of
    // `target`, smoothed to a few waypoints. False if there is none.
    bool route(sd::vec3 from, sd::vec3 target, float reach, std::vector<sd::vec3>& out) const;

    bool free(sd::vec3 p) const;

private:
    struct Cell {
        int x, z;
    };
    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < m_nx && z < m_nz; }
    bool freeCell(int x, int z) const { return inside(x, z) && !m_blocked[static_cast<size_t>(z * m_nx + x)]; }
    Cell cellOf(sd::vec3 p) const;
    sd::vec3 centerOf(int x, int z) const;
    bool lineFree(sd::vec3 a, sd::vec3 b) const;

    float m_x0 = -10.0f, m_z0 = -16.0f, m_step = 0.2f;
    int m_nx = 0, m_nz = 0;
    std::vector<unsigned char> m_blocked;
};

struct BotReport {
    bool ok = false;
    std::string failure;            // "" when ok
    std::vector<std::string> log;   // what it did, step by step
    float simSeconds = 0.0f;
    float pathMetres = 0.0f;
};

BotReport runShiftBot(const Plan& plan);

} // namespace shift
