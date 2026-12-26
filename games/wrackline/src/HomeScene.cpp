#include "HomeScene.h"
#include <SDL3/SDL_timer.h>
#include "DemoAccount.h"
#include "PretendRaid.h"
#include "RaidSea.h"
#include "RaidScene.h"
#include "SettingsPage.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr const char* kFile = "home-test"; // not the file of the real game, see Campaign.h
// A build that had opened a raid before wrote 2 here, else it is 0.
constexpr HomeFile::Versions kVersions{.write = 0, .oldest = 0, .newest = 2};
constexpr int kGameShots = 12;             // staged moments from here on are of the real game
constexpr int kFirstShot = 300, kLastFirstShot = 303; // the pages before the four first raids
constexpr int kWalkShot = 304; // --home-shot 304, along the hall at both speeds
constexpr int kFreshBuildShot = 305, kDemoBuildShot = 306, kMakeRoundsShot = 314, kWorkshopsShot = 318;
constexpr int kTradeShot = 319, kWalkBackShot = 320;
constexpr int kBareGunsmith = 321, kBareBreaker = 322;
constexpr int kTownShots = 20;             // and from here on of the town you walk in
constexpr int kTaleShots = 100;            // and from here on of the ledger
constexpr int kPeopleShots = 200;          // and from here on of the people of the town, 30 later from behind
constexpr int kTalkShots = 260;            // and from here on what they say to you
constexpr float kNewsTime = 6.0f;          // s, PLACEHOLDER: a line over the town
constexpr int kKeyEvery = 4;               // frames from one scripted key to the next

void press(Key key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = key;
    e.key.down = down;
    SDL_PushEvent(&e);
}
} // namespace

std::string HomeScene::testGame() {
    std::string error;
    if (!m_own.items.load(&error)) throw std::runtime_error("the loot files: " + error);
    if (!m_own.market.load(m_own.items, &error)) throw std::runtime_error("the town's files: " + error);
    if (!m_own.looks.load(&error)) throw std::runtime_error("the looks: " + error);
    if (!m_own.skillData.load(&error)) throw std::runtime_error("the skills: " + error);
    if (!m_own.tale.load(m_own.market, &error)) throw std::runtime_error("the story: " + error);
    m_own.home = std::make_unique<Home>(m_own.items);
    m_own.skills = std::make_unique<Skills>(m_own.skillData);
    m_own.holdings = std::make_unique<HomeHoldings>(*m_own.home);
    m_own.town = std::make_unique<Town>(m_own.market, m_own.items, *m_own.holdings);
    m_own.wardrobe = std::make_unique<Wardrobe>(m_own.looks);
    m_own.story = std::make_unique<Story>(m_own.tale, *m_own.town, *m_own.holdings);
    m_own.file = std::make_unique<HomeFile>(app().saves(), kFile, kVersions);
    m_items = &m_own.items;
    m_market = &m_own.market;
    m_home = m_own.home.get();
    m_town = m_own.town.get();
    m_wardrobe = m_own.wardrobe.get();
    m_skillData = &m_own.skillData;
    m_skills = m_own.skills.get();
    m_tale = &m_own.tale;
    m_story = m_own.story.get();
    m_file = m_own.file.get();
    m_file->add(*m_home);
    m_file->add(skillSection(*m_skills));
    m_file->add(townSection(*m_town, [this] { return m_homeOptions.seed ? m_homeOptions.seed : static_cast<u64>(std::random_device{}()); }));
    m_file->add(storySection(*m_story));
    m_file->add(m_wardrobe->section());
    if (m_homeOptions.shot > 0 || m_options.selftest) m_homeOptions.seed = 1; // the same every time
    std::string notice;
    const bool fresh = m_homeOptions.shot > 0 || (m_options.selftest && m_homeOptions.part == 0) || !m_file->exists();
    m_file->startNew();
    // What can't be read stays on the disk as it is, and the new game here is not saved over it.
    if (!fresh && !m_file->load(&error)) notice = "What you own could not be read, and is left as it is: " + error;
    else notice = error;
    if (m_home->callOff()) notice = "That raid was cut short. You have what you set out with.";
    return notice;
}

