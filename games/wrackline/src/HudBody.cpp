#include "HudBody.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace wl {

using namespace hud;

namespace {

// The shell, units: eight sides, cut at 45 degrees. hud_body.py makes the pictures from the same measures.
constexpr float kReach = 76.0f, kLane = 53.5f, kLaneWide = 8.0f;
constexpr int kCells = 20;                   // of the track, 1 4 3 4 3 4 1 to a side: a quarter ends at a corner
constexpr float kCell = kLane / 4.1213203f, kTile = 24.0f, kGapWide = 1.7f;
constexpr float kBreathLane = 43.4f;
constexpr float kFine = kLowHealth + 0.04f, kCritical = 0.25f; // low from kLowHealth (Hud.h) down; fine again a little over it, or it would flicker
constexpr float kQuiet = 6.0f;              // m: standing or creeping, nothing to say
constexpr float kLoud = 28.0f;              // m: a run, and more
constexpr float kPlatePoints = 25.0f, kBreaks = 0.55f;
constexpr float kSlabHigh = 27.0f, kLean = 9.0f; // a plate of the vest: its picture, and how far it leans

constexpr float kConsoleWide = 296.0f, kInset = 84.0f; // the console starts behind the shell; its things lie right of that
constexpr float kBoot = 0.95f, kBeat = 1.5f; // s: until every cell is lit; one slow beat when there is little left

// The corners of the track, `away` from the middle, from its start in the lower left clockwise to its end.
std::array<vec2, 8> corners(float away) {
    const float half = 2.0f * kCell + (away - kLane) * 0.41421356f, foot = kCell * 0.70710678f + (away - kLane) * 0.29289322f;
    return {vec2(foot - away, half + foot), {-away, half}, {-away, -half}, {-half, -away}, {half, -away}, {away, -half}, {away, half}, {away - foot, half + foot}};
}
struct Stretch {
    vec2 a, b;
};
Stretch cell(int i) { // the middle line of one
    static constexpr int kMany[] = {1, 4, 3, 4, 3, 4, 1};
    const std::array<vec2, 8> c = corners(kLane);
    size_t s = 0;
    while (i >= kMany[s]) i -= kMany[s++];
    const vec2 step = (c[s + 1] - c[s]) / static_cast<float>(kMany[s]);
    return {c[s] + step * static_cast<float>(i), c[s] + step * static_cast<float>(i + 1)};
}

} // namespace

int HudBody::vestPlates() const { return m.maxVest <= 0.0f ? 0 : std::clamp(static_cast<int>(std::ceil(m.maxVest / kPlatePoints - 0.01f)), 1, static_cast<int>(m_gone.size())); }

void HudBody::start(const HudState& s) {
    *this = HudBody();
    m = s;
    m_health = m_ghost = s.health;
    m_vest = m_vestGhost = s.vest;
    m_isLow = s.health < kLowHealth * s.maxHealth;
    m_low = m_isLow ? 1.0f : 0.0f;
    m_gone.fill(-1.0f);
    for (int i = 0; i < vestPlates(); ++i)
        if (s.vest <= kPlatePoints * static_cast<float>(i)) m_gone[static_cast<size_t>(i)] = 100.0f; // it came broken
}

void HudBody::hurt(float damage, VestTook vest) {
    const float hard = math::saturate(0.45f + damage / 40.0f);
    if (vest != kVestAll) m_knock = std::max(m_knock, hard);
    if (vest != kVestNone) m_vestKnock = std::max(m_vestKnock, hard);
}

