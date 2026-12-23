// The whole display, drawn into a list without a device: every part of it, empty, full and beyond what can happen. The
// pictures are not there, and nothing may depend on them.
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
        scene.ui().setReferenceResolution({1920.0f, 1080.0f}, 0.5f);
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

RaidHudState calm() {
    RaidHudState r;
    r.seconds = 400.0, r.length = 1500.0;
    for (int i = 0; i <= 60; ++i) r.tide.push_back(0.5f + 0.5f * std::cos(0.1f * static_cast<float>(i)));
    r.left = "18:20 left", r.phase = "Slack water", r.clock = "6:40 of 25:00", r.place = "Causeway", r.water = "Water -9.0 m", r.floods = "Floods here in 15:39";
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
    CHECK(draw([](RaidHudState& r) { r.seconds = 1500.0, r.leftShare = 0.0f, r.hurry = r.floodsSoon = true, r.left = "0:00 left"; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.seconds = 9000.0; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.tide.clear(); }) > 0);
    CHECK(draw([](RaidHudState& r) { r.tide = {0.0f}; }) > 0);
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
    screen.top.say("Slack water: the sea is at its lowest", "tide");
    CHECK(draw([](RaidHudState& r) { r.packOpen = true, r.error = "Not saved: no room"; }) > 0);
    CHECK(draw([](RaidHudState& r) { r.ending = "You went down"; }) > 0);
}
