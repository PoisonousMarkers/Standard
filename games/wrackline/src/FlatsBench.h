#pragma once
// wrackline --bench-flats [file]: how a raid on the real Flats runs on this machine. How long it takes until you can
// play, what memory it holds, and then, at every site, some seconds on foot with a look all round, and at the end
// twenty seconds of a fight with a Locker and whoever hears it: the frame, the slowest hundredth, every hitch with what took the time in it, and the draw calls. Every frame is a sixtieth of a
// second of the raid however long it is drawn, so every machine draws the same. A table for people goes to the file,
// the same as JSON beside it.
#include "Graphics.h"
#include "GraphicsBench.h"
#include <map>

namespace wl {

class RaidScene;

struct FlatsBenchOptions {
    std::string file = "wrackline-flats-bench.txt";
    int settle = 60, frames = 240; // at each stop
    int stops = 0;                 // 0: all
    std::string only;              // the one with this in its name, "Fight" or "Causeway"; empty: all
    bool passes = true;            // the times of the passes on the graphics card too; that takes half as long again
};

// Memory of this program, MB. 0: not known here.
struct ProcessMemory {
    float now = 0.0f, peak = 0.0f;
};
ProcessMemory processMemory();

std::unique_ptr<AppLayer> makeFlatsBench(FlatsBenchOptions options); // attach it, then run() a RaidScene that sets out at once

} // namespace wl
