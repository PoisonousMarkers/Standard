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
//   --panel                     start with the settings panel open (F1 opens it too)
//   --selftest                  scripted first year through the real scene; exits 0 / 1
// Plus the engine's own options (--frames, --capture, --hidden, --novsync ...).
#include "Orchard.h"
#if HO_TUNING_PANEL
#include "TuningPanel.h"
#include "scene/SettingsReflection.h"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdlib>
#include <cstring>

using namespace sd;

#if HO_TUNING_PANEL
namespace {

// The settings panel: everything about the feel and the look, live. Values that were changed are
// kept in tuning.json next to the save.
std::unique_ptr<TuningPanel> makePanel(Application& app, bool open) {
    TuningPanel::Config cfg;
    cfg.visible = open;
    if (char* pref = SDL_GetPrefPath("Standard", "HollowOrchard")) {
        cfg.file = std::string(pref) + "tuning.json";
        SDL_free(pref);
    }
    const auto scene = [&app] { return dynamic_cast<ho::OrchardScene*>(app.scene()); };
    cfg.gameWantsMouse = [scene] { return scene() && scene()->wantsMouse(); };
    auto panel = std::make_unique<TuningPanel>(std::move(cfg));
    const auto tuning = [scene](auto member) {
        return [scene, member]() -> void* { return scene() ? &(scene()->tuning.*member) : nullptr; };
    };
    const auto post = [scene]() -> void* { return scene() ? &scene()->environment.post : nullptr; };
    const auto quality = [&app]() -> void* { return &app.renderer().settings(); };
    panel->add({.name = "Movement", .info = &ho::moveTuningInfo(), .object = tuning(&ho::Tuning::move), .open = true});
    panel->add({.name = "Eyes and head", .info = &ho::viewTuningInfo(), .object = tuning(&ho::Tuning::view), .open = true});
    panel->add({.name = "Hand", .info = &ho::handTuningInfo(), .object = tuning(&ho::Tuning::hand)});
    panel->add({.name = "Focus", .info = &renderSettingsInfo(), .object = quality, .only = {"Depth of Field"}});
    panel->add({.name = "Focus", .info = &postProcessInfo(), .object = post, .only = {"Auto Focus", "Focus Distance", "Aperture", "Focal Length"}});
    panel->add({.name = "Light and day", .info = &ho::lightTuningInfo(), .object = tuning(&ho::Tuning::light)});
    panel->add({.name = "Paint", .info = &postProcessInfo(), .object = post,
                .only = {"Painterly", "Brush Size", "Brush Texture", "Detail", "Ink Lines", "Ink Width", "Ink Color", "Pigment Edges", "Paper Grain",
                         "Wobble", "Boil"}});
    panel->add({.name = "Picture", .info = &postProcessInfo(), .object = post,
                .except = {"Exposure", // set by the hour; "Brightness" adds to it
                           "Auto Focus", "Focus Distance", "Aperture", "Focal Length", "Painterly", "Brush Size", "Brush Texture", "Detail", "Ink Lines",
                           "Ink Width", "Ink Color", "Pigment Edges", "Paper Grain", "Wobble", "Boil"}});
    panel->add({.name = "Quality", .info = &renderSettingsInfo(), .object = quality, .except = {"Depth of Field"}});
    return panel;
}

} // namespace
#endif

int main(int argc, char** argv) {
    ho::Options opt;
    [[maybe_unused]] bool openPanel = false;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (!std::strcmp(a, "--selftest")) opt.selftest = true;
        else if (!std::strcmp(a, "--panel")) openPanel = true;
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
#if HO_TUNING_PANEL
    cfg.srgbSwapchain = false; // the panel draws straight to it
#endif
    Application app(cfg, argc, argv);
    app.setScene(std::make_unique<ho::OrchardScene>(opt));
#if HO_TUNING_PANEL
    // Screenshots and the self-test show the game's own values, not the ones being tried out.
    if (openPanel || (!opt.selftest && opt.shot < 0)) app.attachLayer(makePanel(app, openPanel));
#endif
    const int code = app.run();
    return code != 0 ? code : ho::g_exitCode;
}
