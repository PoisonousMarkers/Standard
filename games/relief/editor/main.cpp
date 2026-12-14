// RELIEF in the Standard editor: the editor app with RELIEF's components and scene
// type registered, so the house opens with everything it needs and Play runs the game.
//
//   relief_editor [--project <dir>] [--scene <file>] [--capture-ui <png> --ui-frames N] [--autoplay N]
//                 [--remote-port N] [--no-remote]
//
// Claude can drive it like the plain editor (tools/mcp): editor_launch with app "relief_editor".
//
// The project defaults to games/relief/assets in the source tree, so edits to the
// house and to data/ are saved where they can be committed.
#include "Editor.h"
#include "Relief.h"
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <cstdlib>
#include <cstring>

using namespace sd;

int main(int argc, char** argv) {
    editor::EditorOptions options;
#ifdef RELIEF_PROJECT_DIR
    options.projectDir = RELIEF_PROJECT_DIR;
#endif
    options.appName = "relief_editor";
    options.openScene = "scenes/house.scene.json";
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--project") && i + 1 < argc) options.projectDir = argv[++i];
        else if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) options.openScene = argv[++i];
        else if (!std::strcmp(argv[i], "--capture-ui") && i + 1 < argc) options.capturePath = argv[++i];
        else if (!std::strcmp(argv[i], "--autoplay") && i + 1 < argc) options.autoPlayAfterFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--ui-frames") && i + 1 < argc) options.captureAfterFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--focus") && i + 1 < argc) options.focusWindow = argv[++i];
        else if (!std::strcmp(argv[i], "--remote-port") && i + 1 < argc) options.remotePort = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--no-remote")) options.remotePort = 0;
    }
    if (!options.capturePath.empty()) options.remotePort = 0; // captures don't take the port from a real editor
    if (!options.projectDir.empty() && options.projectDir.back() != '/' && options.projectDir.back() != '\\')
        options.projectDir += '/';
    // Play uses the editor's (possibly unsaved) items, people and sequences.
    options.onStart = [](editor::Editor& ed) { relief::setGameData(&ed.gameData()); };

    relief::registerRelief(); // before any scene is opened

    AppConfig cfg;
    cfg.window.title = "RELIEF - Standard Editor";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    cfg.srgbSwapchain = false; // ImGui draws straight to the swapchain
    Application app(cfg, argc, argv);
    app.setScene(std::make_unique<Scene>());
    app.attachLayer(std::make_unique<editor::Editor>(options));
    int result = app.run();
    relief::setGameData(nullptr);
    return result;
}
