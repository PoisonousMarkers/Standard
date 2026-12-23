#include "HudBody.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace wl {

using namespace hud;

namespace {

// The gauge, units. The dial's picture (hud_body.py) has the groove, the bezel and the print; these agree with it.
constexpr float kRadius = 76.0f, kLane = 58.8f, kLaneWide = 7.0f;
constexpr float kMarks = 50.0f, kRing = 43.6f;
constexpr float kFrom = -0.375f * kTurn, kSpan = 0.75f * kTurn; // of the scale, clockwise from the top
constexpr float kLow = 0.35f, kFine = 0.40f, kCritical = 0.15f;
constexpr float kBandage = 40.0f; // points one gives, as HealthTuning::bandageHeals ships
constexpr float kPlatePoints = 25.0f, kBreaks = 0.55f;

constexpr float kConsoleWide = 296.0f, kInset = 86.0f; // the console starts behind the gauge; its things lie right of that
constexpr float kBoot = 0.95f;

float along(float share) { return kFrom + kSpan * math::saturate(share); }

// The pictures have no mips, so each comes in two sizes.
TextureRef piece(const HudInk& ink, const char* name) { return art("hud/" + std::string(name) + (ink.k < 0.9f ? "_s.png" : ".png")); }

} // namespace

int HudBody::vestPlates() const { return m.maxVest <= 0.0f ? 0 : std::clamp(static_cast<int>(std::ceil(m.maxVest / kPlatePoints - 0.01f)), 1, static_cast<int>(m_gone.size())); }

void HudBody::start(const HudState& s) {
    *this = HudBody();
    m = s;
    m_health = m_ghost = s.health;
    m_vest = m_vestGhost = s.vest;
    m_isLow = s.health < kLow * s.maxHealth;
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
    if (lost > 0.0f) m_ghost = std::max(m_ghost, m_health), m_ghostWaits = 0.35f, m_knock = std::max(m_knock, 0.4f);
    m_health = s.health < m_health ? s.health : math::damp(m_health, s.health, 7.0f, dt);
    if (std::abs(m_health - s.health) < 0.2f) m_health = s.health;
    m_ghostWaits -= dt;
    if (m_ghostWaits <= 0.0f) m_ghost = std::max(m_ghost - std::max(m_ghost - m_health, 8.0f) * 5.0f * dt, m_health);

    if (otherVest) {
        m_vest = m_vestGhost = s.vest;
        for (size_t i = 0; i < m_gone.size(); ++i) m_gone[i] = s.vest > kPlatePoints * static_cast<float>(i) ? -1.0f : 100.0f;
    }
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
    m_isLow = share < (m_isLow ? kFine : kLow);
    m_low = math::saturate(m_low + (m_isLow ? dt / 0.12f : -dt / 0.30f));
    m_critical = share < kCritical ? (m_critical >= 1.0e3f ? 0.0f : std::min(m_critical + dt, 999.0f)) : 1.0e3f;
    m_knock = std::max(m_knock - 3.2f * dt, 0.0f);
    m_vestKnock = std::max(m_vestKnock - 3.2f * dt, 0.0f);
    m_breath = math::saturate(m_breath + (s.stamina < s.maxStamina - 0.5f ? 8.0f : -1.8f) * dt);
    // Louder at once, quieter slowly.
    m_noise = s.noise > m_noise ? math::damp(m_noise, s.noise, 30.0f, dt) : math::damp(m_noise, s.noise, 5.0f, dt);
    m_noiseStill = s.noise > 1.5f ? 0.0f : m_noiseStill + dt;
    m_noiseSeen = math::saturate(m_noiseSeen + (m_noiseStill < 1.2f ? 7.0f : -2.0f) * dt);
}