void HomeScene::onEnter() {
    app().setDebugOverlayVisible(false); // F3 brings the engine stats back
    loadTuning(m_tuning);
    if (!m_options.selftest && m_homeOptions.shot == 0) loadSettings(app(), m_tuning); // the volume and the look speed you chose
    useArt(*this);
    applyUiLook(ui(), "fonts");
    useUiSounds(*this, m_tuning.controls.volume);
    m_rooms.load();
    std::string notice = m_homeOptions.notice;
    if (m_homeOptions.shot >= kGameShots && !real()) { // pictures of the real game: never saved
        Campaign::Data data;
        if (std::string error; !data.load(&error)) throw std::runtime_error("the game's files: " + error);
        m_homeOptions.game = std::make_shared<Campaign>(app().saves(), std::move(data));
        m_homeOptions.game->seed = 1;
        m_homeOptions.game->startEmpty();
        FirstRaids& first = m_homeOptions.game->first;
        if (m_homeOptions.shot < kFirstShot || m_homeOptions.shot > kLastFirstShot) {
            first.skip();
            if (m_homeOptions.shot >= kDemoBuildShot && m_homeOptions.shot <= kWalkBackShot)
                stockDemoAccount(*m_homeOptions.game);
        } else {
            Json j = first.save();
            j["next"] = m_homeOptions.game->data.firsts.raids.at(static_cast<size_t>(m_homeOptions.shot - kFirstShot)).id;
            first.load(j);
        }
    }
    if (real()) {
        Campaign& g = *m_homeOptions.game;
        m_items = &g.data.items;
        m_market = &g.data.market;
        m_home = &g.home;
        m_town = &g.town;
        m_wardrobe = &g.wardrobe;
        m_skillData = &g.data.skills;
        m_skills = &g.skills;
        m_tale = &g.data.story;
        m_story = &g.story;
    } else {
        notice = testGame();
    }

    {
        GraphicsSettings graphics;
        if (const std::string path = settingsPath(app()); !path.empty() && !m_options.selftest && m_homeOptions.shot == 0 && app().config().maxFrames <= 0)
            if (std::ifstream file(path); file) graphics = readGraphics(std::string(std::istreambuf_iterator<char>(file), {}));
        if (!m_options.selftest && m_homeOptions.shot == 0) applyFullscreen(app(), graphics.fullscreen);
        if (m_options.graphics) graphics = *m_options.graphics;
        m_staithe.build(*this, *m_town, m_tuning, graphics, m_wardrobe->dress(), m_homeOptions.arrived);
    }
    buildSigns(); // under the pages

    m_screen.addPage({"Storage", [this](UiNode& parent) { m_storage.build(*this, *m_home, m_tuning, &parent, &app().renderer()); },
                      [this](bool shown) { shown ? m_storage.open() : m_storage.close(); }, [this](Input& in, float dt) { m_storage.update(in, dt); }, false, [this] { return m_storage.ownBack(); }});
    m_screen.addPage({"Upgrades", [this](UiNode& parent) { m_upgrades.build(*this, *m_home, *m_town, m_tuning, parent); },
                      [this](bool shown) { m_upgrades.show(shown); }, [this](Input&, float) { m_upgrades.update(); }, true});
    m_screen.addPage({"Skills", [this](UiNode& parent) { m_skillPage.build(*this, *m_skills, m_tuning, *m_items, parent); },
                      [this](bool shown) { m_skillPage.show(shown); }, [this](Input&, float) { m_skillPage.update(); }, true});
    m_upgrades.changed = [this] { save(); };
    m_upgrades.say = [this](const std::string& text) { m_screen.say(text); };
    m_screen.addPage({"Looks", [this](UiNode& parent) { m_looks.build(*this, *m_home, *m_town, *m_wardrobe, parent, &app().renderer()); },
                      [this](bool shown) { m_looks.show(shown); }, [this](Input& in, float dt) { m_looks.update(in, dt); }, true});
    m_looks.changed = [this] { save(); };
    m_looks.say = [this](const std::string& text) { m_screen.say(text); };
    m_screen.addPage({"Ledger", [this](UiNode& parent) { m_ledger.build(*this, *m_story, parent); },
                      [this](bool shown) { m_ledger.show(shown); }, [this](Input& in, float dt) { m_ledger.update(in, dt); }, true});
    m_ledger.changed = [this] { save(); };
    m_ledger.say = [this](const std::string& text) { m_screen.say(text); };
    m_screen.build(*this, *m_town, {.goOut = [this] { real() ? openOut() : goOut(); }, .closed = [this] { leave(); }, .changed = [this] { save(); }, .leave = real() ? "Main menu" : "Close",
                                    .back = m_staithe.there() ? std::function<void()>([this] { walk(); }) : nullptr,
                                    .nameOf = [this](const std::string& id) { const Townsperson* p = m_tale->person(id); return p ? p->name : std::string(); },
                                    .gear = {&m_tuning, &m_market->gunLevels, &*m_home}});
    m_staithe.keep([this](const std::string& page) { return page == "Out" || m_screen.has(page) || m_homeOptions.shot >= 30; });
    m_storage.useLevels(m_market->gunLevels);
    m_storage.worth = [this](const std::string& item) { return m_screen.worthOf(item); };
    m_storage.wanted = [this](const std::string& item) { return m_screen.wantedFor(item); };
    m_storage.changed = [this] { save(); };
    m_storage.left = [this] { return m_hadFocus && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0; };
    if (!real()) label(m_storage.corner(), "\"Go out\" is a raid nobody plays: the game makes up what you find. F8 starts over. F9 gives you some of everything and 500 chits, to try things.", 16.0f, kSoft);

    m_report = &ui().root().add<UiNode>();
    m_report->layout.absolute = true;
    m_report->setSize(percent(100), percent(100)).setModal(true).setBlocksInput(true);
    flat(*m_report, color::hex(0x1b2226, 1.0f), 0.0f);
    backdrop(*m_report, "scenes/ferry.jpg", {0.5f, 0.45f});
    shade(*m_report, 0.85f);
    UiPanel& p = m_report->add<UiPanel>();
    p.anchorTo(anchor::Center).setPadding(26.0f).setGap(18.0f).setWidth(px(980.0f));
    panelLook(p);
    UiNode& head = p.add<UiNode>();
    plateLook(head);
    head.row().setAlign(UiAlign::Center).setGap(24.0f).setPadding(UiEdges(40.0f, 14.0f));
    vents(head, 44.0f);
    m_reportTitle = &title(head, "", 38.0f, kInk);
    m_reportText = &label(p, "", 21.0f, kCream);
    m_reportThings = &p.add<UiNode>();
    m_reportThings->row().setWrap().setGap(kGap);
    m_reportOn = &button(p, "To High Staithe", 23.0f);
    ceramicLook(m_reportOn->style);
    m_reportOn->onClick([this] {
        m_report->setVisible(false);
        if (m_staithe.there()) m_staithe.body().put(m_staithe.file().back, m_staithe.file().backYaw);
        m_stay = true;
        m_screen.open("Storage");
    });
    m_report->setVisible(false);

    if (real()) {
        RaidPageActions a;
        a.real = true;
        a.choose = [this](Difficulty d) {
            m_homeOptions.game->profile.difficulty = d;
            save();
            openOut(RaidOutFocus::Difficulty);
        };
        a.destination = [this] {
            Campaign& g = *m_homeOptions.game;
            g.uplands = !g.uplands;
            openOut(RaidOutFocus::Destination);
        };
        a.boat = [this](const std::string& at) {
            m_homeOptions.game->boat = at;
            save();
            openOut(RaidOutFocus::Boat);
        };
        a.skipFirst = [this] {
            m_homeOptions.game->first.skip();
            save();
            openOut();
        };
        a.toTown = [this] {
            m_out.close();
            if (!m_staithe.there()) return m_screen.open("Storage");
            if (!m_outFromPages) return walk();
            m_stay = true;
            m_screen.open(m_screen.page());
        };
        a.goOut = [this] { app().setScene(std::make_unique<RaidScene>(RaidOptions{.panel = m_options.panel, .graphics = m_options.graphics, .game = m_homeOptions.game})); };
        a.chart = [this] { openChart(); };
        m_out.build(*this, std::move(a), "the Long Flats");
        m_chart.build(*this, m_notes, {}, [this] {
            Json& kept = m_homeOptions.game->profile.chart;
            if (!kept.is_object()) kept = Json::object();
            kept[m_land->key()] = m_notes.save();
            save();
        });
    }

    papers();
    if (notice.empty() && m_story->unread() > 0 && !m_homeOptions.arrived && m_homeOptions.shot == 0) // also those an older game had in the storage
        notice = m_story->unread() == 1 ? "A sheet in the ledger is still to be read" : std::to_string(m_story->unread()) + " sheets in the ledger are still to be read";
    dress();
    if (m_homeOptions.shot == 0 || m_homeOptions.shot == kTradeShot || m_homeOptions.shot == kWalkBackShot) {
        m_stay = true; // Walk around starts at the entrance, or on the ramp after a raid.
        m_screen.open(m_homeOptions.arrived ? "Storage" : "Trade");
    } else if (m_staithe.there()) walk();
    else m_screen.open();
    if (!notice.empty()) tell(notice);

    for (const char* file : {"data/items.json", "data/containers.json", "data/loot.json", "data/market.json", "data/workshop.json", "data/gun_levels.json", "data/skills.json", "data/story.json", "data/townspeople.json"})
        m_watches.push_back(app().assetWatcher().watch(file, [this, file] {
            LootData items;
            TownData town;
            SkillData skills;
            StoryData tale;
            std::string why;
            if (!items.load(&why) || !town.load(items, &why) || !skills.load(&why) || !tale.load(town, &why)) return tell(std::string(file) + " has a mistake: " + why);
            *m_items = std::move(items);
            *m_market = std::move(town);
            *m_skillData = std::move(skills);
            *m_tale = std::move(tale);
            m_home->fit();
            m_town->fit();
            m_story->fit();
            m_talk = {}; // names and lines may be others now
            m_ledger.dataChanged();
            m_storage.dataChanged();
            tell(std::string(file) + " loaded");
        }));
    if (m_homeOptions.shot > 0) stage();
}

void HomeScene::onExit() {
    app().window().setRelativeMouse(false);
    m_rooms.stop(app().audio());
    for (const WatchId id : m_watches) app().assetWatcher().unwatch(id);
}

// Closing the window: another try, if the last one could not save.
void HomeScene::onQuit() {
    if (m_unsaved) save();
}

void HomeScene::leave() {
    if (m_unsaved) save();
    if (m_unsaved) { // what is not saved is nowhere but here
        m_screen.open();
        return m_screen.say("This could not be saved. It is tried again when you leave, or close the window.");
    }
    if (real()) return app().setScene(std::make_unique<YardScene>(Options{.gadgets = true, .panel = m_options.panel, .graphics = m_options.graphics})); // the main menu
    if (m_homeOptions.back) app().setScene(m_homeOptions.back());
    else app().quit();
}

void HomeScene::papers() {
    const int pages = m_story->pages();
    if (m_story->collect() == 0) return;
    const int found = m_story->pages() - pages;
    tell(found > 1 ? std::to_string(found) + " pages for the ledger lie on your table" : found == 1 ? "A page for the ledger lies on your table" : "Somebody left a note on your table");
}

