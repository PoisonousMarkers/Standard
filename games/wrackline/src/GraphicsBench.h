#pragma once
// wrackline --bench-graphics [file]: what a frame costs on this machine. The same staged moments of the yard and
// of a raid each time, first at each quality, then one moment held still with single features turned off one after
// the other. Every frame takes the game a sixtieth of a second however long it is drawn, so every machine draws
// the same. A table for people goes to the file and the same as JSON beside it.
#include "Graphics.h"
#include <vector>

namespace wl {

struct BenchOptions {
    std::string file = "wrackline-bench.txt"; // the JSON gets the same name with .json
    std::vector<Quality> qualities;           // empty: all of them
    int frames = 200;                         // measured in each; half as many again for the times of the passes
    int warmUp = 60;
    bool features = true;
};

// The frames of one measurement.
struct FrameTimes {
    std::vector<float> ms;
    float average() const;
    float low() const; // average of the slowest hundredth (at least one frame)
};

struct BenchResult {
    std::string moment, feature; // feature empty: one of the quality table
    Quality quality = Quality::High;
    float frameMs = 0.0f, lowMs = 0.0f, gpuMs = 0.0f; // gpuMs 0: not measured
    std::vector<std::pair<std::string, float>> passes; // ms on the graphics card
    RenderStats stats;
};
struct BenchMachine {
    std::string gpu, driver, backend, system;
    int width = 0, height = 0, cores = 0, frames = 0;
    bool software = false; // drawn by the processor
    bool stopped = false;  // before its end
};
std::string benchTable(const BenchMachine& machine, const std::vector<BenchResult>& results);
Json benchJson(const BenchMachine& machine, const std::vector<BenchResult>& results);

std::unique_ptr<AppLayer> makeGraphicsBench(BenchOptions options); // attach it, then run() without a scene of your own
std::unique_ptr<Scene> firstBenchScene(const BenchOptions& options);

} // namespace wl
