// The whole display, drawn into a list without a device: every part of it, empty, full and beyond what can happen. The
// pictures are not there, and nothing may depend on them.
#include "HudTide.h"
#include "Hud.h"
#include "RaidHud.h"
#include "Robots.h"
#include <cmath>
#include <doctest/doctest.h>
#include <limits>

using namespace wl;

namespace {

struct Screen {
    Scene scene;
    Hud hud;
    RaidHud top;
    Input in;
    vec2 size{1920.0f, 1080.0f};

    Screen() {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setReferenceResolution({1920.0f, 1080.0f}, 0.5f, 1.0f);
        scene.ui().setTheme(t);
        hud.build(scene);
        top.build(scene);
    }
    // Draws it, and says how many corners there are. Every one of them has to be a place on the paper.
    size_t draw(HudState s, const RaidHudState* raid = nullptr, int frames = 20) {
        size_t corners = 0, wrong = 0;
        for (int i = 0; i < frames; ++i) {
            s.screen = size;
            hud.update(s, 1.0f / 60.0f);
            top.setVisible(raid != nullptr);
            if (raid) top.update(*raid, 1.0f / 60.0f);
            scene.ui().update(in, size, 1.0f / 60.0f);
            UiDrawList list;
            scene.ui().draw(list, size);
            corners = list.vertices().size();
            for (const UiVertex& v : list.vertices()) wrong += !std::isfinite(v.position.x + v.position.y + v.color.x + v.color.a + v.params.x + v.params.y + v.halfSize.x + v.halfSize.y);
        }
        CHECK(wrong == 0);
        return corners;
    }
};

std::shared_ptr<const HudHazard> tide(const HudTide::State& s) {
    const auto t = std::make_shared<HudTide>();
    t->set(s, 0.0f);
    return t;
}

RaidHudState calm() {
    RaidHudState r;
    r.seconds = 400.0, r.length = 1500.0;
    HudTide::State h;
    for (int i = 0; i <= 60; ++i) h.curve.push_back(0.5f + 0.5f * std::cos(0.1f * static_cast<float>(i)));
    h.phase = "Slack water", h.water = -9.0f, h.ground = 5.0f, h.floods = 939.0;
    r.hazard = tide(h);
    r.place = "Causeway";
    for (int i = 0; i < 4; ++i) {
        RaidHudState::Exit e{"Way out " + std::to_string(i), "Closes in 13:18", static_cast<ExitKind>(i), 40.0f + 30.0f * static_cast<float>(i)};
        e.open = i < 2, e.opens = i < 2 ? kNever : 300.0, e.closes = 800.0;
        e.spot = {0.5f * static_cast<float>(i) - 0.7f, e.distance, 2.0f, i < 3 ? std::optional<vec2>({600.0f + 200.0f * static_cast<float>(i), 400.0f}) : std::nullopt};
        r.exits.push_back(e);
    }
    return r;
}

} // namespace

TEST_CASE("display: with nothing to say it still draws, on every shape of screen") {
    for (const vec2 size : {vec2(1920, 1080), vec2(1280, 720), vec2(3440, 1440), vec2(1280, 1024), vec2(3840, 2160), vec2(320, 200)}) {
        CAPTURE(size.x);
        Screen s;
        s.size = size;
        CHECK(s.draw({}) > 0);
        const RaidHudState empty;
        CHECK(s.draw({}, &empty) > 0);
        const RaidHudState raid = calm();
        HudState body;
        body.area = wl::Area::Raid;
        CHECK(s.draw(body, &raid) > 0);
    }
}