void HomeScene::save() {
    papers();
    m_staithe.grown(); // it is called after everything that changes the town
    if (m_staithe.there())
        m_talk.check([this](size_t who, const std::string& line) { // something new is said at once
            const std::vector<std::string> now = m_story->lines(m_staithe.file().folk[who].who);
            return !now.empty() && now.back() == m_newest[who] && std::find(now.begin(), now.end(), line) != now.end();
        });
    dress();
    if (m_homeOptions.shot > 0) return;
    std::string error;
    const bool ok = real() ? m_homeOptions.game->save(&error) : m_file->save(&error);
    m_unsaved = !ok && real();
    if (!ok) tell(real() ? error : "Not saved: " + error);
}

void HomeScene::openOut(RaidOutFocus from) {
    const Campaign& g = *m_homeOptions.game;
    const bool changed = !m_written || (m_written->chart() == kUplands) != g.uplands;
    if (changed) m_written = FlatsLand::load("", g.uplands);
    const std::optional<RaidDeal> today = g.deal(*m_written);
    m_land = today ? dealtLand(m_written, *today) : m_written;
    const RaidLand& land = *m_land;
    const RaidRules rules = g.rules();
    const TownHelp help = g.help();
    Pack pack = g.ready();
    const PackCarried carried(pack, *m_items);
    RaidOutInfo o;
    o.uplands = g.uplands;
    o.raid = g.profile.raids + 1;
    for (size_t i = 0; i < kDifficulties; ++i) o.difficulties[i] = {g.uplands ? kSecurityNames[i] : rules.difficulties[i].name, difficultyText(rules.difficulties[i], g.uplands)};
    o.chosen = g.profile.difficulty;
    o.take = carried.lines(toJson(pack.all()));
    o.freeKit = m_home->pack.empty();
    if (const FirstRaid* f = g.first.due()) {
        o.first = f->name;
        o.about = f->about;
        for (const FirstRaid::Goal& goal : f->goals) o.goals.push_back(goal.line);
        o.lent = f->safe;
        o.number = g.first.number();
        o.keys = f->keys;
        const auto all = [](const std::vector<std::string>& names) {
            std::string s;
            for (const std::string& n : names) s += (s.empty() ? "" : ", ") + n;
            return s;
        };
        const std::vector<std::string>& ways = f->goals.back().leave.empty() ? f->exits : f->goals.back().leave;
        o.expect = {{"Machines", f->danger}, {ways.size() > 1 ? "Ways home" : "Way home", all(ways)}, {"The sea is back", "In " + std::to_string(std::lround(rules.rules(g.profile.difficulty).minutes)) + " minutes"}};
    }
    if (!o.lent) o.load = kilos(pack.weight(*m_items)) + " of " + kilos(pack.carries) + " in the pack."; // a lent kit is not yours to weigh
    std::string without = "gun"; // what you may have forgotten
    for (int i = Pack::kGuns; i < Pack::kTool; ++i) {
        const Stack& gun = pack.kit.slots[static_cast<size_t>(i)];
        const ItemDef* d = gun.empty() ? nullptr : m_items->find(gun.item);
        if (!d) continue;
        if (without == "gun") without.clear();
        const Things all = pack.all();
        const bool rounds = gun.rounds > 0 || std::any_of(all.begin(), all.end(), [&](const Thing& t) {
            const ItemDef* ammo = m_items->find(t.stack.item);
            return ammo && std::find(ammo->guns.begin(), ammo->guns.end(), gun.item) != ammo->guns.end();
        });
        if (!rounds) without += (without.empty() ? "rounds for the " : " and the ") + d->name;
    }
    if (!without.empty()) o.load += (o.load.empty() ? "You take no " : " You take no ") + without + ".";
    if (auto at = g.profile.packAt(land, rules)) {
        o.pack = carried.lines(g.profile.pack->things);
        o.packNote = std::string("At ") + [&] {
            const std::string site = land.siteAt(*at);
            if (!site.empty()) return site;
            if (!g.uplands) return std::string("the wall, between two sites");
            return std::string(glm::distance(*at, land.start().position) < 10.0f ? "the south trailhead" : "the marked position on the survey");
        }() + ". It is there in this raid only.";
    }
    if (g.uplands) {
        const double length = rules.timesFor(g.profile.difficulty).length;
        o.word = {"The last shift left its records at Field Lab. Perimeter security is still running."};
        o.forecast = {{"South Trail seals", "with " + clockText(length * (1.0 - Raid::kSouth)) + " left"},
                      {"East Service seals", "with " + clockText(length * (1.0 - Raid::kEast)) + " left"},
                      {"West Service seals", "at zero"}};
    } else if (g.town.number("Forecast", 0.0f) > 0.0f) {
        const Forecast f = forecast(land, rules, g.profile.difficulty);
        char low[64];
        std::snprintf(low, sizeof(low), " to %s, %.1f m", clockText(f.lowTo).c_str(), static_cast<double>(f.lowest));
        o.forecast.push_back({"The raid lasts", clockText(f.length)});
        o.forecast.push_back({"Low water", clockText(f.lowFrom) + low});
        o.forecast.push_back({"Ways out", ""});
        const std::vector<ExitPlace> ways = land.map().exits;
        for (size_t i = 0; i < f.exits.size(); ++i)
            if (const Forecast::Exit& e = f.exits[i]; true) o.forecast.push_back({e.name, ways[i].shut ? "out of order" : e.from >= kNever ? "closed" : e.kind == ExitKind::Hatch ? "always, with a hatch key" : clockText(std::round(e.from)) + " to " + clockText(std::round(e.to))});
        o.forecast.push_back({"The sea is back", ""});
        for (const Forecast::Site& s : f.sites) o.forecast.push_back({s.name, s.floods >= kNever || s.floods >= f.length ? "not in this raid" : clockText(std::round(s.floods))});
    }
    if (today) {
        o.word = today->word;
        std::ptrdiff_t first = 0; // what has its time comes first
        if (g.town.number("Forecast", 0.0f) > 0.0f) // who has the radio knows when, too
            for (const Happening& h : today->happenings) { // as the raid's own clock will show it
                const double left = rules.rules(g.profile.difficulty).minutes * 60.0 - h.from;
                const std::string more = h.kind == HapKind::TestCar ? ", one more way out" : h.kind == HapKind::Convoy ? ", " + h.site + " to " + h.goal : "";
                o.word.insert(o.word.begin() + first++, std::string(hapName(h.kind)) + more + ", with about " + clockText(std::round(left / 60.0) * 60.0) + " left");
            }
    }
    if (help.heavyPatrols) { // a line for each site: "Keelyard: Gantry, Bulwark, 3 Lockers"
        std::vector<std::pair<std::string, std::vector<std::pair<std::string, int>>>> sites;
        for (const HeavyPatrol& p : heavyPatrols(land)) {
            auto s = std::find_if(sites.begin(), sites.end(), [&](const auto& x) { return x.first == p.site; });
            if (s == sites.end()) s = sites.insert(sites.end(), {p.site, {}});
            auto m = std::find_if(s->second.begin(), s->second.end(), [&](const auto& x) { return x.first == p.machine; });
            if (m == s->second.end()) s->second.push_back({p.machine, 1});
            else ++m->second;
        }
        for (const auto& [site, machines] : sites) {
            o.patrols += (o.patrols.empty() ? "" : "\n") + site + ": ";
            for (size_t i = 0; i < machines.size(); ++i) o.patrols += (i ? ", " : "") + (machines[i].second > 1 ? std::to_string(machines[i].second) + " " + machines[i].first + "s" : machines[i].first);
        }
    }
    if (g.town.number("Waiting Boat", 0.0f) > 0.0f)
        for (const ExitPlace& e : land.map().exits)
            if (e.kind == ExitKind::Boat) o.boats.push_back(e.name);
    if (!o.boats.empty() && std::find(o.boats.begin(), o.boats.end(), g.boat) == o.boats.end()) m_homeOptions.game->boat = o.boats.front();
    o.boat = g.boat;
    if (!m_out.visible()) m_outFromPages = m_screen.visible();
    m_screen.close();
    m_out.out(o, from);
    m_tide = g.uplands ? nullptr : std::make_unique<RealTide>(rules, g.profile.difficulty);
    if (changed || !m_chart.ready()) {
        std::string why;
        m_chart.prepare(ChartSheet::load(land.chart(), &why), app().renderer());
        if (!m_chart.ready()) SD_WARN("no map: {}", why);
    }
}

