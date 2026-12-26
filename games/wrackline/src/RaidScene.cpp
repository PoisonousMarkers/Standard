#include "RaidScene.h"
#include "audio/AudioComponents.h"
#include "core/Profile.h"
#include "GunLevels.h"
#include "HomeScene.h"
#include "HudHazard.h"
#include "Steps.h"
#include "Machine.h"
#include "Roster.h"
#include "SessionLog.h"
#include <SDL3/SDL_events.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>
#include <sstream>
#include <stdexcept>

namespace wl {

namespace {

constexpr float kSeeTheEnd = 2.0f; // seconds
constexpr float kDarkRoom = 0.76f, kDimRoom = 0.5f; // how much of the light of the sky is missing in the rooms of the sites
constexpr int kFirstShots = 110, kLastFirstShot = 119; // staged moments of the first raids of the real game
constexpr int kKickShot = 166, kBareKickShot = 167;
constexpr int kRepairShot = 168, kNoPlateShot = 169, kExitGuideShot = 170;
constexpr int kRifleShot = 173; // demo rifle, from rest to running and aiming
constexpr int kBareField = 171, kBareCauseway = 172; // matching views for UI reviews
constexpr int kLineShot = 37, kLineAims = 38; // the line gun, on the Flats

constexpr int kPondsEbb = 201, kPondsHigh = 202, kPumpWalk = 203, kBankWalk = 204, kBankRun = 205;
bool pondsShot(int shot) { return shot == kPondsEbb || shot == kPondsHigh; }

constexpr int kSiteShot = 99; // as a --raid-shot

// The engine takes the echo from the zones of the world: one is enough, everywhere, set to the room you are in.
void setEcho(World& world, const ReverbParams& echo) {
    if (world.view<ReverbZone>().empty()) world.add<ReverbZone>(world.create("Echo"), ReverbZone{.shape = ReverbZone::Shape::Sphere, .radius = 1.0e5f});
    for (auto [e, zone] : world.view<ReverbZone>().each()) zone.decay = echo.decay, zone.wet = echo.wet, zone.damping = echo.damping;
}

} // namespace

// --- Setting up -------------------------------------------------------------------------------

RaidScene::RaidScene(RaidOptions o)
    : PackScene({.selftest = o.selftest, .shot = !o.siteShot.empty() || !o.view.empty() ? kSiteShot : o.shot > 0 ? o.shot : -1, .beside = o.beside, .gadgets = true, .panel = o.panel, .weather = o.weather, .skyAt = o.skyAt, .graphics = o.graphics, .looks = o.looks, .screen = o.screen, .graphicsPage = o.graphicsPage}), m_how(o), m_raidShot(o.siteShot.empty() && o.view.empty() ? o.shot : kSiteShot), m_campaign(std::move(o.game)) {}

void RaidScene::onEnter() {
    std::string error;
    if (!m_data.load(&error)) throw std::runtime_error("the loot files: " + error);
    if (m_raidShot >= kFirstShots && m_raidShot <= kLastFirstShot) { // never saved
        Campaign::Data data;
        if (!data.load(&error)) throw std::runtime_error("the game's files: " + error);
        m_campaign = std::make_shared<Campaign>(app().saves(), std::move(data));
        m_campaign->seed = 1;
        m_campaign->startEmpty();
        constexpr const char* kOf[] = {"causeway", "causeway", "causeway", "drover", "drover", "drover", "way_back", "way_back", "way_back", "whole_tide"};
        m_campaign->first.load({{"next", kOf[m_raidShot - kFirstShots]}, {"known", Json::array()}, {"said", Json::object()}, {"did", Json::array()}, {"walked", 0.0f}, {"hint", ""}, {"hintTime", 0.0f}});
    }
    if (real()) m_rules = m_campaign->rules(); // with what the workshops change
    else loadRaidRules(m_rules);
    PackScene::onEnter();
    if (const auto* land = dynamic_cast<const FlatsLand*>(m_land.get())) { // the halls and holds that no sky gets into
        std::vector<SkyRoom> rooms;
        for (const SiteFile& site : land->files())
            for (const SiteFile::Room& r : site.rooms) rooms.push_back({{r.lo, r.hi}, r.mood == "dark" ? kDarkRoom : kDimRoom, r.mood == "dark" ? 0.4f : 0.25f, r.lo.y > site.at.y + 0.2f ? 0.0f : 3.0f});
        m_weather.setRooms(std::move(rooms));
    }
    m_sounds.setSurface([this](const FxEvent& e) { return surfaceAt(*m_sim, e.position); });
}

namespace {
// --view: eight numbers for each picture, with commas between the pictures.
std::vector<SiteFile::Shot> viewsOf(const std::string& list, std::string& why) {
    std::vector<SiteFile::Shot> out;
    std::istringstream all(list);
    for (std::string one; std::getline(all, one, ',');) {
        SiteFile::Shot v;
        std::istringstream in(one);
        if (!(in >> v.eye.x >> v.eye.y >> v.eye.z >> v.look.x >> v.look.y >> v.look.z >> v.fov >> v.minute)) {
            why = "--view: eight numbers for a picture, eye x y z, look x y z, fov, minute, not \"" + one + "\"";
            return {};
        }
        v.name = std::to_string(out.size() + 1);
        out.push_back(v);
    }
    return out;
}
} // namespace

Dress RaidScene::looks() const { return real() ? m_campaign->wardrobe.dress() : PackScene::looks(); }

Sim& RaidScene::makeSim(u32) {
    bool uplands = real() ? (m_campaign->out() ? m_campaign->profile.ground == kUplands : m_campaign->uplands) : m_how.uplands;
    bool flats = m_how.flats || !m_how.siteShot.empty() || !m_how.view.empty();
    if (real()) flats = m_campaign->out() ? m_campaign->profile.ground == kFlatsLand : !m_options.selftest;
    else if (m_raidShot <= 0 && !m_options.selftest && !m_how.setOut) {
        RaidProfile p; // what can't be read is told on the start page
        if (RaidStore(app().saves()).read(p) && p.inRaid()) flats = p.ground == kFlatsLand, uplands = p.ground == kUplands;
    }
    std::shared_ptr<const FlatsLand> land;
    if (uplands || flats) m_land = land = FlatsLand::load((std::filesystem::path(app().saves().pathOf(RaidStore::kSlot)).parent_path() / (uplands ? kUplands : kFlatsLand)).string(), uplands);
    else m_land = greyLand();
    if (!m_how.siteShot.empty() || !m_how.view.empty()) {
        std::string why;
        if (!m_how.siteShot.empty()) m_pictures = land->pictures(m_how.siteShot, &why);
        else m_views = viewsOf(m_how.view, why);
        for (const SiteFile::Shot& v : m_views) m_pictures.push_back({"view_" + v.name, &v});
        if (m_pictures.empty()) throw std::runtime_error(why);
        // A raid's clock only goes forward.
        std::stable_sort(m_pictures.begin(), m_pictures.end(), [](const auto& a, const auto& b) { return a.shot->minute < b.shot->minute; });
        m_siteShot = m_pictures.front().shot;
    }
    const std::vector<RobotKind> guests = guestsIn(m_how.robots);
    for (const RobotKind k : guests) m_art.loadMachine(app().renderer(), Automaton::fileOf(k));
    m_game = std::make_unique<RaidGame>(world(), physics(), navigation(), m_tuning, m_rules, m_data, m_art, withGuests(m_land, guests));
    if (real()) m_campaign->prepare(*m_game); // before anything of the raid is built: one of the first has fewer ways out
    m_game->expects = [this](RobotKind k) {
        if (Automaton::is(k)) m_art.loadMachine(app().renderer(), Automaton::fileOf(k));
    };
    if (!m_how.skills.empty() && !real()) {
        std::string why;
        if (!m_skillData.load(&why)) throw std::runtime_error(why);
        m_tried = std::make_unique<Skills>(m_skillData);
        std::stringstream list(m_how.skills);
        size_t s = 0;
        for (std::string one; s < kSkills && std::getline(list, one, ','); ++s) m_tried->set(static_cast<Skill>(s), std::atoi(one.c_str()));
        m_game->help.skills = m_tried->effects();
        m_game->help.practice = m_skillData.rules;
    }
    if (land) {
        m_sites = std::make_unique<SiteView>(world(), app().renderer(), *land);
        m_effects.standing(land->files());
    }
    return m_game->sim();
}

bool RaidScene::elsewhere() const { return m_raidShot <= 0 && !m_options.selftest && ((m_land->key() == std::string(kFlatsLand)) != m_how.flats || (m_land->key() == std::string(kUplands)) != m_how.uplands); }

void RaidScene::change(std::optional<RaidGame::Kit> setOut) {
    RaidOptions o = m_how;
    o.setOut = setOut;
    app().setScene(std::make_unique<RaidScene>(o));
}

std::string RaidScene::where(const vec3& p) const {
    const std::string site = m_land->siteAt(p);
    if (site.empty() && m_game->map().lockdown) {
        if (p.z > 150.0f && std::abs(p.x) < 35.0f) return "South Trail";
        if (std::abs(p.x) < 55.0f && p.z > -45.0f && p.z < 120.0f) return "Open Ridge";
        return p.x < 0.0f ? "West Wood" : "East Wood";
    }
    return site.empty() ? "Between two sites" : site;
}

void RaidScene::buildProps() {
    m_props.build(world(), m_art, m_game->map(), m_rules, m_game->ground());
    m_props.place(nullptr, true);
    m_built = true;
}

void RaidScene::placeProps(bool jump) {
    m_props.place(m_game->raid(), jump, m_motion);
    if (m_game->map().lockdown) m_props.controls(m_game->raid(), m_game->mechanism(), jump);
    m_happeningView.place(*m_game, jump);
}

std::optional<RaidDeal> RaidScene::dealt(const std::function<bool(RaidDeal&)>& take) const {
    std::string error;
    const std::optional<DealPool> pool = DealPool::load(*m_land, &error);
    if (!error.empty()) SD_WARN("what raids are dealt from can't be read: {}", error);
    if (!pool) return {};
    for (int n = std::max(m_how.deal, 1), end = n + 400; n < end; ++n) {
        RaidDeal d = dealRaid(*m_land, *pool, {.seed = static_cast<u32>(Dice(1, "raid " + std::to_string(n)).next()), .game = 1, .number = n, .length = 60.0 * static_cast<double>(m_rules.rules(m_profile.difficulty).minutes)});
        enlist(d.posts, guestsIn(m_how.robots));
        if (!take || take(d)) return d;
    }
    return {};
}

SkyClock RaidScene::skyClock() const {
    SkyClock c;
    c.seed = real() ? static_cast<u32>(std::max(m_campaign->profile.raids, 1)) : static_cast<u32>(m_profile.raids) + 1u; // raid 1 is overcast
    if (const Raid* raid = m_game ? m_game->raid() : nullptr) {
        c.seconds = raid->seconds();
        c.length = raid->times().length;
        c.water = raid->water();
        const Happenings& h = m_game->happenings();
        c.squall = h.squall(c.seconds), c.soaked = h.soaked(c.seconds), c.bank = h.fog(c.seconds);
    }
    return c;
}

void RaidScene::opened() {
    m_showInfo = false; // F2 brings the frames a second
    camera.farPlane = m_sites ? 1800.0f : 600.0f; // the grey ground is 442 m long, the Flats 900
    environment.probePosition = vec3(0.0f, 9.0f, -30.0f);
    buildPack(m_game->loot());
    m_screen.useRepair([this](bool apply) { return m_game->repairVest(apply); });
    m_screen.useParts({&app().renderer(), m_art.gunArt,
                       [this](int gun, GunSlot slot, const std::string& id, std::string* why) { return m_sim->fitPart(gun, slot, id, why); },
                       [this]() -> const PartChange& { return m_sim->partChange(); }, [this] { return m_sim->partProgress(); }});
    m_happeningView.build(world(), m_art, m_data);
    if (!real() && !dealtOnly()) buildProps(); // there it is known only then where the ways out are
    m_raidHud.build(*this, !real() && !m_game->map().lockdown);
    m_chart.build(*this, m_notes, [this] { handsBack(); }, {}); // it is saved with the raid
    if (const std::string map = m_land->chart(); !map.empty()) {
        std::string why;
        m_chart.prepare(ChartSheet::load(map, &why), app().renderer());
        if (!m_chart.ready()) SD_WARN("no map: {}", why);
    }
    RaidSounds::prepare(m_soundscape.bank());
    RaidPageActions a;
    a.goOn = [this] { goOn(); };
    a.choose = [this](Difficulty d) {
        m_profile.difficulty = d;
        openStart(true);
    };
    a.setOut = [this](bool own) { setOut(own ? RaidGame::Kit::Own : RaidGame::Kit::Free); };
    a.resume = [this] { goPlay(); };
    a.settings = [this] { openSettings(); };
    const auto yard = [this] { app().setScene(std::make_unique<YardScene>(Options{.gadgets = true, .panel = m_options.panel, .graphics = m_options.graphics})); };
    a.toStart = [this, yard] {
        if (!m_saveError.empty()) save(); // else opening the pause page did it
        if (!real() && elsewhere() && !m_profile.inRaid()) return change({});
        if (!real()) return openStart();
        if (m_saveError.empty()) yard(); // to the main menu
        else m_pages.pause(m_saveError); // this raid is nowhere but here
    };
    a.toYard = yard;
    a.real = real();
    a.toTown = [this] {
        if (!m_saveError.empty()) save();
        leaveTo();
    };
    a.saveAndQuit = [this] { // onQuit() tries again if the pause page could not save
        SessionLog::reason("Save and quit in the menu");
        app().quit();
    };
    a.quit = [this] {
        SessionLog::reason("Quit in the menu");
        app().quit();
    };
    a.graphics = graphicsActions();
    a.dry = m_game->map().lockdown;
    m_pages.build(*this, std::move(a), m_land->about());

    if (m_raidShot > 0) {
        stage();
        return;
    }
    if (real()) return begin();
    m_store = std::make_unique<RaidStore>(app().saves());
    if (m_options.selftest) app().saves().remove(RaidStore::kSlot);
    const bool first = !app().saves().exists(RaidStore::kSlot);
    m_store->read(m_profile, &m_error);
    if (first) {
        m_profile.home = RaidGame::firstHome(m_data);
        save();
    }
    if (!m_how.guns.empty()) m_profile.home = RaidGame::withGuns(m_data, m_profile.home, m_how.guns); // --guns
    const bool now = std::exchange(m_how.now, false);
    if (m_how.setOut) setOut(*std::exchange(m_how.setOut, {}));
    else if (now && m_profile.inRaid()) goOn();
    else if (now) setOut(RaidGame::Kit::Free);
    else openStart();
}

// The raid of the real game: the one it is in, or a new one.
void RaidScene::begin() {
    if (m_campaign->out()) return goOn();
    m_campaign->goOut(*m_game);
    buildProps();
    started();
}

// Is it one of the first, and what is there to see of it?
const FirstRaid* RaidScene::first() const { return real() ? m_campaign->first.due() : nullptr; }

// High Staithe is not heard before its radio works, and then at once.
void RaidScene::hearTown() {
    if (const FirstRaid* f = first()) m_raidSounds.radio = f->radio;
}

void RaidScene::stepFirst(float dt) {
    if (!first()) return;
    FirstRaids& f = m_campaign->first;
    const Input& in = app().input();
    f.step(f.look(*m_game, {m_showAll || in.held(SDL_SCANCODE_V) || in.held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), m_screen.visible(), m_screen.visible() && m_screen.openCase() >= 0}), dt, m_tuning.controls.hints);
}

