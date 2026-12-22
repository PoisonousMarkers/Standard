// The real tide in a raid: what a raid asks of it, and that raid.json and the water agree.
#include "RaidGround.h"
#include "RaidSea.h"
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace wl;

namespace {
constexpr std::array kAll{Difficulty::Calm, Difficulty::Fair, Difficulty::Spring};
} // namespace

TEST_CASE("raid sea: on the design's times it says what the stand-in says, at any level and any time") {
    const RaidRules rules;
    for (const Difficulty d : kAll) {
        const RaidTimes times = rules.timesFor(d);
        const StandInTide old(times, rules.tide);
        const RealTide sea(rules, d);
        const double end = static_cast<double>(times.length);
        CAPTURE(end);
        for (double t = -10.0; t < end + 60.0; t += 3.7) CHECK(std::abs(sea.height(t) - old.height(t)) < 0.002f);
        for (float level = -8.5f; level <= 7.51f; level += 0.25f)
            for (double from = 0.0; from < end + 60.0; from += 17.0) {
                CAPTURE(level);
                CAPTURE(from);
                const double a = sea.reaches(level, from), b = old.reaches(level, from);
                CHECK((a >= kNever) == (b >= kNever));
                // The very top is flat: a hair of height is a second there.
                if (a < kNever) CHECK(std::abs(a - b) < (level > 6.9f ? 4.0 : 0.2));
            }
        // Never dry at all: at low water at the latest it is over it again, as the stand-in has it.
        CHECK(sea.reaches(-9.5f, 0.0) == doctest::Approx(old.reaches(-9.5f, 0.0)));
        CHECK(sea.reaches(-9.5f, end - 5.0) == end - 5.0);
    }
}

TEST_CASE("raid sea: when it next comes up to a level") {
    const RaidRules rules;
    const RealTide sea(rules, Difficulty::Fair);
    // Dry now: when it floods.
    CHECK(sea.reaches(5.0f, 0.0) == doctest::Approx(22 * 60 + 21).epsilon(0.002));
    CHECK(sea.reaches(0.0f, 600.0) == doctest::Approx(19 * 60 + 30).epsilon(0.002));
    // Under water now, but it will dry: the time it comes back, not now.
    CHECK(sea.height(0.0) > 0.0f);
    CHECK(sea.reaches(0.0f, 0.0) == sea.reaches(0.0f, 600.0));
    CHECK(sea.reaches(-8.0f, 0.0) == doctest::Approx(14 * 60 + 50).epsilon(0.002));
    // Under water on the flood: at once. The bank: never.
    CHECK(sea.reaches(0.0f, 1300.0) == 1300.0);
    CHECK(sea.reaches(8.0f, 0.0) >= kNever);
    CHECK(sea.reaches(8.0f, 1499.0) >= kNever);
    // And the raid makes the same of it as with the stand-in.
    const StandInTide old(rules.times, rules.tide);
    const RaidMap map = RaidGround().map();
    StandInPack pack;
    Raid a(rules, Difficulty::Fair, sea, map, pack, 1), b(rules, Difficulty::Fair, old, map, pack, 1);
    while (!a.ended() && a.seconds() < 1490.0) {
        for (size_t i = 0; i < a.exits(); ++i) {
            CAPTURE(a.place(i).name);
            CAPTURE(a.seconds());
            const Raid::Window v = a.window(i), w = b.window(i);
            CHECK((v.from >= kNever) == (w.from >= kNever));
            if (v.from < kNever && w.from < kNever) CHECK(std::abs(v.from - w.from) + std::abs(v.to - w.to) < 0.2);
        }
        for (const RaidSite& s : RaidGround::sites()) {
            const double v = a.untilFlooded(s.height), w = b.untilFlooded(s.height);
            CHECK(std::abs(v - w) < 0.3);
        }
        for (int k = 0; k < 40; ++k) a.step({{0, 8, 20}}, 0.25f), b.step({{0, 8, 20}}, 0.25f);
    }
}

TEST_CASE("raid sea: the water keeps to the phases of raid.json, whatever is written there") {
    RaidRules rules;
    SUBCASE("a raid of 12 minutes") { rules.difficulties[1].minutes = 12.0f; }
    SUBCASE("a raid of 40 minutes") { rules.difficulties[1].minutes = 40.0f; }
    SUBCASE("a long slack and a short flood") {
        rules.times.slackFrom = 120.0f;
        rules.times.floodFrom = 1000.0f;
        rules.times.lastWaterFrom = 1300.0f;
    }
    for (const Difficulty d : kAll) {
        const RaidTimes t = rules.timesFor(d);
        const RealTide sea(rules, d);
        const double slack = static_cast<double>(t.slackFrom), flood = static_cast<double>(t.floodFrom), last = static_cast<double>(t.lastWaterFrom), end = static_cast<double>(t.length);
        CAPTURE(end);
        CHECK(sea.height(0.0) == doctest::Approx(TideChart::kStart));
        CHECK(sea.height(slack) == doctest::Approx(TideChart::kLow));
        CHECK(sea.height(flood) == doctest::Approx(TideChart::kLow));
        CHECK(sea.height(end) == doctest::Approx(TideChart::kHigh));
        CHECK(sea.height(slack * 0.9) > TideChart::kLow);
        CHECK(sea.height(flood + 0.05 * (end - flood)) > TideChart::kLow);
        // The machines' clock: the same water and the same phase.
        for (double s = 0.0; s < end; s += 7.3) {
            const TideClock c = sea.clock(s);
            CHECK(c.water() == sea.height(s));
            if (std::min({std::abs(s - slack), std::abs(s - flood), std::abs(s - last)}) < 0.01) continue;
            CHECK(c.phase() == (s < slack ? TidePhase::Ebb : s < flood ? TidePhase::Slack : s < last ? TidePhase::Flood : TidePhase::LastWater));
            CHECK(sea.toRaid(sea.toChart(s)) == doctest::Approx(s));
        }
        CHECK(sea.clock(end + 1.0).over());
        // It is there when it said it would be.
        for (float level = -8.5f; level < 7.0f; level += 0.5f) CHECK(sea.height(sea.reaches(level, 0.0)) == doctest::Approx(level).epsilon(0.005));
    }
}

TEST_CASE("raid sea: on the design's times the machines' clock is the raid's own") {
    for (const Difficulty d : kAll) {
        const RealTide sea(RaidRules{}, d);
        for (double t = 0.0; t < static_cast<double>(sea.chart().length()); t += 11.0) CHECK(sea.toChart(t) == doctest::Approx(t).epsilon(1.0e-6));
        CHECK(sea.chart().length() == doctest::Approx(RaidRules{}.timesFor(d).length));
    }
}
