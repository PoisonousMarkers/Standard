#pragma once
// A raid on the screen: everything of the yard's scene and the pack (PackScene.h) on the raid's ground, with
// RaidGame running it, its own pages, and the file that a raid is saved in. The rules are in Raid.h, the numbers
// in RaidRules.h.
#include "Campaign.h"
#include "ChartPage.h"
#include "Ears.h"
#include "PackScene.h"
#include "RaidGame.h"
#include "RaidHud.h"
#include "RaidProps.h"
#include "HappeningView.h"
#include "RaidDeal.h"
#include "RaidSounds.h"
#include "SiteView.h"
#include <functional>

namespace wl {

struct RaidOptions {
    bool selftest = false;
    int shot = 0; // a staged moment for screenshots, see stage(); nothing is read or saved
    bool panel = false; // of the yard, for the way back there
    std::string robots = {}; // "skua,mantlet": these stand on the posts of the raid (Roster.h)
    std::string guns = {}; // to try them: what RaidGame::withGuns puts with your things
    std::string skills = {}; // to try them: "8,8,8" are the steps of Mobility, Tech and Combat
    bool uplands = false;
    bool flats = false; // the next raid is on the real Flats; one you are in goes on where it is
    std::string siteShot = {}; // "cable-halls:yard, flats:giant" or "all", pictures that a site's file asks for: only what the place looks like
    std::string view = {}; // "x y z x y z fov minute, ...": such pictures from anywhere on the Flats, called view_1 and so on
    std::string fxAt = {}; // with those: "shell, splash": these moments are played where each of the views looks, pictures at set times
    int drawn = 2; // so many frames of each picture are drawn: 2 for a look, 16 for the edges as in the game
    std::string picturesTo = {}; // where they go, one after the other: a folder, or the file for one; "": the first stays on the screen
    std::optional<RaidGame::Kit> setOut = {}; // at once, with this
    bool now = false; // no start page: on with the raid you are in, or a new one with the free kit
    int weather = -1;   // as in the yard's Options
    std::optional<float> beside; // the same
    float skyAt = -1.0f;
    std::optional<GraphicsSettings> graphics; // as in the yard's Options
    std::string screen;
    std::string looks; // as in Options; the real game has its own
    bool graphicsPage = false;
    int deal = 0; // on the Flats: as this raid of a game is dealt (RaidDeal.h), 1 and up; 0: as the ground is written down
    u32 seed = 0; // of the raid, its cases and its machines; 0: another one each time
    std::shared_ptr<Campaign> game = nullptr; // the real game: straight into the raid it is in or goes out to, and home after it
};

class RaidScene : public PackScene {
public:
    explicit RaidScene(RaidOptions o);
    void onEnter() override;
    void onQuit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    Tuning* tuning() override { return nullptr; } // the difficulty is on it, so it is not for changing and saving

public:
    // For the self-tests from outside (LoopTest.h, FlatsTest.h).
    RaidGame& game() { return *m_game; }
    Campaign* campaign() { return m_campaign.get(); }
    bool playing() const { return m_page == Page::Play; }
    std::function<void(Camera&)> watch; // for films: where it is seen from instead of from behind you, without the HUD
    bool paused() const { return m_page == Page::Pause; }
    bool reporting() const { return m_page == Page::End; }
    const std::optional<RaidResult>& result() const { return m_result; }
    // What a teaching raid, or a contract, asks of you now, in a corner of the display until the next call; `at`: where
    // it is, for the compass and a mark over it. Nothing sets one yet.
    void setTask(std::optional<RaidHudState::Task> task, std::optional<vec3> at = {}) { m_task = std::move(task), m_taskAt = at; }
    bool starting() const { return m_page == Page::Start; }
    bool searching() const { return m_screen.visible(); } // the pack is open, or a case
    ChartPage& chart() { return m_chart; }
    ChartNotes& chartNotes() { return m_notes; }
    bool rideThere(size_t exit) const { return m_props.rideThere(exit); } // a car or boat to be seen

private:
    enum class Page { Start, Arrive, Play, Pause, Ending, End }; // Arrive: the ground is still coming in. Ending: a moment to see it before the last page

    // What the yard's scene asks
    Dress looks() const override;
    Sim& makeSim(u32 seed) override;
    SkyClock skyClock() const override;
    bool dealtOnly() const { return !real() && (m_how.deal > 0 || (m_raidShot >= 70 && m_raidShot <= 79)); } // no ways out before a raid
    bool m_built = false; // the ways out and the sea
    ExitMotion m_motion;
    void triggerExit(const RaidEvent& e);
    void depart();
    void frameExit();
    void dressPose(PlayerPose& p, float alpha) override;
    void buildProps();
    void placeProps(bool jump); // the raid's, where they are now // once the raid is there: its ways out are its own
    void opened() override;
    bool restarts() const override { return false; } // what happens in a raid has happened
    bool testKeys() const override { return !real(); }
    bool menuOpen() const override { return (m_page != Page::Play && m_page != Page::Ending); }
    Soundscape::Place soundPlace() const override { return m_page == Page::Start ? Soundscape::Place::Menu : m_page == Page::End ? Soundscape::Place::Over : YardScene::soundPlace(); }
    Sounds::Tail shotTail() const override { return RaidSounds::tailOf(m_raidSounds.space()); }
    void openMenu(bool mainMenu) override;
    void closeMenus() override;
    bool covered() const override { return PackScene::covered() || m_chart.visible(); }
    void uncover() override { m_chart.close(); }
    bool viewHolds() const override { return m_chart.ready(); }
    bool useTaken() const override { return !m_game->prompt().empty() || m_game->loot().target().type != Loot::Target::Type::None; }
    void draw(float alpha, float dt) override;
    void updateHud(float dt) override;
    void fillHud(HudState& s) override;
    const TownData& prices() override { return real() ? m_campaign->data.market : PackScene::prices(); }

