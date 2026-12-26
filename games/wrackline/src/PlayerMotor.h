#pragma once
// The body: jog, sprint, crouch, jump, slide, climb, roll, wade, swim and hang on a line, with stamina,
// landing damage and how far away it can be heard. It drives the engine's CharacterController
// and knows nothing about rendering or devices, so tests can run it on a bare physics world.
#include "Tuning.h"

namespace wl {

inline constexpr u32 kLayerWorld = kLayerDefault;
inline constexpr u32 kLayerPlayer = 1u << 4;
inline constexpr u32 kLayerRobotPart = 1u << 5; // what bullets hit
inline constexpr u32 kLayerRobotHull = 1u << 6; // what the player bumps into
inline constexpr u32 kLayerDebris = 1u << 7;

// Yaw 0 looks down -Z; pitch is up.
inline vec3 yawForward(float yaw) { return {-std::sin(yaw), 0.0f, -std::cos(yaw)}; }
inline vec3 yawRight(float yaw) { return {std::cos(yaw), 0.0f, -std::sin(yaw)}; }
inline vec3 lookDirection(float yaw, float pitch) {
    return yawForward(yaw) * std::cos(pitch) + vec3(0.0f, std::sin(pitch), 0.0f);
}

// What the player asks for in one fixed step. Presses are true for one step only.
struct PlayerInput {
    vec2 move{0.0f};     // x right, y forward, length up to 1
    float yaw = 0.0f, pitch = 0.0f; // radians
    bool sprint = false, jumpHeld = false, aim = false, fireHeld = false;
    bool jumpPressed = false, crouchPressed = false, rollPressed = false, healPressed = false, stimPressed = false;
    bool holdToCrouch = false, crouchHeld = false; // with holdToCrouch, letting go stands up
    bool firePressed = false, reloadPressed = false, melee = false;
    int selectWeapon = -1, cycleWeapon = 0;
    bool walkOnly = false; // hands busy: no faster than the aimed walk
    bool softly = false;   // the steps up to a container: heard no further than an aimed walk
};

// What the body stands in, looked up by the caller each step.
struct Footing {
    float waterSurface = -1.0e9f; // world height of the water above or below the feet
    bool silt = false;
};

enum class MoveState { Ground, Air, Slide, Climb, Roll, Swim, Hang }; // Hang: by the hands from a line (LineGun.h)
const char* moveStateName(MoveState s);

// Things that happened in a step, for sounds, noise and the camera.
struct MotorEvents {
    bool jumped = false, landed = false, slideStarted = false, climbStarted = false, rolled = false;
    bool footstep = false, stroke = false;
    bool footLift = false;   // a boot comes free of the ground
    float landSpeed = 0.0f;  // equivalent m/s at 1 g for landing feedback
    float fallDamage = 0.0f; // health lost to a fall
    float noise = 0.0f;      // metres: the loudest thing this step (0 = silent)
};

// Metres from one step to the next: for the drawn legs, the sound of the steps and the noise they make.
// `ahead`: 1 going where you look, 0 sideways, -1 backwards; those two take shorter steps.
inline float stepLength(float speed, float ahead) { return (0.445f + 0.225f * speed) * math::lerp(0.88f, 1.0f, math::saturate(1.6f * ahead)); }

class PlayerMotor {
public:
    PlayerMotor(PhysicsWorld& physics, const vec3& feet, Entity entity, const MovementTuning& tuning);

    // aimBlend 0..1; firing: a shot left the gun this step or the trigger is down.
    MotorEvents step(const PlayerInput& in, const Footing& footing, float aimBlend, bool firing, float dt);
    void teleport(const vec3& feet);

    CharacterController& body() { return m_body; }
    vec3 feet() const { return m_body.feet(); }
    vec3 feet(float alpha) const { return m_body.interpolatedFeet(alpha); }
    vec3 velocity() const { return m_velocity; }
    vec3 velocity(float alpha) const { return math::lerp(m_prevVelocity, m_velocity, alpha); } // between two steps
    float horizontalSpeed() const { return glm::length(vec2(m_velocity.x, m_velocity.z)); }
    MoveState state() const { return m_state; }
    bool sprinting() const { return m_sprinting; }
    bool crouched() const { return m_crouched; }              // low: crouched or sliding
    float crouchBlend(float alpha = 1.0f) const { return math::lerp(m_prevCrouchBlend, m_crouchBlend, alpha); }
    bool grounded() const { return m_state != MoveState::Air && m_state != MoveState::Climb && m_state != MoveState::Swim && m_state != MoveState::Hang; }
    bool airborne() const { return m_state == MoveState::Air; }
    // No gun in the hands: swimming, hanging on a line or on a high climb.
    bool gunLowered() const { return m_state == MoveState::Swim || m_state == MoveState::Hang || (m_state == MoveState::Climb && m_climbHigh); }
    float sinceSprint() const { return m_sinceSprint; }
    float stamina() const { return m_stamina; }
    void setStamina(float s) { m_stamina = math::clamp(s, 0.0f, m_t->staminaMax); } // for a saved raid
    bool exhausted() const { return m_exhausted; }
    float waterDepth() const { return m_waterDepth; }         // metres of water above the feet, 0 when dry
    // Weight on top of MovementTuning::carried, kg. Nothing unless someone sets it.
    void setLoad(float kg) { m_load = kg; }
    float load() const { return m_load; }
    void setQuiet(bool on) { m_quiet = on; } // quiet boots on the feet
    float carried() const { return m_t->carried + m_load; }
    float loadFactor() const;                                 // share of the speed left by the weight carried
    // Radians, for the walk cycle; it can be a little below 0 between steps.
    float stridePhase(float alpha = 1.0f) const { return m_stride - (1.0f - alpha) * m_strideStep; }
    vec3 slideDirection() const { return m_slideDir; }
    vec3 rollDirection() const { return m_rollDir; }
    float rollProgress(float alpha = 1.0f) const { // 0..1
        return m_state == MoveState::Roll ? math::saturate((m_rollTime - (1.0f - alpha) / 60.0f) / std::max(m_t->rollTime, 0.05f)) : 0.0f;
    }
    const vec3& climbEdge() const { return m_climbEdge; } // where the hands find the ledge, before the middle of the body
    const vec3& climbDirection() const { return m_climbDir; }
    bool climbsHigh() const { return m_climbHigh; }
    float climbProgress(float alpha = 1.0f) const { // 0..1
        return m_state == MoveState::Climb ? math::saturate((m_climbTime - (1.0f - alpha) / 60.0f) / m_climbDuration) : 0.0f;
    }