TEST_CASE("display: every state of the body, the guns and the hands") {
    Screen screen;
    const RaidHudState raid = calm();
    const auto draw = [&](auto&& change) {
        HudState s;
        s.area = wl::Area::Raid;
        s.ammo = 20, s.magazine = 28, s.reserve = 90;
        s.load = 12.0f, s.loadMost = 45.0f;
        change(s);
        return screen.draw(s, &raid, 8);
    };
    const size_t plain = draw([](HudState&) {});
    CHECK(plain > 0);
    for (int w = 0; w < kWeaponCount; ++w) {
        CAPTURE(w);
        CHECK(draw([&](HudState& s) { s.weapon = w, s.level = 1 + w % 4, s.others = {{(w + 1) % kWeaponCount, 4, 0, 6, 0, 2}, {(w + 2) % kWeaponCount, 1, 3, 12, -1, 3}}; }) > 0);
        CHECK(draw([&](HudState& s) { s.weapon = w, s.aimBlend = 1.0f, s.onRobot = s.onWeak = true, s.aimMetres = 42.0f, s.swap = 0.4f; }) > 0);
    }
    CHECK(draw([](HudState& s) { s.ammo = 0, s.reserve = 0, s.reload = 0.5f; }) > 0);
    CHECK(draw([](HudState& s) { s.ammo = 0, s.magazine = 0, s.reserve = -1; }) > 0);
    CHECK(draw([](HudState& s) { s.ammo = 9999, s.magazine = 1; }) > 0);
    CHECK(draw([](HudState& s) { s.health = 0.4f, s.vest = 0.0f, s.maxVest = 75.0f, s.stamina = 0.0f, s.exhausted = true, s.noise = 180.0f; }) > 0);
    CHECK(draw([](HudState& s) { s.maxHealth = 0.0f, s.health = 0.0f, s.maxStamina = 0.0f, s.stamina = 0.0f, s.loadMost = 0.0f; }) > 0);
    CHECK(draw([](HudState& s) { s.health = 500.0f, s.vest = 900.0f, s.maxVest = 50.0f, s.load = 200.0f, s.noise = 1.0e6f, s.spreadPixels = 5000.0f, s.aimMetres = 299.0f; }) > 0);
    CHECK(draw([](HudState& s) { s.bandage = 0.0f, s.stim = 0.5f, s.stims = 2, s.bandages = 0; }) > 0);
    CHECK(draw([](HudState& s) { s.gadgets = true, s.gadget = kGadgetCount - 1, s.gadgetAimed = s.gadgetDot = true, s.doing = "Limpet charge: let go to stick it on"; }) > 0);
    CHECK(draw([](HudState& s) { s.blocked = true, s.blockedAt = {-4000.0f, 9000.0f}; }) > 0);
    CHECK(draw([](HudState& s) { s.packOpen = true, s.showAim = false; }) > 0);
    CHECK(draw([](HudState& s) { s.alive = false, s.health = 0.0f; }) > 0);
    screen.hud.hurt(3.0f, 60.0f, kVestNone);
    for (const Mark m : {Mark::Hit, Mark::Plate, Mark::Weak, Mark::PlateBreak, Mark::PartBreak, Mark::Kill}) {
        screen.hud.mark(m);
        CHECK(draw([](HudState&) {}) > 0);
    }
    CHECK(draw([](HudState& s) {
        for (int i = 0; i < 40; ++i) s.watchers.push_back({0.3f * static_cast<float>(i) - 6.0f, 0.025f * static_cast<float>(i), static_cast<Mood>(i % 4), i % 5 == 0, static_cast<RobotKind>(i % 9), 5.0f * static_cast<float>(i), i % 3 == 0});
        s.figureFrom = {-100.0f, -100.0f}, s.figureTo = {5000.0f, 5000.0f};
    }) > 0);
}

TEST_CASE("display: the names of the keys follow what is in your hand") {
    const HudKeys keys = HudKeys::of(false), pad = HudKeys::of(true, 1);
    CHECK((!keys.pad && keys.reload == "R" && keys.bandage == "H" && keys.stim == "J" && keys.use == "E"));
    for (const std::string& k : keys.gadgets) CHECK(!k.empty());
    CHECK((pad.pad && pad.reload == "X" && pad.bandage == "Down" && pad.stim == "Hold Down" && pad.use == "Hold X"));
    CHECK((pad.gadgets[0].empty() && pad.gadgets[1] == "Right" && pad.gadgets[2].empty())); // only the chosen one is under it
    for (const int wrong : {-1, kGadgetCount, 99})
        for (const std::string& k : HudKeys::of(true, wrong).gadgets) CHECK(k.empty());
}

TEST_CASE("display: turning, with machines about and hurt from all sides, over many turns") {
    Screen screen;
    HudState s;
    s.area = wl::Area::Raid;
    s.keys = HudKeys::of(true, 0);
    s.ammo = 0, s.magazine = 28, s.reserve = 40;
    for (int i = 0; i < 40; ++i) {
        s.heading += i % 7 == 0 ? 50.0f : 0.4f; // the scene never wraps it
        s.watchers.clear();
        for (int w = 0; w < 5; ++w) s.watchers.push_back({std::remainder(1.2f * static_cast<float>(w) - s.heading, math::kTau), 1.0f, Mood::Hostile, w == i % 5, RobotKind::Drover, 1200.0f * static_cast<float>(w % 2) + 20.0f, w == i % 3});
        if (i % 2) s.watchers[static_cast<size_t>(i % 3)].at = vec2(960.0f + 3.0f * static_cast<float>(i), 500.0f), s.watchers.back().inView = true, s.watchers.back().at = vec2(-9000.0f, 1.0e6f);
        screen.hud.hurt(0.7f * static_cast<float>(i), 5.0f + static_cast<float>(i), static_cast<VestTook>(i % 3));
        CHECK(screen.draw(s, nullptr, 3) > 0);
    }
}

