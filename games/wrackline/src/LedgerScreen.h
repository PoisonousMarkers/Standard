#pragma once
// The table with Morrow's papers on it, as a page of HomeScreen called "Ledger": on the left what lies there, on the
// right the sheet you are reading. When the story has got that far the last sheet lies on top, and what you write on
// it is told over the whole screen. The rules are in Story.h.
#include "Story.h"
#include <functional>
#include <memory>

namespace wl {

class LedgerScreen {
public:
    // Fills `parent`. `scene` and `story` must outlive the screen.
    void build(Scene& scene, Story& story, UiNode& parent);
    std::function<void()> changed;               // you have read something, or signed: a good time to save
    std::function<void(const std::string&)> say; // a line for the player

    void show(bool shown);
    void update(Input& input, float dt); // every frame while it is shown
    void dataChanged();                  // the files were read again

    // An ending is told, over everything. Nothing else on the screen should take keys meanwhile.
    bool telling() const;
    void tell(const std::string& ending, int step = 0);
    const std::string& reading() const; // the id of the sheet; "form": the last one
    void read(const std::string& id);   // go to that one

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
