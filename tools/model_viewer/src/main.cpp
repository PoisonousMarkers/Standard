// Model viewer: look at a game's models as the engine draws them, and play their animations.
//
//   model_viewer                      the folder and model of last time, else the first game found
//   --folder DIR                      open the models below DIR
//   --model NAME                      open this model (part of its path is enough)
//   --clip NAME [--time SECONDS]      start with this clip, held at that time
//   --studio                          neutral light, no painting
//   --season spring|summer|autumn|winter, --hour H (5..24)
//   --bones                           draw the skeleton
//   --self-test                       scripted check of loading and playback; exits 0 or 1
// Plus the engine's own options (--frames N --capture FILE saves the picture without the panels).
#include "Viewer.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace sd;

int main(int argc, char** argv) {
    viewer::Options opt;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (!std::strcmp(a, "--self-test")) opt.selfTest = true;
        else if (!std::strcmp(a, "--studio")) opt.look = viewer::Look::Studio;
        else if (!std::strcmp(a, "--bones")) opt.bones = true;
        else if (!std::strcmp(a, "--folder") && more) opt.folder = argv[++i];
        else if (!std::strcmp(a, "--model") && more) opt.model = argv[++i];
        else if (!std::strcmp(a, "--clip") && more) opt.clip = argv[++i];
        else if (!std::strcmp(a, "--time") && more) opt.time = std::max(0.0f, static_cast<float>(std::atof(argv[++i])));
        else if (!std::strcmp(a, "--hour") && more) opt.hour = std::clamp(static_cast<float>(std::atof(argv[++i])), 5.0f, 24.0f);
        else if (!std::strcmp(a, "--season") && more) {
            const std::string s = argv[++i];
            opt.season = s == "summer" ? viewer::Season::Summer : s == "autumn" ? viewer::Season::Autumn
                                                              : s == "winter" ? viewer::Season::Winter : viewer::Season::Spring;
        }
    }
    AppConfig cfg;
    cfg.window.title = "Model Viewer";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    cfg.srgbSwapchain = false; // ImGui draws straight to the swapchain
    cfg.hotReload = true;      // a model exported again updates on screen
    cfg.appName = "ModelViewer";
    Application app(cfg, argc, argv);
    // Scripted runs leave the person's last folder alone.
    opt.remember = !opt.selfTest && app.config().maxFrames == 0;
    app.setScene(std::make_unique<Scene>());
    auto* layer = static_cast<viewer::Viewer*>(app.attachLayer(std::make_unique<viewer::Viewer>(opt)));
    const int code = app.run();
    return code != 0 ? code : layer->failed() ? 1 : 0;
}
