#include "HudStage.h"
#include "GunKinds.h"
#include "HudInk.h"
#include "HudTide.h"
#include <algorithm>
#include <cstdio>

namespace wl {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kLast = 73;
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
// 40 you see two of three yourself      41 three from one side      42 a key held half way      43 one that can't
// 44 hurt while you turn      45 hits, glances and weak points, ten a second      46 the same with a pad in the hand, empty
// 47 a prompt that wanders over the picture, changes and goes
// 54 the machine you aim at, plate after plate, jittery hands; then another one, and one that dies     55 the line gun: too far, a plate, a line to fix
// 56 its winch pulls     57 machines all round     59 eight machines while you look about: before you, hidden, far off     58 hurt a little, more, much, from all sides at once
// 48 the line gun is wound in, finds that are needed, a load that slows you     49 a belt gun, the line gun in the hand, too much to carry
// Another map's hazard, and none:
// 30 none     31 a storm, which no map has: only to try the place out     32 the storm is near, out in the open     33 none, the last minutes
// 34 none, V held     35 the storm, V held     36 a task that gets done     37 the tide's last minute     38 a way out close by and one on its way
// 39 a long name, everything out of sight
// What happens in a raid: 50 three are awaited     51 they are there     52 what is dangerous, and the course you set     53 a load that has come down, the course far off

// The top: 70 a machine hunts you from 1 s to 2.2 s, then it is over     71 a raid's goal, its place wanders out of the picture and behind you
// 72 V held from 1 s to 2.5 s     73 low health, a flood here and the last minute at once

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
    s.weapon = kHalyard, s.level = 2, s.ammo = 28, s.magazine = 28, s.reserve = 152, s.gunKey = 1, s.automatic = true;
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
    if (n == 73) s.health = 24;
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
    if (n == 8) s.showAim = false, s.gadget = 2, s.gadgetAimed = true, s.gadgetDot = true, s.gadgetCounts = {3, 0, 1}, s.doing = "Limpet charge: let go to stick it on, [R] to put it away";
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
    if (n == 48) s.automatic = true, s.lineGun = true, s.lineReady = math::saturate(t / 2.0f), s.linesUp = 2, s.load = 26.5f, s.loadFactor = 0.908f;
    if (n == 49) s.weapon = kDonkey, s.level = 3, s.automatic = true, s.ammo = 80 - static_cast<int>(9.0f * t) % 80, s.magazine = 80, s.reserve = 240, s.lineGun = true, s.lineAimed = t > 0.5f && t < 2.0f, s.linesUp = 1, s.load = 46.2f, s.loadFactor = 0.88f;
    if (n == 27) s.ammo = 0, s.reserve = t > 1.0f ? 0 : 40;
    if (n == 28) s.stim = std::fmod(t / 1.5f, 1.0f), s.health = 30.0f;
    if (n == 40) s.watchers = {watcher(-14, 0.3f + 0.4f * std::fmod(0.4f * t, 1.0f), Mood::Curious, false, RobotKind::Picker, 41), watcher(18, 1, Mood::Hostile, t > 2.0f, RobotKind::Drover, 26), watcher(95, 1, Mood::Hostile, false, RobotKind::Lark, 33)}, s.watchers[0].inView = s.watchers[1].inView = t > 0.4f, s.watchers[0].at = vec2(760.0f + 60.0f * t, 480) * px, s.watchers[1].at = vec2(std::max(1180.0f - 80.0f * t, 900.0f), 505) * px;
    if (n == 41) s.watchers = {watcher(60, 1, Mood::Hostile, false, RobotKind::Drover, 34), watcher(66, 1, Mood::Hostile, false, RobotKind::Drover, 47), watcher(72, 1, Mood::Hostile, t > 1.5f, RobotKind::Bulwark, 58), watcher(-120, 0.6f, Mood::Curious, false, RobotKind::Gantry, 112)};
    if (n == 42) s.prompt = {.key = "Hold E", .verb = "Open", .thing = "Breaker's locker", .more = "4 s", .sign = "lock", .held = 0.5f, .at = vec2(1240, 610) * px};
    if (n == 43) s.prompt = {.verb = "Take", .thing = "Pump casing", .more = "Too heavy, 18.0 kg", .item = "pump_casing", .at = vec2(1240, 610) * px};
    if (n == 44) s.heading = math::radians(70.0f) * std::max(t - 0.5f, 0.0f), s.health = 74, s.watchers = {watcher(math::degrees(std::remainder(1.2f - s.heading, hud::kTurn)), 1, Mood::Hostile, false, RobotKind::Drover, 31)};
    if (n == 45) s.aimBlend = 1.0f, s.spreadPixels = 13.0f * px.y, s.onRobot = true, s.onWeak = std::fmod(t, 1.6f) > 0.8f, s.ammo = 28 - static_cast<int>(10.0f * t) % 28, s.aimMetres = 57.0f;
    if (n == 46) s.keys = HudKeys::of(true, 1), s.gadget = 1, s.ammo = 0, s.prompt = {.key = "Hold X", .verb = "Take", .thing = "Bolts", .more = "4.0 kg", .item = "bolts", .count = 4, .at = vec2(1240, 610) * px};
    const auto target = [&](const char* name, float metres, std::vector<float> plates, std::vector<float> parts, size_t on) {
        HudState::Target g{.id = 1, .name = name, .metres = metres, .weak = true, .core = 0.62f};
        for (const float x : plates) g.pieces.push_back({x, true, false});
        for (const float x : parts) g.pieces.push_back({x, false, false});
        if (on < g.pieces.size()) g.pieces[on].aimed = true;
        return g;
    };
    if (n == 2 || n == 20 || n == 22 || n == 45) s.target = target("Drover", s.aimMetres, {0.55f, 1, 1, 0, 1, 0.2f}, {1, 1, 1, 0, 1, 1}, s.onWeak ? 99 : 0);
    if (n == 2) s.target->id = 7, s.watchers[0].id = 7, s.watchers[0].inView = true, s.watchers[0].at = vec2(1010, 400) * px;
    if (n == 54) {
        s.aimBlend = 1.0f, s.spreadPixels = 13.0f * px.y, s.ammo = std::max(28 - static_cast<int>(6.0f * t), 3), s.aimMetres = 41.0f;
        s.onRobot = std::fmod(t, 0.37f) > 0.12f && t < 5.2f; // hands shake
        const float u = std::min(t / 3.0f, 1.0f);
        if (s.onRobot && t < 3.4f) s.target = target("Drover", 41.0f - t, {math::saturate(1.0f - 2.0f * u), 1, math::saturate(2.0f - 2.0f * u), 1, 1, 1}, {1, 1, 1, 1, u > 0.8f ? 0.0f : 1.0f, 1}, u < 0.5f ? 0 : 2), s.target->core = 1.0f - 0.8f * u; // its wheels and guns whole, its core nearly gone
        else if (s.onRobot) s.target = target("Lark", 63.0f, {}, {1, 0.4f}, 1), s.target->id = 2, s.onWeak = t > 4.4f, s.target->core = math::saturate((5.2f - t) / 1.6f);
        else s.aimMetres = 96.0f;
    }
    if (n == 55) {
        const float u = std::fmod(t, 3.0f);
        s.showAim = false, s.lineGun = s.lineAimed = true, s.linesUp = 1;
        s.dotWorks = u > 1.0f, s.atDot = u < 1.0f ? "Too far for the line" : u < 2.0f ? "Strip the plate" : "Fix a line, 15 m";
    }
    if (n == 56) s.showAim = false, s.lineGun = s.lineAimed = true, s.linePulls = std::fmod(t / 2.4f, 1.0f) + 0.01f, s.lineReady = 0.0f;
    if (n == 57)
        s.watchers = {watcher(-150, 0.4f, Mood::Curious, false, RobotKind::Mantlet, 88), watcher(-62, 0, Mood::Searching, false, RobotKind::Lurcher, 33), watcher(2, 1, Mood::Hostile, t > 1.0f, RobotKind::Heron, 120), watcher(75, 1, Mood::Hostile, false, RobotKind::Bulwark, 54)};
    if (n == 59) { // you look about and walk on, and they do too
        struct Machine { RobotKind kind; float from, metres, walks, joins; bool behind; }; // degrees on the compass; behind: something stands before it
        static constexpr Machine kAll[] = {{RobotKind::Drover, 10, 24, 6, 0, false}, {RobotKind::Drover, 48, 31, -5, 0.6f, false}, {RobotKind::Bulwark, 150, 44, 3, 1.0f, false}, {RobotKind::Lark, -75, 38, 14, 1.6f, false},
                                           {RobotKind::Picker, 172, 27, -9, 2.4f, true}, {RobotKind::Lurcher, -20, 19, 11, 3.0f, true}, {RobotKind::Gantry, -140, 138, 1, 0, true}, {RobotKind::Picker, 95, 88, -2, 0, true}};
        const float look = 50.0f * std::sin(0.9f * t) + 22.0f * std::sin(2.3f * t);
        s.heading = math::radians(look);
        s.aimBlend = math::saturate(4.0f * std::sin(1.1f * t)), s.spreadPixels = math::lerp(48.0f, 16.0f, s.aimBlend) * px.y;
        int id = 0;
        for (const Machine& a : kAll) {
            const float off = std::remainder(a.from + a.walks * t - look, 360.0f), beat = std::fmod(t + 0.7f * static_cast<float>(id), 3.1f);
            const Mood mood = a.metres > 60.0f ? (id % 2 ? Mood::Searching : Mood::Curious) : t > a.joins + 0.8f ? Mood::Hostile : Mood::Curious;
            HudState::Watcher w = watcher(off, 0.5f, mood, mood == Mood::Hostile && beat > 2.3f, a.kind, a.metres + 3.0f * std::sin(0.6f * t + static_cast<float>(id)));
            w.id = 100 + id++;
            w.inView = std::abs(off) < 42.0f && !a.behind && std::fmod(t + 0.4f * static_cast<float>(id), 2.2f) > 0.25f; // a post goes by
            if (w.inView) w.at = vec2(960.0f + 960.0f * std::tan(math::radians(off)) / std::tan(math::radians(43.0f)), 500.0f - 6.0f * static_cast<float>(id)) * px;
            if (t > a.joins) s.watchers.push_back(w);
        }
    }
    if (n == 47 && t < 4.2f) {
        const vec2 at = vec2(1500.0f - 260.0f * t, 640.0f + 40.0f * std::sin(5.0f * t));
        s.prompt = t < 2.4f ? HudPrompt{.key = "E", .verb = "Take", .thing = "Copper cable", .more = "6.0 kg", .item = "copper_cable", .count = 3, .at = at * px} : HudPrompt{.key = "E", .verb = "Take", .thing = "Bolts", .more = "4.0 kg", .item = "bolts", .count = 4, .at = (at + vec2(60, 30)) * px};
    }
    return s;
}

