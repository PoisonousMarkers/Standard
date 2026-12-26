#include "HudBody.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace wl {

using namespace hud;

namespace {

constexpr float kBarWidth = 301.0f, kBarHeight = 6.0f;
const vec4 kArmour = color::hex(0xbae5f8, 1.0f);
const vec4 kShadow(0.02f, 0.04f, 0.06f, 0.65f);
constexpr float kFine = kLowHealth + 0.04f, kCritical = 0.25f; // low from kLowHealth (Hud.h) down; fine again a little over it, or it would flicker
constexpr float kQuiet = 6.0f;              // m: standing or creeping, nothing to say
constexpr float kLoud = 28.0f;              // m: a run, and more
constexpr float kBeat = 1.5f; // s, one slow beat at critical health

// Both tracks lose points on the hit. A short trail shows how much was taken.
void track(HudInk& ink, vec2 at, float height, float points, float afterHit, float maximum, vec4 light) {
    const float lit = kBarWidth * math::saturate(points / maximum);
    const float lost = kBarWidth * math::saturate(afterHit / maximum) - lit;
    ink.crisp(at + vec2(0, 2), {kBarWidth, height}, kShadow);
    ink.crisp(at, {kBarWidth, height}, fade(light, 0.22f));
    if (lost > 0.0f) ink.crisp(at + vec2(lit, 0), {lost, height}, fade(kRed, 0.85f));
    if (lit > 0.0f) ink.crisp(at, {lit, height}, light);
}

float value(HudInk& ink, vec2 at, float points, float size, vec4 colour) {
    const auto text = std::to_string(static_cast<int>(std::ceil(std::max(points, 0.0f))));
    ink.figures(text, at + vec2(0, 2), size, kShadow);
    return ink.figures(text, at, size, colour);
}

void shield(HudInk& ink, vec2 at, vec4 colour) {
    constexpr vec2 edge[] = {{0,-12}, {9,-8}, {9,0}, {8,4}, {5,8}, {0,11}, {-5,8}, {-8,4}, {-9,0}, {-9,-8}, {0,-12}};
    for (int pass = 0; pass < 2; ++pass) {
        const vec2 centre = at + vec2(0, pass == 0 ? 2 : 0);
        for (size_t i = 1; i < std::size(edge); ++i)
            ink.stroke(centre + edge[i - 1], centre + edge[i], pass == 0 ? kShadow : colour, 2.4f, 1.2f);
    }
}

} // namespace

void HudBody::start(const HudState& s) {
    *this = HudBody();
    m = s;
    m_health = m_ghost = s.health;
    m_vest = m_vestGhost = s.vest;
    m_isLow = s.health < kLowHealth * s.maxHealth;
    m_low = m_isLow ? 1.0f : 0.0f;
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

    if (otherVest) m_vestGhost = s.vest;
    if (vestLost > 0.0f) m_vestGhost = std::max(m_vestGhost, m_vest), m_vestWaits = 0.25f, m_vestKnock = std::max(m_vestKnock, 0.4f);
    m_vest = s.vest;
    m_vestWaits -= dt;
    if (m_vestWaits <= 0.0f) m_vestGhost = std::max(m_vestGhost - std::max(m_vestGhost - m_vest, 6.0f) * 6.0f * dt, m_vest);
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
    const vec2 bar(72.0f, ink.size.y - 67.0f);
    const float mid = bar.y - 42.0f;
    const vec4 red = glm::mix(kRed, vec4(1.0f, 0.80f, 0.74f, 1.0f), 0.45f * m_critical * (0.5f - 0.5f * std::cos(kTurn * m_beat)));
    const vec4 health = glm::mix(kWhite, red, m_low);
    const vec2 cross(bar.x + 14.0f, mid);
    const vec4 hit = glm::mix(health, kRed, m_knock);
    ink.crisp(cross - vec2(11, 1), {22, 6}, kShadow);
    ink.crisp(cross - vec2(3, 9), {6, 22}, kShadow);
    ink.crisp(cross - vec2(11, 3), {22, 6}, hit);
    ink.crisp(cross - vec2(3, 11), {6, 22}, hit);
    const float width = value(ink, {bar.x + 39.0f, mid}, m.health, 43.0f, health);
    track(ink, bar, kBarHeight, m_health, m_ghost, std::max(m.maxHealth, 1.0f), health);
    if (m.maxVest > 0.0f) {
        const vec2 centre(bar.x + 79.0f + width, mid + 4.0f);
        const vec4 tint = glm::mix(kArmour, kWhite, m_vestKnock);
        shield(ink, centre, tint);
        value(ink, centre + vec2(18, 0), m_vest, 26.0f, tint);
        track(ink, bar - vec2(0, 9), 2.5f, m_vest, m_vestGhost, m.maxVest, kArmour);
    }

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
        noise(ink, {bar.x + kBarWidth + 28.0f, mid + 4.0f});
    }
    ink.alpha = before;
}

void HudBody::noise(HudInk& ink, vec2 at) const {
    const vec4 light = m_noise >= kLoud ? kWhite : fade(kWhite, 0.82f);
    constexpr float heights[] = {6, 14, 22, 12, 6};
    for (int i = 0; i < 5; ++i) {
        const float h = heights[i];
        ink.crisp(at + vec2(5.0f * static_cast<float>(i), -0.5f * h), {3, h}, light);
    }
    ink.figures(metres(m_noise), at + vec2(31, 2), kSmall, kShadow);
    ink.figures(metres(m_noise), at + vec2(31, 0), kSmall, light);
}

} // namespace wl
