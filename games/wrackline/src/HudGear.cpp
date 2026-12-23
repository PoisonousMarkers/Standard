#include "HudGear.h"
#include "Fittings.h"
#include "GunKinds.h"
#include "GunLevels.h"
#include <algorithm>
#include <cmath>

namespace wl {

using namespace hud;

namespace {

constexpr float kCardWide = 352.0f, kHead = 32.0f, kBody = 98.0f, kStrip = 32.0f, kStripGap = 5.0f; // units
constexpr vec2 kTile(66.0f, 76.0f);
constexpr float kTileGap = 7.0f, kTilesWide = 3.0f * kTile.x + 2.0f * kTileGap, kApart = 12.0f;
constexpr float kRow = 40.0f, kRowGap = 5.0f;
constexpr int kMostMarks = 40, kShares = 20; // a round each up to the first; the second for a belt
constexpr size_t kMostFinds = 5;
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
TextureRef gunSide(int gun, float pixels) { // the picture nearest to the width on the screen: one shrunk far more than half looks rough
    return art(std::string("hud/gear_gun_") + weaponItem(gun) + (pixels > 250.0f ? ".png" : pixels > 125.0f ? "_m.png" : "_s.png"));
}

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
    m_load = std::max(s.load, 0.0f);
    m_loadShown = m_doing = 0.0f;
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
    if (std::abs(s.load - m.load) > 0.005f && m.load >= 0.0f) m_loadFor = 0.0f;
    m_load = math::damp(m_load, std::max(s.load, 0.0f), 7.0f, dt);
    const bool shows = s.load >= 0.0f && s.loadMost > 0.0f && (m_loadFor < 4.0f || s.loadFactor < 0.95f || s.load > s.loadMost);
    m_loadShown = math::saturate(m_loadShown + (shows ? dt / 0.15f : -dt / 0.40f));
    if (!s.doing.empty()) m_doingLine = s.doing;
    m_doing = math::saturate(m_doing + (s.doing.empty() ? -dt / 0.12f : dt / 0.15f));
    m = s;
}

void HudGear::took(const HudFind& find) {
    for (Find& f : m_finds)
        if (f.what.item == find.item && f.what.name == find.name && f.age < 1.5f) {
            f.what.count += find.count;
            f.what.kg += find.kg;
            f.what.rare = std::max(f.what.rare, find.rare);
            f.age = 0.0f;
            return;
        }
    m_finds.push_back({find});
    if (m_finds.size() > kMostFinds) m_finds.erase(m_finds.begin());
}

// --- The gun in your hands ----------------------------------------------------------------------

void HudGear::card(HudInk& ink, vec2 at) const {
    const float in = ease(m_swapped / kSwapTime), before = ink.alpha;
    ink.plate(at, {kCardWide, kHead + kBody}); // plate and head stay: only what is on them changes, or the corner would blink
    const vec2 slide((1.0f - in) * 22.0f, 0.0f);

    // The head: its key, its name, its level.
    const vec2 head = at + slide;
    ink.ceramic(at, {kCardWide, kHead});
    tiled(*ink.l, art("wear.png"), {(at + vec2(7.0f, 3.0f)) * ink.k, vec2(kCardWide - 14.0f, kHead - 6.0f) * ink.k}, 0.45f * ink.k, vec4(1.0f, 1.0f, 1.0f, 0.5f * ink.alpha), {0.11f * static_cast<float>(m.weapon), 0.37f});
    ink.picture(art("bolt.png"), at + vec2(kCardWide - 24.0f, 10.0f), vec2(12.0f));
    ink.box(at + vec2(12.0f, 5.0f), {23.0f, 22.0f}, kInk, 4.0f);
    ink.alpha = before * (0.15f + 0.85f * in);
    ink.line(std::to_string(m.gunKey), at + vec2(23.5f, 0.5f * kHead), 18.0f, kCeramic, HudInk::Middle, HudInk::Bold);
    const float named = ink.line(weaponName(m.weapon), head + vec2(46.0f, 0.5f * kHead), 22.0f, kInk, HudInk::Left, HudInk::Bold).x;
    ink.line(boreOf(m.weapon), head + vec2(56.0f + named, 0.5f * kHead + 1.5f), 16.0f, kInkSoft, HudInk::Left, HudInk::Narrow);
    for (int i = 0; i < kMostLevel; ++i) {
        const vec2 pip = at + vec2(kCardWide - 34.0f - 11.0f * static_cast<float>(kMostLevel - i), 9.0f);
        if (i < m.level) ink.box(pip, {7.0f, 14.0f}, kInk, 1.0f);
        else ink.box(pip, {7.0f, 14.0f}, fade(kInk, 0.10f), 1.0f, 1.2f, fade(kInk, 0.45f));
    }

    const float body = at.y + kHead;
    const RoundLook& look = roundOf(m.weapon);
    // The magazine. Low, its figures stand on ceramic; empty, that plate pulses and then stays.
    const std::string left = padded(m.ammo, m.magazine);
    const float wide = ink.figuresWidth(left, 54.0f);
    const vec2 middle(at.x + 20.0f, body + 35.0f);
    const bool reloading = m.reload < 1.0f;
    if (low() && !reloading) {
        const float come = ease(m_lowFor / 0.12f), dip = m.ammo == 0 ? 0.72f + 0.28f * HudInk::pulses(m_emptyFor) : 1.0f;
        const float held = std::exchange(ink.alpha, ink.alpha * come);
        ink.low({middle.x - 10.0f, body + 10.0f}, {wide + 20.0f, 50.0f}, dip);
        ink.alpha = held;
    }
    const bool turned = low() && !reloading;
    ink.figures(left, middle, 54.0f, turned ? kInk : reloading ? fade(kWhite, 0.45f) : kWhite, HudInk::Left, HudInk::Bold, true);
    // What you have besides.
    const float x = middle.x + wide + 20.0f;
    ink.crisp({x - 3.0f, body + 14.0f}, {1.0f, 42.0f}, kFaint);
    ink.picture(art(look.full), {x + 7.0f, body + 12.0f}, {look.size.x * 0.82f, 18.0f}, fade(kSoft, 0.85f));
    const std::string besides = m.reserve < 0 ? "-" : std::to_string(m.reserve);
    ink.figures(besides, {x + 7.0f, body + 47.0f}, 24.0f, m.reserve == 0 ? fade(kSoft, 0.45f) : kSoft);

    // The gun, flat from its side, muzzle to the middle of the screen.
    if (const TextureRef gun = gunSide(m.weapon, 178.0f * ink.k)) ink.picture(gun, at + slide + vec2(158.0f, kHead + 6.0f), {178.0f, 60.0f});

    rounds(ink, {at.x + 20.0f, body + kBody - 32.0f}, {kCardWide - 40.0f, 24.0f});
    ink.alpha = before;
}

void HudGear::rounds(HudInk& ink, vec2 at, vec2 extent) const {
    const bool reloading = m.reload < 1.0f;
    const int most = std::max(m.magazine, 1), marks = most <= kMostMarks ? most : kShares;
    const float each = static_cast<float>(most) / static_cast<float>(marks); // rounds a mark stands for
    const float full = reloading ? std::max(static_cast<float>(m.ammo), m.reload * static_cast<float>(most)) / each : static_cast<float>(m.ammo) / each;
    if (m.ammo == 0 && !reloading && m.swap >= 1.0f && m.alive) { // the way out of it, in its place
        const float held = std::exchange(ink.alpha, ink.alpha * math::saturate((m_emptyFor - 0.25f) / 0.15f));
        if (m.reserve != 0) {
            const float w = ink.key("R", at + vec2(0.0f, 0.0f), 24.0f);
            ink.line("Reload", at + vec2(w + 10.0f, 12.0f), 20.0f, kWhite, HudInk::Left, HudInk::Bold);
        } else ink.line("No rounds left", at + vec2(0.0f, 12.0f), 20.0f, kWhite, HudInk::Left, HudInk::Bold);
        ink.alpha = held;
        return;
    }
    const float flash = 1.0f - math::saturate(m_filled / 0.25f);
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
            if (share < 1.0f) ink.stretched(off, p, e, fade(kSoft, 0.42f * (1.0f - share)));
            if (share > 0.0f) ink.stretched(on, p, e, fade(reloading ? kCeramic : glm::mix(kWhite, vec4(1.0f), flash), 0.25f + 0.75f * share));
        }
        return;
    }
    // Whole pixels from one to the next, so that all look alike.
    const float pitch = std::floor(std::min(extent.x / static_cast<float>(marks), look.size.x * 1.25f) * ink.k) / ink.k;
    const float scale = std::min(1.0f, pitch / (look.size.x * 0.94f));
    const vec2 e(look.size.x * scale, look.size.y * std::max(scale, 0.82f));
    const TextureRef on = art(look.full), off = art(look.spent);
    const auto place = [&](int i) { return vec2(std::round(at.x * ink.k) / ink.k + pitch * static_cast<float>(i), std::round((at.y + extent.y - e.y) * ink.k) / ink.k); };
    for (int i = 0; i < marks; ++i) {
        const bool in = static_cast<float>(i) < full - 0.001f;
        if (!on) ink.crisp(place(i), {e.x * 0.8f, e.y}, in ? kWhite : kFaint);
        else if (in) ink.stretched(on, place(i), e, reloading ? kCeramic : glm::mix(kWhite, vec4(1.0f), flash));
        else ink.stretched(off, place(i), e, fade(kSoft, 0.42f));
    }
    for (const Shot& shot : m_shots) { // up and out to the right, turning
        if (shot.place >= marks || !on) continue;
        const float t = shot.age / kShotTime;
        ink.turned(on, place(shot.place) + 0.5f * e + vec2(9.0f * t, -15.0f * t + 7.0f * t * t), e, 0.9f * t, fade(kWhite, 1.0f - t * t));
    }
}

