#include "HomeScene.h"
#include "PretendRaid.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <random>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr const char* kFile = "home-test"; // not the file of the finished game
constexpr int kKeyEvery = 8;               // frames from one scripted key to the next

void press(Key key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = key;
    e.key.down = down;
    SDL_PushEvent(&e);
}
} // namespace

void HomeScene::onEnter() {
    app().setDebugOverlayVisible(false); // F3 brings the engine stats back
    std::string error;
    if (!m_items.load(&error)) throw std::runtime_error("the loot files: " + error);
    if (!m_townData.load(m_items, &error)) throw std::runtime_error("the town's files: " + error);
    loadTuning(m_tuning);
    useArt(*this);
    applyUiLook(ui(), "fonts");

    m_home = std::make_unique<Home>(m_items);
    m_holdings = std::make_unique<HomeHoldings>(*m_home);
    m_town = std::make_unique<Town>(m_townData, m_items, *m_holdings);
    m_file = std::make_unique<HomeFile>(app().saves(), kFile);
    m_file->add(*m_home);
    m_file->add(townSection(*m_town, [this] { return m_homeOptions.seed ? m_homeOptions.seed : static_cast<u64>(std::random_device{}()); }));
    if (m_homeOptions.shot > 0 || m_options.selftest) m_homeOptions.seed = 1; // the same every time
    std::string notice;
    const bool fresh = m_homeOptions.shot > 0 || (m_options.selftest && m_homeOptions.part == 0) || !m_file->exists();
    m_file->startNew();
    // What can't be read stays on the disk as it is, and the new game here is not saved over it.
    if (!fresh && !m_file->load(&error)) notice = "What you own could not be read, and is left as it is: " + error;
    else notice = error;
    if (m_home->callOff()) notice = "That raid was cut short. You have what you set out with.";

    m_screen.addPage({"Storage", [this](UiNode& parent) { m_storage.build(*this, *m_home, m_tuning, &parent); },
                      [this](bool shown) { shown ? m_storage.open() : m_storage.close(); }, [this](Input& in, float dt) { m_storage.update(in, dt); }});
    m_screen.addPage({"Upgrades", [this](UiNode& parent) { m_upgrades.build(*this, *m_home, *m_town, m_tuning, parent); },
                      [this](bool shown) { m_upgrades.show(shown); }, [this](Input&, float) { m_upgrades.update(); }, true});
    m_upgrades.changed = [this] { save(); };
    m_upgrades.say = [this](const std::string& text) { m_screen.say(text); };
    m_screen.build(*this, *m_town, {[this] { goOut(); }, [this] { leave(); }, [this] { save(); }});
    m_storage.useLevels(m_townData.gunLevels);
    m_storage.changed = [this] { save(); };
    m_storage.left = [this] { return m_hadFocus && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0; };
    label(m_storage.corner(), "\"Go out\" is a raid nobody plays: the game makes up what you find. F8 starts over. F9 gives you some of everything and 500 chits, to try things.", 16.0f, kSoft);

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
        m_screen.open("Storage");
    });
    m_report->setVisible(false);

    m_screen.open();
    if (!notice.empty()) m_screen.say(notice);
    app().window().setRelativeMouse(false);

    for (const char* file : {"data/items.json", "data/loot.json", "data/market.json", "data/workshop.json", "data/gun_levels.json"})
        m_watches.push_back(app().assetWatcher().watch(file, [this, file] {
            LootData items;
            TownData town;
            std::string why;
            if (!items.load(&why) || !town.load(items, &why)) return m_screen.say(std::string(file) + " has a mistake: " + why);
            m_items = std::move(items);
            m_townData = std::move(town);
            m_home->fit();
            m_town->fit();
            m_storage.dataChanged();
            m_screen.say(std::string(file) + " loaded");
        }));
    if (m_homeOptions.shot > 0) stage();
}

void HomeScene::onExit() {
    for (const WatchId id : m_watches) app().assetWatcher().unwatch(id);
}

void HomeScene::leave() {
    if (m_homeOptions.back) app().setScene(m_homeOptions.back());
    else app().quit();
}

void HomeScene::save() {
    if (m_homeOptions.shot > 0) return;
    if (std::string error; !m_file->save(&error)) m_screen.say("Not saved: " + error);
}

void HomeScene::goOut() {
    if (m_home->pack.empty()) m_home->freeKit(); // nobody goes out with nothing
    const Pack out = m_home->setOut();
    const auto worth = [this](const std::string& item) { return static_cast<double>(m_townData.worthOf(item)); };
    // One seed for each raid of each game, so a raid can't be tried again by loading.
    const u64 seed = Dice(m_town->save()["seed"].get<u64>(), "raid " + std::to_string(m_home->raid())).next();
    const PretendHaul haul = pretendRaid(m_items, out, seed, {}, worth);
    m_home->comeBack(m_home->raid(), haul.things);
    m_town->raidOver();
    save();

    std::string where;
    for (const std::string& s : haul.sites) where += (where.empty() ? "" : " and ") + m_items.sites.at(s).name;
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
        slot.show(m_items, s);
        slot.setFocusable(false);
    }
    m_reportThings->setVisible(!things.empty());
    m_report->setVisible(true);
    ui().setFocus(m_reportOn);
}

