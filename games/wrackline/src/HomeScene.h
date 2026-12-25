#pragma once
// High Staithe between raids. You walk about the town (StaitheView.h) and open the pages where they belong: the
// storage, traders, contracts, workshops and building; Tab opens them from anywhere. In the real game "Go out"
// leads to a page about the raid ahead and then to that raid. On its own (--home), to try things, it has a file of
// its own and a raid that nobody plays (PretendRaid.h).
#include "Campaign.h"
#include "ChartPage.h"
#include "Fittings.h"
#include "FlatsLand.h"
#include "HomeScreen.h"
#include "ItemUi.h"
#include "LedgerScreen.h"
#include "LookScreen.h"
#include "RaidHud.h"
#include "SkillScreen.h"
#include "StaitheView.h"
#include "StorageScreen.h"
#include "TownSounds.h"
#include "UpgradeScreen.h"
#include "YardScene.h"
#include <map>

namespace wl {

struct HomeOptions {
    bool on = false;
    u64 seed = 0; // of a new game. 0: another one each time
    int shot = 0; // a staged moment for screenshots, 1..29; 20, 21 and from 30 on: walking in the town; from 100 on: the ledger; from 200 on: the people
    bool arrived = false; // you come from a raid, so you stand on the ramp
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
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;

    // For the self-test of the whole game (LoopTest.h).
    bool walking() const { return m_staithe.walking() && !m_screen.visible() && !m_out.visible() && !m_report->visible(); }
    const HomeScreen& screen() const { return m_screen; }
    bool goingOut() const { return m_out.visible(); } // the page before a raid is open
    ChartPage& chart() { return m_chart; }
    float steps() { return m_staithe.there() ? glm::length(m_staithe.body().motor().feet() - m_staithe.file().start) : 0.0f; } // m from where you began
    void standAt(const std::string& place); // in front of it
    std::string offered() const { return m_staithe.near() ? m_staithe.near()->key : std::string(); } // what E would open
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
    void walk();         // no page is open any more
    void openAt(const StaitheFile::Place& place);
    void walkAbout(Input& in, float dt); // keys, and what the screen says meanwhile
    void buildSigns();
    void hear(float dt);                 // somebody near you has a word for you
    void tell(const std::string& text);  // on the page, or over the town while you walk
    void papers();                       // what is new of the story comes to your table
    void dress();                        // you wear what is packed
    void stage();        // --home-shot
    void stageTown();
    void stageTale();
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
        LookData looks;
        std::unique_ptr<Wardrobe> wardrobe;
        StoryData tale;
        std::unique_ptr<Story> story;
        std::unique_ptr<HomeFile> file;
    };
    Own m_own;
    // The real game's, or the ones above.
    LootData* m_items = nullptr;
    TownData* m_market = nullptr;
    Home* m_home = nullptr;
    Town* m_town = nullptr;
    Wardrobe* m_wardrobe = nullptr;
    SkillData* m_skillData = nullptr;
    Skills* m_skills = nullptr;
    StoryData* m_tale = nullptr;
    Story* m_story = nullptr;
    HomeFile* m_file = nullptr; // null in the real game: Campaign::save
    bool m_unsaved = false;     // the last try failed
    RaidPages m_out;
    ChartPage m_chart;
    ChartNotes m_notes; // what is drawn on it
    std::unique_ptr<RaidTide> m_tide; // of the difficulty chosen
    LandRef m_written, m_land; // where the next raid goes; read when it is first asked about. The second is as it is in that raid
    StorageScreen m_storage;
    UpgradeScreen m_upgrades;
    LookScreen m_looks;
    SkillScreen m_skillPage;
    LedgerScreen m_ledger;
    HomeScreen m_screen;
    TownSounds m_rooms;
    StaitheView m_staithe;
    // Over the town while you walk.
    struct Signs {
        UiNode *all = nullptr, *use = nullptr, *dark = nullptr;
        UiLabel *name = nullptr, *money = nullptr, *news = nullptr, *what = nullptr;
        KeyHints *key = nullptr, *hints = nullptr;
        float newsLeft = 0.0f; // s
        UiPanel* said = nullptr; // what somebody near you says, by their head
        UiLabel *who = nullptr, *line = nullptr;
        size_t of = 0;           // of the town's folk
        float saidShare = 0.0f;  // 0..1: how much of it is there
        vec2 saidAt{0.0f};
    } m_signs;
    StaitheTalk m_talk;
    std::map<size_t, std::string> m_newest; // line each had when they last spoke; by StaitheFile::folk
    bool m_stay = false;     // the page was opened from anywhere, so the first one doesn't take you with it
    bool m_outFromPages = false; // the page before a raid was opened from one of them, not from the ramp: back leads there
    bool m_wasWalking = false;
    int m_walked = 0;        // frames since the last page was shut: its Esc is not one for the town
    UiNode *m_report = nullptr, *m_reportThings = nullptr;
    Title* m_reportTitle = nullptr;
    UiLabel* m_reportText = nullptr;
    UiButton* m_reportOn = nullptr;
    std::vector<WatchId> m_watches;
    bool m_hadFocus = false;

    int m_frame = 0;
    int m_meets = 0; // frames of the self-test on the way to somebody. -1: it has met them
    unsigned long long m_meetsSince = 0; // milliseconds: when it started to walk
    std::vector<Key> m_keys; // to be pressed one after another, for screenshots and the self-test
};

} // namespace wl