void HudBody::draw(HudInk& ink) const {
    const float before = ink.alpha;
    ink.alpha *= math::saturate(m_age / 0.22f);
    const vec2 centre(kSideMargin + kRadius, ink.size.y - kTopMargin - kRadius);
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
        aid(ink, {x, y}, "bandage", m.bandages, !busy && m.health < 0.65f * m.maxHealth, "H", m.bandage < 1.0f);
        if (m.stims >= 0) aid(ink, {x + 0.5f * (room + 8.0f), y}, "stim", m.stims, !busy && (m.exhausted || m.stamina < 0.35f * m.maxStamina), "J", m.stim < 1.0f);
        ink.alpha = then;
    }
    if (m_noiseSeen > 0.0f) heard(ink, {at.x + kConsoleWide + 8.0f, foot - 58.0f});
    gauge(ink, centre);
    ink.alpha = before;
}

void HudBody::gauge(HudInk& ink, vec2 c) const {
    const float most = std::max(m.maxHealth, 1.0f);
    // At the start the scale runs up, a little past where it belongs, as a needle does when the valve opens.
    const float t = math::saturate(m_age / kBoot), rise = t >= 1.0f ? 1.0f : 1.0f - std::exp(-4.2f * t) * std::cos(4.6f * t);
    const float share = math::saturate(m_health / most * rise);
    if (m_knock > 0.0f) c += vec2(1.6f * std::sin(m_age * 71.0f), 1.2f * std::cos(m_age * 83.0f)) * m_knock;

    ink.glow(c - vec2(kRadius - 3.0f) + vec2(0.0f, 3.0f), vec2(2.0f * kRadius - 6.0f), vec4(0.0f, 0.0f, 0.0f, 0.42f), kRadius - 3.0f, 12.0f);
    if (const TextureRef dial = piece(ink, "body_gauge")) {
        ink.stretched(dial, c - vec2(kRadius), vec2(2.0f * kRadius));
    } else {
        ink.arc(c, kRadius - 5.0f, 0.0f, kTurn, kCeramic, 10.0f);
        ink.box(c - vec2(66.0f), vec2(132.0f), kGraphite, 66.0f);
    }

    // The scale: 5 points from one mark to the next, broad ones at each quarter. Two widths, hardly two lengths.
    const float lit = t * 1.5f;
    for (int i = 0; i <= 20; ++i) {
        const float at = static_cast<float>(i) / 20.0f, a = along(at);
        const bool broad = i % 5 == 0, has = at <= share + 0.001f;
        const float seen = math::saturate((lit - at) * 8.0f);
        if (seen <= 0.0f) break;
        const vec2 d = toward(a);
        ink.stroke(c + d * (broad ? kMarks - 3.4f : kMarks - 2.6f), c + d * (kMarks + 2.6f), fade(kWhite, (has ? (broad ? 0.95f : 0.66f) : broad ? 0.42f : 0.24f) * seen), broad ? 3.2f : 1.1f);
    }

    // What you have: a pale band. What you just lost is hatched, and so is what the bandage in your hand will give.
    const float end = along(share);
    if (share > 0.001f) ink.arc(c, kLane, kFrom, end, kWhite, kLaneWide);
    for (int i = 1; i < 4; ++i) // the quarters cut the band
        if (const float a = along(0.25f * static_cast<float>(i)); a < end - 0.02f) ink.stroke(c + toward(a) * (kLane - 3.7f), c + toward(a) * (kLane + 3.7f), kGraphite, 1.6f);
    const auto hatched = [&](float from, float to, vec4 colour) {
        constexpr float kStep = 0.066f;
        for (float a = kFrom + std::ceil((from - kFrom) / kStep) * kStep; a < to; a += kStep) // they stand still while the end moves
            ink.stroke(c + toward(a - 0.022f) * (kLane - 0.5f * kLaneWide), c + toward(a + 0.022f) * (kLane + 0.5f * kLaneWide), colour, 1.7f);
    };
    if (m_ghost > m_health + 0.2f && t >= 1.0f) {
        const float to = along(m_ghost / most);
        ink.arc(c, kLane, end, to, fade(kWhite, 0.20f), kLaneWide);
        hatched(end + 0.03f, to, fade(kWhite, 0.80f));
    }
    if (m.bandage < 1.0f) {
        const float to = along((m_health + kBandage) / most), now = math::lerp(end, to, math::saturate(m.bandage));
        ink.arc(c, kLane, end, to, fade(kWhite, 0.10f), kLaneWide);
        ink.arc(c, kLane, end, now, fade(kWhite, 0.24f), kLaneWide);
        hatched(end + 0.03f, to, fade(kWhite, 0.50f));
        ink.stroke(c + toward(to) * (kLane - 5.0f), c + toward(to) * (kLane + 5.0f), fade(kWhite, 0.8f), 1.6f);
    }
    // The needle: only its end shows, over band and marks, with a dark edge so it stands out from both.
    {
        const vec2 d = toward(end), from = c + d * (kMarks - 4.6f), to = c + d * (kLane + 5.4f);
        ink.stroke(from - d, to + d, fade(kGraphite, 0.9f), 6.4f, 2.0f);
        ink.stroke(from, to, vec4(1.0f), 3.2f, 1.0f);
        ink.stroke(to - d * 5.0f, to, vec4(1.0f), 4.4f, 1.0f);
    }

    // Breath, on a ring of its own, while you use it or get it back.
    if (m_breath > 0.0f) {
        const float has = math::saturate(m.stamina / std::max(m.maxStamina, 1.0f)), stop = along(has);
        ink.arc(c, kRing, kFrom, kFrom + kSpan, fade(kBreath, 0.22f * m_breath), 4.6f);
        if (!m.exhausted) {
            if (has > 0.004f) ink.arc(c, kRing, kFrom, stop, fade(kBreath, m_breath), 4.6f);
        } else { // out of breath: in pieces, and it breathes until there is enough again
            const float deep = 0.75f + 0.25f * std::sin(ink.time * 5.0f);
            for (float a = kFrom; a < stop; a += 0.20f) ink.arc(c, kRing, a, std::min(a + 0.12f, stop), fade(kBreath, deep * m_breath), 4.6f);
        }
    }

    // The number. When it is low the plate behind it turns pale and the figures dark.
    const int points = static_cast<int>(std::ceil(std::max(t < 1.0f ? share * most : m.health, 0.0f)));
    const vec2 middle = c - vec2(0.0f, 1.0f);
    if (m_low > 0.0f) {
        const float seen = m_low * (m_critical < 999.0f ? 0.72f + 0.28f * HudInk::pulses(m_critical) : 1.0f);
        const float r = 33.0f + 2.0f * m_low;
        if (const TextureRef pale = piece(ink, "body_low")) ink.stretched(pale, middle - vec2(r), vec2(2.0f * r), vec4(1.0f, 1.0f, 1.0f, seen));
        else ink.box(middle - vec2(r), vec2(2.0f * r), fade(kCeramic, seen), r);
        if (m_critical < 3.0f) { // and a ring runs out from it with every beat
            const float u = m_critical - std::floor(m_critical);
            ink.arc(middle, r + 1.0f + 9.0f * ease(u), 0.0f, kTurn, fade(kCeramic, 0.7f * (1.0f - u) * (1.0f - u)), 2.2f);
        }
        ink.line(std::to_string(points), middle, 44.0f, seen > 0.5f ? kInk : kWhite, HudInk::Middle, HudInk::Bold);
    } else {
        ink.line(std::to_string(points), middle, 44.0f, kWhite, HudInk::Middle, HudInk::Bold);
    }
    ink.picture(sign("health"), c + vec2(-7.0f, 36.0f), vec2(14.0f), fade(kSoft, 0.75f));
    if (const TextureRef glass = piece(ink, "body_glass")) ink.stretched(glass, c - vec2(66.0f), vec2(132.0f));
}