void RaidScene::leaveTo(const std::string& notice) {
    app().setScene(std::make_unique<HomeScene>(Options{.gadgets = true, .panel = m_options.panel, .graphics = m_options.graphics}, HomeOptions{.on = true, .arrived = true, .game = m_campaign, .notice = notice}));
}

void RaidScene::onQuit() {
    const bool playing = m_page == Page::Play;
    if (playing || !m_saveError.empty()) save();
    if (!m_options.selftest || m_failures > 0) return;
    if (!playing || m_phase != -1) {
        SD_ERROR("selftest: FAILED  it closed before its end");
        g_exitCode = 1;
        return;
    }
    RaidProfile p;
    if (m_store->read(p) && p.raid == m_game->checkpoint()) {
        SD_INFO("selftest: ok      closing the window in a raid saves it");
        SD_INFO("selftest: all passed");
    } else {
        SD_ERROR("selftest: FAILED  closing the window in a raid saves it");
        g_exitCode = 1;
    }
}

// --- Saving -----------------------------------------------------------------------------------

void RaidScene::save(bool playing) {
    SD_PROFILE_SCOPE("Save the raid");
    m_sinceSave = 0.0f;
    if (real() && m_raidShot > 0) return;
    JobSystem* const later = playing ? &app().jobs() : nullptr;
    if (m_game->raid() && m_page != Page::Start && !m_land->chart().empty()) {
        Json& kept = profile().chart;
        if (!kept.is_object()) kept = Json::object();
        kept[m_land->key()] = m_notes.save();
    }
    if (real()) {
        if (m_campaign->out()) m_campaign->keep(*m_game);
        m_saveError.clear();
        m_campaign->save(&m_saveError, later);
        return;
    }
    if (!m_store) return;
    if (m_game->running() && m_page != Page::Start) m_profile.raid = m_game->checkpoint();
    m_saveError.clear();
    m_store->write(m_profile, &m_saveError, later);
}

// --- Pages ------------------------------------------------------------------------------------

void RaidScene::halt(Page page) {
    if (m_screen.visible()) closePack();
    m_chart.close();
    m_page = page;
    if (m_game->raid()) m_game->raid()->setPaused(true);
    m_hud.setVisible(false);
    m_player.setVisible(page != Page::Start);
    m_parts.setVisible(page != Page::Start);
    app().setTimeScale(0.0f); // the water's waves stand still too
    app().window().setRelativeMouse(false);
}

void RaidScene::openStart(bool keepFocus) {
    halt(Page::Start);
    RaidStartInfo s;
    if (m_profile.inRaid()) {
        s.goOn = m_profile.raids;
        const Json& raid = m_profile.raid.is_object() ? m_profile.raid.value("raid", Json()) : m_profile.raid;
        int d = 0;
        double seconds = 0.0, length = 0.0;
        if (raid.is_object() && fromSave(raid, "difficulty", d) && d >= 0 && d < static_cast<int>(kDifficulties) && fromSave(raid, "seconds", seconds) && fromSave(raid, "length", length))
            s.where = (m_game->map().lockdown ? kSecurityNames[d] : m_rules.rules(static_cast<Difficulty>(d)).name) + ", " + clockText(length - seconds) + " left";
    }
    for (size_t i = 0; i < kDifficulties; ++i) s.difficulties[i] = {m_game->map().lockdown ? kSecurityNames[i] : m_rules.difficulties[i].name, difficultyText(m_rules.difficulties[i], m_game->map().lockdown)};
    s.chosen = m_profile.difficulty;
    const PackCarried& pack = m_game->carried();
    Json stays;
    s.freeKit = pack.lines(toJson(RaidGame::freeKit(m_data).all()));
    s.own = pack.lines(toJson(RaidGame::ownKit(m_data, m_profile.home, &stays).all()));
    s.stays = static_cast<int>(stays.size());
    if (m_profile.pack) s.pack = pack.lines(m_profile.pack->things);
    s.error = m_error;
    if (!m_saveError.empty()) s.error += (s.error.empty() ? "" : "\n") + m_saveError;
    m_pages.start(s, keepFocus);
}

// Esc, Start, or the window lost.
void RaidScene::openMenu(bool) {
    if (m_page != Page::Play) return;
    save();
    halt(Page::Pause);
    m_pages.pause(m_saveError, m_options.graphicsPage);
}

// Also what closes the page of the gun's parts.
void RaidScene::closeMenus() {
    PackScene::closeMenus();
    m_use = m_skip = m_hurt = false;
    m_useWas = true; // let go of it first
}

void RaidScene::goPlay() {
    if (m_sites && !m_sites->ready()) return arrive();
    m_pages.close();
    m_page = Page::Play;
    m_error.clear();
    if (m_game->raid()) m_game->raid()->setPaused(false);
    closeMenus();
}

void RaidScene::setOut(RaidGame::Kit kit) {
    if (elsewhere()) {
        change(kit);
        return;
    }
    if (dealtOnly() && m_built) return change(kit); // the ways out are built once for a scene
    const std::optional<RaidDeal> today = m_how.deal > 0 ? dealt() : std::nullopt;
    m_game->begin(m_profile, kit, m_options.selftest || m_raidShot > 0 ? 1u : m_how.seed ? m_how.seed : std::random_device{}(), today ? &*today : nullptr);
    if (!m_built) buildProps();
    started();
}

void RaidScene::started() {
    m_motion = {};
    m_result.reset();
    m_raidHud.clear();
    m_hazard.reset();
    clearShow();
    hearTown();
    m_raidSounds.arrive(app().audio(), m_soundscape, *m_game, *m_land);
    readChart();
    goPlay();
    save();
    placeProps(true);
}

void RaidScene::goOn() {
    m_motion = {};
    std::string error;
    m_raidHud.clear();
    m_hazard.reset();
    if (real()) {
        if (!m_campaign->resume(*m_game, &error)) {
            SD_WARN("{}", error);
            save();
            return leaveTo(error + ". You have everything back that you set out with.");
        }
        buildProps();
    } else if (!m_game->resume(m_profile, &error)) {
        m_game->undo(m_profile);
        m_error = error + ". You have everything back that you set out with.";
        SD_WARN("{}", error);
        save();
        openStart();
        return;
    }
    if (m_options.selftest) m_resumed = m_game->checkpoint();
    m_result.reset();
    clearShow();
    hearTown();
    m_raidSounds.arrive(app().audio(), m_soundscape, *m_game, *m_land);
    readChart();
    goPlay();
    m_sinceSave = 0.0f;
    placeProps(true);
}

// At once, before anything is shown: a raid that is over can't be gone on with.
void RaidScene::finish() {
    const Raid& raid = *m_game->raid();
    if (m_screen.visible()) closePack();
    m_chart.close();
    m_result = raid.result();
    m_oldPackGone = raid.lostPack().has_value();
    m_oldPackRaid = m_oldPackGone ? raid.lostPack()->raid : 0;
    if (real()) {
        m_report = m_campaign->finish(*m_game);
        m_freeKit = m_report.freeKit;
        m_raidSounds.radio = m_raidSounds.radio || !m_report.first || m_report.first->met;
    } else {
        m_freeKit = RaidGame::withFreeKit(m_data, m_profile);
        m_profile.finish(*m_result);
        if (m_tried) { // earned here as in the game, and forgotten with the program
            Deeds deeds = m_game->work().deeds();
            if (m_raidShot == 54 || m_raidShot == 55) { // a raid with something to tell, and Combat was nearly there
                deeds = {4, 2, 0, 1, 1, 7, 1, 3, 1, 3, 2, 3, 1};
                for (const Skill k : {Skill::Mobility, Skill::Tech, Skill::Combat}) m_tried->set(k, m_tried->step(k), (k == Skill::Combat ? 0.95f : 0.4f) * m_tried->needed(k));
            }
            if (m_raidShot == 54) { // what lay in the pack that was not fetched
                Stack gun{"scupper", 1};
                gun.level = 3;
                m_report.lostGuns = {gun, gun};
                m_report.lostGuns[1].item = "halyard", m_report.lostGuns[1].level = 2;
            }
            m_report.skills = m_tried->earn(deeds, m_result->how == RaidEnd::Left);
            m_game->help.skills = m_tried->effects(); // for the next raid
        }
    }
    save();
    if (m_result->how == RaidEnd::Left) {
        depart();
        if (!m_motion.leaving()) return openEnd();
    }
    m_page = Page::Ending;
    m_ending = 0.0f;
}

std::vector<RaidEndInfo::Thing> RaidScene::summed(const Json& things, Which which) {
    std::vector<RaidEndInfo::Thing> out;
    for (const Thing& t : m_game->carried().read(things).value_or(Things{})) {
        const int n = which == Which::Found ? t.stack.found() : which == Which::Own ? t.stack.own : t.stack.found() + t.stack.own;
        const ItemDef* d = m_data.find(t.stack.item);
        if (n <= 0 || !d) continue;
        auto at = std::find_if(out.begin(), out.end(), [&](const auto& o) { return o.item == t.stack.item; });
        if (at == out.end()) at = out.insert(out.end(), {.name = d->kind == ItemKind::Mod ? d->name.substr(0, d->name.find(',')) : d->name, .item = t.stack.item, .count = 0});
        at->count += n;
    }
    for (auto& o : out) o.worth = std::llround(static_cast<double>(o.count * prices().worthOf(o.item)) * prices().rules.pay);
    return out;
}

void RaidScene::openEnd() {
    halt(Page::End);
    const RaidResult& r = *m_result;
    RaidEndInfo e;
    e.out = r.how == RaidEnd::Left;
    const std::string at = where(m_sim->motor().feet());
    e.title = r.how == RaidEnd::Left ? "You got out" : r.how == RaidEnd::Locked ? "Perimeter sealed" : r.how == RaidEnd::Down ? "You went down" : "The sea took you";
    e.facts.push_back(r.how == RaidEnd::Left ? std::pair<std::string, std::string>{"Way out", r.exit} : std::pair<std::string, std::string>{"Where", at});
    e.facts.push_back({"Time", clockText(r.seconds) + " of " + clockText(r.lasts)});
    const std::optional<FirstRaids::Outcome>& first = m_report.first;
    if (first) e.facts.push_back({"Raid", first->name});
    else e.facts.push_back({"Difficulty", m_game->map().lockdown ? kSecurityNames[static_cast<size_t>(r.difficulty)] : m_rules.rules(r.difficulty).name});
    if (real()) {
        e.facts.push_back({"Machines", std::to_string(m_report.machines) + " broken"});
        if (!first || m_report.cases > 0) e.facts.push_back({"Cases", std::to_string(m_report.cases) + " opened"});
    }
    e.found = summed(r.home, Which::Found);
    e.own = summed(r.home, Which::Own);
    e.lost = summed(r.lost, Which::All);
    e.coins = prices().rules.coins;
    if (r.pack) {
        const vec3 start = m_game->ground().start().position;
        const std::string site = m_land->siteAt(r.pack->at);
        e.pack = (m_game->map().lockdown ? "Your pack lies where you fell, " : "Your pack lies on the wrack line, ") + std::string(site == "Shore" ? "on the shore, " : site.empty() ? "" : "at " + site + ", ") +
                          std::to_string(static_cast<int>(std::lround(glm::length(r.pack->at - start)))) + " m from where a raid starts. It lies there in the next raid only.";
    } else if (!e.lost.empty()) {
        e.notes.push_back("What you lost is gone for good.");
    }
    if (m_oldPackGone) e.notes.push_back("The pack you lost in raid " + std::to_string(m_oldPackRaid) + " was not fetched. It is gone.");
    std::string guns; // all in one line, or the page grows past the screen
    for (const Stack& s : m_report.lostGuns)
        if (const ItemDef* d = m_data.find(s.item)) guns += (guns.empty() ? "" : ", ") + (s.count > 1 ? std::to_string(s.count) + " x " : "") + d->name + " " + levelName(s.level);
    if (!guns.empty()) {
        const bool one = m_report.lostGuns.size() == 1 && m_report.lostGuns[0].count == 1;
        e.guns = "Gone for good: " + guns + (one ? ". The next one you build has that level again." : ". The next ones you build have their levels again.");
    }
    if (m_report.pages > 0) e.contracts.push_back(m_report.pages == 1 ? "A page of Morrow's register. It lies on your table at home." : std::to_string(m_report.pages) + " pages of Morrow's register. They lie on your table at home.");
    for (const std::string& c : m_report.contracts) e.contracts.push_back("You have what a contract asks for: " + c);
    if (first) {
        e.first = first->says;
        e.goal = first->met;
        const auto also = [&](const std::string& what) { e.reward += (e.reward.empty() ? "The town gives you " : ", ") + what; };
        if (first->money > 0) also(std::to_string(first->money) + " " + e.coins);
        for (const KitItem& k : first->gives)
            if (const ItemDef* d = m_data.find(k.id)) also(k.count > 1 ? d->name + " x" + std::to_string(k.count) : d->name);
        if (!e.reward.empty()) e.reward += ".";
        if (const ItemDef* d = first->took.empty() ? nullptr : m_data.find(first->took)) e.notes.push_back("The town keeps the " + d->name + ".");
        if (const FirstRaid* next = m_campaign->first.due(); next && first->met) e.next = "Next: " + next->name + ".";
    }
    if (m_freeKit) e.notes.push_back(first && first->safe ? "What the town lent you goes back." : "The free kit goes back. You can have it again for every raid.");
    if (m_report.skills.any)
        for (size_t i = 0; i < kSkills; ++i) {
            const Skill skill = static_cast<Skill>(i);
            const Skills& all = real() ? m_campaign->skills : *m_tried;
            const SkillReport::Line& l = m_report.skills.lines[i];
            const bool up = l.after > l.before, top = l.after >= kSkillSteps;
            const std::string got = "+" + std::to_string(static_cast<int>(l.points + 0.001f)) + " points";
            const std::string line = up ? "Reached step " + std::to_string(l.after) + ": " + all.data().step(skill, l.after).name : top ? "All steps are yours" : "To step " + std::to_string(l.after + 1) + number(": %.0f / ", std::floor(std::min(all.points(skill), all.needed(skill)))) + number("%.0f", all.needed(skill));
            const float share = all.share(skill), brought = all.needed(skill) > 0.0f ? l.points / all.needed(skill) : 0.0f;
            e.skills.push_back({all.data().line(skill).name, skillKey(skill), line, top ? "" : got, share, up ? 0.0f : std::max(share - brought, 0.0f), up, up ? all.data().step(skill, l.after).does : ""});
        }
    e.error = m_saveError;
    m_pages.end(e);
}