// --- The map ----------------------------------------------------------------------------------

void HomeScene::openChart(bool atOnce) {
    const Json& kept = m_homeOptions.game->profile.chart;
    m_notes.load(kept.is_object() && kept.contains(m_land->key()) ? kept[m_land->key()] : Json());
    m_chart.preview({});
    m_chart.open(atOnce);
}

// It knows no more than you do: the times are those of the forecast.
ChartState HomeScene::chartState() const {
    const Campaign& g = *m_homeOptions.game;
    const RaidRules rules = g.rules();
    const Forecast f = g.uplands ? Forecast{} : forecast(*m_land, rules, g.profile.difficulty);
    const std::vector<ExitPlace> exits = m_land->map().exits;
    const vec3 start = m_land->start().position;
    ChartState s;
    s.head = m_land->about();
    if (s.head.starts_with("the ")) s.head = s.head.substr(4);
    s.line = "Raid " + std::to_string(g.profile.raids + 1) + ", " + rules.rules(g.profile.difficulty).name + ", " + clockText(f.length);
    s.you = {start.x, start.z};
    s.length = f.length;
    s.slackFrom = f.lowFrom;
    s.floodFrom = f.lowTo;
    s.tide = m_tide.get();
    if (g.uplands) {
        s.length = rules.timesFor(g.profile.difficulty).length;
        s.line = "Perimeter lockdown in " + clockText(s.length);
        s.security = ChartState::Security{};
        for (const auto& e : exits)
            s.ways.push_back({e.name, e.name == "South Trail" ? "Footpath" : "Powered gate", e.kind, {e.at.x, e.at.z}, 0.0, s.length * (e.name == "South Trail" ? Raid::kSouth : e.name == "East Service" ? Raid::kEast : 1.0)});
    }
    s.times = g.uplands || g.town.number("Forecast", 0.0f) > 0.0f;
    s.untimed = "A Radio room would tell you the times.";
    for (size_t i = 0; i < f.exits.size() && i < exits.size(); ++i) {
        const Forecast::Exit& e = f.exits[i];
        const bool waits = g.boat == e.name && g.town.number("Waiting Boat", 0.0f) > 0.0f;
        const std::string when = exits[i].shut ? "Out of order" : e.from >= kNever ? "Closed" : e.kind == ExitKind::Hatch ? "With a hatch key" : e.kind == ExitKind::Gate ? "Until " + clockText(std::round(e.to)) : clockText(std::round(e.from)) + " to " + clockText(std::round(e.to));
        const std::string how = exits[i].shut ? "Out of order" : e.kind == ExitKind::Hatch ? "With a hatch key" : e.kind == ExitKind::Gate ? "Until high water" : e.kind == ExitKind::Boat ? "At high water" : "At low water";
        s.ways.push_back({e.name, waits ? s.times ? "Boat, " + when : "Your boat, at high water" : s.times ? when : how, e.kind, {exits[i].at.x, exits[i].at.z}, e.from, e.to, e.from < kNever && e.kind != ExitKind::Hatch});
    }
    for (const RaidLand::Low& l : m_land->sites()) s.sites.push_back({l.name, l.height});
    if (auto at = g.profile.packAt(*m_land, rules)) s.pack = vec2(at->x, at->z);
    if (g.help().heavyPatrols)
        for (const HeavyPatrol& h : heavyPatrols(*m_land)) s.machines.push_back({h.machine, {h.at.x, h.at.z}});
    return s;
}

void HomeScene::goOut() {
    if (m_home->pack.empty()) m_home->freeKit(); // nobody goes out with nothing
    const Pack out = m_home->setOut();
    const auto worth = [this](const std::string& item) { return static_cast<double>(m_market->worthOf(item)); };
    // One seed for each raid of each game, so a raid can't be tried again by loading.
    const u64 seed = Dice(m_town->save()["seed"].get<u64>(), "raid " + std::to_string(m_home->raid())).next();
    const PretendHaul haul = pretendRaid(*m_items, out, seed, {}, worth);
    m_home->comeBack(m_home->raid(), haul.things);
    m_town->raidOver();
    m_skills->earn(pretendDeeds(haul), haul.home);
    save();

    std::string where;
    for (const std::string& s : haul.sites) where += (where.empty() ? "" : " and ") + m_items->sites.at(s).name;
    std::string text = where + ". " + std::to_string(haul.cases) + (haul.cases == 1 ? " case" : " cases") + " opened, " + std::to_string(haul.machines) + (haul.machines == 1 ? " machine" : " machines") + " broken.\n";
    std::map<std::string, int> found;
    for (const Stack& s : haul.found) found[s.item] += s.count;
    std::vector<Stack> things;
    for (const auto& [item, n] : found) things.push_back({.item = item, .count = n});
    text += haul.home ? "You brought home:" : "What you wore and carried is lost. In the dry pouch:";
    showReport(haul.home ? "You came home" : "You went down", things.empty() ? text + " nothing." : text, things);
}

void HomeScene::showReport(const std::string& title, const std::string& text, const std::vector<Stack>& things) {
    m_screen.close();
    m_reportTitle->setText(title);
    m_reportText->setText(text);
    m_reportThings->clearChildren();
    for (const Stack& s : things) {
        SlotBox& slot = m_reportThings->add<SlotBox>();
        slot.show(*m_items, s);
        slot.setFocusable(false);
    }
    m_reportThings->setVisible(!things.empty());
    m_report->setVisible(true);
    ui().setFocus(m_reportOn);
}

void HomeScene::sampleThings(int money) {
    for (const ItemDef& d : m_items->items)
        if (d.id != "small_pack") m_home->add(d.id, d.stack > 1 ? d.stack : 1);
    m_town->earn(money);
}