void HudBody::update(const HudState& s, float dt) {
    const bool otherVest = s.maxVest != m.maxVest;
    const float lost = m.health - s.health, vestLost = otherVest ? 0.0f : m.vest - s.vest;
    m = s;
    m_age += dt;
    // Down at once, up as a needle climbs. What was lost stays hatched for a moment and then runs off.
    if (lost > 0.0f) m_ghost = std::max(m_ghost, m_health);
    if (lost > 1.5f) m_ghostWaits = 0.35f, m_knock = std::max(m_knock, 0.4f); // not for what trickles away
    m_health = s.health < m_health ? s.health : math::damp(m_health, s.health, 7.0f, dt);
    if (std::abs(m_health - s.health) < 0.2f) m_health = s.health;
    m_ghostWaits -= dt;
    if (m_ghostWaits <= 0.0f) m_ghost = std::max(m_ghost - std::max(m_ghost - m_health, 8.0f) * 5.0f * dt, m_health);

    if (otherVest) {
        m_vest = m_vestGhost = s.vest;
        for (size_t i = 0; i < m_gone.size(); ++i) m_gone[i] = s.vest > kPlatePoints * static_cast<float>(i) ? -1.0f : 100.0f;
    }
    for (int i = 0; i < vestPlates(); ++i)
        if (const float had = m_vest / kPlatePoints - static_cast<float>(i); had > 0.0f) m_had[static_cast<size_t>(i)] = std::min(had, 1.0f);
    if (vestLost > 0.0f) m_vestGhost = std::max(m_vestGhost, m_vest), m_vestWaits = 0.25f, m_vestKnock = std::max(m_vestKnock, 0.4f);
    m_vest = s.vest;
    m_vestWaits -= dt;
    if (m_vestWaits <= 0.0f) m_vestGhost = std::max(m_vestGhost - std::max(m_vestGhost - m_vest, 6.0f) * 6.0f * dt, m_vest);
    for (int i = 0; i < vestPlates(); ++i) {
        float& gone = m_gone[static_cast<size_t>(i)];
        if (m_vest > kPlatePoints * static_cast<float>(i)) gone = -1.0f;
        else gone = gone < 0.0f ? 0.0f : gone + dt;
    }

    const float share = s.health / std::max(s.maxHealth, 1.0f);
    m_isLow = share < (m_isLow ? kFine : kLowHealth);
    m_low = math::saturate(m_low + (m_isLow ? dt / 0.12f : -dt / 0.30f));
    m_critical = math::saturate(m_critical + (share < kCritical && s.alive ? dt / 0.4f : -dt / 0.4f));
    m_beat = m_critical > 0.0f ? std::fmod(m_beat + dt / kBeat, 1.0f) : 0.0f;
    m_knock = std::max(m_knock - 3.2f * dt, 0.0f);
    m_vestKnock = std::max(m_vestKnock - 3.2f * dt, 0.0f);
    m_breath = math::saturate(m_breath + (s.stamina < s.maxStamina - 0.5f ? 8.0f : -1.8f) * dt);
    // Louder at once, quieter slowly.
    m_noise = s.noise > m_noise ? math::damp(m_noise, s.noise, 30.0f, dt) : math::damp(m_noise, s.noise, 5.0f, dt);
    m_noiseStill = s.noise > kQuiet ? 0.0f : m_noiseStill + dt; // still and quiet: it has nothing to say, and goes
    m_noiseSeen = math::saturate(m_noiseSeen + (m_noiseStill < 1.2f ? dt / 0.30f : -dt / 0.50f));
}

void HudBody::draw(HudInk& ink) const {
    const float before = ink.alpha;
    ink.alpha *= math::saturate(m_age / 0.22f);
    const vec2 centre(kSideMargin + kReach, ink.size.y - kTopMargin - kReach);
    const float foot = ink.size.y - kTopMargin - 6.0f;
    const bool plates = vestPlates() > 0;
    const float high = plates ? 100.0f : 58.0f;
    // The console comes out from behind the gauge.
    const float out = ease((m_age - 0.20f) / 0.32f);
    const vec2 at(centre.x, foot - high);
    const float wide = kInset + (kConsoleWide - kInset) * out;
    if (out > 0.0f) ink.plate(at, {wide, high});
    if (out > 0.92f) {
        const float then = std::exchange(ink.alpha, ink.alpha * math::saturate((m_age - 0.30f) / 0.15f));
        const float x = at.x + kInset, room = kConsoleWide - kInset - 14.0f;
        if (plates) vest(ink, {x, at.y + 13.0f}, room);
        const float y = foot - 29.0f;
        const bool busy = m.bandage < 1.0f || m.stim < 1.0f;
        aid(ink, {x, y}, "bandage", m.bandages, !busy && m.health < 0.65f * m.maxHealth, m.keys.bandage, m.bandage < 1.0f);
        if (m.stims >= 0) aid(ink, {x + 0.5f * (room + 8.0f), y}, "stim", m.stims, !busy && (m.exhausted || m.stamina < 0.35f * m.maxStamina), m.keys.stim, m.stim < 1.0f);
        ink.alpha = then;
    }
    if (m_noiseSeen > 0.0f) noise(ink, {at.x + kConsoleWide + 8.0f, foot - 58.0f});
    gauge(ink, centre);
    ink.alpha = before;
}