// --- The game ---------------------------------------------------------------------------------

void RaidScene::takeEvents() {
    for (const RaidEvent& e : m_game->events) {
        triggerExit(e);
        m_raidSounds.tell(e);
        std::string line = e.text;
        if (e.type == RaidFx::Horn) line = "The Barrage horn sounds";
        if (e.type == RaidFx::PhaseBegins) {
            const auto is = [&](Phase p) { return e.text == phaseName(p); }; // what is new with it: the clock has its name
            line = is(Phase::Slack) ? "The sea is out: the lowest ground is dry now" : is(Phase::Flood) ? "The tide has turned: low ground floods first" : is(Phase::LastWater) ? "Get out now: the sea takes the rest" : e.text;
        }
        if (line.empty()) continue;
        m_raidHud.say(line, e.type == RaidFx::PhaseBegins ? "tide" : "", e.type == RaidFx::News);
    }
    m_game->events.clear();
}

void RaidScene::fixedUpdate(float dt) {
    if (m_motion.film || m_controlFilm) return;
    if (m_page == Page::Ending) {
        m_ending += dt;
        if (m_motion.leaving()) {
            m_motion.left = m_ending;
            m_props.place(m_game->raid(), false, m_motion);
        }
        if (m_ending >= (m_motion.leaving() ? ExitMotion::duration : kSeeTheEnd)) openEnd();
        return;
    }
    read();
    if (menuOpen()) return;
    if (m_motion.reaching()) {
        m_motion.call += dt;
        if (!m_motion.reaching()) m_motion = {};
    }
    const bool skip = std::exchange(m_skip, false);
    if (skip) m_game->skipAhead(60.0f);
    if (std::exchange(m_hurt, false)) m_game->hurt(50.0f, m_sim->motor().feet() + yawForward(m_sim->yaw()) * 3.0f);
    busyHands();
    if (pondsShot(m_raidShot)) {
        // Look up while floating into the ceiling, then swim straight out through the store door.
        const int tick = m_actionStep++;
        const float tilt = tick < 120 ? std::sin(math::kPi * static_cast<float>(tick) / 120.0f) : 0.0f;
        m_sim->setLook(math::kPi, -0.2f + 0.6f * tilt);
        m_input = {};
        if (tick >= 120 && tick < 450) m_input.move.y = 1.0f;
        if (tick % 30 == 0) {
            const vec3 feet = m_sim->motor().feet(), eye = m_sim->camera(1.0f).eye;
            SD_INFO("Ponds shot {} tick {} sea {:.3f} feet ({:.2f}, {:.2f}, {:.2f}) eye ({:.2f}, {:.2f}, {:.2f})",
                    m_raidShot, tick, m_game->raid()->water(), feet.x, feet.y, feet.z, eye.x, eye.y, eye.z);
        }
    }
    if (m_raidShot == kPumpWalk || m_raidShot == kBankWalk || m_raidShot == kBankRun) {
        const int tick = m_actionStep++;
        m_input = {};
        const bool jog = m_raidShot == kBankRun;
        m_input.walkOnly = !jog;
        // Orbit the runner without steering off the line of the walk.
        const float yaw = jog ? 2.4f * math::clamp(static_cast<float>(tick) / 195.0f, 0.0f, 1.0f) : 0.0f;
        if (jog) m_sim->setLook(yaw, -0.32f);
        if (tick >= 15 && tick < 345) m_input.move = vec2(std::sin(yaw), std::cos(yaw));
        if (tick % 10 == 0) {
            const vec3 p = m_sim->motor().feet();
            SD_INFO("Ground shot {} tick {} feet ({:.3f}, {:.3f}, {:.3f}) ground {:.3f}", m_raidShot, tick, p.x, p.y, p.z, m_land->height(p.x, p.z));
        }
    }
    if (m_raidShot == kLineShot || m_raidShot == kLineAims) lineShot();
    if (m_raidShot == kRifleShot) {
        const int t = m_actionStep++ % 540;
        m_input.move = vec2(0.0f, t >= 36 && t < 132 ? 1.0f : 0.0f);
        m_input.sprint = t >= 78 && t < 132;
        m_input.aim = t >= 155 && t < 214;
        // Back out from the wall so the second run and jump stay in view.
        if (t >= 214 && t < 324) m_input.move = vec2(0.0f, -1.0f);
        if (t >= 324) {
            m_input.move = t < 480 ? vec2(std::sin((t - 240) * 0.04f) * 0.4f, 0.9f) : vec2(0.0f);
            m_input.sprint = t >= 324 && t < 414;
            m_input.jumpPressed = t == 420;
            m_input.jumpHeld = t >= 420 && t < 460;
        }
    }
    if (m_raidShot == kKickShot || m_raidShot == kBareKickShot) m_input.melee = (m_actionStep++ % 48 == 16);
    m_game->step(m_input, {std::exchange(m_use, false), !covered(), m_screen.openCase()}, dt);
    m_input.walkOnly = false;
    stepped();
    lootEvents();
    takeEvents();
    placeProps(skip);
    m_props.setWind(0.45f * glm::length(environment.cloudWind)); // slower down here than up at the clouds
    stepFirst(dt);
    if (m_game->raid()->ended()) {
        finish();
        return;
    }
    m_sinceSave += dt;
    if (m_sinceSave >= m_rules.times.autosaveEvery) save(true);
}

void RaidScene::update(float dt) {
    if (m_options.selftest) selftestStep();
    if (m_siteShot && !m_how.picturesTo.empty()) takePictures();
    read();
    const Input& in = app().input();
    if (m_page == Page::Play && !menuOpen() && !m_partsPage.visible() && m_raidShot <= 0 && !real() && !m_game->map().lockdown) { // for trying things out
        m_skip |= in.pressed(SDL_SCANCODE_T);
        m_hurt |= in.pressed(SDL_SCANCODE_K);
    }
    PackScene::update(dt);
    if (m_screen.visible() && (menuOpen() || !m_sim->alive())) closePack();
    stepChart(dt);
    if (m_raidShot == kExitGuideShot) {
        const int frame = m_actionStep++;
        m_showAll = frame >= 20 && frame < 130;
    }
    if (m_raidShot == kRepairShot) {
        const int frame = m_actionStep++;
        if (frame == 75 || frame == 140) {
            if (UiNode* repair = ui().find("pack_repair")) repair->click();
        }
    }
    updatePack(dt);
    if (!m_settings.visible()) m_pages.update();
}

// --- The map ----------------------------------------------------------------------------------

void RaidScene::readChart() {
    const Json& kept = profile().chart;
    m_notes.load(kept.is_object() && kept.contains(m_land->key()) ? kept[m_land->key()] : Json());
}

void RaidScene::openChart(bool atOnce) {
    if (!m_chart.ready()) {
        m_notice = "There is no map of this place";
        return;
    }
    if (m_screen.visible()) closePack();
    m_chartHealth = m_sim->health();
    m_sprintOn = m_aimOn = false;
    m_chart.preview({});
    m_chart.open(atOnce);
    app().window().setRelativeMouse(false);
}

// M, or View held. The game goes on behind it: you can walk, and a hit makes you put it away.
void RaidScene::stepChart(float dt) {
    if (!m_game->running()) return;
    const vec3 feet = m_sim->motor().feet();
    if (m_page == Page::Play) m_notes.walk(profile().raids, {feet.x, feet.z});
    const Input& in = app().input();
    const bool view = m_viewHeld >= kViewHold, asked = in.pressed(SDL_SCANCODE_M) || (view && !m_viewWas);
    m_viewWas = view;
    const bool can = m_page == Page::Play && !menuOpen() && !m_partsPage.visible() && m_sim->alive();
    if (m_chart.visible()) {
        if (asked || !can || m_sim->health() < m_chartHealth - 0.01f) {
            m_chart.close();
            handsBack();
            return;
        }
        m_chartHealth = m_sim->health();
        m_chart.update(app().input(), chartState(), dt);
    } else if (asked && can) {
        openChart();
    }
}

ChartState RaidScene::chartState() const {
    const Raid& raid = *m_game->raid();
    const vec3 feet = m_sim->motor().feet();
    ChartState s;
    s.raid = true;
    s.head = clockText(raid.left()) + " left";
    const Phase p = raid.phase();
    s.line = std::string(phaseName(p)) + (p == Phase::Ebb ? ": the sea is going out" : p == Phase::Slack ? ": the sea is at its lowest" : p == Phase::Flood ? ": the water is rising" : p == Phase::LastWater ? ": time to get out" : "");
    s.you = {feet.x, feet.z};
    s.yaw = m_sim->yaw();
    s.seconds = raid.seconds();
    s.length = static_cast<double>(raid.times().length);
    s.slackFrom = static_cast<double>(raid.times().slackFrom);
    s.floodFrom = static_cast<double>(raid.times().floodFrom);
    if (raid.lockdown()) {
        s.line = raid.objective();
        s.security = ChartState::Security{raid.archived(), raid.linked()};
    } else s.tide = &raid.tide();
    for (size_t i = 0; i < raid.exits(); ++i) {
        const ExitPlace& place = raid.place(i);
        const Raid::Window w = raid.window(i);
        ChartState::Way way{.name = place.name, .kind = place.kind, .at = {place.at.x, place.at.z}, .from = w.from, .to = w.to, .used = raid.exit(i).state == Raid::ExitState::Used};
        if (i < m_exits.size()) way.status = m_exits[i].status, way.open = m_exits[i].open, way.now = m_exits[i].now;
        s.ways.push_back(std::move(way));
    }
    for (const RaidLand::Low& l : m_land->sites()) s.sites.push_back({l.name, l.height});
    if (raid.lostPack()) s.pack = vec2(raid.lostPack()->at.x, raid.lostPack()->at.z);
    if (m_game->help.heavyPatrols)
        for (const HeavyPatrol& h : heavyPatrols(m_game->ground()))
            if (!m_game->help.hearGantry || h.machine != robotName(RobotKind::Gantry)) s.machines.push_back({h.machine, {h.at.x, h.at.z}});
    if (m_game->help.hearGantry)
        if (const auto at = m_game->gantryAt()) s.machines.push_back({robotName(RobotKind::Gantry), glm::round(vec2(at->x, at->z) / 40.0f) * 40.0f, true}); // about there
    for (const Happenings::News& n : m_game->happenings().news(*m_sim, raid.seconds())) {
        if (n.way.empty() && !n.at) continue; // the weather is everywhere
        ChartState::News w{.name = n.head, .line = n.where + (n.when.empty() || n.on ? "" : ", " + n.when), .on = n.on};
        for (const vec3& p : n.way) w.way.push_back({p.x, p.z});
        if (n.at) w.at = vec2(n.at->x, n.at->z);
        s.news.push_back(std::move(w));
    }
    return s;
}

// --- Drawing ----------------------------------------------------------------------------------

RaidHudState::Spot RaidScene::spot(const vec3& p) const { return {bearing(p), metresTo(p), p.y - m_view.feet.y, inFront(p)}; }

// What the use key does for the raid comes before what lies about.
void RaidScene::fillHud(HudState& s) {
    PackScene::fillHud(s);
    const Raid* raid = m_game->raid();
    if (!raid || raid->ended()) {
        s.prompt = {};
        return;
    }
    if (Ahead a = raidAhead(*raid, {m_sim->motor().feet(), m_sim->alive(), false, m_sim->motor().crouched()}, useKey(), m_loot->pack.count(kHatchKey) > 0); !a.prompt.empty()) {
        s.prompt = std::move(a.prompt);
        if (const auto& work = m_game->motion()) {
            s.prompt.verb = "Cancel";
            s.prompt.held = work->t / work->duration();
        }
        s.prompt.at = inFront(a.at);
    }
}

// Nobody should stand among bare white walls: a page until the ground is there, which takes a few seconds the first time.
void RaidScene::arrive() {
    halt(Page::Arrive);
    m_arriving = 0.0f;
    m_pages.arrive(m_rules.rules(m_game->raid() ? m_game->raid()->difficulty() : m_profile.difficulty).name, first() ? m_campaign->first.goal()->line : std::string());
    app().renderer().asyncLoader().setBudget(0, 24.0); // nothing has to run smoothly meanwhile
}