void HomeScene::update(float dt) {
    if (!m_options.selftest && m_homeOptions.shot == 0) fullscreenShortcut(app());
    Input& in = app().input();
    if (m_options.selftest) selftestStep();
    if (m_homeOptions.shot == kWalkBackShot) {
        const int t = m_frame++;
        if (t == 40) {
            if (UiNode* button = ui().find("home_walk")) button->click();
        }
        if (t == 130 || t == 133) press(SDL_SCANCODE_TAB, t == 130);
        // Longer captures continue around the four sections after returning to the counter.
        constexpr const char* buttons[] = {"home_section_storage", "storage_pack_ammo", "home_section_workshops", "home_section_skills", "home_section_trade"};
        if (t >= 210 && (t - 210) % 55 == 0) {
            const size_t step = static_cast<size_t>((t - 210) / 55);
            if (step < std::size(buttons))
                if (UiNode* button = ui().find(buttons[step])) button->click();
        }
    }
    if (!m_keys.empty() && m_homeOptions.shot > 0) {
        const int t = m_frame++;
        const size_t i = static_cast<size_t>(t / kKeyEvery);
        if (i < m_keys.size() && t % kKeyEvery == 0) press(m_keys[i], true);
        if (i < m_keys.size() && t % kKeyEvery == 3) press(m_keys[i], false);
    }
    if (!real() && m_screen.visible() && !m_ledger.telling() && in.pressed(SDL_SCANCODE_F8)) {
        m_file->startNew();
        save();
        m_screen.open("Trade");
        m_screen.say("A new game");
    }
    if (!real() && m_screen.visible() && !m_ledger.telling() && in.pressed(SDL_SCANCODE_F9)) {
        sampleThings(500);
        save();
        m_screen.say("Some of everything, and 500 chits");
    }
    const std::string before = m_screen.visible() ? m_screen.page() : "";
    if (m_ledger.telling()) m_ledger.update(in, dt); // and nothing else hears the keys
    else m_screen.update(in, dt);
    walkAbout(in, dt);
    if (m_staithe.there() && m_screen.visible()) {
        m_stay &= before.empty() || before == m_screen.page();
        m_staithe.show(m_screen.page(), m_screen.about(), m_screen.free(), m_stay);
    }
    const StaitheFile::Place* near = m_staithe.near();
    m_rooms.update(app().audio(), m_screen.visible() ? m_screen.page() : near && near->page != "Contracts" ? near->page : walking() ? "Trade" : "", m_screen.goingOut() || m_out.visible() || (near && near->page == "Out"), m_tuning.controls.volume, dt);
    if (real() && m_chart.visible()) {
        if (in.pressed(SDL_SCANCODE_M)) m_chart.close();
        else m_chart.update(in, chartState(), dt);
    } else if (real() && m_out.visible()) {
        if (in.pressed(SDL_SCANCODE_M) && m_chart.ready()) openChart();
        else m_out.update();
    }
    m_hadFocus = (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

// --- Walking in the town ---------------------------------------------------------------------

void HomeScene::buildSigns() {
    if (!m_staithe.there()) return;
    Signs& s = m_signs;
    s.dark = &ui().root().add<UiNode>();
    s.dark->layout.absolute = true;
    s.dark->setSize(percent(100), percent(100)).setVisible(false);
    s.all = &ui().root().add<UiNode>();
    s.all->layout.absolute = true;
    s.all->setSize(percent(100), percent(100));
    UiPanel& top = s.all->add<UiPanel>();
    stripLook(top);
    top.anchorTo(anchor::TopLeft, vec2(28.0f, 24.0f)).row().setAlign(UiAlign::Center).setGap(18.0f).setPadding(UiEdges(22.0f, 9.0f));
    s.name = &label(top, "High Staithe", 22.0f, kCream, true);
    s.money = &label(top, "", 19.0f, kSoft);
    s.news = &label(*s.all, "", 21.0f, kCream, true);
    s.news->anchorTo(anchor::Top, vec2(0.0f, 96.0f));
    UiPanel& use = s.all->add<UiPanel>();
    s.use = &use;
    stripLook(use);
    use.anchorTo(anchor::Bottom, vec2(0.0f, -110.0f)).row().setAlign(UiAlign::Center).setGap(16.0f).setPadding(UiEdges(20.0f, 11.0f));
    s.key = &use.add<KeyHints>();
    s.key->size = 22.0f;
    s.what = &label(use, "", 24.0f, kCream, true);
    s.hints = &s.all->add<KeyHints>();
    s.hints->anchorTo(anchor::BottomRight, vec2(-28.0f, -22.0f));
    for (UiLabel* l : {s.name, s.money, s.news, s.what}) l->wrap = false;
    s.said = &s.all->add<UiPanel>();
    stripLook(*s.said);
    s.said->anchorTo(anchor::TopLeft).column().setAlign(UiAlign::Start).setGap(2.0f).setPadding(UiEdges(18.0f, 10.0f)).setBlocksInput(false);
    s.said->setVisible(false);
    s.who = &label(*s.said, "", 17.0f, kSoft);
    s.line = &label(*s.said, "", 21.0f, kCream);
    s.line->layout.maxSize.x = 460.0f;
    s.who->rich = s.line->rich = false;
    s.who->wrap = false;
}

void HomeScene::tell(const std::string& text) {
    if (!walking()) return m_screen.say(text);
    setText(*m_signs.news, text);
    m_signs.newsLeft = kNewsTime;
}

void HomeScene::dress() {
    const auto& on = m_home->pack.kit.slots;
    const std::string& bag = on[Pack::kPack].item;
    const std::string& vest = on[Pack::kVest].item;
    m_staithe.wear(bag == "small_pack" ? PlayerPose::Pack::Small : bag == "pack" ? PlayerPose::Pack::Standard : bag == "big_pack" ? PlayerPose::Pack::Big : PlayerPose::Pack::None,
                   vest.empty() ? 0.0f : vest == "vest_75" ? 75.0f : 50.0f, on[Pack::kBoots].item == "quiet_boots", m_wardrobe->dress());
}

void HomeScene::walk() {
    m_staithe.walk();
    m_walked = 0;
    for (const TownNews& n : m_screen.takeNews()) tell(n.text);
}

void HomeScene::standAt(const std::string& place) {
    if (!m_staithe.there()) return;
    for (const StaitheFile::Place& p : m_staithe.file().places)
        if (p.key == place) m_staithe.body().face(p);
}

void HomeScene::openAt(const StaitheFile::Place& place) {
    if (place.page == "Out") return real() ? openOut() : goOut();
    m_stay = false;
    m_screen.open(place.page);
    m_screen.turnTo(place.detail);
}

void HomeScene::walkAbout(Input& in, float dt) {
    if (!m_staithe.there()) return;
    const bool walks = walking();
    const float dark = m_staithe.dark();
    hear(dt);
    m_signs.dark->setVisible(dark > 0.0f);
    flat(*m_signs.dark, color::hex(0x0c1012, dark), 0.0f);
    if (walks != std::exchange(m_wasWalking, walks)) app().window().setRelativeMouse(walks && !m_options.selftest && m_homeOptions.shot == 0);
    m_signs.all->setVisible(walks);
    m_walked = walks ? m_walked + 1 : 0;
    if (!walks) return m_staithe.input({}, false, {});

    // --- Move and look: as in a raid ---
    const ControlSettings& c = m_tuning.controls;
    const vec2 stick = in.leftStick();
    vec2 move(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + stick.x, in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W) - stick.y);
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    constexpr float kDegreesPerCount = 0.05f; // as in YardScene
    vec2 turn = m_options.selftest || m_homeOptions.shot > 0 ? vec2(0.0f) : vec2(in.mouseDelta().x, -in.mouseDelta().y) * (kDegreesPerCount * c.sensitivity);
    const vec2 right = in.rightStick();
    if (const float amount = glm::length(right); amount > 0.0f) turn += vec2(right.x, -right.y) * (std::min(amount, 1.0f) * c.stickSpeed * dt);
    if (c.invertY) turn.y = -turn.y;
    if (m_homeOptions.shot == kWalkShot) {
        const bool going = m_walked > 24 && m_walked <= 224;
        m_staithe.input({0.0f, going ? 1.0f : 0.0f}, going && m_walked > 124, {});
    } else m_staithe.input(move, in.held(SDL_SCANCODE_LSHIFT) || in.held(SDL_GAMEPAD_BUTTON_LEFT_STICK), turn);

    // --- What is in front of you, and the menus from anywhere ---
    const bool pad = in.lastDevice() == InputDevice::Gamepad;
    const StaitheFile::Place* near = m_staithe.near();
    m_signs.use->setVisible(near != nullptr);
    if (near) {
        setText(*m_signs.key, pad ? "A  " : "E  ");
        setText(*m_signs.what, near->name);
    }
    setText(*m_signs.hints, pad ? "View  menus     L3  hurry" : "Tab or click  menus     Shift  hurry");
    setText(*m_signs.money, m_town->coins(m_town->money()) + (m_town->moraleName().empty() ? "" : "     Morale: " + m_town->moraleName()));
    m_signs.newsLeft -= dt;
    if (m_signs.newsLeft <= 0.0f) setText(*m_signs.news, "");
    if (m_walked < 3) return;
    if (near && (in.pressed(SDL_SCANCODE_E) || in.pressed(SDL_SCANCODE_RETURN) || in.pressed(SDL_GAMEPAD_BUTTON_SOUTH) || in.pressed(SDL_GAMEPAD_BUTTON_WEST))) {
        uiCue("ui_click");
        openAt(*near);
    } else if (in.pressed(SDL_SCANCODE_TAB) || in.pressed(SDL_SCANCODE_ESCAPE) || in.pressed(MouseButton::Left) ||
               in.pressed(SDL_GAMEPAD_BUTTON_BACK) || in.pressed(SDL_GAMEPAD_BUTTON_START)) {
        m_stay = true;
        m_screen.open(m_screen.page()); // the one you had last
    }
}

void HomeScene::hear(float dt) {
    Signs& s = m_signs;
    if (!walking() || !m_staithe.settled()) { // a page is open, or the view is on its way back from one
        m_talk.rest(dt);
        m_staithe.hears({});
        s.saidShare = 0.0f;
        s.said->setVisible(false);
        return;
    }
    const auto& folk = m_staithe.file().folk;
    m_talk.step(m_staithe.neighbours(), dt, [&](size_t who) {
        const std::vector<std::string> now = m_story->lines(folk[who].who);
        m_newest[who] = now.empty() ? "" : now.back();
        return m_story->say(folk[who].who);
    });
    const std::optional<size_t> who = m_talk.who();
    m_staithe.hears(who);
    if (who && (*who != s.of || m_talk.line() != s.line->text())) {
        s.of = *who;
        s.saidShare = 0.0f; // and it is measured before it is seen
        const Townsperson* p = m_tale->person(folk[*who].who);
        setText(*s.who, p ? p->name : "");
        setText(*s.line, m_talk.line());
    }
    const bool fresh = s.saidShare <= 0.0f;
    s.saidShare = math::clamp(s.saidShare + (who ? dt : -dt) / 0.2f, 0.0f, 1.0f);
    s.said->setVisible(s.saidShare > 0.0f);
    s.said->opacity = fresh ? 0.0f : s.saidShare;
    if (s.saidShare <= 0.0f) return;

    const vec2 size(static_cast<float>(app().window().width()), static_cast<float>(app().window().height()));
    const mat4 seen = camera.projection(size.x / std::max(size.y, 1.0f)) * camera.view();
    const auto onScreen = [&](const vec3& top) -> std::optional<Head> {
        constexpr float kHead = 0.27f; // m
        const vec4 a = seen * vec4(top, 1.0f), b = seen * vec4(top - vec3(0.0f, kHead, 0.0f), 1.0f);
        if (a.w <= 0.05f || b.w <= 0.05f) return std::nullopt;
        const auto at = [&](const vec4& c) { return vec2(c.x / c.w * 0.5f + 0.5f, 0.5f - c.y / c.w * 0.5f) * ui().size(); };
        return Head{at(a), std::abs(at(b).y - at(a).y)};
    };
    const std::optional<Head> head = onScreen(m_staithe.overHead(s.of)), you = onScreen(m_staithe.overYou());
    if (!head) return; // behind you by now: it stays where it was
    const vec2 to = you ? captionAt(*head, s.said->rect().size, ui().size(), *you) : captionAt(*head, s.said->rect().size, ui().size());
    s.saidAt = s.saidShare < 1.0f ? to : math::lerp(s.saidAt, to, 1.0f - std::exp(-14.0f * dt)); // no hop when it changes sides
    s.said->layout.offset = s.saidAt;
}

void HomeScene::fixedUpdate(float dt) { m_staithe.fixedUpdate(dt); }

void HomeScene::render(Renderer& renderer, float alpha) {
    if (!m_staithe.there()) return Scene::render(renderer, alpha);
    m_staithe.render(renderer, alpha, math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f));
    if (m_homeOptions.shot >= 20) { // what it costs, beside a picture of it
        const RenderStats& r = renderer.stats();
        SD_INFO("town: {} draws, {} triangles, {} skinned, {} lights with {} shadows, {} draws into shadows, {} of them for the sun, {:.0f} ms", r.drawCalls, r.triangles, r.skinnedDraws, r.lights, r.shadowedLights, r.shadowDraws, r.sunShadowDraws, app().timing().frameSeconds * 1000.0);
    }
}