void HudBody::vest(HudInk& ink, vec2 at, float wide) const {
    const int n = vestPlates();
    constexpr float kGapWide = 5.0f, kHigh = 27.0f;
    const float room = std::min((wide - kGapWide * static_cast<float>(n - 1)) / static_cast<float>(n), 63.0f);
    const TextureRef plate = piece(ink, "body_vest"), bed = piece(ink, "body_vest_bed"), crack = piece(ink, "body_vest_crack");
    for (int i = 0; i < n; ++i) {
        const float holds = std::min(kPlatePoints, m.maxVest - kPlatePoints * static_cast<float>(i));
        const float under = kPlatePoints * static_cast<float>(i);
        const float has = math::saturate((m_vest - under) / holds), was = math::saturate((m_vestGhost - under) / holds);
        const float gone = m_gone[static_cast<size_t>(i)];
        const bool front = has > 0.0f && m_vest <= under + holds; // the one that takes the next hit
        const float in = ease((m_age - 0.32f - 0.08f * static_cast<float>(i)) / 0.22f); // set in one after the other
        if (in <= 0.0f) continue;
        const float before = std::exchange(ink.alpha, ink.alpha * in);
        vec2 p = at + vec2((room + kGapWide) * static_cast<float>(i), -6.0f * (1.0f - in));
        const vec2 e(room, kHigh);
        ink.stretched(bed, p, e);
        if (!bed) ink.box(p, e, vec4(0.0f, 0.0f, 0.0f, 0.5f), 2.0f, 1.0f, kFaint);
        const float knock = front ? m_vestKnock : 0.0f;
        if (knock > 0.0f) p.y += 1.8f * knock * std::sin(m_age * 78.0f);
        const auto part = [&](float from, float to, vec4 tint) {
            if (to <= from) return;
            if (plate) ink.stretched(plate, p + vec2(e.x * from, 0.0f), {e.x * (to - from), e.y}, tint, {from, 0.0f}, {to, 1.0f});
            else ink.box(p + vec2(e.x * from, 0.0f), {e.x * (to - from), e.y}, kCeramic * tint);
        };
        if (has > 0.0f) {
            part(has, was, vec4(1.0f, 1.0f, 1.0f, 0.40f));
            part(0.0f, has, vec4(1.0f));
            if (has < 1.0f) ink.crisp(p + vec2(e.x * has - 1.0f, 1.0f), {1.6f, e.y - 2.0f}, vec4(1.0f));
            if (has < 0.75f && crack) ink.stretched(crack, p, {e.x * has, e.y}, vec4(1.0f, 1.0f, 1.0f, math::saturate((0.75f - has) / 0.35f)), vec2(0.0f), {has, 1.0f});
            if (knock > 0.0f) ink.box(p, {e.x * has, e.y}, vec4(1.0f, 1.0f, 1.0f, 0.75f * knock * knock), 3.0f);
        } else if (gone >= 0.0f && gone < kBreaks) { // it splits in three; the pieces jump off and drop
            const float u = gone / kBreaks, light = math::saturate(1.0f - gone / 0.09f);
            struct Piece {
                float from, to, x, y, turn;
            };
            for (const Piece& f : {Piece{0.0f, 0.38f, -2.5f, -3.0f, -0.30f}, Piece{0.38f, 0.66f, 0.8f, -8.0f, 0.20f}, Piece{0.66f, 1.0f, 3.5f, -4.0f, 0.38f}}) {
                const vec2 off(f.x * ease(u * 1.4f), f.y * std::sin(std::min(u * 1.6f, 1.0f) * math::kPi) * 0.9f + 15.0f * u * u);
                const vec2 mid = p + vec2(e.x * 0.5f * (f.from + f.to), 0.5f * e.y) + off;
                const vec2 size(e.x * (f.to - f.from), e.y);
                if (plate) ink.l->imageTurned(plate.get(), mid * ink.k, size * ink.k, f.turn * u, vec4(1.0f, 1.0f, 1.0f, ink.alpha * (1.0f - u) * (1.0f + u * (1.0f - u))), {f.from, 0.0f}, {f.to, 1.0f});
                if (crack) ink.l->imageTurned(crack.get(), mid * ink.k, size * ink.k, f.turn * u, vec4(1.0f, 1.0f, 1.0f, ink.alpha * (1.0f - u) * (1.0f + u * (1.0f - u))), {f.from, 0.0f}, {f.to, 1.0f});
            }
            if (light > 0.0f) ink.box(p, e, vec4(1.0f, 1.0f, 1.0f, light), 3.0f);
        }
        ink.alpha = before;
    }
}

