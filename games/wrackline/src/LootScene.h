#pragma once
// The yard with loot in it (--loot): supply cases, things on the ground, the pack on its key, and its
// weight on the legs. It adds to the movement and shooting test and leaves that as it is.
#include "PackScreen.h"
#include "YardScene.h"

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
    u64 seed = 1;  // decides the cases
    int shot = 0;  // a staged moment for screenshots, 1..7
    std::shared_ptr<Trip> trip; // null: just the yard, with an empty pack
    int storageShot = 0; // the same for the storage, 1..3
    // The storage's self-test goes through several scenes: how far it is, a number to compare, and what went wrong.
    int part = 0, count = 0, failures = 0;
};

class LootScene : public YardScene {
public:
    LootScene(Options o, LootOptions loot) : YardScene(o), m_lootOptions(loot) {}
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void onSave(SaveData& data) override;
    void onLoad(const SaveData& data) override;
    bool wantsMouse() const override { return YardScene::wantsMouse() && !m_screen.visible(); }

private:
    bool keysTaken() const override { return m_screen.visible(); } // G drops a stack there
    void selftestStep() override;
    void read();      // once a frame: what the pack changes about the devices
    void busyHands(); // before each step: what you can't do with the pack open or a hand on a case
    void openPack(int caseIndex);
    void closePack(); // and back to the game
    void newRaid(u64 seed);
    void endTrip(bool gotOut);
    void tripSelftest();
    void fakeWreck(); // a stand-in for a robot coming apart
    void hud();
    void stageLoot();
    void standAt(const Loot::Case& c, float away = 1.3f);

    LootOptions m_lootOptions;
    LootData m_data;
    std::unique_ptr<Loot> m_loot;
    PackScreen m_screen;
    LootHud m_lootHud;
    std::vector<WatchId> m_lootWatches;

    u64 m_readFrame = ~u64(0);
    bool m_use = false, m_useHeld = false, m_useWas = false; // the use key, or X held on the pad
    bool m_packWas = false;                                  // Tab or View was down
    bool m_padUsed = false;                                  // this hold of X was a use, not a reload
    bool m_padWait = false;                                  // X was down when the pack closed: it has to come up first
    float m_padHold = 0.0f;
    bool m_stagedUse = false;
    int m_wrecks = 0;
    float m_downFor = 0.0f; // s
    bool m_down = false, m_tripOver = false;

    // self-test
    Json m_saved;
    float m_speed = 0.0f;
    int m_count = 0;
};

} // namespace wl