    // Pages and what their buttons do
    void openStart(bool keepFocus = false);
    void openEnd();
    enum class Which { Found, Own, All }; // All: but not the free kit
    std::vector<RaidEndInfo::Thing> summed(const Json& things, Which which); // one for each item, with what it is worth in town
    void openChart(bool atOnce = false); // the map
    void stepChart(float dt);
    void readChart(); // your marks, out of the file
    ChartState chartState() const;
    RaidProfile& profile() { return real() ? m_campaign->profile : m_profile; }
    void goPlay();
    void arrive(); // the same, once the ground is there
    void begin();   // the real game's raid
    void setOut(RaidGame::Kit kit);
    void started(); // after either
    void goOn();
    void halt(Page page); // nothing moves behind a page

    bool real() const { return m_campaign != nullptr; }
    void leaveTo(const std::string& notice = {}); // High Staithe
    void save(bool playing = false); // playing: without waiting for the disk; every page that opens saves again and says what is wrong
    void finish(); // the raid has just ended
    const FirstRaid* first() const; // null: a usual raid
    void hearTown();
    void stepFirst(float dt);
    void takeEvents();
    RaidHudState::Spot spot(const vec3& p) const; // for the compass and the mark over it
    void stage();                       // --raid-shot
    void lineShot();                    // 32 and 33: the line gun
    void stageFirst(const std::function<void(float, bool)>& run, const std::function<void(const vec3&, float, float)>& stand); // 50 to 59
    void stageFlats();                  // 150 to 164: on the real Flats, with all that is on the screen
    void stageChart();                  // 60 and up: the map
    void stageNews();                   // 70 and up: what happens in a raid (NewsShots.cpp)
    void stageTracks();                 // 40 and up: footprints and tyre tracks (MarkShots.cpp)
    void stageEars();                   // 50 to 53
    void viewMarks() override;
    void showPicture();                 // --site-shot: the next of them
    void takePictures();
    void playMoments();                 // --fx-at
    void selftestStep() override;       // --selftest

    // The ground (RaidLand.h)
    bool elsewhere() const; // the next raid is on other ground than this
    void change(std::optional<RaidGame::Kit> setOut); // to that ground
    std::string where(const vec3& p) const;
    std::optional<RaidDeal> dealt(const std::function<bool(RaidDeal&)>& take = {}) const; // --deal; the first one from that number on that `take` takes

    RaidOptions m_how;
    LandRef m_land;
    std::unique_ptr<SiteView> m_sites; // none on the grey ground
    std::vector<FlatsLand::Picture> m_pictures; // --site-shot
    std::vector<SiteFile::Shot> m_views;        // --view
    size_t m_picture = 0;
    int m_pictureFrame = 0;
    std::vector<std::string> m_moments; // --fx-at
    size_t m_moment = 0;
    const SiteFile::Shot* m_siteShot = nullptr; // the one of them you see
    int m_raidShot;
    bool m_controlFilm = false;
    Device frameControl();
    int m_actionStep = 0; // of the pictures with the line gun or a kick
    bool m_showAll = false; // screenshots: as if the key for all ways out were held
    LootData m_data;
    SkillData m_skillData; // for --skills; the real game has its own
    std::unique_ptr<Skills> m_tried;
    RaidRules m_rules;
    std::unique_ptr<RaidGame> m_game;
    std::shared_ptr<Campaign> m_campaign; // only in the real game: it has the file, in place of the two below
    std::unique_ptr<RaidStore> m_store; // none for screenshots
    RaidProfile m_profile;
    RaidProps m_props;
    HappeningView m_happeningView;
    RaidSounds m_raidSounds;
    RaidHud m_raidHud;
    RaidPages m_pages;
    std::optional<RaidHudState::Task> m_task;
    std::optional<vec3> m_taskAt;
    std::shared_ptr<HudHazard> m_hazard;             // the map's own, on the display of this raid
    ChartPage m_chart;
    ChartNotes m_notes; // what is drawn on it
    std::vector<RaidHudState::Exit> m_exits; // as the HUD tells of them
    float m_chartHealth = 0.0f; // when it was opened: a hit puts it away
    bool m_viewWas = false;
    Ears m_ears;         // what you hear, and its marks

    Page m_page = Page::Start;
    bool m_skip = false, m_hurt = false;
    std::string m_saveError, m_error; // m_error: said once, on the start page
    float m_arriving = 0.0f; // s
    float m_sinceSave = 0.0f, m_ending = 0.0f;
    std::optional<RaidResult> m_result;
    RaidReport m_report; // the real game's
    bool m_freeKit = false, m_oldPackGone = false;
    int m_oldPackRaid = 0;

    // self-test
    int m_frame = 0, m_round = 0, m_sub = 0;
    std::vector<std::pair<int, int>> m_releases; // key, frame it is let go on
    u64 m_stepsWas = 0;
    double m_secondsWas = 0.0, m_phaseTime = 0.0;
    float m_waterWas = 0.0f;
    vec3 m_feetWas{0.0f};
    std::string m_found; // what the supply case had
    int m_foundWas = 0;
    Json m_resumed;
};

} // namespace wl