// Another gun you carry: its key, its name, what is in it.
void HudGear::strip(HudInk& ink, vec2 at, const HudState::Carried& gun) const {
    ink.plate(at, {kCardWide, kStrip}, 0.94f);
    const float y = at.y + 0.5f * kStrip;
    ink.box(at + vec2(12.0f, 6.0f), {23.0f, 20.0f}, fade(kSoft, 0.10f), 4.0f, 1.2f, fade(kSoft, 0.40f));
    ink.line(std::to_string(gun.key), {at.x + 23.5f, y}, 17.0f, kSoft, HudInk::Middle, HudInk::Bold);
    ink.line(weaponName(gun.weapon), {at.x + 46.0f, y}, 19.0f, kSoft, HudInk::Left, HudInk::Bold);
    ink.picture(gunSide(gun.weapon, 80.0f * ink.k), at + vec2(160.0f, 3.0f), {80.0f, kStrip - 6.0f}, vec4(1.0f, 1.0f, 1.0f, 0.85f));
    float right = at.x + kCardWide - 16.0f;
    if (gun.reserve >= 0) {
        right -= ink.figures(std::to_string(gun.reserve), {right, y}, 18.0f, fade(kSoft, 0.75f), HudInk::Right, HudInk::Plain) + 5.0f;
        right -= ink.line("/", {right, y}, 18.0f, fade(kSoft, 0.40f), HudInk::Right).x + 5.0f;
    }
    ink.figures(padded(gun.ammo, gun.magazine), {right, y}, 20.0f, gun.ammo == 0 ? fade(kSoft, 0.5f) : kWhite, HudInk::Right, HudInk::Bold, true);
}

