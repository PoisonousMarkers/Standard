#pragma once
// The player and the three guns, posed in code from what the body and the gun are doing. Drawn
// from their model files where there are any, else from boxes.
#include "RobotModel.h"
#include "Sim.h"

namespace wl {

struct PlayerPose {
    vec3 feet{0.0f}, velocity{0.0f}; // interpolated for the frame
    float yaw = 0.0f, pitch = 0.0f;  // where the player looks
    MoveState state = MoveState::Ground;
    bool sprinting = false, gunLowered = false, alive = true;
    float crouch = 0.0f, aim = 0.0f, stride = 0.0f, climb = 0.0f; // stride in radians, the rest 0..1
    float reload = 1.0f, swap = 1.0f, kick = 0.0f;                // progress; 1 = not doing it
    float swapTime = 0.45f, sinceShot = 10.0f, dip = 0.0f;        // seconds, seconds, metres a landing pushes the view down
    int weapon = 0, nextWeapon = 0;
    ReloadView load;                 // the reload, for the new way to draw it; `reload` is for the old one
    float side = 1.0f;               // shoulder, -1..1
    vec3 slideDirection{0.0f, 0.0f, -1.0f}, rollDirection{0.0f, 0.0f, -1.0f};
    float roll = 0.0f, bandage = 1.0f; // progress; not using a bandage = 1
    float cameraDistance = 2.6f, fadeDistance = 0.6f;
    GunLine gun;                     // where the gun must be when it is ready to fire
    MotionTuning motion;             // how it carries its weight
    PhysicsWorld* world = nullptr; // for the floor under the feet; without one it is flat
};

// What the body and the gun are doing between two steps, as a pose.
PlayerPose playerPose(const Sim& sim, float alpha);

class PlayerModel {
public:
    void build(World& world, const Art& art);
    void pose(const PlayerPose& p, float dt); // every drawn frame
    void setVisible(bool visible);
    vec3 muzzle() const { return m_muzzle; }

private:
    struct Impl;
    std::shared_ptr<Impl> m;
    vec3 m_muzzle{0.0f};
};

} // namespace wl
