#pragma once
// How robots come apart. A piece that breaks is the model's own mesh, in the pose it had: first it
// shakes loose on what still holds it, then it tears off and becomes a real object.
#include "RobotModel.h"
#include <random>

namespace wl {

struct RobotContext;

// A loose piece on its way out.
struct Debris {
    float life = 10.0f;
};

// How a piece lets go.
enum class Tear {
    Plate, // swings out on one edge
    Droop, // a gun: the end sinks
    Tip,   // a mast: falls over
    Wheel, // leans out, then rolls away
    Lift,  // a turret: jumps off its ring
    Twist, // a wing or duct: turns down on its root
    Down,  // a tile an arm goes through: slides straight down off what it hangs on, then falls
    Up,    // its upper half: jumps clear over the arm, then falls outward
};

// On a piece that has broken but still hangs on the robot.
struct Hanging {
    vec3 at{0.0f};    // its middle on the node it hangs on
    vec3 hinge{0.0f}; // from its middle to the point that holds
    vec3 axis{1, 0, 0};
    float angle = 1.0f, shake = 0.06f;    // radians, by the time it lets go
    float time = 0.0f, end = 0.3f;        // starts below zero to wait
    vec3 push{0.0f}, spin{0.0f};          // world, added when it lets go
    float life = 10.0f;
    bool round = false, quiet = false;
    vec3 slide{0.0f};       // on its node, how far it has gone by then without turning
    bool jumps = false;     // slides at one speed from the start, instead of faster and faster
    std::vector<vec3> ends; // what sticks out of the box, in the box's own space
    vec3 before{0.0f}; // where it was a step ago
};

// What comes off: pieces of the model on the robot's root, or a plain box where there is no model.
struct TearOff {
    Entity root = kNullEntity, node = kNullEntity; // the node it is attached to: the model's bone
    std::vector<std::string> meshes;               // the first ones give its size
    size_t sizedBy = 1;                            // how many of them
    vec3 at{0.0f}, size{1.0f};                     // the box, on the node, without a model
    const MeshRenderer* look = nullptr;
    Tear how = Tear::Plate;
    std::vector<vec3> ends; // world points that stick out of that box and should not sink into the floor
    vec3 push{0.0f}, spin{0.0f};
    float wait = 0.0f, life = 10.0f;
};
// Hides those pieces on the robot and hangs them on it as one object of their own.
Entity comeLoose(RobotContext& c, const TearOff& what);
// The same, but it is off at once.
Entity dropNow(RobotContext& c, const TearOff& what);
// Moves what hangs; lets go of what is done and drops it from the list.
void stepHanging(RobotContext& c, std::vector<Entity>& hanging, float dt);

// Turns an entity in the world into a falling object.
void dropIt(RobotContext& c, Entity e, const CollisionShape& shape, const vec3& velocity, const vec3& spin, float life);
// A wheel one metre across and one wide, along X.
CollisionShape wheelShape();
CollisionShape discShape(); // the same standing up, along Y

} // namespace wl