// --- Beside it ----------------------------------------------------------------------------------

void HudGear::tiles(HudInk& ink, vec2 at) const {
    static constexpr const char* kItems[] = {"decoy_bell", "fog_pot", "limpet_charge"}; // by Gadget
    static_assert(std::size(kItems) == kGadgetCount);
    constexpr float kTab = 22.0f;
    for (int i = 0; i < kGadgetCount; ++i) {
        const vec2 p = at + vec2((kTile.x + kTileGap) * static_cast<float>(i), 0.0f);
        const int left = m.gadgetCounts[static_cast<size_t>(i)];
        const bool chosen = i == m.gadget, hand = chosen && m.gadgetAimed, none = left <= 0;
        const float come = chosen ? ease(m_chosen / 0.14f) : 0.0f;
        ink.plate(p, kTile);
        if (hand) ink.ceramic(p, kTile);
        else if (chosen) ink.ceramic(p, {kTile.x, kTab}, vec4(1.0f, 1.0f, 1.0f, come));
        const vec4 print = hand || chosen ? kInk : none ? fade(kSoft, 0.45f) : kSoft;
        ink.line(std::to_string(4 + i), p + vec2(0.5f * kTile.x, 0.5f * kTab + 0.5f), 17.0f, print, HudInk::Middle, HudInk::Bold);
        const float bump = 1.0f - math::saturate(m_used[static_cast<size_t>(i)] / 0.25f);
        ink.picture(pictureOf(kItems[i]), p + vec2(6.0f, kTab + 1.0f - 6.0f * bump), {42.0f, 42.0f}, vec4(1.0f, 1.0f, 1.0f, none ? 0.28f : 1.0f));
        ink.line(std::to_string(left), p + vec2(kTile.x - 9.0f, kTile.y - 15.0f), 22.0f, hand ? kInk : none ? fade(kSoft, 0.55f) : kWhite, HudInk::Right, HudInk::Bold);
    }
}