void HudBody::gauge(HudInk& ink, vec2 c) const {
    const float most = std::max(m.maxHealth, 1.0f);
    const float t = math::saturate(m_age / kBoot);
    const float share = math::saturate(m_health / most) * ease(t); // at the start the cells light up one after the other
    if (m_knock > 0.0f) c += vec2(1.6f * std::sin(m_age * 71.0f), 1.2f * std::cos(m_age * 83.0f)) * m_knock;

    ink.glow(c - vec2(kReach - 5.0f) + vec2(0.0f, 3.0f), vec2(2.0f * kReach - 10.0f), vec4(0.0f, 0.0f, 0.0f, 0.42f), 30.0f, 12.0f);
    if (const TextureRef shell = art("hud/body_shell.png")) ink.stretched(shell, c - vec2(kReach), vec2(2.0f * kReach));
    else ink.box(c - vec2(kReach), vec2(2.0f * kReach), kGraphite, 30.0f, 10.0f, kCeramic);

    // What you have: cells of 5 points. The last one is as long as what is left in it.
    const TextureRef cells = art("hud/body_cells.png");
    const auto part = [&](float from, float to, vec4 colour) { // of the track, in cells
        for (int i = std::max(static_cast<int>(from), 0); i < std::min(static_cast<int>(std::ceil(to)), kCells); ++i) {
            const float f = std::max(from - static_cast<float>(i), 0.0f), g = std::min(to - static_cast<float>(i), 1.0f);
            const Stretch b = cell(i);
            if (cells && f <= 0.0f && g >= 1.0f) {
                const vec2 at(static_cast<float>(i % 5), static_cast<float>(i / 5));
                ink.stretched(cells, c + 0.5f * (b.a + b.b) - vec2(0.5f * kTile), vec2(kTile), colour, at / vec2(5.0f, 4.0f), (at + 1.0f) / vec2(5.0f, 4.0f));
                continue;
            }
            const float edge = 0.5f * kGapWide / kCell, u = std::max(f, edge), v = std::min(g, 1.0f - edge);
            if (v - u > 0.02f) ink.stroke(c + glm::mix(b.a, b.b, u), c + glm::mix(b.a, b.b, v), colour, kLaneWide);
        }
    };
    const auto hatched = [&](float from, float to, vec4 colour) { // stands still while its ends move
        for (float at = (std::floor(from * 3.0f) + 1.0f) / 3.0f - 1.0f / 6.0f; at < to; at += 1.0f / 3.0f) {
            if (at < from + 0.05f) continue;
            const Stretch b = cell(std::min(static_cast<int>(at), kCells - 1));
            const vec2 d = (b.b - b.a) / kCell, out(d.y, -d.x), mid = c + glm::mix(b.a, b.b, at - std::floor(at));
            ink.stroke(mid - out * 0.5f * kLaneWide - d * 1.8f, mid + out * 0.5f * kLaneWide + d * 1.8f, colour, 1.7f);
        }
    };
    const float lit = share * static_cast<float>(kCells);
    // Low: what is left is red, and where the rest was too, only faintly. When there is very little it beats slowly, and always
    // up, to a lighter red: it is never weaker than at rest.
    const vec4 red = glm::mix(kRed, vec4(1.0f, 0.80f, 0.74f, 1.0f), 0.45f * m_critical * (0.5f - 0.5f * std::cos(kTurn * m_beat)));
    const vec4 alarm = glm::mix(vec4(1.0f), red, m_low);
    if (m_low > 0.0f) part(lit, static_cast<float>(kCells), fade(kRed, 0.15f * m_low));
    if (m_ghost > m_health + 0.2f && t >= 1.0f) part(lit, m_ghost / most * static_cast<float>(kCells), fade(kRed, m_ghostWaits > 0.0f ? 1.0f : 0.80f)); // just lost
    if (m.bandage < 1.0f && t >= 1.0f) {
        const float to = std::min((m_health + m.bandageGives) / most, 1.0f) * static_cast<float>(kCells), now = math::lerp(lit, to, math::saturate(m.bandage));
        part(lit, now, fade(kWhite, 0.34f));
        hatched(lit, to, fade(kWhite, 0.55f));
    }
    part(0.0f, lit, alarm);

    // Breath, on a track of its own inside the other, while you use it or get it back.
    if (m_breath > 0.0f) {
        const std::array<vec2, 8> p = corners(kBreathLane);
        float all = 0.0f;
        for (size_t i = 0; i < 7; ++i) all += glm::length(p[i + 1] - p[i]);
        const auto run = [&](float from, float to, vec4 colour) { // units along it
            float at = 0.0f;
            for (size_t i = 0; i < 7; ++i) {
                const float n = glm::length(p[i + 1] - p[i]), f = std::max(from - at, 1.1f), g = std::min(to - at, n - 1.1f);
                if (g > f) ink.stroke(c + glm::mix(p[i], p[i + 1], f / n), c + glm::mix(p[i], p[i + 1], g / n), colour, 3.6f);
                at += n;
            }
        };
        const float has = math::saturate(m.stamina / std::max(m.maxStamina, 1.0f)) * all;
        run(0.0f, all, fade(kBreath, 0.22f * m_breath));
        if (!m.exhausted) run(0.0f, has, fade(kBreath, m_breath));
        else { // out of breath: in pieces, and it breathes until there is enough again
            const float deep = 0.75f + 0.25f * std::sin(ink.time * 5.0f);
            for (float a = 0.0f; a < has; a += 8.0f) run(a, std::min(a + 4.8f, has), fade(kBreath, deep * m_breath));
        }
    }

    const std::string points = std::to_string(static_cast<int>(std::ceil(std::max(m.health, 0.0f))));
    ink.line(points, c - vec2(0.0f, 1.0f), 48.0f, glm::mix(kWhite, red, m_low), HudInk::Middle, HudInk::Bold);
}

