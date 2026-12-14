#pragma once
// SECOND SHIFT: the game. Three nights at the wayhouse; between them the director rewrites
// the house from what you did (see Director.h).
//
//   TitleScene  ->  HouseScene (night n)  ->  InterludeScene (the director works)  ->  HouseScene (n + 1) ...
//
// Progress (the current plan, every night's telemetry, every revision) is saved as JSON in the
// user's data folder, so closing the game between nights is fine.
#include "Director.h"
#include <memory>

namespace shift {

struct Options {
    bool selftest = false; // play all three nights by script, save screenshots, exit 0 if the shift could be done every night
    bool offline = false;  // never call Claude; the rule director rewrites the house
    bool fresh = false;    // --new: forget saved progress
    int speed = 1;         // simulation steps per frame (self tests default to 4)
    std::string saveDir;   // "" = the user's data folder (self tests use a folder of their own)
};
Options& options();
int exitCode();

constexpr int kNights = 3;

std::unique_ptr<sd::Scene> makeTitleScene();

// --revise: run the director once on the saved progress (no window), print what it would
// change and why, and write revision_preview.json next to the save. The save is not changed.
int runReviseTool();

} // namespace shift