TEST_CASE("display: the use key's card, in reach, out of reach, held, and gone again") {
    Screen screen;
    HudState s;
    s.area = wl::Area::Raid; // no name of a test ground over it
    const size_t none = screen.draw(s, nullptr, 600);
    const auto with = [&](const HudPrompt& p) {
        HudState now = s;
        now.prompt = p;
        const size_t n = screen.draw(now);
        CAPTURE(p.thing);
        CHECK(n > none);
        CHECK(screen.draw(s, nullptr, 60) == none);
    };
    with({.key = "E", .verb = "Take", .thing = "Copper cable", .more = "6.0 kg", .item = "copper_cable", .count = 3, .at = vec2(1100, 600)});
    with({.key = "Hold X", .verb = "Take", .thing = "Copper cable", .item = "no such thing"});
    with({.key = "E", .verb = "Opening", .thing = "Supply case", .sign = "case", .held = 0.5f, .at = vec2(1100, 600)});
    with({.thing = "Skip, lightship", .more = "Opens in 4:10", .sign = "exit_skip", .at = vec2(-5000, 90000)}); // no key
    with({.verb = "Climb"});
    CHECK(HudPrompt{}.empty());
    CHECK(HudPrompt{.key = "E"}.empty());
}

TEST_CASE("display: what came into the pack is said, and goes again") {
    Screen screen;
    HudState s;
    s.area = wl::Area::Raid;
    s.load = 4.0f, s.loadMost = 45.0f;
    const size_t none = screen.draw(s, nullptr, 300);
    screen.hud.took({"bolts", "Bolts", 4, 4.0f, 0});
    screen.hud.took({"bolts", "Bolts", 2, 2.0f, 0});
    screen.hud.took({"bulwark_core", "Bulwark core", 1, 4.0f, 3});
    CHECK(screen.draw(s) > none);
    for (int i = 0; i < 50; ++i) screen.hud.took({"thing_" + std::to_string(i), "Thing " + std::to_string(i), 1, 0.1f, i % 4}); // all of a cabinet at once
    CHECK(screen.draw(s) > none);
    CHECK(screen.draw(s, nullptr, 3000) == none);
}

