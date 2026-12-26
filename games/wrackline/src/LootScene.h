#pragma once
// The yard with loot in it (--loot): containers to open, things on the ground, the pack on its key, and its
// weight on the legs. It adds to the movement and shooting test and leaves that as it is.
#include "PackScene.h"

namespace wl {

// A raid you set out on from home, and what comes back of it.
struct Trip {
    int raid = 0;     // home's number for it
    Pack pack;        // what you set out with
    Things home;      // filled at the end
    bool gotOut = false;
};

struct LootOptions {
    bool on = false;
    u64 seed = 1;  // decides what stands where
    int shot = 0;  // a staged moment for screenshots, 1..8; from 20 on the containers (ContainerShots.cpp)
    std::shared_ptr<Trip> trip; // null: just the yard, with an empty pack
    int storageShot = 0; // the same for the storage, 1..4
    // The storage's self-test goes through several scenes: how far it is, a number to compare, and what went wrong.
    int part = 0, count = 0, failures = 0;
};

class LootScene : public PackScene {
public:
    LootScene(Options o, LootOptions loot) : PackScene(o), m_lootOptions(loot) {}
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void onSave(SaveData& data) override;
    void onLoad(const SaveData& data) override;

private:
    void selftestStep() override;
    void dress(PlayerPose& p) const override;
    void draw(float alpha, float dt) override;
    void updateHud(float dt) override;
    void newRaid(u64 seed);
    void endTrip(bool gotOut);
    void tripSelftest();
    void fakeWreck(const vec3& at, float yaw); // a stand-in for a robot coming apart, another kind each time
    void stageLoot();
    static constexpr int kContainerShot = 20, kContainerAlone = 30;
    bool showsContainers() const;
    void stageContainers();
    void stepContainers(float dt);
    void standAt(const Loot::Case& c, float away = 1.3f);

    LootOptions m_lootOptions;
    LootData m_data;
    std::unique_ptr<Loot> m_yardLoot;
    std::vector<WatchId> m_lootWatches;

    int m_wrecks = 0;
    float m_downFor = 0.0f; // s
    bool m_down = false, m_tripOver = false;

    // pictures of containers
    vec3 m_shotEye{0.0f}, m_shotLook{0.0f};
    float m_shotFov = 60.0f;
    int m_shotStep = 0;

    // self-test
    Json m_saved;
    float m_speed = 0.0f;
    int m_count = 0;
};

} // namespace wl
