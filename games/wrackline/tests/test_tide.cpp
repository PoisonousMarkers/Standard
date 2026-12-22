// The tide clock against the design document's boards 02, 04 and 09.
#include "Tide.h"
#include <cmath>
#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <string>

using namespace wl;

namespace {
int mmss(int minutes, int seconds) { return minutes * 60 + seconds; }
} // namespace

TEST_CASE("tide: every site dries and floods when the design says") {
    struct Row { const char* site; float ground; int from, to; };
    const Row board[] = {{"Causeway", 5, 0, mmss(22, 21)},          {"Marigold lightship", 3, 0, mmss(21, 5)},
                         {"Pumphouse Nine", 0, mmss(1, 5), mmss(19, 30)}, {"Settling Ponds", -2, mmss(1, 38), mmss(18, 30)},
                         {"Cable Halls", -4, mmss(2, 7), mmss(17, 28)},   {"Keelyard", -6, mmss(2, 38), mmss(16, 19)},
                         {"Outfall", -8, mmss(3, 15), mmss(14, 50)}};
    const TideChart chart;
    REQUIRE(kTideSites.size() == std::size(board));
    for (size_t i = 0; i < std::size(board); ++i) {
        CAPTURE(board[i].site);
        CHECK(std::string(kTideSites[i].name) == board[i].site);
        CHECK(kTideSites[i].ground == board[i].ground);
        const auto dry = chart.dry(board[i].ground);
        REQUIRE(dry);
        CHECK(std::lround(dry->from) == board[i].from);
        CHECK(std::lround(dry->to) == board[i].to);
        // The curve and its inverse agree.
        CHECK(chart.height(dry->to) == doctest::Approx(board[i].ground).epsilon(0.001));
        if (dry->from > 0.0f) CHECK(chart.height(dry->from) == doctest::Approx(board[i].ground).epsilon(0.001));
    }
}

TEST_CASE("tide: the boats' times on board 02 have 2 m of water at Keelyard, Cable Halls and Pumphouse Nine") {
    const TideChart chart;
    CHECK(chart.height(mmss(17, 30)) - -6.0f == doctest::Approx(2.0f).epsilon(0.05));
    CHECK(chart.height(mmss(18, 30)) - -4.0f == doctest::Approx(2.0f).epsilon(0.05));
    CHECK(chart.height(mmss(20, 30)) - 0.0f == doctest::Approx(2.0f).epsilon(0.05));
}

TEST_CASE("tide: down, low, up, and still outside the raid") {
    const TideChart chart;
    CHECK(chart.height(-5) == 2.0f);
    CHECK(chart.height(0) == 2.0f);
    for (int s = 240; s <= 780; s += 60) CHECK(chart.height(s) == -9.0f);
    CHECK(chart.height(1500) == 7.0f);
    CHECK(chart.height(9999) == 7.0f);
    for (int s = 1; s <= 1500; ++s) {
        const float step = chart.height(s) - chart.height(s - 1);
        if (s <= 240) CHECK(step <= 0.0f);
        else CHECK(step >= 0.0f);
        CHECK(std::abs(step) < 0.08f); // m/s: never a jump
    }
    CHECK(chart.phase(0) == TidePhase::Ebb);
    CHECK(chart.phase(mmss(4, 0)) == TidePhase::Slack);
    CHECK(chart.phase(mmss(13, 0)) == TidePhase::Flood);
    CHECK(chart.phase(mmss(20, 0)) == TidePhase::LastWater);
}

TEST_CASE("tide: how long a place has left") {
    const TideChart chart;
    CHECK(chart.untilFlooded(-4, mmss(10, 0)) == doctest::Approx(mmss(7, 28)).epsilon(0.001));
    CHECK(chart.untilFlooded(-4, mmss(1, 0)) == 0.0f); // not out of the water yet
    CHECK(chart.untilFlooded(-4, mmss(18, 0)) == 0.0f);
    CHECK(chart.untilDry(-4, mmss(1, 0)) == doctest::Approx(67.3).epsilon(0.01));
    CHECK(chart.untilDry(-4, mmss(10, 0)) == 0.0f);
    CHECK(chart.untilDry(-4, mmss(18, 0)) == TideChart::kNever);
    CHECK(chart.untilFlooded(8, 0) == TideChart::kNever); // above high water
    CHECK(chart.untilFlooded(-10, 600) == 0.0f);
    CHECK_FALSE(chart.dry(-10));
}

TEST_CASE("tide: the three raid lengths") {
    CHECK(TideChart(RaidLength::CalmWater).length() == 32 * 60);
    CHECK(TideChart(RaidLength::FairTide).length() == 25 * 60);
    CHECK(TideChart(RaidLength::SpringTide).length() == 20 * 60);
    const TideChart fair;
    for (const RaidLength l : kRaidLengths) {
        CAPTURE(raidLengthName(l));
        const TideChart chart(l);
        for (float m = 0; m <= 25; m += 0.5f) {
            CAPTURE(m);
            CHECK(chart.height(chart.at(m)) == doctest::Approx(fair.height(60 * m)).epsilon(0.001));
        }
        CHECK(chart.at(25) == chart.length());
        float before = chart.length();
        for (const TideSite& s : kTideSites) { // the deepest goes first
            const auto dry = chart.dry(s.ground);
            REQUIRE(dry);
            CHECK(dry->to < before);
            before = dry->to;
        }
    }
}

TEST_CASE("tide: the clock keeps time over a whole raid and stands still when it is not stepped") {
    TideClock tide;
    for (int i = 0; i < 25 * 60 * 60; ++i) tide.step(1.0f / 60.0f);
    CHECK(tide.time() == doctest::Approx(1500.0).epsilon(1e-6)); // a millisecond or so
    TideClock paused;
    paused.set(900);
    const float water = paused.water(), left = paused.untilFlooded(0);
    CHECK(paused.water() == water);
    CHECK(paused.untilFlooded(0) == left);
    CHECK_FALSE(paused.over());
    paused.set(1500);
    CHECK(paused.over());
}

TEST_CASE("tide: saved in the middle of a raid and put back") {
    for (const RaidLength l : kRaidLengths) {
        TideClock tide(l);
        for (int i = 0; i < 54321; ++i) tide.step(1.0 / 60.0);
        const std::string text = tide.save().dump(); // as it is on disk
        TideClock back;
        REQUIRE(back.load(nlohmann::ordered_json::parse(text)));
        CHECK(back.chart().raidLength() == l);
        CHECK(back.time() == tide.time());
        CHECK(back.water() == tide.water());
        tide.step(1.0), back.step(1.0);
        CHECK(back.water() == tide.water());
    }
    TideClock tide;
    tide.set(77);
    for (const char* bad : {"null", "{}", "[]", R"({"raid":"Fair Tide"})", R"({"raid":"Neap","time":3})", R"({"raid":"Fair Tide","time":-1})", R"({"raid":2,"time":3})"}) {
        CAPTURE(bad);
        CHECK_FALSE(tide.load(nlohmann::ordered_json::parse(bad)));
        CHECK(tide.time() == 77);
    }
}
