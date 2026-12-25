#pragma once
// A raid you can play on the grey ground, without a screen: the player's body, the raid, the tide
// and the pack stand-ins, two stand-in machines, things to pick up, and saving. No gun fires here:
// shooting is in the yard, and a Robot can't be saved yet.
#include "Camera.h"
#include "RaidGround.h"
#include "RaidMachines.h"
#include "RaidSave.h"

namespace wl {

class RaidSim {
public:
    // Builds the ground into the world. `tuning` and `rules` must outlive it.
    RaidSim(World& world, PhysicsWorld& physics, const Tuning& tuning, const RaidRules& rules, const Art& art);

    enum class Kit { Free, Own }; // Own: everything at home
    void begin(RaidProfile& p, Kit kit, u32 seed);
    // Goes on where the profile's checkpoint was made. False: it could not be, and there is no raid.
    bool resume(const RaidProfile& p, std::string* error = nullptr);
    Json checkpoint() const;

    // Every frame: turns the view, degrees. Every fixed step: the rest.
    void look(vec2 degrees);
    void swapShoulder() { m_camera.swapShoulder(); }
    void step(PlayerInput in, bool use, float dt);
    // For trying things out: the raid's clock runs on by this much at once while you stand still.
    void skipAhead(float seconds);
    void hurt(float damage, const vec3& from); // as it is: tuningFor() already holds what the difficulty does

    bool running() const { return m_raid && !m_raid->ended(); }
    const Raid* raid() const { return m_raid.get(); }
    Raid* raid() { return m_raid.get(); }
    const RaidGround& ground() const { return m_ground; }
    PlayerMotor& motor() { return *m_motor; }
    const PlayerMotor& motor() const { return *m_motor; }
    const CameraRig& cameraRig() const { return m_camera; }
    CameraPose camera(float alpha) const { return m_camera.pose(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_tuning.camera, alpha); }
    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }
    void setLook(float yaw, float pitch) { m_yaw = yaw; m_pitch = pitch; }
    float health() const { return m_health; }
    bool alive() const { return m_health > 0.0f; }
    StandInPack& pack() { return m_pack; }
    const StandInPack& pack() const { return m_pack; }
    const std::vector<StandInMachine>& machines() const { return m_machines; }
    const std::vector<RaidLoot>& loot() const { return m_loot; }
    bool taken(size_t loot) const { return m_taken[loot]; }
    std::string prompt() const; // what the use key does here
    float water() const { return m_raid ? m_raid->water() : -20.0f; }

    std::vector<RaidEvent> events; // the raid's and the ground's; the caller empties them
    std::vector<vec3> hits;        // where from; the caller empties them

private:
    void reset();
    void prepare(Difficulty d);
    int lootAt(const vec3& feet) const;
    std::vector<RaidPart> parts() const;
    Json savePlayer() const;
    bool loadPlayer(const Json& j);

    World& m_world;
    PhysicsWorld& m_physics;
    const Tuning& m_base;
    Tuning m_tuning; // on this difficulty
    const RaidRules& m_rules;
    RaidGround m_ground;
    RaidMap m_map;
    std::vector<RaidLoot> m_loot;
    Entity m_player = kNullEntity;
    std::unique_ptr<PlayerMotor> m_motor;
    CameraRig m_camera;
    std::unique_ptr<StandInTide> m_tide;
    StandInPack m_pack;
    std::unique_ptr<Raid> m_raid;
    std::vector<StandInMachine> m_machines;
    std::vector<bool> m_taken;
    std::vector<Noise> m_noises, m_nextNoises;
    std::mt19937 m_rng;
    float m_yaw = 0.0f, m_pitch = 0.0f, m_health = 100.0f;
    vec3 m_stood{0.0f}; // where the feet last were on something, or swimming
    bool m_crouchAgain = false; // resumed crouched: the body gets up when it is put somewhere
};

} // namespace wl