// Not in the game: what another map's hazard could look like, to see that the place for it holds. A front comes nearer by
// steps; the instrument has a bar for each step of the wind.
class Storm : public HudHazard {
public:
    Storm(float now, double here, bool near) : m_now(now), m_here(here), m_near(near) {}
    std::string phase() const override { return m_near ? "Storm front" : "Wind rising"; }
    bool urgent() const override { return m_near; }
    Here here() const override { return {"Storm reaches you in", hud::clock(m_here), m_here < 60.0}; }
    std::string more() const override { return "Wind " + number("%.0f", 34.0f * level(m_now)) + " m/s; shelter 60 m off"; }
    float level(float share) const override { return 0.06f + 0.94f * std::round(7.0f * std::pow(math::saturate(1.12f * share), 1.6f)) / 7.0f * (share < 0.89f ? 1.0f : 0.9f); }
    void course(HudInk& ink, const Window& w) const override {
        constexpr int kSteps = 24;
        for (int i = 0; i < kSteps; ++i) {
            const float from = static_cast<float>(i) / kSteps, high = w.high * level(from + 0.5f / kSteps);
            if (from > w.grown) break;
            ink.crisp({w.at(from) + 1.0f, w.base - high}, {w.wide / kSteps - 2.0f, high}, from < w.now ? hud::fade(hud::kPast, 0.7f) : hud::fade(kSoft, 0.30f));
        }
    }
    void instrument(HudInk& ink, vec2 at, vec2 extent) const override {
        ink.box(at, extent, hud::kGraphite);
        const float wind = level(m_now);
        for (int i = 0; i < 9; ++i) {
            const float share = static_cast<float>(i) / 8.0f;
            ink.box(at + vec2(6.0f, extent.y - 12.0f - 12.4f * static_cast<float>(i)), {12.0f + 16.0f * share, 8.0f}, share <= wind ? hud::kWhite : hud::kFaint, 1.0f);
        }
    }

private:
    float m_now;
    double m_here;
    bool m_near;
};