// One plate for each 25 points. They lean, so what is left of one ends in a slanted line too.
void HudBody::vest(HudInk& ink, vec2 at, float wide) const {
    const int n = vestPlates();
    constexpr float kGap = 4.0f;
    const float pitch = std::min((wide - kLean + kGap) / static_cast<float>(n), 70.0f), room = pitch - kGap + kLean;
    const std::string size = room < 46.0f ? "hud/body_vest_short" : "hud/body_vest";
    const TextureRef plate = art(size + ".png"), bed = art(size + "_bed.png"), rim = art(size + "_rim.png"), flash = art(size + "_flash.png"), rest = art(size + "_gone.png"), crack = art(size + "_crack.png"), shards = art(size + "_shards.png");
    const auto slab = [&](const TextureRef& t, vec2 p, float from, float to, vec4 tint) { // shares of what it holds
        if (!t || to <= from) return;
        if (from <= 0.0f && to >= 1.0f) return ink.stretched(t, p, {room, kSlabHigh}, tint);
        const float rows = std::max(std::round(kSlabHigh * ink.k), 1.0f); // of pixels: each ends a little further left
        for (float i = 0.0f; i < rows; i += 1.0f) {
            const float foot = kLean * (1.0f - (i + 0.5f) / rows), body = room - kLean;
            const float a = from <= 0.0f ? 0.0f : foot + body * from, b = to >= 1.0f ? room : foot + body * to;
            ink.stretched(t, p + vec2(a, kSlabHigh * i / rows), {b - a, kSlabHigh / rows}, tint, {a / room, i / rows}, {b / room, (i + 1.0f) / rows});
        }
    };
    for (int i = 0; i < n; ++i) {
        const float under = kPlatePoints * static_cast<float>(i), holds = std::min(kPlatePoints, m.maxVest - under);
        const float has = math::saturate((m_vest - under) / holds), was = math::saturate((m_vestGhost - under) / holds);
        const float gone = m_gone[static_cast<size_t>(i)];
        const bool front = has > 0.0f && m_vest <= under + holds; // the one that takes the next hit
        const float in = ease((m_age - 0.32f - 0.08f * static_cast<float>(i)) / 0.22f); // set in one after the other
        if (in <= 0.0f) continue;
        const float before = std::exchange(ink.alpha, ink.alpha * in);
        vec2 p = glm::round((at + vec2(pitch * static_cast<float>(i) - 8.0f * (1.0f - in), 0.0f)) * ink.k) / ink.k;
        const vec2 e(room, kSlabHigh);
        slab(bed, p, 0.0f, 1.0f, vec4(1.0f));
        if (!bed) ink.box(p, e, vec4(0.0f, 0.0f, 0.0f, 0.5f), 2.0f, 1.0f, kFaint);
        const float knock = front && has < 1.0f ? m_vestKnock : 0.0f; // a whole one took nothing: the one before it broke
        if (knock > 0.0f) p.y += std::round(1.8f * knock * std::sin(m_age * 78.0f) * ink.k) / ink.k;
        const auto end = [&](float share, float thick, vec4 colour) { // the slanted line where it ends
            const float x = (room - kLean) * share;
            ink.stroke(p + vec2(x + kLean - 0.4f, 1.2f), p + vec2(x + 0.4f, kSlabHigh - 1.2f), colour, thick);
        };
        if (has > 0.0f) {
            const float left = std::max(has, 0.09f); // the last points of one can still be seen
            slab(plate, p, left, was, vec4(1.0f, 1.0f, 1.0f, 0.40f));
            slab(plate, p, 0.0f, left, vec4(1.0f));
            if (!plate) ink.box(p, {e.x * left, e.y}, kCeramic);
            slab(crack, p, 0.0f, left, vec4(1.0f, 1.0f, 1.0f, math::saturate((0.80f - has) / 0.30f)));
            if (has < 1.0f) {
                end(left, 1.8f, vec4(1.0f));
                slab(rim, p, 0.0f, 1.0f, fade(kWhite, 0.55f));
            }
            slab(flash, p, 0.0f, std::max(left, was), fade(kWhite, 0.95f * knock)); // it took the hit
        } else if (gone >= 0.0f && gone < kBreaks) { // it splits in three; the pieces jump off and drop
            const float u = gone / kBreaks;
            slab(rest, p, 0.0f, 1.0f, vec4(1.0f, 1.0f, 1.0f, u));
            struct Piece {
                float from, to, x, y, turn; // in the picture, sideways, up, and round
            };
            static constexpr Piece kPieces[] = {{0.0f, 0.48f, -3.5f, -3.0f, -0.34f}, {0.28f, 0.76f, 0.8f, -9.0f, 0.24f}, {0.54f, 1.0f, 4.5f, -4.5f, 0.42f}};
            for (size_t j = 0; j < 3; ++j) {
                const Piece& f = kPieces[j];
                if (j > 0 && 0.33f * static_cast<float>(j) > m_had[static_cast<size_t>(i)]) break; // that part had gone before
                const vec2 off(f.x * ease(u * 1.4f), f.y * std::sin(std::min(u * 1.6f, 1.0f) * math::kPi) * 0.9f + 15.0f * u * u);
                const vec2 mid = p + vec2(e.x * 0.5f * (f.from + f.to), 0.5f * e.y) + off;
                const float row = static_cast<float>(j) / 3.0f;
                if (shards) ink.l->imageTurned(shards.get(), mid * ink.k, vec2(e.x * (f.to - f.from), e.y) * ink.k, f.turn * u, vec4(1.0f, 1.0f, 1.0f, ink.alpha * (1.0f - u * u)), {f.from, row + 0.004f}, {f.to, row + 0.329f});
            }
            slab(flash, p, 0.0f, 1.0f, fade(kWhite, 0.9f * math::saturate(1.0f - gone / 0.16f)));
        } else {
            slab(rest, p, 0.0f, 1.0f, vec4(1.0f));
        }
        ink.alpha = before;
    }
}

