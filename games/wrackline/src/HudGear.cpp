#include "HudGear.h"
#include "Fittings.h"
#include "GunKinds.h"
#include "GunLevels.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace wl {

using namespace hud;

namespace {

constexpr float kCardWide = 352.0f, kStrip = 36.0f, kStripGap = 5.0f;
constexpr vec2 kTile(66.0f, 76.0f);
constexpr float kTileGap = 7.0f, kToolGap = 14.0f, kTilesWide = 3.0f * kTile.x + 2.0f * kTileGap, kApart = 12.0f;
constexpr float kRow = 38.0f, kNeeds = 16.0f, kRowGap = 4.0f; // kNeeds: more, for one that says what it is wanted for
constexpr size_t kMostFinds = 4;
constexpr float kLoadHigh = 54.0f;
constexpr float kSwapTime = 0.18f;

const vec4 kShadow(0.02f, 0.04f, 0.06f, 0.65f);

// Anchor the reserve and the firing mode against the same edge, even while changing guns.
float labelRight(HudInk& ink, const std::string& text, vec2 at, float size, vec4 colour) {
    ink.line(text, at + vec2(0, 2), size, fade(kShadow, colour.a), HudInk::Right);
    return ink.line(text, at, size, colour, HudInk::Right).x;
}

float numberRight(HudInk& ink, int count, vec2 at, float size, vec4 colour, HudInk::Face face) {
    const auto text = std::to_string(std::max(count, 0));
    ink.figures(text, at + vec2(0, 2), size, kShadow, HudInk::Right, face);
    return ink.figures(text, at, size, colour, HudInk::Right, face);
}

std::string gunName(int weapon, int level) {
    std::string name = weaponName(weapon);
    if (level > 1) name += std::string(" ") + levelName(level);
    return name;
}

} // namespace

void HudGear::start(const HudState& s) {
    m = s;
    m_finds.clear();
    m_used.fill(100.0f);
    m_swapped = m_chosen = m_loadFor = 100.0f;
    m_load = std::max(s.load, 0.0f);
    m_loadShown = 0.0f, m_open = s.packOpen ? 1.0f : 0.0f, m_away = s.gadgetAimed || s.lineAimed ? 1.0f : 0.0f;
}

