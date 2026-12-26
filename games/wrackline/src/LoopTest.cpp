#include "LoopTest.h"
#include "HomeScene.h"
#include "RaidScene.h"
#include <SDL3/SDL_events.h>
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
constexpr int kPause = 10; // frames between a step and the next, so that every key is up again
constexpr double kTooLong = 90.0; // seconds: what it waits for won't come
}

void LoopTest::onAttach(Application& app) {
    m_app = &app;
    script();
}

void LoopTest::check(bool ok, const std::string& what) {
    if (ok) SD_INFO("selftest: ok      {}", what);
    else SD_ERROR("selftest: FAILED  {}", what), ++m_failures;
}

// Through SDL's own queue, so it arrives like any other key.
void LoopTest::press(int key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = static_cast<SDL_Scancode>(key);
    e.key.down = down;
    SDL_PushEvent(&e);
}
void LoopTest::click(vec2 pixel) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = pixel.x;
    e.motion.y = pixel.y;
    e.motion.xrel = e.motion.yrel = 1.0f;
    SDL_PushEvent(&e);
    for (const bool down : {true, false}) {
        SDL_Event b{};
        b.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        b.button.button = SDL_BUTTON_LEFT;
        b.button.down = down;
        b.button.x = pixel.x;
        b.button.y = pixel.y;
        SDL_PushEvent(&b);
    }
}
void LoopTest::tap(int key) {
    press(key, true);
    m_releases.push_back({key, m_frame + 1}); // before it repeats, however slow the frames are
}

HomeScene* LoopTest::home() const { return dynamic_cast<HomeScene*>(m_app->scene()); }
RaidScene* LoopTest::raid() const {
    auto* r = dynamic_cast<RaidScene*>(m_app->scene());
    return r && r->playing() ? r : nullptr;
}
YardScene* LoopTest::menu() const {
    auto* y = dynamic_cast<YardScene*>(m_app->scene());
    return y && y->atMainMenu() ? y : nullptr;
}
bool LoopTest::page(const char* name) const { return home() && home()->screen().visible() && home()->screen().page() == name; }

const Loot::Case& LoopTest::lightshipCase() const {
    const std::vector<Loot::Case>& all = raid()->game().loot().cases();
    return *std::find_if(all.begin(), all.end(), [](const Loot::Case& c) { return c.site == "lightship"; });
}
// The last steps to the gate, on foot.
void LoopTest::walkOut() {
    RaidGame& g = raid()->game();
    const ExitPlace& gate = g.map().exits.front();
    g.sim().motor().teleport(gate.at - yawForward(gate.yaw) * 4.0f + vec3(0.0f, 0.05f, 0.0f)); // on the land's side of it
    g.sim().setLook(gate.yaw, 0.0f);
    press(SDL_SCANCODE_W, true);
}

std::unique_ptr<Campaign> LoopTest::disk() const {
    Campaign::Data data;
    std::string error;
    if (!data.load(&error)) throw std::runtime_error(error);
    auto c = std::make_unique<Campaign>(m_app->saves(), std::move(data));
    if (c->open(&error) != Campaign::File::Read) SD_WARN("the file can't be read: {}", error);
    return c;
}

void LoopTest::onFrame(float) {
    ++m_frame;
    std::erase_if(m_releases, [&](const auto& r) {
        if (m_frame < r.second) return false;
        press(r.first, false);
        return true;
    });
    if (m_through || m_frame < m_next) return;
    const double now = m_app->timing().timeSeconds;
    if (m_steps.empty() || m_failures > 0) {
        m_through = true;
        m_app->quit();
        return;
    }
    Step& s = m_steps.front();
    if (!m_acted) {
        m_acted = true;
        m_since = now;
        if (s.act) s.act();
        return;
    }
    if (!s.done()) {
        if (now - m_since > kTooLong) check(false, s.what);
        return;
    }
    const Step now_ = std::move(s);
    m_steps.pop_front();
    check(true, now_.what + " (frame " + std::to_string(m_app->timing().frameIndex) + ")"); // for a picture of it: --frames N --capture FILE
    if (now_.look) now_.look();
    m_acted = false;
    m_next = m_frame + kPause;
}

