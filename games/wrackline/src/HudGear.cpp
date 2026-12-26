#include "HudGear.h"
#include "Fittings.h"
#include "GunKinds.h"
#include "GunLevels.h"
#include <algorithm>
#include <cmath>

namespace wl {

using namespace hud;

namespace {

constexpr float kCardWide = 352.0f, kHead = 32.0f, kBody = 64.0f, kStrip = 32.0f, kStripGap = 5.0f; // units
constexpr vec2 kTile(66.0f, 76.0f);
constexpr float kTileGap = 7.0f, kToolGap = 14.0f, kTilesWide = 3.0f * kTile.x + 2.0f * kTileGap, kApart = 12.0f;
constexpr float kRow = 38.0f, kNeeds = 16.0f, kRowGap = 4.0f; // kNeeds: more, for one that says what it is wanted for
constexpr size_t kMostFinds = 4;
constexpr float kLoadHigh = 88.0f, kSlowFrom = 15.0f; // kg: PlayerMotor::loadFactor
constexpr float kSwapTime = 0.18f;

TextureRef gunSide(int gun) { return art(std::string("hud/gear_gun_") + weaponItem(gun) + ".png"); }

} // namespace

void HudGear::start(const HudState& s) {
    m = s;
    m_finds.clear();
    m_used.fill(100.0f);
    m_swapped = m_chosen = m_loadFor = 100.0f;
    m_load = m_loadWas = std::max(s.load, 0.0f);
    m_loadShown = 0.0f, m_open = s.packOpen ? 1.0f : 0.0f, m_away = s.gadgetAimed || s.lineAimed ? 1.0f : 0.0f;
}

void HudGear::update(const HudState& s, float dt) {
    for (float* t : {&m_swapped, &m_chosen, &m_loadFor}) *t += dt;
    for (float& t : m_used) t += dt;
    for (Find& f : m_finds) f.age += dt, f.came += dt;
    std::erase_if(m_finds, [](const Find& f) { return f.age >= f.stays(); });

    if (s.weapon != m.weapon || s.gunKey != m.gunKey) m_swapped = 0.0f;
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
    ink.line(name, at + slide + vec2(46.0f, 0.5f * kHead), 22.0f, kWhite, HudInk::Left, HudInk::Bold);
    const float right = at.x + kCardWide - 16.0f;
    ink.line(m.automatic ? "AUTO" : "SINGLE", {right, at.y + 0.5f * kHead}, 17.0f, kSoft, HudInk::Right, HudInk::Narrow);

    ink.alpha = before;
    const float y = at.y + kHead + 0.5f * kBody;
    float x = at.x + 16.0f;
    x += ink.figures(std::to_string(std::max(m.ammo, 0)), {x, y}, 58.0f, kWhite);
    if (m.reserve >= 0) {
        x += 10.0f;
        x += ink.line("/", {x, y}, 32.0f, kSoft).x + 10.0f;
        x += ink.figures(std::to_string(m.reserve), {x, y}, 34.0f, kSoft);
    }

    // Keep the actual count until the magazine seats.
    std::string state;
    if (m.reload < 1.0f) {
        state = "Reloading";
        ink.crisp(at + vec2(10.0f, kHead + kBody - 5.0f), {(kCardWide - 20.0f) * math::saturate(m.reload), 2.0f}, kWhite);
    } else if (m.swap >= 1.0f && m.magazine > 0) {
        if (m.ammo == 0) state = m.reserve == 0 ? "Empty" : m.keys.reload + "  Reload";
        else if (low()) state = "Low";
    }
    if (!state.empty()) {
        const float room = right - x - 8.0f;
        const float width = ink.measure(state, 20.0f, HudInk::Bold).x;
        if (room > 0.0f) ink.line(state, {right, y}, 20.0f * std::min(1.0f, room / width), kWhite, HudInk::Right, HudInk::Bold);
    }
}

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
    right -= ink.figures(std::to_string(std::max(gun.ammo, 0)), {right, y}, 20.0f, gun.ammo == 0 ? fade(kSoft, 0.5f) : kWhite, HudInk::Right, HudInk::Bold);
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
