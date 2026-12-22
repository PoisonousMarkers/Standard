#include "RaidSea.h"
#include <algorithm>

namespace wl {

namespace {
// Between two rows of times, straight from one to the next; the last piece goes on after the end.
double mapped(double t, const std::array<double, 5>& from, const std::array<double, 5>& to) {
    size_t i = 1;
    while (i + 1 < from.size() && t >= from[i]) ++i;
    const double lasts = from[i] - from[i - 1];
    if (lasts <= 0.0) return to[i];
    return to[i - 1] + (t - from[i - 1]) / lasts * (to[i] - to[i - 1]);
}
} // namespace

RaidLength raidLengthOf(Difficulty d) {
    return d == Difficulty::Calm ? RaidLength::CalmWater : d == Difficulty::Spring ? RaidLength::SpringTide : RaidLength::FairTide;
}

RealTide::RealTide(const RaidTimes& t, Difficulty d) : m_chart(raidLengthOf(d)) {
    m_raid = {0.0, static_cast<double>(t.slackFrom), static_cast<double>(t.floodFrom), static_cast<double>(t.lastWaterFrom), static_cast<double>(t.length)};
    m_design = {0.0, static_cast<double>(m_chart.at(4.0f)), static_cast<double>(m_chart.at(13.0f)), static_cast<double>(m_chart.at(20.0f)), static_cast<double>(m_chart.length())}; // board 02
    // The same times but for rounding are the same times.
    for (size_t i = 0; i < m_raid.size(); ++i)
        if (std::abs(m_raid[i] - m_design[i]) < 0.01) m_design[i] = m_raid[i];
}

double RealTide::toChart(double seconds) const { return mapped(seconds, m_raid, m_design); }
double RealTide::toRaid(double chart) const { return mapped(chart, m_design, m_raid); }

float RealTide::height(double seconds) const { return m_chart.height(toChart(seconds)); }

double RealTide::reaches(float level, double from) const {
    // It comes up to a level only once in a raid, on the flood. Ground that is still under water at
    // the start of the ebb dries first and is reached then; what never dries counts from low water on.
    if (level > TideChart::kHigh) return wl::kNever;
    const auto dry = m_chart.dry(level);
    const double at = !dry ? m_design[2] : level >= TideChart::kHigh ? m_design[4] : static_cast<double>(dry->to);
    return std::max(from, toRaid(at));
}

TideClock RealTide::clock(double seconds) const {
    TideClock c(m_chart.raidLength());
    c.set(toChart(seconds));
    return c;
}

void floodGround(float water, sd::Navigation& nav, sd::Navigation& wideNav) {
    nav.setFloodLevel(floodLevelFor(water, std::max(kDroverHull, kPickerHull)));
    wideNav.setFloodLevel(floodLevelFor(water, kBulwarkHull));
}

} // namespace wl