void RaidScene::draw(float alpha, float dt) {
    if (m_page == Page::Arrive) {
        m_arriving += static_cast<float>(app().timing().frameSeconds);
        m_pages.arriving(m_sites->share());
        if (m_sites->ready() && (m_arriving > 0.8f || m_options.selftest)) { // not just a flicker of a page
            app().renderer().asyncLoader().setBudget(24u << 20, 4.0); // as it was
            goPlay();
        }
    }
    if (m_page == Page::Start) {
        // A slow look down the ground behind the page.
        m_menuTime += math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
        camera.position = vec3(std::sin(m_menuTime * 0.05f) * 12.0f, 19.0f, 12.0f);
        camera.fovY = math::radians(50.0f);
        camera.lookAt(vec3(0.0f, -2.0f, -62.0f));
        if (m_sites) { // the same from behind where you start
            const Spot s = m_land->start();
            const vec3 ahead = yawForward(s.yaw);
            camera.position = s.position - ahead * 18.0f + vec3(std::sin(m_menuTime * 0.05f) * 12.0f, 17.0f, 0.0f);
            camera.lookAt(s.position + ahead * 90.0f);
            m_sites->update(camera.position, camera.fovY, dt);
        }
        return;
    }
    if (m_motion.film) frameExit();
    const Device device = m_controlFilm ? frameControl() : Device::Count;
    PackScene::draw(m_game->running() && !m_controlFilm ? alpha : 1.0f, m_motion.film || m_controlFilm ? 1.0f / 30.0f : dt);
    if (m_controlFilm && m_raidShot == 181) {
        const vec3 pivot = Raid::station(device).anchor;
        camera.position = pivot + vec3(1.07f, 0.36f, 0.59f);
        camera.fovY = math::radians(49.0f);
        camera.lookAt(pivot + vec3(0, 0.02f, 0.24f));
    }
    if (m_motion.film || m_motion.leaving()) {
        vec3 look;
        m_motion.view(m_game->raid()->place(static_cast<size_t>(m_motion.index)), m_game->raid()->water(), camera.position, look);
        camera.fovY = math::radians(50.0f);
        camera.lookAt(look);
    }
    if (m_raidShot >= 13 && m_raidShot <= 19) { // a site from above
        const RaidSite& s = RaidGround::sites()[static_cast<size_t>(m_raidShot - 13)];
        camera.position = {-20.0f, s.height + 30.0f, s.from + 22.0f};
        camera.fovY = math::radians(70.0f);
        camera.lookAt({0.0f, s.height, s.middle() + 4.0f});
    }
    if (m_siteShot) {
        m_player.setVisible(false);
        m_parts.setVisible(false);
        camera.position = m_siteShot->eye;
        camera.fovY = math::radians(m_siteShot->fov);
        camera.lookAt(m_siteShot->look);
    }
    if (watch) watch(camera);
    if (m_sites) {
        m_props.setSubmergedView(!m_siteShot && !watch && m_sim->motor().state() == MoveState::Swim && camera.position.y < m_props.sea());
        // A still must look the same alone and after another picture in the sequence.
        m_sites->update(camera.position, camera.fovY, dt, m_siteShot && !watch);
        m_loot->show(camera.position, std::tan(0.5f * camera.fovY) / std::tan(math::radians(30.0f)));
    }
}

void RaidScene::updateHud(float dt) {
    const bool bare = (m_controlFilm && m_raidShot == 181) || m_raidShot == kBareField || m_raidShot == kBareCauseway || m_motion.film || m_motion.leaving() || m_siteShot || watch || (m_raidShot >= 13 && m_raidShot <= 19);
    m_hud.setVisible(m_page == Page::Play && !bare && !m_chart.visible());
    m_raidHud.setVisible(!bare && !m_chart.visible());
    m_raidHud.say(std::exchange(m_notice, {}), "notice", true); // all that is said comes in one place
    PackScene::updateHud(dt);
    if (m_page == Page::Play && m_game->raid()) m_ears.update(*m_game, m_game->help.skills, m_game->help.practice, dt);
    RaidHudState s;
    s.error = m_saveError;
    if (m_page == Page::Ending) {
        if (m_motion.leaving()) return;
        s.ending = m_result->how == RaidEnd::Locked ? "Perimeter sealed" : m_result->how == RaidEnd::Down ? "You went down" : "The sea took you";
        m_raidHud.update(s, dt);
        return;
    }
    const Raid& raid = *m_game->raid();
    const vec3 feet = m_view.feet;
    s.seconds = raid.seconds();
    s.length = static_cast<double>(raid.times().length);
    if (!m_hazard) m_hazard = m_land->hazard();
    if (m_hazard) m_hazard->read(raid, *m_land, feet, dt);
    s.hazard = m_hazard;
    s.place = where(feet);
    // +X is east on the map (ENVIRONMENTS.md, and so are the names in it), so north is -Z, out to the bank, and the
    // Barrage with the sea behind it lies south. A yaw grows to the left.
    s.heading = std::fmod(math::kTau - std::fmod(m_view.yaw, math::kTau), math::kTau);
    if (m_page == Page::Play && !m_screen.visible())
        for (const HeardMark& h : m_ears.marks()) s.heard.push_back({bearing(h.at), h});
    if (raid.lockdown()) {
        s.task = RaidHudState::Task{.title = "Perimeter lockdown", .line = raid.objective()};
    } else if (m_task) {
        s.task = m_task;
        if (m_taskAt) s.task->where = spot(*m_taskAt);
    }
    for (size_t i = 0; i < raid.exits(); ++i) {
        const Raid::ExitState state = raid.exit(i).state;
        const ExitPlace& place = raid.place(i);
        const bool now = state == Raid::ExitState::Coming || state == Raid::ExitState::Here;
        const bool open = raid.open(i) && state != Raid::ExitState::Used && (place.kind != ExitKind::Hatch || m_game->loot().pack.count(kHatchKey) > 0);
        // How long there is, as the clock above counts: down.
        const Raid::Window w = raid.window(i);
        const double opens = w.from - raid.seconds(), closes = w.to - raid.seconds();
        std::string status = raid.status(i);
        const bool waits = state == Raid::ExitState::Idle && w.from < kNever && opens > 0.0;
        if (waits) status = "Opens in " + clockText(opens);
        else if (open && !now && place.kind != ExitKind::Hatch && w.to < kNever) status = "Closes in " + clockText(closes);
        // Once it is here it is where the car or the boat waits that you want.
        const bool ride = state == Raid::ExitState::Here && (place.kind == ExitKind::Skip || place.kind == ExitKind::Boat || place.kind == ExitKind::Hoist);
        const vec3 at = raid.afloat(ride ? place.board : place.at);
        RaidHudState::Spot where = spot(at + vec3(0.0f, ride ? 3.2f : markOver(place.kind), 0.0f));
        where.metres = metresTo(at);
        where.rise = at.y - feet.y;
        if (!ride && m_hud.state().prompt.at && raid.reach({m_sim->motor().feet(), m_sim->alive(), false}).exit == i) where.at.reset(); // the use key's card stands there already
        s.exits.push_back({wayName(place.name), status, place.kind, where.metres, now, open, waits ? opens : kNever, now ? raid.exit(i).goes - raid.seconds() : open && w.to < kNever ? closes : kNever, where});
    }
    m_exits = s.exits;
    for (const Happenings::News& n : m_game->happenings().news(*m_sim, raid.seconds())) {
        static constexpr const char* kSigns[] = {"clock", "clock", "machine", "case", "robot_lark", "exit_skip"}; // as HapKind
        RaidHudState::News w{.head = n.head, .line = n.line, .when = n.when, .sign = kSigns[static_cast<size_t>(n.kind)], .on = n.on, .danger = n.danger, .hostile = n.kind == HapKind::Flight};
        if (n.at) w.distance = metresTo(*n.at), w.angle = bearing(*n.at);
        s.news.push_back(std::move(w));
    }
    if (const auto to = m_notes.course()) // until you stand there
        if (const vec3 at(to->x, m_land->height(to->x, to->y), to->y); metresTo(at) > 8.0f) s.course = spot(at);
    const Input& in = app().input();
    s.all = in.held(SDL_SCANCODE_V) || in.held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || m_showAll;
    if (in.lastDevice() == InputDevice::Gamepad) s.allKey = "LB";
    if (raid.lostPack()) {
        s.lostPack = true;
        const vec3 at = raid.lostPack()->at;
        s.packSpot = spot(at + vec3(0.0f, 1.3f, 0.0f));
        s.packSpot.rise = at.y - feet.y;
        if (m_hud.state().prompt.at && raid.reach({m_sim->motor().feet(), m_sim->alive(), false}).pack) s.packSpot.at.reset();
        s.packDistance = s.packSpot.metres = metresTo(at);
        s.packAngle = s.packSpot.angle;
    }
    if (const FirstRaid* f = first()) {
        s.goalOf = f->name;
        s.goal = m_campaign->first.goal()->line;
        if (const FirstRaid::Hint* h = m_campaign->first.hint()) s.hint = keyText(m_screen.visible() && !h->open.empty() ? h->open : h->text, in.lastDevice() == InputDevice::Gamepad, m_tuning.controls);
        if (const std::optional<vec3> at = m_campaign->first.mark(*m_game)) {
            const float side = bearing(*at);
            s.markAngle = side;
            s.mark = true;
            s.markAhead = std::abs(side) < math::radians(80.0f);
            s.markAt = s.markAhead ? toScreen(*at) / vec2(static_cast<float>(app().window().width()), static_cast<float>(app().window().height())) : vec2(side < 0.0f ? 0.0f : 1.0f, 0.5f);
            s.markDistance = glm::length(*at - feet);
        }
    }
    s.packOpen = m_screen.visible();
    s.screen = m_hud.state().screen;
    tellBody(s, m_hud.state());
    m_raidHud.update(s, dt);
}

void RaidScene::render(Renderer& renderer, float alpha) {
    if (menuOpen() || m_partsPage.visible()) m_raidHud.setVisible(false);
    m_raidSounds.setSky(RaidSounds::skyOf(skyLook(skyClock())));
    m_raidSounds.update(app().audio(), m_soundscape, *m_game, soundPlace(), camera.position, math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f));
    setEcho(world(), m_raidSounds.echo());
    PackScene::render(renderer, alpha);
}

// --- Screenshots ------------------------------------------------------------------------------

// The first raids of a game, on the real Flats: what you see of each at its places, with the hint that belongs there.
void RaidScene::stageFirst(const std::function<void(float, bool)>& run, const std::function<void(const vec3&, float, float)>& stand) {
    constexpr float dt = 1.0f / 60.0f;
    FirstRaids& f = m_campaign->first;
    const auto place = [&](const char* site, float x, float z, float up = 0.05f) { return SitePlace{site, {x, z}, up}.position(*m_land).value_or(m_land->start().position); };
    const auto look = [&](const vec3& from, const vec3& to, float pitch) { stand(from, std::atan2(from.x - to.x, from.z - to.z), pitch); };
    const auto hint = [&](const char* id) { // the time goes by until it comes
        for (int i = 0; i < 6000 && !(f.hint() && f.hint()->id == id); ++i) {
            if (i < 120) run(dt, false); // and that of the raid for a moment
            stepFirst(dt);
        }
        if (!f.hint() || f.hint()->id != id) SD_WARN("this hint does not come here: {}", id);
    };
    const auto give = [&](const char* item, int n) { m_loot->pack.bag.add(m_data, item, n); };
    begin();
    const vec3 gate = m_game->map().exits.front().at;
    switch (m_raidShot - kFirstShots) {
    case 0: hint("walk"); break;
    case 1: { // at the box that the goal is about
        const vec3 at = *f.mark(*m_game) - vec3(0.0f, 1.55f, 0.0f); // its floor: the sign is over the lid
        look(at + vec3(1.6f, 0.0f, 2.4f), at, -0.12f);
        m_sim->motor().teleport(at + vec3(1.0f, 0.0f, 1.2f));
        break;
    }
    case 2: // home with it
        m_game->skipAhead(300.0f);
        give("radio_valve", 1);
        give("bolts", 4);
        stand(gate + vec3(0.0f, 0.0f, 3.0f), 0.0f, 0.0f);
        m_sim->motor().teleport(gate);
        run(1.0f, false);
        finish();
        return;
    case 3: // behind the Drover
        run(20.0f, false);
        look(m_sim->robots().front()->position() + vec3(20.0f, 1.0f, -22.0f), m_sim->robots().front()->position(), 0.0f);
        hint("crouch");
        break;
    case 4: // the gun is in the bag, and the pack open
        give("bodkin_round", 36);
        give("bodkin", 1);
        m_game->skipAhead(200.0f); // the hall is dry by the time you get there
        look(place("Pumphouse Nine", -14.4f, 10.6f), place("Pumphouse Nine", 0.0f, 14.0f), 0.0f);
        hint("packed");
        openPack(-1);
        break;
    case 5: { // at the skip's post
        give("bodkin", 1);
        m_sim->motor().teleport(place("Pumphouse Nine", 0.0f, -30.0f));
        run(0.2f, false);
        stepFirst(dt);
        const ExitPlace& skip = m_game->map().exits.back().kind == ExitKind::Skip ? m_game->map().exits.back() : m_game->map().exits.front();
        m_game->skipAhead(200.0f);
        look(skip.at + vec3(-1.8f, 0.05f, -1.8f), skip.board, 0.0f);
        hint("skip");
        break;
    }
    case 6: { // out on the flats, with the way back before you
        const Spot s = m_game->start();
        stand(s.position, s.yaw, 0.0f);
        hint("ditch"); // it never does: what is there without one
        break;
    }
    case 7: // down in the ditch
        look(place("Causeway", 40.0f, -8.5f), place("Causeway", 0.0f, -8.5f), 0.0f);
        m_sim->motor().teleport(m_sim->motor().feet());
        look(place("Causeway", 52.0f, -8.5f), place("Causeway", 0.0f, -8.5f), 0.0f);
        hint("ditch");
        break;
    case 8: // at its end, below the road
        look(place("Causeway", 54.0f, -8.5f), gate, 0.0f);
        stepFirst(dt);
        look(place("Causeway", 11.0f, -8.5f), gate, 0.05f);
        hint("out");
        break;
    default: { // a buoy, with the sea back
        m_game->skipAhead(1210.0f);
        for (const ExitPlace& e : m_game->map().exits)
            if (e.kind == ExitKind::Boat && m_game->raid()->water() > e.at.y + 2.0f) {
                look(m_game->raid()->afloat(e.at) + vec3(4.0f, -1.0f, 5.0f), e.at, 0.0f);
                break;
            }
        stepFirst(dt);
        hint("boat");
        break;
    }
    }
    placeProps(true);
    m_shown.clear();
}

