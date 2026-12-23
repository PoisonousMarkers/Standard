#include "RaidScene.h"
#include "HomeScene.h"
#include "SessionLog.h"
#include <SDL3/SDL_events.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>
#include <stdexcept>

namespace wl {

namespace {

constexpr float kSeeTheEnd = 2.0f; // seconds
constexpr float kDarkRoom = 0.76f, kDimRoom = 0.5f; // how much of the light of the sky is missing in the rooms of the sites

std::string metres(float v) {
    char b[24];
    std::snprintf(b, sizeof(b), "%.1f m", static_cast<double>(v));
    return b;
}
constexpr int kSiteShot = 99; // as a --raid-shot

} // namespace

// --- Setting up -------------------------------------------------------------------------------

RaidScene::RaidScene(RaidOptions o)
    : PackScene({.selftest = o.selftest, .shot = !o.siteShot.empty() ? kSiteShot : o.shot > 0 ? o.shot : -1, .gadgets = true, .panel = o.panel, .weather = o.weather, .skyAt = o.skyAt, .graphics = o.graphics, .screen = o.screen, .graphicsPage = o.graphicsPage}), m_how(o), m_raidShot(o.siteShot.empty() ? o.shot : kSiteShot), m_campaign(std::move(o.game)) {}

void RaidScene::onEnter() {
    std::string error;
    if (!m_data.load(&error)) throw std::runtime_error("the loot files: " + error);
    if (real()) m_rules = m_campaign->rules(); // with what the workshops change
    else loadRaidRules(m_rules);
    PackScene::onEnter();
    if (const auto* land = dynamic_cast<const FlatsLand*>(m_land.get())) { // the halls and holds that no sky gets into
        std::vector<SkyRoom> rooms;
        for (const SiteFile& site : land->files())
            for (const SiteFile::Room& r : site.rooms) rooms.push_back({{r.lo, r.hi}, r.mood == "dark" ? kDarkRoom : kDimRoom, r.mood == "dark" ? 0.4f : 0.25f});
        m_weather.setRooms(std::move(rooms));
    }
    m_sounds.setSurface([this](const FxEvent& e) { return groundAt(*m_sim, e.position) == Ground::Silt ? Sounds::Silt : Sounds::Concrete; });
}

Sim& RaidScene::makeSim(u32) {
    bool flats = m_how.flats || !m_how.siteShot.empty();
    if (real()) flats = m_campaign->out() ? m_campaign->profile.ground == kFlatsLand : !m_options.selftest && m_raidShot <= 0;
    else if (m_raidShot <= 0 && !m_options.selftest && !m_how.setOut) {
        RaidProfile p; // what can't be read is told on the start page
        if (RaidStore(app().saves()).read(p) && p.inRaid()) flats = p.ground == kFlatsLand;
    }
    std::shared_ptr<const FlatsLand> land;
    if (flats) m_land = land = FlatsLand::load((std::filesystem::path(app().saves().pathOf(RaidStore::kSlot)).parent_path() / "flats").string());
    else m_land = greyLand();
    if (!m_how.siteShot.empty()) {
        std::string why;
        m_pictures = land->pictures(m_how.siteShot, &why);
        if (m_pictures.empty()) throw std::runtime_error(why);
        // A raid's clock only goes forward.
        std::stable_sort(m_pictures.begin(), m_pictures.end(), [](const auto& a, const auto& b) { return a.shot->minute < b.shot->minute; });
        m_siteShot = m_pictures.front().shot;
    }
    m_game = std::make_unique<RaidGame>(world(), physics(), navigation(), m_tuning, m_rules, m_data, m_art, m_land);
    if (land) m_sites = std::make_unique<SiteView>(world(), app().renderer(), *land);
    return m_game->sim();
}

bool RaidScene::elsewhere() const { return m_raidShot <= 0 && !m_options.selftest && (m_land->key() == std::string(kFlatsLand)) != m_how.flats; }

void RaidScene::change(std::optional<RaidGame::Kit> setOut) {
    RaidOptions o = m_how;
    o.setOut = setOut;
    app().setScene(std::make_unique<RaidScene>(o));
}

std::string RaidScene::where(const vec3& p) const {
    const std::string site = m_land->siteAt(p);
    return site.empty() ? "Between two sites" : site;
}

SkyClock RaidScene::skyClock() const {
    SkyClock c;
    c.seed = static_cast<u32>(m_profile.raids) + 1u;
    if (const Raid* raid = m_game ? m_game->raid() : nullptr) {
        c.seconds = raid->seconds();
        c.length = raid->times().length;
        c.water = raid->water();
    }
    return c;
}

void RaidScene::opened() {
    m_showInfo = false; // F2 brings the frames a second
    m_benched = true;   // the yard's self-test is not run here
    camera.farPlane = m_sites ? 1400.0f : 600.0f; // the grey ground is 442 m long, the Flats 900
    environment.probePosition = vec3(0.0f, 9.0f, -30.0f);
    buildPack(m_game->loot());
    m_props.build(world(), m_art, m_game->map(), m_rules, *m_land);
    m_props.place(nullptr, true);
    m_raidHud.build(*this, !real());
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
    started();
}

void RaidScene::leaveTo(const std::string& notice) {
    app().setScene(std::make_unique<HomeScene>(Options{.gadgets = true, .panel = m_options.panel, .graphics = m_options.graphics}, HomeOptions{.on = true, .game = m_campaign, .notice = notice}));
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

void RaidScene::save() {
    m_sinceSave = 0.0f;
    if (real()) {
        if (m_campaign->out()) m_campaign->keep(*m_game);
        m_saveError.clear();
        m_campaign->save(&m_saveError);
        return;
    }
    if (!m_store) return;
    if (m_game->running() && m_page != Page::Start) m_profile.raid = m_game->checkpoint();
    m_saveError.clear();
    m_store->write(m_profile, &m_saveError);
}

// --- Pages ------------------------------------------------------------------------------------

void RaidScene::halt(Page page) {
    if (m_screen.visible()) closePack();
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
            s.where = m_rules.rules(static_cast<Difficulty>(d)).name + ", " + clockText(length - seconds) + " left";
    }
    for (size_t i = 0; i < kDifficulties; ++i) s.difficulties[i] = {m_rules.difficulties[i].name, difficultyText(m_rules.difficulties[i])};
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
    m_game->begin(m_profile, kit, m_options.selftest || m_raidShot > 0 ? 1u : std::random_device{}());
    started();
}

void RaidScene::started() {
    m_result.reset();
    m_raidHud.clear();
    m_tide.clear();
    clearShow();
    m_raidSounds.arrive(app().audio(), m_soundscape, *m_game);
    goPlay();
    save();
    m_props.place(m_game->raid(), true);
}

void RaidScene::goOn() {
    std::string error;
    m_raidHud.clear();
    m_tide.clear();
    if (real()) {
        if (!m_campaign->resume(*m_game, &error)) {
            SD_WARN("{}", error);
            save();
            return leaveTo(error + ". You have everything back that you set out with.");
        }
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
    m_raidSounds.arrive(app().audio(), m_soundscape, *m_game);
    goPlay();
    m_sinceSave = 0.0f;
    m_props.place(m_game->raid(), true);
}

// At once, before anything is shown: a raid that is over can't be gone on with.
void RaidScene::finish() {
    const Raid& raid = *m_game->raid();
    if (m_screen.visible()) closePack();
    m_result = raid.result();
    m_oldPackGone = raid.lostPack().has_value();
    m_oldPackRaid = m_oldPackGone ? raid.lostPack()->raid : 0;
    if (real()) {
        m_report = m_campaign->finish(*m_game);
        m_freeKit = m_report.freeKit;
    } else {
        m_freeKit = RaidGame::withFreeKit(m_data, m_profile);
        m_profile.finish(*m_result);
    }
    save();
    if (m_result->how == RaidEnd::Left) {
        openEnd();
        return;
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
    e.title = r.how == RaidEnd::Left ? "You got out" : r.how == RaidEnd::Down ? "You went down" : "The sea took you";
    e.facts.push_back(r.how == RaidEnd::Left ? std::pair<std::string, std::string>{"Way out", r.exit} : std::pair<std::string, std::string>{"Where", at});
    e.facts.push_back({"Time", clockText(r.seconds) + " of " + clockText(r.lasts)});
    e.facts.push_back({"Difficulty", m_rules.rules(r.difficulty).name});
    if (real()) {
        e.facts.push_back({"Machines", std::to_string(m_report.machines) + " broken"});
        e.facts.push_back({"Cases", std::to_string(m_report.cases) + " opened"});
    }
    e.found = summed(r.home, Which::Found);
    e.own = summed(r.home, Which::Own);
    e.lost = summed(r.lost, Which::All);
    e.coins = prices().rules.coins;
    if (r.pack) {
        const vec3 start = m_game->ground().start().position;
        const std::string site = m_land->siteAt(r.pack->at);
        e.pack = "Your pack lies on the wrack line, " + std::string(site == "Shore" ? "on the shore, " : site.empty() ? "" : "at " + site + ", ") +
                          std::to_string(static_cast<int>(std::lround(glm::length(r.pack->at - start)))) + " m from where a raid starts. It lies there in the next raid only.";
    } else if (!e.lost.empty()) {
        e.notes.push_back("What you lost is gone for good.");
    }
    if (m_oldPackGone) e.notes.push_back("The pack you lost in raid " + std::to_string(m_oldPackRaid) + " was not fetched. It is gone.");
    for (const std::string& c : m_report.contracts) e.contracts.push_back("You have what a contract asks for: " + c);
    if (m_freeKit) e.notes.push_back("The free kit goes back. You can have it again for every raid.");
    e.error = m_saveError;
    m_pages.end(e);
}

// --- The game ---------------------------------------------------------------------------------

// The guns and parts you have with you; "" asks for the gun.
std::function<bool(int, const std::string&)> RaidScene::benchHas() {
    return [this](int gun, const std::string& part) { return part.empty() ? m_sim->guns().has(gun) : m_game->hasPart(part); };
}

void RaidScene::takeEvents() {
    for (const RaidEvent& e : m_game->events) {
        m_raidSounds.tell(e);
        std::string line = e.text;
        if (e.type == RaidFx::Horn) line = "The Barrage horn sounds";
        if (e.type == RaidFx::PhaseBegins) {
            const auto is = [&](Phase p) { return e.text == phaseName(p); };
            line += is(Phase::Slack) ? ": the sea is at its lowest" : is(Phase::Flood) ? ": the water is rising" : is(Phase::LastWater) ? ": time to get out" : "";
        }
        m_raidHud.say(line, e.type == RaidFx::PhaseBegins ? "tide" : "");
    }
    m_game->events.clear();
}

void RaidScene::fixedUpdate(float dt) {
    if (m_page == Page::Ending) {
        m_ending += dt;
        if (m_ending >= kSeeTheEnd) openEnd();
        return;
    }
    read();
    if (menuOpen()) return;
    const bool skip = std::exchange(m_skip, false);
    if (skip) m_game->skipAhead(60.0f);
    if (std::exchange(m_hurt, false)) m_game->hurt(50.0f, m_sim->motor().feet() + yawForward(m_sim->yaw()) * 3.0f);
    busyHands();
    m_game->step(m_input, {std::exchange(m_use, false), !m_screen.visible(), m_screen.openCase()}, dt);
    m_input.walkOnly = false;
    stepped();
    lootEvents();
    takeEvents();
    m_props.place(m_game->raid(), skip);
    if (m_game->raid()->ended()) {
        finish();
        return;
    }
    m_sinceSave += dt;
    if (m_sinceSave >= m_rules.times.autosaveEvery) save();
}

void RaidScene::update(float dt) {
    if (m_options.selftest) selftestStep();
    if (m_siteShot && !m_how.picturesTo.empty()) takePictures();
    read();
    const Input& in = app().input();
    if (m_page == Page::Play && !menuOpen() && !m_bench.visible() && m_raidShot <= 0 && !real()) { // for trying things out
        m_skip |= in.pressed(SDL_SCANCODE_T);
        m_hurt |= in.pressed(SDL_SCANCODE_K);
    }
    PackScene::update(dt);
    if (m_screen.visible() && (menuOpen() || !m_sim->alive())) closePack();
    updatePack(dt);
    if (!m_settings.visible()) m_pages.update();
}

// --- Drawing ----------------------------------------------------------------------------------

RaidHudState::Spot RaidScene::spot(const vec3& p) const { return {bearing(p), metresTo(p), p.y - m_view.feet.y, inFront(p)}; }

// What the use key does for the raid comes before what lies about.
void RaidScene::fillHud(HudState& s) {
    PackScene::fillHud(s);
    m_dangers.clear();
    for (const HudState::Watcher& w : s.watchers) m_dangers.push_back({w.angle, w.mood == Mood::Hostile});
    const Raid* raid = m_game->raid();
    if (!raid || raid->ended()) {
        s.prompt = {};
        return;
    }
    if (Ahead a = raidAhead(*raid, {m_sim->motor().feet(), m_sim->alive(), false}, useKey(), m_loot->pack.count(kHatchKey) > 0); !a.prompt.empty()) {
        s.prompt = std::move(a.prompt);
        s.prompt.at = inFront(a.at);
    }
}

// Nobody should stand among bare white walls: a page until the ground is there, which takes a few seconds the first time.
void RaidScene::arrive() {
    halt(Page::Arrive);
    m_arriving = 0.0f;
    m_pages.arrive(m_rules.rules(m_game->raid() ? m_game->raid()->difficulty() : m_profile.difficulty).name);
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
            m_sites->update(camera.position, camera.fovY);
        }
        return;
    }
    PackScene::draw(m_game->running() ? alpha : 1.0f, dt); // once it is over the body stands still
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
    if (m_sites) {
        m_sites->update(camera.position, camera.fovY);
        m_loot->show(camera.position, std::tan(0.5f * camera.fovY) / std::tan(math::radians(30.0f)));
    }
}

void RaidScene::updateHud(float dt) {
    const bool bare = m_siteShot || (m_raidShot >= 13 && m_raidShot <= 19);
    m_hud.setVisible(m_page == Page::Play && !bare);
    m_raidHud.setVisible(!bare);
    m_raidHud.say(std::exchange(m_notice, {}), "notice", true); // all that is said comes in one place
    PackScene::updateHud(dt);
    RaidHudState s;
    s.error = m_saveError;
    if (m_page == Page::Ending) {
        s.ending = m_result->how == RaidEnd::Down ? "You went down" : "The sea took you";
        m_raidHud.update(s, dt);
        return;
    }
    const Raid& raid = *m_game->raid();
    const vec3 feet = m_view.feet;
    s.seconds = raid.seconds();
    s.length = static_cast<double>(raid.times().length);
    if (m_tide.empty()) m_tide = tideCurve(raid); // the same all raid long
    s.tide = m_tide;
    // +X is east on the map (ENVIRONMENTS.md, and so are the names in it), so north is -Z, out to the bank, and the
    // Barrage with the sea behind it lies south. A yaw grows to the left.
    s.heading = std::fmod(math::kTau - std::fmod(m_view.yaw, math::kTau), math::kTau);
    s.dangers = m_dangers;
    if (m_task) {
        s.task = m_task;
        if (m_taskAt) s.task->where = spot(*m_taskAt);
    }
    s.left = clockText(raid.left()) + " left";
    s.phase = phaseName(raid.phase());
    s.clock = clockText(raid.seconds()) + " of " + clockText(static_cast<double>(raid.times().length));
    s.hurry = raid.phase() == Phase::LastWater;
    s.leftShare = static_cast<float>(raid.left() / std::max<double>(raid.times().length, 1.0));

    const float ground = m_land->height(feet.x, feet.z), water = raid.water();
    s.place = where(feet);
    s.water = "Water " + metres(water) + (raid.phase() == Phase::Ebb ? ", falling" : raid.phase() == Phase::Slack ? ", at its lowest" : ", rising") + "; ground " + metres(ground);
    const double floods = raid.untilFlooded(ground);
    s.floods = floods <= 0.0 ? "Under water here, " + metres(water - ground) + " deep" : floods >= kNever ? "Stays dry here to the end" : "Floods here in " + clockText(floods);
    s.floodsSoon = floods < 60.0;
    s.waterAt = water;
    s.groundAt = ground;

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
        const bool ride = state == Raid::ExitState::Here && (place.kind == ExitKind::Skip || place.kind == ExitKind::Boat);
        const vec3 at = raid.afloat(ride ? place.board : place.at);
        RaidHudState::Spot where = spot(at + vec3(0.0f, ride ? 3.2f : markOver(place.kind), 0.0f));
        where.metres = metresTo(at);
        where.rise = at.y - feet.y;
        if (!ride && m_hud.state().prompt.at && raid.reach({m_sim->motor().feet(), m_sim->alive(), false}).exit == i) where.at.reset(); // the use key's card stands there already
        s.exits.push_back({place.name, status, place.kind, where.metres, now, open, waits ? opens : kNever, now ? raid.exit(i).goes - raid.seconds() : open && w.to < kNever ? closes : kNever, where});
    }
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
    s.packOpen = m_screen.visible();
    m_raidHud.update(s, dt);
}

