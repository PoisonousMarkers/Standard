#include "HudTide.h"
#include "HudWords.h"
#include "RaidLand.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

using namespace hud;

namespace {

constexpr float kLow = -9.0f, kHigh = 7.0f; // m, the scale on the board: as in tools/art/wrackline_ui/hud_top.py
constexpr float kScaleTop = 6.0f, kScaleHigh = 104.0f, kBoardHigh = 116.0f;

std::string tenths(float v) {
    char text[24];
    std::snprintf(text, sizeof(text), "%.1f m", std::abs(v) < 0.05f ? 0.0f : v);
    return text;
}

// The words of the radio and the chart ("Slack water") say little to who hears them for the first time. Here stands what it does.
const char* seaNow(Phase p) {
    switch (p) {
    case Phase::Ebb: return "Tide going out";
    case Phase::Slack: return "Low tide";
    case Phase::Flood: return "Tide rising";
    default: return "Sea coming in";
    }
}

} // namespace

void HudTide::set(State s, float dt) {
    m = std::move(s);
    m_water = m_set ? math::damp(m_water, m.water, 4.0f, dt) : m.water;
    m_ground = m_set ? math::damp(m_ground, m.ground, 7.0f, dt) : m.ground;
    m_set = true;
}

void HudTide::read(const Raid& raid, const RaidLand& land, const vec3& feet, float dt) {
    State s;
    s.curve = m.curve.empty() ? tideCurve(raid) : std::move(m.curve); // the same all raid long
    s.phase = seaNow(raid.phase());
    s.last = raid.phase() == Phase::LastWater;
    s.water = raid.water();
    s.ground = land.height(feet.x, feet.z);
    s.floods = raid.untilFlooded(s.ground);
    s.way = raid.phase() == Phase::Ebb ? -1 : raid.phase() == Phase::Slack ? 0 : 1;
    set(std::move(s), dt);
}

HudHazard::Here HudTide::here() const {
    if (m.floods <= 0.0) return {"The sea is " + tenths(std::max(m.water - m.ground, 0.0f)) + " deep here", "", true};
    if (m.floods >= kNever) return {"Stays dry here to the end", "", false};
    return {"Floods here in", clock(m.floods), m.floods < 60.0};
}

std::string HudTide::more() const {
    constexpr const char* kWays[] = {" and falling", "", " and rising"};
    const float under = m.ground - m.water;
    if (under <= 0.0f) return std::string("The water is ") + (m.way < 0 ? "falling" : m.way > 0 ? "rising" : "at its lowest");
    return "Water is " + (under < 10.0f ? tenths(under) : std::to_string(std::lround(under)) + " m") + " below you" + kWays[m.way + 1];
}

float HudTide::level(float share) const {
    if (m.curve.size() < 2) return 0.0f;
    const float f = math::saturate(share) * static_cast<float>(m.curve.size() - 1);
    const size_t i = std::min(static_cast<size_t>(f), m.curve.size() - 2);
    return math::lerp(m.curve[i], m.curve[i + 1], f - static_cast<float>(i));
}

void HudTide::course(HudInk& ink, const Window& w) const { run(ink, w, color::hex(0xb9d3d4, 1.0f), fade(kSea, 0.46f)); }

// The board as it stands on the quay, the sea in front of it, and you beside it on the same scale.
void HudTide::instrument(HudInk& ink, vec2 at, vec2 extent) const {
    if (const TextureRef t = art("hud/top_board.png")) ink.stretched(t, at, extent);
    else ink.box(at, extent, kCeramic);
    const float unit = extent.y / kBoardHigh;
    const auto y = [&](float metres) { return at.y + unit * (kScaleTop + kScaleHigh * (1.0f - math::saturate((metres - kLow) / (kHigh - kLow)))); };
    const float sea = y(m_water), foot = at.y + extent.y;
    if (foot - sea > 0.5f) ink.box({at.x, sea}, {extent.x, foot - sea}, vec4(0.17f, 0.34f, 0.37f, 0.72f));
    ink.crisp({at.x, sea - 1.0f}, {extent.x, 2.0f}, color::hex(0xcfe6e6, 1.0f));
    const float you = y(m_ground);
    ink.crisp({at.x, you - 1.0f}, {0.42f * extent.x, 2.0f}, kPlayer); // clear of the figures
    ink.wedge({at.x + extent.x - 3.0f, you}, -0.25f * kTurn, 20.0f, 11.0f, kInk);
    ink.wedge({at.x + extent.x + 1.0f, you}, -0.25f * kTurn, 14.0f, 7.5f, kPlayer);
}

} // namespace wl