void RaidScene::stage() {
    constexpr float dt = 1.0f / 60.0f;
    const RaidMap& map = m_game->map();
    const auto exit = [&](const std::string& name) {
        for (size_t i = 0; i < map.exits.size(); ++i)
            if (map.exits[i].name == name) return i;
        return size_t(0);
    };
    const auto run = [&](float seconds, bool use = false) {
        for (float t = 0.0f; t < seconds; t += dt) {
            m_game->step(m_input, {std::exchange(use, false), !m_screen.visible(), m_screen.openCase()}, dt);
            physics().step(dt);
            lootEvents();
        }
    };
    const auto stand = [&](const vec3& at, float yaw, float pitch) {
        m_sim->motor().teleport(at);
        m_sim->setLook(yaw, pitch);
        run(0.6f);
    };
    const auto on = [](float x, float z) { return vec3(x, RaidGround::height(x, z) + 0.02f, z); };
    const auto give = [&](std::initializer_list<Stack> things) {
        for (const Stack& s : things) m_loot->pack.bag.add(m_data, s.item, s.count);
    };
    const auto standAt = [&](size_t c) { // in front of a supply case
        const Spot& s = m_loot->cases()[c].spot;
        const vec3 front = glm::angleAxis(s.yaw, math::kUp) * vec3(0, 0, -1);
        stand(s.position + front * 1.5f + vec3(0, 0.05f, 0), std::atan2(front.x, front.z), -0.28f);
    };
    const float west = 0.5f * math::kPi, up = math::kPi; // up: to the shore
    m_profile.home = RaidGame::firstHome(m_data);
    if (!m_how.guns.empty()) m_profile.home = RaidGame::withGuns(m_data, m_profile.home, m_how.guns);
    m_profile.raids = 2;
    const Things lost = {{{Where::Kit, Pack::kGuns}, {"scupper", 1, 1}}, {{Where::Pack, 0}, {"scupper_round", 24, 24}}, {{Where::Pack, 1}, {"copper_cable", 3}}};
    const LostPack old{map.wrack({4.0f, 0.0f, -70.0f}, m_rules.times.wrackLine), toJson(lost), 2};

    if (m_sites) m_sites->finish(app().renderer()); // a picture doesn't wait
    if (m_raidShot >= 150) return stageFlats();
    if (m_raidShot >= 60 && m_raidShot <= 69) return stageChart();
    if (m_raidShot >= 70 && m_raidShot <= 79) return stageNews();
    if (m_raidShot >= 50 && m_raidShot <= 53) return stageEars();
    if (m_raidShot >= 40 && m_raidShot < 50) return stageTracks();
    switch (m_raidShot) {
    case kSiteShot: // the file's minutes are those of a raid on Fair Tide
        m_profile.difficulty = Difficulty::Fair;
        setOut(RaidGame::Kit::Free);
        showPicture();
        break;
    case 1:
        openStart();
        return;
    case 2: // at the gate at the start
        setOut(RaidGame::Kit::Free);
        stand({-36.5f, 5.0f, -16.5f}, west - 0.12f, -0.02f);
        break;
    case 3: // down the ground at slack water
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(400.0f);
        stand({-2.0f, 5.0f, -46.0f}, 0.0f, -0.08f);
        break;
    case 25: // the same with the exit guide held
        m_showAll = true;
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(400.0f);
        stand({-2.0f, 5.0f, -46.0f}, 0.0f, -0.08f);
        break;
    case 4: { // the skip is here
        const ExitPlace& p = map.exits[exit("Skip, lightship")];
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(300.0f);
        stand(p.at + vec3(-1.5f, 0.0f, -1.2f), up + 0.12f, 0.02f);
        run(dt, true);
        m_game->skipAhead(41.0f);
        break;
    }
    case 5: { // in the water at a bell buoy, and the boat is here
        const size_t i = exit("Boat, Pumphouse Nine");
        const ExitPlace& p = map.exits[i];
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(static_cast<float>(m_game->raid()->window(i).from) + 60.0f);
        stand(m_game->raid()->afloat(p.at) + vec3(2.0f, -1.0f, -1.0f), up + 0.25f, -0.05f);
        run(dt, true);
        m_game->skipAhead(46.0f);
        run(5.0f); // up to where the water is now
        break;
    }
    case 90: // each way out of the ground you are on, called and there: gate, skip, boat, hatch
    case 91:
    case 92:
    case 93:
    case 94: // in motion, with the waiting cut down for the film
    case 95:
    case 96:
    case 97: {
        const ExitKind kind = std::array{ExitKind::Gate, ExitKind::Skip, ExitKind::Boat, ExitKind::Hatch}[static_cast<size_t>((m_raidShot - 90) % 4)];
        setOut(RaidGame::Kit::Own);
        const auto place = std::find_if(map.exits.begin(), map.exits.end(), [&](const ExitPlace& e) { return e.kind == kind; });
        if (place == map.exits.end()) break;
        const size_t i = static_cast<size_t>(place - map.exits.begin());
        const vec3 board = kind == ExitKind::Skip || kind == ExitKind::Boat ? place->board : place->at;
        const vec3 side = kind == ExitKind::Gate ? yawForward(place->yaw) : yawRight(place->yaw);
        give({{"hatch_key", 1}});
        m_game->skipAhead(static_cast<float>(m_game->raid()->window(i).from) + 60.0f);
        for (int n = 0; kind == ExitKind::Hatch && n < 60 && m_game->raid()->water() > board.y - 0.1f; ++n) m_game->skipAhead(20.0f); // to a dry one
        if (m_raidShot >= 94) {
            m_motion = exitFilm(*place, static_cast<int>(i), m_game->raid()->water(), 0.0f);
            m_sim->motor().teleport(m_motion.start);
            break;
        }
        const auto from = [&](const vec3& what, float away) {
            vec3 at = what + side * away;
            at.y = std::max({kind == ExitKind::Boat ? m_game->raid()->water() - 1.0f : what.y, m_land->height(at.x, at.z)});
            const vec3 to = what - at;
            stand(at + vec3(0, 0.3f, 0), std::atan2(-to.x, -to.z) - 0.12f, -0.06f);
        };
        from(place->at, 1.4f);
        if (kind != ExitKind::Hatch) run(dt, true); // that takes you out at once
        if (kind == ExitKind::Skip || kind == ExitKind::Boat) m_game->skipAhead(46.0f), from(board, 7.0f);
        else from(board, kind == ExitKind::Gate ? 9.0f : 2.6f);
        break;
    }
    case 6: // the lost pack on the wrack line
        m_profile.pack = old;
        setOut(RaidGame::Kit::Free);
        stand({1.0f, 5.0f, -4.0f}, up + 0.25f, 0.05f);
        break;
    case 54: // the same with what it brought your skills, with --skills
    case 7: // got out by the gate with something found
        m_profile.pack = old;
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(500.0f);
        give({{"copper_cable", 3}, {"medicine", 2}});
        stand(map.exits[0].at, west, 0.0f);
        finish();
        return;
    case 8: // went down, seen as the page after the two seconds
    case 11: // and in them
    case 55: // 8 with the skills
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(500.0f);
        give({{"copper_cable", 3}});
        stand(on(0, -100), 0.0f, 0.0f);
        m_game->hurt(100.0f, {0.0f, 3.0f, -60.0f});
        run(dt);
        finish();
        placeProps(true);
        if (m_raidShot != 11) openEnd();
        return;
    case 9: // paused
        setOut(RaidGame::Kit::Own);
        openMenu(false);
        return;
    case 10: // the start page in the middle of a raid, with a pack lost before
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(500.0f);
        m_profile.raid = m_game->checkpoint();
        m_profile.pack = old;
        openStart();
        return;
    case 13: case 14: case 15: case 16: case 17: case 18: case 19: // the seven sites from above, dry; see draw()
        setOut(RaidGame::Kit::Free);
        m_game->skipAhead(400.0f);
        break;
    case 20: // the Keelyard's Locker comes for you
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(300.0f);
        for (const auto& r : m_sim->robots())
            if (r->kind() == RobotKind::Locker) {
                const vec3 to = r->position(), from = to + vec3(3.0f, 0.0f, 22.0f);
                stand(on(from.x, from.z), std::atan2(from.x - to.x, from.z - to.z), 0.02f);
                break;
            }
        m_sim->makeNoise({m_sim->motor().feet(), 60.0f});
        run(1.6f);
        break;
    case 21: // opening a supply case
    case 22: // and looking through it, next to the pack
        setOut(RaidGame::Kit::Own);
        give({{"copper_cable", 3}, {"bolts", 7}});
        standAt(0);
        run(dt, true);
        run(m_raidShot == 21 ? 0.7f : m_data.rules.openTime + 1.7f);
        break;
    case 23: // the parts for a gun, out of the pack
    case 36: // and one going on
        setOut(RaidGame::Kit::Own);
        give({{"halyard_barrel_muffled_3", 1}, {"halyard_barrel_long_1", 1}, {"scupper_stock_heavy", 1}});
        stand({-2.0f, 5.0f, -20.0f}, 0.0f, -0.05f);
        run(0.5f);
        openParts();
        if (m_raidShot == 36) m_screen.parts()->choose("halyard_barrel_muffled_3"), run(2.2f);
        return;
    case 24: { // the tide is in, and the machines wait on the embankment
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(1050.0f);
        stand(on(40, -120), 0.0f, -0.12f);
        break;
    }
    case 26: // the wreck of a Lark, a Picker, a Drover, a Locker
    case 27:
    case 28:
    case 29:
    case 32: // and looking through those four
    case 33:
    case 34:
    case 35: {
        setOut(RaidGame::Kit::Own);
        const RobotKind kind = std::array{RobotKind::Lark, RobotKind::Picker, RobotKind::Drover, RobotKind::Locker}[static_cast<size_t>(m_raidShot < 30 ? m_raidShot - 26 : m_raidShot - 32)];
        const auto& robots = m_sim->robots();
        const auto one = std::find_if(robots.begin(), robots.end(), [&](const auto& r) { return r->kind() == kind; });
        if (one == robots.end()) break;
        for (int i = 0; i < 400 && !(*one)->dead(); ++i) (*one)->hit(m_sim->context(), kNullEntity, 0, 1000.0f, 1.0f, (*one)->position() + vec3(0, 0.6f, 0), {1, 0, 0});
        const size_t before = m_loot->cases().size();
        for (int i = 0; i < 40 && m_loot->cases().size() == before; ++i) run(0.5f);
        if (m_loot->cases().size() == before) break;
        const Spot& s = m_loot->cases().back().spot;
        const vec3 half = m_data.machines.at(m_loot->cases().back().machine).half;
        const float yaw = s.yaw + 0.5f;
        stand(s.position - yawForward(yaw) * (std::max(half.x, half.z) + 1.4f) - yawRight(yaw) * 0.6f + vec3(0, 0.3f, 0), yaw, -0.3f);
        if (m_raidShot >= 32) run(dt, true), run(1.9f);
        break;
    }
    case 30: // in the first cable hall, looking out of it, with the light of a hall (Weather::setRooms)
    case 31: // and from outside, looking in
        setOut(RaidGame::Kit::Own);
        m_weather.setRooms({{{{-14.0f, -4.3f, -265.0f}, {14.0f, 0.6f, -247.0f}}, 0.85f, 0.4f}});
        m_game->skipAhead(500.0f);
        if (m_raidShot == 30) stand(on(-4.0f, -262.5f), math::kPi + 0.15f, 0.02f);
        else stand(on(-10.0f, -236.0f), -0.2f, -0.03f);
        break;
    case kLineShot:
    case kLineAims:
        m_profile.home = RaidGame::withGuns(m_data, m_profile.home, "scupper");
        setOut(RaidGame::Kit::Own);
        m_loot->pack.kit.slots[Pack::kTool] = {"line_gun", 1};
        m_game->skipAhead(400.0f);
        stand({-224.70f, 7.05f, -153.70f}, 0.0f, 0.0f);
        break;
    case kFirstShots: case kFirstShots + 1: case kFirstShots + 2: case kFirstShots + 3: case kFirstShots + 4:
    case kFirstShots + 5: case kFirstShots + 6: case kFirstShots + 7: case kFirstShots + 8: case kFirstShots + 9:
        return stageFirst(run, stand);
    default: // 12: as much on the screen as there can be
        m_profile.pack = old;
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(1000.0f);
        give({{"copper_cable", 3}, {"medicine", 2}, {"wheel_motor", 1}});
        stand(map.exits[exit("Skip, lightship")].at + vec3(-1.0f, 0.0f, -1.0f), up, 0.0f);
        m_game->hurt(40.0f, m_sim->motor().feet() + vec3(-3.0f, 0.0f, 0.0f));
        m_saveError = "Not saved: can't write '/home/somebody/.local/share/Standard/Wrackline/saves/wrackline-raid.save.tmp'";
        break;
    }
    placeProps(true);
    m_shown.clear(); // what happened before the picture was taken
}

// Over the yard of Pumphouse Nine on a line: 37 shoots it and slides down it, 38 keeps aiming. In steps, so that it can be filmed.
void RaidScene::lineShot() {
    const int t = m_actionStep++;
    m_sim->setHealth(100.0f);
    if (t < 20 || m_raidShot == kLineAims) {
        const vec3 d = glm::normalize(vec3(-234.05f, 3.82f, -169.90f) - m_sim->camera(1.0f).eye);
        m_sim->setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
    }
    m_sim->lineInput.held = t > 10 && (t < 50 || m_raidShot == kLineAims);
    m_use = t == 100;
}

