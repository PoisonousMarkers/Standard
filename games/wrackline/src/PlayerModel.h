#pragma once
// The player and the guns, posed in code from what the body and the gun are doing. Drawn
// from their model files where there are any, else from boxes.
#include "GunArt.h"
#include "GunKinds.h"
#include "PoseAdjustments.h"
#include "RobotModel.h"
#include "Searching.h"
#include "Sim.h"

namespace wl {

struct PlayerPose {
    vec3 feet{0.0f}, velocity{0.0f}; // interpolated for the frame
    float rising = 0.0f;             // m/s up, at the end of this step
    float yaw = 0.0f, pitch = 0.0f;  // where the player looks
    MoveState state = MoveState::Ground;
    bool sprinting = false, gunLowered = false, alive = true;
    bool bare = false;               // it has no gun at all
    float crouch = 0.0f, aim = 0.0f, stride = 0.0f, climb = 0.0f; // stride in radians, the rest 0..1
    bool climbsLedge = false;        // the next two are known
    vec3 ledge{0.0f}, ledgeWay{0.0f, 0.0f, -1.0f}; // the edge it climbs, before the middle of the body, and the way over it
    float reload = 1.0f, swap = 1.0f, kick = 0.0f;                // progress; 1 = not doing it
    float melee = 1.0f;             // front kick, from gathering weight to standing again
    float swapTime = 0.45f, sinceShot = 10.0f, dip = 0.0f;        // seconds, seconds, metres a landing pushes the view down
    int weapon = 0, nextWeapon = 0;
    std::array<bool, kWeaponCount> has{true, true, true}; // the yard's three; // guns it doesn't have are not drawn
    float change = 1.0f;             // progress of swapping a part of the gun in the hands; 1 = not doing it
    GunSlot changing = GunSlot::Sight;
    ReloadView load;                 // the reload, for the new way to draw it; `reload` is for the old one
    float side = 1.0f;               // shoulder, -1..1
    vec3 slideDirection{0.0f, 0.0f, -1.0f}, rollDirection{0.0f, 0.0f, -1.0f};
    float roll = 0.0f, bandage = 1.0f, stim = 1.0f; // progress; not using one = 1
    bool hasTool = false, tool = false; // the line gun, on the pack; in both hands
    bool toolOut = false;            // its hook is on the way or holds
    float toolPulls = 0.0f;          // 1: its winch pulls at something
    // On a line: metres from it to the feet, metres along it for the hands, which way, and whether they hold a trolley.
    struct Line { float hangs = 1.95f, along = 0.0f; vec3 way{0.0f, 0.0f, -1.0f}; bool slides = false; } line;
    enum class Pack { None, Small, Standard, Big };
    Pack pack = Pack::Standard;
    float vest = 0.0f, vestMost = 0.0f; // points left, and of a whole one; most 0: none worn
    bool quietBoots = false;
    float cameraDistance = 2.6f, fadeDistance = 0.6f;
    GunLine gun;                     // where the gun must be when it is ready to fire
    MotionTuning motion;             // how it carries its weight
    SearchView search;               // a case, a wreck or a bag it opens or looks through
    struct BootTarget {
        vec3 at{0.0f};
        float weight = 0.0f;
    };
    std::array<BootTarget, 2> boots{}; // individual contacts on an exit sill or moving deck
    bool stepsUp = false;            // on the few steps up to it
    PhysicsWorld* world = nullptr; // for the floor under the feet; without one it is flat
    PoseAdjustments adjust{};
};

// What the body and the gun are doing between two steps, as a pose.
PlayerPose playerPose(const Sim& sim, float alpha);

// Where a gun is drawn this frame, for GunParts: from the space of its file to the world.
struct GunFrame {
    mat4 body{1.0f}, action{1.0f}, magazine{1.0f};
    float opacity = 0.0f; // 0 is not drawn
    float magazineSize = 1.0f; // it shrinks into the pouch in the new reload; 0 is not there
    float change = 1.0f;  // as in PlayerPose; 1 for a gun that is not in the hands
    GunSlot changing = GunSlot::Sight;
    vec3 carried{0.0f};   // how far from its slot the hand has the part that is swapped, in the world
};

class PlayerModel {
public:
    void build(World& world, const Art& art);
    void pose(const PlayerPose& p, float dt); // every drawn frame
    void setVisible(bool visible);
    vec3 muzzle() const { return m_muzzle; }
    const class Footwork* steps() const; // where its feet are; null in the old way to move
    void leaveGuns() { m_leaveGuns = true; } // something else draws them, by gunFrame()
    struct ToolFrame { vec3 at{0.0f}; quat turn{1.0f, 0.0f, 0.0f, 0.0f}; float opacity = 0.0f, held = 0.0f; }; // held 0: on the pack
    const ToolFrame& toolFrame() const { return m_tool; } // where LineGunView draws the line gun
    const GunFrame& gunFrame(int weapon) const { return m_gunFrames[static_cast<size_t>(weapon)]; }

private:
    struct Impl;
    std::shared_ptr<Impl> m;
    vec3 m_muzzle{0.0f};
    std::array<GunFrame, kWeaponCount> m_gunFrames{};
    ToolFrame m_tool;
    bool m_leaveGuns = false;
};

} // namespace wl
