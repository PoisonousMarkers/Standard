#pragma once
// High Staithe on its own (--home), to try the time between raids: the storage, traders, contracts, workshops and
// building. "Go out" is a raid that nobody plays (PretendRaid.h); the real one goes in its place.
#include "Home.h"
#include "HomeScreen.h"
#include "ItemUi.h"
#include "StorageScreen.h"
#include "UpgradeScreen.h"
#include "YardScene.h"

namespace wl {

struct HomeOptions {
    bool on = false;
    u64 seed = 0; // of a new game. 0: another one each time
    int shot = 0; // a staged moment for screenshots, 1..13
    int part = 0, failures = 0; // the self-test goes through two scenes
    std::function<std::unique_ptr<Scene>()> back; // where "Close" leads. Nothing: out of the game
};

class HomeScene : public Scene {
public:
    HomeScene(Options o, HomeOptions home) : m_options(o), m_homeOptions(home) {}
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;

private:
    void save();
    void leave();
    void goOut();
    void showReport(const std::string& title, const std::string& text, const std::vector<Stack>& things);
    void sampleThings(int money);
    void stage();        // --home-shot
    void selftestStep(); // --selftest

    Options m_options;
    HomeOptions m_homeOptions;
    LootData m_items;
    TownData m_townData;
    Tuning m_tuning;
    std::unique_ptr<Home> m_home;
    std::unique_ptr<HomeHoldings> m_holdings;
    std::unique_ptr<Town> m_town;
    std::unique_ptr<HomeFile> m_file;
    StorageScreen m_storage;
    UpgradeScreen m_upgrades;
    HomeScreen m_screen;
    UiNode *m_report = nullptr, *m_reportThings = nullptr;
    Title* m_reportTitle = nullptr;
    UiLabel* m_reportText = nullptr;
    UiButton* m_reportOn = nullptr;
    std::vector<WatchId> m_watches;
    bool m_hadFocus = false;

    int m_frame = 0;
    std::vector<Key> m_keys; // to be pressed one after another, for screenshots and the self-test
};

} // namespace wl
