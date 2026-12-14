#include <doctest/doctest.h>
#include "core/Profile.h"
#include <chrono>
#include <string>
#include <thread>

using namespace sd;

TEST_SUITE("profile") {

TEST_CASE("ProfileStats accumulates repeated scopes within one frame") {
    ProfileStats stats;
    stats.add("physics", 0.001);
    stats.add("physics", 0.002);
    stats.add("render", 0.0005);
    stats.endFrame();

    ProfileStats::Entry p = stats.find("physics");
    CHECK(p.lastMs == doctest::Approx(3.0));
    CHECK(p.lastCalls == 2);
    CHECK(p.averageMs == doctest::Approx(3.0));
    CHECK(stats.find("render").lastMs == doctest::Approx(0.5));
    CHECK(stats.frames() == 1);
}

TEST_CASE("ProfileStats matches names by content, not pointer") {
    ProfileStats stats;
    std::string a = "scope", b = "scope";
    stats.add(a.c_str(), 0.001);
    stats.add(b.c_str(), 0.001);
    stats.endFrame();
    CHECK(stats.top().size() == 1);
    CHECK(stats.find("scope").lastMs == doctest::Approx(2.0));
}

TEST_CASE("ProfileStats averages over frames and counts frames without calls as zero") {
    ProfileStats stats;
    stats.add("a", 0.004);
    stats.endFrame();
    stats.endFrame(); // "a" didn't run: 0 ms
    ProfileStats::Entry e = stats.find("a");
    CHECK(e.lastMs == doctest::Approx(0.0));
    CHECK(e.lastCalls == 0);
    CHECK(e.averageMs == doctest::Approx(2.0));
    CHECK(e.maxMs == doctest::Approx(4.0));
}

TEST_CASE("ProfileStats ring buffer keeps only the last kHistory frames") {
    ProfileStats stats;
    stats.add("x", 0.010); // one 10 ms frame...
    stats.endFrame();
    for (size_t i = 0; i < ProfileStats::kHistory; ++i) { // ...pushed out by kHistory 1 ms frames
        stats.add("x", 0.001);
        stats.endFrame();
    }
    ProfileStats::Entry e = stats.find("x");
    CHECK(e.averageMs == doctest::Approx(1.0));
    CHECK(e.maxMs == doctest::Approx(1.0));
}

TEST_CASE("ProfileStats::top sorts by average and limits the count") {
    ProfileStats stats;
    stats.add("small", 0.001);
    stats.add("big", 0.005);
    stats.add("medium", 0.003);
    stats.endFrame();
    auto top = stats.top(2);
    REQUIRE(top.size() == 2);
    CHECK(std::string(top[0].name) == "big");
    CHECK(std::string(top[1].name) == "medium");
    CHECK(stats.top().size() == 3);
}

TEST_CASE("ProfileStats ignores scopes while disabled and clear() forgets everything") {
    ProfileStats stats;
    stats.setEnabled(false);
    stats.add("off", 0.001);
    stats.endFrame();
    CHECK(stats.top().empty());
    stats.setEnabled(true);
    stats.add("on", 0.001);
    stats.endFrame();
    CHECK(stats.top().size() == 1);
    stats.clear();
    CHECK(stats.top().empty());
    CHECK(stats.frames() == 0);
}

TEST_CASE("SD_PROFILE_SCOPE times its block into the global stats") {
    ProfileStats& g = ProfileStats::global();
    g.clear();
    {
        SD_PROFILE_SCOPE("test sleep");
        SD_PROFILE_SCOPE("test nested"); // two scopes in one block compile
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    SD_PROFILE_PLOT("test plot", 1);
    SD_PROFILE_FRAME();
    CHECK(g.find("test sleep").lastMs >= 1.5);
    CHECK(g.find("test nested").lastCalls == 1);
    g.clear();
}

} // TEST_SUITE
