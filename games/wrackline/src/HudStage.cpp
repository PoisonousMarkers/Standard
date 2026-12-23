#include "HudStage.h"
#include "GunKinds.h"
#include "HudInk.h"
#include <algorithm>
#include <cstdio>

namespace wl {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kLast = 28;
// 1 calm: slack water, a machine far off works       2 aiming, one hunts you, hits of every kind one after another
// 3 low health, broken vest, the last water          4 all ways out while V is held
// 5 a thing to pick up, things just picked up        6 the magazine empties and is changed
// 7 four machines: searching, noticing, hunting, about to fire      8 gadgets: one in the hand
// 9 bandaging, tired after a sprint                  10 a teaching task      11 your lost pack, near
// 12 hurt from four sides, one after another         13 changing guns, each of the twelve     14 a calm walk right round
// For the middle of the picture:
// 20 every mark of a shot, 0.7 s each, held fire at the end     21 the aim of each gun, from the hip   22 the same, aiming on a machine
// 23 the muzzle is blocked        24 one machine: notices, hunts, is about to fire, searches, goes     25 all six machines
// 26 prompts: near an edge, held, one that can't, without a place, a sign     27 no rounds left      28 a stim

HudState::Watcher watcher(float degrees, float notice, Mood mood, bool warning, RobotKind kind, float metres) {
    HudState::Watcher w{math::radians(degrees), notice, mood, warning};
    w.kind = kind;
    w.metres = metres;
    return w;
}

HudState body(int n, float t, vec2 screen) {
    HudState s;
    s.screen = screen;
    s.area = Area::Raid;
    const vec2 px = screen / vec2(1920.0f, 1080.0f);
    s.figureFrom = vec2(690, 440) * px, s.figureTo = vec2(980, 1080) * px;
    s.weapon = kHalyard, s.level = 2, s.ammo = 28, s.magazine = 28, s.reserve = 152, s.gunKey = 1;
    s.others = {{kScupper, 1, 6, 6, 48, 2}, {kBodkin, 1, 12, 12, 36, 3}};
    s.spreadPixels = 48.0f * px.y;
    s.aimMetres = 84.0f;
    s.vest = 50.0f, s.maxVest = 75.0f;
    s.bandages = 5, s.stims = 2;
    s.load = 12.4f, s.loadMost = 45.0f;
    s.gadgets = true, s.gadgetCounts = {3, 3, 3};
    s.noise = 5.0f;
    if (n == 1 || n == 14) s.watchers = {watcher(14, 0.35f, Mood::Curious, false, RobotKind::Lark, 64)}, s.health = 100, s.noise = 14.0f;
    if (n == 2) {
        s.aimBlend = 1.0f, s.spreadPixels = (16.0f + 10.0f * std::abs(std::sin(9.0f * t))) * px.y, s.ammo = 28 - static_cast<int>(t * 6.0f) % 20, s.health = 82, s.vest = 31, s.noise = 180;
        s.onRobot = true, s.onWeak = std::fmod(t, 2.0f) > 1.0f, s.aimMetres = 38.0f;
        s.watchers = {watcher(4, 1, Mood::Hostile, false, RobotKind::Drover, 38), watcher(-70, 0.7f, Mood::Curious, false, RobotKind::Picker, 25)};
    }
    if (n == 3) s.health = 22.0f - 10.0f * math::saturate(t - 1.5f), s.vest = 0, s.bandages = 1, s.stims = 0, s.ammo = 5, s.reserve = 11, s.watchers = {watcher(150, 1, Mood::Hostile, false, RobotKind::Drover, 22)};
    if (n == 4) s.health = 91;
    if (n == 5) s.prompt = {.key = "E", .verb = "Take", .thing = "Copper cable", .more = "6.0 kg", .item = "copper_cable", .count = 3, .at = vec2(1180, 640) * px}, s.load = 12.4f + (t > 0.5f ? 6.0f : 0.0f);
    if (n == 6) {
        const float u = std::fmod(t, 5.0f);
        s.aimBlend = 1.0f, s.spreadPixels = 18.0f * px.y;
        s.ammo = u < 1.8f ? static_cast<int>(12.0f * (1.0f - u / 1.8f)) : u < 4.6f ? 0 : 28;
        s.reload = u < 2.2f || u > 4.6f ? 1.0f : (u - 2.2f) / 2.4f;
    }
    if (n == 7)
        s.watchers = {watcher(-100, 0, Mood::Searching, false, RobotKind::Picker, 48), watcher(35, 0.2f + 0.7f * math::saturate(0.4f * t), Mood::Curious, false, RobotKind::Lark, 71), watcher(110, 1, Mood::Hostile, false, RobotKind::Bulwark, 44),
                      watcher(-25, 1, Mood::Hostile, true, RobotKind::Drover, 19)};
    if (n == 8) s.showAim = false, s.gadget = 2, s.gadgetAimed = true, s.gadgetDot = true, s.gadgetCounts = {3, 0, 1}, s.doing = "Limpet charge: let go to stick it on, R to put it away";
    if (n == 9) s.health = 41, s.bandage = std::fmod(t / 3.0f, 1.0f), s.stamina = 14.0f + 30.0f * std::fmod(t / 3.0f, 1.0f), s.exhausted = s.stamina < 25.0f, s.noise = 28.0f;
    if (n == 10) s.weapon = kBodkin, s.ammo = 12, s.magazine = 12, s.reserve = 24, s.level = 1, s.others.clear(), s.maxVest = 0, s.vest = 0, s.gunKey = 1;
    if (n == 13) s.weapon = static_cast<int>(t / 0.9f) % kWeaponCount, s.swap = math::saturate(std::fmod(t, 0.9f) / 0.45f), s.magazine = s.ammo = 8 + 9 * (s.weapon % 5), s.others = {{(s.weapon + 1) % kWeaponCount, 1, 6, 6, 48, 2}};
    if (n == 20) s.aimBlend = 1.0f, s.spreadPixels = 14.0f * px.y, s.onRobot = true, s.onWeak = t > 2.0f && t < 2.8f;
    if (n == 21 || n == 22) {
        static constexpr int kMagazine[] = {28, 6, 12, 8, 32, 6, 6, 12, 80, 20, 5, 8};
        s.weapon = static_cast<int>(t / 0.5f) % kWeaponCount, s.magazine = kMagazine[s.weapon % 12], s.ammo = std::max(s.magazine * 2 / 3, 1);
        const bool wide = gunLike(s.weapon) == kScupper;
        if (n == 21) s.spreadPixels = (wide ? 70.0f : 44.0f) * px.y;
        else s.aimBlend = 1.0f, s.spreadPixels = (wide ? 46.0f : 9.0f) * px.y, s.onRobot = std::fmod(t, 0.5f) > 0.1f;
    }
    if (n == 23) s.blocked = t > 0.2f, s.blockedAt = vec2(985.0f + 20.0f * std::sin(2.0f * t), 580.0f) * px;
    if (n == 24) {
        const float u = std::fmod(t, 7.0f);
        const Mood mood = u < 2.0f ? Mood::Curious : u < 4.5f ? Mood::Hostile : Mood::Searching;
        if (u < 6.4f) s.watchers = {watcher(52.0f + 14.0f * std::sin(1.3f * t), math::saturate(0.55f * u), mood, u > 3.2f && u < 4.5f, RobotKind::Drover, 31.0f - 3.0f * t)};
    }
    if (n == 25) {
        constexpr RobotKind kKinds[] = {RobotKind::Drover, RobotKind::Lark, RobotKind::Picker, RobotKind::Bulwark, RobotKind::Locker, RobotKind::Gantry};
        for (int i = 0; i < 6; ++i) s.watchers.push_back(watcher(-75.0f + 30.0f * static_cast<float>(i + (t > 1.0f ? 6 * (i % 2) : 0)), 0.5f, i % 2 ? Mood::Hostile : Mood::Curious, false, kKinds[i], 20.0f + 9.0f * static_cast<float>(i)));
    }
    if (n == 26) {
        const vec2 shake(3.0f * std::sin(11.0f * t), 2.0f * std::sin(7.0f * t));
        const float u = std::fmod(t, 5.0f);
        if (u < 1.0f) s.prompt = {.key = "Hold E", .verb = "Open", .thing = "Breaker's locker", .more = "4 s", .sign = "lock", .held = math::saturate(u / 0.9f), .at = (vec2(1700, 420) + shake) * px};
        else if (u < 2.0f) s.prompt = {.verb = "Too heavy", .thing = "Pump casing", .more = "18.0 kg", .item = "pump_casing", .at = (vec2(700, 500) + shake) * px};
        else if (u < 3.0f) s.prompt = {.key = "E", .verb = "Take", .thing = "Bolts", .more = "4.0 kg", .item = "bolts", .count = 4, .at = (vec2(960, 545) + shake) * px};
        else if (u < 4.0f) s.prompt = {.key = "Hold E", .verb = "Call", .thing = "The skip at the lightship", .more = "", .sign = "exit_skip", .held = math::saturate((u - 3.0f) / 0.9f)};
        else s.prompt = {.key = "E", .verb = "Climb"};
    }
    if (n == 27) s.ammo = 0, s.reserve = t > 1.0f ? 0 : 40;
    if (n == 28) s.stim = std::fmod(t / 1.5f, 1.0f), s.health = 30.0f;
    return s;
}

RaidHudState raid(int n, float t, vec2 screen) {
    RaidHudState s;
    const vec2 px = screen / vec2(1920.0f, 1080.0f);
    s.length = 1500.0;
    s.seconds = (n == 3 ? 1500.0 - 74.0 : 402.0) + t;
    for (int i = 0; i <= 100; ++i) {
        const float x = static_cast<float>(i) / 100.0f; // it falls, stands, and comes back
        s.tide.push_back(x < 0.30f ? 0.75f * (0.5f + 0.5f * std::cos(x / 0.30f * math::kPi)) : x < 0.52f ? 0.0f : 0.5f - 0.5f * std::cos((x - 0.52f) / 0.48f * math::kPi));
    }
    const double left = s.length - s.seconds;
    s.left = hud::clock(left) + " left";
    s.phase = n == 3 ? "Last water" : "Slack water";
    s.hurry = n == 3;
    s.leftShare = static_cast<float>(left / s.length);
    s.clock = hud::clock(s.seconds) + " of 25:00";
    s.place = n == 3 ? "Settling Ponds" : "Causeway";
    s.floods = n == 3 ? "Floods here in 0:31" : "Floods here in " + hud::clock(939.0 - t);
    s.floodsSoon = n == 3;
    s.waterAt = n == 3 ? 3.1f : -9.0f, s.groundAt = n == 3 ? 3.6f : 5.0f;
    s.water = "Water " + number("%.1f", s.waterAt) + " m; ground " + number("%.1f", s.groundAt) + " m";
    s.heading = math::radians(n == 14 ? 40.0f * t : 128.0f + 6.0f * std::sin(0.7f * t));
    s.all = n == 4;
    const auto spot = [&](float bearing, float metres, float rise, float up) { // where it is for one who looks along the heading
        RaidHudState::Spot p{std::remainder(math::radians(bearing) - s.heading, hud::kTurn), metres, rise, {}};
        if (std::abs(p.angle) < 0.75f) p.at = vec2(960.0f + 1030.0f * std::tan(p.angle), 540.0f - up) * px;
        return p;
    };
    struct Way {
        const char* name;
        ExitKind kind;
        float bearing, metres;
        double opens, closes;
    };
    static constexpr Way kWays[] = {{"Causeway gate", ExitKind::Gate, 150, 52, 0, 939},     {"Skip, lightship", ExitKind::Skip, 112, 43, 0, 798},   {"Skip, Pumphouse Nine", ExitKind::Skip, 300, 103, 0, 798},
                                    {"Skip, Keelyard", ExitKind::Skip, 20, 283, 0, 798},      {"Boat, Pumphouse Nine", ExitKind::Boat, 310, 104, 830, 1050}, {"Boat, Cable Halls", ExitKind::Boat, 210, 222, 708, 1050},
                                    {"Boat, Keelyard", ExitKind::Boat, 25, 283, 646, 1050}, {"Service hatch", ExitKind::Hatch, 175, 159, kNever, kNever}};
    for (const Way& w : kWays) {
        RaidHudState::Exit e{w.name, "", w.kind, w.metres};
        const bool last = n == 3;
        e.open = last ? w.kind == ExitKind::Boat : w.opens == 0.0;
        e.opens = w.opens > 0.0 && w.opens < kNever ? w.opens - t : kNever;
        e.closes = last ? left - 12.0 : w.closes < kNever ? w.closes - t : kNever;
        e.status = w.opens >= kNever ? "Needs a hatch key" : e.open ? "Closes in " + hud::clock(e.closes) : last ? "Closed" : "Opens in " + hud::clock(e.opens);
        if (n == 11 && w.kind == ExitKind::Skip && w.metres < 50.0f) e.now = true, e.status = "Comes in " + hud::clock(24.0 - t);
        e.spot = spot(w.bearing, w.metres, w.kind == ExitKind::Skip ? 6.0f : 0.0f, w.kind == ExitKind::Skip ? 120.0f : 40.0f);
        s.exits.push_back(e);
    }
    if (n == 2 || n == 7) s.dangers = {{math::radians(4.0f), true}, {math::radians(-40.0f), false}};
    if (n == 11 || n == 4) s.lostPack = true, s.packSpot = spot(141, 38, -1.0f, 10), s.packDistance = 38, s.packAngle = s.packSpot.angle;
    if (n == 10) s.task = RaidHudState::Task{"The way out", "Ring the bell at the buoy", "E", t > 2.5f ? 1 : 0, 3, spot(133, 27, 0, 0), false};
    return s;
}

struct Ground : UiNode { // the picture of a place, or the grey of the sky
    TextureRef image;
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        if (image) drawCover(list, image, p.rect, vec2(0.5f), vec4(1.0f), 1.0f, 0.0f);
        else list.rect(p.rect.pos, p.rect.size, color::hex(0xd5dadd, 1.0f));
    }
};

} // namespace

