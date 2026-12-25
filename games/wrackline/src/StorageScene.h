#pragma once
// The storage on its own (--storage), to try it: sort what you own, choose what to take, set out to the yard
// with it, and come back with what you found or without what you lost. The real home base replaces this scene;
// the yard stands in for a raid.
#include "LootScene.h"
#include "StorageScreen.h"
#include "TownSounds.h"

namespace wl {

class StorageScene : public Scene {
public:
    // `back`: the raid you return from, with what comes home of it.
    StorageScene(Options o, LootOptions loot, std::shared_ptr<Trip> back = nullptr) : m_options(o), m_loot(std::move(loot)), m_back(std::move(back)) {}
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;

private:
    void sampleThings();
    void setOut();
    void save();
    void stage();        // --storage-shot
    void selftestStep(); // --selftest

    Options m_options;
    LootOptions m_loot;
    std::shared_ptr<Trip> m_back;
    LootData m_data;
    Tuning m_tuning;
    std::unique_ptr<Home> m_home;
    std::unique_ptr<HomeFile> m_file;
    StorageScreen m_screen;
    TownSounds m_rooms;
    UiButton* m_go = nullptr;
    std::vector<WatchId> m_watches;
    bool m_hadFocus = false;

    int m_frame = 0; // self-test
};

} // namespace wl
