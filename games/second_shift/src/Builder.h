#pragma once
// Turns a Plan into a World: walls, doorways (open or sealed), floors, props, the Lamp,
// the keeper, notes, lights, Areas and the triggers on the causeway. The same code builds
// the house the player walks through and the collision-only copy the bots validate, so
// what the bots prove is what the player gets.
//
// Things that change during a visit (doors sealing behind you, the keeper moving, the
// Lamp coming up) are kept in BuiltHouse so the game can change them in place.
#include "Plan.h"
#include <functional>

namespace shift {

struct BuildOptions {
    // Draws models and boxes when set; nullptr builds colliders, interactables and
    // triggers only (the headless bots).
    std::function<sd::ModelRef(const std::string& name)> loadModel;
    sd::MeshRef cube, sphere;
    bool visuals() const { return static_cast<bool>(loadModel); }
};

struct DoorParts {
    std::vector<sd::Entity> panel; // kit pieces and the shadow caster that fill a sealed doorway
    sd::Entity solid = sd::kNullEntity;
    sd::Entity frame = sd::kNullEntity;
    bool open = false;
};

struct BuiltHouse {
    std::map<std::string, DoorParts> doors;
    std::map<std::string, sd::Entity> roomLights;
    sd::Entity keeperBody = sd::kNullEntity, keeperClick = sd::kNullEntity, keeperSolid = sd::kNullEntity,
               keeperLight = sd::kNullEntity;
    sd::Entity lampLight = sd::kNullEntity, lampSphere = sd::kNullEntity;
    sd::vec3 start{0.0f, 0.0f, 16.0f};
    float startYaw = 0.0f; // faces the house (-Z)
    int pieces = 0;
};

// Entity names the game and the bots look up.
inline constexpr const char* kLampId = "lamp";
inline constexpr const char* kKeeperId = "keeper";
inline constexpr float kExitZ = 30.0f;   // the causeway trigger starts here
inline constexpr float kTurnBackZ = 22.0f;

BuiltHouse buildHouse(sd::World& world, const Plan& plan, const BuildOptions& options);

// Live changes.
void setDoor(sd::World& world, BuiltHouse& house, const std::string& edge, bool open);
void placeKeeper(sd::World& world, BuiltHouse& house, const Keeper& keeper);
void setRoomLight(sd::World& world, BuiltHouse& house, const std::string& room, const Mood& mood, bool on);

// The keeper's facing as a yaw (radians, 0 faces -Z).
float keeperYaw(const Keeper& k);

// Items and the keeper's lines for the GameplaySystem, from the plan.
sd::GameData makeGameData(const Plan& plan);

} // namespace shift