void HudStage::onEnter() {
    useArt(*this);
    applyUiLook(ui(), "fonts");
    Ground& g = ui().root().add<Ground>();
    g.layout.absolute = true;
    g.setSize(percent(100), percent(100));
    if (!m_how.back.empty()) g.image = app().renderer().loadTexture(m_how.back);
    m_hud.build(*this);
    if (!m_how.bare) m_raidHud.build(*this, false);
}

void HudStage::render(Renderer& renderer, float alpha) {
    const int n = std::clamp(m_how.situation, 1, kLast);
    const vec2 screen(static_cast<float>(app().window().width()), static_cast<float>(app().window().height()));
    const auto at = [&](float seconds) { return m_frame == static_cast<int>(std::lround(seconds / kStep)); };
    if (n == 2) {
        constexpr Mark kMarks[] = {Mark::Hit, Mark::Plate, Mark::PlateBreak, Mark::Weak, Mark::PartBreak, Mark::Kill};
        for (int i = 0; i < 60; ++i)
            if (at(0.92f + 0.75f * static_cast<float>(i))) m_hud.mark(kMarks[i % 6]);
    }
    if (n == 20) {
        constexpr Mark kMarks[] = {Mark::Hit, Mark::Plate, Mark::PlateBreak, Mark::Weak, Mark::PartBreak, Mark::Kill};
        for (int i = 0; i < 6; ++i)
            if (at(0.2f + 0.7f * static_cast<float>(i))) m_hud.mark(kMarks[i]);
        for (int i = 0; i < 12; ++i)
            if (at(4.5f + 0.1f * static_cast<float>(i))) m_hud.mark(i == 7 ? Mark::Weak : Mark::Hit);
    }
    if (n == 12) {
        const std::tuple<float, float, float, VestTook> hits[] = {{0.5f, 20, 6, kVestNone}, {1.4f, 100, 25, kVestAll}, {2.3f, 190, 14, kVestSome}, {3.2f, -60, 40, kVestNone}};
        for (const auto& [when, from, damage, vest] : hits)
            if (at(when)) m_hud.hurt(math::radians(from), damage, vest);
    }
    if (n == 5) {
        if (at(0.3f)) m_hud.took({"bolts", "Bolts", 4, 4.0f, 0});
        if (at(0.5f)) m_hud.took({"copper_cable", "Copper cable", 3, 6.0f, 0});
        if (at(0.6f)) m_hud.took({"camera_glass", "Camera glass", 1, 0.4f, 2});
    }
    if (n == 1 && at(0.1f)) m_raidHud.say("Slack water: the sea is at its lowest", "tide");
    if (n == 3 && at(0.1f)) m_raidHud.say("Last water: time to get out", "tide");
    HudState s = body(n, m_time, screen);
    if (n == 12) s.health = 100.0f - 6.0f * (m_time > 0.5f) - 9.0f * (m_time > 2.3f) - 40.0f * (m_time > 3.2f), s.vest = 75.0f - 25.0f * (m_time > 1.4f) - 5.0f * (m_time > 2.3f);
    m_hud.update(s, kStep);
    m_raidHud.update(raid(n, m_time, screen), kStep);
    m_time += kStep;
    ++m_frame;
    Scene::render(renderer, alpha);
}

} // namespace wl