void HomeScene::sampleThings(int money) {
    for (const ItemDef& d : m_items.items)
        if (d.id != "small_pack") m_home->add(d.id, d.stack > 1 ? d.stack : 1);
    m_town->earn(money);
}

void HomeScene::update(float dt) {
    Input& in = app().input();
    if (m_options.selftest) selftestStep();
    if (!m_keys.empty() && m_homeOptions.shot > 0) {
        const int t = m_frame++;
        const size_t i = static_cast<size_t>(t / kKeyEvery);
        if (i < m_keys.size() && t % kKeyEvery == 0) press(m_keys[i], true);
        if (i < m_keys.size() && t % kKeyEvery == 3) press(m_keys[i], false);
    }
    if (m_screen.visible() && in.pressed(SDL_SCANCODE_F8)) {
        m_file->startNew();
        save();
        m_screen.open("Storage");
        m_screen.say("A new game");
    }
    if (m_screen.visible() && in.pressed(SDL_SCANCODE_F9)) {
        sampleThings(500);
        save();
        m_screen.say("Some of everything, and 500 chits");
    }
    m_screen.update(in, dt);
    m_hadFocus = (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

// --- Screenshots ----------------------------------------------------------------------------

void HomeScene::stage() {
    const auto keys = [this](std::initializer_list<Key> k) { m_keys = k; };
    const int n = m_homeOptions.shot;
    if (n >= 2) sampleThings(300);
    switch (n) {
    case 1: break; // a new game
    case 2: m_screen.open("Storage"); break;
    case 3: m_screen.open("Trade"); keys({SDL_SCANCODE_DOWN, SDL_SCANCODE_RETURN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT}); break;
    case 4: m_screen.open("Trade"); keys({SDL_SCANCODE_X, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN}); break;
    case 5: m_screen.open("Contracts"); break;
    case 6: m_screen.open("Workshops"); keys({SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN}); break;
    case 7: m_screen.open("Build"); keys({SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN, SDL_SCANCODE_DOWN, SDL_SCANCODE_F}); break;
    case 8: m_screen.open("Build"); break; // a drawing
    case 9: m_screen.open("Build"); keys({SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN}); break; // and the question
    case 10: goOut(); break;
    case 11: m_screen.open("Build"), m_keys.assign(18, SDL_SCANCODE_DOWN); break; // a gun part and its tiers
    case 12: m_screen.open("Upgrades"); break; // before the table is there
    case 13: // and with it, three guns raised already
        for (const Amount& a : m_townData.gunLevels.table.parts) m_home->add(a.item, a.count);
        m_town->buyTable();
        for (Stack& s : m_home->storage.slots) s.level = s.item == "scupper" ? 2 : s.item == "gaff" ? 3 : s.item == "kedge" ? 4 : 1;
        m_town->news.clear();
        m_screen.open("Upgrades");
        keys({SDL_SCANCODE_RIGHT});
        break;
    default: break;
    }
}

// --- Self-test ------------------------------------------------------------------------------

// Real keys on the real scene: buy, upgrade, build, pack, go out, and find it all again after a restart.
void HomeScene::selftestStep() {
    const int t = m_frame++;
    const auto tap = [&](int at, Key key) {
        if (t == at) press(key, true);
        if (t == at + 3) press(key, false);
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
        Home h(m_items);
        HomeHoldings holdings(h);
        Town town(m_townData, m_items, holdings);
        HomeFile f(app().saves(), kFile);
        f.add(h);
        f.add(townSection(town, [] { return u64(0); }));
        return f.load() && h.save() == m_home->save() && town.save() == m_town->save();
    };
    const auto page = [&](const char* name) { return m_screen.visible() && m_screen.page() == name; };

    if (m_homeOptions.part == 1) {
        if (t < 10) return;
        check(m_town->raids() == 1 && m_town->level("net_loft") == 1 && saved(), "after a restart everything is as it was");
        end();
        m_homeOptions.part = 2;
        return;
    }
    if (m_homeOptions.part > 1) return;

    if (t == 5) {
        check(page("Storage") && m_storage.visible() && m_home->storage.empty(), "a new game opens on an empty storage");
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
    tap(50, SDL_SCANCODE_RETURN);
    if (t == 60) check(m_town->money() < m_townData.rules.startMoney && saved(), "Enter twice buys one, and it is saved");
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
        check(page("Storage") && !m_report->visible() && !m_home->out(), "Enter leads back home");
        HomeOptions next = m_homeOptions;
        next.part = 1;
        app().setScene(std::make_unique<HomeScene>(m_options, next));
    }
}

} // namespace wl