// --flats --raid-shot 150 to 172: you on the real ground, for judging the display there.
void RaidScene::stageFlats() {
    constexpr float dt = 1.0f / 60.0f;
    const auto* land = dynamic_cast<const FlatsLand*>(m_land.get());
    if (!land) throw std::runtime_error("--raid-shot 150 and up need --flats");
    const auto run = [&](float seconds, bool use = false) {
        for (float t = 0.0f; t < seconds; t += dt) {
            m_game->step(m_input, {std::exchange(use, false), !m_screen.visible(), m_screen.openCase()}, dt);
            physics().step(dt);
            stepped();
            lootEvents();
        }
    };
    const auto look = [&](const vec3& at) {
        const vec3 to = at - m_sim->motor().feet() - vec3(0.0f, 1.6f, 0.0f);
        m_sim->setLook(std::atan2(-to.x, -to.z), std::atan2(to.y, glm::length(vec2(to.x, to.z))));
    };
    const auto stand = [&](const vec3& eye, const vec3& at) { // on what is under the eye
        const RayHit floor = physics().raycast(Ray{eye, vec3(0, -1, 0)}, 12.0f, kLayerWorld);
        m_sim->motor().teleport((floor ? floor.point : eye - vec3(0.0f, 1.7f, 0.0f)) + vec3(0.0f, 0.03f, 0.0f));
        look(at);
        run(0.6f);
        look(at);
    };
    const auto place = [&](ExitKind kind) {
        for (const ExitPlace& e : m_game->map().exits)
            if (e.kind == kind) return e;
        throw std::runtime_error("the Flats have no such way out");
    };
    m_profile.home = RaidGame::firstHome(m_data);
    if (!m_how.guns.empty()) m_profile.home = RaidGame::withGuns(m_data, m_profile.home, m_how.guns);
    if (m_raidShot == kRifleShot) {
        Things kit = {
            {{Where::Storage, 0}, {.item = "halyard", .count = 1, .mods = {"halyard_barrel_brake_3", "halyard_magazine_long_3", "halyard_sight_magnified_3"}, .level = kMostLevel}},
            {{Where::Storage, 1}, {"big_pack", 1}},
            {{Where::Storage, 2}, {"vest_75", 1}},
            {{Where::Storage, 3}, {.item = "kedge", .count = 1, .mods = {"kedge_barrel_far", "bodkin_magazine_long_3"}, .level = kMostLevel}},
        };
        for (int i = 0; i < 5; ++i) kit.push_back({{Where::Storage, 4 + i}, {"halyard_round", 60}});
        for (int i = 0; i < 2; ++i) kit.push_back({{Where::Storage, 9 + i}, {"bodkin_round", 60}});
        m_profile.home = toJson(kit);
    }
    m_profile.raids = 2;
    m_profile.difficulty = Difficulty::Fair;
    // 150 to 157 stand where the sites have themselves painted from, and at that minute.
    static constexpr const char* kPlaces[] = {"causeway:home", "cable-halls:yard", "pumphouse:front", "marigold:from the bank", "keelyard:dock", "outfall:mouths", "ponds:walk", "flats:bell"};
    const int n = m_raidShot - 150;
    if (n == 12) { // your lost pack, up the beach
        const vec3 fell{-60.0f, 0.0f, -120.0f};
        const Things lost = {{{Where::Kit, Pack::kGuns}, {"scupper", 1, 1}}, {{Where::Pack, 0}, {"scupper_round", 24, 24}}};
        m_profile.pack = LostPack{m_game->map().wrack(fell, m_rules.times.wrackLine), toJson(lost), 2};
    }
    m_controlFilm = m_game->map().lockdown && (m_raidShot == 180 || m_raidShot == 181);
    if (m_controlFilm || (m_game->map().lockdown && (n == 2 || n == 3))) m_game->plan({.posts = std::vector<Post>{}});
    setOut(RaidGame::Kit::Own);
    if (m_game->map().lockdown) {
        if (m_raidShot == 182 || m_raidShot == 183) {
            const auto& exits = m_game->map().exits;
            const auto kind = m_raidShot == 182 ? ExitKind::Breach : ExitKind::Hoist;
            const auto exit = std::find_if(exits.begin(), exits.end(), [kind](const ExitPlace& e) { return e.kind == kind; });
            if (exit == exits.end()) throw std::runtime_error("Missing Uplands extraction site");
            m_motion = exitFilm(*exit, static_cast<int>(exit - exits.begin()), m_game->raid()->water(), 0.0f);
            m_sim->motor().teleport(m_motion.start);
        }
        const auto console = [&](Device d) {
            const auto& s = Raid::station(d);
            stand({s.anchor.x, s.floor + 1.7f, s.anchor.z + 0.78f}, s.anchor);
        };
        if (n == 1 || n == 2 || n == 3) console(Device::Archive);
        if (n == 2 || n == 3) {
            run(2.4f, true);
            if (!m_game->raid()->archived()) throw std::runtime_error("Archive shot failed");
            console(Device::Relay);
        }
        if (n == 3) {
            run(2.1f, true);
            if (!m_game->raid()->linked()) throw std::runtime_error("Relay shot failed");
            m_game->skipAhead(m_game->raid()->times().length - 90.0f);
            stand({-186, 5.7f, -95}, {-200, 6, -95});
        }
        if (n == 4) openChart(true);
        if (n == 0) run(0.6f);
        placeProps(true);
        m_shown.clear();
        return;
    }
    if (m_raidShot == kPumpWalk) {
        m_game->skipAhead(540.0f);
        stand({-228.5f, 1.7f, -115.0f}, {-228.5f, -1.7f, -120.0f});
    } else if (m_raidShot == kBankWalk || m_raidShot == kBankRun) {
        // Cross the twisted sand cell on the eastern bank at (361.67, -389.79).
        m_game->skipAhead(540.0f);
        stand({361.67f, 8.0f, -384.0f}, {361.67f, 2.0f, -390.0f});
    } else if (pondsShot(m_raidShot)) {
        const SiteFile* ponds = land->site("ponds");
        if (!ponds) throw std::runtime_error("Ponds swim shots need the Settling Ponds site");
        // The raid ends at high water. Leave twelve seconds for the approach and recovery.
        if (m_raidShot == kPondsHigh) m_game->skipAhead(m_game->raid()->times().length - 12.0f);
        m_sim->motor().teleport(ponds->at + vec3(53.0f, 0.1f, 1.0f));
        m_sim->setLook(math::kPi, -0.2f);
    } else if (m_raidShot == kKickShot || m_raidShot == kBareKickShot) {
        Pack& pack = m_loot->pack;
        for (int g = 0; g < kWeaponCount; ++g)
            if (const ItemDef* rounds = m_data.ammoFor(weaponItem(g))) pack.useUp(rounds->id, pack.count(rounds->id));
        if (m_raidShot == kBareKickShot) pack.kit.slots[Pack::kGuns] = pack.kit.slots[Pack::kGuns + 1] = Stack{};
        run(0.6f);
        const vec3 feet = m_sim->motor().feet();
        const float yaw = m_sim->yaw();
        const vec3 at = feet + yawForward(yaw) * 1.28f;
        const vec2 p(at.x, at.z);
        m_sim->arrive({"kick", RobotKind::Picker, {at, yaw + math::kPi}, {p - vec2(6.0f), p + vec2(6.0f)}, {at}});
        look(at + vec3(0, 0.85f, 0));
    } else if (m_raidShot == kExitGuideShot || m_raidShot == kRifleShot) {
        // Early at the Causeway, looking across several distant exits that are still closed.
        m_game->skipAhead(94.0f);
        m_sim->setLook(math::radians(155.0f), -0.07f);
        run(0.6f);
    } else if (m_raidShot == kRepairShot || m_raidShot == kNoPlateShot) {
        Pack& pack = m_loot->pack;
        pack.kit.slots[Pack::kVest] = Stack{"vest_75", 1};
        if (m_raidShot == kRepairShot) pack.bag.add(m_data, "shell_plate", 2);
        m_game->hurt(40.0f, m_sim->motor().feet() + yawForward(m_sim->yaw()) * 3.0f);
        run(1.2f);
        openPack(-1);
    } else if (n < static_cast<int>(std::size(kPlaces)) || m_raidShot == kBareCauseway) {
        std::string why;
        const auto pictures = land->pictures(kPlaces[m_raidShot == kBareCauseway ? 0 : n], &why);
        if (pictures.empty()) throw std::runtime_error(why);
        const SiteFile::Shot& s = *pictures.front().shot;
        m_game->skipAhead(s.minute * 60.0f);
        stand(s.eye, s.look);
    } else if (n == 8 || n == 14) { // at the first skip's post; 164: a car is here
        const ExitPlace e = place(ExitKind::Skip);
        m_game->skipAhead(420.0f);
        const vec3 beside = e.at + vec3(-1.0f, 1.7f, -1.2f);
        stand(beside, e.at + vec3(0.0f, 1.0f, 0.0f));
        if (n == 14) {
            run(dt, true);
            m_game->skipAhead(41.0f);
            stand(e.at + vec3(-7.0f, 1.7f, -9.0f), e.board + vec3(0.0f, 1.2f, 0.0f));
        }
    } else if (n == 9 || n == 13) { // at a case; 163: and through it
        m_game->skipAhead(300.0f);
        const Spot s = m_loot->cases().front().spot;
        stand(s.position + glm::angleAxis(s.yaw, math::kUp) * vec3(0.3f, 1.7f, -1.5f), s.position + vec3(0.0f, 0.4f, 0.0f));
        if (n == 13) {
            run(dt, true);
            run(m_data.rules.openTime + 1.7f);
        }
    } else if (n == 10) { // a Drover hunts you
        m_game->skipAhead(300.0f);
        for (const auto& r : m_sim->robots())
            if (r->kind() == RobotKind::Drover) {
                const vec3 at = r->position();
                stand(at + yawForward(r->yaw()) * 17.0f + vec3(0.0f, 2.5f, 0.0f), at + vec3(0.0f, 1.0f, 0.0f));
                m_sim->makeNoise({m_sim->motor().feet(), 60.0f});
                run(2.2f);
                look(r->position() + vec3(0.0f, 1.0f, 0.0f));
                break;
            }
    } else if (n == 11) { // the last water, with every way out held up
        const auto pictures = land->pictures("flats:road to the dam");
        m_game->skipAhead(m_game->raid()->times().length - 150.0f);
        if (!pictures.empty()) stand(pictures.front().shot->eye, pictures.front().shot->look);
        m_showAll = true;
    } else if (n == 12) {
        const vec3 at = m_game->raid()->lostPack()->at;
        m_game->skipAhead(240.0f);
        stand(at + vec3(3.0f, 2.0f, 24.0f), at + vec3(0.0f, 0.5f, 0.0f));
    } else if (n == 15 || m_raidShot == kBareField) { // by the wreck and the creek, looking out to the Barrage: the place the first mockup shows
        m_game->skipAhead(300.0f);
        stand({-8.0f, 4.0f, 14.0f}, {-1.0f, -4.6f, 110.0f});
    }
    placeProps(true);
    m_shown.clear();
}

// 60 and up: the map, on the real Flats (--flats).
void RaidScene::stageChart() {
    const int n = m_raidShot - 60;
    m_profile.pack = LostPack{{88.0f, 7.0f, -404.0f}, toJson(Things{{{Where::Pack, 0}, {"scupper_round", 24, 24}}}), 2};
    const std::vector<vec2> way = {{0.0f, -392.0f}, {-20.0f, -330.0f}, {-120.0f, -262.0f}, {-190.0f, -200.0f}, {-222.0f, -150.0f}, {-190.0f, -96.0f}, {-128.0f, -40.0f}, {-60.0f, 6.0f}, {-6.0f, 20.0f}};
    m_profile.raids = 2;
    ChartNotes notes;
    if (n > 0) {
        notes.add(Sign::Ring, {188.0f, 118.0f});
        notes.add(Sign::Cross, {-236.0f, -168.0f});
        notes.add(Sign::Danger, {-34.0f, 300.0f});
        notes.add(Sign::Case, {-172.0f, 86.0f});
        notes.add(Sign::Ask, {316.0f, -120.0f});
        notes.add(Sign::Arrow, {90.0f, 92.0f});
        notes.add(Sign::Course, {147.0f, -138.0f});
        for (size_t i = 0; i + 1 < way.size(); ++i)
            for (float t = 0.0f; t < 1.0f; t += 0.05f) notes.walk(3, glm::mix(way[i], way[i + 1], t) + vec2(std::sin(t * 6.0f + static_cast<float>(i)), std::cos(t * 5.0f)) * 5.0f);
    }
    m_profile.chart = Json{{m_land->key(), notes.save()}};
    m_game->help.heavyPatrols = m_game->help.hearGantry = n >= 2;
    setOut(RaidGame::Kit::Own);
    static constexpr float kMinutes[] = {0.0f, 11.0f, 14.5f, 20.5f, 11.0f, 11.0f, 11.0f, 11.0f, 11.0f, 11.0f};
    if (n > 0) m_game->skipAhead(kMinutes[n] * 60.0f);
    const vec2 at = n == 0 ? vec2(m_land->start().position.x, m_land->start().position.z) : way.back();
    m_sim->motor().teleport({at.x, m_land->height(at.x, at.y) + 0.05f, at.y});
    m_sim->setLook(-0.9f, 0.0f);
    placeProps(true);
    m_shown.clear();
    openChart(n != 7); // 7: as it opens
    if (n == 4) m_chart.view().look(m_chart.sheet()->toSheet({40.0f, 0.0f, 20.0f}), 2.4f);
    if (n == 4) m_chart.point(m_chart.view().toScreen(m_chart.sheet()->toSheet({-41.0f, 0.0f, 159.0f})));
    if (n == 5) m_chart.view().look(m_chart.sheet()->toSheet({-180.0f, 0.0f, 100.0f}), ChartView::kClosest);
    if (n == 6) m_chart.preview(21.0 * 60.0);
    if (n == 8) m_notes.load({});
}

