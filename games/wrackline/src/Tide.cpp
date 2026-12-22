#include "Tide.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>

namespace wl {

namespace {
// Board 02, in minutes of the 25 minute raid.
constexpr float kEbbEnds = 4.0f, kFloodStarts = 13.0f, kLastWater = 20.0f, kEnds = 25.0f;

struct Times {
    float ebb, turn, end; // minutes
};
// The design only gives the three lengths. PLACEHOLDER: every part is longer or shorter by the
// same share, so all sites keep their order and their share of the raid.
constexpr Times times(RaidLength l) {
    const float whole = l == RaidLength::CalmWater ? 32.0f : l == RaidLength::SpringTide ? 20.0f : kEnds;
    return {kEbbEnds * whole / kEnds, kFloodStarts * whole / kEnds, whole};
}

double ease(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}
float unease(float y) { return 0.5f - std::sin(std::asin(std::clamp(1.0f - 2.0f * y, -1.0f, 1.0f)) / 3.0f); }
} // namespace

const char* raidLengthName(RaidLength l) {
    switch (l) {
    case RaidLength::CalmWater: return "Calm Water";
    case RaidLength::FairTide: return "Fair Tide";
    case RaidLength::SpringTide: return "Spring Tide";
    }
    return "";
}

const char* tidePhaseName(TidePhase p) {
    switch (p) {
    case TidePhase::Ebb: return "Ebb";
    case TidePhase::Slack: return "Slack water";
    case TidePhase::Flood: return "Flood";
    case TidePhase::LastWater: return "Last water";
    }
    return "";
}

TideChart::TideChart(RaidLength length)
    : m_raid(length), m_ebb(60.0f * times(length).ebb), m_turn(60.0f * times(length).turn), m_end(60.0f * times(length).end) {}

float TideChart::height(double time) const {
    if (time < m_turn) return static_cast<float>(kStart + (kLow - kStart) * ease(time / m_ebb));
    return static_cast<float>(kLow + (kHigh - kLow) * ease((time - m_turn) / (m_end - m_turn)));
}

TidePhase TideChart::phase(double time) const {
    if (time < m_ebb) return TidePhase::Ebb;
    if (time < m_turn) return TidePhase::Slack;
    return time < at(kLastWater) ? TidePhase::Flood : TidePhase::LastWater;
}

std::optional<TideChart::Dry> TideChart::dry(float ground) const {
    if (ground < kLow) return std::nullopt;
    Dry d;
    if (ground < kStart) d.from = m_ebb * unease((ground - kStart) / (kLow - kStart));
    if (ground < kHigh) d.to = m_turn + (m_end - m_turn) * unease((ground - kLow) / (kHigh - kLow));
    return d;
}

float TideChart::untilFlooded(float ground, double time) const {
    const auto d = dry(ground);
    if (!d || time < d->from || time >= d->to) return 0.0f;
    return static_cast<float>(d->to - time);
}

float TideChart::untilDry(float ground, double time) const {
    const auto d = dry(ground);
    if (!d || time >= d->to) return kNever;
    return static_cast<float>(std::max(d->from - time, 0.0));
}

float TideChart::at(float minutes) const {
    if (minutes < kEbbEnds) return m_ebb * minutes / kEbbEnds;
    if (minutes < kFloodStarts) return m_ebb + (m_turn - m_ebb) * (minutes - kEbbEnds) / (kFloodStarts - kEbbEnds);
    return m_turn + (m_end - m_turn) * (minutes - kFloodStarts) / (kEnds - kFloodStarts);
}

nlohmann::ordered_json TideClock::save() const { return {{"raid", raidLengthName(m_chart.raidLength())}, {"time", m_time}}; }

bool TideClock::load(const nlohmann::ordered_json& data) {
    if (!data.is_object() || !data.contains("raid") || !data["raid"].is_string() || !data.contains("time") || !data["time"].is_number()) return false;
    const double time = data["time"].get<double>();
    if (!std::isfinite(time) || time < 0.0) return false;
    for (const RaidLength l : kRaidLengths)
        if (data["raid"].get<std::string>() == raidLengthName(l)) {
            m_chart = TideChart(l);
            m_time = time;
            return true;
        }
    return false;
}

} // namespace wl
