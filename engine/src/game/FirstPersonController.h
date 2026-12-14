#pragma once
// First-person walking controller: mouse look, WASD on the ground plane at a fixed
// eye height, and collide-and-slide against Collider components.
//
//   FirstPersonController player;
//   player.setPosition({0, 0, 0});                       // feet on the floor
//   fixedUpdate(dt): player.fixedUpdate(world(), app().input(), dt);
//   update(dt):      player.update(app().input(), app().window(), dt);
//                    player.applyToCamera(camera, alpha);   // or in render()
//   if (RayHit hit = player.probe(world())) { /* looking at an interactable */ }
//
// There is no gravity or jumping: the player stays at the floor height given to
// setPosition(). Call setLocked(true) during dialogue or cutscenes.
#include "input/Input.h"
#include "math/Geometry.h"
#include "render/Camera.h"
#include "scene/World.h"
#include <vector>

namespace sd {

class Window;

// What the centre-screen interaction ray can pick and what blocks it.
struct InteractionProbe {
    float maxDistance = 2.2f;
    u32 interactMask = kLayerInteractable;
    u32 blockMask = kLayerWall;
};

class FirstPersonController {
public:
    // Settings.
    float eyeHeight = 1.6f;
    float radius = 0.3f;
    float walkSpeed = 3.0f;          // metres per second
    float runMultiplier = 1.6f;      // while Left Shift is held
    float lookSensitivity = 0.0022f; // radians per mouse count
    float pitchLimit = 1.45f;        // radians up/down
    float acceleration = 12.0f;      // sharpness of the velocity damping toward the target
    u32 collisionMask = kLayerWall | kLayerDefault;
    int slideIterations = 3;
    bool captureMouse = true;        // update() turns relative mouse mode on while unlocked

    // Teleport the feet (y = floor height). Also resets interpolation and velocity.
    void setPosition(const vec3& feet);
    void setYawPitch(float yaw, float pitch);
    // Turn the view toward a world-space point.
    void lookAt(const vec3& target);

    // Locked: input is ignored (no walking, no looking) and any remaining velocity
    // decays to zero, still colliding.
    void setLocked(bool locked) { m_locked = locked; }
    bool locked() const { return m_locked; }
    // Movement-only lock: WASD is ignored but mouse look keeps working (cutscenes
    // where the player may look around). Independent of setLocked().
    void setMovementLocked(bool locked) { m_movementLocked = locked; }
    bool movementLocked() const { return m_movementLocked; }

    const vec3& feet() const { return m_feet; }
    const vec3& velocity() const { return m_velocity; }
    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }

    // Fixed-step movement: WASD relative to yaw on XZ (W = -Z at yaw 0), then
    // collide-and-slide against enabled, non-trigger colliders in collisionMask.
    // The body is two spheres of `radius` (near the feet and at 1 m); it is only
    // ever pushed horizontally.
    void fixedUpdate(World& world, const Input& input, float dt);

    // Apply a mouse delta to yaw/pitch. No-op while locked.
    void look(vec2 mouseDelta);
    // Once per rendered frame: mouse look and relative mouse mode.
    void update(const Input& input, Window& window, float dt);

    // Camera at the interpolated eye position (alpha blends the last two fixed steps).
    void applyToCamera(Camera& cam, float alpha) const;

    vec3 eyePosition() const { return m_feet + vec3(0.0f, eyeHeight, 0.0f); }
    vec3 forward() const;
    Ray viewRay() const { return Ray{eyePosition(), forward()}; }

    // Cast the view ray against interactMask | blockMask and return the hit only if
    // that collider is on an interact layer (so walls block interaction).
    RayHit probe(const World& world, const InteractionProbe& probe = {}) const;

private:
    struct Obstacle {
        AABB box;
        bool sphere = false; // sphere inscribed in `box`
    };
    void gatherObstacles(const World& world, float reach);
    void resolveCollisions();

    vec3 m_feet{0.0f};
    vec3 m_prevFeet{0.0f};
    vec3 m_velocity{0.0f};
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    bool m_locked = false;
    bool m_movementLocked = false;
    std::vector<Obstacle> m_obstacles; // scratch, rebuilt every fixed step
};

} // namespace sd