// One of them, how many are left, and its key: bright once you could do with one.
void HudBody::aid(HudInk& ink, vec2 at, const char* item, int left, bool helps, const std::string& key, bool inHand) const {
    const float before = ink.alpha;
    helps = helps && left > 0 && m.alive;
    if (left == 0) ink.alpha *= 0.42f;
    ink.picture(pictureOf(item), at - vec2(6.0f, 21.0f), vec2(42.0f), vec4(1.0f, 1.0f, 1.0f, helps || inHand ? 1.0f : 0.82f));
    ink.figures(std::to_string(left), at + vec2(40.0f, 0.0f), 25.0f, helps || inHand ? kWhite : kSoft, HudInk::Left, HudInk::Bold);
    if (left > 0) {
        const float then = ink.alpha;
        if (inHand) ink.alpha *= 0.35f;
        const vec2 cap = at + vec2(63.0f, -13.0f);
        const bool hold = key.starts_with("Hold ");
        const std::string name = hold ? key.substr(5) : key;
        constexpr float kHigh = 27.0f;
        static constexpr std::array<const char*, 4> kCross = {"Up", "Right", "Down", "Left"};
        const auto arm = std::find(kCross.begin(), kCross.end(), name);
        const vec4 print = helps ? kInk : kSoft; // graphite while you don't need it, so the bright one is seen
        const float wide = arm != kCross.end() ? kHigh : std::max(ink.measure(name, 18.0f, HudInk::Bold).x + 13.0f, kHigh);
        ink.sliced("hud/key.png", 24.0f, 0.42f * kHigh / 30.0f, cap, {wide, kHigh}, helps ? vec4(1.0f) : vec4(0.33f, 0.36f, 0.38f, 1.0f), helps ? kCeramic : fade(kSoft, 0.3f));
        const vec2 middle = cap + vec2(0.5f * wide, 12.7f);
        if (arm == kCross.end()) ink.line(name, middle, 18.0f, print, HudInk::Middle, HudInk::Bold);
        else {
            ink.box(middle - vec2(2.9f), vec2(5.8f), fade(print, 0.34f));
            for (size_t i = 0; i < 4; ++i) { // the cross of a pad, with the arm to press
                const vec2 d = toward(static_cast<float>(i) * 0.25f * kTurn), to = glm::round(d);
                const bool lit = i == static_cast<size_t>(arm - kCross.begin());
                ink.box(middle + to * (lit ? 6.3f : 5.8f) - vec2(lit ? 3.4f : 2.9f), vec2(lit ? 6.8f : 5.8f), fade(print, lit ? 1.0f : 0.34f));
            }
        }
        if (hold) ink.box(cap - vec2(2.5f), {wide + 5.0f, kHigh + 5.0f}, vec4(0.0f), 7.0f, 1.6f, fade(kSoft, helps ? 0.9f : 0.5f)); // a rim: hold it
        ink.alpha = then;
    }
    ink.alpha = before;
}