// The pack as a ship: the more is in it, the higher the water stands on its marks.
void HudGear::load(HudInk& ink, vec2 at) const {
    if (m_loadShown <= 0.0f || m.loadMost <= 0.0f) return;
    const float before = std::exchange(ink.alpha, ink.alpha * m_loadShown);
    const vec2 extent(kTilesWide, 92.0f);
    ink.plate(at, extent);
    const float top = at.y + 12.0f, foot = at.y + extent.y - 12.0f, x = at.x + 40.0f, wide = 40.0f;
    const auto y = [&](float kg) { return foot - (foot - top - 4.0f) * math::saturate(kg / m.loadMost); };
    const float line = y(m_load);
    ink.crisp({x, top}, {wide, foot - top}, fade(kSoft, 0.07f)); // the hull
    ink.crisp({x, line}, {wide, foot - line}, fade(kSea, 0.55f));
    const float step = m.loadMost > 40.0f ? 5.0f : 2.5f;
    for (int i = 0; static_cast<float>(i) * step <= m.loadMost + 0.01f; ++i) {
        const float kg = static_cast<float>(i) * step;
        const bool big = i % 3 == 0;
        ink.crisp({x, y(kg) - 0.75f}, {big ? 15.0f : 8.0f, big ? 2.0f : 1.0f}, fade(kSoft, big ? 0.9f : 0.5f));
        if (big && i > 0) ink.line(number("%.0f", kg), {x - 6.0f, y(kg)}, 17.0f, kDim, HudInk::Right, HudInk::Narrow);
    }
    ink.crisp({x - 3.0f, line - 1.0f}, {wide + 6.0f, 2.0f}, kWhite);
    const float text = x + wide + 18.0f;
    ink.figures(number("%.1f", m_load), {text, at.y + 28.0f}, 32.0f, kWhite);
    ink.line(number("of %.0f kg", m.loadMost), {text, at.y + 55.0f}, kSmall, kSoft);
    if (m.loadFactor < 0.95f) ink.line(number("Speed %.0f%%", 100.0f * m.loadFactor), {text, at.y + 76.0f}, kSmall, kWhite, HudInk::Left, HudInk::Bold);
    else ink.picture(art("hud/gear_plimsoll.png"), {text, at.y + 66.0f}, vec2(20.0f), kDim);
    ink.alpha = before;
}

