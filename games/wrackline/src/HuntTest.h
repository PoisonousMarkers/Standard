#pragma once
// Tries to break the whole game from outside, with real events of keys, mouse and gamepad pushed into SDL's queue.
// Not in the suite: it takes minutes. `--game --hunt WHAT [--hunt-seconds N]`:
//
//   pad, keys, mouse   a whole round with only that: menu, town, raid, out, report, town, settings. Is everything reached and left
//                      again, does a press stay on its page, and do the hints name that device?
//   stops              closes the window at every place and starts again: Continue has to lead to the same place and things
//   settings           every setting, does it do what it says, and is it there after a new start?
//   a number           a monkey with that seed. The last things it did are printed when something is wrong, or it crashes
//
// Every start after a stop is a new scene that reads the files; the program itself goes on.
#include "Campaign.h"
#include "app/Application.h"
#include <memory>
#include <string>

namespace wl {

struct HuntOptions {
    std::string what;
    double seconds = 120.0; // of the monkey, in the game's time
};

class HuntTest : public AppLayer {
public:
    explicit HuntTest(HuntOptions o);
    ~HuntTest() override;
    void onAttach(Application& app) override;
    void onFrame(float dt) override;
    bool again(); // after the app has closed: is it to be started once more? Then the first scene is set already
    int finish(); // what to exit with

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace wl