// --- Screenshots ----------------------------------------------------------------------------

void HomeScene::stage() {
    const auto keys = [this](std::initializer_list<Key> k) { m_keys = k; };
    const auto category = [this](int row) {
        m_screen.open("Build");
        if (row == 0) return;
        m_keys.push_back(SDL_SCANCODE_LEFT);
        m_keys.insert(m_keys.end(), static_cast<size_t>(row), SDL_SCANCODE_DOWN);
        m_keys.push_back(SDL_SCANCODE_RETURN);
    };
    const int n = m_homeOptions.shot;
    if (n == kTradeShot || n == kWalkBackShot) return m_staithe.finish(app().renderer());
    if (n == kBareGunsmith || n == kBareBreaker) { // clean counter views for comparing interfaces
        m_staithe.finish(app().renderer());
        m_screen.open("Trade");
        m_screen.turnTo(n == kBareGunsmith ? "gunsmith" : "breaker");
        ui().root().setVisible(false);
        return;
    }
    if (n >= kFreshBuildShot && n <= kWorkshopsShot) {
        m_staithe.finish(app().renderer());
        if (n > kMakeRoundsShot) {
            constexpr const char* pages[] = {"Storage", "Upgrades", "Skills", "Workshops"};
            return m_screen.open(pages[n - kMakeRoundsShot - 1]);
        }
        standAt("gun_bench");
        if (n == kFreshBuildShot) return category(0);
        if (n < kMakeRoundsShot) return category(n - kDemoBuildShot);
        category(0);
        return keys({SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN});
    }
    if (n == 410) {
        m_homeOptions.game->uplands = true;
        return openOut();
    }
    if (n == kWalkShot) return m_staithe.finish(app().renderer());
    if (n >= kFirstShot && n <= kLastFirstShot) { // what it is about, in place of difficulty and forecast
        m_staithe.finish(app().renderer());
        return openOut();
    }
    if (n >= kTaleShots && n < kPeopleShots) return stageTale();
    if (n == kTownShots || n == kTownShots + 1 || n >= 30) return stageTown();
    if (n >= 2) sampleThings(300);
    if (m_staithe.there()) m_staithe.finish(app().renderer()), m_screen.open();
    switch (n) {
    case 1: break; // a new game
    case 2: m_screen.open("Storage"); break;
    case 3: m_screen.open("Trade"); keys({SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN}); break; // both ways
    case 4: m_screen.open("Trade"); keys({SDL_SCANCODE_X, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN}); break;
    case 5: m_screen.open("Contracts"); break;
    case 6: m_screen.open("Workshops"); keys({SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN}); break;
    case 7: category(0); keys({SDL_SCANCODE_RETURN, SDL_SCANCODE_F}); break; // as many rounds as possible
    case 8: category(7); break; // a drawing
    case 9: category(7); m_keys.insert(m_keys.end(), 2, SDL_SCANCODE_RETURN); break; // and the question
    case 10: goOut(); break;
    case 11: category(4); break; // a barrel and its tiers
    case 12: openOut(); break; // before the first raid: the free kit, and no forecast
    case 13: { // before a later one: everything there is to say
        Campaign& g = *m_homeOptions.game;
        for (const Workshop& w : m_market->workshops)
            while (const WorkshopLevel* next = m_town->next(w.id)) {
                for (const Amount& a : next->cost) m_home->add(a.item, a.count);
                m_town->earn(next->money);
                if (!m_town->upgrade(w.id)) break;
            }
        for (const char* item : {"halyard", "scupper", "pack", "vest_50", "bandage", "decoy_bell", "fog_pot", "halyard_round"})
            for (int i = 0; i < static_cast<int>(m_home->storage.slots.size()); ++i)
                if (m_home->storage.slots[static_cast<size_t>(i)].item == item) {
                    m_home->send({Where::Storage, i}, 60);
                    break;
                }
        g.profile.raids = 11;
        Json home = m_home->save(); // the same number there, for what is dealt
        home["raid"] = 11;
        m_home->load(home);
        g.profile.pack = LostPack{{20.0f, 5.0f, -140.0f}, toJson(Things{{{Where::Kit, Pack::kGuns}, {"scupper", 1, 1}}, {{Where::Pack, 0}, {"scupper_round", 24, 24}}, {{Where::Pack, 1}, {"copper_cable", 3}}}), 11};
        openOut();
        break;
    }
    case 14: m_screen.open("Upgrades"); break; // before the table is there
    case 15: // and with it, three guns raised already
        for (const Amount& a : m_market->gunLevels.table.parts) m_home->add(a.item, a.count);
        m_town->buyTable();
        for (Stack& s : m_home->storage.slots) s.level = s.item == "scupper" ? 2 : s.item == "gaff" ? 3 : s.item == "kedge" ? 4 : 1;
        m_town->news.clear();
        m_screen.open("Upgrades");
        keys({SDL_SCANCODE_RIGHT});
        break;
    case 16: // the map, before there is a Radio room
    case 17: { // and with one, and marks from the raids before
        Campaign& g = *m_homeOptions.game;
        ChartNotes notes;
        if (n == 17) {
            for (const Workshop& w : m_market->workshops)
                while (const WorkshopLevel* next = m_town->next(w.id)) {
                    for (const Amount& a : next->cost) m_home->add(a.item, a.count);
                    m_town->earn(next->money);
                    if (!m_town->upgrade(w.id)) break;
                }
            g.profile.raids = 11;
            g.profile.pack = LostPack{{88.0f, 7.0f, -404.0f}, toJson(Things{{{Where::Pack, 0}, {"scupper_round", 24, 24}}}), 11};
            for (const auto& [sign, at] : {std::pair(Sign::Case, vec2(-170.0f, 84.0f)), {Sign::Cross, vec2(-236.0f, -168.0f)}, {Sign::Danger, vec2(190.0f, 118.0f)}, {Sign::Course, vec2(60.0f, -62.0f)}}) notes.add(sign, at);
        }
        g.profile.chart = Json{{kFlatsLand, notes.save()}};
        openOut();
        openChart(true);
        if (n == 17) m_chart.preview(13.0 * 60.0);
        break;
    }
    case 18:
        m_screen.open("Looks");
        if (m_options.looks.starts_with("set=")) m_looks.previewSet(m_options.looks);
        break;
    case 19: // with something on, bought and tried
        for (const auto& [slot, id] : {std::pair(LookSlot::Arms, "heavy"), std::pair(LookSlot::Legs, "heavy"), std::pair(LookSlot::Plates, "rust"), std::pair(LookSlot::Marks, "sea")})
            if (const LookChoice* c = m_wardrobe->data().find(slot, id)) m_town->earn(c->price), m_wardrobe->put(*c, *m_town);
        m_screen.open("Looks");
        keys({SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT});
        break;
    case 22: // the parts of a gun you take along
    case 23: { // and of one with four places, in the storage, a part on its way
        m_screen.open("Storage");
        const std::string gun = n == 22 ? "halyard" : "longshore";
        const auto& s = m_home->storage.slots;
        const auto at = std::find_if(s.begin(), s.end(), [&](const Stack& x) { return x.item == gun; });
        if (at == s.end()) break;
        Slot place{Where::Storage, static_cast<int>(at - s.begin())};
        for (const char* part : {"halyard_sight_magnified_3", "halyard_barrel_long"}) m_home->fitOn(place, m_items->find(part)->part, part);
        if (n == 22) m_home->send(place, 1), place = {Where::Kit, Pack::kGuns};
        else keys({SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN, SDL_SCANCODE_DOWN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN});
        m_storage.openParts(place);
        break;
    }
    // The skills, 24 to 29: a new game, after one raid, half way, on step 8 of Tech, at step 4, and all of it.
    case 24: m_screen.open("Skills"); break;
    case 25:
        m_skills->earn({3, 2, 0, 1, 1, 6, 1, 3, 1, 2, 1, 2, 1}, true);
        m_screen.open("Skills");
        break;
    case 26:
    case 27:
    case 28:
        m_skills->set(Skill::Mobility, 3, 41.0f), m_skills->set(Skill::Tech, 1, 20.0f), m_skills->set(Skill::Combat, 5, 112.0f);
        m_skills->earn({4, 1, 1, 0, 2, 9, 1, 3, 1, 3, 2, 3, 0}, false);
        m_screen.open("Skills");
        if (n != 26) m_skillPage.choose(Skill::Tech, n == 27 ? 8 : 4);
        break;
    case 29:
        for (const Skill s : {Skill::Mobility, Skill::Tech, Skill::Combat}) m_skills->set(s, kSkillSteps);
        m_screen.open("Skills");
        break;
    default: break;
    }
}