RaidHudState raid(int n, float t, vec2 screen) {
    RaidHudState s;
    const vec2 px = screen / vec2(1920.0f, 1080.0f);
    s.length = 1500.0;
    s.seconds = (n == 3 || n == 73 ? 1500.0 - 74.0 : n == 37 ? 1500.0 - 62.0 : n == 33 ? 1500.0 - 122.0 : n == 32 ? 1210.0 : 402.0) + t;
    const double left = s.length - s.seconds;
    s.place = n == 3 || n == 37 || n == 73 ? "Settling Ponds" : n == 39 ? "Between Pumphouse Nine and the Keelyard" : "Causeway";
    if (n == 31 || n == 32 || n == 35) s.hazard = std::make_shared<Storm>(static_cast<float>(s.seconds / s.length), n == 32 ? 41.0 - t : 512.0 - t, n == 32);
    else if (n != 30 && n != 33 && n != 34) {
        HudTide::State h;
        for (int i = 0; i <= 100; ++i) {
            const float x = static_cast<float>(i) / 100.0f; // it falls, stands, and comes back
            h.curve.push_back(x < 0.30f ? 0.75f * (0.5f + 0.5f * std::cos(x / 0.30f * math::kPi)) : x < 0.52f ? 0.0f : 0.5f - 0.5f * std::cos((x - 0.52f) / 0.48f * math::kPi));
        }
        const bool last = n == 3 || n == 37 || n == 73;
        h.phase = last ? "Sea coming in" : "Low tide", h.last = last, h.way = last ? 1 : 0;
        h.water = last ? 3.1f : -9.0f, h.ground = last ? 3.6f : 5.0f, h.floods = last ? 31.0 - t : 939.0 - t;
        const auto tide = std::make_shared<HudTide>();
        tide->set(h, 0.0f);
        s.hazard = tide;
    }
    s.heading = math::radians(n == 14 ? 40.0f * t : 128.0f + 6.0f * std::sin(0.7f * t));
    s.all = n == 4 || n == 34 || n == 35;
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
    static constexpr Way kWays[] = {{"Causeway gate", ExitKind::Gate, 150, 52, 0, 939},     {"Skip at the lightship", ExitKind::Skip, 112, 43, 0, 798},   {"Skip at Pumphouse Nine", ExitKind::Skip, 300, 103, 0, 798},
                                    {"Skip at the Keelyard", ExitKind::Skip, 20, 283, 0, 798},      {"Boat at Pumphouse Nine", ExitKind::Boat, 310, 104, 830, 1050}, {"Boat at the Cable Halls", ExitKind::Boat, 210, 222, 708, 1050},
                                    {"Boat at the Keelyard", ExitKind::Boat, 25, 283, 646, 1050}, {"Service hatch", ExitKind::Hatch, 175, 159, kNever, kNever}};
    for (const Way& w : kWays) {
        RaidHudState::Exit e{w.name, "", w.kind, w.metres};
        const bool last = n == 3 || n == 37 || n == 33 || n == 73;
        e.open = last ? w.kind == ExitKind::Boat : w.opens == 0.0;
        e.opens = w.opens > 0.0 && w.opens < kNever ? w.opens - t : kNever;
        e.closes = last ? left - 12.0 : w.closes < kNever ? w.closes - t : kNever;
        e.status = w.opens >= kNever ? "Needs a hatch key" : e.open ? "Closes in " + hud::clock(e.closes) : last ? "Closed" : "Opens in " + hud::clock(e.opens);
        if ((n == 11 || n == 38 || n == 7) && w.kind == ExitKind::Skip && w.metres < 50.0f) e.now = true, e.status = "Comes in " + hud::clock(24.0 - t);
        if (n == 38 && w.kind == ExitKind::Gate) e.distance = 24.0f;
        e.spot = spot(w.bearing, e.distance, w.kind == ExitKind::Skip ? 6.0f : 0.0f, w.kind == ExitKind::Skip ? 120.0f : 40.0f);
        s.exits.push_back(e);
    }
    if (n == 11 || n == 4 || n == 39 || n == 5) s.lostPack = true, s.packSpot = spot(141, 38, -1.0f, 10), s.packDistance = 38, s.packAngle = s.packSpot.angle;
    if (n == 10) s.task = RaidHudState::Task{"First raid", "Ring the bell at the buoy", t > 2.5f ? "E" : "", 1, 3, spot(133, t > 2.5f ? 2.0f : 27.0f, 0, 0), false};
    if (n == 36) s.task = RaidHudState::Task{"First raid", "Take three things home", "", std::min(static_cast<int>(t), 3), 3, spot(133, 27, 0, 0), t > 3.2f};
    if (n == 39) s.task = RaidHudState::Task{"First raid", "Go to the gate at the far end of the causeway and wait for the bell", "", 0, 0, spot(310, 212, 0, 0), false};
    if (n == 59) { // and three that only the ears know of
        const auto hears = [&](RobotKind kind, float at, float far, int way) {
            RaidHudState::Heard h{.angle = std::remainder(math::radians(at - 50.0f * std::sin(0.9f * t) - 22.0f * std::sin(2.3f * t)), hud::kTurn)};
            h.mark.id = static_cast<int>(at), h.mark.metres = static_cast<int>(far), h.mark.shown = 1.0f, h.mark.name = robotName(kind), h.mark.way = way;
            h.mark.weight = heavyMachine(kind) ? HeardMark::Weight::Heavy : HeardMark::Weight::Light;
            s.heard.push_back(h);
        };
        hears(RobotKind::Drover, 28.0f, 25.0f, 1), hears(RobotKind::Bulwark, -34.0f, 40.0f, -1), hears(RobotKind::Lark, 100.0f, 45.0f, 0);
    }
    if (n == 70 && t > 1.0f && t < 2.2f) s.dangers = {{math::radians(24.0f), true}, {math::radians(-31.0f), false}};
    if (n == 71) s.goalOf = "First raid", s.goal = "Take the cable from the crew locker", s.mark = true, s.markAhead = t < 2.5f, s.markAt = vec2(0.6f + 0.25f * t, 0.5f), s.markDistance = 34.0f - 9.0f * t;
    if (n == 72) s.all = t > 1.0f && t < 2.5f;
    if (n >= 50 && n <= 53) {
        const auto angle = [&](float bearing) { return std::remainder(math::radians(bearing) - s.heading, hud::kTurn); };
        const auto in = [t](const char* words, double from) { return words + hud::clock(from - t); };
        if (n == 50) s.news = {{.head = "Convoy", .line = "Break its second machine for the load", .when = in("in ", 45.0), .sign = "machine"}, {.head = "Squall", .line = "Machines see and hear less", .when = in("in ", 58.0)},
                               {.head = "Test car", .line = "Comes to Causeway", .when = in("in ", 31.0), .sign = "exit_skip"}};
        if (n == 51) s.news = {{.head = "Convoy", .line = "Break its second machine for the load", .when = in("there in ", 105.0), .sign = "machine", .on = true, .distance = 124.0f, .angle = angle(162.0f)},
                               {.head = "Squall", .line = "Machines see and hear less", .when = in("ends in ", 118.0), .on = true}, {.head = "Test car", .line = "At Causeway: step in to leave", .when = in("leaves in ", 75.0), .sign = "exit_skip", .on = true}};
        if (n == 52) s.news = {{.head = "Search flight", .line = "Get under a roof", .when = in("past in ", 40.0), .sign = "robot_lark", .on = true, .danger = true, .hostile = true, .distance = 88.0f, .angle = angle(100.0f)},
                               {.head = "Loose load", .line = "Keep from under it", .when = t > 1.5f ? "now" : in("in ", 12.0), .sign = "case", .on = t > 1.5f, .danger = true, .distance = 31.0f, .angle = angle(140.0f)}};
        if (n == 53 && t < 2.5f) s.news = {{.head = "Fallen load", .line = "Open it", .sign = "case", .on = true, .distance = 31.0f, .angle = angle(140.0f)}};
        if (n == 52) s.course = spot(160.0f, 214.0f, 0.0f, 0.0f);
        if (n == 53) s.course = spot(290.0f, 340.0f, 0.0f, 0.0f), s.lostPack = true, s.packSpot = spot(141, 38, -1.0f, 10), s.packDistance = 38, s.packAngle = s.packSpot.angle;
    }
    return s;
}

