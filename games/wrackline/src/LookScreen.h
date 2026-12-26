#pragma once
// How the player looks, as a page of HomeScreen called "Looks": the player on the left, to be turned round, and on the
// right the parts and the colours. What you go over with the keys or press with the mouse is tried on at once; it is
// yours only when you put it on, and what is not yours yet is bought then. The rules are in Looks.h.
#include "LookMirror.h"
#include "Looks.h"
#include <functional>
#include <memory>

namespace wl {

class LookScreen {
public:
    // Fills `parent`. All of them must outlive the screen. Without a renderer, as in the tests, there is no picture.
    void build(Scene& scene, const Home& home, Town& town, Wardrobe& wardrobe, UiNode& parent, Renderer* renderer);
    std::function<void()> changed;               // you look different, and may have paid for it: a good time to save
    std::function<void(const std::string&)> say; // a line for the player

    void show(bool shown);
    void previewSet(const std::string& spec); // for staged pictures
    void update(Input& input, float dt); // every frame while it is shown
    const LookChoice* tried() const;     // null: only what you have on

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
