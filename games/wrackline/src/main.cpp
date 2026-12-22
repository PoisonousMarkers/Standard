// WRACKLINE (working title): the movement and shooting test, on the Standard engine.
//
//   wrackline                   the menu, then the yard
//   --area N                    straight into an area: 0 course, 1 water, 2 firing lane, 3 Drover pen, 4 arena
//   --shot N                    a staged moment for screenshots, 1..7 (with --frames / --capture), 0 = the menu
//   --size W H                  window size
//   --selftest                  presses real keys on the real scene; exits 0 / 1
// Plus the engine's own options (--frames, --capture, --hidden, --novsync ...).
#include "YardScene.h"
#include <SDL3/SDL_main.h>
#include <cstdlib>
#include <cstring>

int main(int argc, char** argv) {
    wl::Options opt;
    sd::AppConfig cfg;
    cfg.window.title = "WRACKLINE movement and shooting test";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (!std::strcmp(a, "--selftest")) opt.selftest = true;
        else if (!std::strcmp(a, "--area") && more) opt.area = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--shot") && more) opt.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--size") && i + 2 < argc) {
            cfg.window.width = std::atoi(argv[++i]);
            cfg.window.height = std::atoi(argv[++i]);
        }
    }
    cfg.assetsFolder = "wrackline_assets"; // bin/ is shared by every app
    cfg.orgName = "Standard";
    cfg.appName = opt.selftest ? "Wrackline-selftest" : "Wrackline";
    sd::Application app(cfg, argc, argv);
    app.setScene(std::make_unique<wl::YardScene>(opt));
    const int code = app.run();
    return code != 0 ? code : wl::g_exitCode;
}
