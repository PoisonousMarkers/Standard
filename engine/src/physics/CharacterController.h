#pragma once
// Walking character for physics scenes: a capsule that slides along walls, walks
// up slopes and stairs, falls, jumps, stands on moving bodies and pushes dynamic
// ones. It is not an entity; like FirstPersonController you own one and drive it.
//
//   CharacterController m_body{physics(), {0, 0, 5}};          // feet position
//   fixedUpdate(dt): m_body.fixedUpdate(wishDir * 4.0f, jumpPressed, dt);
//   render(alpha):   camera.position = m_body.interpolatedFeet(alpha) + vec3(0, 1.6f, 0);
//
// Call fixedUpdate from Scene::fixedUpdate (the physics step runs right after it).
#include "physics/PhysicsWorld.h"
#include <memory>

namespace sd {

struct CharacterSettings {
    float radius = 0.3f;
    float height = 1.8f;          // total, feet to top of head
    float maxSlopeDegrees = 50.0f; // steeper ground is slid down, not walked up
    float stepHeight = 0.4f;      // tallest stair climbed without jumping
    float jumpSpeed = 5.0f;       // m/s upward when jumping (about 1.25 m high)
    float acceleration = 12.0f;   // sharpness of reaching the wanted speed on the ground
    float airControl = 0.25f;     // fraction of that sharpness while in the air
    float gravityScale = 1.0f;
    float mass = 70.0f;           // kg; how hard it presses on what it stands on
    float pushForce = 150.0f;     // newtons it can push dynamic bodies with
    u32 layer = kLayerDefault;
    u32 collidesWith = kLayerAll; // layers of the bodies that block it
    // Reported for the character's own body in raycasts and contact events
    // (so sensors can detect the player). kNullEntity: it is invisible to both.
    Entity entity = kNullEntity;
};

class CharacterController {
public:
    CharacterController(PhysicsWorld& physics, const vec3& feet = vec3(0.0f), const CharacterSettings& settings = {});
    ~CharacterController();
    CharacterController(const CharacterController&) = delete;
    CharacterController& operator=(const CharacterController&) = delete;

    // One fixed step. moveVelocity is the wanted horizontal velocity in m/s, world
    // space (y is ignored); jump takes effect only while standing on the ground.
    void fixedUpdate(const vec3& moveVelocity, bool jump, float dt);

    // Teleport (also resets interpolation; velocity is kept).
    void setFeet(const vec3& feet);
    vec3 feet() const;
    // Feet position blended between the last two fixed steps, for the camera.
    vec3 interpolatedFeet(float alpha) const;
    vec3 velocity() const;
    void setVelocity(const vec3& v);

    // Changes the capsule's height, keeping the feet where they are (crouching). False,
    // and nothing changes, when there is no room to grow. Shrinking always works.
    bool setHeight(float height);
    // Moves the feet somewhere for this fixed step without collision, blending there from
    // where they were (climbing a ledge along a path you made). Use it instead of
    // fixedUpdate for that step; setFeet is the teleport.
    void moveFeet(const vec3& feet);
    // New walking values while playing (speeds, slope, steps, gravity, mass). Radius, height,
    // layers and entity stay as they are: they belong to the body that was made.
    void setMovement(const CharacterSettings& settings);

    bool onGround() const;         // standing on ground it can walk on
    vec3 groundNormal() const;     // zero while in the air
    Entity groundEntity() const;   // entity of the body it stands on, if any

    const CharacterSettings& settings() const { return m_settings; }

private:
    struct State;
    void place(const vec3& feet);
    CharacterSettings m_settings;
    std::unique_ptr<State> m_state;
    vec3 m_prevFeet{0.0f};
};

} // namespace sd
