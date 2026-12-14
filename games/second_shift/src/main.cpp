// SECOND SHIFT: the game executable.
//
//   second_shift                 title screen, then the night you are up to
//   second_shift --new           start again from the first night
//   second_shift --offline       the rule director only (no Claude call)
//   second_shift --selftest      play all three nights by script with bots; screenshots; exit 0 on success
//   second_shift --speed <n>     simulation steps per frame for the self test
//   second_shift --revise        run the director once on the saved progress and print what it would change (no window)
//   second_shift --save-dir <d>  keep progress in another folder
//
// The director asks Claude when ANTHROPIC_API_KEY is set (SHIFT_MODEL picks the model,
// default claude-opus-5-5), and falls back to the rules otherwise.
#include "SecondShift.h"
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <algorithm>
#include <cstdlib>
#include <cstring>

using namespace sd;

int main(int argc, char** argv) {
    shift::Options& o = shift::options();
    bool speedGiven = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--selftest")) o.selftest = true;
        else if (!std::strcmp(argv[i], "--offline")) o.offline = true;
        else if (!std::strcmp(argv[i], "--new")) o.fresh = true;
        else if (!std::strcmp(argv[i], "--save-dir") && i + 1 < argc) o.saveDir = argv[++i];
        else if (!std::strcmp(argv[i], "--speed") && i + 1 < argc) o.speed = std::clamp(std::atoi(argv[++i]), 1, 16), speedGiven = true;
    }
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--revise")) return shift::runReviseTool();
    if (o.selftest && !speedGiven) o.speed = 4;
    if (!o.selftest) o.speed = 1;

    AppConfig config;
    config.window.title = "SECOND SHIFT";
    Application app(config, argc, argv);
    app.setDebugOverlayVisible(false);
    assets::setRoot(assets::baseDir() + "second_shift_assets/");
    app.setScene(shift::makeTitleScene());
    int result = app.run();
    return shift::exitCode() ? shift::exitCode() : result;
}
