#pragma once
// High Staithe between raids: the storage, traders, contracts, workshops and building. In the real game "Go out"
// leads to a page about the raid ahead and then to that raid. On its own (--home), to try things, it has a file of
// its own and a raid that nobody plays (PretendRaid.h).
#include "Campaign.h"
#include "ChartPage.h"
#include "FlatsLand.h"
#include "HomeScreen.h"
#include "ItemUi.h"
#include "RaidHud.h"
#include "SkillScreen.h"
#include "StorageScreen.h"
#include "TownSounds.h"
#include "UpgradeScreen.h"
#include "YardScene.h"

namespace wl {

struct HomeOptions {
    bool on = false;
    u64 seed = 0; // of a new game. 0: another one each time
    int shot = 0; // a staged moment for screenshots, 1..15 and 20..24
    int part = 0, failures = 0; // the self-test goes through two scenes
    std::function<std::unique_ptr<Scene>()> back; // where "Close" leads. Nothing: out of the game
    std::shared_ptr<Campaign> game = nullptr; // the real game
    std::string notice = {};                  // said when it opens
};

class HomeScene : public Scene {
public:
    HomeScene(Options o, HomeOptions home) : m_options(o), m_homeOptions(std::move(home)) {}
    void onEnter() override;
    void onQuit() override;
    void onExit() override;
    void update(float dt) override;

    // For the self-test of the whole game (LoopTest.h).
    const HomeScreen& screen() const { return m_screen; }
    bool goingOut() const { return m_out.visible(); } // the page before a raid is open
    ChartPage& chart() { return m_chart; }
    Campaign* campaign() { return m_homeOptions.game.get(); }

private:
    bool real() const { return m_homeOptions.game != nullptr; }
    std::string testGame(); // its own things and file; gives what there is to say
    void save();
    void leave();
    void goOut();      // the raid nobody plays
    void openOut(RaidOutFocus from = RaidOutFocus::Go); // the page before a real one
    void openChart(bool atOnce = false); // the map of where the next raid goes
    ChartState chartState() const;
    void showReport(const std::string& title, const std::string& text, const std::vector<Stack>& things);
    void sampleThings(int money);
    void stage();        // --home-shot
    void selftestStep(); // --selftest

    Options m_options;
    HomeOptions m_homeOptions;
    Tuning m_tuning;
    // Only without a real game: everything it would have.
    struct Own {
        LootData items;
        TownData market;
        SkillData skillData;
        std::unique_ptr<Skills> skills;
        std::unique_ptr<Home> home;
        std::unique_ptr<HomeHoldings> holdings;
        std::unique_ptr<Town> town;
        std::unique_ptr<HomeFile> file;
    };
    Own m_own;
    // The real game's, or the ones above.
    LootData* m_items = nullptr;
    TownData* m_market = nullptr;
    Home* m_home = nullptr;
    Town* m_town = nullptr;
    SkillData* m_skillData = nullptr;
    Skills* m_skills = nullptr;
    HomeFile* m_file = nullptr; // null in the real game: Campaign::save
    bool m_unsaved = false;     // the last try failed
    RaidPages m_out;
    ChartPage m_chart;
    ChartNotes m_notes; // what is drawn on it
    std::unique_ptr<RaidTide> m_tide; // of the difficulty chosen
    LandRef m_land; // where the next raid goes; read when it is first asked about
    StorageScreen m_storage;
    UpgradeScreen m_upgrades;
    SkillScreen m_skillPage;
    HomeScreen m_screen;
    TownSounds m_rooms;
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