// What the ears hear, with --skills: machines around you, a closed supply container, a wreck with its core, and all of it.
void RaidScene::stageEars() {
    setOut(RaidGame::Kit::Own);
    m_game->skipAhead(400.0f);
    // For the picture nobody sees or hears you: those who do have other marks.
    RobotTuning& r = m_tuning.robots;
    r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = m_tuning.locker.sees = 0.01f;
    m_tuning.move.noiseJog = m_tuning.move.noiseMantleLow = 0.0f;
    const auto stand = [this](const vec3& at, float yaw) {
        m_sim->motor().teleport(at + vec3(0, 0.3f, 0));
        m_sim->setLook(yaw, -0.03f);
        PlayerInput in;
        for (int i = 0; i < 90; ++i) in.move = {0.0f, i < 40 ? 1.0f : 0.0f}, m_game->step(in, {}, 1.0f / 60.0f), physics().step(1.0f / 60.0f); // some steps, so that you look where you go
        m_ears.clear();
        m_ears.update(*m_game, m_game->help.skills, m_game->help.practice, 1.0f), m_ears.update(*m_game, m_game->help.skills, m_game->help.practice, 1.0f / 60.0f);
    };
    // Where most of it can be heard, by trying a grid, and nobody has noticed you.
    vec3 best{0.0f};
    int most = -1;
    const auto& robots = m_sim->robots();
    const auto& cases = m_loot->cases();
    if (m_raidShot >= 52)
        for (const auto& r : robots)
            if (r->kind() == RobotKind::Drover || r->kind() == RobotKind::Picker) {
                for (int i = 0; i < 400 && !r->dead(); ++i) r->hit(m_sim->context(), kNullEntity, 0, 1000.0f, 1.0f, r->position() + vec3(0, 0.6f, 0), {1, 0, 0});
                for (int i = 0; i < 1200; ++i) m_game->step({}, {}, 1.0f / 60.0f), physics().step(1.0f / 60.0f);
                if (std::any_of(cases.begin(), cases.end(), [&](const Loot::Case& c) { return m_loot->holdsCore(c); })) break;
            }
    const vec3 from = m_game->ground().start().position;
    for (float x = -60.0f; x <= 60.0f; x += 6.0f)
        for (float z = -40.0f; z >= -400.0f; z -= 6.0f) {
            const vec3 at(x, m_land->height(x, z), z);
            if (at.y < m_game->raid()->water() + 0.2f) continue;
            int n = 0;
            float close = 1.0e9f;
            for (const auto& r : robots) {
                const float away = glm::distance(r->position(), at);
                if (r->dead()) continue;
                close = std::min(close, away);
                n += away < std::min(m_game->help.skills.hearsMachines, soundCarries(m_game->help.practice, r->kind())) ? (m_raidShot == 50 || m_raidShot == 53 ? 3 : 1) : 0;
            }
            for (const Loot::Case& c : cases) {
                const float away = glm::distance(c.spot.position, at);
                if (m_loot->holdsCore(c) && away < 20.0f && away > 5.0f) n += m_raidShot >= 52 ? 6 : 0;
                if (c.supply && c.sealed && away < 11.0f && away > 3.0f) n += m_raidShot >= 51 ? 3 : 0;
            }
            if (close > 24.0f && n > most) most = n, best = at;
        }
    stand(most > 0 ? best : from, m_raidShot == 53 ? 0.0f : math::kPi);
    m_props.place(m_game->raid(), true);
    m_shown.clear();
}

void RaidScene::showPicture() {
    m_siteShot = m_pictures[m_picture].shot;
    m_pictureFrame = 0;
    m_sim->setHealth(100.0f);
    m_game->skipAhead(m_siteShot->minute * 60.0f - static_cast<float>(m_game->raid()->seconds()));
    placeProps(true);
    m_shown.clear();
}

// Some frames for each, until everything stands where it belongs, and the last of them are drawn, also with a hidden
// window. In the first of those the eye and the reflections start anew.
void RaidScene::takePictures() {
    namespace fs = std::filesystem;
    if (!m_how.fxAt.empty()) return playMoments();
    const int kDrawn = std::max(m_how.drawn, 1), kSettle = 12 + kDrawn;
    if (m_pictureFrame == kSettle) { // it was taken with the last frame
        const RenderStats& r = app().renderer().stats();
        SD_INFO("{}: {} draw calls, {} of them for the sun's shadows, {} for those of lamps and {} for reflections; {} lights, {}k triangles", m_pictures[m_picture].name, r.drawCalls, r.sunShadowDraws, r.shadowDraws - r.sunShadowDraws, r.probeDraws, r.lights, r.triangles / 1000);
        if (++m_picture == m_pictures.size()) {
            app().quit();
            return;
        }
        showPicture();
    }
    if (m_pictureFrame <= kSettle - kDrawn) app().renderer().resetHistory();
    if (++m_pictureFrame < kSettle) {
        if (m_pictureFrame > kSettle - kDrawn) app().renderer().requestCapture({});
        return;
    }
    fs::path file = m_how.picturesTo;
    if (m_pictures.size() > 1 || !file.has_filename() || fs::is_directory(file)) {
        std::string name = m_pictures[m_picture].name;
        std::replace(name.begin(), name.end(), ':', '_');
        std::replace(name.begin(), name.end(), ' ', '-');
        std::error_code ec;
        fs::create_directories(file, ec);
        file /= name + ".png";
    }
    app().renderer().requestCapture(file.string());
}

// --fx-at: every moment in every view, played where the middle of the picture meets the ground or the water.
void RaidScene::playMoments() {
    constexpr std::array<int, 12> kAt{1, 3, 6, 9, 14, 22, 34, 50, 80, 120, 180, 260};
    constexpr int kSettle = 14;
    if (m_moments.empty()) {
        std::stringstream list(m_how.fxAt);
        for (std::string one; std::getline(list, one, ',');) {
            std::erase(one, ' ');
            m_moments.push_back(one);
        }
    }
    const std::string& what = m_moments[m_moment];
    const int step = m_pictureFrame++ - kSettle;
    if (step < -1) app().renderer().resetHistory();
    if (step == -kSettle) m_effects.clear();
    vec3 at = m_siteShot->look, normal = math::kUp;
    const vec3 way = glm::normalize(m_siteShot->look - m_siteShot->eye);
    if (const RayHit hit = physics().raycast(Ray{m_siteShot->eye, way}, 300.0f, kLayerWorld)) at = hit.point, normal = hit.normal;
    vec3 on = at;
    if (const float sea = m_sim->waterAt(at); sea > at.y && way.y < -1.0e-3f) on = m_siteShot->eye + way * ((sea - m_siteShot->eye.y) / way.y);
    const vec3 side = glm::normalize(glm::cross(way, math::kUp));
    const auto play = [&](FxEvent e) { m_shown.push_back(e); };
    if (step == 0) {
        if (what == "shell") play({.type = Fx::Shell, .position = at, .strength = 3.0f});
        else if (what == "rocket") play({.type = Fx::RocketBurst, .position = at, .normal = normal, .strength = 1.2f});
        else if (what == "splash" || what == "fall") play({.type = Fx::Splash, .position = on, .strength = what == "fall" ? 1.0f : 0.25f});
        else if (what == "land") play({.type = Fx::Land, .position = at, .strength = 1.0f});
        else if (what == "fog") m_sim->smoke().add(at, m_sim->tuning().gadgets.fogWidth, 0.6f, 20.0f), play({.type = Fx::FogBurst, .position = at});
    }
    if (what == "shots" && step >= 0 && step < 50 && step % 6 == 0) { // a burst that wanders
        const vec3 to = m_siteShot->look + side * (0.05f * static_cast<float>(step) - 1.2f) + vec3(0, 0.25f * std::sin(static_cast<float>(step)), 0);
        if (const RayHit hit = physics().raycast(Ray{m_siteShot->eye, glm::normalize(to - m_siteShot->eye)}, 300.0f, kLayerWorld)) {
            if (const float sea = m_sim->waterAt(hit.point); sea > hit.point.y) play({.type = Fx::Splash, .position = vec3(hit.point.x, sea, hit.point.z), .strength = 0.25f});
            else play({.type = Fx::WallHit, .position = hit.point, .normal = hit.normal});
        }
    }
    if (what == "steps" && step >= 0 && step < 200 && step % 20 == 0) // somebody wades past
        play({.type = Fx::Footstep, .position = on + side * (0.055f * static_cast<float>(step) - 3.0f), .value = m_sim->waterAt(at) > at.y ? 1 : 0, .strength = 0.7f});
    if (std::find(kAt.begin(), kAt.end(), step + 1) != kAt.end() || step < 0) app().renderer().requestCapture({}); // what the renderer remembers
    if (std::find(kAt.begin(), kAt.end(), step) != kAt.end()) {
        std::error_code ec;
        std::filesystem::create_directories(m_how.picturesTo, ec);
        std::string name = m_pictures[m_picture].name;
        std::replace(name.begin(), name.end(), ':', '_');
        char file[128];
        std::snprintf(file, sizeof(file), "/%s_%s_%03d.png", name.c_str(), what.c_str(), step);
        app().renderer().requestCapture(m_how.picturesTo + file);
    }
    if (step <= kAt.back()) return;
    if (++m_moment == m_moments.size()) m_moment = 0, ++m_picture;
    if (m_picture == m_pictures.size()) {
        m_picture = 0;
        app().quit();
        return;
    }
    showPicture();
}

// --- Self-test --------------------------------------------------------------------------------