// 60 a hint in two rows, another, none     61 one while a card wanders through its place     62 over the open pack
// 63 cards: needed for something, rare, a long name, too heavy, near the edge, the mouse     64 with a pad
void hints(int n, float t, vec2 screen, HudState& s, RaidHudState& r) {
    const vec2 px = screen / vec2(1920.0f, 1080.0f);
    const float u = std::fmod(t, 6.0f);
    if (n == 60) r.hint = u < 2.5f ? "Hold [Shift] to sprint. You are heard from further away, and it costs breath, so save it for open ground." : u < 5.0f ? "[Ctrl] to crouch. Low, you are harder to notice." : "";
    if (n == 61) {
        r.hint = "Hold [Right mouse] to aim, [Left mouse] to fire.";
        s.prompt = {.key = "E", .verb = "Take", .thing = "Battery", .item = "battery", .count = 2, .rare = 1, .at = vec2(860.0f, 560.0f + 260.0f * math::saturate(t - 1.0f)) * px};
    }
    if (n == 62) r.hint = "What you wear is on the left, your pack on the right. [E] sends a thing to the other side.", r.packOpen = s.packOpen = true;
    if (n == 63) {
        const float w = std::fmod(t, 5.0f);
        if (w < 1.0f) s.prompt = {.key = "E", .verb = "Take", .thing = "Copper cable", .need = "3 more for Deck repairs", .item = "copper_cable", .count = 3, .at = vec2(1240, 610) * px};
        else if (w < 2.0f) s.prompt = {.key = "E", .verb = "Take", .thing = "Beam emitter", .more = "3.0 kg", .need = "1 more for the Radio room", .item = "beam_emitter", .rare = 3, .at = vec2(1700, 420) * px};
        else if (w < 3.0f) s.prompt = {.key = "Hold E", .verb = "Open", .thing = "Harbour master's instrument cabinet", .more = "Not all searched", .sign = "case", .held = math::saturate(w - 2.0f), .at = vec2(1000, 545) * px};
        else if (w < 4.0f) s.prompt = {.verb = "Take", .thing = "Pump casing", .more = "Too heavy, 18.0 kg", .need = "1 more for Deck repairs", .item = "pump_casing", .rare = 1, .at = vec2(1240, 610) * px};
        else s.prompt = {.key = "Left mouse", .verb = "Climb"};
    }
    if (n == 64) {
        s.keys = HudKeys::of(true, 1), s.gadget = 1;
        r.hint = "[Left stick] to walk, [D-pad down] to bandage, hold [RT] to fire.";
        s.prompt = {.key = "Hold X", .verb = "Take", .thing = "Power cell", .more = "4.0 kg", .item = "power_cell", .rare = 2, .held = std::fmod(t, 1.0f), .at = vec2(1240, 610) * px};
    }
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
    if (n == 44) {
        if (at(0.4f)) m_hud.hurt(1.2f, 22, kVestNone);
        if (at(1.3f)) m_hud.hurt(std::remainder(1.2f - math::radians(70.0f) * 0.8f, hud::kTurn), 30, kVestSome);
    }
    if (n == 58) {
        const std::tuple<float, float, VestTook> hits[] = {{0.0f, 6.0f, kVestNone}, {90.0f, 18.0f, kVestNone}, {180.0f, 40.0f, kVestNone}, {-90.0f, 18.0f, kVestAll}, {-40.0f, 30.0f, kVestSome}};
        for (const auto& [from, damage, vest] : hits)
            if (at(0.3f)) m_hud.hurt(math::radians(from), damage, vest);
    }
    if (n == 45) {
        constexpr Mark kMarks[] = {Mark::Hit, Mark::Hit, Mark::Plate, Mark::Hit, Mark::Plate, Mark::Plate, Mark::Hit, Mark::Hit, Mark::Weak, Mark::Weak, Mark::Weak, Mark::Hit, Mark::Weak, Mark::Weak, Mark::Weak, Mark::Weak};
        for (int i = 0; i < 48; ++i)
            if (at(0.3f + 0.1f * static_cast<float>(i))) m_hud.mark(kMarks[i % 16]);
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
    if (n == 48) {
        if (at(0.3f)) m_hud.took({"copper_cable", "Copper cable", 3, 6.0f, 1, "3 more for Deck repairs"});
        if (at(0.5f)) m_hud.took({"camera_glass", "Camera glass", 1, 0.4f, 3});
    }
    if (n == 1 && at(0.1f)) m_raidHud.say("The sea is out: the lowest ground is dry now", "tide");
    if (n == 7 && at(0.1f)) m_raidHud.say("The skip is on its way", "way");
    if (n == 3 && at(0.1f)) m_raidHud.say("Get out now: the sea takes the rest", "tide");
    HudState s = body(n, m_time, screen);
    if (n == 12) s.health = 100.0f - 6.0f * (m_time > 0.5f) - 9.0f * (m_time > 2.3f) - 40.0f * (m_time > 3.2f), s.vest = 75.0f - 25.0f * (m_time > 1.4f) - 5.0f * (m_time > 2.3f);
    RaidHudState top = raid(n, m_time, screen);
    if (n >= 60 && n <= 64) hints(n, m_time, screen, s, top);
    m_hud.update(s, kStep);
    top.screen = screen;
    tellBody(top, s);
    m_raidHud.update(top, kStep);
    m_time += kStep;
    ++m_frame;
    Scene::render(renderer, alpha);
}

} // namespace wl
