// HOLLOW ORCHARD on the Standard engine.
//
//   hollow_orchard              the title page, then the hill
//   --play                      skip the title (continues a save if there is one)
//   --new                       ignore the save and start on the first morning
//   --day N --hour H            start a new game on day N (0 = spring day 1) at hour H (5..24)
//   --shot N [--hud]            hold a fixed camera N for screenshots (with --frames / --capture):
//                               0 the Lower Row, 1 the choked tree, 2 the house and sapling,
//                               3 the Old Grove gate, 4 the hill from above, 5 the bee wall,
//                               6 Burr at the gate, 7 the house door, 8 down the rows to the valley
//   --tool N                    start holding hands (1), shears (2) or the can (3)
//   --selftest                  scripted first year through the real scene; exits 0 / 1
// Plus the engine's own options (--frames, --capture, --hidden, --novsync ...).
#include "Orchard.h"
#include <SDL3/SDL_main.h>
#include <cstdlib>
#include <cstring>

using namespace sd;

int main(int argc, char** argv) {
    ho::Options opt;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (!std::strcmp(a, "--selftest")) opt.selftest = true;
        else if (!std::strcmp(a, "--new")) opt.newGame = true;
        else if (!std::strcmp(a, "--play")) opt.noTitle = true;
        else if (!std::strcmp(a, "--day") && more) opt.startDay = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--hour") && more) opt.startHour = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--shot") && more) opt.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--hud")) opt.shotHud = true;
        else if (!std::strcmp(a, "--tool") && more) opt.tool = std::atoi(argv[++i]);
    }
    // bin/ is shared by every app: this game's assets are copied to bin/hollow_orchard_assets.
    assets::setRoot(assets::baseDir() + "hollow_orchard_assets/");
    AppConfig cfg;
    cfg.window.title = "Hollow Orchard";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    cfg.orgName = "Standard";
    cfg.appName = opt.selftest ? "HollowOrchard-selftest" : "HollowOrchard";
    Application app(cfg, argc, argv);
    app.setScene(std::make_unique<ho::OrchardScene>(opt));
    const int code = app.run();
    return code != 0 ? code : ho::g_exitCode;
}
