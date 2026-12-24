#pragma once
// Your storage in High Staithe and what you take along: the storage as a list you can filter and sort on the
// left, what you wear and carry in the middle, the pack and the pouch on the right, and under them the thing you look at,
// with what it does and how many of it you have (ItemCard.h).
// Mouse (drag, click, right click), arrow keys with Enter, and a gamepad all work.
#include "Compare.h"
#include "GunSheet.h"
#include "Home.h"
#include <functional>
#include <memory>

namespace wl {

class StorageScreen {
public:
    // Fills `parent`, a tab of another screen for example; null: the whole of the scene's UI.
    // `home` and `tuning` must outlive the screen.
    void build(Scene& scene, Home& home, const Tuning& tuning, UiNode* parent = nullptr, Renderer* renderer = nullptr); // no renderer: no pictures of guns
    std::function<void()> closed;  // Esc, Tab or B with nothing in the hand
    std::function<void()> changed; // something moved: a good time to save
    std::function<bool()> left;    // whether the window has just lost the focus, as for PackScreen

    // For the card: what traders pay for a thing, a line each, and who still asks for it. Both may be left out.
    std::function<std::vector<std::string>(const std::string& item)> worth;
    std::function<std::string(const std::string& item)> wanted;

    void useLevels(const GunLevels& levels); // after build: for the numbers of raised guns; must outlive the screen
    UiNode& corner(); // free space under the pouch, for the buttons of whoever shows this screen

    void open();
    void openParts(const Slot& gun); // the parts of a gun, in the place of the pack
    void close(); // what was in the hand stays where it was; does not run `closed`
    bool visible() const;
    bool ownBack() const; // Esc puts back what you hold, or closes the parts of a gun
    void dataChanged(); // items.json or loot.json was read again
    // Every frame: keys, the held stack, and what the slots show.
    void update(Input& input, float dt);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