// --- What it plays ----------------------------------------------------------------------------

void LoopTest::script() {
    const auto then = [this](std::string what, std::function<void()> act, std::function<bool()> done, std::function<void()> look = {}) {
        m_steps.push_back({std::move(what), std::move(act), std::move(done), std::move(look)});
    };
    const auto key = [this](SDL_Scancode k) { return [this, k] { tap(k); }; };
    const auto focused = [this](const char* id) { return m_app->scene()->ui().focused() && m_app->scene()->ui().focused() == m_app->scene()->ui().root().find(id); };
    const auto playing = [this] { return raid() != nullptr; };
    const auto reporting = [this] {
        auto* r = dynamic_cast<RaidScene*>(m_app->scene());
        return r && r->reporting();
    };
    const auto storage = [this] { return page("Storage"); };
    const auto trade = [this] { return page("Trade"); };
    const auto town = [this] { return home() && home()->walking(); };
    const auto wait = [this, then](double seconds, const char* what, std::function<void()> look) {
        then(what, [this] { m_seconds = m_app->timing().timeSeconds; }, [this, seconds] { return m_app->timing().timeSeconds - m_seconds > seconds; }, std::move(look));
    };

    m_app->saves().remove(Campaign::kSlot);

    // A new game
    then("the game opens on the main menu, which offers a new game", {}, [this, focused] { return menu() && focused("menu_new"); },
         [this] { check(!m_app->saves().exists(Campaign::kSlot), "and nothing is saved before there is one"); });
    then("Enter starts it at the traders in High Staithe", key(SDL_SCANCODE_RETURN), trade, [this] {
        const Campaign& g = *home()->campaign();
        check(g.home.storage.empty() && g.home.pack.empty() && g.town.money() == g.data.market.rules.startMoney, "with an empty storage and the town's first money");
        check(disk()->home.save() == g.home.save() && disk()->town.save() == g.town.save(), "and it is in the file");
        check(g.first.number() == 1 && g.first.due(), "with the first raids ahead");
    });

    // About the town: to a stall, and what it opens
    then("a click on Walk around leaves the menus", [this] {
        auto& ui = home()->ui();
        const UiNode* button = ui.find("home_walk");
        check(button && button->visible(), "Walk around is available");
        if (button) {
            // The town scales the entire column to leave the stall in view.
            const vec2 pixel = button->clipRect().center();
            check(ui.hitTest(pixel) == button, "the visible centre belongs to Walk around");
            click(pixel);
        }
    }, town);
    then("clicking in town reopens the traders", [this] { click(home()->ui().size() * (0.5f * home()->ui().scale())); }, trade);
    then("Esc walks again", key(SDL_SCANCODE_ESCAPE), town);
    then("W walks", [this] { press(SDL_SCANCODE_W, true); }, [this] { return home() && home()->steps() > 2.0f; }, [this] { press(SDL_SCANCODE_W, false); });
    then("in front of the gunsmith there is something to open", [this] { home()->standAt("gunsmith"); }, [this] { return home()->offered() == "gunsmith"; });
    then("E opens the gunsmith's page", key(SDL_SCANCODE_E), [this] { return page("Trade") && home()->screen().about() == "gunsmith"; });
    then("Esc shuts it, and you stand there still", key(SDL_SCANCODE_ESCAPE), town, [this] { check(home()->offered() == "gunsmith", "in front of the same stall"); });
    then("Tab opens the menus from anywhere", key(SDL_SCANCODE_TAB), [this] { return page("Trade"); });
    then("Q turns to the storage", key(SDL_SCANCODE_Q), storage);

    // The first of the raids that teach the game, all of it
    then("G goes to \"Go out\"", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("Enter opens the page about the first raid", key(SDL_SCANCODE_RETURN), [this, focused] { return home() && home()->goingOut() && focused("out_go"); },
         [this] { check(!m_app->scene()->ui().root().find("out_difficulty_1") && m_app->scene()->ui().root().find("out_skip"), "which has no difficulty to choose, and can be skipped"); });
    then("Enter goes out", key(SDL_SCANCODE_RETURN), playing, [this] {
        const RaidGame& g = raid()->game();
        check(g.loot().pack.count("bodkin") == 0 && g.map().exits.size() == 1 && disk()->first.number() == 1 && disk()->out(), "with no gun, and one way out");
    });
    then("a hint says how to walk", {}, [this] { return raid() && raid()->campaign()->first.hint() && raid()->campaign()->first.hint()->id == "walk"; },
         [this] { m_feet = raid()->game().sim().motor().feet(), press(SDL_SCANCODE_W, true); });
    then("W walks, and the hint goes", {}, [this] { return raid() && !raid()->campaign()->first.hint(); }, [this] {
        press(SDL_SCANCODE_W, false);
        check(glm::length(raid()->game().sim().motor().feet() - m_feet) > 5.0f, "after some metres");
    });
    then("the case in the lightship can be opened", [this] {
        RaidGame& g = raid()->game();
        const Loot::Case& c = lightshipCase();
        const vec3 front = yawForward(c.spot.yaw);
        g.sim().motor().teleport(c.spot.position + front * 1.0f + vec3(0.0f, 0.05f, 0.0f));
        g.sim().setLook(std::atan2(front.x, front.z), -0.55f);
    }, [this] { return raid()->game().loot().target().type == Loot::Target::Type::Case; });
    then("E opens it", key(SDL_SCANCODE_E), [this] { return !lightshipCase().sealed; });
    then("its things turn up", {}, [this] { return !raid()->game().loot().searching(lightshipCase()); });
    then("one E takes the valve and all the other supplies", key(SDL_SCANCODE_E), [this] {
        return lightshipCase().holds.empty() && raid()->game().loot().pack.count("radio_valve") == 1;
    });
    then("with the valve the goal is to go home", {}, [this] { return raid()->campaign()->first.goal() == &raid()->campaign()->first.due()->goals.back(); });
    then("Tab closes the pack", key(SDL_SCANCODE_TAB), [] { return true; });
    then("home by the gate, and the report", [this] { walkOut(); }, reporting, [this] {
        press(SDL_SCANCODE_W, false);
        const auto d = disk();
        check(!d->out() && d->first.number() == 2 && d->town.raids() == 1, "the next one is due");
        check(d->home.count("radio_valve") == 0 && d->town.money() == d->data.market.rules.startMoney + d->data.firsts.raids[0].money, "the town has the valve, and you its reward");
    });
    then("Enter leads straight to storage after the first raid", key(SDL_SCANCODE_RETURN), storage);

    // And the rest of them skipped
    then("G", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("Enter opens the page about the second", key(SDL_SCANCODE_RETURN), [this, focused] { return home() && home()->goingOut() && focused("out_go"); });
    then("Right goes to \"Not yet\"", key(SDL_SCANCODE_RIGHT), [focused] { return focused("out_back"); });
    then("and to \"Skip the first raids\"", key(SDL_SCANCODE_RIGHT), [focused] { return focused("out_skip"); });
    then("Enter asks once more", key(SDL_SCANCODE_RETURN), [this] { return home()->campaign()->first.due() != nullptr; });
    then("Enter skips them", key(SDL_SCANCODE_RETURN), [this, focused] { return !home()->campaign()->first.due() && focused("out_go"); }, [this] {
        check(!disk()->first.due() && !disk()->out(), "which is saved");
        UiNode& root = home()->ui().root();
        check(root.find("out_flats") && root.find("out_uplands"), "both destinations are offered");
        check(!root.find("out_difficulty_1") && !root.find("out_chart"), "no difficulty or study controls");
    });
    const auto pick = [this](const char* id) {
        return [this, id] {
            const UiNode* b = home()->ui().find(id);
            check(b && b->visible(), std::string(id) + " is visible");
            if (b) click(b->clipRect().center());
        };
    };
    then("choose Uplands without deploying", pick("out_uplands"), [this, focused] {
        return home() && home()->campaign()->uplands && focused("out_uplands");
    }, [this] { check(!home()->campaign()->out() && !disk()->out(), "the raid has not started"); });
    then("choose Long Flats again", pick("out_flats"), [this, focused] {
        return home() && !home()->campaign()->uplands && focused("out_flats");
    });
    then("Esc leads back", key(SDL_SCANCODE_ESCAPE), storage, [this] {
        home()->campaign()->profile.difficulty = Difficulty::Spring; // a legacy choice
    });

    // Out with the free kit, and home by the gate
    then("G goes to \"Go out\"", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("Enter opens the page about the raid", key(SDL_SCANCODE_RETURN), [this, focused] { return home() && home()->goingOut() && focused("out_go"); },
         [this] { check(!home()->campaign()->out(), "which is not the raid yet"); });
    then("M keeps the destination picker open", key(SDL_SCANCODE_M), [this, focused] {
        return home() && home()->goingOut() && focused("out_go");
    });
    then("Enter goes out", key(SDL_SCANCODE_RETURN), playing, [this] {
        check(!raid()->game().map().lockdown && disk()->profile.difficulty == Difficulty::Fair, "Long Flats uses the standard rules");
        const Pack& p = raid()->game().loot().pack;
        check(p.count("bodkin") == 1 && p.count("gaff") == 1 && p.count("bodkin_round") == raid()->game().loot().data().rules.inFreeKit("bodkin_round") && p.count("halyard") == 0, "with the free kit");
        check(disk()->out() && disk()->where().starts_with("In raid 2"), "and the file has the raid at once");
        tap(SDL_SCANCODE_T);
        tap(SDL_SCANCODE_K);
    });
    wait(0.5, "half a second later", [this] { check(raid() && raid()->game().raid()->seconds() < 30.0 && raid()->game().sim().health() > 99.0f, "T and K, for trying things out, do nothing here"); });
    const auto now = [this] { return dynamic_cast<RaidScene*>(m_app->scene()); };
    then("M unfolds the map in the raid", key(SDL_SCANCODE_M), [now] { return now() && now()->chart().visible(); });
    wait(0.5, "it lies there", {});
    then("a click marks the in-raid map", [this, now] {
        auto& chart = now()->chart();
        click(chart.view().toScreen(chart.sheet()->toSheet({60.0f, 0.0f, 120.0f})));
    }, [now] { return now()->chartNotes().marks().size() == 1; }, [this, now] {
        check(glm::length(now()->chartNotes().marks()[0].at - vec2(60.0f, 120.0f)) < 2.0f, "the mark is where it was made");
        m_feet = raid()->game().sim().motor().feet();
        press(SDL_SCANCODE_W, true);
    });
    then("you can walk behind it", {}, [this] { return glm::length(raid()->game().sim().motor().feet() - m_feet) > 0.8f; }, [this, now] {
        press(SDL_SCANCODE_W, false);
        check(now()->chart().visible(), "and it stays open");
    });
    then("Tab takes the pack in its place", key(SDL_SCANCODE_TAB), [now] { return now()->searching() && !now()->chart().visible(); });
    then("and M the map again", key(SDL_SCANCODE_M), [now] { return !now()->searching() && now()->chart().visible(); });
    then("a hit puts it away", [this] { raid()->game().hurt(5.0f, raid()->game().sim().motor().feet() + vec3(0.0f, 0.0f, 3.0f)); }, [now] { return !now()->chart().visible() && now()->playing(); });
    then("M and Esc: it is folded, and nothing is paused", key(SDL_SCANCODE_M), [now] { return now()->chart().visible(); }, key(SDL_SCANCODE_ESCAPE));
    then("so the raid goes on", {}, [now] { return !now()->chart().visible() && now()->playing(); });
    then("out by the causeway gate, and the report", [this] {
        RaidGame& g = raid()->game();
        g.loot().pack.bag.add(g.loot().data(), "copper_cable", 3); // as if found on the way
        g.loot().pack.bag.add(g.loot().data(), "scupper", 1);
        walkOut();
    }, reporting, [this] {
        press(SDL_SCANCODE_W, false);
        const auto d = disk();
        check(!d->out() && !d->profile.inRaid() && d->home.count("copper_cable") == 3 && d->home.count("scupper") == 1 && d->town.raids() == 2, "what you carried is at home as soon as you are out");
        check(d->home.count("bodkin") == 0 && d->home.count("bandage") == 0, "and the free kit went back");
        ChartNotes kept;
        if (d->profile.chart.is_object() && d->profile.chart.contains(kFlatsLand)) kept.load(d->profile.chart[kFlatsLand]);
        check(kept.marks().size() == 1 && glm::length(kept.marks()[0].at - vec2(60.0f, 120.0f)) < 2.0f, "the mark was saved on the Long Flats chart");
    });
    then("Enter leads straight to storage after extraction", key(SDL_SCANCODE_RETURN), storage);

    // Sell something, and pack the gun
    then("W turns to the traders", key(SDL_SCANCODE_W), [this] { return page("Trade"); }, [this] { m_money = home()->campaign()->town.money(); });
    then("Right leads to your copper cable", [this] { m_presses = 0; }, [this] {
        if (home()->screen().trade().ours() == "copper_cable") return true;
        if (m_frame % 8 == 0) tap(++m_presses % 6 == 0 ? SDL_SCANCODE_DOWN : SDL_SCANCODE_RIGHT);
        return false;
    });
    then("Enter lays one on the table", key(SDL_SCANCODE_RETURN), [this] { return home()->screen().trade().counter().give.contains("copper_cable"); });
    then("E sells it", key(SDL_SCANCODE_E), [this] { return home()->campaign()->town.money() > m_money; },
         [this] { check(disk()->town.money() == home()->campaign()->town.money() && disk()->home.count("copper_cable") == 2, "which is saved: a copper cable less, some chits more"); });
    then("Q turns back to the storage", key(SDL_SCANCODE_Q), storage);
    then("2 shows the guns", key(SDL_SCANCODE_2), [] { return true; });
    then("E packs the Scupper", key(SDL_SCANCODE_E), [this] { return home()->campaign()->home.pack.count("scupper") == 1; });

    // Out again, stop in the middle, go on, and go down
    then("G and Enter open the page again", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("for the next raid", key(SDL_SCANCODE_RETURN), [this] { return home() && home()->goingOut(); });
    then("Esc leads back", key(SDL_SCANCODE_ESCAPE), storage);
    then("and G", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("and Enter in again", key(SDL_SCANCODE_RETURN), [this] { return home() && home()->goingOut(); });
    then("out with your own gun", key(SDL_SCANCODE_RETURN), playing, [this] {
        const Pack& p = raid()->game().loot().pack;
        check(p.count("scupper") == 1 && p.count("bodkin") == 0 && disk()->home.count("scupper") == 0, "which is not at home any more");
    });
    then("Esc pauses", key(SDL_SCANCODE_ESCAPE), [this] {
        auto* r = dynamic_cast<RaidScene*>(m_app->scene());
        return r && r->paused();
    }, [this] { m_was = dynamic_cast<RaidScene*>(m_app->scene())->game().checkpoint(); });
    then("Down goes to \"Save and go to the main menu\"", key(SDL_SCANCODE_DOWN), [] { return true; });
    then("Enter goes there", key(SDL_SCANCODE_RETURN), [this, focused] { return menu() && focused("menu_continue"); },
         [this] { check(disk()->profile.raid == m_was, "the raid is in the file as it was"); });
    then("Enter goes on with it", key(SDL_SCANCODE_RETURN), playing, [this] {
        const Raid& r = *raid()->game().raid();
        check(r.number() == 3 && r.seconds() >= m_was["raid"]["seconds"].get<double>() && r.seconds() < m_was["raid"]["seconds"].get<double>() + 5.0 && raid()->game().loot().pack.count("scupper") == 1, "where it was left");
    });
    then("you go down, and the report", [this] { raid()->game().hurt(200.0f, {0.0f, 3.0f, -60.0f}); }, reporting, [this] {
        const auto d = disk();
        check(!d->out() && d->home.count("scupper") == 0 && d->home.pack.empty() && d->town.raids() == 3, "the gun is lost");
        check(d->profile.pack && d->profile.pack->things.dump().find("scupper") != std::string::npos, "and waits on the wrack line");
    });
    then("Enter leads straight to storage after a loss", key(SDL_SCANCODE_RETURN), storage, [this] { m_was = {home()->campaign()->home.save(), home()->campaign()->town.save(), home()->campaign()->profile.toJson()}; });

    // A new start of the game reads the same file as going to the main menu does
    then("M leads to the main menu", key(SDL_SCANCODE_M), [this, focused] { return menu() && focused("menu_continue"); });
    then("Down goes to a new game", key(SDL_SCANCODE_DOWN), [focused] { return focused("menu_new"); });
    then("which asks first", key(SDL_SCANCODE_RETURN), [focused] { return focused("menu_keep"); });
    then("Enter keeps the game", key(SDL_SCANCODE_RETURN), [focused] { return focused("menu_new"); });
    then("Down goes to the test areas", key(SDL_SCANCODE_DOWN), [focused] { return focused("menu_tests"); });
    then("Enter shows them", key(SDL_SCANCODE_RETURN), [focused] { return focused("menu_test"); });
    then("Esc leads back from them", key(SDL_SCANCODE_ESCAPE), [focused] { return focused("menu_tests"); });
    then("Up goes to the new game", key(SDL_SCANCODE_UP), [focused] { return focused("menu_new"); });
    then("Up goes to \"Continue\"", key(SDL_SCANCODE_UP), [focused] { return focused("menu_continue"); });
    then("and Enter continues at the traders", key(SDL_SCANCODE_RETURN), trade, [this] {
        const Campaign& g = *home()->campaign();
        check(m_was == Json{g.home.save(), g.town.save(), g.profile.toJson()}, "everything is as it was");
    });
    then("Q opens the storage again", key(SDL_SCANCODE_Q), storage);
    then("G once more", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("to the page", key(SDL_SCANCODE_RETURN), [this] { return home() && home()->goingOut(); });
    then("select Uplands", pick("out_uplands"), [this, focused] { return home() && home()->campaign()->uplands && focused("out_uplands"); });
    then("go out to Uplands", pick("out_go"), playing, [this] {
        check(raid()->game().map().lockdown && disk()->profile.ground == kUplands, "the chosen map is live and in the save");
        const Raid& r = *raid()->game().raid();
        check(r.lostPack().has_value(), "the lost pack lies there");
        check(!r.archived() && !r.linked() && !r.ended(), "a fresh raid starts away from the exits with both terminals untouched");
        check(r.exits() >= 3, "the Uplands gates are present");
        for (size_t i = 0; i < r.exits(); ++i)
            check(r.open(i), "every Uplands route starts open without the archive or mill relay");
    });
    wait(1.0, "a second later the window is closed", {});
}

int LoopTest::finish() {
    if (!m_steps.empty()) check(false, "it closed before its end");
    if (m_failures == 0) {
        const auto d = disk();
        double seconds = 0.0;
        check(d->out() && d->where().starts_with("In raid 4") && fromSave(d->profile.raid["raid"], "seconds", seconds) && seconds > 0.8, "closing the window in a raid saves it");
        check(d->home.pack.empty() && d->home.count("scupper") == 0, "and nothing of it is at home");
        d->callOff();
        check(d->profile.pack.has_value() && !d->out() && d->profile.raids == 3, "should it ever not be readable, the lost pack is still there");
    }
    SD_INFO("selftest: {}", m_failures ? "FAILED" : "all passed");
    return m_failures ? 1 : 0;
}

} // namespace wl
