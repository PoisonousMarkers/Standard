#pragma once
// RELIEF as a library: everything but main(), so the game executable and an
// editor build can both link it (target relief_game).
//
//   relief::registerRelief();                 // once, before loading scenes
//   app.setScene(relief::makeTitleScene());   // or sd::createScene("Relief")
//
// The house is assets/scenes/house.scene.json (sceneType "Relief"); items, people
// and event sequences are assets/data/. Both load from sd::assets::root().
#include <Standard.h>
#include <memory>
#include <string>

namespace relief {

struct Options {
    bool selftest = false;     // --selftest / --selftest-a play the game by script and save screenshots
    char path = 'B';           // which ending the self test drives
    int speed = 1;             // simulation steps per frame (self tests default to 4)
    bool captureTitle = false; // --capture-title: save relief_title.png from the title screen and quit
    std::string exportScene;   // --export-scene <path>: build the house in code, save it as a scene file, quit
};
Options& options();

// Nonzero once a self test or an export has failed.
int exitCode();

// A light the game drives: intensity = base * gain * (1 + flicker * noise(hz)) * the global dip.
struct ReliefLight {
    float base = 1.0f;
    float flicker = 0.0f; // fraction, e.g. 0.15 = +-15%
    float hz = 1.0f;
    float phase = 0.0f;
};

// Registers RELIEF's reflected components (ReliefLight, and the engine's NoInterpolation
// tag so it survives scene files), the engine's gameplay components, and the scene type
// "Relief". Safe to call more than once.
void registerRelief();

// While an editor runs, Play should use its unsaved game data instead of <assets>/data.
// nullptr (the default) loads from disk.
void setGameData(const sd::GameData* data);

std::unique_ptr<sd::Scene> makeTitleScene();
std::unique_ptr<sd::Scene> makeGameScene(); // the house; the same as sd::createScene("Relief")

} // namespace relief
