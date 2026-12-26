#include "HudGear.h"
#include "Fittings.h"
#include "GunKinds.h"
#include "GunLevels.h"
#include <algorithm>
#include <cmath>

namespace wl {

using namespace hud;

namespace {

constexpr float kCardWide = 352.0f, kHead = 32.0f, kBody = 95.0f, kStrip = 32.0f, kStripGap = 5.0f; // units
constexpr vec2 kTile(66.0f, 76.0f);
constexpr float kTileGap = 7.0f, kToolGap = 14.0f, kTilesWide = 3.0f * kTile.x + 2.0f * kTileGap, kApart = 12.0f;
constexpr float kRow = 38.0f, kNeeds = 16.0f, kRowGap = 4.0f; // kNeeds: more, for one that says what it is wanted for
constexpr int kMostMarks = 40, kShares = 20; // a round each up to the first; the second for a belt
constexpr size_t kMostFinds = 4;
constexpr float kLoadHigh = 88.0f, kSlowFrom = 15.0f; // kg: PlayerMotor::loadFactor
constexpr float kShotTime = 0.16f, kSwapTime = 0.18f;

struct RoundLook {
    const char *full, *spent;
    vec2 size; // units
};
const RoundLook& roundOf(int gun) {
    static constexpr RoundLook kLong{"hud/gear_long.png", "hud/gear_long_spent.png", {10.0f, 22.0f}}, kShell{"hud/gear_shell.png", "hud/gear_shell_spent.png", {14.0f, 22.0f}},
        kShort{"hud/gear_short.png", "hud/gear_short_spent.png", {10.0f, 16.0f}};
    return gunLike(gun) == kScupper ? kShell : isPistol(gun) ? kShort : kLong;
}
TextureRef gunSide(int gun) { return art(std::string("hud/gear_gun_") + weaponItem(gun) + ".png"); }

// The round it takes, after what is engraved on the gun itself (tools/guns).
const char* boreOf(int gun) {
    static constexpr const char* kBores[] = {"6.5 CT", "23 MM", "9 MM", "6.5 MM", "9 A", ".50", "8.6 MM", "23 MM", "6.5 B", "8.6 MM", "23 L", "9 Q"}; // by WeaponId
    static_assert(std::size(kBores) == kWeaponCount);
    return gun >= 0 && gun < kWeaponCount ? kBores[gun] : "";
}

std::string padded(int n, int most) { // "07" beside a magazine of 28
    std::string t = std::to_string(std::max(n, 0));
    const size_t wide = std::max<size_t>(std::to_string(std::max(most, 0)).size(), 2);
    return t.size() < wide ? std::string(wide - t.size(), '0') + t : t;
}

} // namespace

void HudGear::start(const HudState& s) {
    m = s;
    m_shots.clear();
    m_finds.clear();
    m_used.fill(100.0f);
    m_swapped = m_filled = m_lowFor = m_emptyFor = m_chosen = m_loadFor = 100.0f;
    m_load = m_loadWas = std::max(s.load, 0.0f);
    m_loadShown = 0.0f, m_open = s.packOpen ? 1.0f : 0.0f, m_away = s.gadgetAimed || s.lineAimed ? 1.0f : 0.0f;
}

void HudGear::update(const HudState& s, float dt) {
    for (float* t : {&m_swapped, &m_filled, &m_lowFor, &m_emptyFor, &m_chosen, &m_loadFor}) *t += dt;
    for (float& t : m_used) t += dt;
    for (Shot& shot : m_shots) shot.age += dt;
    std::erase_if(m_shots, [](const Shot& shot) { return shot.age >= kShotTime; });
    for (Find& f : m_finds) f.age += dt, f.came += dt;
    std::erase_if(m_finds, [](const Find& f) { return f.age >= f.stays(); });

    if (s.weapon != m.weapon || s.gunKey != m.gunKey) {
        m_swapped = 0.0f;
        m_shots.clear();
        m_filled = m_lowFor = m_emptyFor = 100.0f;
    } else {
        for (int i = std::max(s.ammo, m.ammo - 4); i < m.ammo; ++i) m_shots.push_back({i});
        if (s.ammo > m.ammo) m_filled = 0.0f;
        if (s.ammo * 4 <= s.magazine && !low()) m_lowFor = 0.0f;
        if (s.ammo == 0 && m.ammo > 0) m_emptyFor = 0.0f;
    }
    if (s.gadget != m.gadget) m_chosen = 0.0f;
    for (size_t i = 0; i < m_used.size(); ++i)
        if (s.gadgetCounts[i] < m.gadgetCounts[i]) m_used[i] = 0.0f;
    if (std::abs(s.load - m.load) > 0.005f && m.load >= 0.0f) {
        if (m_loadFor >= 4.0f) m_loadWas = m.load; // several things soon after each other count as one change
        m_loadFor = 0.0f;
    }
    if (m_loadFor >= 4.0f) m_loadWas = math::damp(m_loadWas, m.load, 5.0f, dt); // no longer new
    m_load = math::damp(m_load, std::max(s.load, 0.0f), 7.0f, dt);
    const bool shows = s.load >= 0.0f && s.loadMost > 0.0f && (m_loadFor < 4.0f || s.loadFactor < 0.90f || s.load > s.loadMost + 0.005f);
    m_loadShown = math::saturate(m_loadShown + (shows ? dt / 0.15f : -dt / 0.40f));
    m_open = math::saturate(m_open + (s.packOpen ? dt / 0.12f : -dt / 0.20f));
    m_away = math::saturate(m_away + (s.gadgetAimed || s.lineAimed ? dt : -dt) / 0.12f);
    m = s;
}

void HudGear::took(const HudFind& find) {
    for (Find& f : m_finds)
        if (f.what.item == find.item && f.what.name == find.name && f.age < 1.5f) {
            f.what.count += find.count;
            f.what.kg += find.kg;
            f.what.rare = std::max(f.what.rare, find.rare);
            f.what.need = find.need;
            f.age = 0.0f;
            return;
        }
    m_finds.push_back({find});
    if (m_finds.size() > kMostFinds) m_finds.erase(m_finds.begin());
}

// --- The gun in your hands ----------------------------------------------------------------------

void HudGear::card(HudInk& ink, vec2 at) const {
    const float in = ease(m_swapped / kSwapTime), before = ink.alpha;
    // Keep the pale key on the active gun, leaving the rest of the header dark.
    const float hand = 1.0f - ease(m_away);
    const vec2 slide((1.0f - in) * 22.0f, 0.0f);
    ink.box(at, {kCardWide, kHead + kBody}, fade(kGraphite, 0.84f), 5.0f);
    ink.box(at + vec2(9.0f, 4.0f), {29.0f, kHead - 8.0f}, glm::mix(kDarkShell, kCeramic, hand), 3.0f);
    ink.crisp(at + vec2(10.0f, kHead), {kCardWide - 20.0f, 1.0f}, kFaint);
    const float fresh = before * (0.40f + 0.60f * in); // what is new comes in; the numbers change at once and stay plain
    ink.alpha = fresh;
    ink.line(std::to_string(m.gunKey), at + vec2(23.5f, 0.5f * kHead), 18.0f, glm::mix(kWhite, kInk, hand), HudInk::Middle, HudInk::Bold);
    const std::string name = std::string(weaponName(m.weapon)) + (m.level > 1 ? std::string(" ") + levelName(m.level) : "");
    const float named = ink.line(name, at + slide + vec2(46.0f, 0.5f * kHead), 22.0f, kWhite, HudInk::Left, HudInk::Bold).x;
    if (named + ink.measure(boreOf(m.weapon), 17.0f, HudInk::Narrow).x + slide.x < 210.0f) // clear of the fire mode
        ink.line(boreOf(m.weapon), at + slide + vec2(56.0f + named, 0.5f * kHead + 1.0f), 17.0f, kSoft, HudInk::Left, HudInk::Narrow);
    // What one pull of the trigger gives, one round or a row of them.
    const RoundLook& look = roundOf(m.weapon);
    const vec2 small = look.size * (15.0f / look.size.y);
    for (int i = 0; i < 3; ++i)
        if (const TextureRef t = art(look.full)) ink.stretched(t, at + vec2(320.0f + 13.0f * static_cast<float>(i - 1) - 0.5f * small.x, 0.5f * kHead - 7.5f), small, m.automatic || i == 1 ? kWhite : fade(kSoft, 0.16f));

    ink.alpha = before;
    const float body = at.y + kHead;
    const bool reloading = m.reload < 1.0f, empty = m.ammo == 0 && !reloading;
    const std::string left = padded(reloading ? inRow() : m.ammo, m.magazine); // while it fills, what the row of rounds says
    const float measured = ink.figuresWidth(left, 62.0f);
    const float points = measured > 133.0f ? 62.0f * 133.0f / measured : 62.0f;
    const float wide = ink.figuresWidth(left, points);
    const vec2 middle(at.x + 17.0f, body + 34.0f);
    // Few left: turned over, dark on pale, as the chip at the aim. Health's alarm is red and beats; this one only is there.
    const float warns = low() && !reloading && m.magazine > 0 ? ease(m_lowFor / 0.15f) : 0.0f;
    if (warns > 0.0f) {
        const float pulse = empty ? HudInk::pulses(m_emptyFor) : 1.0f;
        ink.ceramic({middle.x - 7.0f, body + 8.0f}, {wide + 13.0f, 52.0f}, vec4(1.0f, 1.0f, 1.0f, warns * (0.45f + 0.55f * pulse)));
    }
    ink.figures(left, middle, points, reloading ? fade(kWhite, 0.40f) : glm::mix(kWhite, kInk, warns), HudInk::Left, HudInk::Bold, !empty);
    // What you have besides.
    const float x = middle.x + wide + 13.0f;
    float gun = x;
    if (m.reserve >= 0) {
        ink.crisp({x - 5.0f, body + 13.0f}, {1.0f, 42.0f}, kFaint);
        const float count = ink.figures(std::to_string(m.reserve), {x + 5.0f, body + 23.0f}, 27.0f, m.reserve == 0 ? fade(kSoft, 0.55f) : kWhite);
        const float label = ink.line("spare", {x + 5.0f, body + 46.0f}, kSmall, m.reserve == 0 ? fade(kSoft, 0.55f) : kSoft).x;
        gun += 17.0f + std::max(count, label);
    }

    ink.alpha = fresh;
    // Longer figures and wider faces take room from the picture, never the reverse.
    gun = std::max(gun, at.x + 182.0f) + slide.x;
    const float room = at.x + kCardWide - 14.0f - gun;
    if (room > 20.0f) ink.picture(gunSide(m.weapon), {gun, body + 12.0f}, {room, 44.0f}, fade(kWhite, 0.42f + 0.42f * hand));

    if (!reloading && !low()) ink.alpha *= 0.68f;
    rounds(ink, {at.x + 17.0f, body + kBody - 30.0f}, {kCardWide - 34.0f, 22.0f});
    ink.alpha = before;
}

// How many rounds the row shows: while a magazine goes in it fills up to what you will have.
int HudGear::inRow() const {
    if (m.reload >= 1.0f) return m.ammo;
    const int most = std::max(m.magazine, 1), goal = m.reserve < 0 ? most : std::min(most, m.ammo + m.reserve); // no more than you have
    return std::clamp(static_cast<int>(std::ceil(m.reload * static_cast<float>(goal) - 0.001f)), std::max(m.ammo, 0), std::max(goal, m.ammo));
}

void HudGear::rounds(HudInk& ink, vec2 at, vec2 extent) const {
    const bool reloading = m.reload < 1.0f;
    const int most = std::max(m.magazine, 1), marks = most <= kMostMarks ? most : kShares;
    const float each = static_cast<float>(most) / static_cast<float>(marks); // rounds a mark stands for
    const float full = static_cast<float>(inRow()) / each;
    if (m.ammo == 0 && !reloading && m.swap >= 1.0f && m.alive) { // the way out of it, in its place
        const float held = std::exchange(ink.alpha, ink.alpha * math::saturate((m_emptyFor - 0.25f) / 0.15f));
        if (m.reserve != 0) {
            const float w = ink.key(m.keys.reload, at, 24.0f);
            ink.line("Reload", at + vec2(w + 10.0f, 12.0f), 20.0f, kWhite, HudInk::Left, HudInk::Bold);
        } else ink.line("No rounds left", at + vec2(0.0f, 12.0f), 20.0f, kWhite, HudInk::Left, HudInk::Bold);
        ink.alpha = held;
        return;
    }
    const float flash = 1.0f - math::saturate(m_filled / 0.25f);
    const float gone = low() && !reloading ? 0.75f : 0.40f; // those that are missing, plainer when few are left
    const RoundLook& look = roundOf(m.weapon);
    if (const TextureRef on = art(look.full), off = art(look.spent); most > kMostMarks && on) { // a belt: each mark is a share of it
        const float pitch = extent.x / static_cast<float>(marks), foot = at.y + extent.y;
        const vec2 e(look.size.x, look.size.y);
        const float link = foot - 0.36f * e.y;
        ink.crisp({at.x, link}, {extent.x - pitch + e.x, 3.0f}, fade(kSoft, 0.22f));
        ink.crisp({at.x, link}, {std::max(std::ceil(full) * pitch - pitch + e.x, 0.0f), 3.0f}, fade(kSoft, 0.75f));
        for (int i = 0; i < marks; ++i) {
            const vec2 p(std::round((at.x + pitch * static_cast<float>(i)) * ink.k) / ink.k, foot - e.y);
            const float share = math::saturate(full - static_cast<float>(i));
            if (share < 1.0f) ink.stretched(off, p, e, fade(kSoft, gone * (1.0f - share)));
            if (share > 0.0f) ink.stretched(on, p, e, fade(reloading ? kCeramic : glm::mix(kWhite, vec4(1.0f), flash), 0.25f + 0.75f * share));
        }
        return;
    }
    // Whole pixels from one to the next, so that all look alike; what is left over goes between groups of five, so that they
    // can be counted and a long row still ends at the edge.
    const int groups = marks > 10 ? (marks - 1) / 5 : 0;
    const float room = std::round(extent.x * ink.k), least = groups > 0 ? std::max(std::round(3.0f * ink.k), 2.0f) : 0.0f;
    const float pitch = std::floor(std::min((room - least * static_cast<float>(groups)) / static_cast<float>(marks), look.size.x * (marks <= 12 ? 1.8f : 1.25f) * ink.k)) / ink.k;
    const float over = groups > 0 ? std::clamp((room - pitch * ink.k * static_cast<float>(marks)) / static_cast<float>(groups), least, 9.0f * ink.k) : 0.0f; // pixels
    const float scale = std::min(1.0f, pitch / (look.size.x * 0.94f));
    const vec2 e(look.size.x * scale, look.size.y * std::max(scale, 0.82f));
    const TextureRef on = art(look.full), off = art(look.spent);
    const auto place = [&](int i) { return vec2((std::round(at.x * ink.k) + (groups > 0 ? std::round(over * static_cast<float>(i / 5)) : 0.0f)) / ink.k + pitch * static_cast<float>(i), std::round((at.y + extent.y - e.y) * ink.k) / ink.k); };
    for (int i = 0; i < marks; ++i) {
        const bool in = static_cast<float>(i) < full - 0.001f;
        if (!on) ink.crisp(place(i), {e.x * 0.8f, e.y}, in ? kWhite : kFaint);
        else if (in) ink.stretched(on, place(i), e, reloading ? kCeramic : glm::mix(kWhite, vec4(1.0f), flash));
        else ink.stretched(off, place(i), e, fade(kSoft, gone));
    }
    for (const Shot& shot : m_shots) { // up and out to the right, turning
        if (shot.place >= marks || !on) continue;
        const float t = shot.age / kShotTime;
        ink.turned(on, place(shot.place) + 0.5f * e + vec2(9.0f * t, -15.0f * t + 7.0f * t * t), e, 0.9f * t, fade(kWhite, 1.0f - t * t));
    }
}

// Another gun you carry: its key, its name, what is in it.
void HudGear::strip(HudInk& ink, vec2 at, const HudState::Carried& gun) const {
    ink.box(at, {kCardWide, kStrip}, fade(kGraphite, 0.76f), 4.0f);
    const float y = at.y + 0.5f * kStrip;
    ink.box(at + vec2(9.0f, 4.0f), {29.0f, kStrip - 8.0f}, fade(kWhite, 0.12f), 3.0f);
    ink.line(std::to_string(gun.key), {at.x + 23.5f, y}, 18.0f, kWhite, HudInk::Middle, HudInk::Bold);
    const float name = ink.line(std::string(weaponName(gun.weapon)) + (gun.level > 1 ? std::string(" ") + levelName(gun.level) : ""), {at.x + 46.0f, y}, 19.0f, kSoft, HudInk::Left, HudInk::Bold).x;
    float right = at.x + kCardWide - 16.0f;
    if (gun.reserve >= 0) {
        right -= ink.figures(std::to_string(gun.reserve), {right, y}, 18.0f, fade(kSoft, 0.75f), HudInk::Right, HudInk::Plain) + 5.0f;
        right -= ink.line("/", {right, y}, 18.0f, fade(kSoft, 0.40f), HudInk::Right).x + 5.0f;
    }
    right -= ink.figures(padded(gun.ammo, gun.magazine), {right, y}, 20.0f, gun.ammo == 0 ? fade(kSoft, 0.5f) : kWhite, HudInk::Right, HudInk::Bold, true);
    const float from = at.x + 56.0f + name;
    const float room = right - 10.0f - from;
    if (room >= 36.0f) ink.picture(gunSide(gun.weapon), {from, at.y + 3.0f}, {room, kStrip - 6.0f}, fade(kWhite, 0.62f));
}

// --- Beside it ----------------------------------------------------------------------------------

// One thing for your hands. Only the one that is in them has the shell's white; the one that comes next, a white line.
void HudGear::tile(HudInk& ink, vec2 p, const Tool& t) const {
    constexpr float kTab = 22.0f;
    ink.box(p, kTile, fade(kGraphite, t.none ? 0.52f : 0.80f), 5.0f);
    if (t.hand) ink.box(p, {kTile.x, kTab}, kCeramic, 3.0f);
    ink.line(t.key, p + vec2(0.5f * kTile.x, 0.5f * kTab + 0.5f), 17.0f, t.hand ? kInk : t.none ? fade(kSoft, 0.45f) : t.next > 0.0f ? kWhite : kSoft, HudInk::Middle, HudInk::Bold);
    const TextureRef own = art(std::string("hud/gear_tool_") + t.item + ".png");
    const vec2 size = t.count.empty() ? vec2(54.0f, 34.0f) : vec2(44.0f, 44.0f);
    ink.picture(own ? own : pictureOf(t.item), p + vec2(6.0f, kTab + 1.0f - 6.0f * t.bump), size, vec4(1.0f, 1.0f, 1.0f, t.none ? 0.28f : 1.0f));
    if (!t.count.empty()) ink.line(t.count, p + vec2(kTile.x - 8.0f, kTile.y - 14.0f), 22.0f, t.none ? fade(kSoft, 0.55f) : kWhite, HudInk::Right, HudInk::Bold);
    if (t.ready < 1.0f) {
        ink.crisp(p + vec2(8.0f, kTile.y - 9.0f), {kTile.x - 16.0f, 3.0f}, fade(kSoft, 0.25f));
        ink.crisp(p + vec2(8.0f, kTile.y - 9.0f), {(kTile.x - 16.0f) * t.ready, 3.0f}, kWhite);
    }
    if (t.hand) ink.box(p + vec2(8.0f, kTile.y - 5.0f), {kTile.x - 16.0f, 2.0f}, kCeramic);
    else if (t.next > 0.0f) ink.crisp(p + vec2(0.5f * kTile.x - 15.0f * t.next, kTab + 1.0f), {30.0f * t.next, 2.0f}, kWhite);
}

void HudGear::tiles(HudInk& ink, vec2 at) const {
    static constexpr const char* kItems[] = {"decoy_bell", "fog_pot", "limpet_charge"}; // by Gadget
    static_assert(std::size(kItems) == kGadgetCount);
    for (int i = 0; i < kGadgetCount; ++i) {
        const size_t n = static_cast<size_t>(i);
        const bool chosen = i == m.gadget;
        tile(ink, at + vec2((kTile.x + kTileGap) * static_cast<float>(i), 0.0f),
             {kItems[i], m.keys.gadgets[n], std::to_string(m.gadgetCounts[n]), m.gadgetCounts[n] <= 0, chosen && m.gadgetAimed, chosen ? ease(m_chosen / 0.14f) : 0.0f, 1.0f - math::saturate(m_used[n] / 0.25f)});
    }
}

// The line gun has no number to run out of: how far it is wound in again, and how many lines hang.
void HudGear::line(HudInk& ink, vec2 at) const {
    const bool wound = m.lineReady >= 1.0f;
    tile(ink, at, {.item = "line_gun", .key = m.keys.line, .hand = m.lineAimed, .ready = m.lineReady});
    for (int i = 0; i < std::min(m.linesUp, 5); ++i) { // a line from post to post each
        const vec2 p = at + vec2(kTile.x - 11.0f, kTile.y - (wound ? 12.0f : 17.0f) - 7.0f * static_cast<float>(i));
        ink.stroke(p - vec2(9.0f, -2.0f), p + vec2(2.0f, -2.0f), kWhite, 2.0f);
    }
}

// The weight of the pack on a scale up to what it can carry: what the last things added is white, what was there is grey.
void HudGear::load(HudInk& ink, vec2 at) const {
    const float shown = m_loadShown * (1.0f - m_open); // the pack's page says it too
    if (shown <= 0.0f || m.loadMost <= 0.0f) return;
    const float before = std::exchange(ink.alpha, ink.alpha * shown);
    const bool over = m.load > m.loadMost + 0.005f;
    const std::string kg = number("%.1f", m_load);
    const float figures = ink.figuresWidth(kg, 27.0f);
    const int slower = static_cast<int>(std::lround(100.0f * (1.0f - m.loadFactor)));
    std::string penalty;
    if (over) penalty = "Too much";
    else if (slower > 0) penalty = std::to_string(slower) + "% slower";

    // A wider face or the minimum text size can put the penalty on top of the units.
    // Grow towards the middle, keeping clear of the gun on the right.
    const float right = at.x + kTilesWide - 16.0f;
    const float weight = figures + 5.0f + ink.measure("kg", kSmall).x;
    const auto width = [&] { return std::max(kTilesWide - 32.0f, weight + 12.0f + ink.measure(penalty, kSmall).x); };
    const float room = std::max(kTilesWide - 32.0f, right - kSideMargin - 16.0f);
    if (!over && slower > 0 && width() > room) penalty = "-" + std::to_string(slower) + "%";
    const float wide = std::min(width(), room), x = right - wide, bar = at.y + 42.0f, high = 9.0f;
    ink.plate({x - 16.0f, at.y}, {wide + 32.0f, kLoadHigh});
    ink.figures(kg, {x, at.y + 22.0f}, 27.0f, kWhite);
    ink.line("kg", {x + figures + 5.0f, at.y + 24.0f}, kSmall, kSoft);
    if (!penalty.empty()) ink.line(penalty, {right, at.y + 24.0f}, kSmall, kWhite, HudInk::Right);

    const auto along = [&](float load) { return wide * math::saturate(load / m.loadMost); };
    ink.crisp({x, bar}, {wide, high}, fade(kSoft, 0.16f));
    const float was = along(std::min(m_loadWas, m_load)), now = along(m_load);
    ink.crisp({x, bar}, {was, high}, fade(kSoft, 0.72f));
    ink.crisp({x + was, bar}, {std::max(now - was, 0.0f), high}, kWhite);
    if (m_loadWas > m_load) ink.crisp({x + now, bar}, {along(m_loadWas) - now, high}, fade(kSoft, 0.34f)); // what you took out
    // Two places on it have a name: from where on you are slower, and the most it can carry.
    const std::string most = number("%.0f", m.loadMost);
    const float foot = bar + high + 17.0f, end = x + wide - ink.measure(most, kSmall).x - 10.0f;
    ink.crisp({x + wide - 1.0f, bar + high + 2.0f}, {1.0f, 5.0f}, fade(kSoft, 0.8f));
    ink.line(most, {x + wide, foot}, kSmall, kSoft, HudInk::Right);
    if (kSlowFrom < m.loadMost) {
        const float tick = x + along(kSlowFrom), slow = ink.measure("slower", kSmall).x + 6.0f;
        ink.crisp({tick - 1.0f, bar - 4.0f}, {2.0f, high + 24.0f}, kWhite);
        const bool onRight = tick + slow < end; // of the tick; or where there is no room, left of it
        ink.line("slower", {onRight ? tick + 6.0f : tick - 6.0f, foot}, kSmall, kSoft, onRight ? HudInk::Left : HudInk::Right);
    }
    ink.alpha = before;
}

// --- What came into the pack ----------------------------------------------------------------------

void HudGear::list(HudInk& ink, vec2 foot) const {
    if (m_open >= 1.0f) return; // it lies under the pack's page
    float y = foot.y;
    for (size_t i = m_finds.size(); i-- > 0;) { // the newest lowest
        const Find& f = m_finds[i];
        // The rows above make room first, then it comes in from the right; when it goes, they close up again.
        const float left = f.stays() - f.age, room = std::min(ease(f.came / 0.09f), math::saturate(left / 0.12f));
        const float in = ease((f.came - 0.05f) / 0.14f), out = math::saturate((left - 0.10f) / 0.25f);
        const float high = kRow + (f.what.need.empty() ? 0.0f : kNeeds);
        const vec2 at(foot.x - kCardWide + 16.0f * (1.0f - in), y - high);
        y -= (high + kRowGap) * room;
        const float before = std::exchange(ink.alpha, ink.alpha * in * out * (1.0f - m_open));
        ink.plate(at, {kCardWide, high}, 0.96f);
        ink.picture(pictureOf(f.what.item), at + vec2(10.0f, 0.5f * (high - 34.0f)), {40.0f, 34.0f});
        if (!f.what.need.empty()) ink.line("Needed: " + f.what.need, {at.x + 60.0f, at.y + high - 14.0f}, kSmall, kSoft);
        const float mid = at.y + 0.5f * kRow;
        const std::string kg = kilos(f.what.kg);
        const float right = at.x + kCardWide - 16.0f;
        ink.line(kg, {right, mid}, kSmall, kSoft, HudInk::Right);
        const float w = ink.line(f.what.name, {at.x + 60.0f, mid}, 21.0f, kWhite, HudInk::Left, HudInk::Bold).x;
        float x = at.x + 60.0f + w + 10.0f;
        if (f.what.count > 1) {
            const float fresh = 1.0f - math::saturate(f.age / 0.25f);
            x += ink.line("x" + std::to_string(f.what.count), {x, mid}, 21.0f, glm::mix(kSoft, kWhite, fresh), HudInk::Left, HudInk::Bold).x + 10.0f;
        }
        for (int r = 0; r < 3 && f.what.rare > 0; ++r) { // how rare, of three
            const vec2 p(x + 7.0f * static_cast<float>(r), mid);
            ink.stroke(p + vec2(0.0f, 5.5f), p + vec2(5.0f, -5.5f), r < f.what.rare ? kCeramic : fade(kSoft, 0.25f), 3.0f);
        }
        ink.alpha = before;
    }
}

void HudGear::draw(HudInk& ink) const {
    if (!m.alive) return;
    const vec2 corner = ink.size - vec2(kSideMargin, kTopMargin);
    const float strips = (kStrip + kStripGap) * static_cast<float>(m.others.size()), left = corner.x - kCardWide;
    const float high = m.bare && m.swap >= 1.0f ? -kStripGap : kHead + kBody, top = corner.y - strips - high;
    if (high > 0.0f) card(ink, {left, top});
    for (size_t i = 0; i < m.others.size(); ++i) strip(ink, {left, top + high + kStripGap + (kStrip + kStripGap) * static_cast<float>(i)}, m.others[i]);
    const vec2 beside(left - kApart - kTilesWide, corner.y - kTile.y);
    if (m.gadgets) tiles(ink, beside);
    if (m.lineGun) line(ink, {(m.gadgets ? beside.x - kToolGap : left - kApart) - kTile.x, beside.y});
    load(ink, {beside.x, (m.gadgets ? beside.y - 10.0f : corner.y) - kLoadHigh});
    list(ink, {corner.x, top - 12.0f});
}

} // namespace wl
