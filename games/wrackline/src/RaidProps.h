#pragma once
// What a raid adds to its ground on the screen: the sea, the ways out with what comes along them, and the pack you
// lost. The ways out are models (Props.h) with boxes standing in for them, and for the cable's masts.
#include "ExitMotion.h"
#include "Props.h"
#include "Raid.h"
#include "RaidLand.h"
#include "Yard.h"

namespace wl {

class RaidProps {
public:
    void build(World& world, const Art& art, const RaidMap& map, const RaidRules& rules, const RaidLand& land);
    // Where everything is now; no raid: as before one. jump: no smooth way from where it was.
    void place(const Raid* raid, bool jump, const ExitMotion& motion = {});

    void controls(const Raid* raid, const std::optional<WorkMotion>& motion, bool jump);

    // For the self-test
    bool rideThere(size_t exit) const; // the car or the boat can be seen
    bool packThere() const;
    float sea() const;
    void setWind(float speed); // m/s over the water
    void setSubmergedView(bool submerged);

private:
    struct Prop {
        Entity root = kNullEntity;
        std::vector<Entity> pieces;
        std::vector<std::pair<std::string, Entity>> named; // of those, the meshes of a model
    };
    Prop prop(const vec3& at);
    Entity piece(Prop& p, const MeshRef& mesh, const vec3& at, const vec3& size, u32 colour, bool lit = false);
    // The meshes of a model, its lamp lit in this colour. False: there is no such model.
    bool model(Prop& p, const std::string& name, u32 lamp, const mat4& at = mat4(1.0f));
    // Moves the meshes of this name to a turn about, and a place from, their own origin.
    void move(Prop& p, std::string_view mesh, const quat& turn, const vec3& from = vec3(0.0f), const vec3& size = vec3(1.0f));
    void solid(const vec3& at, const vec3& size);
    void flatsExit(const ExitPlace& e, const Art& art, Prop& thing, Prop& ride, Prop& winch); // RaidPropsFlats.cpp
    void put(Prop& p, const vec3& at, bool visible, bool jump, float yaw = 0.0f);

    World* m_world = nullptr;
    RaidMap m_map;
    float m_low = 0.0f; // the sea before a raid
    bool m_flats = false;
    Entity m_water = kNullEntity;
    std::shared_ptr<Props> m_models;
    struct Gate { Prop body, lamp, shutter, guides, plate; };
    std::vector<Gate> m_gates;
    std::vector<double> m_goes; // departure of a ride missed by the player
    std::vector<Prop> m_winches;   // by exit
    std::vector<Prop> m_exitProps; // by exit: buoy, call post or hatch
    std::vector<Prop> m_rides;     // by exit: the car or the boat
    Prop m_packProp;

    struct Hardware {
        Prop moving;
        std::vector<Entity> lamps;
    };
    std::array<Hardware, static_cast<size_t>(Device::Count)> m_controls;
    void buildControls(const Art& art);
    void buildExtraction(ExitKind kind, const Art& art, Prop& control, Prop& ride);
    void moveExtraction(size_t i, const ExitPlace& place, const Raid* raid, ExitMotion motion, bool jump);
};

} // namespace wl
