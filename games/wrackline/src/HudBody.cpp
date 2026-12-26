#include "HudBody.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace wl {

using namespace hud;

namespace {

constexpr float kBarWidth = 204.0f, kBarHeight = 12.0f;
constexpr float kPad = 16.0f, kRow = 58.0f, kNumbers = 34.0f;
constexpr float kFine = kLowHealth + 0.04f, kCritical = 0.25f; // low from kLowHealth (Hud.h) down; fine again a little over it, or it would flicker
constexpr float kQuiet = 6.0f;              // m: standing or creeping, nothing to say
constexpr float kLoud = 28.0f;              // m: a run, and more
constexpr float kPlatePoints = 25.0f, kBreaks = 0.55f;
constexpr float kSlabHigh = 27.0f, kLean = 9.0f; // a plate of the vest: its picture, and how far it leans

constexpr float kBeat = 1.5f; // s, one slow beat at critical health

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
    // Down at once, up as a needle climbs. What was lost stays red for a moment and then runs off.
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
    const vec2 at(kSideMargin, ink.size.y - kTopMargin - kRow);
    const float mid = at.y + 0.5f * kRow;
    // Reserve the same width as the numbers count down, including with a wider typeface.
    const float left = 40.0f + ink.figuresWidth("000", kNumbers, HudInk::Bold) + kPad;
    const float right = left + kBarWidth;
    const bool plates = vestPlates() > 0;
    const float above = plates ? kSlabHigh + 8.0f : 0.0f;
    const float heard = ease(2.0f * m_noiseSeen);
    const float extra = 40.0f + ink.figuresWidth("000 m", kText, HudInk::Bold);
    ink.box(at - vec2(0, above), {right + kPad + extra * heard, kRow + above}, fade(kGraphite, 0.82f), 5.0f);
    if (plates) vest(ink, at + vec2(left, -kSlabHigh), kBarWidth);

    const vec4 red = glm::mix(kRed, vec4(1.0f, 0.80f, 0.74f, 1.0f), 0.45f * m_critical * (0.5f - 0.5f * std::cos(kTurn * m_beat)));
    const vec4 health = glm::mix(kWhite, red, m_low);
    const vec2 cross(at.x + 23.0f, mid);
    const vec4 hit = glm::mix(health, kRed, m_knock);
    ink.crisp(cross - vec2(8, 2), {16, 4}, hit);
    ink.crisp(cross - vec2(2, 8), {4, 16}, hit);
    const std::string points = std::to_string(static_cast<int>(std::ceil(std::max(m.health, 0.0f))));
    ink.figures(points, {at.x + left - kPad, mid}, kNumbers, health, HudInk::Right, HudInk::Bold);

    const vec2 bar(at.x + left, mid - 0.5f * kBarHeight);
    const float most = std::max(m.maxHealth, 1.0f);
    const float lit = kBarWidth * math::saturate(m_health / most), lost = kBarWidth * math::saturate(m_ghost / most) - lit;
    ink.crisp(bar, {kBarWidth, kBarHeight}, glm::mix(kFaint, fade(kRed, 0.24f), m_low));
    if (lost > 0.0f) ink.crisp(bar + vec2(lit, 0), {lost, kBarHeight}, fade(kRed, 0.78f));
    if (lit > 0.0f) ink.crisp(bar, {lit, kBarHeight}, health);

    if (m_breath > 0.0f) {
        const vec2 breath = bar + vec2(0, kBarHeight + 6.0f);
        const float has = kBarWidth * math::saturate(m.stamina / std::max(m.maxStamina, 1.0f));
        ink.crisp(breath, {kBarWidth, 4}, fade(kBreath, 0.22f * m_breath));
        if (m.exhausted) {
            const float deep = 0.75f + 0.25f * std::sin(ink.time * 5.0f);
            for (float x = 0.0f; x < has; x += 8.0f)
                ink.crisp(breath + vec2(x, 0), {std::min(4.8f, has - x), 4}, fade(kBreath, deep * m_breath));
        } else if (has > 0.0f) ink.crisp(breath, {has, 4}, fade(kBreath, m_breath));
    }

    if (m_noiseSeen > 0.5f) {
        ink.alpha *= 2.0f * m_noiseSeen - 1.0f;
        noise(ink, {at.x + right + kPad, mid});
    }
    ink.alpha = before;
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

void HudBody::noise(HudInk& ink, vec2 at) const {
    const vec4 light = m_noise >= kLoud ? kWhite : kSoft;
    constexpr float heights[] = {6, 14, 22, 12, 6};
    for (int i = 0; i < 5; ++i) {
        const float h = heights[i];
        ink.crisp(at + vec2(5.0f * static_cast<float>(i), -0.5f * h), {3, h}, light);
    }
    ink.figures(metres(m_noise), at + vec2(31, 0), kText, light, HudInk::Left, HudInk::Bold);
}

} // namespace wl
