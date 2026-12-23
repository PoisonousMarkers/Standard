#pragma once
// What a raid adds to its ground on the screen: the sea, the ways out with what comes along them, and the pack you
// lost. Simple boxes, a placeholder for the real models.
#include "Raid.h"
#include "RaidLand.h"
#include "Yard.h"

namespace wl {

class RaidProps {
public:
    void build(World& world, const Art& art, const RaidMap& map, const RaidRules& rules, const RaidLand& land);
    // Where everything is now; no raid: as before one. jump: no smooth way from where it was.
    void place(const Raid* raid, bool jump);

    // For the self-test
    bool rideThere(size_t exit) const; // the car or the boat can be seen
    bool packThere() const;
    float sea() const;

private:
    struct Prop {
        Entity root = kNullEntity;
        std::vector<Entity> pieces;
    };
    Prop prop(const vec3& at);
    Entity piece(Prop& p, const MeshRef& mesh, const vec3& at, const vec3& size, u32 colour, bool lit = false);
    void solid(const vec3& at, const vec3& size);
    void flatsExit(const ExitPlace& e, const Art& art, Prop& thing, Prop& ride); // RaidPropsFlats.cpp
    void put(Prop& p, const vec3& at, bool visible, bool jump, float yaw = 0.0f);

    World* m_world = nullptr;
    RaidMap m_map;
    float m_low = 0.0f; // the sea before a raid
    bool m_flats = false;
    Entity m_water = kNullEntity;
    Prop m_gateLamp;
    std::vector<Prop> m_exitProps; // by exit: the buoy; the hatch and the gate have fixed ones
    std::vector<Prop> m_rides;     // by exit: the car or the boat
    Prop m_packProp;
};

} // namespace wl
