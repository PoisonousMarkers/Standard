#include "FirstTest.h"
#include "HomeScene.h"
#include "RaidScene.h"
#include <SDL3/SDL_events.h>
#include <algorithm>

namespace wl {

namespace {
float across(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
}

HomeScene* FirstTest::town() const {
    auto* h = dynamic_cast<HomeScene*>(m_app->scene());
    return h && h->walking() ? h : nullptr;
}

std::unique_ptr<Campaign> FirstTest::disk() const {
    Campaign::Data data;
    std::string error;
    if (!data.load(&error)) throw std::runtime_error(error);
    auto c = std::make_unique<Campaign>(m_app->saves(), std::move(data));
    if (c->open(&error) != Campaign::File::Read) SD_WARN("the file can't be read: {}", error);
    return c;
}

void FirstTest::then(std::string what, std::function<void()> act, std::function<bool()> done, std::function<void()> look) {
    m_steps.push_back({std::move(what), std::move(act), std::move(done), std::move(look)});
}

// What the display says is written down as it changes.
void FirstTest::onFrame(float dt) {
    if (RaidScene* r = playing(); r && r->campaign() && r->campaign()->first.due()) {
        const FirstRaids& f = r->campaign()->first;
        const double now = r->game().raid()->seconds();
        const std::string id = f.hint() ? f.hint()->id : "", line = f.goal()->line;
        if (line != m_line) SD_INFO("selftest:   {:5.1f} s  goal: {}", now, line);
        if (id != m_hint) {
            if (!m_hint.empty()) SD_INFO("selftest:   {:5.1f} s  hint {} went after {:.1f} s", now, m_hint, now - m_from);
            if (!id.empty()) SD_INFO("selftest:   {:5.1f} s  hint {}: {}", now, id, plainText(keyText(f.hint()->text, false, {})));
            m_from = now;
        }
        m_line = line, m_hint = id;
        if (!id.empty() && now - m_from > 0.6 && !m_taken.contains(f.due()->id + id)) m_taken.insert(f.due()->id + id), picture(std::to_string(f.number()) + " hint " + id);
    } else {
        m_line.clear(), m_hint.clear();
    }
    FlatsTest::onFrame(dt);
}

bool FirstTest::to(const vec3& at, float near, bool low, bool straight) {
    Sim& sim = raid()->game().sim();
    if (sim.motor().crouched() != low && m_frame % 20 == 0) tap(SDL_SCANCODE_LCTRL);
    return walk(at, near, straight);
}

void FirstTest::goOut(int number, const std::string& name) {
    const auto key = [this](SDL_Scancode k) { return [this, k] { tap(k); }; };
    const auto focused = [this](const char* id) { return m_app->scene()->ui().focused() && m_app->scene()->ui().focused() == m_app->scene()->ui().root().find(id); };
    then(name + ": Esc lets you walk around", key(SDL_SCANCODE_ESCAPE), [this] { return town() != nullptr; });
    then(name + ": Tab returns to the same page", key(SDL_SCANCODE_TAB), [this, number] {
        auto* h = dynamic_cast<HomeScene*>(m_app->scene());
        return h && h->screen().visible() && h->screen().page() == (number == 1 ? "Trade" : "Storage");
    });
    then(name + ": G goes to \"Go out\"", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then(name + ": Enter opens its page", key(SDL_SCANCODE_RETURN), [focused] { return focused("out_go"); }, [this, number, name] {
        auto* h = dynamic_cast<HomeScene*>(m_app->scene());
        check(h->campaign()->first.number() == number && h->campaign()->first.due() && h->campaign()->first.due()->name == name, "it is the one that is due");
        m_waits = m_app->timing().timeSeconds;
    });
    then(name + ": a look at it", {}, [this] { return m_app->timing().timeSeconds - m_waits > 0.6; }, [this, number] { picture(std::to_string(number) + " page"); });
    then(name + ": Enter goes out", key(SDL_SCANCODE_RETURN), [this] { return playing() != nullptr; }, [this] {
        const RaidGame& g = raid()->game();
        check(g.ground().key() == std::string(kFlatsLand) && g.raid()->seconds() < 1.0, "to the real Flats, and the clock has only begun");
        check(across(g.sim().motor().feet(), g.start().position) < 1.0f, "at its start");
        m_stuck = 0;
        m_walked = 0.0f;
    });
}

void FirstTest::home(bool met, int next) {
    const auto key = [this](SDL_Scancode k) { return [this, k] { tap(k); }; };
    then("the report", {}, [this] { return raid() && raid()->reporting(); }, [this, met, next] {
        letGo();
        const RaidResult& r = *raid()->result();
        SD_INFO("selftest: {} at {:.0f} s of {:.0f}, {:.0f} m on foot", r.how == RaidEnd::Left ? "left by " + r.exit : std::string("did not get out"), r.seconds, r.lasts, m_walked);
        const auto d = disk();
        check(!d->out() && d->first.number() == next, met ? "it counts, and the next one is due" : "it does not count, and is due again");
        m_waits = m_app->timing().timeSeconds;
    });
    then("a look at it", {}, [this] { return m_app->timing().timeSeconds - m_waits > 0.6; }, [this, met, next] { picture(std::to_string(met ? next - 1 : next) + (met ? " report" : " report failed")); });
    then("Enter opens storage after the report", key(SDL_SCANCODE_RETURN), [this] {
        auto* h = dynamic_cast<HomeScene*>(m_app->scene());
        return h && h->screen().visible() && h->screen().page() == "Storage";
    });
}

void FirstTest::openCase(const char* item) {
    const auto at = [this] { return *raid()->campaign()->first.mark(raid()->game()); };
    then("to the box that is marked", {}, [this, at] { return to(at() - vec3(0.0f, 1.2f, 0.0f), 1.9f); });
    then("E opens it, and it is searched", {}, [this, at] {
        if (raid()->searching()) {
            press(SDL_SCANCODE_E, false);
            const Loot& loot = raid()->game().loot();
            return std::none_of(loot.cases().begin(), loot.cases().end(), [&](const Loot::Case& c) { return loot.searching(c) && across(c.spot.position, at()) < 0.5f; });
        }
        face(at() - vec3(0.0f, 0.6f, 0.0f)); // the sign is over its lid
        if (m_frame % 20 == 0) tap(SDL_SCANCODE_E);
        return false;
    }, [this] { picture(std::to_string(raid()->campaign()->first.number()) + " box"); });
    then(std::string("E takes things out until you have the ") + item, {}, [this, item] {
        if (raid()->game().loot().pack.count(item) > 0) return true;
        if (m_frame % 12 == 0) tap(SDL_SCANCODE_E);
        return false;
    });
}

void FirstTest::script() {
    const auto key = [this](SDL_Scancode k) { return [this, k] { tap(k); }; };
    const auto focused = [this](const char* id) { return m_app->scene()->ui().focused() && m_app->scene()->ui().focused() == m_app->scene()->ui().root().find(id); };
    const auto seconds = [this] { return raid()->game().raid()->seconds(); };
    const auto mark = [this] { return *raid()->campaign()->first.mark(raid()->game()); };
    const auto place = [this](const char* site, float x, float z) { return *SitePlace{site, {x, z}}.position(raid()->game().ground()); };
    const auto drover = [this]() -> const Robot& { return *raid()->game().sim().robots().front(); };
    m_app->saves().remove(Campaign::kSlot);

    then("the main menu offers a new game", {}, [focused] { return focused("menu_new"); });
    then("Enter opens the traders in High Staithe", key(SDL_SCANCODE_RETURN), [this] {
        auto* h = dynamic_cast<HomeScene*>(m_app->scene());
        return h && h->screen().visible() && h->screen().page() == "Trade";
    });

    // The first: at first you stand there and do nothing that you are told.
    goOut(1, "The Causeway");
    then("the first hint comes", {}, [this] { return hint() == "walk"; });
    then("you do nothing, and it goes", [this] { m_speed = 8.0f; }, [this] { return hint().empty(); }); // that it comes back is in the unit tests
    openCase("radio_valve");
    then("the goal is to go home", {}, [this] { return raid()->campaign()->first.goal() == &raid()->campaign()->first.due()->goals.back(); });
    then("Tab closes the pack", key(SDL_SCANCODE_TAB), [this] { return !raid()->searching(); });
    then("V shows the ways out", [this] { press(SDL_SCANCODE_V, true), m_waits = m_app->timing().timeSeconds; }, [this] { return m_app->timing().timeSeconds - m_waits > 0.6; }, [this] { picture("1 ways"), press(SDL_SCANCODE_V, false); });
    then("home on foot, through the gate", {}, [this] { return !playing() || (to(raid()->game().map().exits.front().at, 0.05f), false); });
    home(true, 2);

    // The second, stopped in the middle of the way.
    goOut(2, "Follow the Drover");
    const auto follow = [this, drover] {
        const float far = across(drover().position(), raid()->game().sim().motor().feet());
        if (far > 28.0f) to(drover().position(), 27.0f);
        else {
            letGo();
            face(drover().position());
            m_speed = 8.0f;
        }
    };
    then("after the Drover for a minute", {}, [this, follow, seconds] { return follow(), seconds() > 60.0; }, [this] { letGo(), picture("2 behind it"); });
    then("Esc pauses", key(SDL_SCANCODE_ESCAPE), [this] { return raid()->paused(); }, [this] { m_was = raid()->game().checkpoint(), m_said = raid()->campaign()->first.save(); });
    then("Down", key(SDL_SCANCODE_DOWN), [] { return true; });
    then("and Enter lead to the main menu", key(SDL_SCANCODE_RETURN), [focused] { return focused("menu_continue"); });
    then("Enter goes on", key(SDL_SCANCODE_RETURN), [this] { return playing() != nullptr; }, [this, seconds] {
        check(std::abs(seconds() - m_was["raid"]["seconds"].get<double>()) < 1.0, "where it was left, and no time went by while it loaded");
        check(raid()->campaign()->first.save()["known"] == m_said["known"], "with the hints that you know");
    });
    then("to Pumphouse Nine behind it", {}, [this, follow] { return follow(), raid()->game().ground().siteAt(raid()->game().sim().motor().feet()) == "Pumphouse Nine"; }, [this, drover, seconds] {
        letGo();
        SD_INFO("selftest: there after {:.0f} s", seconds());
        check(drover().mood() != Mood::Hostile, "and it does not mind you");
    });
    openCase("bodkin");
    then("Tab closes the case", key(SDL_SCANCODE_TAB), [this] { return !raid()->searching(); });
    then("a hint says how to hold it", {}, [this] { return hint() == "packed"; });
    then("Tab opens the pack", [this] { tap(SDL_SCANCODE_TAB); }, [this] { return raid()->searching(); });
    then("E does what it says", {}, [this] {
        if (!raid()->game().sim().guns().bare()) return true;
        if (m_frame % 12 == 0) tap(SDL_SCANCODE_E);
        return false;
    }, [this] { picture("2 in your hands"); });
    then("Tab closes the pack", key(SDL_SCANCODE_TAB), [this] { return !raid()->searching(); });
    then("to the skip", {}, [this, mark] { return to(mark(), 1.5f); }, [this] { picture("2 at the skip"); });
    then("E calls it", [this] { tap(SDL_SCANCODE_E); }, [this] {
        const RaidGame& g = raid()->game();
        for (size_t i = 0; i < g.raid()->exits(); ++i)
            if (g.raid()->exit(i).state == Raid::ExitState::Coming) return true;
        if (m_frame % 60 == 0) tap(SDL_SCANCODE_E); // it was too early
        m_speed = 8.0f;
        return false;
    });
    then("and out with it", {}, [this, mark] { return !playing() || (to(mark(), 0.3f), false); });
    home(true, 3);

    // The third: straight at the Drover, down, and once more through the ditch.
    goOut(3, "The way back");
    then("a look at the way", {}, [seconds] { return seconds() > 1.5; }, [this] { picture("3 the start"); });
    then("straight to the gate, in the sight of the Drover", {}, [this, drover] {
        to(raid()->game().map().exits.front().at, 1.0f);
        return drover().mood() == Mood::Hostile || !playing();
    }, [this] { letGo(), picture("3 it is after you"); });
    then("it shoots you down", [this] { raid()->game().hurt(55.0f, raid()->game().sim().motor().feet() + vec3(0, 1, -8)); }, [this, seconds] {
        if (!playing()) return true;
        if (seconds() - m_from > 3.0 && m_frame % 40 == 0) raid()->game().hurt(25.0f, raid()->game().sim().motor().feet() + vec3(0, 1, -8)); // it need not take for ever
        return false;
    });
    home(false, 3);
    goOut(3, "The way back");
    then("to the ditch", {}, [this, mark] { return raid()->campaign()->first.goal() == &raid()->campaign()->first.due()->goals.back() || (to(mark(), 1.0f), false); });
    for (const vec2 leg : {vec2(49.0f, -9.2f), vec2(38.0f, -9.0f), vec2(14.0f, -8.0f)}) // round what lies in it
        then("along it with your head down", {}, [this, place, leg] { return to(place("Causeway", leg.x, leg.y), 0.6f, true, true); });
    then("to the road", {}, [this, place] { return to(place("Causeway", 9.0f, -8.4f), 0.6f, true, true); }, [this] { letGo(), picture("3 the end of the ditch"); });
    then("until it walks away", {}, [this, drover, place] {
        m_speed = 8.0f;
        return drover().position().z > place("Causeway", 0.0f, 8.0f).z && std::cos(drover().yaw()) < -0.7f;
    }, [this] { picture("3 its back"); });
    then("up, and out of the gate", {}, [this, place] {
        if (!playing()) return true;
        Sim& sim = raid()->game().sim();
        const vec3 feet = sim.motor().feet(), gate = raid()->game().map().exits.front().at;
        if (feet.y > gate.y - 0.4f) {
            press(SDL_SCANCODE_SPACE, false);
            to(gate, 0.05f, sim.motor().crouched());
            return false;
        }
        sim.setLook(0.0f, -0.1f); // to the wall
        press(SDL_SCANCODE_W, true);
        m_walking = true;
        if (m_frame % 12 == 0) press(SDL_SCANCODE_SPACE, true);
        if (m_frame % 12 == 8) press(SDL_SCANCODE_SPACE, false);
        return false;
    });
    home(true, 4);

    // The fourth: home on foot does not count, by boat it does.
    goOut(4, "The whole tide");
    then("back through the gate", {}, [this] { return !playing() || (to(raid()->game().map().exits.front().at, 0.05f), false); });
    home(false, 4);
    goOut(4, "The whole tide");
    then("the sea comes back, and you are at a buoy", [this, seconds] {
        RaidGame& g = raid()->game();
        g.skipAhead(1160.0f - static_cast<float>(seconds()));
    }, [this] { return raid()->campaign()->first.goal() == &raid()->campaign()->first.due()->goals.back() || (raid()->game().skipAhead(2.0f), false); }, [this, seconds] {
        RaidGame& g = raid()->game();
        SD_INFO("selftest: deep enough at {:.0f} s", seconds());
        for (const ExitPlace& e : g.map().exits)
            if (e.name == "Bell buoy B") g.sim().motor().teleport(g.raid()->afloat(e.at) + vec3(9.0f, -1.0f, 6.0f));
    });
    then("you swim to it", {}, [this] {
        const RaidGame& g = raid()->game();
        for (const ExitPlace& e : g.map().exits)
            if (e.name == "Bell buoy B") return swim(g.raid()->afloat(e.at), 1.8f);
        return false;
    });
    then("E rings", {}, [this] {
        const RaidGame& g = raid()->game();
        for (size_t i = 0; i < g.raid()->exits(); ++i)
            if (g.raid()->exit(i).state == Raid::ExitState::Coming) return true;
        if (m_frame % 30 == 0) tap(SDL_SCANCODE_E);
        return false;
    });
    then("the boat comes, and takes you home", {}, [this, mark] { return !playing() || (swim(mark(), 0.3f), false); });
    home(true, 5);

    then("Tab opens the menus", key(SDL_SCANCODE_TAB), [this] {
        auto* h = dynamic_cast<HomeScene*>(m_app->scene());
        return h && h->screen().visible();
    });
    then("and now G", key(SDL_SCANCODE_G), [focused] { return focused("home_out"); });
    then("opens the page of a usual raid", key(SDL_SCANCODE_RETURN), [focused] { return focused("out_go"); }, [this] {
        UiNode& root = m_app->scene()->ui().root();
        check(root.find("out_flats") && root.find("out_uplands"), "both destinations are available after the first raids");
        const auto d = disk();
        check(!d->first.due() && d->home.count("bodkin") + d->home.pack.count("bodkin") == 1, "and the Bodkin is yours");
    });
}

} // namespace wl