// Your own noise: you, the waves that go out from you to both sides, and how far they carry.
void HudBody::noise(HudInk& ink, vec2 at) const {
    constexpr float kFar[] = {8.0f, 26.0f, 70.0f};
    const float seen = ease(m_noiseSeen), before = std::exchange(ink.alpha, ink.alpha * seen * ease((m_age - 0.6f) / 0.3f));
    // Loud: a run and more, or as far as a machine that already looks for you.
    const bool loud = m_noise >= kLoud || std::any_of(m.watchers.begin(), m.watchers.end(), [&](const HudState::Watcher& w) { return w.metres > 0.0f && w.metres <= m_noise; });
    const vec4 light = loud ? kWhite : kSoft;
    at.y += 6.0f * (1.0f - seen); // it sinks when you are still
    const vec2 e(146.0f, 58.0f);
    ink.plate(at, e);
    const vec2 you = at + vec2(39.0f, 0.0f);
    if (const TextureRef bust = art("hud/body_you.png")) ink.stretched(bust, you + vec2(-12.0f, 16.0f), vec2(24.0f), light);
    for (int i = 0; i < 3; ++i) {
        const float last = i == 0 ? 0.0f : kFar[i - 1], on = math::saturate((m_noise - last) / (kFar[i] - last));
        const float r = 15.0f + 6.0f * static_cast<float>(i), half = 3.0f + 3.2f * static_cast<float>(i), slant = 3.0f + 1.6f * static_cast<float>(i);
        const vec4 colour = on > 0.02f ? fade(light, 0.40f + 0.60f * on) : fade(kSoft, 0.20f);
        for (const float side : {-1.0f, 1.0f}) { // bent at 45 degrees, as everything here
            const vec2 a = you + vec2(side * r, 29.0f - half), b = you + vec2(side * r, 29.0f + half);
            ink.stroke(a, b, colour, 2.3f);
            ink.stroke(a + vec2(-0.6f * side, -0.8f), a + vec2(-side * slant, -slant - 0.4f), colour, 2.3f);
            ink.stroke(b + vec2(-0.6f * side, 0.8f), b + vec2(-side * slant, slant + 0.4f), colour, 2.3f);
        }
    }
    const float right = at.x + e.x - 12.0f;
    ink.line("NOISE", {right, at.y + 17.0f}, 17.0f, fade(kSoft, 0.85f), HudInk::Right, HudInk::Engraved);
    ink.figures(std::to_string(static_cast<int>(std::lround(m_noise))), {right - 20.0f, at.y + 38.5f}, 25.0f, light, HudInk::Right, HudInk::Bold);
    ink.line("m", {right, at.y + 40.0f}, 19.0f, fade(kSoft, 0.8f), HudInk::Right);
    ink.alpha = before;
}

} // namespace wl
