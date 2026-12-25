#pragma once
// The sea of a raid: the tide clock's water (Tide.h) on the raid's own clock.
//
//   RealTide tide(rules, difficulty);
//   Raid raid(rules, difficulty, tide, ...);      // the raid reads the water from it
//   TideClock clock = tide.clock(raid.seconds()); // for the machines (TideRetreat.h): every step again,
//   clock = tide.clock(raid.seconds());           // instead of clock.step()
//   floodGround(tide.height(raid.seconds()), nav, wideNav); // every step too
//
// raid.json says when a raid's phases begin and how long it is, the chart has the design's times.
// Where they differ the chart is stretched phase by phase, so that both always change together.
// "Tide" in raid.json (Start, Low, High) is for StandInTide only: here the heights are the chart's.
#include "RaidParts.h"
#include "TideRetreat.h"

namespace wl {

RaidLength raidLengthOf(Difficulty d);

class RealTide : public RaidTide {
public:
    RealTide(const RaidRules& rules, Difficulty d) : RealTide(rules.timesFor(d), d) {}
    RealTide(const RaidTimes& times, Difficulty d);

    float height(double seconds) const override;
    double reaches(float level, double from) const override;

    // The tide clock at this second of the raid. Its own time, and what it says is left, are the
    // chart's seconds: the same as the raid's as long as raid.json has the design's times.
    TideClock clock(double seconds) const;
    const TideChart& chart() const { return m_chart; }
    double toChart(double seconds) const; // of the raid -> of the chart
    double toRaid(double chart) const;

private:
    TideChart m_chart;
    std::array<double, 5> m_raid{}, m_design{}; // when each phase begins, and the end
};

// Closes the ground that is too deep for the machines on both meshes: for the Drover, Picker and
// Locker on one and the Bulwark on the other. Every step; it costs nothing while no band changes.
void floodGround(float water, sd::Navigation& nav, sd::Navigation& wideNav);

} // namespace wl