float HudGear::doing(HudInk& ink, vec2 foot) const {
    if (m_doing <= 0.0f || m_doingLine.empty()) return 0.0f;
    const float before = std::exchange(ink.alpha, ink.alpha * m_doing);
    // "Limpet charge: let go to stick it on": what it is, then what to do.
    const size_t cut = m_doingLine.find(": ");
    const std::string what = cut == std::string::npos ? "" : m_doingLine.substr(0, cut), rest = cut == std::string::npos ? m_doingLine : m_doingLine.substr(cut + 2);
    const float a = what.empty() ? 0.0f : ink.measure(what, 20.0f, HudInk::Bold).x + 12.0f, b = ink.measure(rest, 20.0f).x, high = 40.0f, w = a + b + 36.0f;
    const vec2 at = foot - vec2(w, high);
    ink.plate(at, {w, high});
    if (!what.empty()) ink.line(what, at + vec2(18.0f, 0.5f * high), 20.0f, kWhite, HudInk::Left, HudInk::Bold);
    ink.line(rest, at + vec2(18.0f + a, 0.5f * high), 20.0f, kSoft);
    ink.alpha = before;
    return (high + 10.0f) * ease(m_doing);
}

// --- What came into the pack ----------------------------------------------------------------------

void HudGear::list(HudInk& ink, vec2 foot) const {
    float y = foot.y;
    for (size_t i = m_finds.size(); i-- > 0;) { // the newest lowest
        const Find& f = m_finds[i];
        // The rows above make room first, then it comes in from the right; when it goes, they close up again.
        const float left = f.stays() - f.age, room = std::min(ease(f.came / 0.09f), math::saturate(left / 0.12f));
        const float in = ease((f.came - 0.05f) / 0.14f), out = math::saturate((left - 0.10f) / 0.25f);
        const vec2 at(foot.x - kCardWide + 16.0f * (1.0f - in), y - kRow);
        y -= (kRow + kRowGap) * room;
        const float before = std::exchange(ink.alpha, ink.alpha * in * out);
        ink.plate(at, {kCardWide, kRow}, 0.96f);
        ink.picture(pictureOf(f.what.item), at + vec2(10.0f, 3.0f), {40.0f, 34.0f});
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
        for (int r = 0; r < f.what.rare; ++r) ink.box({x + 9.0f * static_cast<float>(r), mid - 6.0f}, {5.0f, 12.0f}, kCeramic, 1.0f);
        ink.alpha = before;
    }
}

void HudGear::draw(HudInk& ink) const {
    if (!m.alive) return;
    const vec2 corner = ink.size - vec2(kSideMargin, kTopMargin);
    const float strips = (kStrip + kStripGap) * static_cast<float>(m.others.size()), left = corner.x - kCardWide;
    const float top = corner.y - strips - kHead - kBody;
    card(ink, {left, top});
    for (size_t i = 0; i < m.others.size(); ++i) strip(ink, {left, top + kHead + kBody + kStripGap + (kStrip + kStripGap) * static_cast<float>(i)}, m.others[i]);
    const vec2 beside(left - kApart - kTilesWide, corner.y - kTile.y);
    if (m.gadgets) tiles(ink, beside);
    load(ink, {beside.x, (m.gadgets ? beside.y - 10.0f : corner.y) - 92.0f});
    const float line = doing(ink, {corner.x, top - 12.0f});
    list(ink, {corner.x, top - 12.0f - line});
}

} // namespace wl
