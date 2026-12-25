#include <doctest/doctest.h>
#include "core/Profile.h"
#include "render/GpuTimer.h"
#include <chrono>
#include <string>
#include <thread>
#include <vector>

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

TEST_SUITE("profile") {

TEST_CASE("ProfileStats: scopes on threads of any kind leave it alone") {
    // A loader's own std::threads once grew the list at the same time as the main thread, which damaged the heap.
    ProfileStats& stats = ProfileStats::global();
    stats.clear();
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
        threads.emplace_back([] {
            CHECK(!onMainThread());
            for (int k = 0; k < 1000; ++k) { SD_PROFILE_SCOPE("On a thread of its own"); }
        });
    { SD_PROFILE_SCOPE("On the main thread"); }
    for (std::thread& t : threads) t.join();
    CHECK(onMainThread());
    stats.endFrame();
    CHECK(stats.find("On the main thread").lastCalls == 1);
    CHECK(stats.find("On a thread of its own").lastCalls == 0);
    CHECK(stats.top().size() == 1);
    stats.clear();
}

TEST_CASE("ProfileRecorder keeps nested scopes per frame") {
    ProfileRecorder& rec = ProfileRecorder::global();
    rec.clear();
    rec.setEnabled(true);
    rec.endFrame(); // start from a clean frame boundary
    rec.clear();
    {
        SD_PROFILE_SCOPE("Outer");
        { SD_PROFILE_SCOPE("Inner A"); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        { SD_PROFILE_SCOPE("Inner B"); }
    }
    { SD_PROFILE_SCOPE("Second root"); }
    rec.endFrame();
    REQUIRE(rec.frameCount() == 1);
    const ProfileRecorder::Frame& f = *rec.latest();
    REQUIRE(f.zones.size() == 4);
    CHECK(std::string(f.zones[0].name) == "Outer");
    CHECK(f.zones[0].depth == 0);
    CHECK(f.zones[0].parent == -1);
    CHECK(std::string(f.zones[1].name) == "Inner A");
    CHECK(f.zones[1].depth == 1);
    CHECK(f.zones[1].parent == 0);
    CHECK(f.zones[1].ms >= 1.5f);
    CHECK(f.zones[2].parent == 0);
    CHECK(f.zones[2].startMs >= f.zones[1].startMs + f.zones[1].ms - 0.01f);
    CHECK(f.zones[0].ms >= f.zones[1].ms);
    CHECK(f.zones[3].depth == 0);
    CHECK(f.ms >= f.zones[0].ms);
    rec.setEnabled(false);
    rec.clear();
}

TEST_CASE("ProfileRecorder ring buffer, off state and other threads") {
    ProfileRecorder& rec = ProfileRecorder::global();
    rec.clear();
    rec.setEnabled(true);
    for (size_t i = 0; i < ProfileRecorder::kFrames + 25; ++i) {
        SD_PROFILE_SCOPE("Tick");
        rec.end(-1); // a stray end is ignored
        (void)i;
    }
    // Every scope above ended inside the same frame: one frame per endFrame only.
    for (size_t i = 0; i < ProfileRecorder::kFrames + 25; ++i) {
        { SD_PROFILE_SCOPE("Tick"); }
        rec.endFrame();
    }
    CHECK(rec.frameCount() == ProfileRecorder::kFrames);
    CHECK(rec.frame(0).index + ProfileRecorder::kFrames - 1 == rec.latest()->index);
    CHECK(rec.latest()->zones.size() == 1);

    // Scopes on another thread are not recorded.
    std::thread worker([] { SD_PROFILE_SCOPE("Worker"); });
    worker.join();
    rec.endFrame();
    CHECK(rec.latest()->zones.empty());

    rec.setEnabled(false);
    { SD_PROFILE_SCOPE("While off"); }
    const u64 last = rec.latest()->index;
    rec.endFrame();
    CHECK(rec.latest()->index == last); // nothing pushed while off
    rec.clear();
    CHECK(rec.frameCount() == 0);
}

TEST_CASE("ProfileRecorder takes GPU pass times that arrive late") {
    ProfileRecorder& rec = ProfileRecorder::global();
    rec.clear();
    rec.setEnabled(true);
    const u64 first = rec.recordingIndex();
    rec.endFrame();
    CHECK(rec.latest()->index == first);
    CHECK(rec.latest()->gpuMs < 0.0f); // not measured
    const u64 second = rec.recordingIndex();
    rec.endFrame();
    rec.endFrame();
    // Two frames later the GPU numbers of the first two arrive.
    const std::vector<GpuPassTime> passes = {{"Shadows", 0.5f, 0.1f}, {"Lighting", 2.0f, 0.3f}};
    CHECK(rec.attachGpu(first, 2.5f, passes));
    CHECK(rec.attachGpu(second, 1.0f, {}));
    CHECK_FALSE(rec.attachGpu(first + 1000, 1.0f, passes)); // never recorded
    CHECK(rec.frame(0).gpuMs == doctest::Approx(2.5f));
    REQUIRE(rec.frame(0).gpuPasses.size() == 2);
    CHECK(std::string(rec.frame(0).gpuPasses[1].name) == "Lighting");
    CHECK(rec.frame(1).gpuMs == doctest::Approx(1.0f));
    CHECK(rec.frame(2).gpuMs < 0.0f);
    // The frame being recorded can take them too; the next frame starts clean.
    CHECK(rec.attachGpu(rec.recordingIndex(), 3.0f, passes));
    rec.endFrame();
    CHECK(rec.latest()->gpuMs == doctest::Approx(3.0f));
    rec.endFrame();
    CHECK(rec.latest()->gpuMs < 0.0f);
    CHECK(rec.latest()->gpuPasses.empty());
    rec.setEnabled(false);
    rec.clear();
}

TEST_CASE("GpuTimer: a pass's GPU time starts when it is submitted or the previous pass is done") {
    // Idle GPU: from submission to the fence.
    CHECK(GpuTimer::passMs(1'000'000, 3'500'000, 0) == doctest::Approx(2.5));
    // Busy GPU: the previous pass finished after this one was submitted.
    CHECK(GpuTimer::passMs(1'000'000, 3'500'000, 2'000'000) == doctest::Approx(1.5));
    // A fence noticed before its submission time (clock order): zero, never negative.
    CHECK(GpuTimer::passMs(5'000'000, 4'000'000, 0) == 0.0);
}

}