// One of them, how many are left, and its key: bright once you could do with one.
void HudBody::aid(HudInk& ink, vec2 at, const char* item, int left, bool helps, const char* key, bool inHand) const {
    const float before = ink.alpha;
    helps = helps && left > 0 && m.alive;
    if (left == 0) ink.alpha *= 0.42f;
    ink.picture(pictureOf(item), at - vec2(6.0f, 21.0f), vec2(42.0f), vec4(1.0f, 1.0f, 1.0f, helps || inHand ? 1.0f : 0.82f));
    ink.figures(std::to_string(left), at + vec2(40.0f, 0.0f), 25.0f, helps || inHand ? kWhite : kSoft, HudInk::Left, HudInk::Bold);
    if (left > 0) {
        const float then = ink.alpha;
        if (inHand) ink.alpha *= 0.35f;
        const vec2 cap = at + vec2(63.0f, -13.0f);
        if (helps) ink.key(key, cap, 27.0f);
        else { // only its outline, so the bright one is seen
            ink.box(cap + vec2(1.0f), vec2(25.0f), vec4(0.0f, 0.0f, 0.0f, 0.25f), 5.0f, 1.3f, fade(kSoft, 0.50f));
            ink.line(key, cap + vec2(13.5f, 13.0f), 18.0f, fade(kSoft, 0.85f), HudInk::Middle, HudInk::Bold);
        }
        ink.alpha = then;
    }
    ink.alpha = before;
}