void HudGear::update(const HudState& s, float dt) {
    for (float* t : {&m_swapped, &m_chosen, &m_loadFor}) *t += dt;
    for (float& t : m_used) t += dt;
    for (Find& f : m_finds) f.age += dt, f.came += dt;
    std::erase_if(m_finds, [](const Find& f) { return f.age >= f.stays(); });

    if (s.weapon != m.weapon || s.gunKey != m.gunKey || s.bare != m.bare) m_swapped = 0.0f;
    if (s.gadget != m.gadget || s.gadgetAimed != m.gadgetAimed || s.gadgetCounts != m.gadgetCounts) m_chosen = 0.0f;
    for (size_t i = 0; i < m_used.size(); ++i)
        if (s.gadgetCounts[i] < m.gadgetCounts[i]) m_used[i] = 0.0f;
    if (std::abs(s.load - m.load) > 0.005f && m.load >= 0.0f) m_loadFor = 0.0f;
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

void HudGear::readout(HudInk& ink, vec2 at) const {
    const float before = ink.alpha;
    const float in = ease(m_swapped / kSwapTime);
    ink.alpha *= 1.0f - 0.55f * ease(m_away);

    // Swap the name with a small movement. Keep the actual count steady until a reload completes.
    const float header = at.y - 76.0f;
    const float mode = labelRight(ink, m.automatic ? "AUTO" : "SINGLE", {at.x, header}, 20.0f, fade(kWhite, 0.80f));
    const float nameRight = at.x - mode - 22.0f;
    const float steady = ink.alpha;
    ink.alpha *= 0.40f + 0.60f * in;
    const float name = labelRight(ink, gunName(m.weapon, m.level), {nameRight, header + (1.0f - in) * 8.0f}, 21.0f, kWhite);
    if (m_swapped < 2.0f && m.gunKey > 0)
        labelRight(ink, std::to_string(m.gunKey), {nameRight - name - 16.0f, header}, kSmall, fade(kWhite, ease((2.0f - m_swapped) / 0.4f)));
    ink.alpha = steady;
    float x = at.x;
    if (m.reserve >= 0) {
        x -= numberRight(ink, m.reserve, {x, at.y - 11.0f}, 29.0f, kWhite, HudInk::Plain) + 14.0f;
        x -= labelRight(ink, "/", {x, at.y - 11.0f}, 29.0f, fade(kWhite, 0.60f)) + 12.0f;
    }
    const float width = numberRight(ink, m.ammo, {x, at.y - 26.0f}, 68.0f, kWhite, HudInk::Bold);

    if (m.reload < 1.0f) {
        const float wide = std::max(at.x - x + width, 130.0f);
        const vec2 track(at.x - wide, at.y + 12.0f);
        ink.crisp(track, {wide, 3}, kFaint);
        if (m.reload > 0.0f) ink.crisp(track, {wide * m.reload, 3}, kWhite);
    } else if (m.swap >= 1.0f && m.magazine > 0 && (m.ammo > 0 || m.reserve == 0) && low()) {
        // The reticle already explains how to reload an empty magazine.
        labelRight(ink, m.ammo == 0 ? "Empty" : "Low", {at.x, at.y + 21.0f}, kSmall, kWhite);
    }
    ink.alpha = before;
}

void HudGear::strip(HudInk& ink, vec2 at, const HudState::Carried& gun) const {
    const float mid = at.y - kStrip * 0.5f;
    float x = at.x;
    if (gun.reserve >= 0) {
        x -= numberRight(ink, gun.reserve, {x, mid}, kSmall, fade(kWhite, 0.8f), HudInk::Plain) + 6.0f;
        x -= labelRight(ink, "/", {x, mid}, kSmall, kDim) + 6.0f;
    }
    x -= numberRight(ink, gun.ammo, {x, mid}, kText, kWhite, HudInk::Bold) + 18.0f;
    x -= labelRight(ink, gunName(gun.weapon, gun.level), {x, mid}, kSmall, kWhite) + 16.0f;
    labelRight(ink, std::to_string(gun.key), {x, mid}, kSmall, kWhite);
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

// Briefly show a weight change. A load that seriously slows you down stays visible.
void HudGear::load(HudInk& ink, vec2 at) const {
    const float shown = m_loadShown * (1.0f - m_open);
    if (shown <= 0.0f || m.loadMost <= 0.0f) return;
    const float before = std::exchange(ink.alpha, ink.alpha * shown);
    const int slower = static_cast<int>(std::lround(100.0f * (1.0f - m.loadFactor)));
    const bool over = m.load > m.loadMost + 0.005f;
    std::string penalty;
    if (over) penalty = "Too much";
    else if (slower > 0) penalty = std::to_string(slower) + "% slower";
    labelRight(ink, number("%.1f", m_load) + " / " + number("%.0f", m.loadMost) + " kg", at, kText, kWhite);
    if (!penalty.empty()) labelRight(ink, penalty, at + vec2(0, 30), kSmall, kWhite);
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
    const vec2 corner = ink.size - vec2(67.0f, 67.0f);
    const bool armed = !m.bare || m.swap < 1.0f;
    if (armed) readout(ink, corner);

    // Only unfold the spare weapons when choosing one. Never move the live count.
    const float before = ink.alpha;
    const float switching = m.bare || m.swap < 1.0f ? 1.0f : ease((2.0f - m_swapped) / 0.4f);
    float top = corner.y - (armed ? 99.0f : 0.0f);
    if (switching > 0.0f) {
        ink.alpha *= switching;
        for (const auto& gun : m.others) {
            strip(ink, {corner.x, top}, gun);
            top -= kStrip + kStripGap;
        }
        ink.alpha = before;
    }
    const bool tools = m.gadgets && (m.gadgetAimed || m_chosen < 2.0f);
    const bool rope = m.lineGun && (m.lineAimed || m.lineReady < 1.0f || m.linePulls > 0.0f);
    const float right = corner.x - kCardWide - kApart;
    const vec2 beside(right - kTilesWide, corner.y - kTile.y);
    if (tools) tiles(ink, beside);
    if (rope) line(ink, {(tools ? beside.x - kToolGap : right) - kTile.x, beside.y});
    load(ink, {right, (tools || rope ? beside.y : corner.y) - kLoadHigh});
    list(ink, {corner.x, top - 12.0f});
}

} // namespace wl
