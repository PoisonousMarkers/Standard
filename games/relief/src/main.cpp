// RELIEF: the game executable. The game itself is the relief_game library (Relief.h).
//
//   relief                         title screen, then the house
//   relief --selftest[-a]          play ending B (or A) by script, save screenshots, exit 0 on success
//   relief --export-scene <path>   rebuild the house from code and save it as a scene file
//   relief --capture-title         save relief_title.png and quit
//   relief --speed <n>             simulation steps per frame for the self tests
#include "Relief.h"
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <algorithm>
#include <cstdlib>
#include <cstring>

using namespace sd;

int main(int argc, char** argv) {
    relief::Options& o = relief::options();
    bool speedGiven = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--selftest") || !std::strcmp(argv[i], "--selftest-b")) o.selftest = true, o.path = 'B';
        else if (!std::strcmp(argv[i], "--selftest-a")) o.selftest = true, o.path = 'A';
        else if (!std::strcmp(argv[i], "--capture-title")) o.captureTitle = true;
        else if (!std::strcmp(argv[i], "--export-scene") && i + 1 < argc) o.exportScene = argv[++i];
        else if (!std::strcmp(argv[i], "--speed") && i + 1 < argc) o.speed = std::clamp(std::atoi(argv[++i]), 1, 16), speedGiven = true;
    }
    if (o.selftest && !speedGiven) o.speed = 4; // the script plays faster than real time
    if (!o.selftest) o.speed = 1;

    AppConfig config;
    config.window.title = "RELIEF";
    Application app(config, argc, argv);
    app.setDebugOverlayVisible(false);
    relief::registerRelief();
    // Self tests go straight to play; everyone else starts at the title screen.
    if (o.selftest || !o.exportScene.empty()) app.setScene(relief::makeGameScene());
    else app.setScene(relief::makeTitleScene());
    int result = app.run();
    return relief::exitCode() ? relief::exitCode() : result;
}