// Presses real keys on the real scene and checks what comes out. Counted in drawn frames, because
// no step runs while a page is open; what has to take a certain time waits for it.
void RaidScene::selftestStep() {
    // Through SDL's own queue, so they arrive like any other key: on the next frame.
    const auto press = [](SDL_Scancode key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        SDL_PushEvent(&e);
    };
    const auto click = [](bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = down;
        SDL_PushEvent(&e);
    };
    const auto tap = [&](SDL_Scancode key) {
        press(key, true);
        m_releases.push_back({key, m_frame + 2});
    };
    const int t = m_frame - m_phaseStart;
    const bool slow = app().timing().timeSeconds - m_phaseTime > 60.0; // whatever it waits for won't come
    ++m_frame;
    std::erase_if(m_releases, [&](const auto& r) {
        if (m_frame <= r.second) return false;
        press(static_cast<SDL_Scancode>(r.first), false);
        return true;
    });
    const auto check = [&](bool ok, const std::string& what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_failures;
    };
    const auto go = [&](int phase) {
        m_phase = phase;
        m_phaseStart = m_frame, m_phaseTime = app().timing().timeSeconds;
        m_sub = 0;
    };
    const auto done = [&] {
        g_exitCode = m_failures ? 1 : 0;
        if (m_failures) SD_INFO("selftest: FAILED"); // else onQuit() has the last word
        app().quit(g_exitCode);
        go(-1);
    };
    // True once it is so; gives up after a while.
    const auto until = [&](bool ok, const std::string& what) {
        if (ok) check(true, what);
        else if (slow) {
            check(false, what);
            done();
        }
        return ok;
    };
    const auto read = [&] {
        RaidProfile p;
        std::string error;
        if (!m_store->read(p, &error)) check(false, "the file can be read: " + error);
        return p;
    };
    const auto stand = [&](const vec3& at, float yaw) {
        m_sim->motor().teleport(at);
        m_sim->setLook(yaw, 0.0f);
    };
    const auto place = [&](const std::string& name) {
        for (size_t i = 0; i < m_game->raid()->exits(); ++i)
            if (m_game->raid()->place(i).name == name) return i;
        return size_t(0);
    };
    const std::string blocked = app().saves().pathOf(RaidStore::kSlot) + ".tmp";
    static const char* const kExits[] = {"Causeway gate", "Skip, lightship", "Boat, Cable Halls", "Service hatch"};
    const Raid* raid = m_game->raid();
    const float west = 0.5f * math::kPi, up = math::kPi;

    switch (m_phase) {
    case 0: // the start page, then the free kit
        if (t == 0) {
            check(m_page == Page::Start && !m_profile.inRaid() && m_profile.raids == 0, "a clean folder starts at home");
            check(app().timeScale() == 0.0f, "nothing moves behind the start page");
        }
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "Enter sets out")) {
            check(m_loot->pack.count("bodkin") == 1 && m_loot->pack.count("halyard") == 0, "with the free kit");
            check(read().inRaid() && read().raids == 1, "the raid is in the file as soon as it begins");
            m_feetWas = m_sim->motor().feet();
            press(SDL_SCANCODE_W, true);
            m_sinceSave = m_rules.times.autosaveEvery - 0.5f; // not a whole minute here
            go(1);
        }
        break;
    case 1: // walk, then pause
        if (m_sub == 0 && raid->seconds() > 1.5) {
            press(SDL_SCANCODE_W, false);
            check(m_sim->motor().feet().z < m_feetWas.z - 2.0f, "W walks toward the sea");
            const double saved = read().raid["raid"]["seconds"].get<double>();
            check(saved > 0.3 && saved < 1.0, "the raid was saved on the way");
            tap(SDL_SCANCODE_ESCAPE);
            m_sub = 1;
            break;
        }
        if (m_sub == 1 && until(m_page == Page::Pause, "Esc opens the pause page")) {
            m_secondsWas = raid->seconds();
            m_waterWas = m_props.sea();
            m_feetWas = m_sim->motor().feet();
            m_stepsWas = app().timing().fixedSteps;
            press(SDL_SCANCODE_W, true); // does nothing here
            go(2);
        }
        break;
    case 2: // nothing moves for a second and a half; save, and go on from the file
        if (m_sub == 0 && app().timing().timeSeconds - m_phaseTime > 1.5) {
            m_sub = m_frame;
            press(SDL_SCANCODE_W, false);
            check(raid->seconds() == m_secondsWas, "the raid's clock stands still while the page is open");
            check(m_props.sea() == m_waterWas && m_game->water() == m_waterWas, "so does the water");
            check(app().timing().fixedSteps == m_stepsWas && app().timeScale() == 0.0f, "so do its waves: no step ran");
            check(m_sim->motor().feet() == m_feetWas, "and you");
            check(read().raid == m_game->checkpoint(), "the pause saved the raid");
            tap(SDL_SCANCODE_DOWN);
        }
        if (m_sub > 0 && m_frame == m_sub + 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub > 0 && m_frame > m_sub + 4 && until(m_page == Page::Start, "\"Save and go to the start page\" goes there")) {
            m_resumed = Json();
            m_profile = read(); // as after a new start
            check(m_profile.inRaid(), "the file has the raid");
            openStart();
            go(3);
        }
        break;
    case 3:
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "\"Go on with raid 1\" goes on")) {
            const Json& was = m_profile.raid;
            check(m_resumed["raid"] == was["raid"] && m_resumed["raid"]["seconds"] == m_secondsWas, "the clock and the exits are as they were");
            check(m_resumed["parts"]["game"] == was["parts"]["game"] && glm::length(m_sim->motor().feet() - m_feetWas) < 0.1f, "you stand where you stood");
            check(m_resumed["carried"] == was["carried"] && m_loot->pack.count("bodkin_round") == m_data.rules.inFreeKit("bodkin_round"), "with the same pack");
            check(m_resumed == was, "and everything else is the same too");
            m_round = 0;
            go(5);
        }
        break;
    case 4: // on the start page: the next raid, with the free kit
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && m_page == Page::Play) go(5);
        else if (slow) until(false, "the next raid begins");
        break;
    case 5: { // each way out once
        const std::string name = kExits[m_round];
        const size_t i = place(name);
        const ExitPlace& p = raid->place(i);
        if (t == 0) {
            if (m_round == 0) {
                stand(p.at + vec3(4.0f, 0.05f, 0.0f), west);
                press(SDL_SCANCODE_W, true);
                go(6);
                break;
            }
            m_game->skipAhead(static_cast<float>(m_round == 3 ? 500.0 : raid->window(i).from + 10.0));
            if (m_round == 3) {
                stand(m_game->ground().things().front().at + vec3(0.0f, 0.05f, 1.0f), 0.0f);
                m_sim->setLook(0.0f, -0.8f);
            }
            else stand(raid->afloat(p.at) + vec3(-1.0f, m_round == 2 ? -1.0f : 0.05f, 0.0f), up);
        }
        const int ready = m_round == 3 ? 20 : 3; // the key is looked at first
        if (t == ready) {
            const HudPrompt& card = m_hud.state().prompt;
            check(card.key == "E" && card.at && (m_round == 3 ? card.item == kHatchKey : card.sign == exitSign(p.kind)), "the use key's card says it: " + card.verb + " " + card.thing);
            tap(SDL_SCANCODE_E);
        }
        if (t <= ready) break;
        if (m_round == 3) {
            if (m_sub == 0 && until(m_loot->pack.count(kHatchKey) == 1, "E takes the hatch key")) {
                stand(p.at + vec3(0.5f, 0.2f, 0.5f), up);
                m_sub = m_frame;
            } else if (m_sub > 0 && m_frame == m_sub + 4) {
                tap(SDL_SCANCODE_E);
                go(6);
            }
            break;
        }
        if (until(raid->exit(i).state == Raid::ExitState::Coming, m_round == 1 ? "E calls the skip" : "E rings for the boat")) {
            m_game->skipAhead(m_round == 1 ? 41.0f : 46.0f);
            check(raid->exit(i).state == Raid::ExitState::Here, "and it comes");
            placeProps(true);
            check(m_props.rideThere(i), "and can be seen");
            stand(raid->afloat(p.board) + vec3(0.0f, m_round == 2 ? -1.0f : 0.05f, -3.0f), up);
            press(SDL_SCANCODE_W, true);
            go(6);
        }
        break;
    }
    case 6: // out, and the last page
        if (m_sub == 0 && until(m_page == Page::End, std::string("out by: ") + kExits[m_round])) {
            press(SDL_SCANCODE_W, false);
            check(m_result && m_result->how == RaidEnd::Left && m_result->exit == kExits[m_round], "the last page says so");
            check(!read().inRaid(), "the file has no raid to go on with");
            m_sub = 1;
            m_phaseStart = m_frame, m_phaseTime = app().timing().timeSeconds;
            break;
        }
        if (m_sub == 1 && t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 1 && t > 4 && m_page == Page::Start) go(++m_round < 4 ? 4 : 7);
        else if (m_sub == 1 && slow) until(false, "Enter goes on to the start page");
        break;
    case 7: // your own things this time, and down
        if (t == 4) tap(SDL_SCANCODE_DOWN);
        if (t == 8) tap(SDL_SCANCODE_RETURN);
        if (t > 8 && until(m_page == Page::Play, "set out again")) {
            check(m_profile.raids == 5 && m_loot->pack.count("halyard") == 1 && m_loot->pack.count("bodkin") == 0, "with your own things, in raid 5");
            check(m_game->carried().read(read().home).has_value() && read().home.dump().find("\"halyard\"") == std::string::npos, "which are not at home any more");
            const Spot& s = m_loot->cases().front().spot;
            const vec3 front = glm::angleAxis(s.yaw, math::kUp) * vec3(0, 0, -1);
            stand(s.position + front * 1.5f + vec3(0, 0.05f, 0), std::atan2(front.x, front.z));
            m_sim->setLook(m_sim->yaw(), -0.28f);
            go(17);
        }
        break;
    case 17: // a supply case, the pack, a few shots and the page of the parts
        if (m_sub == 0 && t == 1) {
            check(m_raidHud.waysShown() >= 1 && m_raidHud.waysShown() <= 2, "the display names the nearest ways out");
            press(SDL_SCANCODE_V, true);
        }
        if (m_sub == 0 && t == 6) {
            const RaidHudState& guide = m_raidHud.state();
            size_t usable = 0;
            bool upcoming = false;
            for (const auto& e : guide.exits) {
                if (e.now || e.open) ++usable;
                else if (e.opens > 0.0 && e.opens < kNever) upcoming = true;
            }
            check(guide.all && guide.exits.size() == raid->exits() && m_raidHud.waysShown() == std::min<size_t>(3, usable + (upcoming ? 1 : 0)),
                  "holding V shows a short list while keeping every exit on the map");
            press(SDL_SCANCODE_V, false);
        }
        if (m_sub == 0 && t == 10) {
            const HudState& s = m_hud.state();
            const RaidHudState& r = m_raidHud.state();
            check(s.prompt.key == "E" && s.prompt.verb == "Open" && s.prompt.at, "the display says that E opens the case");
            check(s.load > 0.0f && s.loadMost >= s.load && s.others.size() + 1 <= 3 && s.gunKey == 1, "it has the weight of your pack and the guns you carry");
            check(r.hazard && !r.hazard->phase().empty() && r.hazard->level(0.0f) > r.hazard->level(0.4f) && r.length > r.seconds, "and the tide of the whole raid");
            const auto gate = std::find_if(r.exits.begin(), r.exits.end(), [](const auto& e) { return e.kind == ExitKind::Gate; });
            const vec3 d = gate == r.exits.end() ? vec3(0.0f) : raid->place(static_cast<size_t>(gate - r.exits.begin())).at - m_view.eye;
            // Clockwise from north, which is -Z, and east is +X.
            check(gate != r.exits.end() && std::abs(std::remainder(r.heading + gate->spot.angle - std::atan2(d.x, -d.z), math::kTau)) < math::radians(8.0f), "the compass has the gate where the map has it");
            tap(SDL_SCANCODE_E);
        }
        if (m_sub == 0 && t > 10 && until(m_screen.visible() && !m_loot->searching(m_loot->cases().front()), "one press of E opens the supply case, and it is searched")) {
            const Store& holds = m_loot->cases().front().holds;
            for (size_t i = 0; i < holds.slots.size() && m_found.empty(); ++i)
                if (const Stack s = holds.slots[i]; !s.empty() && m_loot->moveAny({Where::Case, static_cast<int>(i)}, Where::Pack, s.count, 0) > 0) m_found = s.item;
            check(!m_found.empty(), "something out of it goes into the pack: " + m_found);
            m_sub = 1;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 1 && t == 4) tap(SDL_SCANCODE_TAB);
        if (m_sub == 1 && t > 4 && until(!m_screen.visible(), "Tab closes it")) {
            check(m_hud.finds() >= 1, "and the display says what you took");
            m_foundWas = m_loot->pack.count("halyard_round");
            m_sub = 2;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 2 && t == 4) click(true);
        if (m_sub == 2 && t > 4 && until(m_loot->pack.count("halyard_round") < m_foundWas - 2, "the left mouse button fires rounds out of the pack")) {
            click(false);
            m_sub = 3;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 3 && t == 4) tap(SDL_SCANCODE_G);
        if (m_sub == 3 && t > 4 && until(m_screen.visible() && m_screen.parts()->visible(), "G opens the pack with the parts of the gun")) {
            check(app().timeScale() == 1.0f, "and the raid goes on meanwhile");
            ui().root().find("sheet/place/magazine")->click();
            m_sub = 4;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 4 && t == 4) {
            UiNode* part = ui().root().find("sheet/part/halyard_magazine_long");
            check(part && part->visible() && ui().root().find("sheet/part/halyard_magazine_heavy") == nullptr, "it offers the part you have, and not the one you don't");
            if (part) part->click();
        }
        if (m_sub == 4 && t > 8 && until(m_sim->guns().weapon().magazine == 40, "the part goes on while you stand still")) {
            check(m_loot->pack.count("halyard_magazine_long") == 0, "and it is out of the pack");
            m_sub = 5;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 5 && t == 4) tap(SDL_SCANCODE_G);
        if (m_sub == 5 && t > 4 && until(!m_screen.visible(), "G closes it again")) {
            check(m_page == Page::Play && m_sim->alive(), "and you are back in the raid");
            m_sim->setHealth(100.0f); // a machine may have hit you meanwhile
            m_foundWas = m_loot->pack.count("halyard_round");
            go(8);
        }
        break;
    case 8:
        if (t == 4) {
            check(m_rules.rules(raid->difficulty()).whenDown == WhenDown::OneRaidToFetch, "this is Fair Tide");
            tap(SDL_SCANCODE_K);
        }
        if (m_sub == 0 && t > 4 && until(std::abs(m_sim->health() - 50.0f) < 0.1f, "K takes 50 health")) {
            m_sub = m_frame + 4;
            break;
        }
        if (m_sub > 0 && m_frame == m_sub) tap(SDL_SCANCODE_K);
        if (m_sub > 0 && until(m_page == Page::Ending, "and again: down")) {
            m_stepsWas = app().timing().fixedSteps;
            const RaidProfile p = read();
            check(!p.inRaid() && p.pack.has_value(), "the file knows at once, and where the pack lies");
            go(9);
        }
        break;
    case 9:
        if (m_sub == 0 && until(m_page == Page::End, "then the last page")) {
            const u64 steps = app().timing().fixedSteps - m_stepsWas;
            check(steps >= 100 && steps <= 140, "after about two seconds");
            check(m_result && m_result->how == RaidEnd::Down && m_result->pack && !m_result->lost.empty(), "the pack is lost, and can be fetched");
            check(m_sim->health() <= 0.0f, "and nothing brings you back");
            m_sub = 1;
            m_phaseStart = m_frame, m_phaseTime = app().timing().timeSeconds;
            break;
        }
        if (m_sub == 1 && t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 1 && t > 4 && m_page == Page::Start) go(10);
        else if (m_sub == 1 && slow) until(false, "Enter goes on to the start page");
        break;
    case 10: // fetch it
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "the next raid begins")) {
            check(raid->lostPack().has_value(), "the lost pack lies there");
            if (raid->lostPack()) stand(raid->lostPack()->at + vec3(-1.0f, 0.4f, 0.0f), -west);
            go(11);
        }
        break;
    case 11:
        if (t == 4) check(m_hud.state().prompt.thing == "Your lost pack" && m_raidHud.state().lostPack, "the display knows of it");
        if (t == 4) tap(SDL_SCANCODE_E);
        if (m_sub == 0 && t > 4 && until(!raid->lostPack() && m_loot->pack.count("halyard") == 1, "E takes it back")) {
            check(m_loot->pack.count("halyard_round") == m_foundWas + m_data.rules.inFreeKit("halyard_round") && !m_props.packThere(), "with all that was in it");
            m_secondsWas = raid->seconds();
            tap(SDL_SCANCODE_T);
            m_sub = 1;
            break;
        }
        if (m_sub == 1 && until(raid->seconds() > m_secondsWas + 60.0, "T jumps one minute ahead")) {
            std::filesystem::create_directory(blocked); // now nothing can be written there
            go(12);
        }
        break;
    case 12: // a save that fails, and one that can't be read
        if (t == 4) tap(SDL_SCANCODE_ESCAPE);
        if (m_sub == 0 && t > 4 && until(m_page == Page::Pause, "Esc opens the pause page")) {
            check(!m_saveError.empty(), "which says that it could not save: " + m_saveError);
            check(read().raid["raid"]["seconds"].get<double>() < 1.0, "the file from before is still good");
            std::filesystem::remove(blocked);
            tap(SDL_SCANCODE_DOWN);
            m_sub = m_frame + 4;
            break;
        }
        if (m_sub > 0 && m_frame == m_sub) tap(SDL_SCANCODE_RETURN);
        if (m_sub > 0 && until(m_page == Page::Start, "to the start page")) {
            check(m_saveError.empty() && read().raid == m_game->checkpoint(), "saved on the second try");
            m_profile.raid["carried"] = "broken";
            openStart();
            go(13);
        }
        break;
    case 13:
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 0 && t > 4 && until(!m_error.empty(), "a raid that can't be read is not gone on with")) {
            const RaidProfile p = read();
            check(m_page == Page::Start && !p.inRaid() && p.raids == 5 && p.pack.has_value(), "it is as if you had never set out");
            m_sub = m_frame + 4;
            break;
        }
        if (m_sub > 0 && m_frame == m_sub) tap(SDL_SCANCODE_RETURN);
        if (m_sub > 0 && m_page == Page::Play) {
            m_game->skipAhead(static_cast<float>(raid->left()) - 30.0f);
            go(14);
        }
        break;
    case 14: // to the last second
        if (t == 4) tap(SDL_SCANCODE_T);
        if (m_sub == 0 && t > 4 && until(m_page == Page::Ending, "the sea takes you at the end")) {
            check(m_result && m_result->how == RaidEnd::Sea && !read().inRaid(), "and the file knows");
            m_sub = 1;
        }
        if (m_sub == 1 && m_page == Page::End) {
            m_sub = 2;
            m_phaseStart = m_frame + 10;
        }
        if (m_sub == 2 && t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 2 && m_page == Page::Start) go(15);
        else if (slow) until(false, "the last page and the start page after it");
        break;
    case 15: // and close the window in the middle of one: onQuit() has the last check
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "one more raid")) m_sub = 1, m_phase = 16;
        break;
    case 16:
        if (raid->seconds() > 0.5) done();
        break;
    default: break;
    }
}

} // namespace wl