void RaidScene::render(Renderer& renderer, float alpha) {
    if (menuOpen() || m_bench.visible()) m_raidHud.setVisible(false);
    m_raidSounds.update(app().audio(), m_soundscape, *m_game, soundPlace(), camera.position, math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f));
    PackScene::render(renderer, alpha);
}

// --- Screenshots ------------------------------------------------------------------------------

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
    if (m_raidShot >= 50 && m_raidShot != kSiteShot) return stageFlats();
    if (m_raidShot >= 40 && m_raidShot != kSiteShot) return stageTracks();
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
    case 25: // the same with the key for all ways out held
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
    case 6: // the lost pack on the wrack line
        m_profile.pack = old;
        setOut(RaidGame::Kit::Free);
        stand({1.0f, 5.0f, -4.0f}, up + 0.25f, 0.05f);
        break;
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
        setOut(RaidGame::Kit::Own);
        m_game->skipAhead(500.0f);
        give({{"copper_cable", 3}});
        stand(on(0, -100), 0.0f, 0.0f);
        m_game->hurt(100.0f, {0.0f, 3.0f, -60.0f});
        run(dt);
        finish();
        m_props.place(m_game->raid(), true);
        if (m_raidShot == 8) openEnd();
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
        setOut(RaidGame::Kit::Own);
        stand({-2.0f, 5.0f, -20.0f}, 0.0f, -0.05f);
        openBench();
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
    case 29: {
        setOut(RaidGame::Kit::Own);
        const RobotKind kind = std::array{RobotKind::Lark, RobotKind::Picker, RobotKind::Drover, RobotKind::Locker}[static_cast<size_t>(m_raidShot - 26)];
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
    m_props.place(m_game->raid(), true);
    m_shown.clear(); // what happened before the picture was taken
}