// 20 a new game; 21 with morale and workshops grown; from 30 on: in front of each place in turn; from 50 on: its page.
// 100: a new game. From 101 on: every sheet, in order. 140: the last sheet, 141 with a line chosen, 142 signed.
// 143 to 145: the contracts that carry the story. 146: half of part 2 found. From 150, 160 and 170 on: the endings, step by step.
void HomeScene::stageTale() {
    const int n = m_homeOptions.shot;
    if (m_staithe.there()) m_staithe.finish(app().renderer());
    const auto find = [this](int pages) {
        m_home->add(Story::kPage, pages);
        m_story->collect();
        for (int i = 0; i < 20 && (m_story->unread() > 0 || m_story->collect() > 0); ++i)
            for (const std::string& id : std::vector<std::string>(m_story->sheets())) m_story->read(id);
    };
    const auto deliver = [this](int opens) {
        for (const Contract& c : m_market->contracts)
            if (c.opens == opens) {
                for (const Amount& a : c.wants) m_home->add(a.item, a.count);
                m_town->deliver(c.id);
            }
        m_story->collect();
    };
    if (n > kTaleShots) {
        const int until = n == 143 || n == 146 ? 1 : n == 144 ? 2 : 3;
        for (int act = 1; act <= until; ++act) {
            find(8);
            if (act < until || n < 143 || n > 145) deliver(act + 1);
        }
        if (n == 146) {
            m_home->add(Story::kPage, 4);
            m_story->collect();
        } else find(0);
        m_town->news.clear();
    }
    const auto& ends = m_tale->endings;
    if (n == 142) m_story->sign(ends[1].id);
    m_screen.open(n >= 143 && n <= 145 ? "Contracts" : "Ledger");
    if (n > 100 && n < 140) {
        const size_t i = static_cast<size_t>(n - 101);
        if (i < m_tale->pages.size()) m_ledger.read(m_tale->pages[i].id);
        else if (i - m_tale->pages.size() < m_tale->notes.size()) m_ledger.read(m_tale->notes[i - m_tale->pages.size()].id);
    } else if (n >= 140 && n <= 142) {
        m_ledger.read("form");
        if (n == 141) m_keys = {SDL_SCANCODE_RETURN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN};
    } else if (n >= 150) {
        const size_t e = std::min(static_cast<size_t>((n - 150) / 10), ends.size() - 1);
        m_ledger.tell(ends[e].id, (n - 150) % 10);
    }
}

