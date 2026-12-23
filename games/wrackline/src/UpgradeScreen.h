#pragma once
// The upgrade table in High Staithe, as a page of HomeScreen: the guns you own at home on the left, and on the
// right what the next level of one changes, what it costs and what is still missing. The rules are in Town.
// Mouse, arrow keys with Enter, and a gamepad all work.
#include "Town.h"
#include <functional>
#include <memory>

namespace wl {

class UpgradeScreen {
public:
    // Fills `parent`. All of them must outlive the screen.
    void build(Scene& scene, Home& home, Town& town, const Tuning& tuning, UiNode& parent);
    std::function<void()> changed;                 // something was paid for: a good time to save
    std::function<void(const std::string&)> say;   // a line for the player

    void show(bool shown);
    void update(); // every frame while it is shown

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
