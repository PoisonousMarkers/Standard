#pragma once
// The orchard calendar (GDD board 03a): 8 days a season, 4 seasons a year, 3 years. A day
// is about 8 minutes of play in five phases. Time pauses while the almanac or a letter is
// open; sleeping ends the day.
#include <array>
#include <string_view>

namespace ho {

enum class Season { Spring, Summer, Autumn, Winter };
enum class Phase { Dawn, Morning, Afternoon, Evening, Night };

constexpr int kDaysPerSeason = 8;
constexpr int kSeasonsPerYear = 4;
constexpr int kDaysPerYear = kDaysPerSeason * kSeasonsPerYear;
constexpr int kYears = 3;
constexpr int kTotalDays = kDaysPerYear * kYears;

// Real seconds per phase: dawn 1 min, morning 2.5, afternoon 2.5, evening 1.5, night 0.5.
constexpr std::array<float, 5> kPhaseSeconds{60.0f, 150.0f, 150.0f, 90.0f, 30.0f};
constexpr float kDaySeconds = 480.0f;
// The clock face the HUD shows for the start of each phase (hours), and midnight.
constexpr std::array<float, 6> kPhaseClock{5.0f, 7.0f, 12.0f, 17.0f, 21.0f, 24.0f};

struct Calendar {
    int day = 0;          // 0 .. kTotalDays-1: day 0 is the first morning of spring, year 1
    float seconds = 0.0f; // real seconds into the day, 0 .. kDaySeconds

    Season season() const { return static_cast<Season>((day / kDaysPerSeason) % kSeasonsPerYear); }
    int dayOfSeason() const { return day % kDaysPerSeason + 1; } // 1..8
    int year() const { return day / kDaysPerYear + 1; }          // 1..3
    Phase phase() const {
        float t = seconds;
        for (int i = 0; i < 5; ++i) {
            if (t < kPhaseSeconds[static_cast<size_t>(i)]) return static_cast<Phase>(i);
            t -= kPhaseSeconds[static_cast<size_t>(i)];
        }
        return Phase::Night;
    }
    // 0..1 through the current phase.
    float phaseFraction() const {
        float t = seconds;
        for (size_t i = 0; i < 5; ++i) {
            if (t < kPhaseSeconds[i]) return t / kPhaseSeconds[i];
            t -= kPhaseSeconds[i];
        }
        return 1.0f;
    }
    // Hours on the clock face, 5.0 (dawn) .. 24.0 (midnight).
    float clockHours() const {
        const auto p = static_cast<size_t>(phase());
        return kPhaseClock[p] + (kPhaseClock[p + 1] - kPhaseClock[p]) * phaseFraction();
    }
    bool midnight() const { return seconds >= kDaySeconds; }
    // The cart lever and the bed work from evening.
    bool evening() const { return phase() >= Phase::Evening; }
};

inline std::string_view seasonName(Season s) {
    constexpr std::array<std::string_view, 4> names{"Spring", "Summer", "Autumn", "Winter"};
    return names[static_cast<size_t>(s)];
}

inline std::string_view phaseName(Phase p) {
    constexpr std::array<std::string_view, 5> names{"Dawn", "Morning", "Afternoon", "Evening", "Night"};
    return names[static_cast<size_t>(p)];
}

} // namespace ho