void HomeScene::stageTown() {
    if (!m_staithe.there()) return;
    const int n = m_homeOptions.shot;
    Campaign& g = *m_homeOptions.game;
    if (n != 20) {
        g.profile.raids = 11;
        sampleThings(300);
        for (const Workshop& w : m_market->workshops)
            while (const WorkshopLevel* next = m_town->next(w.id)) {
                for (const Amount& a : next->cost) m_home->add(a.item, a.count);
                m_town->earn(next->money);
                if (!m_town->upgrade(w.id)) break;
            }
        Json grown = m_town->save();
        grown["morale"] = 60;
        const auto& folk = m_staithe.file().folk;
        if (n >= kPeopleShots && !folk.empty()) folk[static_cast<size_t>(n - kPeopleShots) % 30 % folk.size()].since.grow(grown, *m_market);
        m_town->load(grown);
        m_town->news.clear();
    }
    m_staithe.grown();
    m_staithe.finish(app().renderer());
    const auto& places = m_staithe.file().places;
    if (n >= kTalkShots) return m_staithe.approach(static_cast<size_t>(n - kTalkShots));
    if (n >= kPeopleShots) return m_staithe.visit(static_cast<size_t>(n - kPeopleShots) % 30, n >= kPeopleShots + 30);
    if (n >= 30) {
        const StaitheFile::Place& p = places[static_cast<size_t>(n - 30) % 20 % places.size()];
        m_staithe.body().face(p);
        if (n >= 50) openAt(p);
    }
}

// --- Self-test ------------------------------------------------------------------------------

// Real keys on the real scene: buy, upgrade, build, pack, go out, and find it all again after a restart.
void HomeScene::selftestStep() {
    const int t = m_frame++;
    const auto tap = [&](int at, Key key) {
        if (t == at) press(key, true);
        if (t == at + 1) press(key, false); // before it repeats, however slow the frames are
    };
    const auto check = [&](bool ok, const char* what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_homeOptions.failures;
    };
    const auto end = [&] {
        g_exitCode = m_homeOptions.failures ? 1 : 0;
        SD_INFO("selftest: {}", m_homeOptions.failures ? "FAILED" : "all passed");
        app().quit(g_exitCode);
    };
    // What the file on the disk says is what is shown.
    const auto saved = [&] {
        Home h(*m_items);
        HomeHoldings holdings(h);
        Town town(*m_market, *m_items, holdings);
        HomeFile f(app().saves(), kFile, kVersions);
        f.add(h);
        f.add(townSection(town, [] { return u64(0); }));
        return f.load() && h.save() == m_home->save() && town.save() == m_town->save();
    };
    const auto page = [&](const char* name) { return m_screen.visible() && m_screen.page() == name; };

    if (m_homeOptions.part == 1) {
        if (t < 10) return;
        check(page("Trade") && m_town->raids() == 1 && m_town->level("net_loft") == 1 && saved(), "after a restart the traders open and everything is as it was");
        end();
        m_homeOptions.part = 2;
        return;
    }
    if (m_homeOptions.part > 1) return;

    if (t == 3) {
        check(page("Trade") && !walking(), "a new game opens on the traders");
        if (m_staithe.there()) {
            if (UiNode* button = ui().find("home_walk")) button->click();
            check(walking(), "Walk around takes you into the town");
            m_meetsSince = SDL_GetTicks();
        }
    }
    if (t == 4 && m_staithe.there() && m_meets >= 0) { // the rest waits
        --m_frame;
        if (m_meets == 0 && !m_staithe.settled() && SDL_GetTicks() - m_meetsSince < 20000) return;
        const auto& folk = m_staithe.file().folk;
        const auto goal = std::find_if(folk.begin(), folk.end(), [](const StaitheFile::Person& p) { return p.who == "chandler"; });
        if (m_meets++ == 0) {
            m_staithe.finish(app().renderer());
            m_staithe.approach(static_cast<size_t>(goal - folk.begin()), 3.0f);
            return;
        }
        if (m_meets == 5) check(!m_staithe.neighbours().empty() && !m_talk.who() && !m_signs.said->visible(), "nobody talks to you from afar");
        if (m_meets == 5) {
            press(SDL_SCANCODE_W, true);
            m_meetsSince = SDL_GetTicks();
        }
        const bool there = m_talk.who() && m_signs.saidShare >= 1.0f;
        if (!there && (m_meets <= 5 || SDL_GetTicks() - m_meetsSince < 20000)) return;
        press(SDL_SCANCODE_W, false);
        m_meets = -1;
        check(there, "W leads to somebody who has a word for you");
        if (!there) return;
        const std::string& who = folk[*m_talk.who()].who;
        const std::vector<std::string> lines = m_story->lines(who);
        check(!lines.empty() && m_signs.line->text() == lines.back() && m_signs.who->text() == m_tale->person(who)->name, "it is their newest line, under their name");
        const UiRect r = m_signs.said->rect();
        const auto apart = [&](const UiNode& n) {
            const UiRect& q = n.rect();
            return !n.visible() || r.pos.x + r.size.x <= q.pos.x || q.pos.x + q.size.x <= r.pos.x || r.pos.y + r.size.y <= q.pos.y || q.pos.y + q.size.y <= r.pos.y;
        };
        const vec2 end = r.pos + r.size, all = ui().size();
        check(r.size.x > 50.0f && r.pos.x >= 0.0f && r.pos.y >= 0.0f && end.x <= all.x && end.y <= all.y, "all of it is on the screen");
        check(apart(*m_signs.name) && apart(*m_signs.money) && apart(*m_signs.news) && apart(*m_signs.use) && apart(*m_signs.hints), "and it covers none of the other signs");
        return;
    }
    if (m_staithe.there()) {
        tap(4, SDL_SCANCODE_TAB);
        if (t == 6) check(page("Trade"), "Tab returns to the same traders");
    }
    tap(6, SDL_SCANCODE_Q);
    if (t == 8) {
        if (m_staithe.there()) check(!m_signs.said->visible(), "nobody talks over a page");
        check(page("Storage") && m_storage.visible() && m_home->storage.empty(), "Q turns to the empty storage");
        for (const Amount& a : m_town->next("net_loft")->cost) m_home->add(a.item, a.count + 10);
        m_home->add("wiring", 5);
        m_home->add("bodkin", 1);
    }
    tap(10, SDL_SCANCODE_2); // guns only
    tap(20, SDL_SCANCODE_E);
    if (t == 28) check(m_home->pack.kit.slots[Pack::kGuns].item == "bodkin" && saved(), "E takes a gun along from the storage page");

    tap(30, SDL_SCANCODE_W);
    if (t == 38) check(page("Trade") && !m_storage.visible(), "W turns the page, and the storage is shut");
    tap(41, SDL_SCANCODE_RETURN);
    tap(50, SDL_SCANCODE_E);
    if (t == 60) check(m_town->money() < m_market->rules.startMoney && saved(), "Enter lays one on the table, E buys it, and it is saved");
    if (t == 60) m_town->earn(100);

    tap(62, SDL_SCANCODE_W);
    tap(70, SDL_SCANCODE_W);
    if (t == 78) check(page("Workshops"), "two pages on are the workshops");
    tap(80, SDL_SCANCODE_RIGHT);
    tap(90, SDL_SCANCODE_RETURN);
    if (t == 98) check(m_town->level("net_loft") == 1 && saved(), "Enter builds the Net loft");

    tap(100, SDL_SCANCODE_W);
    tap(110, SDL_SCANCODE_RETURN);
    tap(120, SDL_SCANCODE_RETURN);
    if (t == 128) check(page("Build") && m_home->count("bodkin_round") == 24 && saved(), "and rounds are made at the bench");

    tap(130, SDL_SCANCODE_G);
    tap(140, SDL_SCANCODE_RETURN);
    if (t == 150) check(m_report->visible() && !m_screen.visible() && m_town->raids() == 1 && saved(), "G and Enter go out, and what came of it is told");
    tap(152, SDL_SCANCODE_RETURN);
    if (t == 162) {
        check(page("Storage") && !m_report->visible() && !m_home->out(), "Enter opens storage after the report");
        HomeOptions next = m_homeOptions;
        next.part = 1;
        app().setScene(std::make_unique<HomeScene>(m_options, next));
    }
}

} // namespace wl