TEST_CASE("display: a raid's top, calm, late and beyond what can happen") {
    Screen screen;
    HudState body;
    body.area = wl::Area::Raid;
    const auto draw = [&](auto&& change, int frames = 8) {
        RaidHudState r = calm();
        change(r);
        return screen.draw(body, &r, frames);
    };
    CHECK(draw([](RaidHudState&) {}) > 0);
    CHECK(draw([](RaidHudState& r) { r.seconds = 1500.0, r.hazard = tide({{1.0f, 0.0f, 1.0f}, "Last water", true, 5.0f, 4.0f, 0.0, 1}); }) > 0);
    CHECK(draw([](RaidHudState& r) { r.seconds = 9000.0; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.hazard = tide({}); }) > 0);
    CHECK(draw([](RaidHudState& r) { r.hazard = tide({{0.0f}, "Slack water"}); }) > 0);
    // A map without a hazard of its own, up to the end and past it.
    for (const double seconds : {0.0, 400.0, 1400.0, 1499.0, 9000.0}) CHECK(draw([&](RaidHudState& r) { r.hazard.reset(), r.seconds = seconds; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.hazard.reset(), r.all = true; }) > 0);
    for (int i = 0; i < 16; ++i) CHECK(draw([&](RaidHudState& r) { r.heading = math::kTau * static_cast<float>(i) / 16.0f; }, 2) > 0);
    CHECK(draw([](RaidHudState& r) { r.exits.clear(); }) > 0);
    CHECK(draw([](RaidHudState& r) {
        r.all = true;
        while (r.exits.size() < 24) r.exits.push_back(r.exits[r.exits.size() % 4]);
    }) > 0);
    CHECK(draw([](RaidHudState& r) { r.exits[0].now = true, r.exits[0].closes = 18.0, r.lostPack = true, r.packDistance = 0.0f; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.lostPack = true, r.packSpot = {3.1f, 900.0f, -30.0f, {}}; }) > 0);
    CHECK(draw([](RaidHudState& r) {
        for (int i = 0; i < 60; ++i) r.dangers.push_back({0.1f * static_cast<float>(i) - 3.0f, i % 2 == 0});
    }) > 0);
    const RaidHudState::Task task{"The way out", "Ring the bell at the buoy", "E", 1, 3, RaidHudState::Spot{0.4f, 30.0f, 1.0f, vec2(900, 500)}, false};
    CHECK(draw([&](RaidHudState& r) { r.task = task; }) > draw([](RaidHudState&) {}, 120));
    CHECK(draw([&](RaidHudState& r) { r.task = task, r.task->done = true, r.task->where.reset(), r.task->line.clear(), r.task->key.clear(); }) > 0);
    // What happens in a raid, and a course: more of it than there is room for, and leaving again.
    const RaidHudState::News convoy{.head = "Convoy", .line = "Break its second machine for the load", .when = "in 0:45", .sign = "machine"}, flight{.head = "Search flight", .line = "Get under a roof", .when = "past in 0:12", .sign = "robot_lark", .on = true, .danger = true, .hostile = true, .distance = 80.0f, .angle = -2.0f};
    const size_t bare = draw([](RaidHudState&) {}, 120), one = draw([&](RaidHudState& r) { r.news = {convoy}; }, 60);
    CHECK(one > bare);
    CHECK(draw([&](RaidHudState& r) { r.news = {convoy, flight}; }, 60) > one);
    CHECK(draw([&](RaidHudState& r) { r.news.assign(40, flight); }) > 0);
    CHECK(draw([](RaidHudState&) {}, 60) == bare);
    CHECK(draw([](RaidHudState& r) { r.course = RaidHudState::Spot{0.6f, 214.0f, 0.0f, {}}; }) > bare);
    CHECK(draw([](RaidHudState& r) { r.course = RaidHudState::Spot{3.0f, 4.0f, 0.0f, {}}, r.exits.clear(); }) > 0);
    // Your figure keeps the words of a mark off it, but not the mark: less is drawn.
    const auto held = [](RaidHudState& r) { r.all = true, r.exits.resize(1), r.exits[0].spot.at = vec2(400.0f, 600.0f); };
    const size_t all = draw(held, 60);
    CHECK(draw([&](RaidHudState& r) { held(r), r.figure = {{200.0f, 400.0f}, {600.0f, 1080.0f}}; }, 60) < all);
    CHECK(draw([&](RaidHudState& r) { held(r), r.figure = {{1200.0f, 400.0f}, {1600.0f, 1080.0f}}; }, 60) == all);
    screen.top.say("Slack water: the sea is at its lowest", "tide");
    CHECK(draw([](RaidHudState& r) { r.packOpen = true, r.error = "Not saved: no room"; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.ending = "You went down"; }) > 0);
}

TEST_CASE("display: the bar of the machine you aim at is its core, not its wheels and guns") {
    HudState::Target t{.id = 3, .name = "Drover", .metres = 30.0f};
    for (int i = 0; i < 6; ++i) t.pieces.push_back({1.0f, i < 2, false}); // every plate and part whole
    CHECK(conditionOf(t) == doctest::Approx(1.0f));
    t.core = 0.08f; // nearly dead all the same
    CHECK(conditionOf(t) == doctest::Approx(0.08f));
    for (auto& p : t.pieces) p.left = 0.0f;
    t.core = 0.9f; // stripped, and still far from dead
    CHECK(conditionOf(t) == doctest::Approx(0.9f));
    t.core = -4.0f;
    CHECK(conditionOf(t) == 0.0f);
    t.core = std::numeric_limits<float>::infinity();
    CHECK(conditionOf(t) == 1.0f);
    Screen screen; // and it draws, dying, with nothing else on it
    HudState s;
    s.aimBlend = 1.0f, s.onRobot = true;
    for (const float core : {1.0f, 0.5f, 0.0f, -1.0f}) {
        s.target = HudState::Target{.id = 3, .name = "Lark", .metres = 12.0f, .core = core};
        CHECK(screen.draw(s, nullptr, 30) > 0);
        CHECK(screen.hud.state().target->core == core);
    }
    CHECK(HudKeys::of(true).line == "R3");
    CHECK(HudKeys::of(false).line == "F");
}
