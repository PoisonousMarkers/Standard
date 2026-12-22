// WRACKLINE (working title): the movement and shooting test, on the Standard engine.
//
//   wrackline                   the menu, then the yard
//   --area N                    straight into an area: 0 course, 1 water, 2 firing lane, 3 Drover pen, 4 arena, 5 Bulwark ground, 6 the models side by side
//   --shot N                    a staged moment for screenshots, 1..16 (with --frames / --capture), 0 = the menu
//   --pass-02                   the robot models before Stage 03 (assets/models instead of assets/models/stage-03)
//   --grey-player               boxes instead of the player's model
//   --fit N [--outlines] [--steps N]  a robot, or the player with a gun, held in a pose (1 to 55), with what bullets hit drawn over it (FitScene.h)
//   --size W H                  window size
//   --panel                     start with the slider panel open (F1 opens it too)
//   --loot [--seed N]           the yard with supply cases, things to pick up and the pack (LootScene.h)
//   --loot-shot N               a staged moment of that for screenshots, 1..7
//   --storage                   what you own at home, what you take along, and the way out to the yard and back (StorageScene.h)
//   --storage-shot N            a staged moment of that for screenshots, 1..3
//   --home [--seed N]           High Staithe between raids: storage, traders, contracts, workshops, building (HomeScene.h)
//   --home-shot N               a staged moment of that for screenshots, 1..10
//   --selftest                  presses real keys on the real scene; exits 0 / 1
// Plus the engine's own options (--frames, --capture, --hidden, --novsync ...).
#include "FitScene.h"
#include "HomeScene.h"
#include "LootScene.h"
#include "SessionLog.h"
#include "StorageScene.h"
#include "YardScene.h"
#if WL_TUNING_PANEL
#include "TuningPanel.h"
#endif
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>
#include <cstdlib>
#include <cstring>

#if WL_TUNING_PANEL
namespace {

// Sliders for every number, over the running game. What you change is kept in tuning.json in the
// player's folder and put back over the data files at the next start.
std::unique_ptr<sd::TuningPanel> makePanel(sd::Application& app, const sd::AppConfig& game, bool open) {
    sd::TuningPanel::Config cfg;
    cfg.visible = open;
    if (char* pref = SDL_GetPrefPath(game.orgName.c_str(), game.appName.c_str())) {
        cfg.file = std::string(pref) + "tuning.json";
        SDL_free(pref);
    }
    const auto scene = [&app] { return dynamic_cast<wl::YardScene*>(app.scene()); };
    cfg.gameWantsMouse = [scene] { return scene() && scene()->wantsMouse(); };
    auto panel = std::make_unique<sd::TuningPanel>(std::move(cfg));
    wl::Tuning names;
    const auto sections = wl::tuningSections(names);
    for (size_t i = 0; i < sections.size(); ++i) {
        const auto values = [scene, i]() -> void* {
            wl::Tuning* t = scene() ? scene()->tuning() : nullptr;
            return t ? wl::tuningSections(*t)[i].data : nullptr;
        };
        // The menu has its own sliders for these two, and keeps them itself.
        panel->add({.name = sections[i].name, .info = sections[i].info, .object = values, .except = {"Mouse Sensitivity", "Volume"}, .open = i == 0});
    }
    return panel;
}

} // namespace
#endif

int main(int argc, char** argv) {
    wl::Options opt;
    wl::LootOptions loot;
    wl::HomeOptions home;
    [[maybe_unused]] bool openPanel = false;
    bool storage = false;
    int fit = 0, fitSteps = 0;
    bool outlines = false;
    bool scripted = false; // nobody there to close a message box
    sd::AppConfig cfg;
    cfg.window.title = "WRACKLINE movement and shooting test";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (!std::strcmp(a, "--selftest")) opt.selftest = true;
        else if (!std::strcmp(a, "--panel")) openPanel = true;
        else if (!std::strcmp(a, "--pass-02")) opt.pass02 = true;
        else if (!std::strcmp(a, "--grey-player")) opt.greyPlayer = true;
        else if (!std::strcmp(a, "--hidden") || !std::strcmp(a, "--frames")) scripted = true;
        else if (!std::strcmp(a, "--area") && more) opt.area = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--shot") && more) opt.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--loot")) loot.on = true;
        else if (!std::strcmp(a, "--seed") && more) loot.seed = home.seed = std::strtoull(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--loot-shot") && more) loot.on = true, loot.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--storage")) storage = true;
        else if (!std::strcmp(a, "--storage-shot") && more) storage = true, loot.storageShot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--home")) home.on = true;
        else if (!std::strcmp(a, "--home-shot") && more) home.on = true, home.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--fit") && more) fit = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--steps") && more) fitSteps = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--outlines")) outlines = true;
        else if (!std::strcmp(a, "--size") && i + 2 < argc) {
            cfg.window.width = std::atoi(argv[++i]);
            cfg.window.height = std::atoi(argv[++i]);
        }
    }
    if (loot.on && opt.area < 0) opt.area = 0;   // straight into the yard
    if ((loot.on && loot.shot > 0) || loot.storageShot > 0 || home.shot > 0) opt.shot = 0; // as for any screenshot: the same every time, and no mouse
    cfg.assetsFolder = "wrackline_assets"; // bin/ is shared by every app
    cfg.orgName = "Standard";
    cfg.appName = opt.selftest ? "Wrackline-selftest" : "Wrackline";
#if WL_TUNING_PANEL
    // Screenshots and the self-test show the shipped values, not the ones being tried out.
    opt.panel = openPanel || (!opt.selftest && opt.shot < 0 && fit == 0);
    cfg.srgbSwapchain = false; // the panel draws straight to it
#endif
    // session.log says when and why the game closed. Not for scripted runs.
    std::string logPath;
    if (!opt.selftest && opt.shot < 0 && fit == 0)
        if (char* pref = SDL_GetPrefPath(cfg.orgName.c_str(), cfg.appName.c_str())) {
            logPath = std::string(pref) + "session.log";
            SDL_free(pref);
        }
    wl::SessionLog log(logPath);
    try {
        sd::Application app(cfg, argc, argv);
        if (fit > 0) app.setScene(std::make_unique<wl::FitScene>(fit, outlines, fitSteps, opt.pass02));
        else if (home.on) app.setScene(std::make_unique<wl::HomeScene>(opt, home));
        else if (storage) app.setScene(std::make_unique<wl::StorageScene>(opt, loot));
        else if (loot.on) app.setScene(std::make_unique<wl::LootScene>(opt, loot));
        else app.setScene(std::make_unique<wl::YardScene>(opt));
#if WL_TUNING_PANEL
        if (opt.panel) app.attachLayer(makePanel(app, cfg, openPanel));
#endif
        const int code = app.run();
        return code != 0 ? code : wl::g_exitCode;
    } catch (const std::exception& e) {
        SD_ERROR("WRACKLINE stopped: {}", e.what());
        log.failed(e.what());
        if (!logPath.empty() && !scripted) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "WRACKLINE stopped", e.what(), nullptr);
        return 1;
    }
}
