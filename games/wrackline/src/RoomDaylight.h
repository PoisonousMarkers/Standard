#pragma once
// How much daylight gets to each place in a room: rays from a grid of points out through its doors, windows and
// holes, and what the walls throw back of it. Done once for a room, a few rays a frame, from the same solids that
// stop bullets, so it is right for whatever a site's file has built (shaders/rooms.hlsli reads it).
#include "Sim.h"

namespace wl {

class RoomDaylight {
public:
    explicit RoomDaylight(const AABB& room);
    // Casts at most this many rays (0: all that are left). True once `light` is there.
    bool work(PhysicsWorld& physics, int rays);
    std::shared_ptr<const Environment::RoomDaylight> light;

private:
    struct Point {
        vec3 side{0.0f}; // radiance times direction, summed up
        float sum = 0.0f;
        bool solid = false; // stands in a wall or a pillar
    };
    struct Bounce { // a ray that has ended inside the room
        u32 point;
        vec3 at, direction, normal;
    };
    vec3 place(int i) const;
    vec2 seen(const std::vector<Point>& grid, const vec3& at, const vec3& normal) const; // light there, and how much of it is known
    void finish();

    AABB m_room;
    ivec3 m_counts{0};
    int m_next = 0;
    std::vector<Point> m_points;
    std::vector<Bounce> m_bounces;
};

} // namespace wl
