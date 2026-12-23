#pragma once
// The pack on the screen: 20 slots, the dry pouch, and the case you have open. The game goes on behind it.
// Mouse (drag, click, right click), arrow keys with Enter, and a gamepad all work.
#include "Loot.h"
#include <functional>
#include <memory>

namespace wl {

class PackScreen {
public:
    // `loot` must outlive the screen. `closed` runs when the player closes it.
    void build(Scene& scene, Loot& loot, std::function<void()> closed);

    void open(int caseIndex = -1); // -1: only what you carry
    void close();                  // puts back what was in the hand; does not run `closed`
    bool visible() const;
    int openCase() const;          // or -1
    // Says whether the window has just been left (Alt+Tab): the mouse button that comes up then
    // is nobody letting go, so what is held goes back.
    void setLeft(std::function<bool()> left);

    // What the body makes of the weight, for the line under the slots.
    struct Load {
        float total = 0.0f;  // kg, guns included
        float speed = 1.0f;  // PlayerMotor::loadFactor
    };
    // Every frame while the game runs: keys, the held stack, and what the slots show.
    // Closes the case's side when you have walked away from it.
    void update(Input& input, const Load& load, float dt);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