// --flats --raid-shot 50 to 64: you on the real ground, for judging the display there.
void RaidScene::stageFlats() {
    constexpr float dt = 1.0f / 60.0f;
    const auto* land = dynamic_cast<const FlatsLand*>(m_land.get());
    if (!land) throw std::runtime_error("--raid-shot 50 and up need --flats");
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
    m_profile.raids = 2;
    m_profile.difficulty = Difficulty::Fair;
    // 50 to 57 stand where the sites have themselves painted from, and at that minute.
    static constexpr const char* kPlaces[] = {"causeway:home", "cable-halls:yard", "pumphouse:front", "marigold:from the bank", "keelyard:dock", "outfall:mouths", "ponds:walk", "flats:bell"};
    const int n = m_raidShot - 50;
    if (n == 12) { // your lost pack, up the beach
        const vec3 fell{-60.0f, 0.0f, -120.0f};
        const Things lost = {{{Where::Kit, Pack::kGuns}, {"scupper", 1, 1}}, {{Where::Pack, 0}, {"scupper_round", 24, 24}}};
        m_profile.pack = LostPack{m_game->map().wrack(fell, m_rules.times.wrackLine), toJson(lost), 2};
    }
    setOut(RaidGame::Kit::Own);
    if (n < static_cast<int>(std::size(kPlaces))) {
        std::string why;
        const auto pictures = land->pictures(kPlaces[n], &why);
        if (pictures.empty()) throw std::runtime_error(why);
        const SiteFile::Shot& s = *pictures.front().shot;
        m_game->skipAhead(s.minute * 60.0f);
        stand(s.eye, s.look);
    } else if (n == 8 || n == 14) { // at the first skip's post; 64: a car is here
        const ExitPlace e = place(ExitKind::Skip);
        m_game->skipAhead(420.0f);
        const vec3 beside = e.at + vec3(-1.0f, 1.7f, -1.2f);
        stand(beside, e.at + vec3(0.0f, 1.0f, 0.0f));
        if (n == 14) {
            run(dt, true);
            m_game->skipAhead(41.0f);
            stand(e.at + vec3(-7.0f, 1.7f, -9.0f), e.board + vec3(0.0f, 1.2f, 0.0f));
        }
    } else if (n == 9 || n == 13) { // at a case; 63: and through it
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
    }
    m_props.place(m_game->raid(), true);
    m_shown.clear();
}