// How far away you can be heard: arcs that open up from where you are, each for so many metres.
void HudBody::heard(HudInk& ink, vec2 at) const {
    constexpr float kReach[] = {6.0f, 15.0f, 30.0f, 60.0f, 120.0f};
    const float before = std::exchange(ink.alpha, ink.alpha * m_noiseSeen * ease((m_age - 0.6f) / 0.3f));
    const bool loud = m_noise >= 28.0f;
    const vec2 e(134.0f, 58.0f); // room for three figures
    ink.plate(at, e);
    const vec2 from = at + vec2(16.0f, 29.0f);
    ink.box(from - vec2(3.0f), vec2(6.0f), loud ? kWhite : kSoft, 3.0f);
    for (int i = 0; i < 5; ++i) {
        const float last = i == 0 ? 0.0f : kReach[i - 1], on = math::saturate((m_noise - last) / (kReach[i] - last));
        const float r = 9.0f + 6.2f * static_cast<float>(i);
        ink.arc(from, r, 0.25f * kTurn - 0.68f, 0.25f * kTurn + 0.68f, fade(kSoft, 0.22f), 2.4f);
        if (on > 0.02f) ink.arc(from, r, 0.25f * kTurn - 0.68f, 0.25f * kTurn + 0.68f, fade(loud ? kWhite : kSoft, 0.25f + 0.75f * on), 2.8f);
    }
    ink.figures(std::to_string(static_cast<int>(std::lround(m_noise))), at + vec2(e.x - 33.0f, 28.0f), 24.0f, loud ? kWhite : kSoft, HudInk::Right, HudInk::Bold);
    ink.line("m", at + vec2(e.x - 28.0f, 29.5f), 19.0f, fade(kSoft, 0.8f));
    ink.alpha = before;
}

} // namespace wl
