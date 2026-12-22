#pragma once
// The tide is the raid's clock: how high the water stands at any moment, and when a place goes
// under. Nothing here draws or knows the world, so anything can ask it.
//
//   TideClock tide(RaidLength::FairTide);
//   tide.step(dt);                       // in the fixed step, so it stands still when the game does
//   tide.water();                        // world height of the water now, metres
//   tide.chart().height(600);            // and ten minutes into the raid
//   tide.untilFlooded(-4);               // seconds until water covers ground at -4 m
//   tide.chart().at(20);                 // when board 02's "20:00" is in a raid of this length
//
// Heights are metres from Pumphouse Nine's ground, which is 0. Times are seconds of the raid.
#include <array>
#include <limits>
#include <nlohmann/json_fwd.hpp>
#include <optional>

namespace wl {


enum class RaidLength { CalmWater, FairTide, SpringTide }; // board 09: 32, 25 and 20 minutes
inline constexpr std::array kRaidLengths{RaidLength::CalmWater, RaidLength::FairTide, RaidLength::SpringTide};
const char* raidLengthName(RaidLength l);

enum class TidePhase { Ebb, Slack, Flood, LastWater }; // board 02
const char* tidePhaseName(TidePhase p);

struct TideSite {
    const char* name;
    float ground; // m
};
inline constexpr std::array<TideSite, 7> kTideSites{{{"Causeway", 5}, {"Marigold lightship", 3}, {"Pumphouse Nine", 0}, {"Settling Ponds", -2},
                                                     {"Cable Halls", -4}, {"Keelyard", -6}, {"Outfall", -8}}}; // board 04

// One raid's tide from start to end: down, low, and up again. Before it starts and after it is
// over the water stays where it was.
class TideChart {
public:
    static constexpr float kStart = 2.0f, kLow = -9.0f, kHigh = 7.0f; // m
    static constexpr float kNever = std::numeric_limits<float>::infinity(); // s

    explicit TideChart(RaidLength length = RaidLength::FairTide);
    RaidLength raidLength() const { return m_raid; }
    float length() const { return m_end; }
    float height(double time) const;
    TidePhase phase(double time) const;

    // When ground this high is above water. `to` is kNever where the raid ends first;
    // nullopt for ground the water never leaves.
    struct Dry {
        float from = 0.0f, to = kNever;
    };
    std::optional<Dry> dry(float ground) const;
    // Seconds from `time` until water covers ground this high: 0 when it does now.
    float untilFlooded(float ground, double time) const;
    // Seconds until the water is off it: 0 when it is dry, kNever when it won't be again.
    float untilDry(float ground, double time) const;

    // The design gives every time of a raid in minutes of the 25 minute one (skips stop at 20,
    // the last boat goes at 24.5). This is the same moment of this raid, in seconds.
    float at(float minutes) const;

private:
    RaidLength m_raid;
    float m_ebb, m_turn, m_end; // when the water is down, when it starts to rise, and the end
};

class TideClock {
public:
    explicit TideClock(RaidLength length = RaidLength::FairTide) : m_chart(length) {}

    void step(double dt) { m_time += dt; }
    void set(double time) { m_time = time; }
    double time() const { return m_time; }
    bool over() const { return m_time >= m_chart.length(); }

    const TideChart& chart() const { return m_chart; }
    float water() const { return m_chart.height(m_time); }
    TidePhase phase() const { return m_chart.phase(m_time); }
    float untilFlooded(float ground) const { return m_chart.untilFlooded(ground, m_time); }
    float untilDry(float ground) const { return m_chart.untilDry(ground, m_time); }

    // For a save in the middle of a raid. load() leaves the clock alone and says false when
    // the data is not a clock's.
    nlohmann::ordered_json save() const;
    bool load(const nlohmann::ordered_json& data);

private:
    TideChart m_chart;
    double m_time = 0.0; // a float would be seconds out by the end of a raid
};

} // namespace wl