void RaidScene::showPicture() {
    m_siteShot = m_pictures[m_picture].shot;
    m_pictureFrame = 0;
    m_sim->setHealth(100.0f);
    m_game->skipAhead(m_siteShot->minute * 60.0f - static_cast<float>(m_game->raid()->seconds()));
    m_props.place(m_game->raid(), true);
    m_shown.clear();
}

// Some frames for each, until everything stands where it belongs, and the last of them are drawn, also with a hidden
// window. In the first of those the eye and the reflections start anew.
void RaidScene::takePictures() {
    namespace fs = std::filesystem;
    constexpr int kSettle = 14, kDrawn = 2;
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
            check(m_resumed["carried"] == was["carried"] && m_loot->pack.count("bodkin_round") == 24, "with the same pack");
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
            m_props.place(raid, true);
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
            check(m_raidHud.waysShown() == raid->exits(), "holding V, all of them");
            press(SDL_SCANCODE_V, false);
        }
        if (m_sub == 0 && t == 10) {
            const HudState& s = m_hud.state();
            const RaidHudState& r = m_raidHud.state();
            check(s.prompt.key == "E" && s.prompt.verb == "Open" && s.prompt.at, "the display says that E opens the case");
            check(s.load > 0.0f && s.loadMost >= s.load && s.others.size() + 1 <= 3 && s.gunKey == 1, "it has the weight of your pack and the guns you carry");
            check(r.tide.size() > 50 && r.length > r.seconds, "and the tide of the whole raid");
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
        if (m_sub == 3 && t > 4 && until(m_bench.visible(), "G opens the parts of the gun")) {
            check(app().timeScale() == 1.0f, "and the raid goes on meanwhile");
            check(ui().root().find("bench/magazine/halyard_magazine_long") != nullptr && ui().root().find("bench/magazine/halyard_magazine_heavy") == nullptr, "it offers the part you have, and not the one you don't");
            m_sub = 4;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 4 && t == 8) tap(SDL_SCANCODE_G);
        if (m_sub == 4 && t > 8 && until(!m_bench.visible(), "G closes it again")) {
            m_sub = 5;
            m_phaseStart = m_frame;
            break;
        }
        if (m_sub == 5 && t == 4) tap(SDL_SCANCODE_G);
        if (m_sub == 5 && t == 12) {
            check(m_bench.visible(), "and G opens it once more");
            m_hurt = true;
        }
        if (m_sub == 5 && t > 12 && until(!m_bench.visible(), "a hit closes it")) {
            check(m_page == Page::Play && m_sim->alive(), "and you are back in the raid");
            m_sim->setHealth(100.0f);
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
            check(m_loot->pack.count("halyard_round") == m_foundWas && !m_props.packThere(), "with all that was in it");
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