    // --- On a line. Whoever carries it says where it is, before every step; nothing stops it on the way ---
    void hangAt(const vec3& feet, bool tucked); // tucked: with the legs drawn up, as low as when crouched
    void letGo();                               // falls from where it is, as fast as it was
    bool climbOff(const vec3& top, bool crouched); // onto a ledge there; false: it is too high above the feet
    void drag(const vec3& velocity) { m_drag = velocity; } // for one step, on the ground: something pulls at it
    bool roomAt(const vec3& feet, float height) const;     // nothing solid there

private:
    struct Ledge {
        bool found = false;
        vec3 top{0.0f};    // where the feet end up
        float height = 0.0f; // above the feet now
        bool crouchOnly = false;
    };
    Ledge findLedge(const vec3& direction) const;
    void startClimb(const Ledge& ledge, MotorEvents& ev);
    void stepClimb(float dt, MotorEvents& ev);
    void stepSlide(const PlayerInput& in, const vec3& wish, float dt, MotorEvents& ev);
    void swimUnder(const vec3& dir);
    void stepSwim(const PlayerInput& in, const vec3& wish, const Footing& footing, float dt, MotorEvents& ev);
    vec3 steer(const vec3& target, float dt); // the next velocity on foot
    void jump(MotorEvents& ev);
    void land(MotorEvents& ev);
    void stand();
    void crouch();
    void spend(float cost);
    void applyTuning(float gravityScale = 1.0f);
    float walkNoise(float aimBlend) const;
    float soles() const; // times the distance feet on dry ground are heard from

    PhysicsWorld* m_physics;
    const MovementTuning* m_t;
    Entity m_entity;
    CharacterController m_body;

    MoveState m_state = MoveState::Air;
    vec3 m_velocity{0.0f}, m_prevVelocity{0.0f};
    bool m_sprinting = false, m_crouched = false, m_wantCrouch = false;
    float m_crouchBlend = 0.0f, m_prevCrouchBlend = 0.0f;
    float m_sinceSprint = 10.0f, m_sinceGround = 0.0f, m_airTime = 0.0f, m_unsupported = 0.0f;
    float m_jumpBuffer = 0.0f, m_crouchBuffer = 0.0f, m_rollBuffer = 0.0f; // seconds left of a remembered press
    float m_stamina = 100.0f, m_sinceStamina = 10.0f;
    bool m_exhausted = false;
    float m_peakY = 0.0f, m_supportY = 0.0f; // highest point of this fall; the last ground stood on
    float m_peakHold = 0.0f; // how much longer the peak stays put while going over an edge
    float m_waterDepth = 0.0f;
    float m_swimBlocked = 0.0f;
    bool m_diving = false;
    vec3 m_swimUnder{0.0f}; // position to clear the near edge of a flooded doorway
    float m_load = 0.0f;
    bool m_silt = false, m_quiet = false;
    bool m_lifted = true; // since the last step
    float m_stride = 0.0f, m_strideStep = 0.0f, m_strideDistance = 0.0f; // m_strideStep: turned by the last step
    // slide
    vec3 m_slideDir{0.0f, 0.0f, -1.0f};
    float m_slideSpeed = 0.0f, m_slideFrom = 0.0f, m_slideTime = 0.0f;
    // roll
    vec3 m_rollDir{0.0f}, m_rollAcross{0.0f}; // m_rollAcross: speed it still had to the side
    float m_rollTime = 0.0f, m_rollIn = 0.0f, m_rollOut = 0.0f; // m/s going in and coming out
    // on foot
    vec3 m_accel{0.0f};
    float m_turn = 0.0f; // radians a second
    vec3 m_drag{0.0f};
    vec3 m_hang{0.0f}; // where the feet go in the next step of hanging
    // climb
    vec3 m_climbFrom{0.0f}, m_climbTo{0.0f}, m_climbDir{0.0f}, m_climbEdge{0.0f};
    float m_climbTime = 0.0f, m_climbDuration = 1.0f, m_climbSpeed = 0.0f, m_climbExitSpeed = 0.0f, m_climbNear = 0.0f; // near: m you go in towards the wall before you are over it
    bool m_climbHigh = false, m_climbCrouch = false;
};

} // namespace wl
